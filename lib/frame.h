// SPDX-License-Identifier: Apache-2.0
// Copyright Ⓒ 2025 Au-Zone Technologies. All Rights Reserved.

#ifndef VSL_FRAME_H
#define VSL_FRAME_H

#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/socket.h>

#include "videostream.h"

#ifndef _WIN32
#define SOCKET int
#endif

enum vsl_frame_error {
    VSL_FRAME_SUCCESS = 0,
    VSL_FRAME_ERROR_EXPIRED,
    VSL_FRAME_ERROR_INVALID_CONTROL,
    VSL_FRAME_TOO_MANY_FRAMES_LOCKED,
};

enum vsl_frame_message {
    VSL_FRAME_TRYLOCK,
    VSL_FRAME_UNLOCK,
};

enum vsl_frame_allocator {
    VSL_FRAME_ALLOCATOR_EXTERNAL = 0,
    VSL_FRAME_ALLOCATOR_DMAHEAP,
    VSL_FRAME_ALLOCATOR_SHM,
};

struct vsl_frame_info {
    int64_t  serial;
    int64_t  timestamp;
    int64_t  duration;
    int64_t  pts;
    int64_t  dts;
    int64_t  expires;
    int      locked;
    uint32_t fourcc;
    int      width;
    int      height;
    intptr_t paddr;
    size_t   size;
    off_t    offset;
    int      stride;
};

struct vsl_frame {
    void*             _parent; // deprecated for host/client.
    void*             userptr;
    vsl_frame_cleanup cleanup;
    int               handle;
    // True when handle is a descriptor the frame created for itself (the dup()
    // in vsl_frame_attach, or an fd received over SCM_RIGHTS) and must close.
    // False when handle is borrowed from a buffer pool the owner still manages.
    bool                     owns_handle;
    off_t                    offset_deprecated;
    void*                    map;
    size_t                   mapsize;
    struct vsl_frame_info    info;
    VSLHost*                 host;
    VSLClient*               client;
    enum vsl_frame_allocator allocator;
    char*                    path;
    // Set while the client holds a lock on the frame, the client connection
    // the frame arrived on, and the neighbours in the list of frames the
    // client has returned.
    bool         client_locked;
    unsigned int client_connection;
    VSLFrame*    client_prev;
    VSLFrame*    client_next;
};

struct vsl_frame_control {
    enum vsl_frame_message message;
    int64_t                serial;
};

struct vsl_frame_event {
    enum vsl_frame_error  error;
    struct vsl_frame_info info;
};

// A reply to a control message has info.serial 0 and names its request in
// info.pts (the request's serial) and info.dts (the request's message plus
// one). info.dts is 0 in replies that do not name their request.
static inline void
reply_set_request(struct vsl_frame_event*         reply,
                  const struct vsl_frame_control* control)
{
    reply->info.pts = control->serial;
    reply->info.dts = (int64_t) control->message + 1;
}

static inline bool
reply_names_request(const struct vsl_frame_event* reply)
{ return reply->info.dts != 0; }

static inline int64_t
reply_serial(const struct vsl_frame_event* reply)
{ return reply->info.pts; }

static inline enum vsl_frame_message
reply_message(const struct vsl_frame_event* reply)
{ return (enum vsl_frame_message)(reply->info.dts - 1); }

struct vsl_aux {
    struct cmsghdr hdr;
    int            handle;
};

int
frame_stride(uint32_t fourcc, int width);

// Unlocks @p frame if this client locked it and detaches it from its client.
// @p frame->client must be set.
VSL_PRIVATE void
client_release_frame(VSLFrame* frame);

#endif /* VSL_FRAME_H */
