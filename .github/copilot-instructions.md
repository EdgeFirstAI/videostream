# AI Assistant Guidelines for VideoStream

EdgeFirst VideoStream Library provides video I/O for embedded Linux: V4L2 camera capture, hardware codec integration (H.264/H.265), and inter-process frame sharing via DmaBuf.

Organisation-wide process, CI tiers, runner policy and the release chain live in the canonical guide: [EdgeFirstAI/.github copilot-instructions.md](https://github.com/EdgeFirstAI/.github/blob/main/.github/copilot-instructions.md). This file keeps the VideoStream-specific parts.

## Quick Reference

| Item | Value |
|------|-------|
| **Branch** | `feature/EDGEAI-###-description` or `bugfix/EDGEAI-###-description` |
| **Commit** | `EDGEAI-###: Brief description` (50-72 chars) |
| **PR** | Into `main`, opened as draft until ready. Link the JIRA ticket; `ci-gate` must pass |
| **License** | ✅ MIT/Apache/BSD | ⚠️ LGPL (dynamic only) | ❌ GPL/AGPL |
| **Coverage** | 70% minimum, 80%+ for core modules |
| **Output** | ❌ NEVER filter build/test/sbom with head/tail/grep. ✅ Use `tee` |

## Critical Rules

### Rule 1: NEVER Use `cd` Commands

Stay in project root. Use paths instead.

```bash
# ❌ NEVER
cd build && cmake ..

# ✅ ALWAYS
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

### Rule 2: ALWAYS Use Python venv

```bash
# ❌ NEVER
pip install package
pytest tests/

# ✅ ALWAYS
venv/bin/pip install package
venv/bin/pytest tests/
```

### Rule 3: Source env.sh Before Tests

```bash
[ -f env.sh ] && source env.sh
venv/bin/pytest tests/

# Or use make test (handles venv + env.sh automatically)
make test
```

**Security:** env.sh contains ephemeral tokens (<48h). NEVER commit it.

### Rule 4: NEVER Filter Non-Trivial Command Output

```bash
# ❌ NEVER
make test | head -20
cmake --build build 2>&1 | grep -i error

# ✅ ALWAYS (show full output, optionally tee to file)
make test
cmake --build build 2>&1 | tee build-output.log
```

**Exception:** Simple parsing like `grep "VSL_VERSION" include/videostream.h` is fine.

## Technology Stack

- **C11** with `-Wall -Wextra -Werror`, clang-format, negative errno error handling
- **Rust** 1.94.0 pinned in `rust-toolchain.toml` (MSRV 1.88), `cargo fmt`, `cargo clippy -- -D warnings`
- **Python** 3.8+, autopep8, always in venv
- **Build:** CMake 3.14+
- **Dependencies:** GStreamer 1.4+ (LGPL-2.1), GLib 2.0+, pthread
- **Platforms:** NXP i.MX 8M Plus, NXP i.MX 95, ARM64/ARMv7, x86_64
- **Acceleration:** G2D, Hantro VPU (i.MX 8M Plus), Wave6 VPU (i.MX 95), V4L2 DmaBuf

See [HARDWARE.md](../HARDWARE.md) for platform details and tested configurations.

## Build Commands

```bash
# Debug build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)

# Release build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

# Makefile targets
make build             # Build C (coverage), Rust and the editable Python package
make test              # Build, then run tests with coverage
make test-ipc          # Host/client IPC test
make format            # Format C, Rust, Python
make lint              # cargo clippy
make sbom              # SBOM + license + NOTICE check (shared scripts at the CI pin; writes sbom/)
make deb               # Debian packages
make verify-version    # Check version consistency
make pre-release       # All pre-release checks
make doc               # Sphinx + Doxygen HTML
make clean             # Clean artifacts
```

**CMake Options:** `ENABLE_GSTREAMER`, `ENABLE_DMABUF`, `ENABLE_G2D`, `ENABLE_VPU`, `ENABLE_V4L2_CODEC`, `ENABLE_HANTRO_CODEC`, `ENABLE_COVER` (all ON/OFF).

## Cross-Compilation for aarch64

### Using Generic Toolchain

```bash
cmake -S . -B build-aarch64 \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DENABLE_GSTREAMER=OFF

cmake --build build-aarch64 -j$(nproc)
```

### Using Yocto SDK

```bash
# i.MX 8M Plus
source /opt/fsl-imx-xwayland/5.4-zeus/environment-setup-aarch64-poky-linux
cmake -S . -B build-imx8mp -DCMAKE_BUILD_TYPE=Release
cmake --build build-imx8mp -j$(nproc)

# i.MX 95
source /opt/yocto-sdk-imx95-frdm-6.12.49-2.2.0/environment-setup-armv8a-poky-linux
cmake -S . -B build-imx95 -DCMAKE_BUILD_TYPE=Release
cmake --build build-imx95 -j$(nproc)
```

### Rust Cross-Compilation

```bash
CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=aarch64-linux-gnu-gcc \
    LD_LIBRARY_PATH=$PWD/build-aarch64:$LD_LIBRARY_PATH \
    cargo build --release --target aarch64-unknown-linux-gnu
```

### Deploy to Target

```bash
scp build-aarch64/libvideostream.so* root@<target>:/usr/lib/
scp target/aarch64-unknown-linux-gnu/release/videostream root@<target>:/usr/local/bin/
```

## On-Target Debugging and Profiling

Use the following skills for on-target work. Invoke the skill rather than repeating its knowledge inline:

| Task | Skill |
|------|-------|
| CPU profiling, PMU counters, IPC, cache misses | `linux-perf` |
| Kernel function tracing, scheduler analysis | `ftrace` |
| Dynamic kernel/userspace tracing | `ebpf-tracing` |
| Block I/O and storage latency | `blktrace` |
| Perfetto trace file generation | `perfetto` |
| GStreamer pipeline profiling | `gstreamer-profiling` |
| GStreamer plugin development | `gstreamer` |
| NNStreamer ML inference pipelines | `nnstreamer` |
| On-target test execution and coverage | `on-target-testing` |
| Embedded systems constraints | `embedded-systems` |

**Key environment for on-target debugging:**

```bash
# VideoStream debug logging
export VSL_DEBUG=1

# GStreamer debug logging
export GST_DEBUG=vslsink:5,vslsrc:5

# Rust logging
export RUST_LOG=debug

# Verify hardware
ls -la /dev/video* /dev/dma_heap/*
videostream info
```

## i.MX 95 Device Tree Configuration

The i.MX 95 EVK uses device tree overlays to configure camera and display combinations. Pre-built DTBs on the boot partition pair a camera with a specific display, but custom combinations require merging overlays manually. See [HARDWARE.md](../HARDWARE.md) for the overlay compatibility table.

### MIPI Interface Constraints

The 19x19 EVK has two MIPI CSI receive paths. CSI0 uses a dedicated D-PHY (independent, on lpi2c3/I2C3). CSI1 uses a combo PHY shared with MIPI DSI display output (on lpi2c2/I2C2). Overlays named `*-combo.dtbo` use CSI1 and disable DSI display — they cannot coexist with HDMI (ADV7535). Non-combo camera overlays use the dedicated CSI0 and are compatible with any display.

### Creating a Custom DTB (Camera + Display)

When the user needs a camera+display combination that has no pre-built DTB:

1. **List available overlays** on the boot partition:
   ```bash
   ssh <target> 'ls /run/media/boot-mmcblk0p1/*.dtbo'
   ```

2. **Identify overlay conflicts** by decompiling with `dtc` and checking `__fixups__`:
   - Overlays targeting `combo_rx`/`mipi_csi1` conflict with `mipi_dsi`/`adv7535`
   - Overlays targeting `dphy_rx`/`mipi_csi0` conflict with each other (only one CSI0 camera)
   - `neoisp.dtbo` has no conflicts (enables the M2M ISP independently)

3. **Merge overlays** using `fdtoverlay` on the target:
   ```bash
   ssh <target> 'fdtoverlay \
       -i /run/media/boot-mmcblk0p1/imx95-19x19-evk.dtb \
       -o /run/media/boot-mmcblk0p1/<output-name>.dtb \
       /run/media/boot-mmcblk0p1/<overlay1>.dtbo \
       /run/media/boot-mmcblk0p1/<overlay2>.dtbo \
       /run/media/boot-mmcblk0p1/<overlay3>.dtbo && sync'
   ```

4. **Verify the merged DTB** contains all expected nodes:
   ```bash
   ssh <target> 'dtc -I dtb -O dts /run/media/boot-mmcblk0p1/<output-name>.dtb 2>/dev/null | \
       grep -E "(status.*okay|compatible)" | grep -E "(sensor|hdmi|adv7535|neoisp)"'
   ```

5. **Configure u-boot** — the user must set `fdtfile` from the serial console:
   ```
   setenv fdtfile <output-name>.dtb
   saveenv
   boot
   ```
   Note: `fw_printenv` may not be installed. If unavailable, u-boot env must be changed via serial console.

6. **Verify after boot:**
   ```bash
   # Check device tree model loaded
   cat /proc/device-tree/model

   # Check camera sensor node is enabled
   cat /proc/device-tree/soc/bus@42000000/i2c@42540000/os08a20_mipi@36/status

   # Check NeoISP is enabled
   cat /proc/device-tree/soc/isp@4ae00000/status

   # List video devices
   v4l2-ctl --list-devices

   # Test camera with libcamera
   export LIBCAMERA_PIPELINES_MATCH_LIST='nxp/neo,imx8-isi'
   cam -l
   ```

### Common DTB Recipes

| Configuration | Overlays (applied to `imx95-19x19-evk.dtb`) |
|---------------|----------------------------------------------|
| OS08A20 + HDMI + NeoISP | `adv7535.dtbo` + `os08a20.dtbo` + `neoisp.dtbo` |
| OS08A20 + LVDS + NeoISP | Use pre-built `imx95-19x19-evk-os08a20-isp-it6263-lvds0.dtb` |
| AP1302 + HDMI | Use pre-built `imx95-19x19-evk-adv7535-ap1302.dtb` |
| OX05B1S + HDMI + NeoISP | `adv7535.dtbo` + `ox05b1s.dtbo` + `neoisp.dtbo` |

### DTB Naming Convention

Merged DTBs should follow: `imx95-<board>-<camera>-isp-<display>.dtb`

Example: `imx95-19x19-evk-os08a20-isp-adv7535.dtb`

## Testing

```bash
# Recommended
make test

# Manual
[ -f env.sh ] && source env.sh
export VIDEOSTREAM_LIBRARY=./build/libvideostream.so
venv/bin/pytest tests/
```

See [TESTING.md](../TESTING.md) for the full testing strategy including on-target integration tests.

**Coverage:** 70% minimum project-wide, 80%+ for core modules (`lib/host.c`, `lib/client.c`, `lib/frame.c`).

## CI

| Tier | Trigger | What runs |
|------|---------|-----------|
| **Quick** | every push to a non-draft PR | fmt, clippy (x86_64 and aarch64 check-only), nextest, workflow lint and dependency license policy (shared `rust-quick`); pytest and the host/client IPC test (`quick-c`); `release-behind` on `release/*` PRs |
| **Full** | `ci:full` label, merge queue | `videostream-full.yml`: coverage builds on x86_64 and aarch64, on-target lane on a `camera-v4l2` board, SonarCloud; full scancode SBOM (shared `sbom` workflow with `notice-check: warn`, so a NOTICE gap warns instead of failing) |
| **Hardware only** | `ci:hardware` label | the aarch64 build and the on-target lane |
| **Nightly** | schedule, only when `main` moved | Full plus `cargo audit` |

Add `ci:full` before approving a PR that touches the C API, DMA/V4L2/codec code, FFI, workflows or dependencies. The on-target lane runs only for same-repository PRs, pushes, dispatches and the nightly; fork PRs never reach a board.

The board lane runs the C, Python and Rust suites with coverage, the DMA-heap IPC test and `vsl-camhost` capture on `/dev/video3`. Its helpers are in `.github/scripts/`.

## Release Process

A tag deploys; it never builds. See the canonical guide for the full chain.

1. Branch `release/X.Y.Z` from `main`, update the version locations below and move the CHANGELOG `[Unreleased]` entries under `[X.Y.Z] - YYYY-MM-DD`. Run `make pre-release` locally.
2. Push the branch and open a PR to `main` labelled `ci:full`. Every push to the branch runs `release.yml`, which verifies the versions and changelog and builds every artifact: crates, wheel and sdist, ZIP archives, Debian packages, the PDF manual and the SBOM.
3. Merge the PR. `tag-release.yml` creates the annotated `vX.Y.Z` tag once `release.yml` is green for the merged head.
4. The tag runs `publish.yml`, which publishes the already-built artifacts to crates.io, PyPI and the GitHub Release.

Never create `v*` tags by hand.

### Version Locations

| File | Format | Notes |
|------|--------|-------|
| `include/videostream.h` | `#define VSL_VERSION "X.Y.Z"` | Source of truth (CMakeLists.txt parses this) |
| `Cargo.toml` | `version = "X.Y.Z"` | Also the `videostream-sys` and `videostream` workspace dependency versions |
| `pyproject.toml` | `version = "X.Y.Z"` | |
| `doc/conf.py` | `version = 'X.Y.Z'` | Single quotes |
| `crates/videostream-sys/src/ffi.rs` | `VSL_VERSION` constant | Regenerate with `crates/videostream-sys/update.sh` |
| `CHANGELOG.md` | `## [X.Y.Z] - YYYY-MM-DD` | Move items from `[Unreleased]` |
| `NOTICE` | `videostream-sys X.Y.Z` | videostream-sys version line |

`debian/changelog` is auto-generated from `CHANGELOG.md` by `debian/gen-changelog.py` — do **not** edit manually. `release.yml` fails the release PR if any of these disagree with the branch name.

## Architecture Overview

**Pattern:** Host/Client IPC with event-driven frame sharing over UNIX sockets + DmaBuf FD passing.

**Key APIs:**
- `vsl_host_*`, `vsl_client_*`, `vsl_frame_*` — IPC frame sharing
- `vsl_camera_*` — V4L2 camera capture
- `vsl_encoder_*`, `vsl_decoder_*` — Hardware codec
- GStreamer plugins: `vslsink` (producer), `vslsrc` (consumer)
- CLI: `videostream stream|record|convert|devices|receive|info`

**Error handling:** Return negative errno values (e.g., -EINVAL). 0 for success.

See [ARCHITECTURE.md](../ARCHITECTURE.md) for diagrams and detailed design.

## License Policy

| Status | Licenses |
|--------|----------|
| ✅ Allowed | MIT, Apache-2.0, BSD-2/3, ISC, 0BSD, Unlicense, Public Domain |
| ⚠️ Conditional | LGPL (dynamic linking only), MPL-2.0 (external deps only) |
| ❌ Blocked | GPL (any version), AGPL, SSPL, Commons Clause |

Run `make sbom` before any release. CI/CD blocks GPL/AGPL violations automatically.

## Security

- NEVER hardcode credentials; use ephemeral tokens in env.sh
- NEVER commit env.sh
- DmaBuf FDs grant direct memory access — close immediately after use
- Report vulnerabilities: support@au-zone.com (Subject: "Security Vulnerability - VideoStream")

## Key Documentation

- [README.md](../README.md) — Overview and quick start
- [ARCHITECTURE.md](../ARCHITECTURE.md) — Internal design and diagrams
- [TESTING.md](../TESTING.md) — Testing strategy and on-target procedures
- [HARDWARE.md](../HARDWARE.md) — Platform compatibility and camera support
- [CONTRIBUTING.md](../CONTRIBUTING.md) — Development setup and contribution guide
- [CHANGELOG.md](../CHANGELOG.md) — Release history
