# VideoStream Library - Architecture Guide

**Version:** 2.3  
**Last Updated:** 2026-04-24

---

## Overview

VideoStream is a video I/O library for embedded Linux:

- **Zero-Copy IPC** - Share video frames between processes via DmaBuf
- **V4L2 Integration** - Camera capture, hardware codecs, device discovery
- **GStreamer Plugins** - `vslsink`/`vslsrc` elements
- **CLI Tool** - Streaming, recording, device enumeration
- **Rust Bindings** - Safe API over the C library

```mermaid
graph LR
    subgraph Sources
        CAM[V4L2 Camera]
        GST[GStreamer]
    end

    subgraph VideoStream
        IPC[IPC Host/Client]
        ENC[V4L2 Encoder]
        DEC[V4L2 Decoder]
        DISC[Device Discovery]
    end

    subgraph Outputs
        CLI[CLI Recording]
        APP[Application]
    end

    CAM --> IPC
    GST --> IPC
    IPC --> ENC --> CLI
    IPC --> APP
    DEC --> APP
    DISC -.-> CAM
    DISC -.-> ENC
```

---

## System Architecture

```mermaid
graph TB
    subgraph "Host Process"
        H[VSLHost]
        TS[Service Loop]
    end

    subgraph "Client Process"
        C[VSLClient]
    end

    subgraph "IPC"
        US[UNIX Socket]
        FD[FD Passing]
    end

    subgraph "Memory"
        DB[DmaBuf]
    end

    H -->|Push| TS
    TS <-->|Messages| US
    US <-->|Lock/Unlock| C
    TS -->|SCM_RIGHTS| FD
    FD --> C
    C -->|mmap| DB
```

### Components

| Component | Role |
|-----------|------|
| **VSLHost** | Frame pool, client servicing, FD passing |
| **VSLClient** | Connect, receive frames, lock/unlock |
| **VSLFrame** | Frame metadata and memory mapping |
| **vslsink** | GStreamer sink → IPC host |
| **vslsrc** | IPC client → GStreamer source |
| **VSLEncoder** | V4L2 hardware encoding |
| **VSLDecoder** | V4L2 hardware decoding |

### Threading

- **Host**: The library creates no threads. The application drives it by calling `vsl_host_poll()` and `vsl_host_process()` (or `vsl_host_service()` per client socket) in a loop; `vslsink` runs this loop in a GStreamer task
- **Client**: Uses only the calling threads; waits use `poll()` on a non-blocking socket plus a wake pipe, so `vsl_client_disconnect()` from another thread interrupts a wait with `ECANCELED`
- Host operations take a host mutex and client operations take a recursive client mutex

---

## IPC Protocol

### Message Flow

| Message | Direction | Purpose |
|---------|-----------|---------|
| Frame event (`struct vsl_frame_event`) | Host → Client | New frame available; its DmaBuf FD is sent with `SCM_RIGHTS` |
| `VSL_FRAME_TRYLOCK` (`struct vsl_frame_control`) | Client → Host | Request frame access by serial |
| `VSL_FRAME_UNLOCK` (`struct vsl_frame_control`) | Client → Host | Release frame by serial |
| Reply (`struct vsl_frame_event`) | Host → Client | Result of a TRYLOCK or UNLOCK: success or an error (`VSL_FRAME_ERROR_EXPIRED`, `VSL_FRAME_ERROR_INVALID_CONTROL`, `VSL_FRAME_TOO_MANY_FRAMES_LOCKED`) |

A reply has `info.serial` 0 and names its request in `info.pts` (the request's serial) and `info.dts` (the request's message plus one). A frame event has a non-zero `info.serial`. The host drops a frame event for a client whose socket buffer is full, and drops a reply it cannot send; neither disconnects the client. The host allows 20 locked frames per client and answers further locks with `VSL_FRAME_TOO_MANY_FRAMES_LOCKED` (`ENOLCK` on the client). When a client disconnects, the host removes that client's locks.

The client keeps up to 16 requests awaiting replies and waits for each reply within the client timeout (`vsl_client_set_timeout()`, default 1 second). A reply that arrives after its request timed out is matched to that request, and a TRYLOCK whose reply was lost is treated as possibly granted, so the client sends an UNLOCK for it. Unlocking or releasing a frame whose TRYLOCK is still awaiting a reply sends an UNLOCK. When the client cannot send a needed UNLOCK, or all 16 request slots are in use, it closes the connection, which releases its locks on the host. Each frame is tagged with the connection it arrived on, and `vsl_frame_trylock()` on a frame from an earlier connection fails with `ESTALE`. Frame events that arrive while the client waits for a reply are kept (up to 8) for the next `vsl_frame_wait()`. Replies from hosts that do not name their request are matched in arrival order; when such a reply cannot be matched, the client closes the connection.

### Frame Lifecycle

```mermaid
stateDiagram-v2
    [*] --> Available: Host posts frame
    Available --> Locked: Client locks
    Locked --> Available: Last lock released (unlock or disconnect)
    Available --> Recycled: Lifespan expired
    Recycled --> [*]
```

### Camera → IPC → Client Pipeline

```mermaid
sequenceDiagram
    participant CAM as V4L2 Camera
    participant SINK as vslsink
    participant HOST as IPC Host
    participant CLIENT as IPC Client
    participant APP as Application

    CAM->>SINK: DmaBuf frame
    SINK->>HOST: vsl_host_post(frame, lifespan=100ms)
    HOST->>CLIENT: Frame event + FD (SCM_RIGHTS)
    
    Note over CLIENT,APP: FD received immediately - can use for DMA
    
    alt Fast DMA path (within 100ms lifespan)
        CLIENT->>APP: Pass FD to encoder/GPU
        APP->>APP: DMA operation completes
        Note over HOST: Frame auto-recycled after lifespan
    else Slow CPU path (needs extended lifespan)
        CLIENT->>HOST: VSL_FRAME_TRYLOCK (serial)
        HOST->>HOST: Lock count++ (frame cannot expire while locked)
        CLIENT->>APP: mmap(fd) → pixel data
        APP->>APP: CPU processing...
        CLIENT->>HOST: VSL_FRAME_UNLOCK
        HOST->>HOST: Lock count-- (expires normally at 0)
    end
```

### Camera → Encode → File Pipeline

```mermaid
sequenceDiagram
    participant CAM as V4L2 Camera
    participant SINK as vslsink
    participant REC as videostream record
    participant ENC as V4L2 Encoder
    participant FILE as Output File

    CAM->>SINK: DmaBuf frame (NV12)
    SINK->>REC: Frame event + FD
    
    Note over REC,ENC: No lock needed - DMA completes within lifespan
    
    REC->>ENC: Queue frame FD (OUTPUT)
    ENC->>ENC: Hardware encode
    REC->>ENC: Dequeue bitstream (CAPTURE)
    REC->>FILE: Write H.264/HEVC NAL units
    
    Note over SINK: Frame auto-recycled after 100ms
```

### Frame Lock Decision

```mermaid
flowchart TD
    START[Receive frame event + FD] --> USE{How will you<br/>use the frame?}
    
    USE -->|DMA: encoder, GPU, display| FAST{Completes within<br/>100ms lifespan?}
    FAST -->|Yes| DIRECT[Use FD directly<br/>No lock needed]
    DIRECT --> AUTO[Frame auto-recycled<br/>after lifespan]
    
    FAST -->|No| LOCK
    USE -->|CPU: read pixels, process| LOCK[Lock frame<br/>Prevents expiry]
    LOCK --> MMAP[mmap fd → pointer]
    MMAP --> PROCESS[Process data]
    PROCESS --> UNLOCK[Unlock frame]
    UNLOCK --> RECYCLE[Frame recycled once<br/>unlocked and expired]
```

**Lock Guidelines:**

| Access Type | Lock Required | Why |
|-------------|---------------|-----|
| DMA to encoder | **No** | Hardware completes within the frame lifespan |
| DMA to GPU | **No** | Hardware completes within the frame lifespan |
| CPU read/write | **Yes** | Need stable mmap, CPU may be slow |
| ML inference | **Yes** | Processing time unpredictable |
| Multiple clients | **Yes** | Each client locks independently |

---

## GStreamer Integration

### Zero-Copy Flow

```mermaid
flowchart LR
    subgraph Sources
        VT[videotestsrc]
        V4L2[v4l2src]
    end

    subgraph vslsink
        POOL[DmaBuf Pool]
        IPC[IPC Host]
    end

    subgraph Clients
        APP[Application]
        ENC[Encoder]
    end

    VT -->|"Uses pool"| POOL
    V4L2 -->|"Own dmabuf"| IPC
    POOL --> IPC
    IPC -->|"FD"| APP
    IPC -->|"FD"| ENC
```

### Memory Handling

| Source | Memory | Copy Required |
|--------|--------|---------------|
| v4l2src (dmabuf) | DmaBuf | No |
| libcamerasrc (dmabuf) | DmaBuf | No |
| videotestsrc | Pool DmaBuf | No |
| Any (system memory) | Copy to pool | Yes |

### Properties

| Plugin | Property | Description |
|--------|----------|-------------|
| vslsink | `path` | UNIX socket path |
| vslsink | `lifespan` | Lifespan of unlocked frames (ms, default 100) |
| vslsink | `pool-size` | Pre-allocated DmaBuf pool entries for system-memory buffers (1-64, default 8) |
| vslsrc | `path` | Socket to connect |
| vslsrc | `timeout` | Seconds to wait on the host (0-86400, default 1.0) |
| vslsrc | `reconnect` | Auto-reconnect (default true) |
| vslsrc | `pts` / `dts` | Apply the frame's PTS / DTS to the GstBuffer (default true) |

---

## V4L2 Codec Implementation

### Overview

The V4L2 codec backend uses the Linux kernel's V4L2 mem2mem interface to access
VPU hardware through a portable path. It is preferred over the Hantro user-space
codec (libcodec.so) when a V4L2 M2M device is available.

- **Portability**: V4L2 is a standard Linux API — no proprietary binary blobs
- **Zero-copy**: V4L2 DMABUF support enables buffer sharing without copies

The implementation supports two mutually exclusive V4L2 API variants:

| Platform | VPU | V4L2 Capability | Buffer Types |
|----------|-----|----------------|--------------|
| i.MX 8M Plus | Hantro VC8000E | `V4L2_CAP_VIDEO_M2M` | `VIDEO_OUTPUT` / `VIDEO_CAPTURE` (single-plane) |
| i.MX 95 | Chips&Media Wave6 | `V4L2_CAP_VIDEO_M2M_MPLANE` | `VIDEO_OUTPUT_MPLANE` / `VIDEO_CAPTURE_MPLANE` |

The library auto-detects the capability at device open time via `VIDIOC_QUERYCAP`
and stores the resolved buffer types in the encoder/decoder struct. All subsequent
V4L2 operations use these stored types, branching on `multiplanar` where the
`v4l2_format` union members differ (`fmt.pix` vs `fmt.pix_mp`).

### Hardware Architecture

#### i.MX 8M Plus (Hantro VC8000E — Single-Plane M2M)

```mermaid
graph TD
    subgraph IMX8MP["i.MX 8M Plus SoC"]
        direction TB
        subgraph DEC_HW["Decoder Hardware"]
            G1["Hantro G1<br/>H.264, VP8, MPEG-2/4"]
            G2["Hantro G2<br/>HEVC/H.265, VP9"]
        end
        DEC_DRV["vsi_v4l2dec — /dev/video1<br/>V4L2_CAP_VIDEO_M2M"]

        ENC_HW["Hantro VC8000E — Encoder<br/>H.264/HEVC up to 1080p60"]
        ENC_DRV["vsi_v4l2enc — /dev/video0<br/>V4L2_CAP_VIDEO_M2M"]
    end

    G1 --> DEC_DRV
    G2 --> DEC_DRV
    ENC_HW --> ENC_DRV
```

#### i.MX 95 (Chips&Media Wave6 — MPLANE M2M)

```mermaid
graph TD
    subgraph IMX95["i.MX 95 SoC"]
        direction TB
        WAVE6["Chips&Media Wave6<br/>H.264/HEVC up to 4Kp60"]
        ENC95["wave6-enc — M2M_MPLANE"]
        DEC95["wave6-dec — M2M_MPLANE"]
    end

    WAVE6 --> ENC95
    WAVE6 --> DEC95
```

#### Device Nodes

| Platform | Device | Driver | Function | Max Resolution | V4L2 API |
|----------|--------|--------|----------|----------------|----------|
| i.MX 8M Plus | `/dev/video0` | vsi_v4l2enc | H.264/HEVC Encoder | 1920×1080 @ 60fps | Single-plane M2M |
| i.MX 8M Plus | `/dev/video1` | vsi_v4l2dec | H.264/HEVC/VP9 Decoder | 4096×2160 @ 60fps | Single-plane M2M |
| i.MX 95 | auto-discovered | wave6-enc | H.264/HEVC Encoder | 4096×2160 @ 60fps | MPLANE M2M |
| i.MX 95 | auto-discovered | wave6-dec | H.264/HEVC Decoder | 4096×2160 @ 60fps | MPLANE M2M |

> **Note:** Hardware codec capability may exceed the set of codecs currently
> exposed through the VideoStream API. See [Supported Codecs](#supported-codecs)
> for what the library supports today.

### Codec Architecture

```mermaid
graph TB
    subgraph Application
        API[VideoStream API]
    end

    subgraph VideoStream
        DISC[Device Discovery]
        ENC[Encoder]
        DEC[Decoder]
    end

    subgraph Kernel
        M2M[V4L2 mem2mem]
    end

    subgraph Hardware
        VPU[VPU]
    end

    API --> DISC --> ENC & DEC
    ENC & DEC --> M2M --> VPU
```

### Supported Codecs

| Codec | Encode | Decode |
|-------|--------|--------|
| H.264/AVC | ✓ | ✓ |
| H.265/HEVC | ✓ | ✓ |
| VP8 | - | - |
| VP9 | - | - |

### V4L2 mem2mem

V4L2 mem2mem (memory-to-memory) is a kernel framework for hardware codecs that
process data from one buffer queue to another:

```mermaid
flowchart LR
    IN[Source Data] --> OUT[OUTPUT Queue]
    subgraph Device["V4L2 mem2mem Device"]
        OUT -->|Hardware| CAP[CAPTURE Queue]
    end
    CAP --> RESULT[Result Data]
```

| Operation | OUTPUT | CAPTURE |
|-----------|--------|---------|
| Encode | Raw NV12, YUYV, I420, RGBA, BGRA or ARGB | H.264/HEVC |
| Decode | H.264/HEVC | Raw NV12 |

**Buffer flow:**

1. Application queues source buffer to OUTPUT (`VIDIOC_QBUF`)
2. Hardware processes data
3. Application dequeues result from CAPTURE (`VIDIOC_DQBUF`)
4. Application returns buffer to OUTPUT (`VIDIOC_QBUF`)

### MPLANE vs Single-Plane

The two V4L2 API variants are **mutually exclusive per device** — each device
advertises exactly one capability. Detection priority: check
`V4L2_CAP_VIDEO_M2M_MPLANE` first, then `V4L2_CAP_VIDEO_M2M`.

Key differences:

| Aspect | Single-Plane (M2M) | Multi-Plane (M2M_MPLANE) |
|--------|-------------------|-------------------------|
| Buffer types | `VIDEO_OUTPUT` / `VIDEO_CAPTURE` | `VIDEO_OUTPUT_MPLANE` / `VIDEO_CAPTURE_MPLANE` |
| Format union | `fmt.pix` | `fmt.pix_mp` |
| Buffer offset | `buf.m.offset` | `planes[0].m.mem_offset` |
| Buffer FD | `buf.m.fd` | `planes[0].m.fd` |
| Bytes used | `buf.bytesused` | `planes[0].bytesused` |
| `buf.length` meaning | Buffer size in bytes | Number of planes |

For MPLANE, the decoder currently forces contiguous NV12 with `num_planes=1`
because NV12M handling would require multi-plane buffer management and
per-plane DMA-BUF offset plumbing that is not implemented in this path.

### Device Discovery

```mermaid
flowchart TD
    SCAN[Scan /dev/video*] --> CAP{Capabilities}
    CAP -->|VIDEO_CAPTURE| CAMERA[Camera]
    CAP -->|VIDEO_M2M / M2M_MPLANE| M2M{Format check}
    M2M -->|Compressed output| ENCODER
    M2M -->|Compressed input| DECODER
    M2M -->|Raw both| ISP
```

| Type | Description | Examples |
|------|-------------|----------|
| Camera | VIDEO_CAPTURE | mxc-isi, neoisp |
| Encoder | M2M, compressed out | wave6-enc, vsi_v4l2enc |
| Decoder | M2M, compressed in | wave6-dec, vsi_v4l2dec |
| ISP | M2M, raw both (scaler, converter) | mxc-isi-m2m |

### Platform Support

| Platform | Encoder | Decoder | Camera | V4L2 API |
|----------|---------|---------|--------|----------|
| i.MX 95 | wave6-enc | wave6-dec | mxc-isi-cap | M2M_MPLANE |
| i.MX 8M Plus | vsi_v4l2enc | vsi_v4l2dec | VIV | M2M (single-plane) |

### Backend Selection

The library supports both V4L2 and Hantro backends with runtime selection and
automatic fallback.

> **Hantro backend:** The Hantro user-space codec (`libcodec.so` /
> `vpu_wrapper`) is used for BSPs that lack V4L2 M2M kernel drivers. On
> platforms with V4L2 support, the V4L2 backend is preferred.

#### Backend Enum

```c
typedef enum {
    VSL_CODEC_BACKEND_AUTO,     // Auto-detect best backend (default)
    VSL_CODEC_BACKEND_HANTRO,   // Force libcodec.so/vpu_wrapper
    VSL_CODEC_BACKEND_V4L2,     // Force V4L2 kernel driver
} VSLCodecBackend;
```

#### Extended API

```c
// Extended create functions with explicit backend selection
VSLDecoder* vsl_decoder_create_ex(uint32_t codec, int fps,
                                   VSLCodecBackend backend);
VSLEncoder* vsl_encoder_create_ex(VSLEncoderProfile profile,
                                   uint32_t codec, int fps,
                                   VSLCodecBackend backend);

// Original API uses AUTO backend (backwards compatible)
// vsl_decoder_create() calls vsl_decoder_create_ex(..., VSL_CODEC_BACKEND_AUTO)
```

#### Environment Variable Override

```bash
VSL_CODEC_BACKEND=hantro ./my_app   # Force Hantro even if V4L2 available
VSL_CODEC_BACKEND=v4l2 ./my_app     # Force V4L2 (fail if unavailable)
VSL_CODEC_BACKEND=auto ./my_app     # Auto-detect (default)
```

The V4L2 device paths can be overridden with `VSL_V4L2_ENCODER_DEV` and `VSL_V4L2_DECODER_DEV`. Without an override the library searches for a device that supports the requested codec and falls back to `/dev/video0` (encoder) and `/dev/video1` (decoder).

#### Auto-Detection Logic

```c
// Backend selection priority (for VSL_CODEC_BACKEND_AUTO):
//
// 1. Check VSL_CODEC_BACKEND environment variable
// 2. Find the V4L2 encoder/decoder device (VSL_V4L2_*_DEV override,
//    H.264 capability search, then /dev/video0 or /dev/video1)
//    - Query VIDIOC_QUERYCAP
//    - Accept V4L2_CAP_VIDEO_M2M or V4L2_CAP_VIDEO_M2M_MPLANE
//    - Prefer V4L2 if the device is usable
// 3. Fallback to Hantro if V4L2 unavailable
//    - Check read/write access to /dev/mxc_hantro_vc8000e (encoder)
//      or /dev/mxc_hantro (decoder)
// 4. Fail with ENODEV if no backend is available
```

#### Compile-Time Configuration

```cmake
option(ENABLE_V4L2_CODEC "Enable V4L2 mem2mem codec backend" ON)
option(ENABLE_HANTRO_CODEC "Enable Hantro libcodec.so codec backend" ON)
```

Both options are available on Linux (not macOS). The Hantro backend is built only when `ENABLE_VPU` (default ON) is also enabled. A backend that is compiled out makes `vsl_decoder_create_ex()` and `vsl_encoder_create_ex()` fail with `ENOTSUP` when it is requested.

### Decoder Implementation

The V4L2 decoder (`lib/decoder_v4l2.c`) accepts H.264 and HEVC and outputs contiguous NV12.

| Queue | Memory | Buffers | Content |
|-------|--------|---------|---------|
| OUTPUT | `V4L2_MEMORY_MMAP` | 4 (2 MB each) | Compressed bitstream, copied in by `vsl_decode_frame()` |
| CAPTURE | `V4L2_MEMORY_DMABUF` | 8 | Decoded frames, allocated from the DMA heap with `vsl_frame_alloc()` |

#### Data Structures

```c
struct vsl_decoder_v4l2 {
    VSLCodecBackend backend;         // First field; used for dispatch
    int fd;                          // V4L2 device fd

    // Resolved buffer types (set at init from QUERYCAP)
    uint32_t output_type;            // VIDEO_OUTPUT or VIDEO_OUTPUT_MPLANE
    uint32_t capture_type;           // VIDEO_CAPTURE or VIDEO_CAPTURE_MPLANE
    bool     multiplanar;            // true for M2M_MPLANE devices

    VSLDecoderCodec codec;           // VSL_DEC_H264 or VSL_DEC_HEVC
    int             fps;
    uint32_t        out_fourcc;      // NV12
    int             width, height;
    VSLRect         crop_region;

    struct { int count; struct vsl_v4l2_output_buffer  buffers[4]; ... } output;
    struct { int count; struct vsl_v4l2_capture_buffer buffers[8]; ... } capture;

    bool initialized, output_streaming, streaming, source_change_pending;
};
```

#### Initialization

`vsl_decoder_create_v4l2(codec, fps)`:

1. Selects the device from `VSL_V4L2_DECODER_DEV`, `vsl_v4l2_find_decoder()`, or `/dev/video1`, and opens it `O_RDWR | O_NONBLOCK`
2. Queries capabilities and resolves `multiplanar`, `output_type` and `capture_type`
3. Sets the OUTPUT format (H.264 or HEVC, 2 MB `sizeimage`), requests and mmaps the OUTPUT buffers
4. Subscribes to `V4L2_EVENT_SOURCE_CHANGE`
5. Sets a preliminary CAPTURE format and requests the CAPTURE buffers

On MPLANE devices the CAPTURE format is forced to contiguous NV12 with `num_planes = 1`; a driver that returns a different plane count fails with `ENOTSUP`.

#### Decode Loop

`vsl_decode_frame_v4l2()` copies the compressed data into a free OUTPUT buffer and queues it, starts OUTPUT streaming when needed, drains V4L2 events, and dequeues a decoded CAPTURE buffer when one is ready. The dequeued buffer is returned as a `VSLFrame`; releasing that frame re-queues its CAPTURE buffer. It returns `VSL_DEC_SUCCESS`, `VSL_DEC_INIT_INFO`, `VSL_DEC_FRAME_DEC` or `VSL_DEC_ERR`.

#### Resolution Change

A `V4L2_EVENT_SOURCE_CHANGE` event sets `source_change_pending`. On the next decode call `handle_resolution_change()` stops CAPTURE streaming, releases the CAPTURE frames and buffers, reads the new format, allocates and queues new CAPTURE buffers, and restarts CAPTURE streaming.

### Encoder Implementation

The V4L2 encoder (`lib/encoder_v4l2.c`) outputs H.264 or HEVC.

| Queue | Memory | Buffers | Content |
|-------|--------|---------|---------|
| OUTPUT | `V4L2_MEMORY_DMABUF` | 4 | Raw frames imported from the source `VSLFrame` |
| CAPTURE | `V4L2_MEMORY_MMAP` | 4 (2 MB each) | Compressed bitstream, copied into the destination frame |

Supported input fourccs are NV12, YUYV/YUY2, I420, RGBA, BGRA and ARGB, each as a single contiguous plane. The RGB formats use the `vsi_v4l2enc` driver-specific pixel format codes.

#### Data Structures

```c
struct vsl_encoder_v4l2 {
    VSLCodecBackend backend;         // First field; used for dispatch
    int fd;                          // V4L2 device fd

    // Resolved buffer types (set at init from QUERYCAP)
    uint32_t output_type;            // VIDEO_OUTPUT or VIDEO_OUTPUT_MPLANE
    uint32_t capture_type;           // VIDEO_CAPTURE or VIDEO_CAPTURE_MPLANE
    bool     multiplanar;            // true for M2M_MPLANE devices

    VSLEncoderProfile profile;
    uint32_t          output_fourcc; // H264 or HEVC
    int               fps;
    int               width, height, stride;
    uint32_t          input_fourcc, v4l2_input_fmt;
    int               num_input_planes;

    struct { bool valid; int width, height, source_width,
             source_height, source_stride; } crop;

    struct { int count; struct vsl_v4l2_enc_output_buffer  buffers[4]; ... } output;
    struct { int count; struct vsl_v4l2_enc_capture_buffer buffers[4]; ... } capture;

    bool initialized, streaming;
};
```

#### Initialization

`vsl_encoder_create_v4l2(profile, codec, fps)` selects the device from `VSL_V4L2_ENCODER_DEV`, `vsl_v4l2_find_encoder()`, or `/dev/video0`, opens it, and resolves the buffer types from `VIDIOC_QUERYCAP`. The queues are configured on the first `vsl_encode_frame()` call, when the source dimensions and format are known.

#### Encode Frame

`vsl_encode_frame_v4l2(encoder, source, destination, crop_region, keyframe)` queues the source frame's DMA-BUF to the OUTPUT queue, polls for completion, dequeues the CAPTURE buffer, copies the bitstream into `destination`, and sets `*keyframe` from `V4L2_BUF_FLAG_KEYFRAME`. It returns the encoded size in bytes, or -1 on error.

#### Encoder Configuration

`configure_encoder()` runs before the queues request buffers. The bitrate comes from the `VSLEncoderProfile` and is limited to the highest codec level (5.1) the resolution and frame rate allow; the GOP size equals the frame rate (one keyframe per second); the H.264 profile is High and the HEVC profile is Main. Rate control is CBR with frame-level and macroblock-level control enabled.

### Cropping and 4K Tiling

`vsl_encode_frame()` takes an optional `crop_region` that encodes a sub-rectangle of the source frame. The i.MX 8M Plus Hantro VC8000E encoder supports 1920×1080, so a 4K source can be encoded as four 1920×1080 tiles, one encoder per tile:

```mermaid
block-beta
    columns 2
    block:SRC["4K Source — 3840×2160"]:2
        columns 2
        T0["Tile 0 — Top-Left\n1920×1080"]
        T1["Tile 1 — Top-Right\n1920×1080"]
        T2["Tile 2 — Bot-Left\n1920×1080"]
        T3["Tile 3 — Bot-Right\n1920×1080"]
    end
```

- **Hantro backend**: the crop rectangle is passed to the encoder at initialization and stays fixed.
- **V4L2 backend**: cropping requires an MPLANE device and a BGRA, RGBA, ARGB or YUYV source. The crop width and height, and the source dimensions and stride, are fixed by the first call; the crop position can change per call. The encoder sets the OUTPUT format to the crop size with the source stride as `bytesperline` and sets `data_offset` on each queued buffer. Other combinations fail with `EINVAL`.

### V4L2 Control IDs

**Decoder:** none.

**Encoder:**

```c
V4L2_CID_MPEG_VIDEO_BITRATE
V4L2_CID_MPEG_VIDEO_BITRATE_MODE
V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE
V4L2_CID_MPEG_VIDEO_MB_RC_ENABLE
V4L2_CID_MPEG_VIDEO_GOP_SIZE
V4L2_CID_MPEG_VIDEO_H264_PROFILE
V4L2_CID_MPEG_VIDEO_H264_LEVEL
V4L2_CID_MPEG_VIDEO_HEVC_PROFILE
V4L2_CID_MPEG_VIDEO_HEVC_LEVEL
```

### References

1. [V4L2 Stateful Decoder Interface](https://www.kernel.org/doc/html/latest/userspace-api/media/v4l/dev-decoder.html)
2. [V4L2 Stateful Encoder Interface](https://www.kernel.org/doc/html/latest/userspace-api/media/v4l/dev-encoder.html)
3. [V4L2 DMABUF](https://www.kernel.org/doc/html/latest/userspace-api/media/v4l/dmabuf.html)
4. [NXP i.MX 8M Plus Reference Manual](https://www.nxp.com/docs/en/reference-manual/IMX8MPRM.pdf)

---

## CLI Tool

### Architecture

```mermaid
graph TB
    subgraph CLI
        CMD[Commands]
    end

    subgraph Rust
        BIND[videostream crate]
    end

    subgraph C
        LIB[libvideostream.so]
    end

    CMD --> BIND --> LIB
```

### Commands

| Command | Purpose |
|---------|---------|
| `stream` | Camera → IPC socket |
| `record` | Camera → H.264/H.265 file |
| `convert` | Annex B → MP4 |
| `devices` | V4L2 device discovery |
| `receive` | IPC → performance test |
| `info` | System capabilities |

---

## Example Pipelines

### Camera to IPC

```bash
# Terminal 1: Host
gst-launch-1.0 v4l2src ! vslsink path=/tmp/cam

# Terminal 2: Client
videostream receive /tmp/cam
```

### Camera to Recording

```bash
videostream record --device /dev/video0 --format NV12 -t 10 output.h264

videostream convert output.h264 output.mp4
```

### IPC to Encoding

```bash
# Terminal 1: Camera stream
gst-launch-1.0 libcamerasrc ! vslsink path=/tmp/vsl

# Terminal 2: Encode from IPC
videostream record --ipc /tmp/vsl --backend v4l2 -t 5 video.h264
```
