# Changelog

All notable changes to the EdgeFirst VideoStream Library will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [Unreleased]

## [2.7.0] - 2026-12-12

Minor release adding colorimetry to the Rust camera API, reworking the client's frame locking, reply handling and disconnect behaviour, and updating dependencies. The C ABI is unchanged.

### Added

- **`colorimetry::Colorimetry` and `CameraReader::colorimetry()`** (Rust) — all four colorimetry axes of the negotiated format, derived from the V4L2 fields and the pixel format by `Colorimetry::from_v4l2(colorspace, xfer_func, ycbcr_enc, quantization, is_rgb_or_hsv)`. ([EDGEAI-2199])
- **`FourCC::is_rgb_or_hsv()`** (Rust) — whether a V4L2 pixel format is RGB (packed RGB or Bayer, including the packed and compressed Bayer variants) or HSV, the format input of the kernel's `V4L2_MAP_QUANTIZATION_DEFAULT()`. ([EDGEAI-2199])

### Changed

- **`CameraReader::color_encoding()` and `CameraReader::color_range()` resolve V4L2 `DEFAULT`** (Rust), following the kernel's `V4L2_MAP_YCBCR_ENC_DEFAULT` / `V4L2_MAP_QUANTIZATION_DEFAULT` rules as the EdgeFirst HAL does. The encoding follows the colorspace. The range is `full` for RGB, Bayer and HSV pixel formats whatever the colorspace, and follows the colorspace for YUV formats (`full` for `V4L2_COLORSPACE_JPEG`, `limited` for the other recognised colorspaces). A YUV `V4L2_COLORSPACE_JPEG` stream now reports `bt601` / `full` and an RGB stream reports `full` instead of `None`. The C accessors still return the raw V4L2 values. ([EDGEAI-2199])
- The Rust colorimetry enums are documented as a mirror of `edgefirst_tensor::colorimetry`, and a test compares both for every V4L2 colorspace, xfer_func, ycbcr_enc and quantization combination of a YUV or RGB/HSV format. ([EDGEAI-2199])
- **A `vsl_frame_wait` that times out keeps its connection** (`lib/client.c`) and the frame locks the client holds. ([TOP2-948])
- **`vsl_client_disconnect` takes the client lock and cancels calls in progress** (`lib/client.c`). A `vsl_frame_wait`, `vsl_frame_trylock` or `vsl_frame_unlock` running on another thread returns with `ECANCELED`. It keeps the client's reconnect setting, so a later `vsl_frame_wait` connects again as `vsl_client_init` configured it. ([TOP2-948])
- **`vsl_frame_trylock` waits for the host's reply** (`lib/client.c`) within the client timeout and fails with `ESTALE`, `ENOLCK`, `ETIMEDOUT`, `ECANCELED`, `ENOTCONN`, `ECONNRESET` or `EPIPE`. It no longer reconnects. Locking a frame the client already holds succeeds without another request, and locking a frame received before the client last connected fails with `ESTALE`. A lock the host grants after a timeout is released by `vsl_frame_unlock` or `vsl_frame_release`. When the host leaves all of the client's requests unanswered, the client closes the connection and the call fails with `ECONNRESET`. ([TOP2-948])
- **`vsl_frame_unlock` waits for the reply within the client timeout** (`lib/client.c`) instead of a fixed second, and leaves the connection open when it times out. ([TOP2-948])
- **`vsl_frame_release` unlocks a client frame only if the client locked it or a lock request for it is awaiting a reply** (`lib/frame.c`, `lib/client.c`). When the unlock cannot be sent, the client closes its connection, which releases its locks on the host. ([TOP2-948])
- **`vsl_frame_wait` with reconnection enabled backs off between connection attempts and fails with `ETIMEDOUT`** (`lib/client.c`) once the host has been unreachable for the client timeout. ([TOP2-948])
- **`vslsrc` with `reconnect` keeps waiting when no frame arrives within `timeout` and skips frames it cannot lock** (`gst/vslsrc.c`). It implements `unlock` and `unlock_stop` with `vsl_client_disconnect`, and a wait or lock they cancel waits in `gst_base_src_wait_playing` instead of returning `GST_FLOW_FLUSHING`. ([TOP2-948])
- **Replies to frame lock and unlock requests name their request** (`lib/host.c`, `lib/frame.h`) in fields that replies did not use, so a client can match a reply after an earlier one was dropped. Clients ignore these fields in replies from older hosts and match those replies in arrival order. ([TOP2-948])
- **The client no longer creates timers or threads** (`lib/client.c`). The receive timeout is enforced by `poll()` alone. ([TOP2-948])
- **Client timeout, disconnect and frame-wait documentation** (`include/videostream.h`, Rust, Python, `doc/gstreamer.rst`) lists the errors each call returns, describes `until` as a minimum frame timestamp, and gives the `vslsrc` `timeout` default as 1 s. ([TOP2-948])
- **Dependencies updated** (`Cargo.toml`, `Cargo.lock`): `clap` 4.6.10, `libloading` 0.9.1, `rand` 0.10.5, `serde_json` 1.0.157, `edgefirst-tensor` 0.42.0 (tests only), `assert_cmd` 2.2.2 and `predicates` 3.1.4 (CLI tests only), and every compatible transitive update. ([TOP2-948])
- **Documentation toolchain** (`doc/requirements.txt`, `doc/conf.py`) no longer pins `docutils` 0.19 and uses current `pydata-sphinx-theme` options. ([TOP2-948])
- **`make sbom` runs the shared SBOM scripts** at the commit `.github/workflows/ci.yml` pins and writes `sbom/sbom.json` and the NOTICE it calls for to `sbom/`; `make verify-version` no longer checks per-crate CycloneDX files. ([TOP2-948])
- **NOTICE lists every component in the SBOM.** ([TOP2-948])
- **README, crate READMEs, the Sphinx guide, ARCHITECTURE, TESTING, CONTRIBUTING and SECURITY match the current API, CLI, build options and test commands.** ([TOP2-948])

### Fixed

- **Clients no longer leak socket pairs** (`lib/client.c`). The client watchdog, which closed the socket from a timer thread without the client lock, is removed. ([TOP2-948])
- **`vsl_client_disconnect` no longer races other calls on the client** (`lib/client.c`); a `vsl_frame_wait` interrupted by it no longer reconnects. ([TOP2-948])
- **`vsl_frame_wait` releases the client lock when it cannot connect with reconnection disabled** (`lib/client.c`) and fails with `ECONNREFUSED`. ([TOP2-948])
- **`vsl_frame_wait` reports `ECONNRESET` when the host closes the connection with reconnection disabled** (`lib/client.c`), instead of returning with `errno` 0. ([TOP2-948])
- **Reconnecting no longer blocks while holding the client lock** (`lib/client.c`). Client sockets connect without blocking; a full host listen backlog fails the attempt. ([TOP2-948])
- **`vsl_client_set_timeout` accepts any value** (`lib/client.c`). The timeout is rounded up to whole milliseconds and clamped, NaN selects the default, `NULL` sets `EINVAL`, and it is safe to call while another thread waits. ([TOP2-948])
- **`serde_json` 1.0.151 was affected by RUSTSEC-2026-0649, RUSTSEC-2026-0650 and RUSTSEC-2026-0659** (CLI); it is now 1.0.157. ([TOP2-948])
- **Python error messages carry the library's `errno`** (`videostream/library.py`) instead of `Success`. ([TOP2-948])
- **`vsl_frame_trylock` reported success before the host replied** (`lib/client.c`). Its reply loop exited on the first `EAGAIN`, so it returned 0 without the host's answer, reported locks on expired frames as granted, and left the reply to be read by a later `vsl_frame_trylock`, `vsl_frame_unlock` or `vsl_frame_wait` as its own. Replies are now matched to their requests. ([TOP2-948])
- **Frames the host sent while `vsl_frame_trylock` or `vsl_frame_unlock` waited were dropped** (`lib/client.c`); they are kept for the next `vsl_frame_wait`. ([TOP2-948])
- **`vsl_frame_trylock` returned success after a connection error without sending the request** (`lib/client.c`). ([TOP2-948])
- **`vsl_frame_wait` with reconnection enabled spun a CPU core while the host was unreachable** (`lib/client.c`). ([TOP2-948])
- **`vsl_frame_release` used the client after `vsl_client_release`** (`lib/client.c`, `lib/frame.c`). Frames returned by `vsl_frame_wait` hold a reference to their client, so a frame and its client can be released in either order, also from different threads. `vslsrc` releases such frames instead of leaking them (`gst/vslsrc.c`). ([TOP2-948])
- **`vslsrc` could stop producing buffers after a quick PLAYING to PAUSED to PLAYING** (`gst/vslsrc.c`). A wait cancelled by the pause returned `GST_FLOW_FLUSHING` after the element was playing again, which paused the streaming task. ([TOP2-948])
- **Frames locked before a reconnect are no longer unlocked on the new connection** (`lib/client.c`); the host releases a client's locks when its connection closes. ([TOP2-948])
- **A repeated `vsl_frame_trylock` from one client counted the lock twice on the host** (`lib/host.c`), so one unlock left the frame locked for good; a client's lock on a frame could also be recorded twice. ([TOP2-948])
- **`vslsrc` leaked a frame when the host's pixel format has no GStreamer video format** (`gst/vslsrc.c`). ([TOP2-948])
- **Client control messages are sent with `MSG_NOSIGNAL`** (`lib/client.c`), so a host that has gone away returns `EPIPE` instead of raising `SIGPIPE`. ([TOP2-948])

[EDGEAI-2199]: https://au-zone.atlassian.net/browse/EDGEAI-2199
[TOP2-948]: https://au-zone.atlassian.net/browse/TOP2-948

## [2.6.1] - 2026-10-06

Patch release fixing H.264/HEVC encoder configuration on the V4L2 backend with the i.MX 8M Plus Hantro driver (`vsi_v4l2enc`). No API or ABI changes.

### Fixed

- **V4L2 encoder controls had no effect** (`lib/encoder_v4l2.c`). Bitrate, GOP, profile and level were set after buffer allocation, which the `vsi_v4l2` driver accepts but does not apply, so streams were Baseline profile with the driver's default rate control regardless of the requested bitrate. They are now set before `VIDIOC_REQBUFS`. ([EDGEAI-2013])
- **Encoder frame rate was never set.** `VIDIOC_S_PARM` now sets the OUTPUT frame interval, so rate control budgets each frame. At 1080p30 the measured bitrate now tracks each profile (5, 25, 50 and 100 Mbps), where it was previously 88 to 105 Mbps for every profile. ([EDGEAI-2013])
- **IDR frames were coded 15 to 20 QP coarser than the surrounding P-frames**, producing a visible drop in quality once per GOP. The V4L2 backend now uses constant bitrate with macroblock-level rate control. ([EDGEAI-2013])

### Changed

- `VSL_ENCODE_PROFILE_AUTO` on the V4L2 backend scales the bitrate with resolution and frame rate, about 10 Mbps at 1080p30, instead of a fixed 5 Mbps. ([EDGEAI-2013])
- The V4L2 backend selects the H.264 and HEVC levels from resolution, frame rate and bitrate instead of always using 4.0 and 4. Encoder setup fails when the resolution or frame rate exceeds level 5.1, the highest the driver accepts. A bitrate above the level 5.1 limit is reduced to that limit; for HEVC, which the driver encodes in Main tier only, this caps the 50 and 100 Mbps profiles at 40 Mbps. ([EDGEAI-2013])

[EDGEAI-2013]: https://au-zone.atlassian.net/browse/EDGEAI-2013

## [2.6.0] - 2026-09-24

Minor release adding V4L2 buffer flags to camera buffers so callers can tell which clock and which instant within the frame a capture timestamp refers to, and fixing format enumeration on single-plane capture devices. Adds one exported symbol (`vsl_camera_buffer_flags`); `SOVERSION` stays at `2` and existing symbols are unchanged.

### Added

- **`vsl_camera_buffer_flags()` / `CameraBuffer::flags()`** — raw `struct v4l2_buffer::flags` for each dequeued buffer, so callers can tell which clock and which instant within the frame `vsl_camera_buffer_timestamp()` reports. Tagged `VSL_AVAILABLE_SINCE_2_6`. ([EDGEAI-1938])
- **`CameraBuffer::timestamp_clock()` / `CameraBuffer::timestamp_source()`** — Rust decoders for the timestamp bits of the flags, returning `TimestampClock` (`Monotonic`, `Copy`, `Unknown`) and `TimestampSource` (`EndOfFrame`, `StartOfExposure`, `Unknown`). ([EDGEAI-1938])

### Fixed

- **`vsl_camera_enum_fmts()` returned no formats on single-plane capture devices** when called before `vsl_camera_init_device()`, which is how `CameraBuilder::formats()` uses it (`lib/v4l2.c`). The buffer type was only detected during device initialisation, so a freshly opened device was always queried as multi-planar. `vsl_camera_open_device()` now detects it. Seen on the i.MX 8M Plus VeriSilicon ISP (`viv_v4l2`); the ISI and i.MX 95 capture nodes are multi-planar and were unaffected. ([EDGEAI-1556])

[EDGEAI-1938]: https://au-zone.atlassian.net/browse/EDGEAI-1938
[EDGEAI-1556]: https://au-zone.atlassian.net/browse/EDGEAI-1556

## [2.5.3] - 2026-08-06

Patch release fixing a file-descriptor leak that made `vsl-camhost` stop
serving new clients, and a client-side watchdog that silently revoked frame
locks. No public API or ABI changes — `SOVERSION` stays at `2`, no headers in
`include/` change, exported symbol set is identical to 2.5.2.

### Fixed

- **`vsl_frame_attach` no longer leaks its duplicated descriptor**
  (`lib/frame.c`, `lib/frame.h`, `lib/client.c`). `vsl_frame_attach` stores
  `dup(fd)`, so the frame owns a private duplicate of the caller's
  descriptor, but `vsl_frame_unalloc` inferred ownership from whether the
  frame had a cleanup callback and skipped the `close()` when one was set.
  The buffer is externally owned; the descriptor is not. Frames built
  directly from a decoder's buffer pool (`lib/decoder_v4l2.c`,
  `lib/decoder_hantro.c`) genuinely borrow the pool's fd, so the heuristic
  was right for them and wrong for `vsl-camhost`, the one caller that both
  attaches and sets a cleanup — leaking one dmabuf fd per captured frame.

  Ownership is now explicit via an `owns_handle` flag set by
  `vsl_frame_attach` and by `vsl_frame_wait` (which receives its fd over
  `SCM_RIGHTS`); borrowed pool descriptors are left untouched.

  At 30 fps the leak reached `RLIMIT_NOFILE` (1024) in roughly 34 s, after
  which `accept()` returned `EMFILE` permanently: clients connected before
  exhaustion kept streaming, but every later client was silently never
  registered and received no frames until a restart. Verified on i.MX 8M
  Plus at 3840x2160 — descriptor count now flat at 18 over 60 s where it
  previously hit 1024, and a client joining 60 s after start receives frames
  at full rate instead of none. ([EDGEAI-1366])
- **Client watchdog no longer revokes frame locks** (`lib/client.c`). The
  1-second socket watchdog was armed at `vsl_client_init` and re-armed only
  inside `vsl_frame_wait`, but never disarmed. A consumer that locked a
  frame and then stopped calling `vsl_frame_wait` — the intended pattern for
  holding a source frame while waiting on a slow event — had its own socket
  closed about a second later. The host reads that close as a disconnect,
  drops the client's locks, expires the frame, and the producer recycles the
  buffer while the consumer is still reading it. `vsl_frame_trylock` had
  already returned success, so the corruption was silent; the only signal
  was a later `vsl_frame_unlock` failure.

  The watchdog bounds a receive, so it is now created disarmed and stopped
  on every exit path of `vsl_frame_wait`. The receive timeout itself is
  unaffected — it is enforced by `poll()` in `wait_for_socket_data`, and the
  socket is non-blocking. Verified at 4K: a locked frame is byte-identical
  after 8 s, an unlocked frame is still recycled as designed, and a client
  survives a host restart mid-stream. ([EDGEAI-1366])
- **Fractional client timeouts now arm the watchdog** (`lib/client.c`).
  `create_timer` scaled the fractional part by `10e9` instead of `1e9`,
  producing `tv_nsec` values of a second or more. `timer_settime` rejects
  those with `EINVAL`, and the result was unchecked, so any non-integer
  `vsl_client_set_timeout` value silently disabled the watchdog entirely.
  ([EDGEAI-1366])
- **`vsl-camhost` no longer double-unlocks its mutex** (`src/camhost.c`).
  `host_process_wrapper` unlocked `vsl_mutex` on the `vsl_host_process`
  error path and then fell through to the unlock at the end of the loop.
  Unlocking an already-unlocked default `pthread_mutex_t` is undefined
  behaviour and would let the capture thread into the accept path
  concurrently. It also unlocked a mutex it had never acquired when
  `pthread_mutex_lock` itself failed. ([EDGEAI-1366])

### Changed

- **`vsl-camhost --help` reports the actual defaults** (`src/camhost.c`).
  Lifespan is 200 ms (documented as 100 ms) and buffer count is 8
  (documented as 6). The lifespan entry now also notes that it bounds the
  window to *receive and lock* a frame rather than to consume it, and that
  capture throttles to roughly `bufcount / lifespan` frames per second — at
  3840x2160 with `-b 7`, raising lifespan to 1000 ms measured 6.96 FPS
  against 30.01 FPS at the 200 ms default.

### Added

- **`vsl-test-framelock`** (`src/test_framelock.c`), a regression harness for
  frame-lock lifetime. It receives a frame, optionally locks it, holds it
  without pumping the client, and compares checksums across the hold: a
  locked frame must be unchanged and an unlocked one must be recycled.

[EDGEAI-1366]: https://au-zone.atlassian.net/browse/EDGEAI-1366

## [2.5.2] - 2026-05-21

Patch release with V4L2 encoder + VSL IPC bug fixes. No public API or ABI
changes — `SOVERSION` stays at `2`, no headers in `include/` change,
exported symbol set is identical to 2.5.1.

### Fixed

- **V4L2 encoder honors `crop_region`** (`lib/encoder_v4l2.c`). The
  `crop_region` parameter to `vsl_encode_frame()` was silently ignored on
  the V4L2 backend (Hantro userspace backend was already wiring it).
  Implemented via `v4l2_buffer.m.planes[0].data_offset` plus
  source-stride `bytesperline`, so the encoder reads only the cropped
  window from a larger source DMA-BUF. Supports BGRA-family (4 bpp) and
  YUYV (2 bpp, even-x required); NV12/I420 with crop returns `EINVAL`
  with a clear message (NV12M plane-separation is a follow-up). Unblocks
  the 4K tile encoder pattern on platforms where the V4L2 backend is
  selected — verified on i.MX 8M Plus (`vsi_v4l2enc`).

  Crop *dimensions* (`crop.width`, `crop.height`) and source geometry are
  latched on the first `vsl_encode_frame()` call because V4L2 `S_FMT` is
  a one-shot. Crop *position* (`crop.x`, `crop.y`) can vary per call —
  the encoder recomputes `data_offset`/`bytesused` each frame, enabling
  panning-ROI scenarios. Subsequent calls that change the latched
  dimensions, source stride, or crop-presence return `EINVAL`.
- **VSL client returns accurate `errno` values** (`lib/client.c`).
  `vsl_frame_trylock` and `vsl_frame_unlock` now return `ESTALE` for
  `VSL_FRAME_ERROR_EXPIRED` (was misleading `EEXIST` "file exists"),
  `EBADMSG` for `VSL_FRAME_ERROR_INVALID_CONTROL` (was `EINVAL`), and
  `ENOLCK` for `VSL_FRAME_TOO_MANY_FRAMES_LOCKED` (was `EMFILE` in
  trylock; unlock was already correct). The values now match the
  existing `vsl_frame_errno()` helper already used by `vsl_frame_wait`.
- **VSL frame lifespan bumped from 90 ms to 200 ms** in
  `videostream stream` (`crates/videostream-cli/src/stream.rs`) and the
  `camhost` example (`src/camhost.c`). The 90 ms (~3 frames at 30 fps)
  window expired frames before slow consumers — anything doing real
  per-frame codec work on 4K — could call `vsl_frame_trylock`, producing
  spurious `ESTALE` errors. 200 ms (~6 frames at 30 fps) absorbs
  socket-queue backlog and variable per-frame work without retaining
  excessive DMA-BUFs.
- **Camera buffer count raised from 4/6 to 8** in `videostream stream`
  and `camhost`. The host invariant `frame_lifespan < (buf_count - 1) *
  (1e9 / FPS)` was violated by the new 200 ms lifespan at 30 fps with
  the prior defaults — could cause periodic camera buffer starvation.
  `buf_count = 8` gives one frame of headroom at 30 fps.

### Changed

- **Internal:** `vsl_frame_trylock` / `vsl_frame_unlock` error handling
  refactored to use the existing `vsl_frame_strerror()` /
  `vsl_frame_errno()` helpers (same pattern `vsl_frame_wait` already
  used). Eliminates ~50 lines of duplicated switch statements and the
  errno-mismatch class of bugs.
- **`vsl-test-encoder-4k-tiles` test tool:** added `-f / --frames N`
  flag to bound the run (validated with `strtol` + error checking;
  rejects non-numeric, zero, negative, and overflowing values with a
  usage message), default output codec changed from HEVC to H.264
  (`.hevc` → `.h264` file extensions) for broader player compatibility,
  and transient VSL trylock failures now skip the frame and continue
  rather than aborting the test.

## [2.5.1] - 2026-04-25

### Added

- **MPLANE V4L2 support for encoder and decoder** — the V4L2 codec backend now
  auto-detects whether the hardware exposes `V4L2_CAP_VIDEO_M2M` (single-plane,
  i.MX 8M Plus Hantro) or `V4L2_CAP_VIDEO_M2M_MPLANE` (multi-plane, i.MX 95
  Wave6) and selects the correct buffer type at open time. No API changes
  required; existing callers work on both platforms transparently.

## [2.5.0] - 2026-04-22

Feature release exposing the V4L2 capture-source frame counter and
format-level colorimetry metadata on the camera API, with naming and
values aligned to the EdgeFirst
[`CameraFrame.msg`](https://github.com/EdgeFirstAI/schemas/blob/main/edgefirst_msgs/msg/CameraFrame.msg)
schema. All additions are source- and ABI-compatible; no existing
symbols change.

### Added

- **`vsl_camera_buffer_sequence()` / `CameraBuffer::sequence()`** — per-buffer
  monotonic frame counter from the capture source. Mirrors
  `struct v4l2_buffer::sequence` on the V4L2 backend (populated by
  `VIDIOC_DQBUF`). Backend-neutral wording so a future libcamera backend
  can map it to `libcamera::FrameMetadata::sequence` without a doc
  change. Tagged `VSL_AVAILABLE_SINCE_2_5`.
- **`vsl_camera_color_space()`, `vsl_camera_color_transfer()`,
  `vsl_camera_color_encoding()`, `vsl_camera_color_range()`** — camera-level
  colorimetry accessors returning raw V4L2 enum values
  (`V4L2_COLORSPACE_*`, `V4L2_XFER_FUNC_*`, `V4L2_YCBCR_ENC_*`,
  `V4L2_QUANTIZATION_*`) captured from the `v4l2_format` struct at
  `vsl_camera_init_device()` time. Values are constant across a
  streamon/streamoff cycle; a return of 0 is the V4L2 `_DEFAULT`
  sentinel. Tagged `VSL_AVAILABLE_SINCE_2_5`.
- **`colorimetry` Rust module** — `ColorSpace`, `ColorTransfer`,
  `ColorEncoding`, `ColorRange` enums matching the `CameraFrame.msg`
  vocabulary (`bt709`, `bt2020`, `srgb`, `smpte170m`, `pq`, `hlg`,
  `linear`, `bt601`, `full`, `limited`). All enums are
  `#[non_exhaustive]` so future V4L2 / libcamera additions do not
  require a breaking change. `CameraReader::color_space()`,
  `color_transfer()`, `color_encoding()`, `color_range()` return
  `Result<Option<T>, Error>` where `None` expresses the V4L2 `_DEFAULT`
  (driver did not resolve) — idiomatic per Microsoft Pragmatic Rust
  Guidelines instead of a sentinel `u32`. All accessors use the
  `libloading` symbol-not-found pattern established by `bytes_per_line`
  in 2.4, so older `libvideostream.so` builds surface
  `Error::SymbolNotFound` rather than aborting.

### Changed

- `Frame::serial()` docstring clarified to disambiguate the IPC
  host-assigned counter (what `Frame::serial` returns) from the
  capture-source counter (what `CameraBuffer::sequence` returns). No
  behavior change; the two counters are independent.

## [2.4.0] - 2026-04-21

Feature release adding the MPLANE-aware camera row-stride accessor requested
in [EDGEAI-1239], together with a scoped subset of the decoder/Frame API
clean-up from [EDGEAI-1238]. The new C symbol
`vsl_camera_buffer_bytes_per_line` is additive; no existing public API
surface changes semantics in this release.

### Added

- **`vsl_camera_buffer_bytes_per_line()` / `CameraBuffer::bytes_per_line()`**
  — returns the exact V4L2-negotiated row stride (bytes, plane 0) for the
  camera buffer, captured from the `v4l2_format` struct written by
  VIDIOC_S_FMT at negotiation time (`fmt.pix.bytesperline` on single-plane
  queues, `fmt.pix_mp.plane_fmt[0].bytesperline` on multi-plane queues).
  Replaces the `length / height` approximation used downstream and is
  correct on drivers that apply hardware row alignment (i.MX8MP Vivante,
  i.MX95 Wave6). Scope is explicitly plane 0; a multi-fd / per-plane
  accessor family is deferred until a concrete non-contiguous FOURCC
  consumer appears. Tagged `VSL_AVAILABLE_SINCE_2_4`.

### Fixed

- `Frame::fourcc()` now returns `Error::SymbolNotFound("vsl_frame_fourcc")`
  when the underlying FFI symbol is unavailable, instead of panicking at
  FFI symbol resolution via the `vsl!` macro's `.expect(...)`. Older
  library builds that lack the symbol can now be detected and handled by
  the caller instead of aborting the process.

### Changed

- The Frame-retention contract — that a live `Frame` returned by
  `Decoder::decode_frame` pins its backing dma-buf slot against decoder
  recycling — is now documented explicitly on `Decoder::create`,
  `Decoder::create_ex`, and cross-referenced from `Frame::trylock` /
  `Frame::unlock`. No behavior change; this codifies what was already true.

### Known limitations (tracked for 3.x)

- `Decoder::create` / `Decoder::create_ex` still accept an `fps: c_int`
  parameter that the current V4L2 and Hantro backends accept but do not
  act on (the V4L2 backend uses a fixed CAPTURE buffer count; Hantro
  stores the value and never reads it). The parameter is retained in
  2.4.0 for source compatibility. A future 3.x release will either wire
  the hint through to actually size the backend's buffer pool or remove
  the parameter entirely.

[EDGEAI-1238]: https://au-zone.atlassian.net/browse/EDGEAI-1238
[EDGEAI-1239]: https://au-zone.atlassian.net/browse/EDGEAI-1239

## [2.3.0] - 2026-04-10

### Breaking

- **`Frame::wrap` renamed to `Frame::from_raw` and marked `unsafe`.** The
  previous safe signature violated Rust's soundness contract by allowing safe
  code to trigger a double-free when combined with `Frame::get_ptr`. Callers
  must now write `unsafe { Frame::from_raw(ptr) }` and uphold the documented
  safety contract: the pointer must come from an ownership-transferring
  libvideostream API (`vsl_frame_init`, `vsl_frame_wait`, `vsl_decode_frame`,
  ...) and must not already be owned by another `Frame`. The return type is
  now `Option<Self>` instead of `Result<Self, ()>`. Reported by Tim Lange
  ([@t1mlange](https://github.com/t1mlange)) in
  [#12](https://github.com/EdgeFirstAI/videostream/issues/12).
- **`Frame::get_ptr` renamed to `Frame::as_ptr`** to match Rust naming
  conventions (`Vec::as_ptr`, `CStr::as_ptr`). The pointer returned is borrowed
  and tied to `&self`'s lifetime; the method remains safe, but callers must
  not pass the pointer to `vsl_frame_release` or `Frame::from_raw`.
- **Removed `impl TryFrom<*mut ffi::VSLFrame> for Frame`.** This conversion
  could not be made sound because `TryFrom::try_from` is a safe trait method.
  Use `unsafe { Frame::from_raw(ptr) }` instead.
- **Removed `Frame::wait`.** It had zero callers in the workspace, duplicated
  `Client::get_frame`, and contained a latent double-free where the wrapper
  `Frame` was aliased without `mem::forget`. Use `client.get_frame(until)`
  directly.

### Fixed

- Fixed soundness hole in the Rust `Frame` API that allowed safe code to
  trigger a double-free via `Frame::wrap` + `Frame::get_ptr`
  ([#12](https://github.com/EdgeFirstAI/videostream/issues/12)).
- Fixed memory leak in `Frame::alloc` where the path `CString` was converted
  via `into_raw` but never reclaimed.
- Replaced two `.unwrap()` panics in `Frame::alloc` (non-UTF-8 paths and paths
  containing interior NUL bytes) with `Error::Io` returns.

### Internal

- Enabled `unsafe_op_in_unsafe_fn = "deny"` lint crate-wide in `videostream`
  per Microsoft Pragmatic Rust Guidelines M-UNSAFE.
- Fixed workspace version inconsistency where the `videostream` workspace
  dependency entry was pinned to 2.1.4 despite the package version being 2.2.2.

### Migration Guide

```rust
// Before
let frame = Frame::wrap(ptr).unwrap();
let raw = frame.get_ptr();
let frame = Frame::wait(&client, 0)?;

// After
let frame = unsafe { Frame::from_raw(ptr) }.expect("non-null");
let raw = frame.as_ptr();
let frame = client.get_frame(0)?;
```

## [2.2.2] - 2026-03-01

### Fixed

- **aarch64 Release Builds**: Enabled VPU, G2D, and Hantro codec backends for aarch64 ZIP
  packages. Previously all hardware acceleration was disabled in release builds, causing
  `vsl_encoder_create_ex: backend hantro not available (compiled out or unsupported)` on
  i.MX 8M Plus and i.MX 95 targets. These backends use dlopen at runtime and do not require
  target libraries at compile time.

## [2.2.1] - 2026-02-12

### Fixed

- Fixed Rust CLI binary (`videostream`) missing from ZIP packages due to CMake
  configure-time `if(EXISTS)` check evaluating before cargo build completes
- Eliminated redundant build.yml trigger on tag push; release workflow now waits
  for CI artifacts instead of rebuilding
- Pinned Rust toolchain to 1.93.1 via `rust-toolchain.toml` to prevent profraw
  incompatibility between build and coverage processing jobs

## [2.2.0] - 2026-02-12

### Added

- **V4L2 Device Discovery API**: New API for automatic detection of cameras, encoders, and decoders
  by capability. Replaces hardcoded device paths with runtime detection.
  - `vsl_v4l2_enumerate()` - List all V4L2 devices with capabilities and formats
  - `vsl_v4l2_enumerate_type(mask)` - Filter devices by type bitmask
  - `vsl_v4l2_find_encoder(codec)` - Find encoder by output codec (H.264/HEVC)
  - `vsl_v4l2_find_decoder(codec)` - Find decoder by input codec
  - `vsl_v4l2_find_camera(format)` - Find camera by pixel format (NV12/YUYV/etc.)
  - `vsl_v4l2_find_camera_with_resolution()` - Find camera by format and resolution
  - `vsl_v4l2_device_enum_formats()` - Enumerate formats for a device
  - `vsl_v4l2_enum_resolutions()` - Get supported resolutions for a format
  - `vsl_v4l2_device_supports_format()` - Check format support
  - `vsl_v4l2_device_type_name()` - Get human-readable device type name
  - `vsl_v4l2_is_compressed_format()` - Check if fourcc is compressed
  - `vsl_v4l2_fourcc_to_string()` - Convert fourcc to printable string
  - Real format enumeration via VIDIOC_ENUM_FMT instead of hardcoded lists
  - Resolution enumeration via VIDIOC_ENUM_FRAMESIZES
  - Memory capability detection (MMAP/USERPTR/DMABUF)

- **DMA Heap USERPTR Allocation**: `vsl_v4l2_alloc_userptr()` allocates USERPTR buffers from
  DMA heap for zero-copy with devices that don't support DMABUF export.
  - `vsl_v4l2_free_userptr()` - Free USERPTR buffer and close FD

- **CLI `devices` Command**: New command to enumerate and filter V4L2 devices:
  - `videostream devices` - List all devices grouped by hardware unit
  - `--cameras` / `--encoders` / `--decoders` / `--converters` - Filter by type
  - `--all` - Show all device nodes (disable grouping)
  - `--verbose` - Show detailed format information
  - `--json` - Machine-readable JSON output
  - Smart grouping by `bus_info` to deduplicate multi-channel hardware

- **Rust V4L2 Module**: Safe Rust wrappers in `videostream::v4l2`:
  - `DeviceEnumerator` - Static methods for device discovery
  - `Device` - Device descriptor with capabilities and formats
  - `Format` / `Resolution` - Format and resolution types
  - `DeviceType` / `MemoryType` / `MemoryCapabilities` - Capability types
  - Comprehensive rustdoc with examples

- **vsl-v4l2-info Utility**: New test utility to demonstrate the discovery API.

### Changed

- **Encoder/Decoder Auto-Detection**: `vsl_encoder_create()` and `vsl_decoder_create()` now
  auto-detect the correct device path by codec capability. Environment variable overrides
  (`VSL_V4L2_ENCODER_DEV`, `VSL_V4L2_DECODER_DEV`) still work for explicit device selection.

- **CLI info Command**: `videostream info --v4l2` now uses the native V4L2 discovery API
  to show real device capabilities and formats instead of sysfs-based heuristics.

- **SOVERSION Bump**: Library SOVERSION changed from 1 to 2 (`libvideostream.so.2`).
  Applications linking against VideoStream must be rebuilt.

- **Rust Client API**: Removed unsound public `Client::release()` method that could trigger
  use-after-free in safe code. Resource cleanup is now handled exclusively by `Drop`. (Fixes #8)

- **Safe String Functions**: Replaced all `strncpy` calls with new `vsl_strcpy_s` and
  `vsl_strncpy_s` functions following C11 Annex K conventions, ensuring null-termination
  and SonarCloud compliance.

### Fixed

- **vslsink DMA Buffer Pool**: Fixed DMA heap memory exhaustion when vslsink copies system memory
  to dmabuf. Previously, a new DMA buffer was allocated for every frame, exhausting the DMA heap
  after ~275 frames (~850MB). Now uses a pre-allocated pool of buffers (default: 8) that are
  reused via round-robin allocation. Added `pool-size` property to configure pool size.

- **vslsink Zero-Copy for All Sources**: Implemented `VslDmaBufBufferPool`, a custom
  `GstVideoBufferPool` subclass that enables zero-copy IPC for ALL upstream sources including
  those that cannot allocate DmaBuf memory themselves (e.g., videotestsrc). The pool:
  - Allocates buffers from `/dev/dma_heap/linux,cma` or `/dev/dma_heap/system`
  - Proposes the pool in `propose_allocation()` so upstream writes directly to shareable memory
  - Uses `gst_dmabuf_allocator_alloc()` to wrap FDs for GStreamer integration
  - Tracks buffer lifecycle with round-robin allocation and automatic recycling

- **Host Socket Error Messages**: Suppressed spurious "Socket operation on non-socket" error
  messages when clients disconnect. Added `ENOTSOCK`, `EBADF`, and `EPIPE` to the list of
  silently handled disconnect errors.

- **vslsink File Descriptor Leak**: Fixed FD leak in cleanup callbacks. When `vsl_frame_attach()`
  duplicates the buffer FD, the dup'd FD was not being closed when a cleanup callback existed
  (since `vsl_frame_unalloc()` skips closing in that case). Both `frame_cleanup()` and
  `dmabuf_pool_cleanup()` now close the dup'd handle.

### Documentation

- Comprehensive Doxygen documentation for all V4L2 API with `@since 2.2` annotations
- `VSL_AVAILABLE_SINCE_2_2` macro decorators on all new functions
- Full Rust rustdoc with examples for docs.rs publication
- V4L2 types moved from internal `lib/v4l2_device.h` to public `include/videostream.h`
- Migrated AI assistant guidelines to `.github/copilot-instructions.md` with skill references
- Merged i.MX 95 hardware documentation into `HARDWARE.md`
- Hash-pinned all GitHub Actions for SPS v2.1 compliance
- Added i.MX 95 to issue template platform dropdowns
- Consolidated duplicate aarch64 toolchain files
- Fixed CONTRIBUTING.md release process to reflect auto-generated `debian/changelog`
- Updated SECURITY.md version support table for 2.x

---

## [2.1.4] - 2026-01-05

### Fixed

- **Release Workflow**: Complete release with trusted publisher configured for `videostream-cli`
  crate on crates.io (2.1.3 failed CLI publishing due to missing trusted publisher)

---

## [2.1.3] - 2026-01-04

### Fixed

- **Release Workflow**: First complete release with all artifacts after fixing crates.io
  workspace publishing and manually registering `videostream-cli` crate

Note: 2.1.1 and 2.1.2 had partial release failures. This is the first complete 2.1.x release.

---

## [2.1.2] - 2026-01-04

### Fixed

- **Cargo Workspace Publishing**: Added `videostream` crate to workspace dependencies with version
  for crates.io publishing (fixes `cargo publish --workspace` failure)

Note: 2.1.1 was partially released (PyPI only) due to crates.io publishing failure.

---

## [2.1.1] - 2026-01-04

### Fixed

- **NOTICE Version** (EDGEAI-993): Fixed NOTICE file version tracking and added verify-version check
- **CI Doctests**: Added Rust doctests to test.yml (nextest doesn't run doctests) and fixed
  non-exhaustive match pattern in decoder.rs doctest

---

## [2.1.0] - 2026-01-04

### Added

- **VideoStream CLI**: Modern Rust CLI application with 5 commands (DE-993)
  - `videostream stream`: Camera → VSL socket streaming (raw/encoded)
  - `videostream record`: Camera → H.264/H.265 Annex-B bitstream recording
  - `videostream receive`: VSL socket client with latency metrics (p50/p95/p99)
  - `videostream info`: Hardware capabilities enumeration (camera, VPU encoder/decoder)
  - `videostream convert`: H.264/H.265 Annex-B → MP4 conversion with SPS parser
  - CLI distributed in `videostream-tools` package alongside legacy `vsl-camhost`
  - Comprehensive integration tests (11 unit + 6 hardware tests)
  - JSON output support for programmatic metrics collection
- **V4L2 Codec Backend** (EDGEAI-982): Hardware encoder/decoder via V4L2 mem2mem API
  - Alternative to Hantro libcodec.so for H.264/HEVC encoding and decoding
  - Supports standard V4L2 stateful codec devices
- **VPU Decoder DMA Heap Support**: DMA buffer allocation for zero-copy decode pipelines
- **Rust API Improvements** (EDGEAI-1001):
  - Added `Rect` type for crop rectangles with `x`, `y`, `width`, `height` fields
  - Added `Debug` trait implementations for `Host`, `Client`, `Frame`, `Encoder`, `Decoder`
  - Added common traits (`Clone`, `Copy`, `PartialEq`, `Eq`, `Hash`) to enums
  - Added `#[non_exhaustive]` attribute to public enums for future compatibility
- **Rust Unit Tests** (EDGEAI-995): Comprehensive test coverage for all Rust modules
  - Tests for `SymbolNotFound` and `HardwareNotAvailable` error handling
  - Tests for library error handling edge cases

### Changed

- **Rust API** (EDGEAI-1001): Removed `get_` prefix from getters per Rust API Guidelines
  - `frame.get_width()` → `frame.width()`
  - `frame.get_height()` → `frame.height()`
  - Similar changes for all accessor methods
- **Rust API**: Replaced `bool` parameter with `Reconnect` enum for type safety
  - `Client::connect(path, true)` → `Client::connect(path, Reconnect::Yes)`

### Fixed

- **VPU Decode Latency**: Eliminated 200ms decode delay by using KICK mode polling
- **IPC Deadlock**: Fixed critical deadlock and memory corruption bugs in host/client IPC
- **Stack Smashing (aarch64)**: Multiple fixes for stack corruption on ARM64 platforms
  - Fixed uninitialized `pollfd.revents` in `vsl_frame_wait`
  - Initialized all VPU structures in decoder
  - Used heap allocation for KICK mode buffer
  - Replaced designated initializers with memset
- **Socket EAGAIN**: Handle EAGAIN in socket operations to prevent client disconnection
- **Memory Leaks**: Resolved memory leaks, hot path allocation, and logic bugs in VPU code
- **V4L2**: Fixed VIDIOC_DQBUF bug by removing incorrect `buf.index = 0` initialization
- **IPC Memory Allocation**: Corrected sizeof in memory allocation for sockets and frames
- **Camera**: Enhanced buffer release logging with trace/warn diagnostics
- **CLI**: Resolved argument short-option conflicts (-d, -f flags)
- **Rust Decoder**: Fixed `create_ex` to use fourcc codec value correctly
- **SonarCloud**: Addressed blocker bugs, security vulnerabilities, and critical code issues
- **Code Quality**: Reduced cognitive complexity across encoder, decoder, client, and host modules

---

## [2.0.0] - 2025-11-27

### Changed

- **BREAKING**: Python package namespace changed from `deepview.videostream` to `videostream`
  - Update imports: `from deepview.videostream import Frame` → `from videostream import Frame`
  - Update imports: `import deepview.videostream as vsl` → `import videostream as vsl`

---

## [1.5.6] - 2025-11-25

### Fixed

- GitHub Actions: Fixed release workflow to properly include PDF documentation in release assets
- GitHub Actions: Improved artifact detection and copying with better error messages

### Added

- Rust crates: Added README.md for `videostream` crate with Rust-specific quick start guide
- Rust crates: Added README.md for `videostream-sys` crate with FFI binding documentation
- Documentation: Added comprehensive examples and usage guides for Rust developers

---

## [1.5.5] - 2025-11-25

### Changed

- Makefile: Default target now displays help instead of building documentation
- Makefile: Added `make doc` target for building PDF documentation (README.pdf, DESIGN.pdf)
- Makefile: Added `make lint` and `make clean` targets for code quality and cleanup
- Documentation: Updated all build instructions to use modern CMake workflow (cmake -S . -B build)
- AGENTS.md: Aligned with SPS v2.0 standards, reduced from 1,280 to 424 lines
- AGENTS.md: Removed duplicated organization-wide rules, added reference to Au-Zone SPS

---

## [1.5.4] - 2025-11-21

### Changed

- Internal documentation improvements to AGENTS.md (AI assistant guidelines)
- No user-facing changes - release verifies updated release process

---

## [1.5.3] - 2025-11-20

### Added

- Makefile automation targets for release process
  - `make format` - Formats C, Rust, and Python code
  - `make test` - Runs tests with proper environment setup
  - `make sbom` - Generates SBOM and verifies license compliance
  - `make verify-version` - Checks all version files are synchronized
  - `make pre-release` - Runs complete pre-release checklist

### Changed

- Improved crates.io publishing using official Trusted Publishers via rust-lang/crates-io-auth-action
- Updated to Rust 1.90+ cargo publish --workspace for simplified multi-crate releases
- Enhanced release process documentation with common pitfalls and solutions
- Expanded AI assistant guidelines with concrete examples from 1.5.2 release learnings

### Fixed

- Release workflow now properly uses crates.io Trusted Publishers (OIDC)
- Removed manual dependency ordering and wait times in crate publishing

---

## [1.5.2] - 2025-11-20

### Fixed

- Documentation: Updated doc/conf.py version to match other version files

---

## [1.5.1] - 2025-11-20

### Fixed

- Release process: Ensured all version files are synchronized correctly

---

## [1.5.0] - 2025-11-19

### Added (Rust bindings only)

- **Dynamic Library Loading**: Rust crates now use runtime dynamic loading via `libloading` crate
  - Rust projects can build on systems without `libvideostream.so` installed (compile-time only)
  - Library loaded lazily at first API call, not at program startup
  - New error variant: `Error::LibraryNotLoaded` when library cannot be found

### Changed (Rust bindings only)

- **BREAKING: Error type renamed**: `VSLError` → `Error`
  - Follows Rust naming conventions (matches `std::io::Error`)
  - **Migration**: Replace all `VSLError` references with `Error` in your code

- **BREAKING: Error enum refactored with specific variants**:
  - Removed catch-all `Other(String)` variant
  - Added specific variants for each error type:
    - `Error::LibraryNotLoaded(libloading::Error)` - library loading failures
    - `Error::Io(io::Error)` - I/O and system call errors
    - `Error::Utf8(Utf8Error)` - UTF-8 conversion errors
    - `Error::CString(NulError)` - CString creation errors (null byte in string)
    - `Error::TryFromInt(TryFromIntError)` - integer conversion errors
    - `Error::NullPointer` - null pointer from C library
  - Implemented `From` trait for automatic error conversion (enables `?` operator)
  - **Migration**: Error matching code must use new variant names

- **BREAKING: All Rust APIs now return `Result` types**:

  ```rust
  // Before (v1.3.x)
  let frame = Frame::new(640, 480, 0, "RGB3");  // Could panic
  let width = frame.width();                     // Returns i32
  
  // After (v1.5.0)
  let frame = Frame::new(640, 480, 0, "RGB3")?;  // Returns Result<Frame, Error>
  let width = frame.width()?;                     // Returns Result<i32, Error>
  ```

- **Function return type changes** (all now return `Result<T, Error>`):
  - `Frame::new()`, `width()`, `height()`, `size()`, `stride()`, `fourcc()`, `serial()`, `timestamp()`, `duration()`, `pts()`, `dts()`, `expires()`, `handle()`, `paddr()`, `path()`, `munmap()`
  - `Client::release()`, `disconnect()`, `set_timeout()`, `path()`
  - `Encoder::create()`, `frame()`
  - `Decoder::create()`, `width()`, `height()`, `crop()`
  - `CameraBuffer::length()`, `timestamp()`
  - `videostream::version()`, `timestamp()`

### Fixed (Rust bindings only)

- Drop implementations now handle library initialization failures gracefully
  - `Frame`, `Client`, `Host`, `Encoder`, `Decoder`, `CameraReader`, `CameraBuffer`
  - Errors during cleanup are silently ignored (cannot propagate from `Drop` trait)

### Removed (Rust bindings only)

- **BREAKING**: Removed `panic!()` calls from public API
  - All error conditions now return `Result` types
  - Callers must handle errors via `?` operator or `.unwrap()`

---

## Rust Migration Guide: v1.3.x → v1.5.0

### Update Error Type References

```rust
// Before
use videostream::VSLError;
fn my_function() -> Result<(), VSLError> { ... }

// After
use videostream::Error;
fn my_function() -> Result<(), Error> { ... }
```

### Update Error Matching

```rust
// Before
match some_operation() {
    Err(VSLError::Other(msg)) => eprintln!("Error: {}", msg),
    ...
}

// After  
match some_operation() {
    Err(Error::LibraryNotLoaded(e)) => eprintln!("Library not found: {}", e),
    Err(Error::Io(e)) => eprintln!("I/O error: {}", e),
    Err(Error::NullPointer) => eprintln!("Null pointer from C library"),
    ...
}
```

### Handle Result Types

```rust
// Before (could panic)
let frame = Frame::new(640, 480, 0, "RGB3");
let width = frame.width();

// After - propagate errors with ?
let frame = Frame::new(640, 480, 0, "RGB3")?;
let width = frame.width()?;

// Or explicitly unwrap (reproduces old panic behavior)
let frame = Frame::new(640, 480, 0, "RGB3").unwrap();
let width = frame.width().unwrap();
```

### Building Without C Library

```bash
# Now works at compile-time (tests require library at runtime)
cargo build --workspace

# To run tests, install C library first:
cd build && cmake .. && make && sudo make install
cargo test --workspace
```

---

## [1.4.0] - 2024-09-25

### Added (C Library)

- **VPU Decoder API**: Hardware-accelerated H.264/HEVC decoding via Hantro VPU
  - `vsl_decoder_create()` - Create decoder instance with target output format and FPS
  - `vsl_decode_frame()` - Decode compressed frame to VSLFrame with return codes
  - `vsl_decoder_width()`, `vsl_decoder_height()` - Query decoded frame dimensions
  - `vsl_decoder_crop()` - Get crop rectangle for decoded frames
  - `vsl_decoder_release()` - Release decoder resources
  - `VSLDecoderCodec` enum for H.264 (AVC) and HEVC codec selection
  - `VSLDecoderRetCode` enum: `VSL_DEC_SUCCESS`, `VSL_DEC_ERR`, `VSL_DEC_INIT_INFO`, `VSL_DEC_FRAME_DEC`

### Changed (C Library)

- Enhanced build system with improved CMake configuration
- Improved CI/CD pipeline for multi-platform testing
- Performance optimizations for embedded platforms

---

## [1.3.0] - 2024

### Added (C Library)

- **VPU Encoder API**: Hardware-accelerated H.264/HEVC encoding via Hantro VC8000e
  - `vsl_encoder_create()` - Create encoder instance with profile, codec, and FPS
  - `vsl_encode_frame()` - Encode VSLFrame to compressed format with optional crop
  - `vsl_encoder_new_output_frame()` - Allocate output frame for encoded data
  - `vsl_encoder_release()` - Release encoder resources
  - `VSLEncoderProfile` enum for quality/bitrate presets (AUTO, 5000_KBPS, 25000_KBPS, 50000_KBPS, 100000_KBPS)

### Changed (C Library)

- Various performance improvements and bug fixes

---

## [1.3.14] - 2024

### C Library

See git commit history for C library changes in versions 1.3.1 through 1.3.14.
Rust bindings were introduced in version 1.4.0.

---

## Support

**For latest releases:**

- GitHub Releases: https://github.com/EdgeFirstAI/videostream/releases
- Documentation: https://doc.edgefirst.ai/

**For security updates:**

- See [SECURITY.md](SECURITY.md) for supported versions and reporting process

**For commercial support:**

- Contact: support@au-zone.com

---

*Last Updated: 2026-01-04*
