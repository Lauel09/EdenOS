<!-- SPDX-License-Identifier: MPL-2.0 -->

# EdenOS Desktop Quickstart

Launch a full interactive EdenOS desktop session on macOS (Apple Silicon `arm64` with HVF acceleration, or `amd64` with TCG) in a single command. The launcher (`tools/qemu/eden-desktop.sh`, also invoked via `tools/run-desktop-qemu.sh`) builds an isolated disk image without modifying `../build/sysroot-arm64` or `../build/sysroot-amd64`.

## Prerequisites

- Homebrew QEMU and EDK2 firmware installed at `/opt/homebrew/bin/qemu-system-{aarch64,x86_64}` and `/opt/homebrew/share/qemu/edk2-{aarch64,x86_64}-code.fd` (`brew install qemu`).
- Built sysroot in `../build/sysroot-arm64` (and/or `../build/sysroot-amd64`).

## One-Command Launch

### Apple Silicon (`arm64` HVF — auto-detects Retina `2560x1600@2x` or `1920x1080@1x`)

```sh
sh tools/qemu/eden-desktop.sh
```

On a Retina/HiDPI macOS display, the launcher automatically selects `2560x1600 @ 2x` HiDPI; on a non-Retina display (or with `--headless`), it defaults to `1920x1080 @ 1x`.

### Force Retina HiDPI (`2560x1600@2x`) or Standard `1x`

```sh
sh tools/qemu/eden-desktop.sh --preset 2560x1600 --hidpi 2
sh tools/qemu/eden-desktop.sh --preset 1920x1080 --hidpi 1
```

### Compact Window (`1280x800`) or Custom Resolution

```sh
sh tools/qemu/eden-desktop.sh --preset 1280x800
sh tools/qemu/eden-desktop.sh --res 1440x900 --hidpi 1
```

### x86_64 (`amd64` TCG)

```sh
sh tools/qemu/eden-desktop.sh --arch amd64 --preset 1920x1080
```

> `tools/run-desktop-qemu.sh` delegates directly to `tools/qemu/eden-desktop.sh` and supports all the same flags (`--arch`, `--reuse-img`, `--preset`, etc.).

## Logging In & Desktop Shortcuts

- **Interactive Login (default):** `loginwindow` presents the graphical login screen. Sign in with username **`eden`** and password **`edenpass`** (or `root` on the serial console).
- **Skip Login Screen:** Pass `--autologin` to boot straight into the desktop session (`eden.autologin=1`). Pass `--interactive` to explicitly require the login screen.
- **Smooth Mouse & Keyboard:** The launcher attaches `virtio-keyboard-pci`, `virtio-tablet-pci` (absolute pointer — no mouse-grab traps), and `virtio-mouse-pci`.
- **Key Shortcuts:**
  - **`Cmd+Tab`** — Frosted HUD application switcher.
  - **`Ctrl+Cmd+Q`** (`⌃⌘Q`) — Lock screen via `loginwindow`.
  - **Window Traffic Lights** — Close, Minimize, and Zoom on titled windows.

## Persistent vs. Ephemeral Storage

- **Default (Ephemeral `-snapshot`):** Guest disk writes are discarded on exit so the cached disk image stays clean across boots.
- **Persistent Disk (`--persistent`):** Disables `-snapshot` so files, preferences, and settings saved inside EdenOS persist in `--img-dir` (default `/tmp/eden-desktop-live/<arch>`).

```sh
sh tools/qemu/eden-desktop.sh --persistent --img-dir ~/eden-vm-arm64
```

## Audio (`EdenIntelHDA` + macOS CoreAudio)

Intel HD Audio (`ich9-intel-hda` + `hda-duplex`) is attached by default and routed to macOS CoreAudio in GUI mode (or `-audiodev none` in `--headless` mode). Disable audio completely for CI or silent runs with:

```sh
sh tools/qemu/eden-desktop.sh --no-audio
```

## Networking & SSH Forwarding

User-mode SLIRP networking (`virtio-net-pci`, DHCP `10.0.2.15/24`, gateway `10.0.2.2`, DNS `10.0.2.3`) is enabled by default. To forward SSH from your Mac into the guest:

```sh
sh tools/qemu/eden-desktop.sh --ssh-port 2222
```

Then connect from another terminal on your Mac:

```sh
ssh -p 2222 eden@127.0.0.1
```

Disable networking with `--no-net`.

## Host-Guest Shared Folder (`VirtIO-FS` / 9p)

Share any host directory into the guest with `--share`:

```sh
sh tools/qemu/eden-desktop.sh --share ~/Downloads
```

Inside EdenOS (Terminal or serial console), mount the shared tag `edenhost`:

```sh
mkdir -p /mnt/hostshare
/sbin/mount_virtiofs edenhost /mnt/hostshare
ls /mnt/hostshare
```

## Automation, Headless & Troubleshooting

| Flag | Purpose |
| --- | --- |
| `--dry-run` | Print the resolved configuration and exact QEMU command without building images or booting. |
| `--reuse-img` | Skip rebuilding `desktop.esp.img` / `desktop.hfs.img` when already cached in `--img-dir`. |
| `--headless` | Run with `-display none` (no host Cocoa window). |
| `--qmp /tmp/eden.qmp` | Expose a QMP Unix socket for automation and `screendump` captures. |
| `--serial-log /tmp/eden.log` | Capture the guest serial console to a file while keeping stdio active. |
| `--prepare-img` | Stage/build disk images in `--img-dir` without launching QEMU. |
| `--print-mcp-args` | Print exact JSON parameters for `earzu-qemu-mcp`'s `qemu_boot` tool (`auto_tablet: false`, `max_runtime_s: 300`). |
| `--ram 4G --smp 4` | Override guest memory (default `2G`, capped at `4G`) and vCPUs (default `2`). |

## Interactive Agent GUI Testing (`earzu-qemu-mcp`)

The repository ships portable project-level MCP configs (`.mcp.json`, `.gemini/settings.json`, and `opencode.json`) so any contributor or agent client can interactively boot, see, click, drag, and inspect EdenOS without brittle hardcoded QMP scripts:

1. One-time host setup (installs `earzu-qemu-mcp` via `uv` or `pipx` and checks QEMU):
   ```sh
   sh tools/qemu/setup-qemu-mcp.sh
   ```
2. Prepare the image and emit exact `qemu_boot` arguments:
   ```sh
   sh tools/qemu/eden-desktop.sh --arch arm64 --reuse-img --prepare-img --print-mcp-args
   ```
3. Boot via `qemu_boot(...)` (with `auto_tablet=false` and `max_runtime_s=300`), then run the interactive verification loop:
   - `qemu_wait_serial` for `loginwindow` / `SkyLightServer` / `Dock`
   - `qemu_qmp(command="query-mice")` to confirm an active absolute pointer
   - `qemu_screenshot` (PNG) → `qemu_click` / `qemu_drag` / `qemu_type` (with `screenshot={"wait_stable": true}`)
   - `qemu_serial` to confirm `0` panics / `SIGSEGV` / `ReportCrash`
   - `qemu_stop(force=true)` to leave zero orphan QEMU processes.

### Common Checks

- **QEMU or EDK2 not found:** Install via `brew install qemu`, or override paths with `EDEN_QEMU_ARM64`, `EDEN_QEMU_AMD64`, `EDEN_FW_ARM64`, and `EDEN_FW_AMD64`.
- **Stale cached image after a sysroot rebuild:** Drop `--reuse-img` once so the launcher clones the updated sysroot into `--img-dir`.
- **Shared sysroot safety:** The launcher clones `../build/sysroot-{arm64,amd64}` via APFS copy-on-write into a temporary directory before running `tools/mkimage.sh` and deletes the temporary staging tree immediately afterward. The shared sysroots are never modified.
- **Clean shutdown:** Pressing `Ctrl-C` or sending `SIGTERM` triggers the launcher's `trap` handler, cleanly terminating QEMU and removing temporary staging files with zero orphan processes.
