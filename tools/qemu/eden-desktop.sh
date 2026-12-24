#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# eden-desktop.sh -- Dual-arch (arm64 HVF + amd64 TCG) interactive QEMU desktop
# launcher for EdenOS.
#
# Builds a desktop disk image into an isolated output directory without ever
# mutating ../build/sysroot-{arm64,amd64}, then launches QEMU with VirtIO-GPU,
# smooth absolute HID, Intel HDA CoreAudio, SLIRP virtio-net (+ optional SSH
# forwarding), and optional VirtIO-FS/9p host folder sharing.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$REPO/../build" 2>/dev/null && pwd -P || printf '%s' "$REPO/../build")

probe_homebrew_prefix() {
    if [ -n "${HOMEBREW_PREFIX:-}" ]; then
        printf '%s' "$HOMEBREW_PREFIX"
    elif command -v brew >/dev/null 2>&1; then
        brew --prefix 2>/dev/null || true
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        /opt/homebrew/bin/brew --prefix 2>/dev/null || printf '/opt/homebrew'
    elif [ -x /usr/local/bin/brew ]; then
        /usr/local/bin/brew --prefix 2>/dev/null || printf '/usr/local'
    fi
}

BREW_PREFIX=$(probe_homebrew_prefix)
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:$PATH"

probe_qemu_bin() {
    _qname="$1"
    if command -v "$_qname" >/dev/null 2>&1; then
        command -v "$_qname"
    elif [ -n "$BREW_PREFIX" ] && [ -x "$BREW_PREFIX/bin/$_qname" ]; then
        printf '%s' "$BREW_PREFIX/bin/$_qname"
    else
        printf '%s' "$_qname"
    fi
}

probe_qemu_fw() {
    _fwname="$1"
    for _dir in "${BREW_PREFIX:+$BREW_PREFIX/share/qemu}" /usr/local/share/qemu /usr/share/qemu; do
        if [ -n "$_dir" ] && [ -f "$_dir/$_fwname" ]; then
            printf '%s' "$_dir/$_fwname"
            return 0
        fi
    done
    printf '%s' "${BREW_PREFIX:-/usr/local}/share/qemu/$_fwname"
}

# --------------------------------------------------------------------------
# Defaults
# --------------------------------------------------------------------------
HOST_ARCH=$(uname -m 2>/dev/null || echo arm64)
case "$HOST_ARCH" in
    arm64|aarch64) ARCH="arm64" ;;
    *)             ARCH="amd64" ;;
esac

PRESET=""
CUSTOM_RES=""
HIDPI=""
RAM="2G"
SMP="2"
SHARE_DIR=""
SSH_PORT=""
NO_NET=0
NO_AUDIO=0
REUSE_IMG=0
IMG_DIR=""
PERSISTENT=0
AUTOLOGIN=0
HEADLESS=0
QMP_SOCK=""
SERIAL_LOG=""
DRY_RUN=0
PRINT_MCP_ARGS=0
PREPARE_IMG=0
SYSROOT_MODE="auto"
SYSROOT_SOURCE="live"
LAST_GOOD_GEN=""
LAST_GOOD_COMMIT=""
LAST_GOOD_STAMP=""
ZOOM_TO_FIT="auto"
COCOA_SCALING="headless"

# True if an unscaled RES_W x RES_H window fits the main host screen.
# Defaults to unscaled (returns 0) when no host GUI screen can be queried (e.g. --dry-run in CI).
host_fits_unscaled() {
    case "${EDEN_HOST_FITS_UNSCALED:-}" in
        1|true|yes) return 0 ;;
        0|false|no) return 1 ;;
    esac
    [ "$(uname -s 2>/dev/null || true)" = "Darwin" ] || return 0
    _fits=$(osascript -l JavaScript -e "ObjC.import('AppKit'); var s = \$.NSScreen.mainScreen;
        if (!s || s.isNil()) { 'unknown'; } else {
        var v = s.visibleFrame.size, k = s.backingScaleFactor;
        ($RES_W / k <= v.width && $RES_H / k + 32 <= v.height) ? 'true' : 'false'; }" 2>/dev/null || true)
    [ "$_fits" != "false" ]
}

usage() {
    cat <<'EOF'
Usage: tools/qemu/eden-desktop.sh [OPTIONS]

Dual-arch (arm64 HVF + amd64 TCG) interactive QEMU desktop launcher for EdenOS.
Shared sysroots (../build/sysroot-{arm64,amd64}) are treated as strictly read-only.

Options:
  --arch arm64|amd64            Target architecture (default: arm64 on Apple Silicon)
  --preset 1280x800|1920x1080|2560x1600
                                Display resolution preset (default: 2560x1600 on Retina
                                host displays, else 1920x1080)
  --res WxH                     Custom display resolution (overrides --preset)
  --hidpi 1|2                   Retina backing scale (default: auto-detected from host
                                display; 2 for >=2560x1440, else 1)
  --ram SIZE                    Guest RAM, e.g. 2G, 4G, 2048M (default: 2G, capped at 4G)
  --smp N                       vCPU count (default: 2)
  --share DIR                   Share host directory into guest as mount tag 'edenhost'
                                (mount inside guest: /sbin/mount_virtiofs edenhost /mnt/hostshare)
  --ssh-port PORT               Forward host 127.0.0.1:PORT -> guest :22
  --no-net                      Disable virtio-net-pci SLIRP networking
  --no-audio                    Disable Intel HDA audio device
  --reuse-img                   Reuse cached disk images in --img-dir if present
  --img-dir DIR                 Directory for staged disk images
                                (default: /tmp/eden-desktop-last-good/<arch> or
                                /tmp/eden-desktop-live/<arch>)
  --last-good                   Use atomic last-known-good snapshot
                                (../build/last-good/<arch>/current/sysroot; default for
                                interactive launches when present)
  --live                        Use live ../build/sysroot-<arch> directly (bypass last-good)
  --persistent                  Write changes directly to disk image (disables -snapshot)
  --autologin                   Auto-login to desktop session (via boot-args & staged overlay)
  --interactive                 Show graphical loginwindow login screen (default)
  --headless                    Run without a host GUI window (-display none)
  --zoom-to-fit                 Force Cocoa zoom-to-fit scaling (default: unscaled if it fits)
  --no-zoom-to-fit              Force unscaled Cocoa window (-display cocoa)
  --qmp PATH                    Expose QMP control socket at unix:PATH
  --serial-log FILE             Tee serial console output to FILE
  --prepare-img                 Stage/build disk images without launching QEMU
  --print-mcp-args              Print JSON arguments for earzu-qemu-mcp qemu_boot and exit
  --dry-run                     Print resolved plan and QEMU command without running
  -h, --help                    Show this help message

Examples:
  tools/qemu/eden-desktop.sh
  tools/qemu/eden-desktop.sh --preset 2560x1600 --hidpi 2 --share ~/Downloads --ssh-port 2222
  tools/qemu/eden-desktop.sh --arch amd64 --preset 1920x1080 --reuse-img
  tools/qemu/eden-desktop.sh --dry-run
EOF
}

die() {
    printf 'eden-desktop: error: %s\n' "$*" >&2
    exit 1
}

warn() {
    printf 'eden-desktop: warning: %s\n' "$*" >&2
}

detect_host_retina() {
    # Optional override for testing/CI (0 = non-Retina, 1 = Retina)
    case "${EDEN_HOST_RETINA:-}" in
        1|true|yes) return 0 ;;
        0|false|no) return 1 ;;
    esac
    [ "$(uname -s 2>/dev/null || true)" = "Darwin" ] || return 1
    [ -x /usr/bin/python3 ] || return 1
    /usr/bin/python3 - <<'PY' >/dev/null 2>&1
import ctypes, sys
try:
    cg = ctypes.CDLL("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics")
    cg.CGMainDisplayID.restype = ctypes.c_uint32
    cg.CGDisplayCopyDisplayMode.argtypes = [ctypes.c_uint32]
    cg.CGDisplayCopyDisplayMode.restype = ctypes.c_void_p
    cg.CGDisplayModeGetPixelWidth.argtypes = [ctypes.c_void_p]
    cg.CGDisplayModeGetPixelWidth.restype = ctypes.c_size_t
    cg.CGDisplayModeGetWidth.argtypes = [ctypes.c_void_p]
    cg.CGDisplayModeGetWidth.restype = ctypes.c_size_t
    cg.CGDisplayModeRelease.argtypes = [ctypes.c_void_p]
    did = cg.CGMainDisplayID()
    mode = cg.CGDisplayCopyDisplayMode(did) if did else None
    if not mode:
        sys.exit(1)
    pw = cg.CGDisplayModeGetPixelWidth(mode)
    w = cg.CGDisplayModeGetWidth(mode)
    cg.CGDisplayModeRelease(mode)
    sys.exit(0 if (w > 0 and pw >= w * 2) else 1)
except Exception:
    sys.exit(1)
PY
}

# --------------------------------------------------------------------------
# Argument parsing
# --------------------------------------------------------------------------
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)        [ $# -ge 2 ] || die "--arch requires a value"; ARCH="$2"; shift 2 ;;
        --arch=*)      ARCH="${1#*=}"; shift ;;
        --preset)      [ $# -ge 2 ] || die "--preset requires a value"; PRESET="$2"; CUSTOM_RES=""; shift 2 ;;
        --preset=*)    PRESET="${1#*=}"; CUSTOM_RES=""; shift ;;
        --res)         [ $# -ge 2 ] || die "--res requires WxH"; CUSTOM_RES="$2"; shift 2 ;;
        --res=*)       CUSTOM_RES="${1#*=}"; shift ;;
        --hidpi)       [ $# -ge 2 ] || die "--hidpi requires 1 or 2"; HIDPI="$2"; shift 2 ;;
        --hidpi=*)     HIDPI="${1#*=}"; shift ;;
        --ram)         [ $# -ge 2 ] || die "--ram requires a value"; RAM="$2"; shift 2 ;;
        --ram=*)       RAM="${1#*=}"; shift ;;
        --smp)         [ $# -ge 2 ] || die "--smp requires a value"; SMP="$2"; shift 2 ;;
        --smp=*)       SMP="${1#*=}"; shift ;;
        --share)       [ $# -ge 2 ] || die "--share requires a directory"; SHARE_DIR="$2"; shift 2 ;;
        --share=*)     SHARE_DIR="${1#*=}"; shift ;;
        --ssh-port)    [ $# -ge 2 ] || die "--ssh-port requires a port"; SSH_PORT="$2"; shift 2 ;;
        --ssh-port=*)  SSH_PORT="${1#*=}"; shift ;;
        --no-net)      NO_NET=1; shift ;;
        --no-audio)    NO_AUDIO=1; shift ;;
        --reuse-img)   REUSE_IMG=1; shift ;;
        --img-dir)     [ $# -ge 2 ] || die "--img-dir requires a directory"; IMG_DIR="$2"; shift 2 ;;
        --img-dir=*)   IMG_DIR="${1#*=}"; shift ;;
        --last-good)   SYSROOT_MODE="last-good"; shift ;;
        --live)        SYSROOT_MODE="live"; shift ;;
        --persistent)  PERSISTENT=1; shift ;;
        --autologin)   AUTOLOGIN=1; shift ;;
        --interactive) AUTOLOGIN=0; shift ;;
        --headless)       HEADLESS=1; shift ;;
        --zoom-to-fit)    ZOOM_TO_FIT="on"; shift ;;
        --no-zoom-to-fit) ZOOM_TO_FIT="off"; shift ;;
        --qmp)            [ $# -ge 2 ] || die "--qmp requires a socket path"; QMP_SOCK="$2"; shift 2 ;;
        --qmp=*)       QMP_SOCK="${1#*=}"; shift ;;
        --serial-log)  [ $# -ge 2 ] || die "--serial-log requires a file path"; SERIAL_LOG="$2"; shift 2 ;;
        --serial-log=*) SERIAL_LOG="${1#*=}"; shift ;;
        --prepare-img) PREPARE_IMG=1; shift ;;
        --print-mcp-args) PRINT_MCP_ARGS=1; shift ;;
        --dry-run)     DRY_RUN=1; shift ;;
        -h|--help)     usage; exit 0 ;;
        *)             die "unknown option: $1 (try --help)" ;;
    esac
done

# --------------------------------------------------------------------------
# Validate options
# --------------------------------------------------------------------------
case "$ARCH" in
    arm64)
        MKA="arm64"
        ENV_SYSROOT="${EDEN_SYSROOT_ARM64:-}"
        LIVE_SYSROOT="$BUILD/sysroot-arm64"
        QEMU_BIN="${EDEN_QEMU_ARM64:-$(probe_qemu_bin qemu-system-aarch64)}"
        FW_PATH="${EDEN_FW_ARM64:-$(probe_qemu_fw edk2-aarch64-code.fd)}"
        ;;
    amd64)
        MKA="x86_64"
        ENV_SYSROOT="${EDEN_SYSROOT_AMD64:-}"
        LIVE_SYSROOT="$BUILD/sysroot-amd64"
        QEMU_BIN="${EDEN_QEMU_AMD64:-$(probe_qemu_bin qemu-system-x86_64)}"
        FW_PATH="${EDEN_FW_AMD64:-$(probe_qemu_fw edk2-x86_64-code.fd)}"
        ;;
    *)
        die "invalid --arch '$ARCH' (expected arm64 or amd64)"
        ;;
esac

LAST_GOOD_CUR="${EDEN_LAST_GOOD_DIR:-$BUILD/last-good}/$ARCH/current"
LAST_GOOD_SYSROOT="$LAST_GOOD_CUR/sysroot"

if [ "$SYSROOT_MODE" = "last-good" ]; then
    [ -d "$LAST_GOOD_SYSROOT" ] || \
        die "no last-known-good $ARCH snapshot found at $LAST_GOOD_SYSROOT (promote one via: sh tools/fleet/last-good.sh promote $ARCH)"
    SYSROOT="$LAST_GOOD_SYSROOT"
    SYSROOT_SOURCE="last-good"
elif [ "$SYSROOT_MODE" = "live" ] || [ -n "$ENV_SYSROOT" ]; then
    SYSROOT="${ENV_SYSROOT:-$LIVE_SYSROOT}"
    SYSROOT_SOURCE="live"
elif [ "$HEADLESS" -eq 0 ] && [ "$PREPARE_IMG" -eq 0 ] && [ "$PRINT_MCP_ARGS" -eq 0 ]; then
    if [ -d "$LAST_GOOD_SYSROOT" ]; then
        SYSROOT="$LAST_GOOD_SYSROOT"
        SYSROOT_SOURCE="last-good"
    else
        SYSROOT="$LIVE_SYSROOT"
        SYSROOT_SOURCE="live"
        if [ "$DRY_RUN" -eq 0 ]; then
            warn "no last-known-good $ARCH snapshot yet; using live sysroot (promote with: sh tools/fleet/last-good.sh promote $ARCH)"
        fi
    fi
else
    SYSROOT="$LIVE_SYSROOT"
    SYSROOT_SOURCE="live"
fi

if [ "$SYSROOT_SOURCE" = "last-good" ]; then
    LAST_GOOD_GEN=$(readlink "$LAST_GOOD_CUR" 2>/dev/null || printf 'current')
    LAST_GOOD_COMMIT=$(tr -d '\r\n' < "$LAST_GOOD_CUR/commit.txt" 2>/dev/null || printf 'unknown')
    LAST_GOOD_STAMP=$(tr -d '\r\n' < "$LAST_GOOD_CUR/timestamp.txt" 2>/dev/null || printf 'unknown')
fi

if [ -z "$CUSTOM_RES" ] && [ -z "$PRESET" ]; then
    if [ "$HIDPI" = "2" ]; then
        PRESET="2560x1600"
    elif [ "$HIDPI" = "1" ]; then
        PRESET="1920x1080"
    elif [ "$HEADLESS" -eq 0 ] && detect_host_retina; then
        PRESET="2560x1600"
        HIDPI="2"
    else
        PRESET="1920x1080"
        HIDPI="1"
    fi
fi

if [ -n "$CUSTOM_RES" ]; then
    RES="$CUSTOM_RES"
else
    case "$PRESET" in
        1280x800|1920x1080|2560x1600) RES="$PRESET" ;;
        *) die "invalid --preset '$PRESET' (expected 1280x800, 1920x1080, or 2560x1600)" ;;
    esac
fi

case "$RES" in
    *x*)
        RES_W="${RES%x*}"
        RES_H="${RES#*x}"
        ;;
    *)
        die "invalid resolution '$RES' (expected WxH, e.g. 1920x1080)"
        ;;
esac
case "$RES_W" in ''|*[!0-9]*) die "invalid resolution width '$RES_W'" ;; esac
case "$RES_H" in ''|*[!0-9]*) die "invalid resolution height '$RES_H'" ;; esac
if [ "$RES_W" -lt 640 ] || [ "$RES_H" -lt 480 ] || [ "$RES_W" -gt 7680 ] || [ "$RES_H" -gt 4320 ]; then
    die "resolution ${RES_W}x${RES_H} out of supported range (640x480..7680x4320)"
fi

if [ -z "$HIDPI" ]; then
    if [ "$RES_W" -ge 2560 ] && [ "$RES_H" -ge 1440 ]; then
        HIDPI="2"
    else
        HIDPI="1"
    fi
fi
case "$HIDPI" in
    1|2) ;;
    *) die "invalid --hidpi '$HIDPI' (expected 1 or 2)" ;;
esac

case "$SMP" in ''|*[!0-9]*) die "invalid --smp '$SMP' (expected positive integer)" ;; esac
if [ "$SMP" -lt 1 ] || [ "$SMP" -gt 16 ]; then
    die "--smp must be between 1 and 16 (got $SMP)"
fi

# Parse and cap --ram at 4G (4096M)
RAM_UPPER=$(printf '%s' "$RAM" | tr 'a-z' 'A-Z')
case "$RAM_UPPER" in
    *G)
        RAM_NUM="${RAM_UPPER%G}"
        case "$RAM_NUM" in ''|*[!0-9]*) die "invalid --ram '$RAM'" ;; esac
        RAM_MB=$((RAM_NUM * 1024))
        ;;
    *M)
        RAM_NUM="${RAM_UPPER%M}"
        case "$RAM_NUM" in ''|*[!0-9]*) die "invalid --ram '$RAM'" ;; esac
        RAM_MB="$RAM_NUM"
        ;;
    *)
        case "$RAM_UPPER" in ''|*[!0-9]*) die "invalid --ram '$RAM' (use e.g. 2G or 2048M)" ;; esac
        RAM_MB="$RAM_UPPER"
        ;;
esac
if [ "$RAM_MB" -lt 512 ]; then
    die "--ram must be at least 512M (got $RAM)"
fi
if [ "$RAM_MB" -gt 4096 ]; then
    warn "--ram $RAM exceeds safe cap of 4G; capping guest RAM to 4G"
    RAM="4G"
    RAM_MB=4096
fi

if [ -n "$SSH_PORT" ]; then
    case "$SSH_PORT" in ''|*[!0-9]*) die "invalid --ssh-port '$SSH_PORT'" ;; esac
    if [ "$SSH_PORT" -lt 1 ] || [ "$SSH_PORT" -gt 65535 ]; then
        die "--ssh-port must be 1..65535 (got $SSH_PORT)"
    fi
    if [ "$NO_NET" -eq 1 ]; then
        warn "--ssh-port ignored because --no-net was specified"
        SSH_PORT=""
    fi
fi

if [ -n "$SHARE_DIR" ]; then
    if [ "$DRY_RUN" -eq 0 ] && [ ! -d "$SHARE_DIR" ]; then
        die "--share directory does not exist: $SHARE_DIR"
    fi
    if [ -d "$SHARE_DIR" ]; then
        SHARE_DIR=$(CDPATH= cd -- "$SHARE_DIR" && pwd -P)
    fi
fi

if [ -z "$IMG_DIR" ]; then
    if [ "$SYSROOT_SOURCE" = "last-good" ]; then
        IMG_DIR="/tmp/eden-desktop-last-good/$ARCH"
    else
        IMG_DIR="/tmp/eden-desktop-live/$ARCH"
    fi
fi
DISK_IMG="$IMG_DIR/desktop.img"
ESP_IMG="$IMG_DIR/desktop.esp.img"
HFS_IMG="$IMG_DIR/desktop.hfs.img"
MODE_STAMP="$IMG_DIR/.display-mode"
REQ_DISPLAY_MODE="${RES_W}x${RES_H}@${HIDPI}x"
if [ "$SYSROOT_SOURCE" = "last-good" ]; then
    REQ_CACHE_STAMP="${REQ_DISPLAY_MODE}:${LAST_GOOD_GEN}"
else
    REQ_CACHE_STAMP="${REQ_DISPLAY_MODE}"
fi

# --------------------------------------------------------------------------
# Cleanup trap (zero orphan QEMU processes, zero leftover temp dirs)
# --------------------------------------------------------------------------
STAGE_ROOT=""
QEMU_PID=""

cleanup() {
    _rc=$?
    if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
        kill -TERM "$QEMU_PID" 2>/dev/null || true
        _i=0
        while [ "$_i" -lt 20 ] && kill -0 "$QEMU_PID" 2>/dev/null; do
            sleep 0.1
            _i=$((_i + 1))
        done
        kill -KILL "$QEMU_PID" 2>/dev/null || true
        wait "$QEMU_PID" 2>/dev/null || true
    fi
    if [ -n "$STAGE_ROOT" ] && [ -d "$STAGE_ROOT" ]; then
        rm -rf "$STAGE_ROOT"
    fi
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

# --------------------------------------------------------------------------
# Build QEMU command line
# --------------------------------------------------------------------------
BOOT_ARGS=""
if [ "$ARCH" = "arm64" ]; then
    BOOT_ARGS="serial=3"
fi
if [ "$AUTOLOGIN" -eq 1 ]; then
    BOOT_ARGS="${BOOT_ARGS:+$BOOT_ARGS }eden.autologin=1"
fi

# Drive locking: disable locking in snapshot mode; enable in persistent mode
if [ "$PERSISTENT" -eq 1 ]; then
    LOCK_OPT=""
else
    LOCK_OPT=",file.locking=off"
fi

# Build argv in positional parameters cleanly (POSIX-safe, handles spaces)
set -- "$QEMU_BIN"
if [ "$ARCH" = "arm64" ]; then
    set -- "$@" \
        -M virt,gic-version=3,highmem=on \
        -accel hvf \
        -cpu host \
        -m "$RAM" \
        -smp "$SMP" \
        -bios "$FW_PATH" \
        -drive "if=none,id=esp,format=raw,file=${ESP_IMG}${LOCK_OPT}" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=${HFS_IMG}${LOCK_OPT}" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device "virtio-gpu-pci,xres=${RES_W},yres=${RES_H}"
else
    set -- "$@" \
        -M q35 \
        -cpu Penryn \
        -m "$RAM" \
        -smp "$SMP" \
        -accel tcg \
        -device virtio-rng-pci \
        -drive "file=${ESP_IMG},format=raw${LOCK_OPT}" \
        -drive "file=${HFS_IMG},format=raw${LOCK_OPT}" \
        -drive "if=pflash,format=raw,readonly=on,file=${FW_PATH}" \
        -vga none \
        -device "virtio-gpu-pci,xres=${RES_W},yres=${RES_H}"
fi

# Keyboard + absolute tablet pointer. A mouse device as well would put the QEMU window into
# relative mode: it then grabs the host pointer, and the guest pointer drifts away from it.
set -- "$@" \
    -device virtio-keyboard-pci,id=vkbd \
    -device virtio-tablet-pci,id=vtab
# HB-GUI-interact-gate.sh also tests a relative mouse, through QMP.
[ "${EDEN_QEMU_REL_MOUSE:-0}" = 0 ] || set -- "$@" -device virtio-mouse-pci,id=vmouse

# Audio: Intel HDA (ich9) + hda-duplex backed by host CoreAudio (or none in headless CI)
if [ "$NO_AUDIO" -eq 0 ]; then
    if [ "$HEADLESS" -eq 1 ]; then
        AUD_BACKEND="none"
    else
        AUD_BACKEND="coreaudio"
    fi
    set -- "$@" \
        -audiodev "${AUD_BACKEND},id=aud0" \
        -device ich9-intel-hda \
        -device hda-duplex,audiodev=aud0
fi

# Networking: SLIRP user-mode + virtio-net-pci (+ optional SSH hostfwd)
if [ "$NO_NET" -eq 0 ]; then
    if [ -n "$SSH_PORT" ]; then
        NETDEV_OPT="user,id=net0,hostfwd=tcp:127.0.0.1:${SSH_PORT}-:22"
    else
        NETDEV_OPT="user,id=net0"
    fi
    set -- "$@" \
        -netdev "$NETDEV_OPT" \
        -device virtio-net-pci,netdev=net0
fi

# Host-guest shared folder (VirtIO-FS / 9p)
if [ -n "$SHARE_DIR" ]; then
    set -- "$@" \
        -fsdev "local,id=hostshare,path=${SHARE_DIR},security_model=none" \
        -device virtio-9p-pci,fsdev=hostshare,mount_tag=edenhost,disable-legacy=on
fi

# Snapshot vs persistent storage
if [ "$PERSISTENT" -eq 0 ]; then
    set -- "$@" -snapshot
fi

# Display
if [ "$HEADLESS" -eq 1 ]; then
    set -- "$@" -display none -monitor none -no-reboot
    # A panicked guest that resets then stays paused, for a test to look at it.
    if [ "$ARCH" = "amd64" ] || [ "${EDEN_QEMU_HOLD_ON_RESET:-0}" != 0 ]; then
        set -- "$@" -no-shutdown
    fi
else
    # Unscaled, the window shows the guest pixel for pixel. A scaled window starts tiny, and QEMU
    # squashes the pointer a little more each time it is resized, so scale only if we must.
    case "$ZOOM_TO_FIT" in
        on)
            COCOA_SCALING="zoom-to-fit (explicit)"
            set -- "$@" -display cocoa,zoom-to-fit=on,zoom-interpolation=on
            ;;
        off)
            COCOA_SCALING="unscaled (explicit)"
            set -- "$@" -display cocoa
            ;;
        *)
            if host_fits_unscaled; then
                COCOA_SCALING="unscaled"
                set -- "$@" -display cocoa
            else
                COCOA_SCALING="zoom-to-fit (host screen smaller)"
                set -- "$@" -display cocoa,zoom-to-fit=on,zoom-interpolation=on
            fi
            ;;
    esac
fi

# QMP control socket (unix:/path or pipe:/prefix for sandboxed CI)
if [ -n "$QMP_SOCK" ]; then
    case "$QMP_SOCK" in
        pipe:*)
            _qmp_pipe="${QMP_SOCK#pipe:}"
            set -- "$@" -chardev "pipe,id=qmp0,path=${_qmp_pipe}" -mon chardev=qmp0,mode=control
            ;;
        *)
            set -- "$@" -qmp "unix:${QMP_SOCK},server=on,wait=off"
            ;;
    esac
fi

# Serial console (+ optional log capture)
if [ -n "$SERIAL_LOG" ]; then
    set -- "$@" -chardev "stdio,id=ser0,logfile=${SERIAL_LOG},signal=off" -serial chardev:ser0
else
    set -- "$@" -serial stdio
fi

# --------------------------------------------------------------------------
# Print startup summary
# --------------------------------------------------------------------------
print_summary() {
    printf '=== EdenOS Desktop Launcher (P7-GM2) ===\n'
    printf '  Arch       : %s (%s)\n' "$ARCH" "$([ "$ARCH" = arm64 ] && echo 'HVF' || echo 'TCG')"
    printf '  Display    : %sx%s @ %sx HiDPI (%s)\n' "$RES_W" "$RES_H" "$HIDPI" "$COCOA_SCALING"
    printf '  Resources  : RAM=%s SMP=%s\n' "$RAM" "$SMP"
    printf '  Session    : %s (%s)\n' \
        "$([ "$AUTOLOGIN" -eq 1 ] && echo 'autologin' || echo 'interactive loginwindow [eden / eden]')" \
        "$([ "$PERSISTENT" -eq 1 ] && echo 'persistent disk' || echo 'ephemeral -snapshot')"
    printf '  Audio      : %s\n' "$([ "$NO_AUDIO" -eq 1 ] && echo 'disabled' || printf 'ich9-intel-hda (%s)' "$AUD_BACKEND")"
    if [ "$NO_NET" -eq 1 ]; then
        printf '  Network    : disabled\n'
    elif [ -n "$SSH_PORT" ]; then
        printf '  Network    : virtio-net-pci (SLIRP, ssh -p %s eden@127.0.0.1)\n' "$SSH_PORT"
    else
        printf '  Network    : virtio-net-pci (SLIRP)\n'
    fi
    if [ -n "$SHARE_DIR" ]; then
        printf '  Shared Dir : %s -> tag=edenhost\n' "$SHARE_DIR"
        printf '               Inside guest: mkdir -p /mnt/hostshare && /sbin/mount_virtiofs edenhost /mnt/hostshare\n'
    fi
    printf '  Image Dir  : %s%s\n' "$IMG_DIR" "$([ "$REUSE_IMG" -eq 1 ] && echo ' (reuse if present)' || echo '')"
    [ -n "$QMP_SOCK" ] && printf '  QMP Socket : unix:%s\n' "$QMP_SOCK"
    [ -n "$SERIAL_LOG" ] && printf '  Serial Log : %s\n' "$SERIAL_LOG"
    if [ "$SYSROOT_SOURCE" = "last-good" ]; then
        printf '  Sysroot    : %s (read-only, last-good commit=%s promoted=%s; pass --live for mutable sysroot)\n' \
            "$SYSROOT" "$LAST_GOOD_COMMIT" "$LAST_GOOD_STAMP"
    else
        printf '  Sysroot    : %s (read-only)\n' "$SYSROOT"
    fi
}

print_mcp_json() {
    if [ "$ARCH" = "arm64" ]; then
        _mcp_arch="aarch64"
        _mcp_machine="virt,gic-version=3,highmem=on"
        _mcp_accel="hvf"
        _mcp_cpu="host"
        _mcp_extra="-bios ${FW_PATH} -device virtio-rng-device -device ahci,id=ahci0 -drive if=none,id=root,format=raw,file=${HFS_IMG}${LOCK_OPT} -device ide-hd,drive=root,bus=ahci0.0 -device virtio-gpu-pci,xres=${RES_W},yres=${RES_H}"
    else
        _mcp_arch="x86_64"
        _mcp_machine="q35"
        _mcp_accel="tcg"
        _mcp_cpu="Penryn"
        _mcp_extra="-device virtio-rng-pci -drive file=${HFS_IMG},format=raw${LOCK_OPT} -drive if=pflash,format=raw,readonly=on,file=${FW_PATH} -vga none -device virtio-gpu-pci,xres=${RES_W},yres=${RES_H}"
    fi
    _mcp_extra="${_mcp_extra} -device virtio-keyboard-pci,id=vkbd -device virtio-tablet-pci,id=vtab"
    if [ "$NO_AUDIO" -eq 0 ]; then
        _mcp_extra="${_mcp_extra} -audiodev none,id=aud0 -device ich9-intel-hda -device hda-duplex,audiodev=aud0"
    fi
    if [ "$NO_NET" -eq 0 ]; then
        if [ -n "$SSH_PORT" ]; then
            _mcp_extra="${_mcp_extra} -netdev user,id=net0,hostfwd=tcp:127.0.0.1:${SSH_PORT}-:22 -device virtio-net-pci,netdev=net0"
        else
            _mcp_extra="${_mcp_extra} -netdev user,id=net0 -device virtio-net-pci,netdev=net0"
        fi
    fi
    if [ -n "$SHARE_DIR" ]; then
        _mcp_extra="${_mcp_extra} -fsdev local,id=hostshare,path=${SHARE_DIR},security_model=none -device virtio-9p-pci,fsdev=hostshare,mount_tag=edenhost,disable-legacy=on"
    fi
    if [ "$PERSISTENT" -eq 0 ]; then
        _mcp_extra="${_mcp_extra} -snapshot"
    fi
    /usr/bin/python3 - "$ARCH" "$_mcp_arch" "$_mcp_machine" "$_mcp_accel" "$_mcp_cpu" "$RAM_MB" "$SMP" "$ESP_IMG" "$_mcp_extra" <<'PY'
import json, sys
arch_label, qarch, machine, accel, cpu, ram_mb, smp, disk, extra = sys.argv[1:10]
payload = {
    "name": f"edenos-{arch_label}",
    "arch": qarch,
    "machine": machine,
    "accel": accel,
    "cpu": cpu,
    "memory_mb": int(ram_mb),
    "smp": int(smp),
    "disk": disk,
    "auto_tablet": False,
    "no_reboot": True,
    "no_shutdown": True,
    "max_runtime_s": 300,
    "extra_args": extra,
}
print(json.dumps(payload, indent=2))
PY
}

if [ "$PRINT_MCP_ARGS" -eq 1 ] && [ "$PREPARE_IMG" -eq 0 ]; then
    print_mcp_json
    exit 0
fi

if [ "$PRINT_MCP_ARGS" -eq 0 ]; then
    print_summary
fi

if [ "$DRY_RUN" -eq 1 ]; then
    printf '\nDRY-RUN QEMU COMMAND:\n'
    _first=1
    for _arg in "$@"; do
        if [ "$_first" -eq 1 ]; then
            printf '  %s' "$_arg"
            _first=0
        else
            case "$_arg" in
                *[[:space:]]*) printf ' "%s"' "$_arg" ;;
                *)             printf ' %s' "$_arg" ;;
            esac
        fi
    done
    printf '\n'
    exit 0
fi

# --------------------------------------------------------------------------
# Host tool & sysroot validation
# --------------------------------------------------------------------------
[ -x "$QEMU_BIN" ] || die "QEMU binary not found: $QEMU_BIN (install via: brew install qemu)"
[ -f "$FW_PATH" ]  || die "UEFI firmware not found: $FW_PATH"
[ -d "$SYSROOT" ]  || die "sysroot not found: $SYSROOT"

mkdir -p "$IMG_DIR"
if [ -n "$SERIAL_LOG" ]; then
    mkdir -p "$(dirname -- "$SERIAL_LOG")"
fi
if [ -n "$QMP_SOCK" ]; then
    case "$QMP_SOCK" in
        pipe:*)
            mkdir -p "$(dirname -- "${QMP_SOCK#pipe:}")"
            ;;
        *)
            mkdir -p "$(dirname -- "$QMP_SOCK")"
            rm -f "$QMP_SOCK"
            ;;
    esac
fi

# --------------------------------------------------------------------------
# Build disk image from an isolated APFS clone (NEVER mutates $SYSROOT)
# --------------------------------------------------------------------------
NEED_STAGE=0
if [ "$REUSE_IMG" -eq 0 ] || [ ! -f "$ESP_IMG" ] || [ ! -f "$HFS_IMG" ]; then
    NEED_STAGE=1
else
    _cached_mode=""
    if [ -f "$MODE_STAMP" ]; then
        _cached_mode=$(tr -d '\r\n' < "$MODE_STAMP" 2>/dev/null || true)
    fi
    if [ "$_cached_mode" != "$REQ_CACHE_STAMP" ]; then
        printf '[eden-desktop] Cached mode/snapshot (%s) != requested (%s); re-staging %s image...\n' \
            "${_cached_mode:-missing}" "$REQ_CACHE_STAMP" "$ARCH" >&2
        NEED_STAGE=1
    else
        printf '[eden-desktop] Reusing cached %s image in %s (%s)\n' \
            "$ARCH" "$IMG_DIR" "$REQ_CACHE_STAMP" >&2
    fi
fi

# Name desktop programs that do not match the source tree. A caller with its own sysroot
# or a last-good snapshot intentionally decouples from the live tree, so only check live.
if [ "$SYSROOT_SOURCE" = "live" ]; then
    _stale_img=""
    if [ "$NEED_STAGE" -eq 0 ] && [ "$SYSROOT" = "$BUILD/sysroot-$ARCH" ]; then
        _stale_img="$HFS_IMG"
    fi
    sh "$REPO/tools/fleet/gui-programs.sh" stale "$SYSROOT" "$_stale_img" | while IFS= read -r _line; do
        warn "$_line"
    done || true
fi

if [ "$NEED_STAGE" -eq 1 ]; then
    printf '[eden-desktop] Staging isolated %s root copy (sysroot stays read-only)...\n' "$ARCH" >&2
    STAGE_ROOT="$IMG_DIR/.stage-root.$$"
    rm -rf "$STAGE_ROOT"
    # Fast APFS copy-on-write clone on macOS (target must not pre-exist), falling back to cp -a
    if ! cp -cR "$SYSROOT" "$STAGE_ROOT" 2>/dev/null; then
        rm -rf "$STAGE_ROOT"
        mkdir -p "$STAGE_ROOT"
        cp -a "$SYSROOT/." "$STAGE_ROOT/"
    fi

    # Strip gate-only autorun commands and internal test harnesses from /Applications (P0-LIVE-5)
    rm -f "$STAGE_ROOT/usr/local/share/gate-cmds.sh"
    if [ -d "$STAGE_ROOT/Applications" ]; then
        rm -rf \
            "$STAGE_ROOT/Applications/HBStatusApp.app" \
            "$STAGE_ROOT/Applications/HB-L5-StoryboardGate.app" \
            "$STAGE_ROOT/Applications/HBPhase4Cocoa.app" \
            "$STAGE_ROOT/Applications/WMAlpha.app" \
            "$STAGE_ROOT/Applications/WMBeta.app" \
            "$STAGE_ROOT/Applications/Y9-HostApp.app" \
            "$STAGE_ROOT/Applications"/HB-*.app
    fi

    mkdir -p "$STAGE_ROOT/etc"
    # Ensure default desktop user exists in the staged copy if not already present
    if [ ! -f "$STAGE_ROOT/etc/eden-login-user" ]; then
        printf 'eden\n' > "$STAGE_ROOT/etc/eden-login-user"
    fi
    if [ ! -f "$STAGE_ROOT/etc/eden-passwd" ]; then
        printf 'eden:edUX.Y0I3hXPQ:501:20::0:0:Eden User:/var/root:/bin/zsh\n' > "$STAGE_ROOT/etc/eden-passwd"
    fi

    if [ "$AUTOLOGIN" -eq 1 ]; then
        rm -f "$STAGE_ROOT/etc/eden-force-login"
        : > "$STAGE_ROOT/etc/eden-autologin"
    else
        rm -f "$STAGE_ROOT/etc/eden-autologin"
        : > "$STAGE_ROOT/etc/eden-force-login"
    fi

    # Record requested display mode & wire EDEN_HIDPI into staged WindowServer plist
    printf '%s\n' "$REQ_DISPLAY_MODE" > "$STAGE_ROOT/etc/eden-display-mode"
    _ws_plist="$STAGE_ROOT/System/Library/LaunchDaemons/com.apple.WindowServer.plist"
    if [ -f "$_ws_plist" ]; then
        /usr/bin/python3 - "$_ws_plist" "$HIDPI" <<'PY'
import plistlib, sys
p, hidpi = sys.argv[1], sys.argv[2]
with open(p, "rb") as f:
    d = plistlib.load(f)
env = d.setdefault("EnvironmentVariables", {})
env["EDEN_HIDPI"] = hidpi
with open(p, "wb") as f:
    plistlib.dump(d, f)
PY
    fi

    printf '[eden-desktop] Building %s desktop disk image in %s...\n' "$ARCH" "$IMG_DIR" >&2
    rm -f "$DISK_IMG" "$ESP_IMG" "$HFS_IMG" "$MODE_STAMP"
    if [ -n "$BOOT_ARGS" ]; then
        sh "$REPO/tools/mkimage.sh" --arch "$MKA" --format real --hfs-free-mb 1536 \
            --root "$STAGE_ROOT" --boot-args "$BOOT_ARGS" -o "$DISK_IMG" >&2
    else
        sh "$REPO/tools/mkimage.sh" --arch "$MKA" --format real --hfs-free-mb 1536 \
            --root "$STAGE_ROOT" -o "$DISK_IMG" >&2
    fi
    printf '%s\n' "$REQ_CACHE_STAMP" > "$MODE_STAMP"
    rm -rf "$STAGE_ROOT"
    STAGE_ROOT=""
fi

[ -f "$ESP_IMG" ] && [ -f "$HFS_IMG" ] || die "missing ESP or HFS image in $IMG_DIR"

if [ "$PRINT_MCP_ARGS" -eq 1 ]; then
    print_mcp_json
    exit 0
fi
if [ "$PREPARE_IMG" -eq 1 ]; then
    printf '[eden-desktop] Disk images ready in %s\n' "$IMG_DIR"
    exit 0
fi

printf '[eden-desktop] Launching QEMU (%s)...\n' "$ARCH"
"$@" <&0 &
QEMU_PID=$!
wait "$QEMU_PID"
_qemu_rc=$?
QEMU_PID=""
exit "$_qemu_rc"
