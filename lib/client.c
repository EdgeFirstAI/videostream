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

#define INITIAL_BUFF_SIZE 1000
#define SOCKET_ERROR -1

// Timing instrumentation
static inline int64_t
get_timestamp_us()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
}

struct vsl_client {
    void*              userptr;
    char*              path;
    SOCKET             sock;
    pthread_mutex_t    lock;
    struct sockaddr_un sock_addr;
    socklen_t          sock_addrlen;
    atomic_int         sock_timeout_ms;
    atomic_uint        disconnects;
    atomic_uint        disconnecting;
    int                wake[2];
    bool               reconnect;
};

static float  DEFAULT_SOCK_TO_SECS = 1.0F;
static int    wait_stages_ms[]     = {0, 1, 5, 25, 100, 1000};
static size_t size_of_wait_stages_array =
    sizeof(wait_stages_ms) / sizeof(wait_stages_ms[0]);

// Forward declarations
static int
get_socket(struct sockaddr_un addr, socklen_t addrlen);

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

// Closes client->sock and sets it to SOCKET_ERROR.
static inline void
close_client_socket(VSLClient* client)
{
    SOCKET fd    = client->sock;
    client->sock = SOCKET_ERROR;
    if (fd >= 0) {
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }
}

// Helper: Attempt reconnection with exponential backoff
// Returns true if reconnection is allowed (client->reconnect is true)
// Returns false if reconnection is disabled (caller should return error)
static inline bool
try_reconnect(VSLClient* client, uint8_t* wait_stage)
{
    if (!client->reconnect) {
        errno = ECONNRESET;
        fprintf(stderr,
                "%s connection closed: %s\n",
                __FUNCTION__,
                strerror(errno));
        return false;
    }

    if (*wait_stage < size_of_wait_stages_array - 1) { (*wait_stage)++; }

    usleep(wait_stages_ms[*wait_stage] * 1000);

    // Try to get a new socket
    int sock = get_socket(client->sock_addr, client->sock_addrlen);
    if (sock >= 0) { client->sock = sock; }

    return true;
}

// Helper: Wait for data on the socket or a wake from vsl_client_disconnect()
// Returns: 1 = data ready or woken, 0 = timeout, -1 = error (sets errno)
static inline int
wait_for_socket_data(VSLClient* client)
{
    struct pollfd pfd[2];
    pfd[0].fd      = client->sock;
    pfd[0].events  = POLLIN;
    pfd[0].revents = 0;
    pfd[1].fd      = client->wake[0];
    pfd[1].events  = POLLIN;
    pfd[1].revents = 0;

    int poll_ret = poll(pfd, 2, atomic_load(&client->sock_timeout_ms));

    if (poll_ret == -1) {
        if (errno == EINTR) {
            return 1; // Treat interrupt as "retry"
        }
        fprintf(stderr, "%s poll error: %s\n", __FUNCTION__, strerror(errno));
        return -1;
    } else if (poll_ret == 0) {
        errno = ETIMEDOUT;
        return 0;
    }

    if (pfd[1].revents) { drain_wake(client); }

    return 1;
}

// Helper: Handle recvmsg error with reconnection logic
// Returns: true = should continue loop, false = should return error
static inline bool
handle_recv_error(VSLClient* client)
{
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        int poll_result = wait_for_socket_data(client);
        if (poll_result == 0) {
            // Timeout
            return false;
        } else if (poll_result == -1) {
            // Poll error
            if (!client->reconnect) { return false; }
            close_client_socket(client);
        }
        // Data ready or interrupted - continue loop
        return true;
    }

    // Real error (not EAGAIN)
    if (!client->reconnect) {
        fprintf(stderr, "%s read error: %s\n", __FUNCTION__, strerror(errno));
        return false;
    }

    close_client_socket(client);
    return true;
}

// Helper: Handle connection closed (ret == 0 from recvmsg)
// Returns: true = reconnected and should continue, false = should return error
static inline bool
handle_connection_closed(VSLClient* client, uint8_t* wait_stage)
{
#ifndef NDEBUG
    printf("%s client %d no message\n", __FUNCTION__, client->sock);
#endif
    int prev_sock = client->sock;
    close_client_socket(client);

    if (!client->reconnect) {
        errno = ECONNRESET;
        fprintf(stderr,
                "%s client %d connection closed: %s\n",
                __FUNCTION__,
                prev_sock,
                strerror(errno));
        return false;
    }

    if (*wait_stage < size_of_wait_stages_array - 1) { (*wait_stage)++; }

    usleep(wait_stages_ms[*wait_stage] * 1000);

    int sock = get_socket(client->sock_addr, client->sock_addrlen);
    if (sock >= 0) { client->sock = sock; }

    return true;
}

// Helper: Close aux handle if valid
static inline void
close_aux_handle_if_valid(int handle)
{
    if (handle > 2) { close(handle); }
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

    client->reconnect = false;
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

    pthread_mutexattr_t thread_attr;
    pthread_mutexattr_init(&thread_attr);
    pthread_mutexattr_settype(&thread_attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&client->lock, &thread_attr);

    return client;
}

VSL_API
void
vsl_client_release(VSLClient* client)
{
    if (!client) { return; }

#ifndef NDEBUG
    printf("%s %p\n", __FUNCTION__, client);
#endif

    free(client->path);
    close_client_socket(client);
    close(client->wake[0]);
    close(client->wake[1]);
    pthread_mutex_destroy(&client->lock);
    free(client);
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

VSL_API
VSLFrame*
vsl_frame_wait(VSLClient* client, int64_t until)
{
    ssize_t                ret   = 0;
    struct vsl_frame_event event = {0};
    struct vsl_aux         aux;
    struct msghdr          msg;
    struct iovec           iov;
    int                    sock;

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

    while (1) {
        if (is_cancelled(client, gen)) {
            pthread_mutex_unlock(&client->lock);
            errno = ECANCELED;
            return NULL;
        }

        memset(&msg, 0, sizeof(msg));
        memset(&iov, 0, sizeof(iov));
        memset(&aux, 0, sizeof(aux));
        memset(&event, 0, sizeof(event));
        aux.handle      = -1; // Initialize to invalid fd (not 0 which is stdin)
        msg.msg_iov     = &iov;
        msg.msg_iovlen  = 1;
        msg.msg_control = &aux;
        msg.msg_controllen = sizeof(aux);
        iov.iov_base       = &event;
        iov.iov_len        = sizeof(event);

        if (client->sock == SOCKET_ERROR) {
            sock = get_socket(client->sock_addr, client->sock_addrlen);

            if (sock == -1 && !client->reconnect) {
                pthread_mutex_unlock(&client->lock);
                return NULL;
            }

            if (sock >= 0) { client->sock = sock; }
        }

        uint8_t current_wait_stage = 0;
        bool    tried_to_reconnect = false;

        while (true) {
            if (is_cancelled(client, gen)) {
                pthread_mutex_unlock(&client->lock);
                errno = ECANCELED;
                return NULL;
            }

            if (client->sock >= 0) {
                // Call recvmsg() directly (non-blocking) to drain queue
                int64_t before_recvmsg = get_timestamp_us();
                errno                  = 0;
                ret                    = recvmsg(client->sock, &msg, 0);
                int64_t after_recvmsg  = get_timestamp_us();
                int64_t duration_us    = after_recvmsg - before_recvmsg;
                if (duration_us > 5000) {
                    fprintf(stderr,
                            "[TIMING][CLIENT] recvmsg took %lld us (%.2f ms)\n",
                            (long long) duration_us,
                            duration_us / 1000.0);
                }
            } else {
#ifndef NDEBUG
                printf("%s client not connected\n", __FUNCTION__);
#endif
                break;
            }

#ifndef NDEBUG
            printf("%s client: %d read: %zd event: %zu error: %s\n",
                   __FUNCTION__,
                   client->sock,
                   ret,
                   sizeof(event),
                   strerror(errno));
#endif

            if (ret == -1) {
                if (!handle_recv_error(client)) {
                    if (is_cancelled(client, gen)) { errno = ECANCELED; }
                    pthread_mutex_unlock(&client->lock);
                    return NULL;
                }
                // Continue loop to retry
            } else if (ret == 0) {
                if (!handle_connection_closed(client, &current_wait_stage)) {
                    pthread_mutex_unlock(&client->lock);
                    return NULL;
                }
                tried_to_reconnect = true;
            } else {
#ifndef NDEBUG
                printf("%s client %d got message\n",
                       __FUNCTION__,
                       client->sock);
#endif
                break;
            }
        }

        // If the connection was dropped, ignore the first message received
        // as the dma buffer might be invalid, so just restart the loop
        if (tried_to_reconnect) {
#ifndef NDEBUG
            printf("%s client %d ignoring first message after reconnect\n",
                   __FUNCTION__,
                   client->sock);
#endif
            continue;
        }

        current_wait_stage = 0;

        if (event.error) {
            fprintf(stderr,
                    "%s event error: %s\n",
                    __FUNCTION__,
                    vsl_frame_strerror(event.error));
            pthread_mutex_unlock(&client->lock);
            errno = vsl_frame_errno(event.error);
            return NULL;
        }

#ifndef NDEBUG
        printf("%s client %d event serial: %ld timestamp: %ld expires: %ld\n",
               __FUNCTION__,
               client->sock,
               event.info.serial,
               event.info.timestamp,
               event.info.expires);
#endif

        // non-frame event.
        if (!event.info.serial) {
            close_aux_handle_if_valid(aux.handle);
            continue;
        }

        // Ignore expired frame events.
        if (event.info.expires && event.info.expires < vsl_timestamp()) {
            close_aux_handle_if_valid(aux.handle);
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
            close_aux_handle_if_valid(aux.handle);
            continue;
        }

        break;
    }

#ifndef NDEBUG
    printf("%s client %d got frame %d %dx%d %c%c%c%c\n",
           __FUNCTION__,
           client->sock,
           aux.handle,
           event.info.width,
           event.info.height,
           event.info.fourcc,
           event.info.fourcc >> 8,
           event.info.fourcc >> 16,
           event.info.fourcc >> 24);
#endif

    // Debug: check if aux.handle is valid
    // After recvmsg, msg_controllen is updated to indicate how much was
    // received
    if (aux.handle <= 2) {
        fprintf(stderr,
                "%s: WARNING: aux.handle=%d (should be > 2), "
                "msg_controllen=%zu (expected %zu)\n",
                __FUNCTION__,
                aux.handle,
                msg.msg_controllen,
                sizeof(aux));
    }

    // If we received fd 0, something closed stdin. Reject this frame.
    if (aux.handle == 0) {
        fprintf(stderr,
                "%s: ERROR: received fd 0 - stdin was closed somewhere!\n",
                __FUNCTION__);
        pthread_mutex_unlock(&client->lock);
        errno = EBADF;
        return NULL;
    }

    VSLFrame* frame = calloc(1, sizeof(VSLFrame));
    if (!frame) {
        pthread_mutex_unlock(&client->lock);
        close_aux_handle_if_valid(aux.handle);
        return NULL;
    }

    frame->client    = client;
    frame->handle    = aux.handle;
    frame->allocator = VSL_FRAME_ALLOCATOR_EXTERNAL;
    // Received over SCM_RIGHTS, so this fd is ours to close.
    frame->owns_handle = true;
    memcpy(&frame->info, &event.info, sizeof(struct vsl_frame_info));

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
    ssize_t                  ret;
    struct vsl_frame_control control = {0};
    struct vsl_frame_event   event   = {0};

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

    memset(&control, 0, sizeof(control));
    control.message = VSL_FRAME_TRYLOCK;
    control.serial  = vsl_frame_serial(frame);

    uint8_t current_wait_stage = 0;

    while (true) {
        if (is_cancelled(client, gen)) {
            pthread_mutex_unlock(&client->lock);
            errno = ECANCELED;
            return -1;
        }

        if (client->sock >= 0) {
            ret = send(client->sock, &control, sizeof(control), 0);
        } else {
            ret = 0;
        }

        if (ret == -1) {
            if (!client->reconnect) {
                fprintf(stderr,
                        "%s read error: %s\n",
                        __FUNCTION__,
                        strerror(errno));

                pthread_mutex_unlock(&client->lock);
                return -1;
            }

            close_client_socket(client);
            break;
        } else if (ret == 0) {
            close_client_socket(client);
            if (!try_reconnect(client, &current_wait_stage)) {
                pthread_mutex_unlock(&client->lock);
                return -1;
            }
        } else {
            break;
        }
    }

    current_wait_stage = 0;

    do {
        if (is_cancelled(client, gen)) {
            pthread_mutex_unlock(&client->lock);
            errno = ECANCELED;
            return -1;
        }

        memset(&event, 0, sizeof(event));

        if (client->sock >= 0) {
            // Use MSG_DONTWAIT to avoid blocking while holding mutex (fixes
            // S5314)
            ret = recv(client->sock, &event, sizeof(event), MSG_DONTWAIT);
        } else {
            ret = 0;
        }

        if (ret == -1) {
            // Handle EAGAIN/EWOULDBLOCK from non-blocking recv
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                usleep(1000); // Brief sleep before retry
                continue;
            }

            if (!client->reconnect) {
                fprintf(stderr,
                        "%s read error: %s\n",
                        __FUNCTION__,
                        strerror(errno));
                pthread_mutex_unlock(&client->lock);
                return -1;
            }

            close_client_socket(client);
            break;

        } else if (ret == 0) {
            close_client_socket(client);
            if (!try_reconnect(client, &current_wait_stage)) {
                pthread_mutex_unlock(&client->lock);
                return -1;
            }
        }
    } while (event.info.serial); // non-zero serial indicates a frame event.

    if (event.error) {
        pthread_mutex_unlock(&client->lock);
#ifndef NDEBUG
        fprintf(stderr,
                "%s frame %ld: %s\n",
                __FUNCTION__,
                control.serial,
                vsl_frame_strerror(event.error));
#endif
        errno = vsl_frame_errno(event.error);
        return -1;
    }

    pthread_mutex_unlock(&client->lock);

    return 0;
}

VSL_API
int
vsl_frame_unlock(VSLFrame* frame)
{
    ssize_t                  ret;
    struct vsl_frame_control control = {0};
    struct vsl_frame_event   event   = {0};

    if (!frame) {
        errno = EINVAL;
        return -1;
    }

    vsl_frame_munmap(frame);

    VSLClient* client = frame->client;
    if (!client) { return 0; }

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

    memset(&control, 0, sizeof(control));
    control.message = VSL_FRAME_UNLOCK;
    control.serial  = vsl_frame_serial(frame);

    if (client->sock >= 0) {
        ret = send(client->sock, &control, sizeof(control), 0);
    } else {
        // If client was disconnected, no frame is locked, so there is no need
        // to send any message
        fprintf(stderr,
                "%s socket disconnected, no frame to unlock\n",
                __FUNCTION__);
        pthread_mutex_unlock(&client->lock);
        return -1;
    }

    if (ret == -1) {
        fprintf(stderr,
                "%s failed to send: %s\n",
                __FUNCTION__,
                strerror(errno));

        close_client_socket(client);
        pthread_mutex_unlock(&client->lock);
        return -1;
    } else if (ret == 0) {
        fprintf(stderr,
                "%s connection closed: %s\n",
                __FUNCTION__,
                strerror(errno));
        close_client_socket(client);
        pthread_mutex_unlock(&client->lock);
        return -1;
    }

    do {
        if (client->sock >= 0) {
            // Use poll() to wait for data with timeout
            struct pollfd pfd;
            pfd.fd       = client->sock;
            pfd.events   = POLLIN;
            pfd.revents  = 0;
            int poll_ret = poll(&pfd, 1, 1000); // 1 second timeout
            if (poll_ret == -1) {
                fprintf(stderr,
                        "%s poll error: %s\n",
                        __FUNCTION__,
                        strerror(errno));
                close_client_socket(client);
                pthread_mutex_unlock(&client->lock);
                return -1;
            } else if (poll_ret == 0) {
                // Timeout - protocol state is now indeterminate, close socket
                fprintf(stderr,
                        "%s timeout waiting for unlock response\n",
                        __FUNCTION__);
                close_client_socket(client);
                pthread_mutex_unlock(&client->lock);
                errno = ETIMEDOUT;
                return -1;
            }
            // Use MSG_DONTWAIT to avoid blocking while holding mutex (fixes
            // S5314)
            ret = recv(client->sock, &event, sizeof(event), MSG_DONTWAIT);
        } else {
            // If client was disconnected, no frame is locked, so there is no
            // need to receive any message
            fprintf(stderr,
                    "%s socket disconnected, no response to wait for\n",
                    __FUNCTION__);
            pthread_mutex_unlock(&client->lock);
            return -1;
        }

        if (ret == -1) {
            // Handle EAGAIN/EWOULDBLOCK - shouldn't happen after poll() but be
            // safe
            if (errno == EAGAIN || errno == EWOULDBLOCK) { continue; }

            fprintf(stderr,
                    "%s read error: %s\n",
                    __FUNCTION__,
                    strerror(errno));
            close_client_socket(client);
            pthread_mutex_unlock(&client->lock);
            return -1;
        } else if (ret == 0) {
            fprintf(stderr,
                    "%s connection closed: %s\n",
                    __FUNCTION__,
                    strerror(errno));
            close_client_socket(client);
            pthread_mutex_unlock(&client->lock);
            return -1;
        }
    } while (event.info.serial); // non-zero serial indicates frame event.

    if (event.error) {
        pthread_mutex_unlock(&client->lock);
        fprintf(stderr,
                "%s frame %ld: %s\n",
                __FUNCTION__,
                control.serial,
                vsl_frame_strerror(event.error));
        errno = vsl_frame_errno(event.error);
        return -1;
    }

    pthread_mutex_unlock(&client->lock);

    return 0;
}
