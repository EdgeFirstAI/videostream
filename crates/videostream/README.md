# videostream

[![crates.io](https://img.shields.io/crates/v/videostream.svg)](https://crates.io/crates/videostream)
[![Documentation](https://docs.rs/videostream/badge.svg)](https://docs.rs/videostream)
[![License](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](https://github.com/EdgeFirstAI/videostream/blob/main/LICENSE)

Safe Rust bindings for the [VideoStream Library](https://github.com/EdgeFirstAI/videostream) - zero-copy video frame management and distribution for embedded Linux.

## Overview

VideoStream provides inter-process video frame sharing with zero-copy transfers, making it ideal for embedded vision applications that need to distribute camera frames to multiple consumers efficiently.

### Key Features

- **Zero-Copy Frame Sharing** - Uses Linux DmaBuf and POSIX shared memory
- **Multi-Consumer Support** - One producer, multiple concurrent consumers
- **Thread-Safe** - `Client` is `Send + Sync`; `Frame` is `Send`
- **Hardware Acceleration** - V4L2 camera capture and hardware H.264/H.265 encoding and decoding
- **GStreamer Integration** - Pipeline-based video processing

### Use Cases

- **Multi-Process Vision Pipelines** - Share camera frames between detection, tracking, and display
- **Edge AI Applications** - Distribute frames to multiple inference engines
- **Video Recording + Analysis** - Simultaneously record and analyze camera streams
- **Low-Latency Streaming** - Hardware-accelerated encoding with minimal overhead

## Platform Support

- **NXP i.MX8M Plus** - Full hardware acceleration (G2D, Hantro VPU, DmaBuf)
- **NXP i.MX 95** - V4L2 codec (Wave6 VPU), G2D, DmaBuf
- **Generic ARM64/ARMv7** - Software fallback with shared memory
- **x86_64** - Development and testing support

## Requirements

### Runtime Dependencies

The VideoStream C library (`libvideostream.so`) is loaded at runtime and must be installed. Set `VIDEOSTREAM_LIBRARY` to load it from a custom path.

```bash
# Ubuntu/Debian
sudo apt-get install libvideostream

# Or build from source
git clone https://github.com/EdgeFirstAI/videostream
cd videostream
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
sudo cmake --install build
```

### Build Dependencies

Rust 1.88 or newer. The crates do not link against `libvideostream` at build time.

## Quick Start

Add to your `Cargo.toml`:

```toml
[dependencies]
videostream = "2.6"
```

### Host (Frame Producer)

```rust
use videostream::{frame::Frame, host::Host, timestamp};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    // Create a host listening on a UNIX socket
    let host = Host::new("/tmp/videostream.sock")?;

    loop {
        // Allocate a 1920x1080 YUYV frame (stride 0 selects the default)
        let frame = Frame::new(1920, 1080, 0, "YUYV")?;
        frame.alloc(None)?;

        // Write frame data (e.g., from camera)
        let data = frame.mmap_mut()?;
        data.fill(0);
        frame.munmap()?;

        // Publish the frame to connected clients for one second
        let expires = timestamp()? + 1_000_000_000;
        host.post(frame, expires, -1, -1, -1)?;

        // Accept clients, service requests and expire frames
        if host.poll(33)? > 0 {
            host.process()?;
        }
    }
}
```

### Client (Frame Consumer)

```rust
use std::io::ErrorKind;
use videostream::client::{Client, Reconnect};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    // Connect to the host, reconnecting automatically if it restarts
    let client = Client::new("/tmp/videostream.sock", Reconnect::Yes)?;

    loop {
        // Wait for the next frame (0 accepts the next frame)
        match client.get_frame(0) {
            Ok(frame) => {
                // Lock the frame before accessing its data. A frame the host
                // has released, or one from a connection that was lost, is
                // skipped.
                match frame.trylock() {
                    Ok(()) => {}
                    Err(videostream::Error::Io(e))
                        if matches!(
                            e.kind(),
                            ErrorKind::StaleNetworkFileHandle
                                | ErrorKind::ConnectionReset
                                | ErrorKind::BrokenPipe
                        ) =>
                    {
                        continue
                    }
                    Err(e) => return Err(e.into()),
                }
                let data = frame.mmap()?;
                println!(
                    "Received {}x{} frame ({} bytes)",
                    frame.width()?,
                    frame.height()?,
                    data.len()
                );
                frame.munmap()?;
                frame.unlock()?;
            }
            // No frame within the client timeout
            Err(videostream::Error::Io(e)) if e.kind() == ErrorKind::TimedOut => {}
            Err(e) => return Err(e.into()),
        }
    }
}
```

## Architecture

```
┌─────────────┐
│    Host     │  Frame Producer (1)
│  (Producer) │  - Allocates frame pool
└──────┬──────┘  - Publishes frames via IPC
       │
       │ UNIX Socket + DmaBuf FDs
       │
       ├─────────┬─────────┬─────────┐
       │         │         │         │
   ┌───▼───┐ ┌──▼────┐ ┌──▼────┐ ┌──▼────┐
   │Client │ │Client │ │Client │ │Client │  Frame Consumers (N)
   │   #1  │ │   #2  │ │   #3  │ │  ...  │  - Zero-copy access
   └───────┘ └───────┘ └───────┘ └───────┘  - Thread-safe
```

## Safety

This crate provides safe wrappers around the unsafe FFI bindings in [`videostream-sys`](https://crates.io/crates/videostream-sys):

- ✅ Memory safety through RAII and lifetimes
- ✅ Null pointer checks and error handling
- ✅ Automatic resource cleanup (Drop implementations)

## Examples

See the [examples directory](https://github.com/EdgeFirstAI/videostream/tree/main/crates/videostream/examples) for complete applications:

- `test_host_process.rs` - Camera capture, encoding and posting frames from a host process
- `test_client_process.rs` - Frame consumer in a separate process

## Documentation

- [API Documentation](https://docs.rs/videostream)
- [VideoStream Library](https://github.com/EdgeFirstAI/videostream)
- [EdgeFirst Perception](https://doc.edgefirst.ai/test/perception/)

## Contributing

Contributions are welcome! Please see [CONTRIBUTING.md](https://github.com/EdgeFirstAI/videostream/blob/main/CONTRIBUTING.md).

## License

Licensed under the Apache License, Version 2.0. See [LICENSE](https://github.com/EdgeFirstAI/videostream/blob/main/LICENSE) for details.

Copyright © 2025 Au-Zone Technologies

<img referrerpolicy="no-referrer" src="https://px.edgefirst.ai/a.png?x-pxid=5bef1f3d-773e-435e-9978-ebf910586737" alt="" width="1" height="1" style="position:absolute; width:1px; height:1px; opacity:0; pointer-events:none;" />
