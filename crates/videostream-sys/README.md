# videostream-sys

[![crates.io](https://img.shields.io/crates/v/videostream-sys.svg)](https://crates.io/crates/videostream-sys)
[![Documentation](https://docs.rs/videostream-sys/badge.svg)](https://docs.rs/videostream-sys)
[![License](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](https://github.com/EdgeFirstAI/videostream/blob/main/LICENSE)

Low-level FFI bindings for the [VideoStream Library](https://github.com/EdgeFirstAI/videostream) - unsafe bindings to `libvideostream`.

## Overview

`videostream-sys` provides raw, unsafe FFI bindings to the VideoStream C library (`libvideostream`), which offers:

- **Inter-process frame sharing** via DmaBuf and POSIX shared memory
- **V4L2 camera capture** with zero-copy DmaBuf export
- **Hardware H.264/H.265 encoding and decoding** using the Hantro VPU (i.MX 8M Plus) and Wave6 VPU (i.MX 95)
- **GStreamer integration** for multi-process video pipelines

This crate contains the low-level bindings. For safe, idiomatic Rust APIs, use the [`videostream`](https://crates.io/crates/videostream) crate instead.

## Platform Support

- **Linux**: x86_64, aarch64, armv7
- **NXP i.MX8M Plus**: Full hardware acceleration support
- **NXP i.MX 95**: V4L2 codec (Wave6 VPU) support
- **Generic ARM/x64**: Software fallback modes available

## Requirements

### Runtime Dependencies

The VideoStream C library (`libvideostream.so`) is loaded at runtime and must be installed on your system. Set the `VIDEOSTREAM_LIBRARY` environment variable to load it from a custom path.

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

Rust 1.88 or newer. The crate does not link against `libvideostream` at build time.

## Usage

This crate provides raw FFI bindings. **These are unsafe and require careful memory management.**

```rust
use std::ffi::CString;

// Load libvideostream.so
let lib = videostream_sys::init().expect("libvideostream not found");

unsafe {
    // Create a host (frame producer)
    let socket_path = CString::new("/tmp/vsl_socket").unwrap();
    let host = lib.vsl_host_init(socket_path.as_ptr());

    if !host.is_null() {
        // Use the host...

        // Clean up
        lib.vsl_host_release(host);
    }
}
```

All C functions are methods on the `VideoStreamLibrary` returned by `init()`.

**For safe, idiomatic Rust usage, use the [`videostream`](https://crates.io/crates/videostream) crate instead.**

## Building

The bindings in `src/ffi.rs` are generated from `include/videostream.h` by `update.sh` using `bindgen --dynamic-loading`. `libvideostream.so` is loaded at runtime with `libloading`; no link-time dependency exists.

```bash
cargo build
```

## Features

Currently, this crate has no optional features. All bindings are included by default.

## Safety

⚠️ **All functions in this crate are `unsafe`.**

When using these bindings directly, you must ensure:

- Pointers are valid and properly aligned
- Memory lifetimes are correctly managed
- Thread safety is maintained (most functions are not thread-safe)
- Return values are checked for errors (NULL or negative return values with `errno` set)

## Documentation

- [VideoStream C API Documentation](https://github.com/EdgeFirstAI/videostream)
- [Rust bindings (safe API)](https://docs.rs/videostream)
- [crates.io](https://crates.io/crates/videostream-sys)

## License

Licensed under the Apache License, Version 2.0. See [LICENSE](https://github.com/EdgeFirstAI/videostream/blob/main/LICENSE) for details.

Copyright © 2025 Au-Zone Technologies

<img referrerpolicy="no-referrer" src="https://px.edgefirst.ai/a.png?x-pxid=5bef1f3d-773e-435e-9978-ebf910586737" alt="" width="1" height="1" style="position:absolute; width:1px; height:1px; opacity:0; pointer-events:none;" />
