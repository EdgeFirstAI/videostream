// SPDX-License-Identifier: Apache-2.0
// Copyright Ⓒ 2025 Au-Zone Technologies. All Rights Reserved.

#ifndef VIDEOSTREAM_H
#define VIDEOSTREAM_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

/**
 * VideoStream Library Version
 * Format: "MAJOR.MINOR.PATCH"
 * This is the single source of truth - updated by cargo-release
 */
#define VSL_VERSION "2.7.0"

#define VSL_VERSION_ENCODE(major, minor, revision) \
    (((major) * 1000000) + ((minor) * 1000) + (revision))
#define VSL_VERSION_DECODE_MAJOR(version) ((version) / 1000000)
#define VSL_VERSION_DECODE_MINOR(version) (((version) % 1000000) / 1000)
#define VSL_VERSION_DECODE_REVISION(version) ((version) % 1000)

#if defined(__GNUC__) && defined(__GNUC_PATCHLEVEL__)
#define VSL_GNUC_VERSION \
    VSL_VERSION_ENCODE(__GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__)
#elif defined(__GNUC__)
#define VSL_GNUC_VERSION VSL_VERSION_ENCODE(__GNUC__, __GNUC_MINOR__, 0)
#endif

#if defined(VSL_GNUC_VERSION)
#define VSL_GNUC_VERSION_CHECK(major, minor, patch) \
    (VSL_GNUC_VERSION >= VSL_VERSION_ENCODE(major, minor, patch))
#else
#define VSL_GNUC_VERSION_CHECK(major, minor, patch) (0)
#endif

#if defined(__CC_ARM) && defined(__ARMCOMPILER_VERSION)
#define VSL_ARM_VERSION                                           \
    VSL_VERSION_ENCODE(__ARMCOMPILER_VERSION / 1000000,           \
                       (__ARMCOMPILER_VERSION % 1000000) / 10000, \
                       (__ARMCOMPILER_VERSION % 10000) / 100)
#elif defined(__CC_ARM) && defined(__ARMCC_VERSION)
#define VSL_ARM_VERSION                                     \
    VSL_VERSION_ENCODE(__ARMCC_VERSION / 1000000,           \
                       (__ARMCC_VERSION % 1000000) / 10000, \
                       (__ARMCC_VERSION % 10000) / 100)
#endif

#if defined(VSL_ARM_VERSION)
#define VSL_ARM_VERSION_CHECK(major, minor, patch) \
    (VSL_ARM_VERSION >= VSL_VERSION_ENCODE(major, minor, patch))
#else
#define VSL_ARM_VERSION_CHECK(major, minor, patch) (0)
#endif

#if defined(__IAR_SYSTEMS_ICC__)
#if __VER__ > 1000
#define VSL_IAR_VERSION                           \
    VSL_VERSION_ENCODE((__VER__ / 1000000),       \
                       ((__VER__ / 1000) % 1000), \
                       (__VER__ % 1000))
#else
#define VSL_IAR_VERSION VSL_VERSION_ENCODE(VER / 100, __VER__ % 100, 0)
#endif
#endif

#if defined(VSL_IAR_VERSION)
#define VSL_IAR_VERSION_CHECK(major, minor, patch) \
    (VSL_IAR_VERSION >= VSL_VERSION_ENCODE(major, minor, patch))
#else
#define VSL_IAR_VERSION_CHECK(major, minor, patch) (0)
#endif

#if defined(VSL_GNUC_VERSION) && !defined(__clang) && !defined(VSL_ARM_VERSION)
#define VSL_GCC_VERSION VSL_GNUC_VERSION
#endif

#if defined(VSL_GCC_VERSION)
#define VSL_GCC_VERSION_CHECK(major, minor, patch) \
    (VSL_GCC_VERSION >= VSL_VERSION_ENCODE(major, minor, patch))
#else
#define VSL_GCC_VERSION_CHECK(major, minor, patch) (0)
#endif

#if defined(__cplusplus) && (__cplusplus >= 201402L)
#define VSL_DEPRECATED(since) [[deprecated("Since " #since)]]
#define VSL_DEPRECATED_FOR(since, replacement) \
    [[deprecated("Since " #since "; use " #replacement)]]
#elif _MSC_VER >= 1400
#define VSL_DEPRECATED(since) __declspec(deprecated("Since " #since))
#define VSL_DEPRECATED_FOR(since, replacement) \
    __declspec(deprecated("Since " #since "; use " #replacement))
#elif _MSC_VER >= 1310
#define VSL_DEPRECATED(since) _declspec(deprecated)
#define VSL_DEPRECATED_FOR(since, replacement) __declspec(deprecated)
#elif VSL_IAR_VERSION_CHECK(8, 0, 0)
#define VSL_DEPRECATED(since) _Pragma("deprecated")
#define VSL_DEPRECATED_FOR(since, replacement) _Pragma("deprecated")
#elif defined(_GHS_MULTI)
#define VSL_DEPRECATED(since)
#define VSL_DEPRECATED_FOR(since, replacement)
#else
#define VSL_DEPRECATED(since) __attribute__((__deprecated__("Since " #since)))
#define VSL_DEPRECATED_FOR(since, replacement) \
    __attribute__((__deprecated__("Since " #since "; use " #replacement)))
#endif

#if VSL_GCC_VERSION_CHECK(4, 3, 0)
#define VSL_UNAVAILABLE(available_since) \
    __attribute__((__warning__("Not available until " #available_since)))
#else
#define VSL_UNAVAILABLE(available_since)
#endif

#if defined(__cplusplus) && (__cplusplus >= 201703L)
#define VSL_WARN_UNUSED_RESULT [[nodiscard]]
#elif defined(_Check_return_) /* SAL */
#define VSL_WARN_UNUSED_RESULT _Check_return_
#else
#define VSL_WARN_UNUSED_RESULT __attribute__((__warn_unused_result__))
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#define VSL_PRIVATE
#define VSL_PUBLIC __declspec(dllexport)
#define VSL_IMPORT __declspec(dllimport)
#else
#define VSL_PRIVATE __attribute__((__visibility__("hidden")))
#define VSL_PUBLIC __attribute__((__visibility__("default")))
#define VSL_IMPORT extern
#endif

#if !defined(__cplusplus) &&                                         \
    ((defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)) || \
     defined(_Static_assert))
#define VSL_STATIC_ASSERT(expr, message) _Static_assert(expr, message)
#elif (defined(__cplusplus) && (__cplusplus >= 201703L)) || (_MSC_VER >= 1600)
#define VSL_STATIC_ASSERT(expr, message) static_assert(expr, message)
#elif defined(__cplusplus) && (__cplusplus >= 201103L)
#define VSL_STATIC_ASSERT(expr, message) static_assert(expr)
#else
#define VSL_STATIC_ASSERT(expr, message)
#endif

#ifdef VSL_API_STATIC
#define VSL_API
#else
#ifdef VSL_API_EXPORT
#define VSL_API VSL_PUBLIC
#else
#define VSL_API VSL_IMPORT
#endif
#endif

#define VSL_VERSION_1_0 VSL_VERSION_ENCODE(1, 0, 0)
#define VSL_VERSION_1_1 VSL_VERSION_ENCODE(1, 1, 0)
#define VSL_VERSION_1_2 VSL_VERSION_ENCODE(1, 2, 0)
#define VSL_VERSION_1_3 VSL_VERSION_ENCODE(1, 3, 0)
#define VSL_VERSION_1_4 VSL_VERSION_ENCODE(1, 4, 0)
#define VSL_VERSION_2_0 VSL_VERSION_ENCODE(2, 0, 0)
#define VSL_VERSION_2_1 VSL_VERSION_ENCODE(2, 1, 0)
#define VSL_VERSION_2_2 VSL_VERSION_ENCODE(2, 2, 0)
#define VSL_VERSION_2_4 VSL_VERSION_ENCODE(2, 4, 0)
#define VSL_VERSION_2_5 VSL_VERSION_ENCODE(2, 5, 0)
#define VSL_VERSION_2_6 VSL_VERSION_ENCODE(2, 6, 0)

#ifndef VSL_TARGET_VERSION
#define VSL_TARGET_VERSION VSL_VERSION_2_2
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(1, 0, 0)
#define VSL_AVAILABLE_SINCE_1_0 VSL_UNAVAILABLE(1.0)
#define VSL_DEPRECATED_SINCE_1_0
#define VSL_DEPRECATED_SINCE_1_0_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_1_0
#define VSL_DEPRECATED_SINCE_1_0 VSL_DEPRECATED(1.0)
#define VSL_DEPRECATED_SINCE_1_0_FOR(replacement) \
    VSL_DEPRECATED_FOR(1.0, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(1, 1, 0)
#define VSL_AVAILABLE_SINCE_1_1 VSL_UNAVAILABLE(1.1)
#define VSL_DEPRECATED_SINCE_1_1
#define VSL_DEPRECATED_SINCE_1_1_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_1_1
#define VSL_DEPRECATED_SINCE_1_1 VSL_DEPRECATED(1.1)
#define VSL_DEPRECATED_SINCE_1_1_FOR(replacement) \
    VSL_DEPRECATED_FOR(1.1, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(1, 2, 0)
#define VSL_AVAILABLE_SINCE_1_2 VSL_UNAVAILABLE(1.2)
#define VSL_DEPRECATED_SINCE_1_2
#define VSL_DEPRECATED_SINCE_1_2_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_1_2
#define VSL_DEPRECATED_SINCE_1_2 VSL_DEPRECATED(1.2)
#define VSL_DEPRECATED_SINCE_1_2_FOR(replacement) \
    VSL_DEPRECATED_FOR(1.2, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(1, 3, 0)
#define VSL_AVAILABLE_SINCE_1_3 VSL_UNAVAILABLE(1.3)
#define VSL_DEPRECATED_SINCE_1_3
#define VSL_DEPRECATED_SINCE_1_3_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_1_3
#define VSL_DEPRECATED_SINCE_1_3 VSL_DEPRECATED(1.3)
#define VSL_DEPRECATED_SINCE_1_3_FOR(replacement) \
    VSL_DEPRECATED_FOR(1.3, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(1, 4, 0)
#define VSL_AVAILABLE_SINCE_1_4 VSL_UNAVAILABLE(1.4)
#define VSL_DEPRECATED_SINCE_1_4
#define VSL_DEPRECATED_SINCE_1_4_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_1_4
#define VSL_DEPRECATED_SINCE_1_4 VSL_DEPRECATED(1.4)
#define VSL_DEPRECATED_SINCE_1_4_FOR(replacement) \
    VSL_DEPRECATED_FOR(1.4, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(2, 0, 0)
#define VSL_AVAILABLE_SINCE_2_0 VSL_UNAVAILABLE(2.0)
#define VSL_DEPRECATED_SINCE_2_0
#define VSL_DEPRECATED_SINCE_2_0_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_2_0
#define VSL_DEPRECATED_SINCE_2_0 VSL_DEPRECATED(2.0)
#define VSL_DEPRECATED_SINCE_2_0_FOR(replacement) \
    VSL_DEPRECATED_FOR(2.0, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(2, 1, 0)
#define VSL_AVAILABLE_SINCE_2_1 VSL_UNAVAILABLE(2.1)
#define VSL_DEPRECATED_SINCE_2_1
#define VSL_DEPRECATED_SINCE_2_1_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_2_1
#define VSL_DEPRECATED_SINCE_2_1 VSL_DEPRECATED(2.1)
#define VSL_DEPRECATED_SINCE_2_1_FOR(replacement) \
    VSL_DEPRECATED_FOR(2.1, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(2, 2, 0)
#define VSL_AVAILABLE_SINCE_2_2 VSL_UNAVAILABLE(2.2)
#define VSL_DEPRECATED_SINCE_2_2
#define VSL_DEPRECATED_SINCE_2_2_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_2_2
#define VSL_DEPRECATED_SINCE_2_2 VSL_DEPRECATED(2.2)
#define VSL_DEPRECATED_SINCE_2_2_FOR(replacement) \
    VSL_DEPRECATED_FOR(2.2, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(2, 4, 0)
#define VSL_AVAILABLE_SINCE_2_4 VSL_UNAVAILABLE(2.4)
#define VSL_DEPRECATED_SINCE_2_4
#define VSL_DEPRECATED_SINCE_2_4_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_2_4
#define VSL_DEPRECATED_SINCE_2_4 VSL_DEPRECATED(2.4)
#define VSL_DEPRECATED_SINCE_2_4_FOR(replacement) \
    VSL_DEPRECATED_FOR(2.4, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(2, 5, 0)
#define VSL_AVAILABLE_SINCE_2_5 VSL_UNAVAILABLE(2.5)
#define VSL_DEPRECATED_SINCE_2_5
#define VSL_DEPRECATED_SINCE_2_5_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_2_5
#define VSL_DEPRECATED_SINCE_2_5 VSL_DEPRECATED(2.5)
#define VSL_DEPRECATED_SINCE_2_5_FOR(replacement) \
    VSL_DEPRECATED_FOR(2.5, replacement)
#endif

#if VSL_TARGET_VERSION < VSL_VERSION_ENCODE(2, 6, 0)
#define VSL_AVAILABLE_SINCE_2_6 VSL_UNAVAILABLE(2.6)
#define VSL_DEPRECATED_SINCE_2_6
#define VSL_DEPRECATED_SINCE_2_6_FOR(replacement)
#else
#define VSL_AVAILABLE_SINCE_2_6
#define VSL_DEPRECATED_SINCE_2_6 VSL_DEPRECATED(2.6)
#define VSL_DEPRECATED_SINCE_2_6_FOR(replacement) \
    VSL_DEPRECATED_FOR(2.6, replacement)
#endif

#define VSL_FOURCC(a, b, c, d)                                         \
    ((uint32_t) (a) | ((uint32_t) (b) << 8) | ((uint32_t) (c) << 16) | \
     ((uint32_t) (d) << 24))

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @struct VSLHost
 * @brief The VSLHost object manages a connection point at the user-defined path
 * and allows frames to be registered for client use.
 */
typedef struct vsl_host VSLHost;

/**
 * @struct VSLClient
 * @brief The VSLClient object manages a single connection to a VSLHost.
 */
typedef struct vsl_client VSLClient;

/**
 * @struct VSLFrame
 * @brief The VSLFrame object represents a single video frame from either the
 * host or client perspective.  Certain API are only available to the host or
 * client.
 */
typedef struct vsl_frame VSLFrame;

/**
 * @struct VSLEncoder
 * @brief The VSLEncoder object represents encoder instance.
 *
 */
typedef struct vsl_encoder VSLEncoder;

/**
 * @struct VSLDecoder
 * @brief The VSLDecoder object represents decoder instance.
 *
 */
typedef struct vsl_decoder VSLDecoder;

/**
 * The VSLRect structure represents a rectangle region of a frame and is used to
 * define cropping regions for sub-frames.
 */
typedef struct vsl_rect {
    /**
     * The left-most pixel offset for the rectangle.
     */
    int x;
    /**
     * The top-most pixel offset for the rectangle.
     */
    int y;
    /**
     * The width in pixels of the rectangle.  The end position is x+width.
     */
    int width;
    /**
     * The height in pixels of the rectangle.  The end position is y+height.
     */
    int height;
} VSLRect;

/**
 * Encoder profile defining target bitrate for video encoding.
 *
 * These profiles provide a convenient way to specify encoding quality/bitrate
 * tradeoffs. Higher bitrates produce better quality at the cost of larger file
 * sizes and potentially higher CPU/power consumption.
 *
 * @note The actual quality-to-bitrate ratio depends on the codec (H.264 vs
 * H.265), encoder implementation, and content complexity.
 */
typedef enum vsl_encode_profile {
    /**
     * Automatic bitrate selection.
     *
     * The V4L2 backend scales the bitrate with resolution and frame rate,
     * about 10000 kbps at 1080p30. The Hantro backend uses the encoder
     * default, also about 10000 kbps on i.MX8M Plus. Use this for
     * general-purpose encoding when specific bitrate control is not required.
     */
    VSL_ENCODE_PROFILE_AUTO,

    /**
     * 5 Mbps target bitrate.
     *
     * Suitable for moderate quality 1080p video or high quality 720p.
     */
    VSL_ENCODE_PROFILE_5000_KBPS,

    /**
     * 25 Mbps target bitrate.
     *
     * Suitable for high quality 1080p video or moderate quality 4K.
     */
    VSL_ENCODE_PROFILE_25000_KBPS,

    /**
     * 50 Mbps target bitrate.
     *
     * Suitable for very high quality 1080p or high quality 4K video.
     */
    VSL_ENCODE_PROFILE_50000_KBPS,

    /**
     * 100 Mbps target bitrate.
     *
     * Suitable for maximum quality 4K video or when preserving fine details
     * is critical. May stress storage and network bandwidth.
     */
    VSL_ENCODE_PROFILE_100000_KBPS,
} VSLEncoderProfile;

/**
 * Video codec type for hardware decoder.
 *
 * Specifies which video compression standard to use for decoding.
 * Both codecs are supported via Hantro VPU hardware acceleration on i.MX8.
 */
typedef enum {
    /**
     * H.264/AVC (Advanced Video Coding) codec.
     *
     * Widely supported standard (ISO/IEC 14496-10, ITU-T H.264) with good
     * compression and compatibility. Recommended for maximum device
     * compatibility.
     */
    VSL_DEC_H264,

    /**
     * H.265/HEVC (High Efficiency Video Coding) codec.
     *
     * Next-generation standard (ISO/IEC 23008-2, ITU-T H.265) providing
     * approximately 50% better compression than H.264 at equivalent quality.
     * Recommended when bandwidth/storage are constrained and decoder support
     * is confirmed.
     */
    VSL_DEC_HEVC,
} VSLDecoderCodec;

/**
 * Codec backend selection for encoder/decoder.
 *
 * Allows selection between V4L2 kernel driver and Hantro user-space
 * library (libcodec.so) backends. Use with vsl_decoder_create_ex() and
 * vsl_encoder_create_ex() for explicit backend control.
 *
 * The VSL_CODEC_BACKEND environment variable can override the AUTO selection:
 * - "hantro" - Force Hantro backend even if V4L2 available
 * - "v4l2"   - Force V4L2 backend (fail if unavailable)
 * - "auto"   - Auto-detect (default)
 *
 * @since 2.0
 */
typedef enum {
    /**
     * Auto-detect best available backend.
     *
     * Selection priority:
     * 1. Check VSL_CODEC_BACKEND environment variable
     * 2. Prefer V4L2 if device available and has M2M capability
     * 3. Fall back to Hantro if V4L2 unavailable
     * 4. Fail if no backend available
     */
    VSL_CODEC_BACKEND_AUTO = 0,

    /**
     * Force Hantro/libcodec.so backend.
     *
     * Uses the proprietary VPU wrapper library. May be needed for:
     * - Systems without V4L2 codec driver
     * - Testing/debugging Hantro-specific behavior
     * - Compatibility with older configurations
     */
    VSL_CODEC_BACKEND_HANTRO = 1,

    /**
     * Force V4L2 kernel driver backend.
     *
     * Uses the V4L2 mem2mem driver (vsi_v4l2 on i.MX 8M Plus, wave6 on
     * i.MX 95). The library auto-detects single-plane M2M vs MPLANE M2M
     * at device open time. Provides:
     * - 37-56x faster decode performance (vs Hantro libcodec.so)
     * - Stable encoder (vs crashing libcodec.so)
     * - Standard Linux API
     */
    VSL_CODEC_BACKEND_V4L2 = 2,
} VSLCodecBackend;

/**
 * Function pointer definition which will be called as part of
 * @ref vsl_frame_unregister.  This is typically used to free resources
 * associated with the frame on either client or host side.
 */
typedef void (*vsl_frame_cleanup)(VSLFrame* frame);

/**
 * Returns the VideoStream Library version string.
 *
 * @return Version string in "MAJOR.MINOR.PATCH" format (e.g., "1.5.4")
 * @since 1.0
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
const char*
vsl_version();

/**
 * Returns the current timestamp in nanoseconds.
 *
 * Uses monotonic clock (CLOCK_MONOTONIC) for consistent timing across the
 * system. This timestamp is used for frame timing and synchronization.
 *
 * @return Current time in nanoseconds since an unspecified starting point
 * @since 1.0
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int64_t
vsl_timestamp();

/**
 * Creates a host on the requested path for inter-process frame sharing.
 *
 * The host manages a UNIX domain socket at the specified path and accepts
 * connections from clients. Frames posted to the host are broadcast to all
 * connected clients.
 *
 * @param path UNIX socket path (filesystem or abstract). If path starts with
 *             '/' it creates a filesystem socket, otherwise an abstract socket.
 * @return Pointer to VSLHost object on success, NULL on failure (sets errno)
 * @since 1.0
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
VSLHost*
vsl_host_init(const char* path);

/**
 * Releases the host, disconnecting all clients and releasing any allocated
 * memory.
 *
 * Closes the UNIX socket, disconnects all clients, and frees all resources
 * associated with the host. Any posted frames are released.
 *
 * @param host The host to release
 * @since 1.0
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void
vsl_host_release(VSLHost* host);

/**
 * Returns the bound path of the host.
 *
 * @param host The host instance
 * @return UNIX socket path string (owned by host, do not free)
 * @since 1.0
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
const char*
vsl_host_path(const VSLHost* host);

/**
 * Polls the list of available connections for activity.
 *
 * Waits for socket activity (new connections or client messages) using poll().
 * Should be called in a loop before vsl_host_process(). Note frames are only
 * expired by vsl_host_process(), so the wait parameter should be no greater
 * than the desired frame expiration time to ensure timely cleanup.
 *
 * @param host The host instance
 * @param wait Timeout in milliseconds. If >0, poll waits up to this duration.
 *             If 0, returns immediately. If <0, waits indefinitely.
 * @return Number of sockets with activity, 0 on timeout, -1 on error (sets
 * errno)
 * @since 1.0
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_host_poll(VSLHost* host, int64_t wait);

/**
 * Services a single client socket.
 *
 * Processes messages from a specific client socket. Does not accept new
 * connections - use vsl_host_process() for that. Useful when you need to
 * track errors for individual clients.
 *
 * @param host The host instance
 * @param sock The client socket file descriptor to service
 * @return 0 on success, -1 on error (sets errno, EPIPE if client disconnected)
 * @since 1.0
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_host_service(VSLHost* host, int sock);

/**
 * Process host tasks: expire old frames and service one client connection.
 *
 * First expires frames past their lifetime, then services the first available
 * connection (accepting new clients or processing client messages). Should be
 * called in a loop, typically after vsl_host_poll() indicates activity.
 *
 * @param host The host instance
 * @return 0 on success, -1 on error (sets errno, ETIMEDOUT if no activity)
 * @since 1.0
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_host_process(VSLHost* host);

/**
 * Request a copy of the sockets managed by the host.
 *
 * Returns socket file descriptors for the host's listening socket and all
 * connected client sockets. The first socket is always the listening socket.
 * The array should be refreshed frequently as sockets may become stale.
 *
 * Thread-safe: allows one thread to use sockets for messaging while another
 * polls for reads.
 *
 * @param host The host instance
 * @param n_sockets Size of the sockets array buffer
 * @param sockets Buffer to receive socket file descriptors
 * @param max_sockets If provided, populated with n_clients+1 (total sockets)
 * @return 0 on success, -1 on error (sets errno to ENOBUFS if buffer too small)
 * @since 1.0
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_host_sockets(VSLHost* host,
                 size_t   n_sockets,
                 int*     sockets,
                 size_t*  max_sockets);

/**
 * Registers the frame with the host and publishes it to subscribers.
 *
 * Transfers ownership of the frame to the host. The frame is broadcast to all
 * connected clients and will be automatically released when it expires. Do not
 * call vsl_frame_release() on frames posted to the host.
 *
 * @param host The host instance
 * @param frame Frame to post (ownership transferred to host)
 * @param expires Expiration time in nanoseconds (absolute, from
 * vsl_timestamp())
 * @param duration Frame duration in nanoseconds (-1 if unknown)
 * @param pts Presentation timestamp in nanoseconds (-1 if unknown)
 * @param dts Decode timestamp in nanoseconds (-1 if unknown)
 * @return 0 on success, -1 on error (sets errno)
 * @since 1.3
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_host_post(VSLHost*  host,
              VSLFrame* frame,
              int64_t   expires,
              int64_t   duration,
              int64_t   pts,
              int64_t   dts);

/**
 * Drops the frame from the host.
 *
 * Removes the host association of the frame and returns ownership to the
 * caller. Can be used to cancel a previously posted frame before it expires.
 *
 * @param host The host instance
 * @param frame Frame to drop from host
 * @return 0 on success, -1 on error (sets errno)
 * @since 1.3
 * @memberof VSLHost
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_host_drop(VSLHost* host, VSLFrame* frame);

/**
 * Creates a client and connects to the host at the provided path.
 *
 * Establishes a connection to a VSLHost via UNIX domain socket. The client
 * can receive frames broadcast by the host.
 *
 * @param path UNIX socket path matching the host's path
 * @param userptr Optional user data pointer (retrievable via
 * vsl_client_userptr)
 * @param reconnect If true, automatically reconnect if connection is lost
 * @return Pointer to VSLClient object on success, NULL on failure (sets errno)
 * @since 1.0
 * @memberof VSLClient
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
VSLClient*
vsl_client_init(const char* path, void* userptr, bool reconnect);

/**
 * Releases the client, disconnecting from the host and releasing allocated
 * memory.
 *
 * Closes the socket connection, which releases the client's locks on the
 * host, and frees all resources. Frames returned by vsl_frame_wait() stay
 * valid for vsl_frame_release(); their data must not be used afterwards. Not
 * thread-safe - use vsl_client_disconnect() for thread-safe disconnection
 * before calling this.
 *
 * @param client The client to release
 * @since 1.0
 * @memberof VSLClient
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void
vsl_client_release(VSLClient* client);

/**
 * Disconnects from the VSLHost and stops the calls in progress on the client,
 * including reconnection attempts.
 *
 * Thread-safe disconnect operation. Should be called before
 * vsl_client_release() when shutting down a client session from a different
 * thread. A vsl_frame_wait(), vsl_frame_trylock() or vsl_frame_unlock() in
 * progress on another thread returns promptly with errno set to ECANCELED;
 * disconnect returns once that call has released the client. Closing the
 * connection releases the client's locks on the host. A later
 * vsl_frame_wait() connects again, retrying as set by the reconnect argument
 * of vsl_client_init().
 *
 * @param client The client to disconnect
 * @since 1.1
 * @memberof VSLClient
 */
VSL_AVAILABLE_SINCE_1_1
VSL_API
void
vsl_client_disconnect(VSLClient* client);

/**
 * Returns the optional userptr associated with this client connection.
 *
 * @param client The client instance
 * @return User pointer provided to vsl_client_init(), or NULL if none
 * @since 1.0
 * @memberof VSLClient
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void*
vsl_client_userptr(VSLClient* client);

/**
 * Returns the path on which the client has connected to the host.
 *
 * @param client The client instance
 * @return UNIX socket path string (owned by client, do not free)
 * @since 1.0
 * @memberof VSLClient
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
const char*
vsl_client_path(const VSLClient* client);

/**
 * Sets how long the client waits on the host.
 *
 * The timeout bounds:
 * - each wait by vsl_frame_wait() for the next message; messages it skips
 *   restart it
 * - vsl_frame_wait() retrying the connection with reconnection enabled while
 *   the host is unreachable
 * - the wait by vsl_frame_trylock(), vsl_frame_unlock() and
 *   vsl_frame_release() for the host's reply
 *
 * When it expires the call fails with errno set to ETIMEDOUT and the client
 * stays connected. A new value applies to calls that start after this one.
 * Thread-safe.
 *
 * @param client The client instance
 * @param timeout Timeout in seconds, rounded up to whole milliseconds. 0
 *                checks for a pending message without blocking. Negative or
 *                NaN selects the default of 1 second.
 * @since 1.0
 * @memberof VSLClient
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void
vsl_client_set_timeout(VSLClient* client, float timeout);

/**
 * Creates and posts the video frame along with optional user pointer to any
 * arbitrary data.  Typically it would be used for holding a reference to
 * the host's view of the frame handle.
 *
 * @deprecated The vsl_frame_register function is deprecated in favour of using
 * the @ref vsl_frame_init(), @ref vsl_frame_alloc() or @ref vsl_frame_attach(),
 * and @ref vsl_host_post() functions which separate frame creation from posting
 * to the host for publishing to subscribers.
 *
 * @note A frame created through this function is owned by the host and should
 * not have @ref vsl_frame_release called on it.  This will be managed by the
 * host on frame expiry.
 *
 * @memberof VSLFrame
 */
VSL_DEPRECATED_SINCE_1_3
VSL_AVAILABLE_SINCE_1_0
VSL_API
VSLFrame*
vsl_frame_register(VSLHost*          host,
                   int64_t           serial,
                   int               handle,
                   int               width,
                   int               height,
                   uint32_t          fourcc,
                   size_t            size,
                   size_t            offset,
                   int64_t           expires,
                   int64_t           duration,
                   int64_t           pts,
                   int64_t           dts,
                   vsl_frame_cleanup cleanup,
                   void*             userptr);

/**
 * Initializes a VSLFrame without underlying frame buffer.
 *
 * Creates a frame descriptor with specified dimensions and format. To allocate
 * backing memory, call vsl_frame_alloc(). To attach existing memory (e.g.,
 * DmaBuf from camera), call vsl_frame_attach().
 *
 * @param width Frame width in pixels
 * @param height Frame height in pixels
 * @param stride Row stride in bytes (0 to auto-calculate from width)
 * @param fourcc Pixel format as FOURCC code (e.g., VSL_FOURCC('N','V','1','2'))
 * @param userptr Optional user data pointer
 * @param cleanup Optional cleanup callback invoked on vsl_frame_release()
 * @return Pointer to VSLFrame object, or NULL on failure
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
VSLFrame*
vsl_frame_init(uint32_t          width,
               uint32_t          height,
               uint32_t          stride,
               uint32_t          fourcc,
               void*             userptr,
               vsl_frame_cleanup cleanup);

/**
 * Allocates the underlying memory for the frame.
 *
 * Prefers DmaBuf allocation for zero-copy, falling back to POSIX shared memory
 * if DmaBuf unavailable. If path is provided, it determines allocation type:
 * - NULL: Try DmaBuf first, fallback to shared memory
 * - Starts with "/dev": Use DmaBuf heap device at this path
 * - Other paths: Use shared memory at this path
 *
 * Allocates height*stride bytes. For compressed formats (JPEG, H.264), the
 * actual data size may be smaller. Use vsl_frame_copy() return value to get
 * actual compressed size.
 *
 * @param frame Frame to allocate memory for
 * @param path Optional allocation path (NULL for auto, /dev/... for DmaBuf
 * heap)
 * @return 0 on success, -1 on failure (sets errno)
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_frame_alloc(VSLFrame* frame, const char* path);

/**
 * Frees the allocated buffer for this frame.
 *
 * Releases the underlying memory (DmaBuf or shared memory) but does not
 * destroy the frame object. Use vsl_frame_release() to destroy the frame.
 *
 * @param frame Frame whose buffer should be freed
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
void
vsl_frame_unalloc(VSLFrame* frame);

/**
 * Attach the provided file descriptor to the VSLFrame.
 *
 * Associates an existing buffer (typically DmaBuf from camera or hardware
 * accelerator) with the frame. The frame does not take ownership of the FD.
 *
 * @param frame Frame to attach buffer to
 * @param fd File descriptor (typically DmaBuf) to attach
 * @param size Buffer size in bytes (0 to use stride*height)
 * @param offset Byte offset to frame data start (must provide size if offset>0)
 * @return 0 on success, -1 on failure (sets errno)
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_frame_attach(VSLFrame* frame, int fd, size_t size, size_t offset);

/**
 * Returns the path to the underlying VSLFrame buffer.
 *
 * Returns the filesystem path for shared memory buffers or DmaBuf heap devices.
 * Not available for externally created DmaBufs (e.g., from camera driver).
 *
 * @warning Not thread-safe. Use the returned string immediately.
 *
 * @param frame The frame instance
 * @return Buffer path string (owned by frame), or NULL if unavailable
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
const char*
vsl_frame_path(const VSLFrame* frame);

/**
 * Unregisters the frame, removing it from the host pool.
 *
 * @deprecated Use vsl_frame_release() instead, which handles cleanup properly.
 *
 * @param frame Frame to unregister
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_DEPRECATED_SINCE_1_3_FOR(vsl_frame_release)
VSL_AVAILABLE_SINCE_1_0
VSL_API
void
vsl_frame_unregister(VSLFrame* frame);

/**
 * Copy the source frame into the target frame, with optional source crop.
 *
 * Handles format conversion, rescaling, and cropping using hardware
 * acceleration when available (G2D on i.MX8). Both frames can be host or client
 * frames. Automatically locks frames during copy (safe for free-standing frames
 * too).
 *
 * Copy sequence: 1) Crop source, 2) Convert format, 3) Scale to target size.
 *
 * @warning Copying to/from a posted frame may cause visual tearing.
 *
 * @param target Destination frame (receives copied data)
 * @param source Source frame to copy from
 * @param crop Optional crop region in source coordinates (NULL for full frame)
 * @return Number of bytes copied on success, -1 on failure (sets errno)
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_frame_copy(VSLFrame* target, VSLFrame* source, const VSLRect* crop);

/**
 * Returns the user pointer associated with this frame.
 *
 * @param frame The frame instance
 * @return User pointer provided to vsl_frame_init(), or NULL if none
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void*
vsl_frame_userptr(VSLFrame* frame);

/**
 * Associate userptr with this frame.
 *
 * Sets or updates the user data pointer for this frame.
 *
 * @param frame The frame instance
 * @param userptr User data pointer to associate with frame
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void
vsl_frame_set_userptr(VSLFrame* frame, void* userptr);

/**
 * Waits for a frame to arrive and returns a new frame object.
 *
 * Blocks until the host broadcasts a new frame. Frames with timestamp less
 * than 'until' are ignored (useful for skipping old frames after a pause),
 * as are frames that have already expired.
 *
 * Caller must lock the frame (vsl_frame_trylock) before accessing data,
 * then unlock and release when done.
 *
 * @param client The client instance
 * @param until Minimum timestamp in nanoseconds (0 to accept next frame)
 * @return Pointer to VSLFrame object, or NULL on error with errno set to:
 *         - ETIMEDOUT: no message arrived from the host within the client
 *           timeout (see vsl_client_set_timeout()), or, with reconnection
 *           enabled, the host stayed unreachable for that long; the client
 *           remains usable
 *         - ECANCELED: vsl_client_disconnect() was called during the wait
 *         - ECONNREFUSED: the host could not be reached and reconnection is
 *           disabled
 *         - ECONNRESET: the host closed the connection and reconnection is
 *           disabled
 *         - EINVAL: @p client is NULL
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
VSLFrame*
vsl_frame_wait(VSLClient* client, int64_t until);

/**
 * Releases the frame, performing required cleanup.
 *
 * Unmaps memory if mapped. If frame was posted to a host, removes it. For a
 * frame from vsl_frame_wait() that the client has locked, unlocks it, waiting
 * for the host's reply within the client timeout; when the unlock cannot be
 * sent, closes the client's connection, which releases its locks on the host.
 * Invokes cleanup callback if registered. A frame from a client that has
 * been released with vsl_client_release() can still be released.
 *
 * @param frame Frame to release
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void
vsl_frame_release(VSLFrame* frame);

/**
 * Attempts to lock the video frame.
 *
 * Locks the frame for exclusive access (prevents host from releasing it).
 * Must be called before accessing frame data from a client. For a frame from
 * vsl_frame_wait(), sends the request to the host and waits for its reply
 * within the client timeout (see vsl_client_set_timeout()). Frames the host
 * sends meanwhile are kept for the next vsl_frame_wait(). Locking a frame the
 * client already holds succeeds without taking a second lock.
 *
 * @param frame Frame to lock
 * @return 0 when the host granted the lock, or -1 with errno set to:
 *         - ESTALE: the host has already released the frame, or the client
 *           has connected again since the frame arrived
 *         - ENOLCK: the client holds the maximum number of locked frames
 *         - ETIMEDOUT: no reply within the client timeout; if the host grants
 *           the lock later, vsl_frame_unlock() or vsl_frame_release() releases
 *           it
 *         - ECANCELED: vsl_client_disconnect() was called during the call
 *         - ENOTCONN: the client is not connected
 *         - ECONNRESET or EPIPE: the connection was lost, or the client
 *           closed it because the host left its requests unanswered; the
 *           client's locks are released and the next vsl_frame_wait()
 *           connects again
 *         - EINVAL: @p frame is NULL or not from a client
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_frame_trylock(VSLFrame* frame);

/**
 * Attempts to unlock the video frame.
 *
 * Releases the lock acquired by vsl_frame_trylock(), allowing the host to
 * release the frame when it expires. For a frame from vsl_frame_wait(), waits
 * for the host's reply within the client timeout. Also unmaps the frame.
 *
 * @param frame Frame to unlock
 * @return 0 on success, when the client holds no lock on the frame or when the
 *         frame has no client, or -1 with errno set as for
 *         vsl_frame_trylock(), or EBADMSG when the host rejected the
 *         request
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_frame_unlock(VSLFrame* frame);

/**
 * Returns the serial frame count of the video frame.
 *
 * Frame serial is a monotonically increasing counter assigned by the host
 * when frames are registered. Does not necessarily equal camera frame number.
 *
 * @param frame The frame instance
 * @return Frame serial number (starts at 1)
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int64_t
vsl_frame_serial(const VSLFrame* frame);

/**
 * Returns the timestamp for this frame in nanoseconds.
 *
 * Timestamp from vsl_timestamp() when frame was registered with host.
 * Uses monotonic clock for consistent timing.
 *
 * @param frame The frame instance
 * @return Frame timestamp in nanoseconds
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int64_t
vsl_frame_timestamp(const VSLFrame* frame);

/**
 * Returns the duration for this frame in nanoseconds.
 *
 * Frame duration indicates how long this frame should be displayed.
 * May be -1 if unknown or not applicable.
 *
 * @param frame The frame instance
 * @return Frame duration in nanoseconds, or -1 if unknown
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int64_t
vsl_frame_duration(const VSLFrame* frame);

/**
 * Returns the presentation timestamp for this frame in nanoseconds.
 *
 * PTS indicates when this frame should be presented/displayed in a stream.
 * May be -1 if unknown or not applicable.
 *
 * @param frame The frame instance
 * @return Presentation timestamp in nanoseconds, or -1 if unknown
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int64_t
vsl_frame_pts(const VSLFrame* frame);

/**
 * Returns the decode timestamp for this frame in nanoseconds.
 *
 * DTS indicates when this frame should be decoded in a stream (important for
 * B-frames in video codecs). May be -1 if unknown or not applicable.
 *
 * @param frame The frame instance
 * @return Decode timestamp in nanoseconds, or -1 if unknown
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int64_t
vsl_frame_dts(const VSLFrame* frame);

/**
 * Returns the expiration time for this frame in nanoseconds.
 *
 * Absolute timestamp (from vsl_timestamp()) when this frame will be expired
 * by the host. Clients should lock frames before this time.
 *
 * @param frame The frame instance
 * @return Expiration timestamp in nanoseconds
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int64_t
vsl_frame_expires(const VSLFrame* frame);

/**
 * Returns the FOURCC code for the video frame.
 *
 * FOURCC identifies the pixel format (e.g., NV12, YUY2, JPEG, H264).
 * Use VSL_FOURCC() macro to create fourcc codes.
 *
 * @param frame The frame instance
 * @return FOURCC code as uint32_t
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
uint32_t
vsl_frame_fourcc(const VSLFrame* frame);

/**
 * Returns the width in pixels of the video frame.
 *
 * @param frame The frame instance
 * @return Frame width in pixels
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_frame_width(const VSLFrame* frame);

/**
 * Returns the height in pixels of the video frame.
 *
 * @param frame The frame instance
 * @return Frame height in pixels
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_frame_height(const VSLFrame* frame);

/**
 * Returns the stride in bytes of the video frame.
 *
 * Stride is the number of bytes from the start of one row to the next.
 * May be larger than width*bytes_per_pixel due to alignment requirements.
 *
 * @param frame The frame instance
 * @return Row stride in bytes
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_frame_stride(const VSLFrame* frame);

/**
 * Returns the size in bytes of the video frame buffer.
 *
 * For uncompressed formats, this is stride*height. For compressed formats
 * (JPEG, H.264), this is the maximum buffer size, not the actual data size.
 *
 * @param frame The frame instance
 * @return Buffer size in bytes
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_frame_size(const VSLFrame* frame);

/**
 * Returns the file descriptor for this frame.
 *
 * Returns the DmaBuf or shared memory file descriptor used for zero-copy
 * sharing. Returns -1 if no file descriptor is associated (e.g., CPU-only
 * memory).
 *
 * @param frame The frame instance
 * @return File descriptor, or -1 if none
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
int
vsl_frame_handle(const VSLFrame* frame);

/**
 * Returns the physical address of the frame.
 *
 * Physical address is available for DMA-capable buffers on platforms where
 * the kernel provides physical address translation (some i.MX platforms).
 * Note: This function caches the physical address internally on first call.
 *
 * @param frame The frame instance
 * @return Physical address, or MMAP_FAILED ((intptr_t)-1) if DMA not supported
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
intptr_t
vsl_frame_paddr(VSLFrame* frame);

/**
 * Maps the frame into the process memory space.
 *
 * Creates a memory mapping for CPU access to frame data. Frame must be locked
 * (vsl_frame_trylock) for the duration of the mapping. Call vsl_frame_munmap()
 * when done.
 *
 * @param frame The frame instance
 * @param size Optional pointer to receive mapped size in bytes (may be NULL)
 * @return Pointer to mapped memory, or NULL on failure
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void*
vsl_frame_mmap(VSLFrame* frame, size_t* size);

/**
 * Unmaps the frame from the process memory space.
 *
 * Releases the memory mapping created by vsl_frame_mmap(). Should be called
 * when done accessing frame data.
 *
 * @param frame The frame instance to unmap
 * @since 1.0
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_0
VSL_API
void
vsl_frame_munmap(VSLFrame* frame);

/**
 * Cache synchronization session control for DMA-backed buffers.
 *
 * Controls CPU cache coherency for DMA buffers. Automatically called by
 * mmap/munmap, but can be used manually for in-place frame updates.
 *
 * Call with enable=1 before accessing, enable=0 after modifying.
 * Mode: DMA_BUF_SYNC_READ (CPU reads), DMA_BUF_SYNC_WRITE (CPU writes),
 *       or DMA_BUF_SYNC_RW (both).
 *
 * @param frame The frame object to synchronize
 * @param enable 1 to start sync session, 0 to end it
 * @param mode Sync mode: DMA_BUF_SYNC_READ, DMA_BUF_SYNC_WRITE, or
 * DMA_BUF_SYNC_RW
 * @return 0 on success, -1 on failure (sets errno)
 * @since 1.3
 * @memberof VSLFrame
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_frame_sync(const VSLFrame* frame, int enable, int mode);

/**
 * Returns a fourcc integer code from the string.
 *
 * Converts a 4-character string to FOURCC code. Example: "NV12" ->
 * VSL_FOURCC('N','V','1','2').
 *
 * @param fourcc String containing exactly 4 characters (e.g., "NV12", "YUY2")
 * @return FOURCC code as uint32_t, or 0 if invalid/unsupported
 * @since 1.3
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
uint32_t
vsl_fourcc_from_string(const char* fourcc);

/**
 * @brief Creates VSLEncoder instance
 *
 * @param profile VSLEncoderProfile determining encode quality
 * @param outputFourcc fourcc code defining the codec
 * @param fps output stream fps
 * @return VSLEncoder* new encoder instance
 *
 * Every encoder instance must be released using vsl_encoder_release
 *
 * For Hantro VC8000e encoder initialization is performed when vsl_encode_frame
 * is called for a first time
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
VSLEncoder*
vsl_encoder_create(VSLEncoderProfile profile, uint32_t outputFourcc, int fps);

/**
 * @brief Creates VSLEncoder instance with explicit backend selection
 *
 * Extended version of vsl_encoder_create() that allows selecting a specific
 * codec backend. Use this when you need to force V4L2 or Hantro backend.
 *
 * @param profile VSLEncoderProfile determining encode quality
 * @param outputFourcc fourcc code defining the codec (H264 or HEVC)
 * @param fps output stream fps
 * @param backend Which backend to use (VSL_CODEC_BACKEND_AUTO, _V4L2, _HANTRO)
 * @return VSLEncoder* new encoder instance, or NULL if backend unavailable
 *
 * @since 2.0
 */
VSL_AVAILABLE_SINCE_2_0
VSL_API
VSLEncoder*
vsl_encoder_create_ex(VSLEncoderProfile profile,
                      uint32_t          outputFourcc,
                      int               fps,
                      VSLCodecBackend   backend);

/**
 * @brief Destroys VSLEncoder instance
 *
 * Frees all resources associated with the encoder, including hardware
 * resources. Do not use the encoder after calling this function.
 *
 * @param encoder VSLEncoder instance to destroy
 * @since 1.3
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
void
vsl_encoder_release(VSLEncoder* encoder);

/**
 * @brief Encode frame
 *
 * Encodes the source frame into the destination frame using hardware
 * acceleration (Hantro VPU on i.MX 8M Plus, Wave6 VPU on i.MX 95).
 * First call initializes the encoder with
 * the given parameters. Subsequent calls must use identical source/destination
 * dimensions, formats, and crop region.
 *
 * @param encoder VSLEncoder instance
 * @param source Source frame (raw video data)
 * @param destination Pre-allocated destination frame (receives encoded data)
 * @param cropRegion Optional crop region in source coordinates (NULL for no
 * crop)
 * @param keyframe Optional output: set to 1 if encoded frame is IDR/keyframe,
 *                 0 otherwise. Pass NULL to ignore.
 * @retval 0 on success
 * @retval -1 on failure (check errno for details)
 * @since 1.3
 */

VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_encode_frame(VSLEncoder*    encoder,
                 VSLFrame*      source,
                 VSLFrame*      destination,
                 const VSLRect* cropRegion,
                 int*           keyframe);

/**
 * @brief Creates a new output frame for encoder
 *
 * Allocates a frame suitable for receiving encoded output from
 * vsl_encode_frame(). The frame uses encoder-specific memory for efficient
 * hardware encoding.
 *
 * @param encoder VSLEncoder instance
 * @param width Encoded frame width in pixels (should match encoder source)
 * @param height Encoded frame height in pixels (should match encoder source)
 * @param duration Frame duration in nanoseconds (passed through to output)
 * @param pts Presentation timestamp in nanoseconds (passed through to output)
 * @param dts Decode timestamp in nanoseconds (passed through to output)
 * @return Pointer to VSLFrame for encoded output, or NULL on failure
 * @since 1.3
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
VSLFrame*
vsl_encoder_new_output_frame(const VSLEncoder* encoder,
                             int               width,
                             int               height,
                             int64_t           duration,
                             int64_t           pts,
                             int64_t           dts);

/**
 * @struct vsl_camera_buffer
 * @brief Opaque structure representing a V4L2 camera buffer.
 */
typedef struct vsl_camera_buffer vsl_camera_buffer;

/**
 * @struct VSLCamera
 * @brief Opaque structure representing a V4L2 camera device.
 */
typedef struct vsl_camera vsl_camera;
typedef struct vsl_camera VSLCamera;

/**
 * Opens the camera device specified by filename and allocates device memory.
 *
 * Opens a V4L2 video capture device (e.g., /dev/video0) and prepares it for
 * streaming. The device is not yet configured - call vsl_camera_init_device()
 * next.
 *
 * @param filename V4L2 device path (e.g., "/dev/video0")
 * @return Pointer to vsl_camera context on success, NULL on failure
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
vsl_camera*
vsl_camera_open_device(const char* filename);

/**
 * Initializes the camera device for streaming and allocates camera buffers.
 *
 * Negotiates format with the V4L2 driver. On entry, width/height/fourcc contain
 * desired values (0 for driver default). On success, they're updated with
 * actual negotiated values. Allocates buf_count buffers (updated with actual
 * count).
 *
 * Must be called after vsl_camera_open_device() and before
 * vsl_camera_start_capturing().
 *
 * @param ctx Camera context from vsl_camera_open_device()
 * @param width Pointer to desired/actual width in pixels (0 for default)
 * @param height Pointer to desired/actual height in pixels (0 for default)
 * @param buf_count Pointer to desired/actual buffer count (0 for default)
 * @param fourcc Pointer to desired/actual fourcc format (0 for default)
 * @return 0 on success, -1 on error
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_init_device(vsl_camera* ctx,
                       int*        width,
                       int*        height,
                       int*        buf_count,
                       uint32_t*   fourcc);

/**
 * Requests the camera to mirror the image left-to-right.
 *
 * Uses V4L2_CID_HFLIP control to flip the image horizontally.
 * Not all cameras support this feature.
 *
 * @param ctx Camera context
 * @param mirror true to enable horizontal flip, false to disable
 * @return 0 on success, -1 if driver refused the request
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_mirror(const vsl_camera* ctx, bool mirror);

/**
 * Requests the camera to mirror the image top-to-bottom.
 *
 * Uses V4L2_CID_VFLIP control to flip the image vertically.
 * Not all cameras support this feature.
 *
 * @param ctx Camera context
 * @param mirror true to enable vertical flip, false to disable
 * @return 0 on success, -1 if driver refused the request
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_mirror_v(const vsl_camera* ctx, bool mirror);

/**
 * Starts the camera stream.
 *
 * Begins V4L2 streaming (VIDIOC_STREAMON). Frames can now be captured with
 * vsl_camera_get_data(). Must be called after vsl_camera_init_device().
 *
 * @param ctx Camera context
 * @return 0 on success, -1 on error
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_start_capturing(vsl_camera* ctx);

/**
 * Attempts to read a frame from the camera.
 *
 * Dequeues a filled buffer from the camera driver (VIDIOC_DQBUF). Blocks until
 * a frame is available. Must be called after vsl_camera_start_capturing().
 *
 * After processing, call vsl_camera_release_buffer() to return the buffer to
 * the driver's queue for reuse.
 *
 * @param ctx Camera context
 * @return Pointer to camera buffer, or NULL on timeout/error
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
vsl_camera_buffer*
vsl_camera_get_data(vsl_camera* ctx);

/**
 * Enqueues a buffer to be reused for frame capture.
 *
 * Returns the buffer to the camera driver's queue (VIDIOC_QBUF) so it can be
 * filled with new frame data. Must be called after processing each buffer from
 * vsl_camera_get_data().
 *
 * @param ctx Camera context
 * @param buffer Buffer to release (from vsl_camera_get_data)
 * @return 0 on success, -1 on error
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_release_buffer(vsl_camera* ctx, const vsl_camera_buffer* buffer);

/**
 * Stops the camera stream.
 *
 * Stops V4L2 streaming (VIDIOC_STREAMOFF). No more frames will be captured.
 * Call before vsl_camera_uninit_device() and vsl_camera_close_device().
 *
 * @param ctx Camera context
 * @return 0 on success, -1 on error
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_stop_capturing(const vsl_camera* ctx);

/**
 * Uninitializes the camera buffers and frees the buffer memory.
 *
 * Releases all allocated camera buffers. Ensure the device is not streaming
 * (call vsl_camera_stop_capturing() first).
 *
 * @param ctx Camera context
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
void
vsl_camera_uninit_device(vsl_camera* ctx);

/**
 * Closes the camera device and frees the device memory.
 *
 * Closes the V4L2 device file descriptor and releases all resources.
 * Ensure the device is not streaming (call vsl_camera_stop_capturing() and
 * vsl_camera_uninit_device() first).
 *
 * @param ctx Camera context to close
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
void
vsl_camera_close_device(vsl_camera* ctx);

/**
 * Checks if DmaBuf export is supported on the camera.
 *
 * DmaBuf support allows zero-copy frame sharing with hardware accelerators
 * (VPU, NPU, GPU). Requires V4L2 driver support for VIDIOC_EXPBUF.
 *
 * Must be called after vsl_camera_init_device().
 *
 * @param ctx Camera context
 * @return 1 if DmaBuf supported, 0 if not supported
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_is_dmabuf_supported(const vsl_camera* ctx);

/**
 * Returns the number of buffers queued in the camera driver.
 *
 * Queued buffers are available for the driver to fill with new frames.
 * If count reaches 0, vsl_camera_get_data() will block/timeout waiting for
 * buffers to be released via vsl_camera_release_buffer().
 *
 * @param ctx Camera context
 * @return Number of queued buffers
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_get_queued_buf_count(const vsl_camera* ctx);

/*
 * Camera colorimetry accessors — `vsl_camera_color_space`,
 * `_color_transfer`, `_color_encoding`, `_color_range`.
 *
 * The four accessors that follow return the capture-format colorimetry
 * captured at `vsl_camera_init_device()` time. Values are the raw V4L2
 * UAPI enum constants — `V4L2_COLORSPACE_*`, `V4L2_XFER_FUNC_*`,
 * `V4L2_YCBCR_ENC_*`, `V4L2_QUANTIZATION_*` — from `<linux/videodev2.h>`.
 * The library treats the V4L2 enum set as the canonical colorimetry
 * vocabulary; a future libcamera backend will normalise its
 * `libcamera::ColorSpace` presets into this vocabulary.
 *
 * Naming follows the EdgeFirst schema
 * (`edgefirst_msgs/msg/CameraFrame.msg`): `color_space` (primaries),
 * `color_transfer` (transfer function), `color_encoding` (YCbCr
 * encoding), `color_range` (quantization / range).
 *
 * A returned value of 0 is the V4L2 `_DEFAULT` sentinel — the driver
 * did not resolve the field to a concrete value. For the YCbCr encoding
 * and quantization, `_DEFAULT` means the value implied by the format, as
 * the kernel's `V4L2_MAP_YCBCR_ENC_DEFAULT()` (from the colorspace) and
 * `V4L2_MAP_QUANTIZATION_DEFAULT()` (full range for RGB, Bayer and HSV
 * pixel formats, otherwise from the colorspace) define it; the Rust binding's
 * `Colorimetry::from_v4l2()` applies that mapping. Values are constant
 * between `vsl_camera_init_device()` and `vsl_camera_uninit_device()`.
 */

/**
 * Returns the V4L2 color space (primaries) negotiated for the camera.
 *
 * @param ctx Camera context
 * @return `V4L2_COLORSPACE_*` enum value, or 0 if `ctx` is NULL or the
 *         driver left the field as `V4L2_COLORSPACE_DEFAULT`.
 * @since 2.5
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_2_5
VSL_API
uint32_t
vsl_camera_color_space(const vsl_camera* ctx);

/**
 * Returns the V4L2 transfer function negotiated for the camera.
 *
 * @param ctx Camera context
 * @return `V4L2_XFER_FUNC_*` enum value, or 0 if `ctx` is NULL or the
 *         driver left the field as `V4L2_XFER_FUNC_DEFAULT`.
 * @since 2.5
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_2_5
VSL_API
uint32_t
vsl_camera_color_transfer(const vsl_camera* ctx);

/**
 * Returns the V4L2 YCbCr encoding negotiated for the camera.
 *
 * @param ctx Camera context
 * @return `V4L2_YCBCR_ENC_*` enum value, or 0 if `ctx` is NULL or the
 *         driver left the field as `V4L2_YCBCR_ENC_DEFAULT`.
 * @since 2.5
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_2_5
VSL_API
uint32_t
vsl_camera_color_encoding(const vsl_camera* ctx);

/**
 * Returns the V4L2 quantization (color range) negotiated for the camera.
 *
 * @param ctx Camera context
 * @return `V4L2_QUANTIZATION_*` enum value, or 0 if `ctx` is NULL or the
 *         driver left the field as `V4L2_QUANTIZATION_DEFAULT`.
 * @since 2.5
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_2_5
VSL_API
uint32_t
vsl_camera_color_range(const vsl_camera* ctx);

/**
 * Returns the mmap memory pointer of the camera buffer.
 *
 * Provides CPU access to the camera buffer's memory. The buffer is already
 * mapped by the camera driver.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return Pointer to mapped memory
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
void*
vsl_camera_buffer_mmap(vsl_camera_buffer* buffer);

/**
 * Returns the DmaBuf file descriptor of the camera buffer.
 *
 * Returns the DmaBuf FD for zero-copy sharing with hardware accelerators.
 * Only available if vsl_camera_is_dmabuf_supported() returns true.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return DmaBuf file descriptor, or -1 if DmaBuf not supported
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_buffer_dma_fd(const vsl_camera_buffer* buffer);

/**
 * Returns the physical address of the camera buffer.
 *
 * Physical address is available on some platforms (certain i.MX drivers) for
 * DMA operations. Not commonly used - prefer DmaBuf FD for portability.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return Physical address, or 0 if not supported
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
uint64_t
vsl_camera_buffer_phys_addr(const vsl_camera_buffer* buffer);

/**
 * Returns the length of the camera buffer in bytes.
 *
 * Buffer size as reported by the V4L2 driver. For multi-planar formats,
 * this is the total size across all planes.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return Buffer length in bytes
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
uint32_t
vsl_camera_buffer_length(const vsl_camera_buffer* buffer);

/**
 * Returns the fourcc code of the camera buffer.
 *
 * Pixel format as negotiated with the driver during vsl_camera_init_device().
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return FOURCC code
 * @since 1.3
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
uint32_t
vsl_camera_buffer_fourcc(const vsl_camera_buffer* buffer);

/**
 * Returns the V4L2-negotiated bytes-per-line for the camera buffer.
 *
 * Returns the exact row stride in **bytes** for plane 0 as negotiated with
 * and returned by the driver. The value is captured from the `v4l2_format`
 * struct populated by VIDIOC_S_FMT during `vsl_camera_init_device()` (and
 * reflects any subsequent VIDIOC_G_FMT if queried later). This accounts
 * for hardware alignment padding applied by the driver (e.g. Vivante/Mali
 * 16-byte or 64-byte row alignment) and is correct for both single-plane
 * (V4L2_BUF_TYPE_VIDEO_CAPTURE) and multi-plane
 * (V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) capture queues.
 *
 * For contiguous FOURCCs (NV12, YUYV, YU12 with num_planes=1) this is the
 * full buffer's row stride. For non-contiguous "M" variants (NM12, YM12)
 * it is the plane-0 (luma) stride — chroma strides are not exposed by this
 * accessor and are out of scope until a multi-fd API is added.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return Bytes-per-line (plane 0). Returns 0 if buffer is NULL.
 * @since 2.4
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_2_4
VSL_API
uint32_t
vsl_camera_buffer_bytes_per_line(const vsl_camera_buffer* buffer);

/**
 * Returns the capture-source frame sequence number for this buffer.
 *
 * Monotonic frame counter set by the capture source; increments per
 * successfully delivered frame and may skip when frames are dropped by
 * the driver or pipeline. Backend-neutral by design: on the V4L2
 * backend this mirrors `struct v4l2_buffer::sequence` as populated by
 * VIDIOC_DQBUF; a future libcamera backend would mirror
 * `libcamera::FrameMetadata::sequence`.
 *
 * Semantics of gaps and the reset point on stream start are driver-
 * and backend-specific and are not defined by this API — consult the
 * underlying source's documentation before interpreting deltas. Some
 * drivers (notably certain USB UVC webcams) do not populate the field
 * and leave it permanently at 0; callers relying on the counter for
 * drop detection should verify that consecutive reads actually
 * increment before trusting the value.
 *
 * The counter is 32-bit and wraps at `UINT32_MAX`. At 60 fps that is
 * ~2.3 years of continuous streaming. If the EdgeFirst schema's wider
 * `uint64` sequence is required, the caller is responsible for
 * extending this `uint32_t` across wraps.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return Sequence number. Returns 0 if buffer is NULL (which is
 *         indistinguishable from a legitimate sequence of 0 — callers
 *         must NULL-check the buffer themselves).
 * @since 2.5
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_2_5
VSL_API
uint32_t
vsl_camera_buffer_sequence(const vsl_camera_buffer* buffer);

/**
 * Returns the V4L2 buffer flags for this camera buffer.
 *
 * Mirrors `struct v4l2_buffer::flags` as populated by VIDIOC_DQBUF. The
 * timestamp bits describe the value returned by
 * vsl_camera_buffer_timestamp():
 *
 * - `V4L2_BUF_FLAG_TIMESTAMP_MASK` selects the clock:
 *   `V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC` (CLOCK_MONOTONIC),
 *   `V4L2_BUF_FLAG_TIMESTAMP_COPY` (copied from an output buffer, as on
 *   mem2mem devices) or `V4L2_BUF_FLAG_TIMESTAMP_UNKNOWN`.
 * - `V4L2_BUF_FLAG_TSTAMP_SRC_MASK` selects the instant within the frame:
 *   `V4L2_BUF_FLAG_TSTAMP_SRC_EOF` (last pixel received, the default) or
 *   `V4L2_BUF_FLAG_TSTAMP_SRC_SOE` (start of exposure).
 *
 * Other bits (for example `V4L2_BUF_FLAG_ERROR` or
 * `V4L2_BUF_FLAG_KEYFRAME`) are passed through unchanged. Use the
 * constants from `<linux/videodev2.h>` to decode the value.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @return V4L2 buffer flags. Returns 0 if buffer is NULL.
 * @since 2.6
 * @memberof VSLCamera
 */
VSL_AVAILABLE_SINCE_2_6
VSL_API
uint32_t
vsl_camera_buffer_flags(const vsl_camera_buffer* buffer);

/**
 * Reads the timestamp of the camera buffer.
 *
 * Retrieves the capture timestamp from the V4L2 buffer. Time is relative to
 * CLOCK_MONOTONIC when the frame was captured by the camera driver.
 *
 * @param buffer Camera buffer from vsl_camera_get_data()
 * @param seconds Output pointer for timestamp seconds
 * @param nanoseconds Output pointer for sub-second nanoseconds
 * @since 1.3
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
void
vsl_camera_buffer_timestamp(const vsl_camera_buffer* buffer,
                            int64_t*                 seconds,
                            int64_t*                 nanoseconds);

/**
 * Lists the supported single-planar formats of the camera.
 *
 * Queries V4L2 device for available single-planar pixel formats. Call before
 * vsl_camera_init_device() to determine what formats to request.
 *
 * @param ctx Camera context from vsl_camera_open_device()
 * @param codes Array to receive fourcc codes
 * @param size Size of codes array
 * @return Number of formats written to codes array, or -1 on error
 * @since 1.3
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_enum_fmts(const vsl_camera* ctx, uint32_t* codes, int size);

/**
 * Lists the supported multi-planar formats of the camera.
 *
 * Queries V4L2 device for available multi-planar pixel formats (e.g., NV12,
 * NV21 with separate Y and UV planes). Call before vsl_camera_init_device().
 *
 * @param ctx Camera context from vsl_camera_open_device()
 * @param codes Array to receive fourcc codes
 * @param size Size of codes array
 * @return Number of formats written to codes array, or -1 on error
 * @since 1.3
 */
VSL_AVAILABLE_SINCE_1_3
VSL_API
int
vsl_camera_enum_mplane_fmts(const vsl_camera* ctx, uint32_t* codes, int size);

/**
 * @brief Creates VSLDecoder instance
 *
 * Creates a hardware video decoder for H.264/H.265 using the best available
 * backend (V4L2 preferred, Hantro fallback). The decoder is initialized on the
 * first call to vsl_decode_frame().
 *
 * @param codec Codec type: VSL_DEC_H264 or VSL_DEC_HEVC
 * @param fps Expected frame rate (used for buffer management)
 * @return Pointer to VSLDecoder instance, or NULL on failure
 * @since 1.4
 */
VSL_AVAILABLE_SINCE_1_4
VSL_API
VSLDecoder*
vsl_decoder_create(VSLDecoderCodec codec, int fps);

/**
 * @brief Creates VSLDecoder instance with explicit backend selection
 *
 * Creates a hardware video decoder with explicit backend selection. Use this
 * when you need to force a specific backend instead of auto-detection.
 *
 * @param codec Codec fourcc: VSL_FOURCC('H','2','6','4') or
 *              VSL_FOURCC('H','E','V','C')
 * @param fps Expected frame rate (used for buffer management)
 * @param backend Backend to use (AUTO, HANTRO, or V4L2)
 * @return Pointer to VSLDecoder instance, or NULL on failure
 * @since 2.0
 */
VSL_AVAILABLE_SINCE_2_0
VSL_API
VSLDecoder*
vsl_decoder_create_ex(uint32_t codec, int fps, VSLCodecBackend backend);

typedef enum {
    VSL_DEC_SUCCESS   = 0x0,
    VSL_DEC_ERR       = 0x1,
    VSL_DEC_INIT_INFO = 0x2,
    VSL_DEC_FRAME_DEC = 0x4,
} VSLDecoderRetCode;

/**
 * @brief Decode compressed video frame
 *
 * Decodes H.264/H.265 data into a raw frame using hardware acceleration.
 * First call initializes the decoder. May require multiple calls to decode
 * one frame (returns VSL_DEC_INIT_INFO or VSL_DEC_FRAME_DEC).
 *
 * @param decoder VSLDecoder instance from vsl_decoder_create()
 * @param data Pointer to compressed video data
 * @param data_length Length of compressed data in bytes
 * @param bytes_used Output: number of bytes consumed from data
 * @param output_frame Output: decoded frame (NULL if frame not yet complete)
 * @return VSL_DEC_SUCCESS (frame decoded), VSL_DEC_INIT_INFO (need more calls),
 *         VSL_DEC_FRAME_DEC (frame in progress), or VSL_DEC_ERR (error)
 * @since 1.4
 */
VSL_AVAILABLE_SINCE_1_4
VSL_API
VSLDecoderRetCode
vsl_decode_frame(VSLDecoder*  decoder,
                 const void*  data,
                 unsigned int data_length,
                 size_t*      bytes_used,
                 VSLFrame**   output_frame);

/**
 * @brief Returns the decoded frame width
 *
 * Returns the width of decoded frames as determined from the stream headers.
 * Only valid after decoder initialization (after first vsl_decode_frame()).
 *
 * @param decoder VSLDecoder instance
 * @return Frame width in pixels
 * @since 1.4
 */
VSL_AVAILABLE_SINCE_1_4
VSL_API
int
vsl_decoder_width(const VSLDecoder* decoder);

/**
 * @brief Returns the decoded frame height
 *
 * Returns the height of decoded frames as determined from the stream headers.
 * Only valid after decoder initialization (after first vsl_decode_frame()).
 *
 * @param decoder VSLDecoder instance
 * @return Frame height in pixels
 * @since 1.4
 */
VSL_AVAILABLE_SINCE_1_4
VSL_API
int
vsl_decoder_height(const VSLDecoder* decoder);

/**
 * @brief Returns the decoder crop rectangle
 *
 * Returns the active video area within decoded frames, as specified in stream
 * headers. Some encoded streams have padding that should be cropped.
 *
 * @param decoder VSLDecoder instance
 * @return VSLRect with crop region (x, y, width, height)
 * @since 1.4
 */
VSL_AVAILABLE_SINCE_1_4
VSL_API
VSLRect
vsl_decoder_crop(const VSLDecoder* decoder);

/**
 * @brief Destroys VSLDecoder instance
 *
 * Frees all resources associated with the decoder, including hardware
 * resources. Do not use the decoder after calling this function.
 *
 * @param decoder VSLDecoder instance to destroy
 * @return 0 on success, -1 on error
 * @since 1.4
 */
VSL_AVAILABLE_SINCE_1_4
VSL_API
int
vsl_decoder_release(VSLDecoder* decoder);

/* ============================================================================
 * V4L2 Device Discovery API
 * ============================================================================
 */

/**
 * @defgroup v4l2_device V4L2 Device Discovery
 * @brief Portable V4L2 device enumeration and capability detection
 *
 * The V4L2 Device Discovery API provides automatic detection of video devices
 * including cameras, hardware encoders, and decoders. This eliminates the need
 * for hardcoded device paths (like `/dev/video0`) and enables portable video
 * pipelines across different hardware platforms.
 *
 * ## Features
 *
 * - **Device Enumeration**: Scan all `/dev/video*` devices and query
 * capabilities
 * - **Type Classification**: Automatically classify devices as cameras,
 * encoders, decoders, or ISPs based on V4L2 capabilities
 * - **Format Discovery**: Query supported pixel formats via `VIDIOC_ENUM_FMT`
 * - **Resolution Discovery**: Query supported resolutions via
 * `VIDIOC_ENUM_FRAMESIZES`
 * - **Memory Detection**: Detect MMAP, USERPTR, and DMABUF support
 * - **Auto-Detection**: Find devices by codec or format (e.g., "find H.264
 * encoder")
 *
 * ## Example Usage
 *
 * @code{.c}
 * // List all V4L2 devices
 * VSLDeviceList* devices = vsl_v4l2_enumerate();
 * for (size_t i = 0; i < devices->count; i++) {
 *     printf("%s: %s (%s)\n",
 *            devices->devices[i].path,
 *            devices->devices[i].card,
 *            vsl_v4l2_device_type_name(devices->devices[i].device_type));
 * }
 * vsl_v4l2_device_list_free(devices);
 *
 * // Find H.264 encoder automatically
 * const char* encoder = vsl_v4l2_find_encoder(VSL_FOURCC('H','2','6','4'));
 * if (encoder) {
 *     printf("Found H.264 encoder: %s\n", encoder);
 * }
 * @endcode
 *
 * ## Platform Support
 *
 * Tested on:
 * - NXP i.MX8M Plus (Hantro VPU)
 * - NXP i.MX95 (Wave6 VPU)
 * - Generic x86_64 (development/testing)
 *
 * @since 2.2
 * @{
 */

/* ============================================================================
 * V4L2 Constants
 * ============================================================================
 */

/** Maximum number of formats per device queue */
#define VSL_V4L2_MAX_FORMATS 64

/** Maximum number of resolutions per format */
#define VSL_V4L2_MAX_RESOLUTIONS 32

/** Maximum number of frame rates per resolution */
#define VSL_V4L2_MAX_FRAMERATES 16

/* ============================================================================
 * V4L2 Type Definitions
 * ============================================================================
 */

/**
 * @enum VSLDeviceType
 * @brief V4L2 device type classification
 *
 * Devices are classified based on their V4L2 capabilities and the types of
 * pixel formats they support. For M2M (memory-to-memory) devices, the
 * classification depends on whether the input/output formats are compressed.
 *
 * @since 2.2
 */
typedef enum {
    /** Video capture device (camera, frame grabber) - has VIDEO_CAPTURE
       capability */
    VSL_V4L2_TYPE_CAMERA = (1 << 0),

    /** Video output device (display, transmitter) - has VIDEO_OUTPUT capability
     */
    VSL_V4L2_TYPE_OUTPUT = (1 << 1),

    /** Video encoder (M2M: raw input → compressed output like H.264/HEVC) */
    VSL_V4L2_TYPE_ENCODER = (1 << 2),

    /** Video decoder (M2M: compressed input → raw output) */
    VSL_V4L2_TYPE_DECODER = (1 << 3),

    /** Image/video processor (M2M: raw input → raw output, e.g., scaler, ISP)
     */
    VSL_V4L2_TYPE_ISP = (1 << 4),

    /** Memory-to-memory device (generic, type not determined) */
    VSL_V4L2_TYPE_M2M = (1 << 5),

    /** Match any device type (for filtering) */
    VSL_V4L2_TYPE_ANY = 0xFF,
} VSLDeviceType;

/**
 * @enum VSLMemoryType
 * @brief V4L2 buffer memory type capabilities
 *
 * Indicates which buffer memory types a device supports for streaming I/O.
 * These values can be OR'd together as a bitmask.
 *
 * @since 2.2
 */
typedef enum {
    /** Memory-mapped buffers - kernel allocates, user mmaps */
    VSL_V4L2_MEM_MMAP = (1 << 0),

    /** User pointer buffers - user allocates, passes pointer to kernel */
    VSL_V4L2_MEM_USERPTR = (1 << 1),

    /** DMA buffer sharing - user passes dmabuf file descriptor */
    VSL_V4L2_MEM_DMABUF = (1 << 2),
} VSLMemoryType;

/**
 * @struct VSLFrameRate
 * @brief Frame rate descriptor as a rational number
 *
 * Frame rates are expressed as fractions to support non-integer rates
 * like 29.97 fps (30000/1001) or 59.94 fps (60000/1001).
 *
 * @since 2.2
 */
typedef struct {
    /** Frame interval numerator (e.g., 1 for 30fps) */
    uint32_t numerator;
    /** Frame interval denominator (e.g., 30 for 30fps) */
    uint32_t denominator;
} VSLFrameRate;

/**
 * @struct VSLResolution
 * @brief Video resolution with supported frame rates
 *
 * Describes a supported resolution and its available frame rates,
 * as enumerated via `VIDIOC_ENUM_FRAMESIZES` and `VIDIOC_ENUM_FRAMEINTERVALS`.
 *
 * @since 2.2
 */
typedef struct {
    /** Width in pixels */
    uint32_t width;
    /** Height in pixels */
    uint32_t height;
    /** Array of supported frame rates */
    VSLFrameRate frame_rates[VSL_V4L2_MAX_FRAMERATES];
    /** Number of valid entries in frame_rates */
    size_t num_frame_rates;
} VSLResolution;

/**
 * @struct VSLFormat
 * @brief Pixel format descriptor
 *
 * Describes a pixel format supported by a V4L2 device, including its
 * fourcc code, human-readable description, and optionally the supported
 * resolutions.
 *
 * @since 2.2
 */
typedef struct {
    /** V4L2 pixel format fourcc code (e.g., V4L2_PIX_FMT_NV12) */
    uint32_t fourcc;
    /** Human-readable description from driver */
    char description[32];
    /** V4L2_FMT_FLAG_* flags */
    uint32_t flags;
    /** True if this is a compressed format (H.264, HEVC, MJPEG, etc.) */
    bool compressed;

    /** Supported resolutions (populated by vsl_v4l2_enum_resolutions) */
    VSLResolution* resolutions;
    /** Number of valid entries in resolutions */
    size_t num_resolutions;
} VSLFormat;

/**
 * @struct VSLDevice
 * @brief V4L2 device descriptor
 *
 * Contains all information about a discovered V4L2 device including its
 * path, driver information, capabilities, supported formats, and memory types.
 *
 * @note This structure is allocated by vsl_v4l2_enumerate() and must be freed
 *       with vsl_v4l2_device_list_free().
 *
 * @since 2.2
 */
typedef struct {
    /** Device path (e.g., "/dev/video0") */
    char path[64];
    /** Driver name (e.g., "wave6-enc", "mxc-isi") */
    char driver[32];
    /** Card/device name (e.g., "wave6-enc", "mxc-isi-cap") */
    char card[32];
    /** Bus info for grouping related devices (e.g., "platform:wave6-enc") */
    char bus_info[64];

    /** Raw V4L2 device capabilities from VIDIOC_QUERYCAP */
    uint32_t caps;
    /** Classified device type */
    VSLDeviceType device_type;
    /** Supported memory types for capture queue (bitmask of VSLMemoryType) */
    VSLMemoryType capture_mem;
    /** Supported memory types for output queue (bitmask of VSLMemoryType) */
    VSLMemoryType output_mem;
    /** True if device uses multiplanar API (V4L2_CAP_VIDEO_*_MPLANE) */
    bool multiplanar;

    /** Capture queue formats (camera output, decoder output, encoder output) */
    VSLFormat* capture_formats;
    /** Number of capture formats */
    size_t num_capture_formats;

    /** Output queue formats (encoder input, decoder input) */
    VSLFormat* output_formats;
    /** Number of output formats */
    size_t num_output_formats;
} VSLDevice;

/**
 * @struct VSLDeviceList
 * @brief List of discovered V4L2 devices
 *
 * Returned by vsl_v4l2_enumerate() and vsl_v4l2_enumerate_type().
 * Must be freed with vsl_v4l2_device_list_free().
 *
 * @since 2.2
 */
typedef struct {
    /** Array of device descriptors */
    VSLDevice* devices;
    /** Number of devices in the array */
    size_t count;
} VSLDeviceList;

/* ============================================================================
 * V4L2 Device Enumeration Functions
 * ============================================================================
 */

/**
 * @brief Enumerates all V4L2 video devices in the system
 *
 * Scans `/dev/video*` and queries each device's capabilities using
 * `VIDIOC_QUERYCAP`. Devices are classified by type (camera, encoder,
 * decoder, etc.) based on their capabilities and supported formats.
 *
 * Format enumeration is performed automatically for each device.
 *
 * @return Device list on success (caller must free with
 * vsl_v4l2_device_list_free()), or NULL on error
 * @retval NULL Failed to enumerate (check errno)
 * @retval errno=ENOMEM Out of memory
 * @retval errno=EACCES Permission denied accessing /dev/video*
 *
 * @note Devices that are busy (EBUSY) or inaccessible are silently skipped.
 * @note The returned list may be empty if no V4L2 devices are found.
 *
 * @par Example
 * @code{.c}
 * VSLDeviceList* list = vsl_v4l2_enumerate();
 * if (list) {
 *     printf("Found %zu devices\n", list->count);
 *     for (size_t i = 0; i < list->count; i++) {
 *         printf("  %s: %s\n", list->devices[i].path, list->devices[i].card);
 *     }
 *     vsl_v4l2_device_list_free(list);
 * }
 * @endcode
 *
 * @see vsl_v4l2_enumerate_type
 * @see vsl_v4l2_device_list_free
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
VSLDeviceList*
vsl_v4l2_enumerate(void);

/**
 * @brief Enumerates V4L2 devices filtered by type
 *
 * Same as vsl_v4l2_enumerate() but only returns devices matching the
 * specified type mask.
 *
 * @param[in] type_mask Bitmask of VSLDeviceType values to include
 * @return Filtered device list, or NULL on error
 *
 * @par Example
 * @code{.c}
 * // Find all encoders and decoders
 * VSLDeviceList* codecs = vsl_v4l2_enumerate_type(
 *     VSL_V4L2_TYPE_ENCODER | VSL_V4L2_TYPE_DECODER);
 *
 * // Find only cameras
 * VSLDeviceList* cameras = vsl_v4l2_enumerate_type(VSL_V4L2_TYPE_CAMERA);
 * @endcode
 *
 * @see vsl_v4l2_enumerate
 * @see VSLDeviceType
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
VSLDeviceList*
vsl_v4l2_enumerate_type(VSLDeviceType type_mask);

/**
 * @brief Frees a device list returned by enumeration functions
 *
 * Releases all memory associated with the device list, including format
 * and resolution arrays within each device.
 *
 * @param[in] list Device list to free (NULL is safe and does nothing)
 *
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
void
vsl_v4l2_device_list_free(VSLDeviceList* list);

/* ============================================================================
 * V4L2 Device Lookup Functions
 * ============================================================================
 */

/**
 * @brief Finds the first encoder supporting a specific output codec
 *
 * Searches for an encoder device that can produce the specified compressed
 * format (H.264, HEVC, MJPEG, etc.) on its capture queue.
 *
 * @param[in] codec_fourcc Output codec fourcc (e.g.,
 * `VSL_FOURCC('H','2','6','4')`)
 * @return Device path string on success, or NULL if not found
 *
 * @note The returned string points to static storage. Copy it if you need
 *       to keep it beyond the next call to any vsl_v4l2_find_* function.
 *
 * @par Example
 * @code{.c}
 * const char* h264_enc = vsl_v4l2_find_encoder(VSL_FOURCC('H','2','6','4'));
 * const char* hevc_enc = vsl_v4l2_find_encoder(VSL_FOURCC('H','E','V','C'));
 * const char* jpeg_enc = vsl_v4l2_find_encoder(VSL_FOURCC('M','J','P','G'));
 *
 * if (h264_enc) {
 *     printf("H.264 encoder: %s\n", h264_enc);
 * }
 * @endcode
 *
 * @see vsl_v4l2_find_decoder
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
const char*
vsl_v4l2_find_encoder(uint32_t codec_fourcc);

/**
 * @brief Finds the first decoder supporting a specific input codec
 *
 * Searches for a decoder device that can accept the specified compressed
 * format (H.264, HEVC, MJPEG, etc.) on its output queue.
 *
 * @param[in] codec_fourcc Input codec fourcc (e.g.,
 * `VSL_FOURCC('H','E','V','C')`)
 * @return Device path string on success, or NULL if not found
 *
 * @note The returned string points to static storage. Copy it if you need
 *       to keep it beyond the next call to any vsl_v4l2_find_* function.
 *
 * @see vsl_v4l2_find_encoder
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
const char*
vsl_v4l2_find_decoder(uint32_t codec_fourcc);

/**
 * @brief Finds the first camera supporting a specific pixel format
 *
 * Searches for a capture device that supports the specified pixel format.
 *
 * @param[in] format_fourcc Pixel format fourcc (e.g.,
 * `VSL_FOURCC('N','V','1','2')`)
 * @return Device path string on success, or NULL if not found
 *
 * @par Example
 * @code{.c}
 * const char* nv12_cam = vsl_v4l2_find_camera(VSL_FOURCC('N','V','1','2'));
 * const char* yuyv_cam = vsl_v4l2_find_camera(VSL_FOURCC('Y','U','Y','V'));
 * @endcode
 *
 * @see vsl_v4l2_find_camera_with_resolution
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
const char*
vsl_v4l2_find_camera(uint32_t format_fourcc);

/**
 * @brief Finds a camera supporting specific format and minimum resolution
 *
 * Searches for a capture device that supports the specified pixel format
 * at the given minimum resolution or higher.
 *
 * @param[in] format_fourcc Pixel format fourcc
 * @param[in] width         Minimum width in pixels (0 for any)
 * @param[in] height        Minimum height in pixels (0 for any)
 * @return Device path string on success, or NULL if not found
 *
 * @par Example
 * @code{.c}
 * // Find 1080p NV12 camera
 * const char* cam = vsl_v4l2_find_camera_with_resolution(
 *     VSL_FOURCC('N','V','1','2'), 1920, 1080);
 * @endcode
 *
 * @see vsl_v4l2_find_camera
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
const char*
vsl_v4l2_find_camera_with_resolution(uint32_t format_fourcc,
                                     uint32_t width,
                                     uint32_t height);

/* ============================================================================
 * V4L2 Format Enumeration Functions
 * ============================================================================
 */

/**
 * @brief Enumerates supported formats for a device
 *
 * Populates the device's capture_formats and/or output_formats arrays
 * by querying the device with `VIDIOC_ENUM_FMT`.
 *
 * @param[in,out] device Device to enumerate formats for (modified in place)
 * @return 0 on success, -1 on error
 * @retval 0 Success
 * @retval -1 Error (check errno)
 * @retval errno=EBADF Device is not open
 * @retval errno=ENOMEM Out of memory
 *
 * @note This is called automatically by vsl_v4l2_enumerate(). You only need
 *       to call this if you want to refresh format information.
 *
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
int
vsl_v4l2_device_enum_formats(VSLDevice* device);

/**
 * @brief Enumerates supported resolutions for a format
 *
 * Queries the device for supported resolutions of the specified pixel format
 * using `VIDIOC_ENUM_FRAMESIZES`.
 *
 * @param[in]  device Device to query
 * @param[in]  fourcc Pixel format to enumerate resolutions for
 * @param[out] count  Number of resolutions found (output parameter)
 * @return Array of resolutions on success (caller must free), or NULL if none
 *
 * @par Example
 * @code{.c}
 * size_t count;
 * VSLResolution* res = vsl_v4l2_enum_resolutions(device,
 *     VSL_FOURCC('N','V','1','2'), &count);
 * if (res) {
 *     for (size_t i = 0; i < count; i++) {
 *         printf("  %ux%u\n", res[i].width, res[i].height);
 *     }
 *     free(res);
 * }
 * @endcode
 *
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
VSLResolution*
vsl_v4l2_enum_resolutions(const VSLDevice* device,
                          uint32_t         fourcc,
                          size_t*          count);

/**
 * @brief Checks if a device supports a specific pixel format
 *
 * @param[in] device  Device to check
 * @param[in] fourcc  Pixel format fourcc to look for
 * @param[in] capture True to check capture formats, false for output formats
 * @return true if format is supported, false otherwise
 *
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
bool
vsl_v4l2_device_supports_format(const VSLDevice* device,
                                uint32_t         fourcc,
                                bool             capture);

/* ============================================================================
 * V4L2 Memory Allocation Functions
 * ============================================================================
 */

/**
 * @brief Allocates a buffer backed by DMA heap for use with V4L2 USERPTR
 *
 * This function allocates a buffer from the Linux DMA heap
 * (`/dev/dma_heap/system`) that can be used with V4L2 USERPTR mode while
 * remaining DMA-capable.
 *
 * This is useful for cameras that support USERPTR but not DMABUF export.
 * By allocating the userptr buffer from DMA heap, the buffer can still be
 * used zero-copy with downstream components that require DMA-capable memory
 * (hardware encoders, display controllers, etc.).
 *
 * @param[in]  size   Size of buffer to allocate in bytes
 * @param[out] dma_fd Output: DMA buffer file descriptor for downstream use
 * @return Mapped buffer pointer on success, or NULL on error
 * @retval NULL Failed to allocate (check errno)
 * @retval errno=ENOMEM Out of memory
 * @retval errno=ENOENT DMA heap device not found
 * @retval errno=EACCES Permission denied
 *
 * @note Caller must free with vsl_v4l2_free_userptr()
 * @note The returned pointer can be passed to V4L2 USERPTR operations
 * @note The dma_fd can be passed to encoders/displays that accept DMABUF
 *
 * @par Example
 * @code{.c}
 * int dma_fd;
 * size_t size = 1920 * 1080 * 3 / 2;  // NV12 buffer
 * void* ptr = vsl_v4l2_alloc_userptr(size, &dma_fd);
 * if (ptr) {
 *     // Use ptr with V4L2 USERPTR for camera capture
 *     // Use dma_fd with encoder DMABUF import
 *     vsl_v4l2_free_userptr(ptr, size, dma_fd);
 * }
 * @endcode
 *
 * @see vsl_v4l2_free_userptr
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
void*
vsl_v4l2_alloc_userptr(size_t size, int* dma_fd);

/**
 * @brief Frees a buffer allocated by vsl_v4l2_alloc_userptr()
 *
 * Unmaps the buffer and closes the DMA buffer file descriptor.
 *
 * @param[in] ptr    Buffer pointer returned by vsl_v4l2_alloc_userptr()
 * @param[in] size   Size that was passed to vsl_v4l2_alloc_userptr()
 * @param[in] dma_fd DMA fd that was returned by vsl_v4l2_alloc_userptr()
 *
 * @see vsl_v4l2_alloc_userptr
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
void
vsl_v4l2_free_userptr(void* ptr, size_t size, int dma_fd);

/* ============================================================================
 * V4L2 Utility Functions
 * ============================================================================
 */

/**
 * @brief Gets human-readable name for a device type
 *
 * @param[in] type Device type
 * @return Static string (e.g., "Camera", "Encoder", "Decoder", "ISP")
 *
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
const char*
vsl_v4l2_device_type_name(VSLDeviceType type);

/**
 * @brief Checks if a fourcc code represents a compressed video format
 *
 * Returns true for compressed formats including H.264, HEVC, VP8, VP9,
 * MPEG-1/2/4, MJPEG, and JPEG.
 *
 * @param[in] fourcc Pixel format fourcc code
 * @return true if compressed format, false if raw format
 *
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
bool
vsl_v4l2_is_compressed_format(uint32_t fourcc);

/**
 * @brief Converts a fourcc code to a printable 4-character string
 *
 * @param[in]  fourcc Fourcc code to convert
 * @param[out] buf    Output buffer (must be at least 5 bytes for null
 * terminator)
 * @return buf pointer for convenience
 *
 * @par Example
 * @code{.c}
 * char buf[5];
 * printf("Format: %s\n", vsl_v4l2_fourcc_to_string(VSL_FOURCC('N','V','1','2'),
 * buf));
 * // Output: Format: NV12
 * @endcode
 *
 * @since 2.2
 */
VSL_AVAILABLE_SINCE_2_2
VSL_API
char*
vsl_v4l2_fourcc_to_string(uint32_t fourcc, char buf[5]);

/** @} */ /* end of v4l2_device group */

#ifdef __cplusplus
}
#endif

#endif /* VIDEOSTREAM_H */
