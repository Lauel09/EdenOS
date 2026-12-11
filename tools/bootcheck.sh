#!/bin/sh
# Portable boot smoke test: boot an image under QEMU headless and turn the
# serial log into a pass/fail verdict.  macOS + Linux, no root required.
#
# Usage:
#   bootcheck.sh <image.iso|image.img> [options]
#
# Options:
#   --profile real      boot the two-partition image from `mkimage --format
#                       real`: UEFI firmware, virtio-rng, 420 s timeout,
#                       line-anchored regexes on a CR/ANSI-cleaned serial log,
#                       panic/crashed: forbidden, plus a bootlog.py verdict
#   --expect-regex RE   ERE that must appear on the cleaned serial log
#                       (repeatable; all must appear unless --expect-any)
#   --forbid-regex RE   ERE that must NOT appear (repeatable)
#   --arch ARCH         arm64 (default) or x86_64.  arm64: qemu-system-aarch64
#                       -M virt,gic-version=3,highmem=on -cpu host, hvf accel,
#                       edk2-aarch64-code.fd.  x86_64: -M q35, Penryn, OVMF x86.
#                       A BIOS .iso image with no explicit --arch stays x86_64.
#   --cpu MODEL         -cpu MODEL (real: host on arm64, Penryn on x86_64)
#   --bootlog           run tools/bootlog.py and print its verdict
#   --serial-expect RE  wait for this regex in serial.log before typing --send
#   --expect MARKER     marker that must appear on the serial console
#                       (repeatable; all must appear unless --expect-any).
#                       Default: RAVYNOS-BOOTCHECK-STUB-OK
#   --milestones        shorthand for the documented four-stage chain:
#                       loader -> kernel -> root mount -> userspace
#   --expect-any        succeed when any expectation is seen, not all
#   --timeout SECONDS   give up after this long (default 60)
#   --mem SIZE          guest RAM (default 2G)
#   --disk-interface IF virtio | ide | ahci | scsi for .img boots (default
#                       virtio).  Evidence, not decoration: a media that one
#                       block driver mounts and another does not is a driver
#                       bug, and the only way to see that is to vary the
#                       interface while everything else stays identical.
#   --kernel PATH       boot PATH directly with -kernel instead of the image's
#                       bootloader (early kernel bring-up)
#   --append STRING     kernel command line for -kernel boots
#   --uefi              boot with OVMF firmware (needed for .img/ESP boots)
#   --send FILE         drive the guest console: connect QEMU's serial port to a
#                       unix socket and type each line of FILE into it, so a
#                       shell or kernel prompt can be exercised headlessly
#   --send-delay SECS   wait this long after the guest starts before typing
#                       (default 8; firmware needs time to reach a prompt)
#   --send-interval S   gap between typed lines (default 2)
#   --screenshot        capture a framebuffer screenshot via the QEMU monitor
#   --postmortem        on a failed boot, ask the still-running guest what it
#                       was doing: CPU registers, the memory region that owns
#                       RIP, and a decode of the bytes there (default: on)
#   --no-postmortem     skip that dump
#   --outdir DIR        where serial.log / qemu.log / screenshot land; a fresh
#                       temp dir by default, always printed
#   --json PATH         write a machine-readable verdict record
#   -q                  quiet (verdict and log paths only)
#
# Environment:
#   BOOTCHECK_TIMEOUT   default for --timeout
#   BOOTCHECK_MEM       default for --mem
#   BOOTCHECK_ACCEL     kvm | hvf | tcg (default: best available)
#   BOOTCHECK_QEMU      QEMU binary (default by --arch: qemu-system-aarch64
#                       for arm64, qemu-system-x86_64 for x86_64)
#   BOOTCHECK_ARCH      default for --arch (default arm64)
#   BOOTCHECK_FASTFAIL  0 disables fast-fail signatures (default on)
#   BOOTCHECK_MACHINE   -machine value (default: q35 for --uefi, QEMU's own
#                       choice otherwise; q35 is what OVMF's 4 MiB flash
#                       images are built and tested against)
#   QEMU_FLAGS          extra QEMU arguments, word-split on purpose
#   OVMF_CODE           firmware path for --uefi
#   OVMF_VARS           matching writable variable store (auto-detected next
#                       to a *CODE* image and copied, never modified)
#
# Exit status: 0 = all expectations seen, 1 = failure/timeout, 2 = usage or
# missing-tool error.  Serial and QEMU logs are always preserved.

set -u

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$SCRIPT_DIR/lib/common.sh"

IMAGE=
EXPECT=
PROFILE=
ARCH=${BOOTCHECK_ARCH:-arm64}
ARCH_EXPLICIT=0
bootlog_verdict=
EXPECT_RE=
FORBID_RE=
REAL=0
CPU=${BOOTCHECK_CPU:-}
BOOTLOG=0
SERIAL_EXPECT=
TIMEOUT=${BOOTCHECK_TIMEOUT:-60}
MEM=${BOOTCHECK_MEM:-2G}
DISK_IF=${BOOTCHECK_DISK_IF:-virtio}
QEMU=${BOOTCHECK_QEMU:-}
KERNEL=
APPEND=
UEFI=0
SCREENSHOT=0
OUTDIR=
JSON_OUT=
EXPECT_ANY=0
QUIET=${QUIET:-0}
SEND_FILE=
SEND_DELAY=${BOOTCHECK_SEND_DELAY:-8}
SEND_INTERVAL=${BOOTCHECK_SEND_INTERVAL:-2}
POSTMORTEM=${BOOTCHECK_POSTMORTEM:-1}
POST_LOG=  # set below: $OUTDIR/postmortem.log

MILESTONES="RAVYNOS-LOADER-OK RAVYNOS-KERNEL-OK RAVYNOS-ROOT-MOUNT-OK RAVYNOS-USERSPACE-OK"

add_expect() {
    if [ -z "$EXPECT" ]; then EXPECT=$1; else EXPECT="$EXPECT
$1"; fi
}

while [ $# -gt 0 ]; do
    case "$1" in
        --expect)     add_expect "$2"; shift ;;
        --expect-regex)  EXPECT_RE="${EXPECT_RE:+$EXPECT_RE
}$2"; shift ;;
        --forbid-regex)  FORBID_RE="${FORBID_RE:+$FORBID_RE
}$2"; shift ;;
        --profile)    PROFILE=$2; shift ;;
        --arch)       ARCH=$2; ARCH_EXPLICIT=1; shift ;;
        --cpu)        CPU=$2; shift ;;
        --bootlog)    BOOTLOG=1 ;;
        --serial-expect) SERIAL_EXPECT=$2; shift ;;
        --milestones) for m in $MILESTONES; do add_expect "$m"; done ;;
        --expect-any) EXPECT_ANY=1 ;;
        --timeout)    TIMEOUT=$2; shift ;;
        --mem)        MEM=$2; shift ;;
        --disk-interface) DISK_IF=$2; shift ;;
        --kernel)     KERNEL=$2; shift ;;
        --append)     APPEND=$2; shift ;;
        --uefi)       UEFI=1 ;;
        --send)          SEND_FILE=$2; shift ;;
        --send-delay)    SEND_DELAY=$2; shift ;;
        --send-interval) SEND_INTERVAL=$2; shift ;;
        --screenshot)    SCREENSHOT=1 ;;
        --postmortem)    POSTMORTEM=1 ;;
        --no-postmortem) POSTMORTEM=0 ;;
        --outdir)     OUTDIR=$2; shift ;;
        --json)       JSON_OUT=$2; shift ;;
        -q|--quiet)   QUIET=1 ;;
        -h|--help)    sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*)           printf 'bootcheck: unknown option: %s\n' "$1" >&2; exit 2 ;;
        *)
            if [ -z "$IMAGE" ]; then IMAGE=$1
            else printf 'bootcheck: unexpected argument: %s\n' "$1" >&2; exit 2; fi ;;
    esac
    shift
done

# The real profile boots the two-partition image produced by
# `mkimage.sh --format real` exactly as xnu-boot.sh does: UEFI firmware
# (OVMF x86_64 / EDK2 AArch64), -cpu Penryn on x86_64 (XNU checks the Intel
# vendor) or -cpu host on arm64, virtio-rng for the entropy gate, enough time
# for fsck and launchd, and line-anchored markers on a cleaned serial log.
case $ARCH in
    arm64|x86_64) ;;
    *)  printf 'bootcheck: --arch must be arm64 or x86_64, got %s\n' "$ARCH" >&2
        exit 2 ;;
esac
# Compat: a BIOS .iso stub can only run on x86_64.  With no explicit --arch,
# keep the legacy stub pipeline on x86_64 instead of failing it on aarch64.
if [ "$ARCH_EXPLICIT" = 0 ]; then
    case ${IMAGE:-} in
        *.iso) ARCH=x86_64 ;;
    esac
fi
[ -n "$QEMU" ] || case $ARCH in
    arm64)  QEMU=qemu-system-aarch64 ;;
    x86_64) QEMU=qemu-system-x86_64 ;;
esac
case $PROFILE in
    "")
        ;;
    real)
        REAL=1
        UEFI=1
        if [ "$ARCH" = arm64 ]; then
            MACHINE=${MACHINE:-virt,gic-version=3,highmem=on}
            CPU=${CPU:-host}
        else
            MACHINE=${MACHINE:-q35}
            CPU=${CPU:-Penryn}
        fi
        TIMEOUT=${BOOTCHECK_TIMEOUT:-420}
        BOOTLOG=1
        DISK_IF=${BOOTCHECK_DISK_IF:-virtio}
        [ -n "$EXPECT" ] || EXPECT="RAVYNOS-LOADER-OK"
        [ -n "$EXPECT_RE" ] || EXPECT_RE='^BSD root: .*s[0-9]+
^hfs: mounted .* on device'
        [ -n "$FORBID_RE" ] || FORBID_RE='^panic\(
crashed:'
        ;;
    *)
        printf 'bootcheck: unknown profile: %s (try real)\n' "$PROFILE" >&2
        exit 2 ;;
esac

[ -n "$IMAGE" ] || { printf 'usage: bootcheck.sh <image> [options]\n' >&2; exit 2; }
[ -f "$IMAGE" ] || { printf 'bootcheck: no such image: %s\n' "$IMAGE" >&2; exit 2; }
[ -n "$EXPECT" ] || EXPECT=RAVYNOS-BOOTCHECK-STUB-OK
have "$QEMU" || { printf 'bootcheck: missing %s\n' "$QEMU" >&2; exit 2; }
case $TIMEOUT in ''|*[!0-9]*) printf 'bootcheck: --timeout must be seconds\n' >&2; exit 2 ;; esac
case $DISK_IF in
    virtio|ide|ahci|scsi|none) ;;
    *)  printf 'bootcheck: --disk-interface must be virtio, ide, ahci, scsi or none\n' >&2
        exit 2 ;;
esac
case $SEND_DELAY$SEND_INTERVAL in ''|*[!0-9]*)
    printf 'bootcheck: --send-delay/--send-interval must be seconds\n' >&2
    exit 2 ;;
esac
if [ -n "$SEND_FILE" ] && [ ! -f "$SEND_FILE" ]; then
    printf 'bootcheck: no such --send file: %s\n' "$SEND_FILE" >&2
    exit 2
fi

if [ -z "$OUTDIR" ]; then
    OUTDIR=$(mktemp -d "${TMPDIR:-/tmp}/ravynos-bootcheck.XXXXXX") || exit 2
else
    mkdir -p "$OUTDIR" || exit 2
fi
LOG="$OUTDIR/serial.log"
CLEAN_LOG="$OUTDIR/serial.log.clean"
PAT_FILE="$OUTDIR/expect.patterns"
FORBID_FILE="$OUTDIR/forbid.patterns"
QEMU_LOG="$OUTDIR/qemu.log"
SHOT="$OUTDIR/screenshot.ppm"
# QEMU UNIX-socket paths are capped at 104 bytes (sun_path).  A long --outdir
# (e.g. a deep mktempdir on macOS) would make monitor.sock/serial.sock exceed
# that and abort the boot before any guest output.  Place the sockets in a
# short temp dir when OUTDIR is too deep, while keeping logs/evidence in
# OUTDIR.  Both sockets are removed on exit by the normal cleanup path.
SOCK_DIR="$OUTDIR"
MON_BASE="$OUTDIR/monitor.sock"
SERIAL_BASE="$OUTDIR/serial.sock"
if [ ${#MON_BASE} -gt 90 ] || [ ${#SERIAL_BASE} -gt 90 ]; then
    SOCK_DIR=$(mktemp -d "${TMPDIR:-/tmp}/rvsock.XXXXXX") || exit 2
    register_tmpdir "$SOCK_DIR" 2>/dev/null || true
fi
MON="$SOCK_DIR/monitor.sock"
POST_LOG="$OUTDIR/postmortem.log"
SERIAL_SOCK="$SOCK_DIR/serial.sock"
rm -f "$SERIAL_SOCK"
: > "$LOG"
: > "$QEMU_LOG"
rm -f "$MON"

# --------------------------------------------------------------------------
# Acceleration: TCG is always correct; KVM/HVF are faster when available.
# --------------------------------------------------------------------------
#
# `-accel help` lists what the binary was compiled with, which is not the same
# as what this host can actually run: on Apple Silicon, qemu-system-x86_64
# advertises hvf and then refuses it at start-up because HVF cannot virtualise
# a foreign-architecture guest.  Selecting on `-accel help` therefore picked
# hvf on macOS arm64 runners and failed the job before the guest ever ran.
# The only honest test is to start the machine: paused, headless, two seconds,
# then look at whether the process is still alive.
try_accel() {
    _accel=$1
    : > "$OUTDIR/accel-$_accel.log"
    # qemu-system-aarch64 has no default machine; the probe must name virt
    # or it fails before the accelerator is even tested (and TCG wins by
    # default).  x86_64 keeps its historical bare invocation.
    if [ "$ARCH" = arm64 ]; then
        "$QEMU" -machine virt,gic-version=3,highmem=on -accel "$_accel" -S \
            -display none -monitor none -serial none \
            -parallel none > "$OUTDIR/accel-$_accel.log" 2>&1 &
    else
        "$QEMU" -accel "$_accel" -S -display none -monitor none -serial none \
            -parallel none > "$OUTDIR/accel-$_accel.log" 2>&1 &
    fi
    _pid=$!
    sleep 2
    if kill -0 "$_pid" 2>/dev/null; then
        kill "$_pid" 2>/dev/null
        wait "$_pid" 2>/dev/null
        return 0
    fi
    wait "$_pid" 2>/dev/null
    return 1
}

ACCEL=${BOOTCHECK_ACCEL:-}
if [ -z "$ACCEL" ]; then
    case $(uname -s) in
        Darwin) candidates="hvf tcg" ;;
        *)      candidates="kvm tcg" ;;
    esac
    for cand in $candidates; do
        # Cheap pre-checks first, so a wrong host does not pay two seconds per
        # candidate; the probe is still authoritative.
        case $cand in
            kvm) [ -r /dev/kvm ] && [ -w /dev/kvm ] || continue ;;
        esac
        if try_accel "$cand"; then
            ACCEL=$cand
            log "bootcheck: acceleration '$cand' probed OK"
            break
        fi
        warn "acceleration '$cand' is not usable here: $(tail -1 "$OUTDIR/accel-$cand.log" 2>/dev/null)"
    done
    [ -n "$ACCEL" ] || ACCEL=tcg
fi

# --------------------------------------------------------------------------
# Firmware for .img (ESP) boots
# --------------------------------------------------------------------------
FW=
FW_VARS=
if [ "$UEFI" = 1 ]; then
    if [ "$ARCH" = arm64 ]; then
        _fw_candidates="${OVMF_CODE:-} \
            /opt/homebrew/share/qemu/edk2-aarch64-code.fd \
            /usr/local/share/qemu/edk2-aarch64-code.fd \
            /usr/share/qemu/edk2-aarch64-code.fd \
            /opt/homebrew/share/qemu/edk2-arm-code.fd \
            /usr/share/edk2/aarch64/QEMU_EFI.fd"
    else
        _fw_candidates="${OVMF_CODE:-} \
            /opt/homebrew/share/qemu/edk2-x86_64-code.fd \
            /usr/local/share/qemu/edk2-x86_64-code.fd \
            /usr/share/OVMF/OVMF_CODE.fd \
            /usr/share/OVMF/OVMF_CODE_4M.fd \
            /usr/share/ovmf/OVMF.fd \
            /usr/share/qemu/OVMF.fd \
            /usr/share/edk2/ovmf/OVMF_CODE.fd \
            /usr/share/edk2/ovmf/OVMF_CODE_4M.fd"
    fi
    for candidate in $_fw_candidates; do
        if [ -n "$candidate" ] && [ -f "$candidate" ]; then FW=$candidate; break; fi
    done
    if [ -z "$FW" ]; then
        printf 'bootcheck: --uefi requested but no %s firmware found ' "$ARCH" >&2
        printf '(set OVMF_CODE)\n' >&2
        exit 2
    fi

    # A split CODE/VARS firmware needs a writable variable store.  Point QEMU
    # at a *copy*: writing to the system file would mutate the host's firmware
    # state, and a read-only CODE with no store makes OVMF unhappy on the
    # second boot in a row.  Unified images (OVMF.fd, edk2-*.fd) carry their
    # own vars and are used as-is.
    case $FW in
        *CODE*)
            for vcand in "${OVMF_VARS:-}" \
                         "$(dirname -- "$FW")/$(basename -- "$FW" | sed 's/CODE/VARS/')"; do
                if [ -n "$vcand" ] && [ -f "$vcand" ]; then FW_VARS=$vcand; break; fi
            done
            if [ -n "$FW_VARS" ]; then
                cp "$FW_VARS" "$OUTDIR/OVMF_VARS.fd" ||
                    { printf 'bootcheck: cannot copy %s\n' "$FW_VARS" >&2; exit 2; }
                FW_VARS=$OUTDIR/OVMF_VARS.fd
                log "bootcheck: variable store $FW_VARS"
            else
                warn "firmware $FW is a split CODE image but no matching VARS file was found; booting with code only"
            fi
            ;;
    esac
    log "bootcheck: firmware $FW"
fi

# --------------------------------------------------------------------------
# Launch
#
# Built with `set --` so paths with spaces survive and no word splitting is
# needed for anything except the deliberately word-split QEMU_FLAGS.
# --------------------------------------------------------------------------
set -- -m "$MEM"
MACHINE=${BOOTCHECK_MACHINE:-${MACHINE:-}}
if [ -z "$MACHINE" ] && [ "$UEFI" = 1 ]; then
    if [ "$ARCH" = arm64 ]; then
        MACHINE=virt,gic-version=3,highmem=on
    else
        MACHINE=q35
    fi
fi
[ -n "$MACHINE" ] && set -- "$@" -machine "$MACHINE"
# arm64 defaults to the host CPU under HVF/KVM (native speed); caller --cpu wins.
if [ -z "$CPU" ] && [ "$ARCH" = arm64 ]; then
    case ${ACCEL:-} in
        tcg) CPU=max ;;
        *)   CPU=host ;;
    esac
fi
[ -n "$CPU" ] && set -- "$@" -cpu "$CPU"
if [ "$REAL" = 1 ]; then
    # virtio-rng-pci hangs off PCIe on x86 q35; on AArch64 virt the MMIO
    # device is always present regardless of PCIe topology.
    if [ "$ARCH" = arm64 ]; then
        set -- "$@" -device virtio-rng-device
    else
        set -- "$@" -device virtio-rng-pci
    fi
fi
if [ -n "$KERNEL" ]; then
    [ -f "$KERNEL" ] || { printf 'bootcheck: no such kernel: %s\n' "$KERNEL" >&2; exit 2; }
    set -- "$@" -kernel "$KERNEL"
    [ -n "$APPEND" ] && set -- "$@" -append "$APPEND"
else
    # mkimage --format real emits a two-drive bundle beside the combined
    # image: ESP first (where OVMF boots the loader), HFS root second.  That
    # is the layout xnu-boot.sh uses and the one this kernel mounts.
    bundle_base=${IMAGE%.img}
    if [ "$REAL" = 1 ] && [ -f "$bundle_base.esp.img" ] &&
       [ -f "$bundle_base.hfs.img" ]; then
        set -- "$@" -drive "file=$bundle_base.esp.img,format=raw" \
                    -drive "file=$bundle_base.hfs.img,format=raw"
        log "bootcheck: two-drive bundle ($bundle_base.esp.img + $bundle_base.hfs.img)"
    else
        case $IMAGE in
            *.img|*.raw) set -- "$@" -drive "file=$IMAGE,format=raw,if=$DISK_IF" ;;
            *)           set -- "$@" -cdrom "$IMAGE" -boot d ;;
        esac
    fi
fi
[ -n "$ACCEL" ] && set -- "$@" -accel "$ACCEL"
[ -n "$FW" ] && set -- "$@" -drive "if=pflash,format=raw,readonly=on,file=$FW"
[ -n "$FW_VARS" ] && set -- "$@" -drive "if=pflash,format=raw,file=$FW_VARS"
set -- "$@" -display none -monitor "unix:$MON,server,nowait" -no-reboot
if [ "$REAL" = 1 ]; then set -- "$@" -no-shutdown; fi
if [ -n "$SEND_FILE" ]; then
    # A socket, not a file: a file-backed serial port is output-only, so a
    # prompt could never be answered.  QEMU listens, the driver below
    # connects, copies everything to serial.log and types the script.
    set -- "$@" -serial "unix:$SERIAL_SOCK,server=on,wait=off"
else
    set -- "$@" -serial "file:$LOG"
fi

# The serial driver owns the socket for the whole boot.  It is started before
# QEMU so no early output is lost, and it outlives the polling loop, which
# reads serial.log while the driver appends to it.
SERIAL_PID=
if [ -n "$SEND_FILE" ]; then
    PY=$(find_python) || { printf 'bootcheck: --send needs python3\n' >&2; exit 2; }
    "$PY" - "$SERIAL_SOCK" "$LOG" "$SEND_FILE" "$SEND_DELAY" "$SEND_INTERVAL" \
        "$SERIAL_EXPECT" <<'PY' &
import os, re, socket, sys, time

sock_path, log_path, script, initial, interval, expect_re = sys.argv[1:7]
initial, interval = float(initial), float(interval)

lines = []
for raw in open(script, encoding="utf-8"):
    line = raw.rstrip("\r\n")
    if line and not line.startswith("#"):
        lines.append(line)

sock = None
for _ in range(600):                      # QEMU creates the listener
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(0.5)
        sock.connect(sock_path)
        break
    except OSError:
        try:
            sock.close()
        except OSError:
            pass
        sock = None
        time.sleep(0.1)
if sock is None:
    sys.exit(1)
sock.setblocking(False)

log = open(log_path, "ab", buffering=0)
start = time.time()
if expect_re:
    pattern = re.compile(expect_re.encode(), re.MULTILINE)
    deadline = start + 180
    while time.time() < deadline:
        try:
            with open(log_path, "rb") as lf:
                if pattern.search(lf.read()):
                    break
        except OSError:
            pass
        time.sleep(0.1)
    start = time.time()   # the delay starts when the prompt actually appears
sent = 0
next_send = start + initial
while True:
    try:
        chunk = sock.recv(65536)
        if chunk:
            log.write(chunk)
    except (BlockingIOError, InterruptedError):
        pass
    except OSError:
        break
    now = time.time()
    if sent < len(lines) and now >= next_send:
        sock.sendall(lines[sent].encode() + b"\r")
        sent += 1
        next_send = now + interval
    time.sleep(0.05)
log.close()
PY
    SERIAL_PID=$!
fi

log "bootcheck: $QEMU -m $MEM (accel ${ACCEL:-tcg}), timeout ${TIMEOUT}s"
# shellcheck disable=SC2086  # QEMU_FLAGS is intentionally word-split
"$QEMU" "$@" ${QEMU_FLAGS:-} >"$QEMU_LOG" 2>&1 &
QPID=$!

pid_alive() {
    _st=$(ps -p "$1" -o stat= 2>/dev/null | tr -d ' ')
    [ -n "$_st" ] || return 1
    case $_st in Z*) return 1 ;; esac
    return 0
}
STOP_STATUS=
stop_pid() {  # pid: TERM, 5s grace, KILL; reaps and records status
    [ -n "$1" ] || return 0
    if pid_alive "$1"; then
        kill "$1" 2>/dev/null || true
        _n=0
        while pid_alive "$1" && [ "$_n" -lt 10 ]; do sleep 0.5; _n=$((_n + 1)); done
        if pid_alive "$1"; then kill -9 "$1" 2>/dev/null || true; fi
    fi
    wait "$1" 2>/dev/null; STOP_STATUS=$?
    return 0
}

finished=0
cleanup() {
    if [ "${SERIAL_PID:-}" != "" ]; then
        stop_pid "$SERIAL_PID"
    fi
    if [ "$finished" = 0 ]; then
        stop_pid "$QPID"
    fi
    return 0
}
trap cleanup EXIT INT TERM

# Real guest output contains CR and ANSI colour escapes, and the serial driver
# echoes typed commands before their output.  Match regex expectations against
# a cleaned copy, line-anchored, so an echoed "echo MARKER" cannot pass a gate.
clean_log() {
    PY=$(find_python) || return 1
    "$PY" - "$LOG" "$CLEAN_LOG" <<'PY' 2>/dev/null || return 1
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
raw = raw.replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY
}

check_expect() {
    found=0
    missing=
    forbid_hit=
    for m in $EXPECT; do
        if grep -Fq -- "$m" "$LOG" 2>/dev/null; then
            found=$((found + 1))
        else
            missing="$missing $m"
        fi
    done
    if [ -n "$EXPECT_RE$FORBID_RE" ]; then
        clean_log || true
        if [ -n "$EXPECT_RE" ]; then
            printf '%s\n' "$EXPECT_RE" > "$PAT_FILE"
            while IFS= read -r re; do
                [ -z "$re" ] && continue
                if grep -Eq -- "$re" "$CLEAN_LOG" 2>/dev/null; then
                    found=$((found + 1))
                else
                    missing="$missing <$re>"
                fi
            done < "$PAT_FILE"
        fi
        if [ -n "$FORBID_RE" ]; then
            printf '%s\n' "$FORBID_RE" > "$FORBID_FILE"
            while IFS= read -r re; do
                [ -z "$re" ] && continue
                if grep -Eq -- "$re" "$CLEAN_LOG" 2>/dev/null; then
                    forbid_hit="$forbid_hit <$re>"
                fi
            done < "$FORBID_FILE"
        fi
    fi
}

# True while the guest is running.
#
# kill -0 cannot be used: a QEMU that already exited is a zombie until reaped,
# and zombies still answer signal 0.  ps state is the portable way to tell.
guest_running() {
    _state=$(ps -p "$QPID" -o stat= 2>/dev/null | tr -d ' ')
    [ -n "$_state" ] || return 1
    case $_state in Z*) return 1 ;; esac
    return 0
}

# Send one command to the QEMU monitor (screenshot, quit).
mon_cmd() {
    PY=$(find_python) || return 1
    "$PY" - "$MON" "$1" <<'PY' 2>/dev/null || return 1
import socket, sys, time
path, command = sys.argv[1], sys.argv[2]
sock = None
for _ in range(30):
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(3)
        sock.connect(path)
        break
    except OSError:
        time.sleep(0.1)
if sock is None:
    sys.exit(1)
time.sleep(0.1)
try:
    sock.recv(65536)          # banner
except OSError:
    pass
sock.sendall((command + "\n").encode())
time.sleep(0.4)
try:
    sock.recv(65536)          # response
except OSError:
    pass
sock.close()
PY
}

# --------------------------------------------------------------------------
# Poll
#
# The counter used to be rebuilt from `elapsed` every iteration
# (`elapsed=elapsed+1`, then `elapsed=(elapsed+4)/5`), which pins it at 1
# forever: a boot that never printed its marker ignored --timeout and ran until
# the CI job was killed.  Count ticks instead and derive seconds at the end.
# --------------------------------------------------------------------------
SLEEP_UNIT=1
TICKS_PER_SECOND=1
if sleep 0.2 2>/dev/null; then
    SLEEP_UNIT=0.2
    TICKS_PER_SECOND=5
fi
ticks=0
ff_reason=
ff_hit=
ff_last=0
rootwait_since=0
rootstill_since=0
limit=$((TIMEOUT * TICKS_PER_SECOND))
lines_shown=0
while :; do
    total=$(wc -l < "$LOG" 2>/dev/null | tr -d ' ')
    total=${total:-0}
    if [ "$total" -gt "$lines_shown" ]; then
        tail -n $((total - lines_shown)) "$LOG" 2>/dev/null | sed 's/^/  | /'
        lines_shown=$total
    fi

    check_expect
    if [ -n "$forbid_hit" ]; then break; fi
    if [ "$EXPECT_ANY" = 1 ] && [ "$found" -gt 0 ]; then break; fi
    if [ "$EXPECT_ANY" = 0 ] && [ -z "$missing" ]; then break; fi

    _ffnow=$(date +%s)
    if [ -z "$ff_reason" ] && [ "$_ffnow" != "$ff_last" ] &&
       [ "${BOOTCHECK_FASTFAIL:-1}" != 0 ]; then
        ff_last=$_ffnow
        if _ff=$(grep -a -m1 -E 'panic\(|Debugger called:|Kernel trap|Fatal trap|double fault|Triple fault|kxld:.*[Ff]ailed|[Kk]ext.*[Ff]ailed to load|[Ff]ailed to load kext|Can.t load kext' "$LOG" 2>/dev/null); then
            ff_reason="FAIL fast-fail signature: $_ff"
        else
            _rw=$(awk '/BSD root:/{still=0; wait=0} /Still waiting for root device/{still++} /IOFindBSDRoot: waiting for root device to appear/{if (!wait) wait=1} END{print (still+0), (wait+0)}' "$LOG" 2>/dev/null)
            _still=$(printf '%s' "$_rw" | cut -d' ' -f1)
            _wait=$(printf '%s' "$_rw" | cut -d' ' -f2)
            if [ "${_wait:-0}" = 1 ]; then
                [ "$rootwait_since" -eq 0 ] && rootwait_since=$_ffnow
            else
                rootwait_since=0
            fi
            if [ "${_still:-0}" -ge 1 ]; then
                [ "$rootstill_since" -eq 0 ] && rootstill_since=$_ffnow
            else
                rootstill_since=0
            fi
            if [ "${_still:-0}" -ge 3 ]; then
                ff_reason="FAIL root-wait: Still waiting for root device x${_still} with no BSD root after it"
            elif [ "${_still:-0}" -ge 1 ] && [ $((_ffnow - rootstill_since)) -ge 20 ]; then
                ff_reason="FAIL root-wait: Still waiting for root device, no BSD root 20s after first repeat"
            fi
        fi
        if [ -n "$ff_reason" ]; then
            ff_hit=1
            break
        fi
    fi

    guest_running || break

    if [ "$ticks" -ge "$limit" ]; then
        break
    fi
    sleep "$SLEEP_UNIT" || sleep 1
    ticks=$((ticks + 1))
done
elapsed=$((ticks / TICKS_PER_SECOND))

running=1
guest_running || running=0

if [ "$running" = 1 ] && [ "$SCREENSHOT" = 1 ]; then
    if mon_cmd "screendump $SHOT"; then
        log "bootcheck: screenshot $SHOT"
    else
        warn "could not take a screenshot (monitor socket $MON)"
    fi
fi
# --------------------------------------------------------------------------
# Post-mortem
#
# A boot that dies before its first marker leaves nothing but silence, and the
# firmware's own exception dump says where the CPU was, not what it was
# executing.  The guest is still alive at this point (the poll loop only leaves
# a running guest when it timed out), so ask it directly -- but only when the
# boot is already known to have failed, never on a pass, and never in a way
# that can change the verdict.
# --------------------------------------------------------------------------
poll_pass=0
if [ -n "$forbid_hit" ] || [ -n "$ff_hit" ]; then
    poll_pass=0
elif [ "$EXPECT_ANY" = 1 ]; then
    [ "$found" -gt 0 ] && poll_pass=1
else
    [ -z "$missing" ] && poll_pass=1
fi

post_dumped=0
if [ "$running" = 1 ] && [ "$POSTMORTEM" = 1 ] && [ "$poll_pass" = 0 ]; then
    PY=$(find_python) || PY=
    if [ -n "$PY" ] && [ -f "$SCRIPT_DIR/bootcheck-postmortem.py" ]; then
        if "$PY" "$SCRIPT_DIR/bootcheck-postmortem.py" \
                --monitor "$MON" --out "$POST_LOG" --serial "$LOG" >/dev/null 2>&1; then
            post_dumped=1
        else
            warn "could not collect a post-mortem dump (monitor $MON)"
        fi
    fi
fi

if [ "$running" = 1 ]; then
    mon_cmd "quit" || true
    _n=0
    while guest_running && [ "$_n" -lt 10 ]; do sleep 0.5; _n=$((_n + 1)); done
fi
if guest_running; then
    stop_pid "$QPID"
    QSTATUS=$STOP_STATUS
else
    wait "$QPID" 2>/dev/null; QSTATUS=$?
fi
if [ "${SERIAL_PID:-}" != "" ]; then
    sleep 0.3                    # let the driver flush the guest's last output
    stop_pid "$SERIAL_PID"
fi
finished=1

# --------------------------------------------------------------------------
# Verdict
# --------------------------------------------------------------------------
check_expect

if [ -n "$forbid_hit" ] || [ -n "$ff_hit" ]; then
    pass=0
elif [ "$EXPECT_ANY" = 1 ]; then
    [ "$found" -gt 0 ] && pass=1 || pass=0
else
    [ -z "$missing" ] && pass=1 || pass=0
fi

if [ "$BOOTLOG" = 1 ]; then
    PY=$(find_python) || PY=
    if [ -n "$PY" ]; then
        stopped_flag=
        if [ "$pass" = 1 ]; then
            stopped_flag=--expectations-met
        fi
        "$PY" "$SCRIPT_DIR/bootlog.py" --quiet --goal shell $stopped_flag "$OUTDIR" >"$OUTDIR/bootlog.txt" 2>&1 ||
            warn "bootlog: $(tail -1 "$OUTDIR/bootlog.txt" 2>/dev/null)"
        bootlog_verdict=$(tail -1 "$OUTDIR/bootlog.txt" 2>/dev/null)
        log "bootcheck: $bootlog_verdict"
    fi
fi

if [ "$pass" = 1 ]; then
    seen=$(for m in $EXPECT; do
        grep -Fq -- "$m" "$LOG" 2>/dev/null && printf '%s ' "$m"
    done)
    printf '%sBOOTCHECK PASS%s: %s(accel %s, %ss)\n' \
        "$C_GREEN" "$C_RESET" "$seen" "${ACCEL:-tcg}" "$elapsed"
    rc=0
elif [ -n "$ff_hit" ]; then
    printf '%sBOOTCHECK FAIL%s: %s (%ss)\n' \
        "$C_RED" "$C_RESET" "$ff_reason" "$elapsed"
    rc=1
elif [ -n "$forbid_hit" ]; then
    printf '%sBOOTCHECK FAIL%s: forbidden pattern(s):%s (%ss)\n' \
        "$C_RED" "$C_RESET" "$forbid_hit" "$elapsed"
    rc=1
elif [ "$running" = 0 ]; then
    printf '%sBOOTCHECK FAIL%s: QEMU exited (status %s) before:%s (%ss)\n' \
        "$C_RED" "$C_RESET" "$QSTATUS" "${missing:- (marker)}" "$elapsed"
    rc=1
else
    printf '%sBOOTCHECK FAIL%s: timed out after %ss waiting for:%s\n' \
        "$C_RED" "$C_RESET" "$TIMEOUT" "${missing:- (marker)}"
    rc=1
fi

printf 'serial log: %s\n' "$LOG"
printf 'qemu log:   %s\n' "$QEMU_LOG"
if [ "$rc" != 0 ]; then
    if [ -s "$LOG" ]; then
        printf -- '---- serial tail ----\n'
        tail -30 "$LOG"
    else
        printf -- '---- serial log is empty ----\n'
    fi
    if [ -s "$QEMU_LOG" ]; then
        printf -- '---- qemu tail ----\n'
        tail -20 "$QEMU_LOG"
    fi
    [ -f "$SHOT" ] && printf 'screenshot: %s\n' "$SHOT"
    if [ "$post_dumped" = 1 ]; then
        printf -- '---- post-mortem ----\n'
        head -40 "$POST_LOG"
        printf 'post-mortem: %s\n' "$POST_LOG"
    fi
fi

if [ -n "$JSON_OUT" ]; then
    PY=$(find_python) || PY=
    markers_arg=$(printf '%s' "$EXPECT" | tr '\n' '\001')
    if [ -n "$PY" ]; then
        json_sent=0
        if [ -n "$SEND_FILE" ]; then
            json_sent=$(grep -cve '^[[:space:]]*$' "$SEND_FILE" 2>/dev/null) || json_sent=0
        fi
        "$PY" - "$JSON_OUT" "$IMAGE" "$rc" "$elapsed" "${ACCEL:-tcg}" \
            "$QSTATUS" "$LOG" "$QEMU_LOG" "$missing" "$markers_arg" \
            "$SCREENSHOT" "$SHOT" "$json_sent" "$POST_LOG" "$post_dumped" \
            "$PROFILE" "$forbid_hit" "$bootlog_verdict" "$ff_reason" "$ARCH" \
            <<'PY' || warn "could not write $JSON_OUT"
import json, os, sys
(out, image, rc, elapsed, accel, qstatus, log, qemu_log, missing,
 markers_arg, screenshot, shot, json_sent, post_log, post_dumped, profile,
 forbidden, bootlog_verdict, fast_fail, arch) = sys.argv[1:]
record = {
    "schema": 1,
    "image": os.path.abspath(image),
    "arch": arch,
    "profile": profile or "stub",
    "forbidden": forbidden.split(),
    "fast_fail": fast_fail or None,
    "bootlog": bootlog_verdict or None,
    "image_bytes": os.path.getsize(image),
    "verdict": "pass" if rc == "0" else "fail",
    "expectations": [m for m in markers_arg.split("\x01") if m],
    "missing": missing.split(),
    "elapsed_seconds": int(elapsed),
    "acceleration": accel,
    "qemu_exit_status": int(qstatus),
    "serial_log": log,
    "qemu_log": qemu_log,
    "serial_bytes": os.path.getsize(log) if os.path.exists(log) else 0,
    "screenshot": shot if screenshot == "1" and os.path.exists(shot) else None,
    "sent_lines": int(json_sent or 0),
    "postmortem": post_log if post_dumped == "1" and os.path.exists(post_log) else None,
}
with open(out, "w", encoding="utf-8") as fh:
    json.dump(record, fh, indent=2, sort_keys=True)
    fh.write("\n")
PY
        printf 'verdict json: %s\n' "$JSON_OUT"
    else
        warn "python3 not found; skipping the JSON verdict"
    fi
fi

exit "$rc"
