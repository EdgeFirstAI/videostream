// SPDX-License-Identifier: Apache-2.0
// Copyright Ⓒ 2025 Au-Zone Technologies. All Rights Reserved.

#include "common.h"
#include "frame.h"
#include "videostream.h"

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <sys/param.h>
#include <sys/socket.h>
#include <sys/types.h>

#ifndef _WIN32
#include <netinet/in.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/un.h>
#include <unistd.h>
#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define SOCKET_ERROR -1
#define MAX_REQUESTS 16
#define MAX_QUEUED_FRAMES 8

// A request sent to the host whose reply has not been received.
struct request_entry {
    enum vsl_frame_message message;
    int64_t                serial;
    uint32_t               id;
};

// A frame event received while waiting for a reply.
struct queued_frame {
    struct vsl_frame_event event;
    int                    handle;
};

struct vsl_client {
    void*                userptr;
    char*                path;
    SOCKET               sock;
    pthread_mutex_t      lock;
    struct sockaddr_un   sock_addr;
    socklen_t            sock_addrlen;
    atomic_int           sock_timeout_ms;
    atomic_uint          disconnects;
    atomic_uint          disconnecting;
    int                  wake[2];
    bool                 reconnect;
    struct request_entry requests[MAX_REQUESTS];
    int                  n_requests;
    uint32_t             next_request_id;
    struct queued_frame  queued[MAX_QUEUED_FRAMES];
    int                  n_queued;
    VSLFrame*            frames;
    unsigned int         connection;
    atomic_int           refs;
    bool                 released;
};

static float  DEFAULT_SOCK_TO_SECS = 1.0F;
static int    wait_stages_ms[]     = {0, 1, 5, 25, 100, 1000};
static size_t size_of_wait_stages_array =
    sizeof(wait_stages_ms) / sizeof(wait_stages_ms[0]);

// Forward declarations
static int
get_socket(struct sockaddr_un addr, socklen_t addrlen);
static const char*
vsl_frame_strerror(enum vsl_frame_error err);
static int
vsl_frame_errno(enum vsl_frame_error err);

// Monotonic time in microseconds.
static inline int64_t
get_timestamp_us()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
}

// Milliseconds from now until @p deadline_us, rounded up; 0 once it has
// passed.
static int
remaining_ms(int64_t deadline_us)
{
    int64_t left = deadline_us - get_timestamp_us();
    if (left <= 0) { return 0; }

    int64_t ms = (left + 999) / 1000;
    return ms > INT_MAX ? INT_MAX : (int) ms;
}

// Converts seconds to whole milliseconds, rounding up and clamping to
// INT_MAX. Negative and NaN select DEFAULT_SOCK_TO_SECS.
static int
timeout_to_ms(float secs)
{
    if (!(secs >= 0.0F)) { secs = DEFAULT_SOCK_TO_SECS; }

    double ms = (double) secs * 1000.0;
    if (ms >= (double) INT_MAX) { return INT_MAX; }

    int whole = (int) ms;
    return whole < ms ? whole + 1 : whole;
}

// True when vsl_client_disconnect() is in progress or has been called since
// @p gen was read.
static inline bool
is_cancelled(VSLClient* client, unsigned int gen)
{
    return atomic_load(&client->disconnecting) != 0 ||
           atomic_load(&client->disconnects) != gen;
}

// Empties the wake pipe.
static void
drain_wake(VSLClient* client)
{
    char buf[16];
    while (read(client->wake[0], buf, sizeof(buf)) > 0) {}
}

// Helper: Close aux handle if valid
static inline void
close_aux_handle_if_valid(int handle)
{
    if (handle > 2) { close(handle); }
}

// Closes client->sock and sets it to SOCKET_ERROR, forgetting the requests
// awaiting replies on it, the frames queued from it and the locks held over
// it.
static void
close_client_socket(VSLClient* client)
{
    SOCKET fd          = client->sock;
    client->sock       = SOCKET_ERROR;
    client->n_requests = 0;

    for (VSLFrame* frame = client->frames; frame; frame = frame->client_next) {
        frame->client_locked = false;
    }

    for (int i = 0; i < client->n_queued; i++) {
        close_aux_handle_if_valid(client->queued[i].handle);
    }
    client->n_queued = 0;

    if (fd >= 0) {
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }
}

// Adds @p frame to the frames the client has returned.
static void
link_frame(VSLClient* client, VSLFrame* frame)
{
    atomic_fetch_add(&client->refs, 1);
    frame->client            = client;
    frame->client_connection = client->connection;
    frame->client_prev       = NULL;
    frame->client_next       = client->frames;
    if (client->frames) { client->frames->client_prev = frame; }
    client->frames = frame;
}

// Removes @p frame from the client's frames and clears frame->client.
static void
unlink_frame(VSLClient* client, VSLFrame* frame)
{
    if (frame->client_prev) {
        frame->client_prev->client_next = frame->client_next;
    } else if (client->frames == frame) {
        client->frames = frame->client_next;
    }
    if (frame->client_next) {
        frame->client_next->client_prev = frame->client_prev;
    }

    frame->client_prev   = NULL;
    frame->client_next   = NULL;
    frame->client        = NULL;
    frame->client_locked = false;
}

// Waits until the socket is ready for @p events, vsl_client_disconnect()
// writes to the wake pipe, or @p timeout_ms passes. Without a socket only the
// wake pipe is watched.
// Returns: 1 = ready, woken or interrupted, 0 = timeout (errno ETIMEDOUT),
// -1 = error (sets errno)
static int
wait_ready(VSLClient* client, short events, int timeout_ms)
{
    struct pollfd pfd[2];
    pfd[0].fd      = client->wake[0];
    pfd[0].events  = POLLIN;
    pfd[0].revents = 0;
    pfd[1].fd      = client->sock;
    pfd[1].events  = events;
    pfd[1].revents = 0;

    nfds_t nfds = client->sock >= 0 ? 2 : 1;
    int    ret  = poll(pfd, nfds, timeout_ms);

    if (ret == -1) {
        if (errno == EINTR) { return 1; }
        fprintf(stderr, "%s poll error: %s\n", __FUNCTION__, strerror(errno));
        return -1;
    } else if (ret == 0) {
        errno = ETIMEDOUT;
        return 0;
    }

    if (pfd[0].revents) { drain_wake(client); }

    return 1;
}

// Receives one message without blocking. @p handle receives the descriptor
// sent with a frame event, or -1.
// Returns: >0 = received, 0 = the host closed the connection,
// -1 = error (sets errno)
static ssize_t
recv_message(VSLClient* client, struct vsl_frame_event* event, int* handle)
{
    struct vsl_aux aux;
    struct msghdr  msg;
    struct iovec   iov;

    memset(event, 0, sizeof(*event));
    memset(&aux, 0, sizeof(aux));
    memset(&msg, 0, sizeof(msg));
    aux.handle         = -1;
    iov.iov_base       = event;
    iov.iov_len        = sizeof(*event);
    msg.msg_iov        = &iov;
    msg.msg_iovlen     = 1;
    msg.msg_control    = &aux;
    msg.msg_controllen = sizeof(aux);

    ssize_t ret = recvmsg(client->sock, &msg, 0);
    *handle     = ret > 0 ? aux.handle : -1;
    return ret;
}

// Index of the oldest request with @p id, or -1.
static int
find_request_id(VSLClient* client, uint32_t id)
{
    for (int i = 0; i < client->n_requests; i++) {
        if (client->requests[i].id == id) { return i; }
    }
    return -1;
}

// Index of the oldest request for @p message on @p serial, or -1.
static int
find_request(VSLClient* client, enum vsl_frame_message message, int64_t serial)
{
    for (int i = 0; i < client->n_requests; i++) {
        if (client->requests[i].message == message &&
            client->requests[i].serial == serial) {
            return i;
        }
    }
    return -1;
}

static void
remove_request(VSLClient* client, int idx)
{
    client->n_requests--;
    memmove(&client->requests[idx],
            &client->requests[idx + 1],
            (client->n_requests - idx) * sizeof(client->requests[0]));
}

// Appends a request and returns its id, or 0 when MAX_REQUESTS are
// outstanding.
static uint32_t
push_request(VSLClient* client, enum vsl_frame_message message, int64_t serial)
{
    if (client->n_requests == MAX_REQUESTS) { return 0; }

    if (++client->next_request_id == 0) { client->next_request_id = 1; }

    struct request_entry* req = &client->requests[client->n_requests++];
    req->message              = message;
    req->serial               = serial;
    req->id                   = client->next_request_id;
    return req->id;
}

// Sends an unlock for @p serial without waiting for its reply, unless one is
// already awaiting its reply or the client is not connected.
// Returns 0, or -1 when the unlock could not be sent.
static int
send_unlock_now(VSLClient* client, int64_t serial)
{
    struct vsl_frame_control control;
    memset(&control, 0, sizeof(control));
    control.message = VSL_FRAME_UNLOCK;
    control.serial  = serial;

    if (client->sock < 0 ||
        find_request(client, VSL_FRAME_UNLOCK, serial) >= 0) {
        return 0;
    }

    uint32_t id = push_request(client, VSL_FRAME_UNLOCK, serial);
    if (!id) { return -1; }

    ssize_t ret = send(client->sock,
                       &control,
                       sizeof(control),
                       MSG_DONTWAIT | MSG_NOSIGNAL);
    if (ret != (ssize_t) sizeof(control)) {
        fprintf(stderr,
                "%s failed to unlock frame %ld: %s\n",
                __FUNCTION__,
                (long) serial,
                strerror(errno));
        remove_request(client, find_request_id(client, id));
        return -1;
    }

    return 0;
}

// Returns the frame from the current connection with @p serial, or NULL.
static VSLFrame*
find_frame(VSLClient* client, int64_t serial)
{
    for (VSLFrame* frame = client->frames; frame; frame = frame->client_next) {
        if (frame->client_connection == client->connection &&
            vsl_frame_serial(frame) == serial) {
            return frame;
        }
    }
    return NULL;
}

// Removes the request at @p idx, whose reply is @p reply or was lost when
// @p reply is NULL. A granted trylock marks the frame locked when the client
// still has it and no unlock for it is awaiting a reply; when the frame has
// been released it is unlocked. A trylock whose reply was lost is unlocked
// unless the client holds the frame locked.
// Returns 0, or -1 when an unlock could not be sent.
static int
settle_request(VSLClient* client, int idx, const struct vsl_frame_event* reply)
{
    struct request_entry req = client->requests[idx];
    remove_request(client, idx);

    if (req.message != VSL_FRAME_TRYLOCK) { return 0; }
    if (reply && (reply->error || !reply->info.locked)) { return 0; }
    if (find_request(client, VSL_FRAME_UNLOCK, req.serial) >= 0) { return 0; }

    VSLFrame* frame = find_frame(client, req.serial);
    if (frame && frame->client_locked) { return 0; }
    if (frame && reply) {
        frame->client_locked = true;
        return 0;
    }

    return send_unlock_now(client, req.serial);
}

// Matches @p reply to the request it answers. Requests ahead of that request
// have lost their replies and are settled as such. A reply that does not name
// its request answers the oldest request; when more than one request is
// awaiting a reply such a reply cannot be matched and the socket is closed.
// When an unlock needed to settle a request cannot be sent, the socket is
// closed. When the matched request has @p own_id, removes it and returns 1;
// when the request with @p own_id has lost its reply or the socket was closed,
// returns -1 (sets errno); otherwise returns 0.
static int
handle_reply(VSLClient*                    client,
             const struct vsl_frame_event* reply,
             uint32_t                      own_id)
{
    int  match  = 0;
    bool failed = false;

    if (reply_names_request(reply)) {
        match = find_request(client, reply_message(reply), reply_serial(reply));
        if (match < 0) { return 0; }
    } else if (client->n_requests == 0) {
        return 0;
    } else if (client->n_requests > 1) {
        close_client_socket(client);
        errno = ECONNRESET;
        return -1;
    }

    bool own_lost = false;
    for (int i = 0; i < match; i++) {
        if (client->requests[0].id == own_id) { own_lost = true; }
        if (settle_request(client, 0, NULL)) { failed = true; }
    }

    bool own = own_id && client->requests[0].id == own_id;
    if (own) {
        remove_request(client, 0);
    } else if (settle_request(client, 0, reply)) {
        failed = true;
    }

    if (failed) {
        close_client_socket(client);
        errno = ECONNRESET;
        return -1;
    }
    if (own) { return 1; }
    if (own_lost) {
        errno = ETIMEDOUT;
        return -1;
    }
    return 0;
}

// Holds a frame event received while waiting for a reply, dropping the oldest
// when the queue is full.
static void
queue_frame(VSLClient* client, const struct vsl_frame_event* event, int handle)
{
    if (client->n_queued == MAX_QUEUED_FRAMES) {
        close_aux_handle_if_valid(client->queued[0].handle);
        client->n_queued--;
        memmove(&client->queued[0],
                &client->queued[1],
                client->n_queued * sizeof(client->queued[0]));
    }

    client->queued[client->n_queued].event  = *event;
    client->queued[client->n_queued].handle = handle;
    client->n_queued++;
}

// Removes the oldest queued frame event. Returns false when none is queued.
static bool
dequeue_frame(VSLClient* client, struct vsl_frame_event* event, int* handle)
{
    if (client->n_queued == 0) { return false; }

    *event  = client->queued[0].event;
    *handle = client->queued[0].handle;
    client->n_queued--;
    memmove(&client->queued[0],
            &client->queued[1],
            client->n_queued * sizeof(client->queued[0]));
    return true;
}

// Sends @p control, waiting until @p deadline_us for room on the socket.
// Returns 0 when sent, or -1 (sets errno). The socket is closed on a socket
// error.
static int
send_control(VSLClient*                      client,
             unsigned int                    gen,
             const struct vsl_frame_control* control,
             int64_t                         deadline_us)
{
    while (true) {
        if (is_cancelled(client, gen)) {
            errno = ECANCELED;
            return -1;
        }

        if (client->sock < 0) {
            errno = ENOTCONN;
            return -1;
        }

        ssize_t ret =
            send(client->sock, control, sizeof(*control), MSG_NOSIGNAL);
        if (ret == (ssize_t) sizeof(*control)) { return 0; }

        if (ret >= 0) {
            close_client_socket(client);
            errno = EPROTO;
            return -1;
        }

        if (errno == EINTR) { continue; }

        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            int err = errno;
            close_client_socket(client);
            errno = err;
            return -1;
        }

        int ready = wait_ready(client, POLLOUT, remaining_ms(deadline_us));
        if (ready == 0) { return -1; }
        if (ready < 0) {
            int err = errno;
            close_client_socket(client);
            errno = err;
            return -1;
        }
    }
}

// Waits until @p deadline_us for the reply to the request with @p id. Frame
// events that arrive first are queued and replies to other requests are
// matched to them; the deadline also bounds the time spent reading them.
// Returns 0 with @p reply filled, or -1 (sets errno). The socket is closed on
// a socket error.
static int
wait_reply(VSLClient*              client,
           unsigned int            gen,
           uint32_t                id,
           struct vsl_frame_event* reply,
           int64_t                 deadline_us)
{
    while (true) {
        if (is_cancelled(client, gen)) {
            errno = ECANCELED;
            return -1;
        }

        if (client->sock < 0) {
            errno = ENOTCONN;
            return -1;
        }

        struct vsl_frame_event event;
        int                    handle;
        ssize_t                ret = recv_message(client, &event, &handle);

        if (ret > 0) {
            if (event.info.serial) {
                queue_frame(client, &event, handle);
            } else {
                close_aux_handle_if_valid(handle);

                int matched = handle_reply(client, &event, id);
                if (matched > 0) {
                    *reply = event;
                    return 0;
                }
                if (matched < 0) { return -1; }
            }

            if (get_timestamp_us() >= deadline_us) {
                errno = ETIMEDOUT;
                return -1;
            }
            continue;
        }

        if (ret == 0) {
            close_client_socket(client);
            errno = ECONNRESET;
            return -1;
        }

        if (errno == EINTR) { continue; }

        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            int err = errno;
            close_client_socket(client);
            errno = err;
            return -1;
        }

        int ready = wait_ready(client, POLLIN, remaining_ms(deadline_us));
        if (ready == 0) { return -1; }
        if (ready < 0) {
            int err = errno;
            close_client_socket(client);
            errno = err;
            return -1;
        }
    }
}

// Sends @p message for @p serial, or joins an identical request already
// awaiting its reply, and waits for the reply within the client timeout. A
// request whose reply does not arrive in time stays recorded so its reply is
// matched when it arrives. When MAX_REQUESTS are awaiting replies the socket
// is closed. @p sent is set when the request was sent or joined.
// Returns 0 with @p reply filled, or -1 (sets errno).
static int
request(VSLClient*              client,
        unsigned int            gen,
        enum vsl_frame_message  message,
        int64_t                 serial,
        struct vsl_frame_event* reply,
        bool*                   sent)
{
    int64_t deadline = get_timestamp_us() +
                       (int64_t) atomic_load(&client->sock_timeout_ms) * 1000;

    *sent = false;

    if (client->sock < 0) {
        errno = ENOTCONN;
        return -1;
    }

    uint32_t id;
    int      idx = find_request(client, message, serial);

    if (idx >= 0) {
        id = client->requests[idx].id;
    } else {
        id = push_request(client, message, serial);
        if (!id) {
            close_client_socket(client);
            errno = ECONNRESET;
            return -1;
        }

        struct vsl_frame_control control;
        memset(&control, 0, sizeof(control));
        control.message = message;
        control.serial  = serial;

        if (send_control(client, gen, &control, deadline)) {
            int err = errno;
            idx     = find_request_id(client, id);
            if (idx >= 0) { remove_request(client, idx); }
            errno = err;
            return -1;
        }
    }

    *sent = true;
    return wait_reply(client, gen, id, reply, deadline);
}

// Sends an unlock without waiting for its reply when a trylock for @p frame
// is awaiting its reply, closing the socket when it cannot be sent.
// Returns 0, or -1 with errno ECONNRESET when the socket was closed.
static int
unlock_pending_trylock(VSLClient* client, VSLFrame* frame)
{
    if (frame->client_connection != client->connection ||
        find_request(client, VSL_FRAME_TRYLOCK, vsl_frame_serial(frame)) < 0) {
        return 0;
    }

    if (send_unlock_now(client, vsl_frame_serial(frame))) {
        close_client_socket(client);
        errno = ECONNRESET;
        return -1;
    }
    return 0;
}

// Sends an unlock for @p frame when the client holds a lock on it and waits
// for the reply. The frame stays marked locked when the unlock was not sent.
// When a trylock for the frame is awaiting its reply, sends an unlock without
// waiting.
// Returns 0 on success or when no lock is held, or -1 (sets errno).
static int
unlock_frame(VSLClient* client, unsigned int gen, VSLFrame* frame)
{
    struct vsl_frame_event reply;
    bool                   sent;

    if (!frame->client_locked) { return unlock_pending_trylock(client, frame); }

    int ret = request(client,
                      gen,
                      VSL_FRAME_UNLOCK,
                      vsl_frame_serial(frame),
                      &reply,
                      &sent);
    if (sent) { frame->client_locked = false; }
    if (ret) { return -1; }

    if (reply.error) {
#ifndef NDEBUG
        fprintf(stderr,
                "%s frame %ld: %s\n",
                __FUNCTION__,
                (long) vsl_frame_serial(frame),
                vsl_frame_strerror(reply.error));
#endif
        errno = vsl_frame_errno(reply.error);
        return -1;
    }

    return 0;
}

// Sleeps for the next reconnect back-off step, or until
// vsl_client_disconnect() wakes the client. @p since records when the first
// attempt failed. Returns false with errno ETIMEDOUT once the client timeout
// has passed since then.
static bool
reconnect_backoff(VSLClient* client, uint8_t* stage, int64_t* since)
{
    if (!*since) { *since = get_timestamp_us(); }

    int left = remaining_ms(
        *since + (int64_t) atomic_load(&client->sock_timeout_ms) * 1000);
    if (left == 0) {
        errno = ETIMEDOUT;
        return false;
    }

    if (*stage < size_of_wait_stages_array - 1) { (*stage)++; }

    int sleep_ms = wait_stages_ms[*stage];
    if (sleep_ms > left) { sleep_ms = left; }

    wait_ready(client, 0, sleep_ms);
    return true;
}

static const char*
vsl_frame_strerror(enum vsl_frame_error err)
{
    switch (err) {
    case VSL_FRAME_SUCCESS:
        return "success";
    case VSL_FRAME_ERROR_EXPIRED:
        return "frame expired";
    case VSL_FRAME_ERROR_INVALID_CONTROL:
        return "invalid control";
    case VSL_FRAME_TOO_MANY_FRAMES_LOCKED:
        return "too many frames locked";
    }

    return "unknown error";
}

static int
vsl_frame_errno(enum vsl_frame_error err)
{
    switch (err) {
    case VSL_FRAME_SUCCESS:
        return 0;
    case VSL_FRAME_ERROR_EXPIRED:
        return ESTALE;
    case VSL_FRAME_ERROR_INVALID_CONTROL:
        return EBADMSG;
    case VSL_FRAME_TOO_MANY_FRAMES_LOCKED:
        return ENOLCK;
    }

    return EINVAL;
}

static int
get_socket(struct sockaddr_un addr, socklen_t addrlen)
{
    int sock = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (sock == -1) {
        fprintf(stderr,
                "%s failed to create socket: %s\n",
                __FUNCTION__,
                strerror(errno));
        errno = ECONNREFUSED;
        return -1;
    }

    if (socket_blocking(sock, 0)) {
        fprintf(stderr,
                "%s failed to set socket non-blocking: %s\n",
                __FUNCTION__,
                strerror(errno));
        close(sock);
        errno = ECONNREFUSED;
        return -1;
    }

    // A non-blocking AF_UNIX connect() completes at once or fails with
    // EAGAIN when the host's listen backlog is full.
    if (connect(sock, (struct sockaddr*) &addr, addrlen)) {
#ifndef NDEBUG
        fprintf(stderr,
                "%s failed to connect unix socket on %s: %s\n",
                __FUNCTION__,
                addr.sun_path,
                strerror(errno));
#endif
        close(sock);
        errno = ECONNREFUSED;
        return -1;
    }

    return sock;
}

VSL_API void
vsl_client_disconnect(VSLClient* client)
{
    if (!client) {
        errno = EINVAL;
        return;
    }

    atomic_fetch_add(&client->disconnecting, 1);
    atomic_fetch_add(&client->disconnects, 1);
    ssize_t woken = write(client->wake[1], "", 1);
    (void) woken;

    int err = pthread_mutex_lock(&client->lock);
    if (err) {
        atomic_fetch_sub(&client->disconnecting, 1);
        fprintf(stderr,
                "%s pthread_mutex_lock failed: %s\n",
                __FUNCTION__,
                strerror(err));
        errno = err;
        return;
    }

#ifndef NDEBUG
    printf("%s %p sock %d\n", __FUNCTION__, client, client->sock);
#endif

    close_client_socket(client);
    pthread_mutex_unlock(&client->lock);
    atomic_fetch_sub(&client->disconnecting, 1);
}

VSL_API VSLClient*
vsl_client_init(const char* path, void* userptr, bool reconnect)
{
    int                sock    = -1;
    struct sockaddr_un addr    = {0};
    socklen_t          addrlen = 0;

    if (sockaddr_from_path(path, &addr, &addrlen)) {
        fprintf(stderr,
                "%s invalid socket path: %s\n",
                __FUNCTION__,
                strerror(errno));
        return NULL;
    }

    VSLClient* client = calloc(1, sizeof(VSLClient));
    if (!client) {
        errno = ENOMEM;
        return NULL;
    }

    client->wake[0] = -1;
    client->wake[1] = -1;
    if (pipe(client->wake) || socket_blocking(client->wake[0], 0) ||
        socket_blocking(client->wake[1], 0)) {
        int err = errno;
        if (client->wake[0] >= 0) { close(client->wake[0]); }
        if (client->wake[1] >= 0) { close(client->wake[1]); }
        free(client);
        errno = err;
        return NULL;
    }

    uint8_t current_wait_stage = 0;
    client->reconnect          = reconnect;

    while (true) {
        sock = get_socket(addr, addrlen);

        if (sock == -1) {
            if (client->reconnect) {
                usleep(wait_stages_ms[current_wait_stage] * 1000);
                if (current_wait_stage < size_of_wait_stages_array - 1) {
                    current_wait_stage++;
                }
            } else {
                close(client->wake[0]);
                close(client->wake[1]);
                free(client);
                return NULL;
            }
        } else {
            break;
        }
    }

    client->userptr      = userptr;
    client->sock         = sock;
    client->path         = strdup(path);
    client->sock_addr    = addr;
    client->sock_addrlen = addrlen;
    atomic_init(&client->sock_timeout_ms, timeout_to_ms(DEFAULT_SOCK_TO_SECS));
    atomic_init(&client->disconnects, 0);
    atomic_init(&client->disconnecting, 0);
    atomic_init(&client->refs, 1);

    pthread_mutexattr_t thread_attr;
    pthread_mutexattr_init(&thread_attr);
    pthread_mutexattr_settype(&thread_attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&client->lock, &thread_attr);

    return client;
}

// Drops a reference to @p client and frees it with the last one.
static void
client_unref(VSLClient* client)
{
    if (atomic_fetch_sub(&client->refs, 1) != 1) { return; }

    free(client->path);
    close(client->wake[0]);
    close(client->wake[1]);
    pthread_mutex_destroy(&client->lock);
    free(client);
}

VSL_API
void
vsl_client_release(VSLClient* client)
{
    if (!client) { return; }

#ifndef NDEBUG
    printf("%s %p\n", __FUNCTION__, client);
#endif

    pthread_mutex_lock(&client->lock);
    client->released = true;
    close_client_socket(client);
    pthread_mutex_unlock(&client->lock);

    client_unref(client);
}

VSL_API
void*
vsl_client_userptr(VSLClient* client)
{
    if (!client) {
        errno = EINVAL;
        return NULL;
    }

    return client->userptr;
}

VSL_API
const char*
vsl_client_path(const VSLClient* client)
{
    if (client) { return client->path; }
    return NULL;
}

VSL_API
void
vsl_client_set_timeout(VSLClient* client, float timeout)
{
    if (!client) {
        errno = EINVAL;
        return;
    }

    atomic_store(&client->sock_timeout_ms, timeout_to_ms(timeout));
}

// Unlocks the client, sets errno to @p err and returns NULL.
static VSLFrame*
wait_failed(VSLClient* client, int err)
{
    pthread_mutex_unlock(&client->lock);
    errno = err;
    return NULL;
}

VSL_API
VSLFrame*
vsl_frame_wait(VSLClient* client, int64_t until)
{
    struct vsl_frame_event event;
    int                    handle       = -1;
    int64_t                down_since   = 0;
    uint8_t                wait_stage   = 0;
    bool                   discard_next = false;

    if (!client) {
        errno = EINVAL;
        return NULL;
    }

    unsigned int gen = atomic_load(&client->disconnects);

    int err = pthread_mutex_lock(&client->lock);
    if (err) {
        fprintf(stderr,
                "%s pthread_mutex_lock failed: %s\n",
                __FUNCTION__,
                strerror(err));
        errno = err;
        return NULL;
    }

    while (true) {
        if (is_cancelled(client, gen)) {
            return wait_failed(client, ECANCELED);
        }

        if (!dequeue_frame(client, &event, &handle)) {
            if (client->sock == SOCKET_ERROR) {
                int sock = get_socket(client->sock_addr, client->sock_addrlen);
                if (sock < 0) {
                    if (!client->reconnect) {
                        return wait_failed(client, ECONNREFUSED);
                    }
                    if (!reconnect_backoff(client, &wait_stage, &down_since)) {
                        return wait_failed(client, ETIMEDOUT);
                    }
                    continue;
                }
                client->sock = sock;
                client->connection++;
            }

            ssize_t ret = recv_message(client, &event, &handle);

            if (ret < 0 && errno == EINTR) { continue; }

            if (ret < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                int ready = wait_ready(client,
                                       POLLIN,
                                       atomic_load(&client->sock_timeout_ms));
                if (ready == 0) { return wait_failed(client, ETIMEDOUT); }
                if (ready < 0) {
                    int poll_err = errno;
                    close_client_socket(client);
                    if (!client->reconnect) {
                        return wait_failed(client, poll_err);
                    }
                }
                continue;
            }

            if (ret <= 0) {
                int recv_err = ret == 0 ? ECONNRESET : errno;
                close_client_socket(client);
                if (!client->reconnect) {
                    fprintf(stderr,
                            "%s connection lost: %s\n",
                            __FUNCTION__,
                            strerror(recv_err));
                    return wait_failed(client, recv_err);
                }
                discard_next = true;
                if (!reconnect_backoff(client, &wait_stage, &down_since)) {
                    return wait_failed(client, ETIMEDOUT);
                }
                continue;
            }

            wait_stage = 0;
            down_since = 0;

            if (!event.info.serial) {
                close_aux_handle_if_valid(handle);
                handle_reply(client, &event, 0);
                continue;
            }

            // The first frame after a reconnect is dropped.
            if (discard_next) {
                discard_next = false;
                close_aux_handle_if_valid(handle);
                continue;
            }
        }

#ifndef NDEBUG
        printf("%s client %d event serial: %ld timestamp: %ld expires: %ld\n",
               __FUNCTION__,
               client->sock,
               event.info.serial,
               event.info.timestamp,
               event.info.expires);
#endif

        if (event.error) {
            fprintf(stderr,
                    "%s event error: %s\n",
                    __FUNCTION__,
                    vsl_frame_strerror(event.error));
            close_aux_handle_if_valid(handle);
            return wait_failed(client, vsl_frame_errno(event.error));
        }

        // Ignore expired frame events.
        if (event.info.expires && event.info.expires < vsl_timestamp()) {
            close_aux_handle_if_valid(handle);
            continue;
        }

        if (until && until > event.info.timestamp) {
#ifndef NDEBUG
            printf("%s WAIT serial: %lu timestamp: %lu until: %lu\n",
                   __FUNCTION__,
                   event.info.serial,
                   event.info.timestamp,
                   until);
#endif
            close_aux_handle_if_valid(handle);
            continue;
        }

        break;
    }

#ifndef NDEBUG
    printf("%s client %d got frame %d %dx%d %c%c%c%c\n",
           __FUNCTION__,
           client->sock,
           handle,
           event.info.width,
           event.info.height,
           event.info.fourcc,
           event.info.fourcc >> 8,
           event.info.fourcc >> 16,
           event.info.fourcc >> 24);
#endif

    if (handle <= 2) {
        fprintf(stderr,
                "%s: WARNING: frame %ld received with handle %d\n",
                __FUNCTION__,
                (long) event.info.serial,
                handle);
    }

    // If we received fd 0, something closed stdin. Reject this frame.
    if (handle == 0) {
        fprintf(stderr,
                "%s: ERROR: received fd 0 - stdin was closed somewhere!\n",
                __FUNCTION__);
        return wait_failed(client, EBADF);
    }

    VSLFrame* frame = calloc(1, sizeof(VSLFrame));
    if (!frame) {
        close_aux_handle_if_valid(handle);
        return wait_failed(client, ENOMEM);
    }

    frame->handle    = handle;
    frame->allocator = VSL_FRAME_ALLOCATOR_EXTERNAL;
    // Received over SCM_RIGHTS, so this fd is ours to close.
    frame->owns_handle = true;
    memcpy(&frame->info, &event.info, sizeof(struct vsl_frame_info));
    link_frame(client, frame);

#ifndef NDEBUG
    printf("%s client %d returning frame %p parent %p %dx%d\n",
           __FUNCTION__,
           client->sock,
           frame,
           frame->_parent,
           vsl_frame_width(frame),
           vsl_frame_height(frame));
#endif

    pthread_mutex_unlock(&client->lock);

    return frame;
}

VSL_API
int
vsl_frame_trylock(VSLFrame* frame)
{
    struct vsl_frame_event reply;

    if (!frame) {
        errno = EINVAL;
        return -1;
    }

    VSLClient* client = frame->client;

    if (!client) {
        errno = EINVAL;
        return -1;
    }

    unsigned int gen = atomic_load(&client->disconnects);

    int err = pthread_mutex_lock(&client->lock);
    if (err) {
        fprintf(stderr,
                "%s pthread_mutex_lock failed: %s\n",
                __FUNCTION__,
                strerror(err));
        errno = err;
        return -1;
    }

    if (client->released) {
        pthread_mutex_unlock(&client->lock);
        errno = ENOTCONN;
        return -1;
    }

    if (is_cancelled(client, gen)) {
        pthread_mutex_unlock(&client->lock);
        errno = ECANCELED;
        return -1;
    }

    if (frame->client_connection != client->connection) {
        pthread_mutex_unlock(&client->lock);
        errno = ESTALE;
        return -1;
    }

    if (frame->client_locked) {
        pthread_mutex_unlock(&client->lock);
        return 0;
    }

    bool sent;
    int  ret = request(client,
                       gen,
                       VSL_FRAME_TRYLOCK,
                       vsl_frame_serial(frame),
                       &reply,
                       &sent);

    if (ret == 0 && reply.error) {
#ifndef NDEBUG
        fprintf(stderr,
                "%s frame %ld: %s\n",
                __FUNCTION__,
                (long) vsl_frame_serial(frame),
                vsl_frame_strerror(reply.error));
#endif
        errno = vsl_frame_errno(reply.error);
        ret   = -1;
    }

    if (ret == 0) { frame->client_locked = true; }

    err = errno;
    pthread_mutex_unlock(&client->lock);
    errno = err;

    return ret;
}

VSL_API
int
vsl_frame_unlock(VSLFrame* frame)
{
    if (!frame) {
        errno = EINVAL;
        return -1;
    }

    vsl_frame_munmap(frame);

    VSLClient* client = frame->client;
    if (!client) { return 0; }

    unsigned int gen = atomic_load(&client->disconnects);

    int err = pthread_mutex_lock(&client->lock);
    if (err) {
        fprintf(stderr,
                "%s %p pthread_mutex_lock %p failed: %s\n",
                __FUNCTION__,
                frame,
                client,
                strerror(err));
        errno = err;
        return -1;
    }

    int ret = 0;
    if (is_cancelled(client, gen)) {
        errno = ECANCELED;
        ret   = -1;
    } else if (!client->released) {
        ret = unlock_frame(client, gen, frame);
    }

    err = errno;
    pthread_mutex_unlock(&client->lock);
    errno = err;

    return ret;
}

VSL_PRIVATE void
client_release_frame(VSLFrame* frame)
{
    VSLClient* client = frame->client;

    unsigned int gen = atomic_load(&client->disconnects);

    bool locked = pthread_mutex_lock(&client->lock) == 0;

    if (locked && !client->released && unlock_frame(client, gen, frame) &&
        frame->client_locked) {
        close_client_socket(client);
    }
    unlink_frame(client, frame);

    if (locked) { pthread_mutex_unlock(&client->lock); }

    client_unref(client);
}
