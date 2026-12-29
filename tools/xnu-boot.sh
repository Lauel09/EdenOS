#!/bin/sh
# Boot the built XNU kernel through our UEFI loader in QEMU and print a short
# verdict: filtered serial output plus the first CPU exceptions.  This is the
# Docs/archive/DarwinBoot-log.md §3 fat:rw recipe as one command (D6 inner loop).
#
# Usage: tools/xnu-boot.sh [--arch arm64|x86_64] [--loader PATH]
#                          [--kernel PATH] [--root-dir PATH] [--no-root]
#                          [--secs N] [--cpu MODEL] [--gdb] [--no-build]
#                          [--boot-args STRING] [--serial-input FILE]
#                          [--test-job PLIST] [--fast] [--trace]
#                          [--stop-on REGEX] [--screendump FILE[@MARKER]]
#                          [--phase-table] [--reuse-image|--no-reuse-image]
#                          [--quick-input] [--pcores] [--image-only|--build-only]
#                          [--qcow2 [--qcow2-file PATH]] [--snapshot] [--raw]
#                          [--checkpoint NAME --checkpoint-after REGEX]
#                          [--from-checkpoint NAME] [--serial-after REGEX]
#                          [--out DIR]
#                          [--interactive]
#                          [--strict] [--no-verdict-exit]
#   --arch ARCH      arm64 (default) or x86_64.  arm64: qemu-system-aarch64
#                    -M virt,gic-version=3,highmem=on -accel hvf -cpu host,
#                    edk2-aarch64-code.fd, BOOTAA64.EFI, sysroot-arm64 paths.
#                    x86_64: the legacy q35/Penryn/OVMF path, unchanged.
#   --loader PATH    UEFI loader to stage (default tools/bootloader/
#                    BOOTAA64.EFI on arm64, BOOTX64.EFI on x86_64).
#                    x86_64 only: the word xnu-loader builds and stages
#                    tools/bootloader/xnu-loader instead of EdenBoot.
#   --kernel PATH    Mach-O kernel (default ../build/sysroot-arm64/... on
#                    arm64, ../build/sysroot/... on x86_64)
#   --root-dir PATH  Directory to stage into Apple_HFS root.img (default: minimal / + sysroot userland)
#   --no-root        Omit the HFS+ root disk (stop at IOFindBSDRoot)
#   --secs N         let QEMU run N seconds, then kill it (default 60)
#   --cpu MODEL      QEMU -cpu model (default: host on arm64, Penryn on x86_64
#                    where XNU checks for an Intel vendor)
#   --gdb            start QEMU halted with a gdbstub on :1234 and wait for it to
#                    exit; attach with the lldb line printed below
#   --no-build       reuse the staged loader (BOOTAA64.EFI on arm64,
#                    BOOTX64.EFI on x86_64) instead of rebuilding it;
#                    on arm64 the loader is always reused as found
#   --boot-args STR  extra kernel args (e.g. "-s" for Apple single-user shell),
#                    staged as \boot-args on the ESP; the loader appends them
#                    to its built-in defaults
#   --serial-input FILE
#                    after the shell prompt appears in serial.log, send each
#                    line of FILE to the serial console about one second apart
#   --serial-expect REGEX
#                    wait for REGEX in serial.log before sending --serial-input
#                    (default: the single-user "# " prompt; use "login: " for
#                    a multi-user boot)
#   --input-script FILE
#                    drive QEMU's PS/2 keyboard/mouse via QMP input-send-event
#                    (tools/qmp-input.py) so the kernel's polled i8042 driver
#                    sees real scancodes and mouse packets
#   --test-job PLIST install a launchd plist (D9b gate) into
#                    /System/Library/LaunchDaemons; repeatable; not staged by default
#   --fast           do not put QEMU on efficiency cores (taskpolicy -b)
#   --pcores         A4: single boots run at normal (P-core) priority even when
#                    the host is idle; the default still uses taskpolicy -b.
#                    Implies --fast.
#   --phase-table    A4: print a host/guest phase table (epochs + deltas) at the
#                    end.  The table is always written to $OUT/phase.table;
#                    this flag only adds it to stdout.  bootlog.py --phases
#                    prints the same table from a saved run.
#   --reuse-image    A4: skip staging + HFS build when a cached root.img has the
#                    same content stamp (tools/image/stamp.py).  Default on
#                    (A4-reuse gate 9/9: byte-identical, stamp-sensitive);
#                    --no-reuse-image forces a rebuild.
#   --quick-input    A4: reduce the fixed 1 s gap between --serial-input lines
#                    to 0.3 s (override with A4_INPUT_INTERVAL).  The `sleep`
#                    commands inside a serial script are untouched.
#   --image-only     A4: stage/build (or reuse) root.img (and usb.img with
#   --build-only     --laptop), then exit before QEMU.  Host-side only.
#   --qcow2          (default) convert root.img to $OUT/root.qcow2 (qemu-img
#                    convert) and boot from it with format=qcow2.  The conversion
#                    is cached under the A4 content stamp, so repeated boots from
#                    one out dir share one base image.  Still accepted as an
#                    explicit flag; --raw turns it back off.
#   --qcow2-file PATH B4: place the qcow2 base (and its .stamp marker) at PATH
#                    instead of $OUT/root.qcow2.  Lets a gate keep one base
#                    across boots even though --out is wiped on each run.
#   --snapshot       (default) set snapshot=on on the root drive so guest
#                    writes land in a discard-on-exit overlay and never mutate
#                    the base image.  Scoped to the root drive, not QEMU's global
#                    -snapshot, because the fat:rw: ESP must stay writable.
#                    Intended with --qcow2; either is independent of the other.
#   --raw            C7 opt-out: use the writable raw HFS image with no overlay
#                    (the pre-C7 behaviour).  Turns off both --qcow2 and
#                    --snapshot; passing --qcow2/--snapshot afterwards re-enables.
#   --checkpoint NAME C7: after --checkpoint-after matches in serial.log, send
#                    `savevm NAME` through the QEMU monitor and end the boot.
#                    Internal snapshots need a writable qcow2 base, so this
#                    forces --qcow2 and disables the per-drive snapshot overlay.
#   --checkpoint-after REGEX
#                    marker that triggers savevm (required with --checkpoint;
#                    use arithmetic so the echoed command cannot match it).
#   --from-checkpoint NAME
#                    C7: start QEMU with -loadvm NAME.  The guest is already
#                    logged in at the checkpoint, so --serial-input is sent
#                    without waiting for a fresh login prompt.
#   --serial-after REGEX
#                    after sending --serial-input, wait for REGEX in serial.log
#                    and record SERIAL-AFTER-MATCHED epoch in host.log.
#   --trace          enable QEMU -d int,cpu_reset (only for fault debugging)
#   --gdbstub        open a QEMU monitor on $OUT/monitor.sock; send it
#                    `gdbserver tcp:127.0.0.1:1234` once the guest is where you
#                    want it, then attach lldb (see tools/kstacks.py).  A gdbstub
#                    open from power-on stalls the boot during kext loading.
#   --stop-on REGEX  kill QEMU as soon as serial.log matches REGEX
#   --screendump FILE[@MARKER]
#                    ask the QEMU monitor for `screendump FILE` (a PPM of what
#                    the guest displays) once the extended regex MARKER shows
#                    up in serial.log, or when the run ends if there is no
#                    MARKER (or it never appeared).  Repeatable.  Check the
#                    result with tools/fbcheck.py.  MARKER must not match the
#                    echoed command line.  Needs the monitor socket
#                    ($OUT/monitor.sock, shared with --gdbstub).
#   --out DIR        work directory (default out/arena/boot)
#   --interactive    make this terminal the guest console: QEMU's serial is
#                    attached to stdio (and still logged to serial.log).  Log in
#                    as `root` (empty password).  Ctrl-A x quits QEMU, Ctrl-A h
#                    lists the other Ctrl-A keys.  Implies --fast, ignores
#                    --serial-input, and --secs defaults to 0 (= no time limit).
#                    Use with a multi-user boot (do not pass --boot-args -s).
#   --secs 0         no time limit (the default with --interactive)
#                    (root's login shell is /bin/zsh, set in BSD/etc/master.passwd)
#   XNU_BOOT_DISPLAY=cocoa (env) opens a live QEMU window instead of the
#                    default headless -display none (watch the framebuffer).
#   The non-interactive poll stops QEMU at the first terminal signal:
#   --stop-on / --serial-after / --checkpoint-after (pass), or a fast-fail
#   signature (panic(, Debugger called:, Kernel trap, Fatal trap, double
#   fault, Triple fault, kxld:.*failed, root-wait with no BSD root, QEMU
#   exit).  --secs stays the hard upper bound.  Disable with
#   XNU_BOOT_FASTFAIL=0.  Root-wait fails on Still-waiting repeats
#   with no later BSD root (see poll loop).
#   --laptop         laptop profile (milestone A of real-hardware boot): build
#                    $OUT/usb.img, the exact GPT + FAT32 image that `dd` writes
#                    to a USB stick (tools/image/usbdisk.py), and boot it from
#                    a qemu-xhci usb-storage device.  The root file system is
#                    its own Apple_HFS GPT partition named RAVYNROOT; the
#                    loader publishes its unique partition UUID as
#                    /chosen/boot-uuid and the kernel mounts it through the
#                    EdenXHCIPort USB storage driver.  Writes persist across
#                    restarts.  No SATA disk, no fat:rw: folder; 8 GiB RAM,
#                    4 CPUs, -cpu Skylake-Client unless --cpu is given.  Turns
#                    off --qcow2/--snapshot.
#   --ramdisk        with --laptop: keep the old RAM-disk boot option
#                    (ravyn/root.img in the ESP, boot-args rd=md0, 960 MiB
#                    ceiling, writes lost on restart).
#   --no-serial      remove the COM1 device, as on a laptop without a serial
#                    port.  serial.log stays empty; check the run with
#                    --screendump and tools/fbcheck.py instead.
#   --strict         exit 1 when bootlog.py's verdict is BOOT FAILED.  Default
#                    exit status stays 0 (gates match their own markers);
#                    --no-verdict-exit restores that if --strict came earlier.
#
# After QEMU ends, tools/bootlog.py classifies serial.log and its verdict
# (BOOT OK / DEGRADED / FAILED at <layer>) is printed.  Host messages use
# tools/lib/log.sh and are mirrored to $OUT/host.log (Docs/Logging.md).
#
# Files left in --out: serial.log (COM1), host.log, root.img, and qemu-int.log
# only with --trace.  QEMU runs under `taskpolicy -b` by default to keep the
# host cool.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
. "$ROOT/tools/lib/qemu.sh"
. "$ROOT/tools/lib/log.sh"
LOG_COMPONENT=xnu-boot
BUILD_DIR="$ROOT/../build"
KERNEL="$BUILD_DIR/sysroot/System/Library/Kernels/kernel"
EXT_SRC="$BUILD_DIR/sysroot/System/Library/Extensions"
HFS_ENC_SRC="$BUILD_DIR$ROOT/Kernel/Extensions/hfs/hfs_encodings/hfs_encodings.kext"
# Objdirs are keyed by the source path that built them.  A worktree whose build
# is an APFS clone of the main build only has the main tree's objdir key, so
# fall back to any hfs_encodings.kext under the build dir.
if [ ! -d "$HFS_ENC_SRC" ]; then
    for _enc in "$BUILD_DIR"/*/*/*/*/*/Kernel/Extensions/hfs/hfs_encodings/hfs_encodings.kext \
                "$BUILD_DIR"/*/*/*/*/*/*/*/Kernel/Extensions/hfs/hfs_encodings/hfs_encodings.kext; do
        if [ -d "$_enc" ]; then HFS_ENC_SRC=$_enc; break; fi
    done
fi
ROOT_DIR_OPT=""
USE_ROOT=1
ARCH=${XNU_BOOT_ARCH:-arm64}
ARCH_EXPLICIT=0
KERNEL_SET=0
LOADER_OPT=""
SECS=""
INTERACTIVE=0
STRICT=0
CPU=Penryn
CPU_SET=0
LAPTOP=0
LAPTOP_RAMDISK=0
NO_SERIAL=0
QEMU_MEM=2048
QEMU_SMP=1
ROOT_FREE_MB=1229
GDB=0
BUILD=1
OUT="$ROOT/out/arena/boot"
BOOT_ARGS=""
SERIAL_INPUT=""
SERIAL_EXPECT=""
INPUT_SCRIPT=""
TEST_JOB=""
FAST=0
# W5: XNU_BOOT_FAST=1 forces --fast for every boot in this shell, so gate
# scripts that hard-code their own flags (drawshot.sh, wsdrawshot.sh) can
# avoid the flaky ACPICPU::start stall under host load without being edited.
[ "${XNU_BOOT_FAST:-0}" = 1 ] && FAST=1
# A4 behaviour.  PHASE_TABLE only affects stdout; QUICK_INPUT/PCORES are opt-in
# (gated but kept off by default so other workers' boots stay unchanged).
# REUSE_IMAGE is on by default: A4-reuse gate proved byte-identical reuse and
# stamp sensitivity; --no-reuse-image forces a rebuild.
PHASE_TABLE=0
REUSE_IMAGE=1
QUICK_INPUT=0
PCORES=0
IMAGE_ONLY=0
# C7: qcow2 base + per-drive snapshot are the default (qcow2 makes the base
# checkpoint-capable; snapshot=on keeps every ordinary boot from mutating it).
# --raw restores B4's writable raw-image behaviour.  All older flags still work.
QCOW2=1
QCOW2_FILE=""
SNAPSHOT=1
TRACE=0
[ "${XNU_BOOT_PHASE_TABLE:-0}" = 1 ] && PHASE_TABLE=1
case ${XNU_BOOT_REUSE_IMAGE:-} in 1) REUSE_IMAGE=1 ;; 0) REUSE_IMAGE=0 ;; esac
[ "${XNU_BOOT_QUICK_INPUT:-0}" = 1 ] && QUICK_INPUT=1
[ "${XNU_BOOT_PCORES:-0}" = 1 ] && PCORES=1
# Env overrides accept 1 (on) and 0 (off); unset keeps the new defaults.
case ${XNU_BOOT_QCOW2:-} in 1) QCOW2=1 ;; 0) QCOW2=0 ;; esac
case ${XNU_BOOT_SNAPSHOT:-} in 1) SNAPSHOT=1 ;; 0) SNAPSHOT=0 ;; esac
case ${XNU_BOOT_RAW:-0} in 1) QCOW2=0; SNAPSHOT=0 ;; esac
[ "$PCORES" = 1 ] && FAST=1
GDBSTUB=0
STOP_ON=""
SCREENDUMPS=""
# C7 checkpoints: internal savevm/loadvm on the qcow2 base.
CHECKPOINT=""
CHECKPOINT_AFTER=""
FROM_CHECKPOINT=""
SERIAL_AFTER=""
SYSROOT="$BUILD_DIR/sysroot"

while [ $# -gt 0 ]; do
    case $1 in
        --arch) ARCH=$2; ARCH_EXPLICIT=1; shift 2 ;;
        --loader) LOADER_OPT=$2; shift 2 ;;
        --kernel) KERNEL=$2; KERNEL_SET=1; shift 2 ;;
        --root-dir) ROOT_DIR_OPT=$2; shift 2 ;;
        --no-root) USE_ROOT=0; shift ;;
        --secs) SECS=$2; shift 2 ;;
        --cpu) CPU=$2; CPU_SET=1; shift 2 ;;
        --laptop) LAPTOP=1; shift ;;
        --ramdisk|--laptop-ramdisk) LAPTOP_RAMDISK=1; shift ;;
        --no-serial) NO_SERIAL=1; shift ;;
        --gdb) GDB=1; shift ;;
        --no-build) BUILD=0; shift ;;
        --boot-args) BOOT_ARGS=$2; shift 2 ;;
        --serial-input) SERIAL_INPUT=$2; shift 2 ;;
        --serial-expect) SERIAL_EXPECT=$2; shift 2 ;;
        --input-script) INPUT_SCRIPT=$2; shift 2 ;;
        --test-job) TEST_JOB="$TEST_JOB $2"; shift 2 ;;
        --fast) FAST=1; shift ;;
        --pcores) PCORES=1; FAST=1; shift ;;
        --phase-table) PHASE_TABLE=1; shift ;;
        --reuse-image) REUSE_IMAGE=1; shift ;;
        --no-reuse-image) REUSE_IMAGE=0; shift ;;
        --quick-input) QUICK_INPUT=1; shift ;;
        --image-only|--build-only) IMAGE_ONLY=1; shift ;;
        --qcow2) QCOW2=1; shift ;;
        --qcow2-file) QCOW2_FILE=$2; shift 2 ;;
        --snapshot) SNAPSHOT=1; shift ;;
        --raw) QCOW2=0; SNAPSHOT=0; shift ;;
        --checkpoint) CHECKPOINT=$2; shift 2 ;;
        --checkpoint-after) CHECKPOINT_AFTER=$2; shift 2 ;;
        --from-checkpoint) FROM_CHECKPOINT=$2; shift 2 ;;
        --serial-after) SERIAL_AFTER=$2; shift 2 ;;
        --trace) TRACE=1; shift ;;
        --gdbstub) GDBSTUB=1; shift ;;
        --stop-on) STOP_ON=$2; shift 2 ;;
        --screendump) SCREENDUMPS="$SCREENDUMPS
$2"; shift 2 ;;
        --interactive) INTERACTIVE=1; shift ;;
        --strict) STRICT=1; shift ;;
        --no-verdict-exit) STRICT=0; shift ;;
        --out) OUT=$2; shift 2 ;;
        -h|--help) sed -n '2,60p' "$0"; exit 0 ;;
        *) log_fatal "unknown option $1" 2 ;;
    esac
done

# Architecture derivation.  arm64 is the default (AGENTS.md "Architecture
# policy"); x86_64 keeps the exact legacy q35/Penryn/OVMF path behind
# --arch x86_64.  --laptop (RAM-disk rd=md0 protocol) is x86_64-only.
case $ARCH in
    arm64)
        LOADER_NAME=BOOTAA64.EFI
        SYSROOT_NAME=sysroot-arm64
        # XNU_BOOT_ARM64_SYSROOT selects another complete sysroot (the warm-VM
        # image does this when WARMVM_SYSROOT names a test clone); default is
        # the shared live sysroot, unchanged.
        SYSROOT="${XNU_BOOT_ARM64_SYSROOT:-$BUILD_DIR/sysroot-arm64}"
        EXT_SRC="${XNU_BOOT_EXT_SRC:-$SYSROOT/System/Library/Extensions}"
        [ "$KERNEL_SET" = 1 ] || KERNEL="$SYSROOT/System/Library/Kernels/kernel"
        if [ -d "$SYSROOT/System/Library/Extensions/hfs_encodings.kext" ]; then
            HFS_ENC_SRC="$SYSROOT/System/Library/Extensions/hfs_encodings.kext"
        fi
        [ "$CPU_SET" = 1 ] || CPU=host
        if [ "$LAPTOP" = 1 ]; then
            log_fatal "--laptop is x86_64-only; use --arch x86_64" 2
        fi
        ;;
    x86_64)
        LOADER_NAME=BOOTX64.EFI
        if [ -n "${XNU_BOOT_AMD64_SYSROOT:-}" ]; then
            SYSROOT="$XNU_BOOT_AMD64_SYSROOT"
            SYSROOT_NAME=$(basename "$SYSROOT")
        elif [ -d "$BUILD_DIR/sysroot-amd64" ]; then
            SYSROOT="$BUILD_DIR/sysroot-amd64"
            SYSROOT_NAME=sysroot-amd64
        else
            SYSROOT="$BUILD_DIR/sysroot"
            SYSROOT_NAME=sysroot
        fi
        EXT_SRC="${XNU_BOOT_EXT_SRC:-$SYSROOT/System/Library/Extensions}"
        [ "$KERNEL_SET" = 1 ] || KERNEL="$SYSROOT/System/Library/Kernels/kernel"
        if [ -d "$SYSROOT/System/Library/Extensions/hfs_encodings.kext" ]; then
            HFS_ENC_SRC="$SYSROOT/System/Library/Extensions/hfs_encodings.kext"
        fi
        ;;
    *) log_fatal "--arch must be arm64 or x86_64, got '$ARCH'" 2 ;;
esac
LOADER_SRC=${LOADER_OPT:-"$ROOT/tools/bootloader/$LOADER_NAME"}
if [ "$LOADER_OPT" = xnu-loader ]; then
    [ "$ARCH" = x86_64 ] || log_fatal "--loader xnu-loader is x86_64-only" 2
    LOADER_SRC=$BUILD_DIR/xnu-loader/BOOTX64.EFI
fi

if [ "$LAPTOP" = 1 ]; then
    [ "$USE_ROOT" = 1 ] || log_fatal "--laptop needs a root image (drop --no-root)" 2
    [ -z "$CHECKPOINT$FROM_CHECKPOINT" ] || log_fatal "--laptop cannot use checkpoints (the root is on the stick)" 2
    QCOW2=0
    SNAPSHOT=0
    QEMU_MEM=8G
    QEMU_SMP=4
    [ "$CPU_SET" = 1 ] || CPU=Skylake-Client
    if [ "$LAPTOP_RAMDISK" = 1 ]; then
        # The RAM disk must fit in the booter region below 960 MiB
        # (uefi_stub.c XNU_BOOT_DATA_MAX_END: XNU's static map covers NKPT*2M),
        # so keep a lean 64 MiB free margin and prune build/dev/test bloat below.
        ROOT_FREE_MB=64
        BOOT_ARGS="${BOOT_ARGS:+$BOOT_ARGS }rd=md0"
    fi
    command -v mformat >/dev/null 2>&1 || log_fatal "--laptop needs mtools (brew install mtools)" 2
fi
if [ "$NO_SERIAL" = 1 ] && { [ "$INTERACTIVE" = 1 ] || [ -n "$SERIAL_INPUT" ]; }; then
    log_fatal "--no-serial cannot be combined with --interactive or --serial-input" 2
fi

# --secs: unset means 60 s unattended, unlimited (0) when interactive.
if [ -z "$SECS" ]; then
    if [ "$INTERACTIVE" = 1 ]; then SECS=0; else SECS=60; fi
fi
case $SECS in
    ''|*[!0-9]*) log_fatal "--secs needs a non-negative integer, got '$SECS'" 2 ;;
esac
if [ "$INTERACTIVE" = 1 ]; then
    FAST=1
    if [ -n "$SERIAL_INPUT" ]; then
        log_warn "--interactive ignores --serial-input"
        SERIAL_INPUT=""
    fi
    [ "$GDB" = 0 ] || log_fatal "--interactive and --gdb both want the terminal" 2
fi

[ -f "$KERNEL" ] || log_fatal "no kernel at $KERNEL (build it: tools/macbuild.sh --stage Kernel)" 2
if [ "$IMAGE_ONLY" = 0 ]; then
    eden_qemu_select "$ARCH" --firmware
    [ -f "$EDEN_QEMU_FW" ] || log_fatal "missing firmware $EDEN_QEMU_FW (set EDEN_QEMU_${ARCH} or QEMU_FW_DIR)" 2
    if [ "$ARCH" != arm64 ]; then
        [ -n "$EDEN_QEMU_FW_VARS" ] && [ -f "$EDEN_QEMU_FW_VARS" ] || \
            log_fatal "missing firmware variable store for $EDEN_QEMU_FW (set EDEN_FW_VARS_AMD64 or QEMU_FW_DIR)" 2
    fi
fi
if [ -n "$SERIAL_INPUT" ]; then
    [ -f "$SERIAL_INPUT" ] || log_fatal "no such --serial-input file: $SERIAL_INPUT" 2
    command -v python3 >/dev/null 2>&1 || log_fatal "--serial-input needs python3" 2
fi
if [ -n "$INPUT_SCRIPT" ]; then
    [ -f "$INPUT_SCRIPT" ] || log_fatal "no such --input-script file: $INPUT_SCRIPT" 2
    command -v python3 >/dev/null 2>&1 || log_fatal "--input-script needs python3" 2
fi
for job in $TEST_JOB; do
    [ -f "$job" ] || log_fatal "no such --test-job plist: $job" 2
done
if [ "$QCOW2" = 1 ] && ! command -v qemu-img >/dev/null 2>&1; then
    log_fatal "--qcow2 needs qemu-img (qemu-img convert -f raw -O qcow2)" 2
fi
# root logs in with the shell named in BSD/etc/master.passwd (/bin/zsh); an image
# without it would accept the password and then drop the session.
if [ "$USE_ROOT" = 1 ] && [ -z "$ROOT_DIR_OPT" ] && [ ! -f "$SYSROOT/bin/zsh" ] &&
   grep -q '^root:.*:/bin/zsh$' "$ROOT/BSD/etc/master.passwd" 2>/dev/null; then
    log_fatal "root's login shell is /bin/zsh but $SYSROOT/bin/zsh is missing (build it: bmake zsh)" 2
fi

if [ -n "$SCREENDUMPS" ]; then
    [ "$GDB" = 0 ] || log_fatal "--screendump needs the monitor socket; it cannot be combined with --gdb" 2
    command -v python3 >/dev/null 2>&1 || log_fatal "--screendump needs python3" 2
fi

rm -rf "$OUT"
mkdir -p "$OUT"
LOG_FILE="$OUT/host.log"

# C7 checkpoints are internal qcow2 snapshots: savevm cannot write through the
# per-drive snapshot overlay, so checkpoint modes force a writable qcow2 base.
if [ -n "$CHECKPOINT" ] && [ -n "$FROM_CHECKPOINT" ]; then
    log_fatal "--checkpoint and --from-checkpoint are mutually exclusive" 2
fi
if [ -n "$CHECKPOINT" ] && [ -z "$CHECKPOINT_AFTER" ]; then
    log_fatal "--checkpoint NAME needs --checkpoint-after REGEX" 2
fi
if [ -n "$CHECKPOINT" ] || [ -n "$FROM_CHECKPOINT" ]; then
    QCOW2=1
    SNAPSHOT=0
    log_info "C7: checkpoint mode uses a writable qcow2 base (no snapshot overlay)"
fi

# A4: turn the epoch markers logged around setup/guest milestones into a small
# table.  Always saved to $OUT/phase.table; --phase-table also prints it to
# stdout.  bootlog.py --phases renders the same table from a saved run.
emit_phase_table() {
    [ -n "${LOG_FILE:-}" ] && [ -f "$LOG_FILE" ] || return 0
    _pt=$(mktemp -d "${TMPDIR:-/tmp}/a4-phase.XXXXXX") || return 0
    for _n in SETUP-BEGIN BOOTLOADER-DONE AUDIT-DONE STAGE-DONE \
              IMAGE-BUILD-DONE IMAGE-DONE QEMU-START FW-FIRST-OUTPUT \
              KERNEL-ROOT LAUNCHD-UP LOGIN-PROMPT SERIAL-EXPECT-MATCHED QEMU-END; do
        _e=$(grep -m1 -E "(^| )$_n epoch=" "$LOG_FILE" 2>/dev/null |
             sed -n 's/.*epoch=\([0-9][0-9]*\).*/\1/p')
        [ -n "$_e" ] || _e=-
        printf '%s %s\n' "$_n" "$_e"
    done > "$_pt/rows"
    _q=$(awk '$1=="QEMU-START"{print $2}' "$_pt/rows")
    {
        printf '%-24s %-12s %7s %7s\n' phase epoch d-prev d-qemu
        awk -v q="${_q:--}" '
            $2 == "-" { printf "%-24s %-12s %7s %7s\n", $1, "-", "-", "-"; next }
            { dp = (prev == "" ? "-" : $2 - prev)
              dq = (q == "-" ? "-" : $2 - q)
              printf "%-24s %-12s %7s %7s\n", $1, $2, dp, dq
              prev = $2 }' "$_pt/rows"
    } > "$OUT/phase.table"
    rm -rf "$_pt"
    if [ "$PHASE_TABLE" = 1 ]; then
        echo "---- phase table (epochs = Unix s; d-* = deltas) ----"
        cat "$OUT/phase.table"
    fi
}

# Z8 boot-time: host-side phase epochs so a gate can build a before/after
# table for ravyn-made waits (X4 measured ~28 s firmware->login in the guest).
# The bootloader build was formerly before LOG_FILE was set, so its cost was
# invisible in host.log; move it here where every phase is recorded.
log_info "SETUP-BEGIN epoch=$(date +%s)"
[ "$QUICK_INPUT" = 1 ] && log_info "A4 quick input enabled (interval ${A4_INPUT_INTERVAL:-0.3}s)"
[ "$REUSE_IMAGE" = 1 ] && log_info "A4 image reuse enabled"
if [ "$BUILD" = 1 ]; then
    if [ "$ARCH" = arm64 ]; then
        # The arm64 loader is built by tools/bootloader/build-arm64.sh into
        # the canonical BOOTAA64.EFI (Docs/arm64/BOOT-CONTRACT.md §1, the
        # same location mkimage.sh uses); build.sh builds x86_64 only.
        # Rebuild when missing/stale, mirroring the x86_64 branch below.
        # A custom --loader PATH is reused exactly as found.
        if [ -z "$LOADER_OPT" ]; then
            _loader=$ROOT/tools/bootloader/BOOTAA64.EFI
            if [ ! -f "$_loader" ] || [ "$_loader" -ot "$ROOT/tools/bootloader/uefi_stub_arm64.c" ] ||
               [ "$_loader" -ot "$ROOT/tools/bootloader/edenboot_common.c" ] ||
               [ "$_loader" -ot "$ROOT/tools/bootloader/edenboot_common.h" ] ||
               [ "$_loader" -ot "$ROOT/tools/bootloader/xnu_handoff_arm64.S" ] ||
               [ "$_loader" -ot "$ROOT/tools/bootloader/build-arm64.sh" ]; then
                "$ROOT/tools/bootloader/build-arm64.sh" -q ||
                    log_fatal "building the arm64 loader failed (tools/bootloader/build-arm64.sh)" 2
                log_info "arm64 loader rebuilt from source"
            else
                log_info "arm64 loader reused (source unchanged)"
            fi
        elif [ -f "$LOADER_SRC" ]; then
            log_info "arm64 loader reused ($LOADER_SRC)"
        else
            log_fatal "no arm64 loader at $LOADER_SRC (pass --loader PATH to an existing BOOTAA64.EFI)" 2
        fi
    elif [ "$LOADER_OPT" = xnu-loader ]; then
        sh "$ROOT/tools/bootloader/xnu-loader/build.sh" -q -o "$LOADER_SRC" ||
            log_fatal "building xnu-loader failed (tools/bootloader/xnu-loader/build.sh)" 2
        log_info "xnu-loader built ($LOADER_SRC)"
    else
        # Z8: the loader is a pure function of its sources + build.sh.
        # Reuse it while all inputs are older.
        _loader=$ROOT/tools/bootloader/BOOTX64.EFI
        if [ ! -f "$_loader" ] || [ "$_loader" -ot "$ROOT/tools/bootloader/uefi_stub.c" ] ||
           [ "$_loader" -ot "$ROOT/tools/bootloader/edenboot_common.c" ] ||
           [ "$_loader" -ot "$ROOT/tools/bootloader/edenboot_common.h" ] ||
           [ "$_loader" -ot "$ROOT/tools/bootloader/xnu_handoff.S" ] ||
           [ "$_loader" -ot "$ROOT/tools/bootloader/build.sh" ]; then
            "$ROOT/tools/bootloader/build.sh" -q
            log_info "loader rebuilt from source"
        else
            log_info "loader reused (source unchanged)"
        fi
    fi
fi
[ "$BUILD" = 1 ] || [ -f "$LOADER_SRC" ] || \
    log_fatal "no loader at $LOADER_SRC (pass --loader PATH or drop --no-build)" 2
log_info "BOOTLOADER-DONE epoch=$(date +%s)"

mkdir -p "$OUT/fat/EFI/BOOT" "$OUT/fat/System/Library/Kernels" "$OUT/fat/System/Library/Extensions"
cp "$LOADER_SRC" "$OUT/fat/EFI/BOOT/$LOADER_NAME"
cp "$KERNEL" "$OUT/fat/System/Library/Kernels/kernel"
if [ "$ARCH" = arm64 ]; then cp "$KERNEL" "$OUT/fat/EFI/KERNEL"; fi
kext_count=0
if [ -d "$EXT_SRC" ]; then
    for kx in "$EXT_SRC"/*.kext; do
        [ -d "$kx" ] || continue
        cp -RL "$kx" "$OUT/fat/System/Library/Extensions/"
        kext_count=$((kext_count + 1))
    done
fi
if [ -d "$HFS_ENC_SRC" ] && [ ! -d "$OUT/fat/System/Library/Extensions/hfs_encodings.kext" ]; then
    cp -RL "$HFS_ENC_SRC" "$OUT/fat/System/Library/Extensions/"
    kext_count=$((kext_count + 1))
fi
find "$OUT/fat/System/Library/Extensions" -name '*.dSYM' -exec rm -rf {} + 2>/dev/null || true
chmod -R u+rwX "$OUT/fat"
# Variable store: x86_64 uses the split i386 vars file.  The Homebrew AArch64
# code image is unified (no separate vars file), so arm64 copies one only
# when the firmware directory ships it.
if [ "$IMAGE_ONLY" = 0 ]; then
    if [ "$ARCH" = arm64 ]; then
        [ -n "$EDEN_QEMU_FW_VARS" ] && [ -f "$EDEN_QEMU_FW_VARS" ] && cp "$EDEN_QEMU_FW_VARS" "$OUT/vars.fd"
    else
        cp "$EDEN_QEMU_FW_VARS" "$OUT/vars.fd"
    fi
fi

if [ -n "$BOOT_ARGS" ]; then
    printf '%s\n' "$BOOT_ARGS" > "$OUT/fat/boot-args"
    log_info "ESP boot-args '$BOOT_ARGS'"
fi

ensure_denim_stamp() {
    _stampbin="$OUT/.stamp-denim"
    _denim=$(command -v denim 2>/dev/null || true)
    [ -n "$_denim" ] || _denim="$HOME/.local/bin/denim"
    [ -x "$_denim" ] ||
        log_fatal "EDEN_STAMP=denim needs the denim compiler (~/.local/bin/denim)" 2
    _stale=0
    [ -x "$_stampbin" ] || _stale=1
    if [ "$_stale" = 0 ]; then
        for _src in "$ROOT/tools/image/stamp/src/"*.den \
                    "$ROOT/tools/image/stamp/package.toml"; do
            [ "$_src" -nt "$_stampbin" ] && _stale=1
        done
    fi
    [ "$_stale" = 0 ] && return 0
    log_info "building denim stamp ($_denim)"
    "$_denim" build "$ROOT/tools/image/stamp" -o "$_stampbin" ||
        log_fatal "denim stamp build failed (tools/image/stamp)" 2
    rm -rf "$ROOT/tools/image/stamp/out"
}

run_stamp() {
    if [ "${EDEN_STAMP:-python}" = denim ]; then
        "$OUT/.stamp-denim" "$@"
    else
        python3 "$ROOT/tools/image/stamp.py" "$@"
    fi
}

ensure_denim_symaudit() {
    _symbin="$OUT/.symaudit-denim"
    _denim=$(command -v denim 2>/dev/null || true)
    [ -n "$_denim" ] || _denim="$HOME/.local/bin/denim"
    [ -x "$_denim" ] ||
        log_fatal "EDEN_SYMAUDIT=denim needs the denim compiler (~/.local/bin/denim)" 2
    _stale=0
    [ -x "$_symbin" ] || _stale=1
    if [ "$_stale" = 0 ]; then
        for _src in "$ROOT/tools/symaudit/src/"*.den \
                    "$ROOT/tools/symaudit/package.toml"; do
            [ "$_src" -nt "$_symbin" ] && _stale=1
        done
    fi
    [ "$_stale" = 0 ] && return 0
    log_info "building denim symaudit ($_denim)"
    "$_denim" build "$ROOT/tools/symaudit" -o "$_symbin" ||
        log_fatal "denim symaudit build failed (tools/symaudit)" 2
    rm -rf "$ROOT/tools/symaudit/out"
}

run_symaudit() {
    if [ "${EDEN_SYMAUDIT:-python}" = denim ]; then
        "$OUT/.symaudit-denim" "$@"
    else
        python3 -I "$ROOT/tools/symaudit.py" "$@"
    fi
}

ROOT_IMG=""
if [ "$USE_ROOT" = 1 ]; then
    # B4 (A1 cross-lane request, defect 6): the system color catalog is
    # installed into the sysroot by tools/tests/A1-build-cocoa.sh, which is not
    # in the merger's post-world helper list.  Install it here, idempotently and
    # before the stamp is computed, so every boot stages the same Apple path
    # from the sysroot exactly as it stages the rest of the userland.
    if [ -d "$ROOT/SystemLibrary/Colors" ] && [ -d "$SYSROOT" ]; then
        mkdir -p "$SYSROOT/System/Library/Colors"
        chmod 755 "$SYSROOT/System/Library/Colors"
        for _clr in "$ROOT"/SystemLibrary/Colors/*.clr; do
            [ -f "$_clr" ] || continue
            _dst="$SYSROOT/System/Library/Colors/$(basename "$_clr")"
            [ -f "$_dst" ] || cp -f "$_clr" "$_dst"
            chmod 644 "$_dst"
        done
    fi
    # A4: reuse a previously built root.img when every staged input is
    # unchanged.  The stamp is computed from file metadata only (fast); a hit
    # skips both the cp -RP staging and the HFS build/verify.  The cache lives
    # in this worktree's out/ and holds at most one image (the latest stamp).
    ROOT_IMG="$OUT/root.img"
    reuse_hit=0
    img_stamp=""
    # B4: compute the content stamp whenever possible, not just when reusing:
    # --qcow2 uses the same stamp as its conversion-cache key.  Reuse itself is
    # still gated on REUSE_IMAGE exactly as before.
    if [ -z "$ROOT_DIR_OPT" ] && [ -f "$ROOT/tools/image/stamp.py" ]; then
        [ "${EDEN_STAMP:-python}" = denim ] && ensure_denim_stamp
        jobargs=""
        for job in $TEST_JOB; do jobargs="$jobargs --job $job"; done
        img_stamp=$(run_stamp "$ROOT" "$BUILD_DIR" --sysroot "$SYSROOT_NAME" $jobargs 2>/dev/null || echo "")
        # The free-space margin and laptop pruning change the image bytes, so include them in the key.
        [ -z "$img_stamp" ] || [ "$ROOT_FREE_MB" = 1229 ] || img_stamp="$img_stamp-free$ROOT_FREE_MB"
        [ -z "$img_stamp" ] || [ "$LAPTOP" = 0 ] || img_stamp="$img_stamp-laptop"
        if [ "$LAPTOP_RAMDISK" = 1 ]; then img_stamp="$img_stamp-ramdisk"; fi
        if [ "$REUSE_IMAGE" = 1 ]; then
            # arm64 gets its own cache: its sysroot differs from x86_64's, and
            # the x86_64 cache path stays unchanged for existing boots.
            if [ "$ARCH" = arm64 ]; then
                A4_CACHE="$ROOT/out/.A4-image-cache-arm64"
            else
                A4_CACHE="$ROOT/out/.A4-image-cache"
            fi
            if [ -n "$img_stamp" ] && [ -s "$A4_CACHE/$img_stamp.img" ]; then
                cp -c "$A4_CACHE/$img_stamp.img" "$ROOT_IMG" 2>/dev/null || \
                    cp "$A4_CACHE/$img_stamp.img" "$ROOT_IMG"
                log_info "root.img reused (content stamp $img_stamp)"
                log_info "IMAGE-BUILD-DONE epoch=$(date +%s) (reused)"
                log_info "IMAGE-DONE epoch=$(date +%s) (reused)"
                reuse_hit=1
            fi
        fi
    fi
    if [ "$reuse_hit" = 0 ]; then
    ROOT_STAGE="$OUT/root"
    if [ -n "$ROOT_DIR_OPT" ]; then
        [ -d "$ROOT_DIR_OPT" ] || log_fatal "--root-dir $ROOT_DIR_OPT is not a directory" 2
        ROOT_STAGE="$ROOT_DIR_OPT"
    else
        mkdir -p \
            "$ROOT_STAGE/dev" \
            "$ROOT_STAGE/sbin" \
            "$ROOT_STAGE/bin" \
            "$ROOT_STAGE/usr/lib/system" \
            "$ROOT_STAGE/usr/bin" \
            "$ROOT_STAGE/usr/sbin" \
            "$ROOT_STAGE/private/etc" \
            "$ROOT_STAGE/private/var/run" \
            "$ROOT_STAGE/private/var/log" \
            "$ROOT_STAGE/private/var/vm" \
            "$ROOT_STAGE/private/var/db/launchd.db/com.apple.launchd" \
            "$ROOT_STAGE/private/tmp" \
            "$ROOT_STAGE/Users" \
            "$ROOT_STAGE/Applications" \
            "$ROOT_STAGE/Library/Preferences" \
            "$ROOT_STAGE/System/Library/Frameworks" \
            "$ROOT_STAGE/System/Library/CoreServices" \
            "$ROOT_STAGE/System/Library/LaunchAgents" \
            "$ROOT_STAGE/System/Library/LaunchDaemons" \
            "$ROOT_STAGE/Library"
        # Apple-faithful modes (host Mac `stat -f '%Sp %Su:%Sg'`, 20 Nov 2026):
        #   /private/var/run 775 root:daemon, /private/tmp 1777 root:wheel,
        #   /private/var/vm 755 root:wheel, launchd.db/com.apple.launchd 755,
        #   /Applications 775 root:admin, /Users 755 root:admin, rest 755.
        # hfs.py owns everything as root, so group differs on run/Users/Apps;
        # modes are bit-exact.  launchd needs launchd.db/com.apple.launchd for
        # overrides.plist; the kernel needs /private/var/vm for swapfile0.
        chmod 1777 "$ROOT_STAGE/private/tmp"
        chmod 775 "$ROOT_STAGE/private/var/run" "$ROOT_STAGE/Applications"
        chmod 755 "$ROOT_STAGE/private/var/vm" "$ROOT_STAGE/private/var/log" \
            "$ROOT_STAGE/private/var/db/launchd.db" \
            "$ROOT_STAGE/private/var/db/launchd.db/com.apple.launchd" \
            "$ROOT_STAGE/Users" "$ROOT_STAGE/Library" \
            "$ROOT_STAGE/Library/Preferences" \
            "$ROOT_STAGE/System/Library" "$ROOT_STAGE/System/Library/LaunchAgents"
        ln -s private/etc "$ROOT_STAGE/etc"
        ln -s private/var "$ROOT_STAGE/var"
        ln -s private/tmp "$ROOT_STAGE/tmp"
        # D8: stage the whole single-user userland, not a hand-picked list.
        # Every executable in bin/, usr/bin/ and sbin/ runs in the guest, so
        # all three trees go in as-is; usr/lib supplies the complete library
        # closure (dylibs + the dyld loader) for them.  D9a adds usr/local/bin
        # (cftest) and the CoreFoundation framework; ICU lives in usr/lib.
        # usr/libexec carries getty(8) for the multi-user console.
        for rel in bin usr/bin usr/libexec sbin usr/sbin usr/local/bin usr/lib usr/share/zsh; do
            [ -d "$SYSROOT/$rel" ] || continue
            mkdir -p "$ROOT_STAGE/$rel"
            cp -RP "$SYSROOT/$rel/." "$ROOT_STAGE/$rel/"
        done
        # B4 (A1 cross-lane request, defect 6): the system color catalog and
        # the mandoc man pages live at fixed Apple paths in every macOS root.
        # Apple modes (host `ls -lde`): both dirs 755 root:wheel, files 644;
        # hfs.py owns everything as root and stores the staged mode bits.
        if [ -d "$SYSROOT/System/Library/Colors" ]; then
            mkdir -p "$ROOT_STAGE/System/Library/Colors"
            cp -RP "$SYSROOT/System/Library/Colors/." \
                "$ROOT_STAGE/System/Library/Colors/"
            chmod 755 "$ROOT_STAGE/System/Library/Colors"
            chmod 644 "$ROOT_STAGE"/System/Library/Colors/*.clr 2>/dev/null || true
        fi
        if [ -d "$SYSROOT/usr/share/man" ]; then
            mkdir -p "$ROOT_STAGE/usr/share/man"
            cp -RP "$SYSROOT/usr/share/man/." "$ROOT_STAGE/usr/share/man/"
            find "$ROOT_STAGE/usr/share/man" -type d -exec chmod 755 {} +
            find "$ROOT_STAGE/usr/share/man" -type f -exec chmod 644 {} +
        fi
        # C2/D6: Apple's Citrus conversion data lives at the fixed path
        # /usr/share/i18n/{esdb,csmapper}.  The build installs it there, but
        # the generic usr/share loop above only covers zsh, so without this
        # the guest has no iconv tables.  Host `ls -lde`: dirs 755 root:wheel,
        # files 644; hfs.py owns everything as root and keeps staged mode bits.
        # Stage only Apple's two subdirectories (build also leaves a README
        # that Apple's /usr/share/i18n does not have).
        if [ -d "$SYSROOT/usr/share/i18n" ]; then
            for rel in esdb csmapper; do
                [ -d "$SYSROOT/usr/share/i18n/$rel" ] || continue
                mkdir -p "$ROOT_STAGE/usr/share/i18n/$rel"
                cp -RP "$SYSROOT/usr/share/i18n/$rel/." "$ROOT_STAGE/usr/share/i18n/$rel/"
            done
            if [ -d "$ROOT_STAGE/usr/share/i18n" ]; then
                find "$ROOT_STAGE/usr/share/i18n" -type d -exec chmod 755 {} +
                find "$ROOT_STAGE/usr/share/i18n" -type f -exec chmod 644 {} +
            fi
        fi
        # D6: Apple man pages for the Apple-open-source tools ravyn ships
        # (file_cmds, text_cmds, shell_cmds, adv_cmds).  These pages are source
        # files under BSD/usr.bin/man/pages, not sysroot installs, so stage
        # them straight into Apple's fixed man1/man8 paths.  Each page keeps
        # its upstream BSD/ISC licence header verbatim.
        if [ -d "$ROOT/BSD/usr.bin/man/pages" ]; then
            mkdir -p "$ROOT_STAGE/usr/share/man/man1" "$ROOT_STAGE/usr/share/man/man8"
            for _pg in "$ROOT"/BSD/usr.bin/man/pages/*.1; do
                [ -f "$_pg" ] || continue
                cp -f "$_pg" "$ROOT_STAGE/usr/share/man/man1/"
            done
            for _pg in "$ROOT"/BSD/usr.bin/man/pages/*.8; do
                [ -f "$_pg" ] || continue
                cp -f "$_pg" "$ROOT_STAGE/usr/share/man/man8/"
            done
            find "$ROOT_STAGE/usr/share/man" -type d -exec chmod 755 {} +
            find "$ROOT_STAGE/usr/share/man" -type f -exec chmod 644 {} +
        fi
        # C8: Apple locale data at Apple paths/modes (host /usr/share/locale:
        # dirs 755, files 444).  Source files, not sysroot installs.
        if [ -d "$ROOT/BSD/share/locale" ]; then
            mkdir -p "$ROOT_STAGE/usr/share/locale"
            cp -RP "$ROOT/BSD/share/locale/C.UTF-8" \
                "$ROOT/BSD/share/locale/en_US.UTF-8" "$ROOT_STAGE/usr/share/locale/"
            find "$ROOT_STAGE/usr/share/locale" -type d -exec chmod 755 {} +
            find "$ROOT_STAGE/usr/share/locale" -type f -exec chmod 444 {} +
        fi
        # cp -RP drops the setuid bit; hfs.py keeps whatever mode is staged and
        # owns everything as root, so re-apply it for chsh/chpass (they must
        # write /etc/master.passwd for non-root callers).
        for f in chpass chsh; do
            [ -f "$ROOT_STAGE/usr/bin/$f" ] && chmod 4755 "$ROOT_STAGE/usr/bin/$f"
        done
        # Every framework the build installed (CoreFoundation, IOKit since
        # D9b, Foundation and CoreServices since D12).
        if [ -d "$SYSROOT/System/Library/Frameworks" ]; then
            mkdir -p "$ROOT_STAGE/System/Library/Frameworks"
            for fw in "$SYSROOT/System/Library/Frameworks"/*.framework; do
                [ -d "$fw" ] || continue
                # SkyLight is a PrivateFramework on the host (Apple SDK
                # SkyLight.tbd install-name =
                # /System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight).
                # The build helper also leaves a fallback copy here; do not
                # stage it, so the guest has SkyLight only under
                # PrivateFrameworks and dyld resolves its absolute install name.
                if [ "$(basename "$fw")" = "SkyLight.framework" ]; then
                    continue
                fi
                cp -RP "$fw" "$ROOT_STAGE/System/Library/Frameworks/"
            done
        fi
        # D4/S10: Apple's PrivateFrameworks are a real system tree. Stage it
        # from the sysroot so SkyLight is at its dyld-resolved absolute install
        # path instead of relying on the Frameworks fallback copy. The helper
        # installs the framework at this path (w4-build-skylight.sh).
        if [ -d "$SYSROOT/System/Library/PrivateFrameworks" ]; then
            mkdir -p "$ROOT_STAGE/System/Library/PrivateFrameworks"
            for fw in "$SYSROOT/System/Library/PrivateFrameworks"/*.framework; do
                [ -d "$fw" ] || continue
                cp -RP "$fw" "$ROOT_STAGE/System/Library/PrivateFrameworks/"
                # Apple's installed system framework has only Resources,
                # SkyLight and Versions at the top level (host `ls
                # /System/Library/PrivateFrameworks/SkyLight.framework`);
                # Headers/PrivateHeaders/Modules are SDK-only build artifacts.
                staged="$ROOT_STAGE/System/Library/PrivateFrameworks/$(basename "$fw")"
                for devonly in Headers PrivateHeaders Modules; do
                    rm -rf "$staged/$devonly"
                done
            done
        fi
        # D10: daemons' launchd plists and their /etc configuration.
        if [ -d "$SYSROOT/System/Library/LaunchDaemons" ]; then
            cp -RP "$SYSROOT/System/Library/LaunchDaemons/." \
                "$ROOT_STAGE/System/Library/LaunchDaemons/"
            # This test job starts the old WindowServer.app, which draws over
            # SkyLightServer. mkimage.sh leaves it out of real images too.
            [ "$LAPTOP" = 0 ] ||
                rm -f "$ROOT_STAGE/System/Library/LaunchDaemons"/org.eden.d16ws*.plist
        fi
        if [ -d "$SYSROOT/private/etc" ]; then
            cp -RP "$SYSROOT/private/etc/." "$ROOT_STAGE/private/etc/"
        fi
        mkdir -p "$ROOT_STAGE/private/var/log/asl" "$ROOT_STAGE/private/var/db" \
            "$ROOT_STAGE/private/var/root" "$ROOT_STAGE/private/var/empty"
        # D12: user and group databases (getpwuid() for NSHomeDirectory etc.).
        # X4: /etc/hosts (Apple's exact file) so getaddrinfo("localhost")
        # resolves via libsystem_info's file_module (/etc/hosts) on the guest.
        for f in master.passwd passwd group hosts services protocols resolv.conf; do
            [ -f "$ROOT/BSD/etc/$f" ] && cp -f "$ROOT/BSD/etc/$f" "$ROOT_STAGE/private/etc/$f"
        done
        chmod 600 "$ROOT_STAGE/private/etc/master.passwd" 2>/dev/null || true
        # Login-shell configuration: the BSD/etc "distribution" target is not
        # run by `bmake world`, so stage these straight from the source tree.
        for f in shells profile zprofile zshrc; do
            [ -f "$ROOT/BSD/etc/$f" ] && cp -f "$ROOT/BSD/etc/$f" "$ROOT_STAGE/private/etc/$f"
        done
        if [ -f "$SYSROOT/System/Library/CoreServices/SystemVersion.plist" ]; then
            mkdir -p "$ROOT_STAGE/System/Library/CoreServices"
            cp -f "$SYSROOT/System/Library/CoreServices/SystemVersion.plist" \
                "$ROOT_STAGE/System/Library/CoreServices/"
        fi
        # D16: WindowServer.app bundle (make windowserver-app), if assembled
        if [ -d "$SYSROOT/System/Library/CoreServices/WindowServer.app" ]; then
            mkdir -p "$ROOT_STAGE/System/Library/CoreServices"
            cp -RP "$SYSROOT/System/Library/CoreServices/WindowServer.app" \
                "$ROOT_STAGE/System/Library/CoreServices/"
        fi
        # crashp2dyld links a library that deliberately does not exist (the
        # crashp2dyld gate).  It would fail the audit below on every normal
        # boot, so keep it out of the image unless a --test-job names it.
        gate_dyld=""
        for rel in usr/local/bin usr/lib; do
            if [ -e "$ROOT_STAGE/$rel/crashp2dyld" ]; then
                case "$TEST_JOB" in
                    *crashp2dyld*) gate_dyld="$gate_dyld $rel" ;;
                esac
                rm -f "$ROOT_STAGE/$rel/crashp2dyld"
            fi
        done
        # Opt-in: a caller whose image does not need a binary that currently
        # fails the load-time audit (e.g. built against a stale SDK) lists it
        # here; default empty, so the audit set is unchanged for every other
        # image.  Paths are relative to the sysroot.
        for rel in ${XNU_BOOT_STAGE_EXCLUDE:-}; do
            rm -f "$ROOT_STAGE/$rel"
        done
        # Laptop RAM-disk profile: prune SDK/build/test artifacts from the
        # staged root (never mutating $SYSROOT) so root.img stays comfortably
        # below uefi_stub.c's 960 MiB XNU_BOOT_DATA_MAX_END ceiling.
        if [ "$LAPTOP" = 1 ] && [ "$LAPTOP_RAMDISK" = 1 ]; then
            find "$ROOT_STAGE/usr/lib" -maxdepth 2 -name '*.a' -delete 2>/dev/null || true
            find "$ROOT_STAGE" -name '*.dSYM' -exec rm -rf {} + 2>/dev/null || true
            if [ -d "$ROOT_STAGE/usr/lib/swift" ]; then
                find "$ROOT_STAGE/usr/lib/swift" -name '*.swiftmodule' -exec rm -rf {} + 2>/dev/null || true
            fi
            if [ -d "$ROOT_STAGE/System/Library/Frameworks" ]; then
                find "$ROOT_STAGE/System/Library/Frameworks" -maxdepth 4 -type d \
                    \( -name Headers -o -name PrivateHeaders -o -name Modules \) \
                    -exec rm -rf {} + 2>/dev/null || true
            fi
            if [ -f "$ROOT_STAGE/usr/lib/libicudata.dylib" ] && [ ! -L "$ROOT_STAGE/usr/lib/libicudata.dylib" ]; then
                for _icu in "$ROOT_STAGE/usr/lib/libicudata."*.*.dylib; do
                    if [ -f "$_icu" ]; then
                        ln -sf "$(basename "$_icu")" "$ROOT_STAGE/usr/lib/libicudata.dylib"
                        break
                    fi
                done
            fi
            if [ -d "$ROOT_STAGE/usr/local/bin" ]; then
                rm -f "$ROOT_STAGE/usr/local/bin"/HB-* \
                      "$ROOT_STAGE/usr/local/bin"/hb-* \
                      "$ROOT_STAGE/usr/local/bin"/P8-* \
                      "$ROOT_STAGE/usr/local/bin"/p8-* \
                      "$ROOT_STAGE/usr/local/bin"/p8_* \
                      "$ROOT_STAGE/usr/local/bin"/p1_* \
                      "$ROOT_STAGE/usr/local/bin"/p0-* \
                      "$ROOT_STAGE/usr/local/bin"/obs_* \
                      "$ROOT_STAGE/usr/local/bin"/test_* 2>/dev/null || true
            fi
        fi
        # The laptop image is the full desktop: programs, apps, fonts, wallpapers and the
        # default user (the same one tools/qemu/eden-desktop.sh sets up).
        if [ "$LAPTOP" = 1 ]; then
            for rel in System/Library/CoreServices System/Applications \
                "System/Library/Desktop Pictures" System/Library/Fonts Applications/Alacritty.app; do
                [ -d "$SYSROOT/$rel" ] || continue
                mkdir -p "$ROOT_STAGE/$rel"
                cp -RP "$SYSROOT/$rel/." "$ROOT_STAGE/$rel/"
            done
            find "$ROOT_STAGE/System" -name '*.dSYM' -exec rm -rf {} + 2>/dev/null || true
            [ -f "$ROOT_STAGE/private/etc/eden-login-user" ] ||
                printf 'eden\n' > "$ROOT_STAGE/private/etc/eden-login-user"
            [ -f "$ROOT_STAGE/private/etc/eden-passwd" ] ||
                printf 'eden:edUX.Y0I3hXPQ:501:20::0:0:Eden User:/var/root:/bin/zsh\n' \
                    > "$ROOT_STAGE/private/etc/eden-passwd"
            rm -f "$ROOT_STAGE/private/etc/eden-autologin"
            : > "$ROOT_STAGE/private/etc/eden-force-login"
        fi
        # The staged executables must not reference a library the image
        # lacks: symaudit's MISSING LIBS section must be empty.
        # Z8: the old loop forked `file -b` once per staged binary (~124 on a
        # full userland) just to test the Mach-O magic.  One Python pass reads
        # the first four bytes of each file instead: same set, one process.
        audit_roots=$(python3 - "$ROOT_STAGE" <<'PY'
import os, sys
root = sys.argv[1]
magics = (b'\xcf\xfa\xed\xfe', b'\xce\xfa\xed\xfe', b'\xfe\xed\xfa\xce',
          b'\xfe\xed\xfa\xcf', b'\xca\xfe\xba\xbe', b'\xca\xfe\xba\xbf')
skip = set(os.environ.get('XNU_BOOT_AUDIT_SKIP', '').split())
for rel in ('bin', 'usr/bin', 'usr/libexec', 'sbin', 'usr/sbin', 'usr/local/bin'):
    if rel in skip:
        continue
    d = os.path.join(root, rel)
    if not os.path.isdir(d):
        continue
    for name in sorted(os.listdir(d)):
        p = os.path.join(d, name)
        if not os.path.isfile(p):
            continue
        try:
            with open(p, 'rb') as f:
                magic = f.read(4)
        except OSError:
            continue
        if magic in magics:
            print('/%s/%s' % (rel, name))
PY
)
        if [ -n "$audit_roots" ] && [ -f "$ROOT/tools/symaudit.py" ] && command -v otool >/dev/null 2>&1; then
            [ "${EDEN_SYMAUDIT:-python}" = denim ] && ensure_denim_symaudit
            if audit=$(run_symaudit "$SYSROOT" $audit_roots); then
                audit_rc=0
            else
                audit_rc=$?
            fi
            missing=$(printf '%s\n' "$audit" | awk '/^MISSING LIBS:/{f=1;next}/^LOAD-TIME/{f=0}f&&NF')
            if [ -n "$missing" ]; then
                # LC_LOAD_WEAK_DYLIB references are optional at dyld load time;
                # only non-weak missing libraries are fatal.
                missing_hard=$(python3 - "$SYSROOT" "$missing" <<'PY'
import os, re, subprocess, sys
sysroot, text = sys.argv[1], sys.argv[2]
def is_weak_only(missing_lib, importers):
    for imp in importers:
        matches = []
        for sub in ('usr/lib', 'usr/lib/swift', 'usr/lib/system', 'System/Library/Frameworks', 'System/Library/PrivateFrameworks'):
            base = os.path.join(sysroot, sub)
            if not os.path.isdir(base): continue
            for dp, _, files in os.walk(base):
                if imp in files:
                    matches.append(os.path.join(dp, imp))
        if not matches:
            return False
        for mpath in matches:
            out = subprocess.run(['otool', '-l', mpath], capture_output=True, text=True).stdout.splitlines()
            for idx, line in enumerate(out):
                m = re.match(r'\s+cmd (LC_\w+)', line)
                if m and m.group(1) in ('LC_LOAD_DYLIB', 'LC_REEXPORT_DYLIB', 'LC_LOAD_UPWARD_DYLIB') and idx + 2 < len(out):
                    if missing_lib in out[idx + 2]:
                        return False
    return True
for raw in text.splitlines():
    s = raw.strip()
    if not s or ' <- ' not in s:
        print(raw)
        continue
    lib, who = s.split(' <- ', 1)
    imps = [w.strip() for w in who.split(',') if w.strip()]
    if not imps or not is_weak_only(lib.strip(), imps):
        print(raw)
PY
)
                if [ -n "$missing_hard" ]; then
                    log_error "staged userland has MISSING LIBS:"
                    printf '%s\n' "$missing_hard" >&2
                    exit 1
                fi
                log_warn "ignoring weak-only missing dylibs: $(printf '%s' "$missing" | tr '\n' ' ')"
            fi
            if [ "$audit_rc" -ne 0 ]; then
                log_error "staged userland has unresolved load-time symbols:"
                printf '%s\n' "$audit" | awk '/^LOAD-TIME/{f=1;print;next}/^LAZY/{f=0}f' >&2
                exit 1
            fi
            lazy=$(printf '%s\n' "$audit" | awk '/^LAZY UNRESOLVED/{print;exit}')
            log_info "userland audit clean ($(printf '%s\n' "$audit" | sed -n 's/^images: //p') images)"
            [ -z "$lazy" ] || log_warn "$lazy (call-time only)"
        fi
        log_info "AUDIT-DONE epoch=$(date +%s)"
    fi
    log_info "STAGE-DONE epoch=$(date +%s)"
    for rel in ${gate_dyld:-}; do
        mkdir -p "$ROOT_STAGE/$rel"
        cp -P "$SYSROOT/$rel/crashp2dyld" "$ROOT_STAGE/$rel/crashp2dyld"
    done
    if [ -n "$TEST_JOB" ]; then
        mkdir -p "$ROOT_STAGE/System/Library/LaunchDaemons"
        for job in $TEST_JOB; do
            cp -f "$job" "$ROOT_STAGE/System/Library/LaunchDaemons/$(basename "$job")"
            log_info "staged test job /System/Library/LaunchDaemons/$(basename "$job")"
        done
    fi
    # 64 MiB free: HFS warns ("LowDisk ... This should not happen") below ~10% free,
    # and a login shell's history/logs eat the old 16 MiB margin within minutes.
    # X4: Apple's xnu swapfile starts at MAX 1 GiB and halves down to a
    # 256 MiB minimum (vm_compressor_backing_store.h, non-embedded).  Each
    # failed preallocation logs "vnode_setsize ... failed" (an ERROR), so to
    # match Apple's large Data volume -- where 1 GiB succeeds first try with
    # no error -- leave 1.2 GiB free on ravynOS's single writable volume.
    python3 "$ROOT/tools/image/hfs.py" build -o "$ROOT_IMG" --root "$ROOT_STAGE" --free-mb "$ROOT_FREE_MB"
    log_info "IMAGE-BUILD-DONE epoch=$(date +%s)"
    python3 "$ROOT/tools/image/hfs.py" verify "$ROOT_IMG"
    log_info "IMAGE-DONE epoch=$(date +%s)"
    if [ "$REUSE_IMAGE" = 1 ] && [ -z "$ROOT_DIR_OPT" ] && [ -n "$img_stamp" ] &&
       [ -n "${A4_CACHE:-}" ]; then
        mkdir -p "$A4_CACHE"
        # Keep only the newest stamp: a 1.3 GiB image per boot would exhaust the
        # shared disk during a ten-worker sprint.
        for old in "$A4_CACHE"/*.img; do
            [ -e "$old" ] || continue
            [ "$old" = "$A4_CACHE/$img_stamp.img" ] || rm -f "$old"
        done
        cp -c "$ROOT_IMG" "$A4_CACHE/$img_stamp.img" 2>/dev/null || \
            cp "$ROOT_IMG" "$A4_CACHE/$img_stamp.img"
        log_info "root.img cached under stamp $img_stamp"
    fi
    fi  # reuse_hit == 0 (else the cached root.img is already in place)
fi

# B4: optional qcow2 base.  qemu-img convert turns the raw HFS image into a
# snapshot-capable base; the marker ties the cached .qcow2 to the exact input
# stamp so --no-reuse-image rebuilds cannot leave a stale conversion behind.
# C7: qcow2 is now the default; --raw restores the old writable raw path.
ROOT_DRIVE_FILE="$ROOT_IMG"
ROOT_DRIVE_FORMAT=raw
if [ "$QCOW2" = 1 ] && [ -n "$ROOT_IMG" ]; then
    if [ -n "$QCOW2_FILE" ]; then QCOW_IMG="$QCOW2_FILE"; else QCOW_IMG="$OUT/root.qcow2"; fi
    QMARK="$QCOW_IMG.stamp"
    if [ -n "$img_stamp" ]; then
        _qkey="stamp:$img_stamp"
    else
        _qkey="raw:$(wc -c < "$ROOT_IMG" | tr -d ' ')"
    fi
    if [ ! -s "$QCOW_IMG" ] || [ ! -f "$QMARK" ] ||
       [ "$(cat "$QMARK" 2>/dev/null)" != "$_qkey" ]; then
        log_info "B4: converting root.img -> qcow2 (key $_qkey)"
        rm -f "$QCOW_IMG"
        qemu-img convert -f raw -O qcow2 "$ROOT_IMG" "$QCOW_IMG" \
            || log_fatal "qemu-img convert failed" 1
        printf '%s' "$_qkey" > "$QMARK"
        log_info "B4: qcow2 base written ($(wc -c < "$QCOW_IMG" | tr -d ' ') bytes)"
    else
        log_info "B4: qcow2 base reused (key $_qkey)"
    fi
    ROOT_DRIVE_FILE="$QCOW_IMG"
    ROOT_DRIVE_FORMAT=qcow2
    log_info "B4: root drive format=qcow2 file=$QCOW_IMG"
fi

ensure_denim_usbdisk() {
    _usbdiskbin="$OUT/usbdisk-denim"
    _denim=$(command -v denim 2>/dev/null || true)
    [ -n "$_denim" ] || _denim="$HOME/.local/bin/denim"
    [ -x "$_denim" ] ||
        log_fatal "EDEN_USBDISK=denim needs the denim compiler (~/.local/bin/denim)" 1
    _stale=0
    [ -x "$_usbdiskbin" ] || _stale=1
    if [ "$_stale" = 0 ]; then
        for _src in "$ROOT/tools/image/usbdisk/src/"*.den \
                    "$ROOT/tools/image/usbdisk/package.toml"; do
            [ "$_src" -nt "$_usbdiskbin" ] && _stale=1
        done
    fi
    [ "$_stale" = 0 ] && return 0
    log_info "building denim usbdisk ($_denim)"
    "$_denim" build "$ROOT/tools/image/usbdisk" -o "$_usbdiskbin" ||
        log_fatal "denim usbdisk build failed (tools/image/usbdisk)" 1
    rm -rf "$ROOT/tools/image/usbdisk/out"
}

run_usbdisk() {
    if [ "${EDEN_USBDISK:-python}" = denim ]; then
        ensure_denim_usbdisk
        "$OUT/usbdisk-denim" "$@"
    else
        python3 "$ROOT/tools/image/usbdisk.py" "$@"
    fi
}

if [ "$LAPTOP" = 1 ]; then
    _usb_extra=""
    if [ "$LAPTOP_RAMDISK" = 1 ]; then _usb_extra="--ramdisk"; fi
    run_usbdisk build --esp-dir "$OUT/fat" \
        --root-img "$ROOT_IMG" $_usb_extra -o "$OUT/usb.img" || log_fatal "usb.img build failed" 1
    run_usbdisk verify "$OUT/usb.img" || log_fatal "usb.img verify failed" 1
    log_info "LAPTOP: $OUT/usb.img is the stick image (dd it as is)"
fi

if [ "$IMAGE_ONLY" = 1 ]; then
    log_info "IMAGE-ONLY: stamp=${img_stamp:-none} reused=$reuse_hit (no QEMU)"
    exit 0
fi

# C7: savevm/loadvm need every block device to support snapshots.  QEMU's
# vvfat (the fat:rw: ESP) and a writable pflash do not, so checkpoint mode
# converts both to qcow2 copies kept beside the qcow2 base (which survives the
# --out wipe between boots).  Ordinary boots keep vvfat/pflash exactly as before.
CKPT_ESP=""; CKPT_VARS=""
if [ -n "$CHECKPOINT" ] || [ -n "$FROM_CHECKPOINT" ]; then
    CKPT_ESP="$QCOW_IMG.esp.qcow2"
    CKPT_VARS="$QCOW_IMG.vars.qcow2"
    # Build once only: re-staging fat/ updates its mtimes on every boot, and
    # replacing this device after savevm would lose the snapshot in that device.
    if [ ! -s "$CKPT_ESP" ]; then
        _esp_raw="$ROOT/$OUT/esp.raw"
        dd if=/dev/zero of="$_esp_raw" bs=1m count=300 2>/dev/null
        mformat -i "$_esp_raw" -h 16 -t 512 -s 63 ::
        (cd "$OUT/fat" && mcopy -i "$_esp_raw" -s * ::)
        qemu-img convert -f raw -O qcow2 "$_esp_raw" "$CKPT_ESP" \
            || log_fatal "ESP qcow2 conversion failed" 1
        rm -f "$_esp_raw"
    fi
    if [ ! -s "$CKPT_VARS" ]; then
        # savevm needs a writable pflash vars device; the unified AArch64
        # code image has none to convert.
        [ "$ARCH" = arm64 ] && [ ! -f "$OUT/vars.fd" ] && \
            log_fatal "--checkpoint needs a split CODE/VARS firmware (none for the unified edk2-aarch64-code.fd)" 2
        qemu-img convert -f raw -O qcow2 "$OUT/vars.fd" "$CKPT_VARS" \
            || log_fatal "vars pflash qcow2 conversion failed" 1
    fi
    log_info "C7: snapshot-capable ESP + pflash vars prepared for checkpoint"
fi

log_info "kernel $(shasum -a 256 "$KERNEL" | cut -c1-16) $(ls -l "$KERNEL" | awk '{print $6, $7, $8}')"
log_info "loader $(shasum -a 256 "$OUT/fat/EFI/BOOT/$LOADER_NAME" | cut -c1-16), kext_bundles $kext_count, cpu $CPU, arch $ARCH"

if [ "$ARCH" = arm64 ]; then
    # ESP attaches as virtio-blk (MMIO); the HFS root attaches as AHCI
    # over PCIe (lane A7: EdenAHCIPort; see ROOT attach below).
    PFLASH1=""
    [ -f "$OUT/vars.fd" ] && PFLASH1="-drive if=pflash,format=raw,file=$OUT/vars.fd"
    ESPDRIVE="-drive format=raw,file=fat:rw:$OUT/fat,if=virtio"
else
    PFLASH1="-drive if=pflash,format=raw,file=$OUT/vars.fd"
    ESPDRIVE="-drive format=raw,file=fat:rw:$OUT/fat"
fi
if [ -n "$CKPT_VARS" ]; then
    PFLASH1="-drive if=pflash,format=qcow2,file=$CKPT_VARS"
    ESPDRIVE="-drive format=qcow2,file=$CKPT_ESP"
fi
if [ "$LAPTOP" = 1 ]; then
    ESPDRIVE="-device qemu-xhci,id=xhci -drive if=none,id=stick,format=raw,file=$OUT/usb.img -device usb-storage,bus=xhci.0,drive=stick,bootindex=0"
    ROOT_IMG=""
fi
if [ "$ARCH" = arm64 ]; then
    # Native-speed AArch64 guest: HVF on this arm64 Mac, KVM on Linux arm64,
    # TCG elsewhere (then -cpu max, since -cpu host needs hardware accel).
    case $(uname -s) in
        Darwin) XNU_ACCEL=hvf ;;
        *)      [ -r /dev/kvm ] && XNU_ACCEL=kvm || XNU_ACCEL=tcg ;;
    esac
    [ "${XNU_BOOT_ACCEL:-}" != "" ] && XNU_ACCEL=$XNU_BOOT_ACCEL
    [ "$XNU_ACCEL" = tcg ] && [ "$CPU_SET" = 0 ] && CPU=max
    log_info "arm64 QEMU accel $XNU_ACCEL cpu $CPU mem ${QEMU_MEM}M machine virt,gic-version=3,highmem=on"
    eden_qemu_select arm64 --firmware
    set -- "$EDEN_QEMU_BIN" -machine virt,gic-version=3,highmem=on \
        -accel "$XNU_ACCEL" -cpu "$CPU" -m "$QEMU_MEM" -smp "$QEMU_SMP" \
        -display "${XNU_BOOT_DISPLAY:-none}" -no-reboot -no-shutdown \
        -drive if=pflash,format=raw,readonly=on,file="$EDEN_QEMU_FW" \
        $PFLASH1 $ESPDRIVE \
        -device virtio-rng-device
else
    eden_qemu_select amd64 --firmware
    set -- "$EDEN_QEMU_BIN" -machine q35 -cpu "$CPU" -m "$QEMU_MEM" -smp "$QEMU_SMP" \
        -display "${XNU_BOOT_DISPLAY:-none}" -no-reboot -no-shutdown \
        -drive if=pflash,format=raw,readonly=on,file="$EDEN_QEMU_FW" \
        $PFLASH1 $ESPDRIVE \
        -device virtio-rng-pci
fi
# xnu-loader refuses to copy the kernel over firmware memory, and OVMF marks
# 0x800000 ACPI NVS while S3 is enabled
if [ "$LOADER_OPT" = xnu-loader ]; then
    set -- "$@" -global ICH9-LPC.disable_s3=1
fi
if [ -n "$ROOT_IMG" ]; then
    # B4: `snapshot=on` is QEMU's per-drive discard-on-exit overlay.  Scope it
    # to the root drive only: the global -snapshot flag also marks the
    # fat:rw: ESP read-only and vvfat then aborts at startup ("Unable to set
    # VVFAT to 'rw' when drive is read-only").  This is not the internal
    # `savevm` the A4 probe found unsupported on the raw HFS image.
    _snap=""
    [ "$SNAPSHOT" = 1 ] && _snap=",snapshot=on"
    if [ "$ARCH" = arm64 ]; then
        # Lane A7: root disk on AHCI (PCIe) for EdenAHCIPort.
        set -- "$@" -device ahci,id=ahci0 \
            -drive if=none,id=root,format="$ROOT_DRIVE_FORMAT",file="$ROOT_DRIVE_FILE"$_snap \
            -device ide-hd,drive=root,bus=ahci0.0
    else
        set -- "$@" -drive format="$ROOT_DRIVE_FORMAT",file="$ROOT_DRIVE_FILE"$_snap
    fi
    if [ "$SNAPSHOT" = 1 ]; then
        log_info "B4: root drive snapshot=on (guest writes go to a discard-on-exit overlay)"
    fi
fi
if [ -n "$FROM_CHECKPOINT" ]; then
    set -- "$@" -loadvm "$FROM_CHECKPOINT"
    log_info "C7: resume from checkpoint $FROM_CHECKPOINT (-loadvm)"
fi
MONSOCK=0
{ [ "$GDBSTUB" = 1 ] || [ -n "$SCREENDUMPS" ] || [ -n "$CHECKPOINT" ]; } && MONSOCK=1
[ "$MONSOCK" = 1 ] || set -- "$@" -monitor none
if [ "$NO_SERIAL" = 1 ]; then
    # Laptop without COM1: the guest finds no UART.  serial.log exists but
    # stays empty so the watchers and bootlog.py still have a file to read.
    : > "$OUT/serial.log"
    set -- "$@" -serial none
    log_info "LAPTOP: no serial port (-serial none)"
elif [ "$INTERACTIVE" = 1 ]; then
    set -- "$@" \
        -chardev stdio,id=s0,mux=on,signal=off,logfile="$OUT/serial.log" \
        -serial chardev:s0
else
    set -- "$@" \
        -chardev socket,id=s0,path="$OUT/serial.sock",server=on,wait=off,logfile="$OUT/serial.log" \
        -serial chardev:s0
fi
if [ "$TRACE" = 1 ]; then
    set -- "$@" -d int,cpu_reset -D "$OUT/qemu-int.log"
fi
if [ "$MONSOCK" = 1 ] && [ "$GDB" = 0 ]; then
    rm -f "$OUT/monitor.sock"
    set -- "$@" -monitor unix:"$OUT/monitor.sock",server=on,wait=off
fi
if [ -n "$INPUT_SCRIPT" ] && [ "$GDB" = 0 ]; then
    rm -f "$OUT/qmp.sock"
    set -- "$@" -qmp unix:"$OUT/qmp.sock",server=on,wait=off
fi
# A4: opt-in extra QEMU arguments for tuning experiments.  Intentionally
# word-split (like bootcheck.sh's QEMU_FLAGS) so a measurement run can try
# `-accel tcg,thread=multi -smp 2` without a code change per config.  Empty by
# default, so every existing boot's command line is unchanged.
if [ -n "${A4_QEMU_EXTRA:-}" ]; then
    log_info "A4 extra QEMU args: $A4_QEMU_EXTRA"
    set -- "$@" ${A4_QEMU_EXTRA}
fi
# Y8: `taskpolicy -b` pins QEMU to efficiency cores to keep the host cool.
# Under a parallel sprint it starves the firmware instead: measured on a
# 10-core host at load 18, 3 boots took 223/292/229 s to `login:` and
# 5/2/10 s to emit the first firmware byte; the same 3 boots at normal
# priority took 84/87/94 s and 2/1/1 s (tools/tests/Y8-flake.sh --slow vs
# --fast, out/Y8-ab-{slow,fast}).  A gate with a 240 s cap then reports a
# "never reached firmware" or "ACPICPU::start stall" that is really host
# starvation.  Keep the low-power default only while the host is idle.
if [ "$FAST" = 0 ] && command -v taskpolicy >/dev/null 2>&1; then
    la=$(sysctl -n vm.loadavg 2>/dev/null | awk '{printf "%d", $2}')
    ncpu=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)
    # Half the cores is already busy on a shared sprint host: boots with
    # taskpolicy -b at load 9-12 still took 138-149 s (FW delay 3-8 s).
    if [ -n "$la" ] && [ "$((la * 2))" -ge "$ncpu" ] 2>/dev/null; then
        log_warn "host load $la busy ($ncpu cores): QEMU at normal priority (taskpolicy -b would starve firmware)"
        FAST=1
    fi
fi
if [ "$FAST" = 0 ] && command -v taskpolicy >/dev/null 2>&1; then
    set -- taskpolicy -b "$@"
fi

if [ "$GDB" = 1 ]; then
    log_info "QEMU halted, gdbstub on localhost:1234. In another terminal:"
    echo "  lldb \"$KERNEL\" -o 'gdb-remote 1234'"
    echo "  (kslide is 0, so kernel symbols resolve at their link addresses; use"
    echo "   'breakpoint set -H -n <func>' for hardware breakpoints)"
    log_info "stop QEMU with 'kill' in lldb or Ctrl-C here."
    "$@" -S -s || true
else
    if [ "$INTERACTIVE" = 1 ]; then
        log_info "interactive console on this terminal (serial also logged to $OUT/serial.log)"
        echo "  - Wait for the 'login:' prompt (about 30 s), then log in as: root"
        echo "    (empty password: just press Return)."
        echo "  - root's shell is /bin/zsh (from /etc/master.passwd)."
        echo "  - Quit QEMU: press Ctrl-A, release, then x.  Ctrl-A h lists the other keys."
        echo "  - Ctrl-C goes to the guest, not to QEMU."
        [ "$SECS" -gt 0 ] && echo "  - Time limit: ${SECS}s."
        # Explicit <&0: a background job in a non-interactive sh would
        # otherwise get /dev/null on stdin.
        "$@" <&0 &
    else
        "$@" &
    fi
    qpid=$!
    # X4 boot-time: firmware start epoch for the firmware->login: measurement.
    log_info "QEMU-START epoch=$(date +%s)"
    input_pid=""
    qmp_pid=""
    qemu_reaped=0
    qemu_alive() {
        _st=$(ps -p "$1" -o stat= 2>/dev/null | tr -d ' ')
        [ -n "$_st" ] || return 1
        case $_st in Z*) return 1 ;; esac
        return 0
    }
    stop_pid() {
        [ -n "$1" ] || return 0
        if qemu_alive "$1"; then
            kill "$1" 2>/dev/null || true
            _n=0
            while qemu_alive "$1" && [ "$_n" -lt 10 ];
            do sleep 0.5; _n=$((_n + 1)); done
            if qemu_alive "$1"; then kill -9 "$1" 2>/dev/null || true; fi
        fi
        wait "$1" 2>/dev/null || true
    }
    cleanup_qemu() {
        [ "$qemu_reaped" = 1 ] && return 0
        qemu_reaped=1
        stop_pid "$qpid"
        [ -n "${input_pid:-}" ] && stop_pid "$input_pid" || true
        [ -n "${qmp_pid:-}" ] && stop_pid "$qmp_pid" || true
        return 0
    }
    trap cleanup_qemu EXIT
    if [ "$INTERACTIVE" = 0 ]; then
        trap 'exit 130' INT
        trap 'exit 143' TERM
    fi
    if [ -n "$INPUT_SCRIPT" ]; then
        python3 "$ROOT/tools/qmp-input.py" "$OUT/qmp.sock" "$INPUT_SCRIPT" \
            > "$OUT/qmp-input.log" 2>&1 &
        qmp_pid=$!
    fi
    if [ -n "$SERIAL_INPUT" ]; then
        input_interval=1.0
        [ "$QUICK_INPUT" = 1 ] && input_interval=${A4_INPUT_INTERVAL:-0.3}
        from_ckpt=0
        [ -n "$FROM_CHECKPOINT" ] && from_ckpt=1
        python3 - "$OUT/serial.sock" "$OUT/serial.log" "$SERIAL_INPUT" "$SECS" "$SERIAL_EXPECT" "$input_interval" "$OUT/serial-expect.epoch" "$SERIAL_AFTER" "$OUT/serial-after.epoch" "$from_ckpt" <<'PY' &
import re, socket, sys, time

(sock_path, log_path, script, timeout, expect, interval, epoch_path,
 after, after_epoch_path, from_ckpt) = sys.argv[1:11]
timeout = float(timeout)
interval = float(interval)
lines = []
with open(script, "r", encoding="utf-8", errors="replace") as f:
    for raw in f:
        line = raw.rstrip("\r\n")
        if line.strip() and not line.lstrip().startswith("#"):
            lines.append(line)

# Wait for the console marker that means input can start.  In single-user
# mode that is the real shell prompt in serial.log ("# "); launchd debug
# lines can be appended to the same line after the prompt (runtime.c:1191),
# so accept any line that *starts* with "# ".  A multi-user boot has no such
# prompt: --serial-expect 'login: ' waits for getty instead.
deadline = time.time() + timeout
if from_ckpt != "1":
    # A resumed guest is already logged in: -loadvm restores its shell, so no
    # fresh login:/prompt will be printed and waiting for one would time out.
    if expect:
        prompt = re.compile(expect.encode("utf-8"))
    else:
        prompt = re.compile(rb"(^|\n)#[ \t]")
    seen = False
    while time.time() < deadline:
        try:
            with open(log_path, "rb") as f:
                data = f.read()
        except OSError:
            data = b""
        if prompt.search(data):
            seen = True
            # X4 boot-time: record when the console prompt (login:/shell) appeared
            # so firmware->login: can be measured from host.log timestamps.
            # A4: also drop the epoch in a file so the parent shell can emit it
            # through log_info (and the phase table) after QEMU ends.
            matched = int(time.time())
            print("SERIAL-EXPECT-MATCHED epoch=%d" % matched, flush=True)
            try:
                with open(epoch_path, "w") as ef:
                    ef.write(str(matched))
            except OSError:
                pass
            break
        time.sleep(0.25)
    if not seen:
        sys.exit("serial-input: no shell prompt within %gs" % timeout)

sock = None
while time.time() < deadline:
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.connect(sock_path)
        break
    except OSError:
        if sock is not None:
            sock.close()
        sock = None
        time.sleep(0.1)
if sock is None:
    sys.exit("serial-input: cannot connect to %s" % sock_path)
if from_ckpt == "1":
    # Let QEMU finish restoring the saved CPU/device state before typing into
    # the shell that -loadvm brought back.
    time.sleep(1)

for line in lines:
    sock.sendall(line.encode("utf-8") + b"\n")
    # A4 --quick-input shrinks this fixed gap; the `sleep` commands *inside* a
    # serial script are intentionally left alone (the mu gate's survival test).
    time.sleep(interval)

if after:
    pat = re.compile(after.encode("utf-8"))
    while time.time() < deadline:
        try:
            with open(log_path, "rb") as f:
                data = f.read()
        except OSError:
            data = b""
        if pat.search(data):
            matched = int(time.time())
            print("SERIAL-AFTER-MATCHED epoch=%d" % matched, flush=True)
            try:
                with open(after_epoch_path, "w") as ef:
                    ef.write(str(matched))
            except OSError:
                pass
            break
        time.sleep(0.1)

# Stay connected until QEMU exits so the socket backend stays open.
sock.settimeout(1.0)
while True:
    try:
        if not sock.recv(65536):
            break
    except socket.timeout:
        pass
    except OSError:
        break
PY
        input_pid=$!
    fi
    # --screendump: SD_DONE holds the (1-based) indexes already dumped.
    SD_DONE=" "
    sd_run() {  # sd_run INDEX FILE: dump one screen through the monitor socket
        python3 -I - "$OUT/monitor.sock" "$2" <<'PY' && rc=0 || rc=$?
import os, socket, sys, time

sock_path, path = sys.argv[1:3]
path = os.path.abspath(path)
if os.path.dirname(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
try:
    os.unlink(path)
except OSError:
    pass
deadline = time.time() + 20
sock = None
while time.time() < deadline:
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.connect(sock_path)
        break
    except OSError:
        sock.close()
        sock = None
        time.sleep(0.2)
if sock is None:
    sys.exit("screendump: cannot connect to %s" % sock_path)
sock.settimeout(1.0)

def read_until_prompt(prev=b""):
    buf = prev
    while time.time() < deadline:
        if b"(qemu)" in buf and buf.rstrip().endswith(b"(qemu)"):
            return buf
        try:
            chunk = sock.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            break
        buf += chunk
    return buf

read_until_prompt()
sock.sendall(("screendump %s\n" % path).encode())
reply = read_until_prompt()
sock.close()
# The first line is the echoed command; anything after it is an error.
msg = reply.decode("utf-8", "replace").replace("\r", "").split("\n")
msg = [m for m in msg[1:] if m.strip() and "(qemu)" not in m]
for _ in range(50):
    if os.path.exists(path) and os.path.getsize(path) > 0:
        break
    time.sleep(0.1)
if msg or not os.path.exists(path) or os.path.getsize(path) == 0:
    sys.exit("screendump: %s failed: %s" % (path, " ".join(msg) or "no file"))
print("screendump: wrote %s (%d bytes)" % (path, os.path.getsize(path)), file=sys.stderr)
PY
        [ "$rc" -eq 0 ] && return 0
        log_warn "screendump $2 failed"
        return 1
    }
    sd_check() {  # sd_check FINAL: dump specs whose marker matched (or all when FINAL=1)
        sd_n=0
        printf '%s\n' "$SCREENDUMPS" | {
            while IFS= read -r spec; do
                [ -n "$spec" ] || continue
                sd_n=$((sd_n + 1))
                case $SD_DONE in *" $sd_n "*) continue ;; esac
                sd_file=${spec%%@*}
                sd_mark=""
                case $spec in *@*) sd_mark=${spec#*@} ;; esac
                if [ -n "$sd_mark" ] && [ "$1" != 1 ] &&
                    ! grep -a -q -E "$sd_mark" "$OUT/serial.log" 2>/dev/null; then
                    continue
                fi
                [ -z "$sd_mark" ] || [ "$1" = 1 ] || sleep 1  # let the pixels settle
                if [ -n "$sd_mark" ] && [ "$1" = 1 ] &&
                    ! grep -a -q -E "$sd_mark" "$OUT/serial.log" 2>/dev/null; then
                    log_warn "marker '$sd_mark' never appeared; dumping $sd_file at end of run"
                fi
                sd_run "$sd_n" "$sd_file" || true
                echo "$sd_n"
            done
        } > "$OUT/.sd_done"
        SD_DONE="$SD_DONE$(tr '\n' ' ' < "$OUT/.sd_done")"
    }
    ckpt_run() {  # ckpt_run TAG: save an internal qcow2 snapshot via the monitor
        python3 -I - "$OUT/monitor.sock" "$1" <<'PY' && return 0 || return 1
import socket, sys, time

sock_path, tag = sys.argv[1:3]
deadline = time.time() + 30
sock = None
while time.time() < deadline:
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.connect(sock_path)
        break
    except OSError:
        if sock is not None:
            sock.close()
        sock = None
        time.sleep(0.2)
if sock is None:
    sys.exit("savevm: cannot connect to %s" % sock_path)
sock.settimeout(1.0)

def read_prompt(prev=b""):
    buf = prev
    while time.time() < deadline:
        if buf.rstrip().endswith(b"(qemu)"):
            return buf
        try:
            chunk = sock.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            break
        buf += chunk
    return buf

read_prompt()
sock.sendall(("savevm %s\n" % tag).encode())
reply = read_prompt()
sock.close()
# The first line is the echoed command; anything else is an error.
msg = reply.decode("utf-8", "replace").replace("\r", "").split("\n")
msg = [m for m in msg[1:] if m.strip() and "(qemu)" not in m]
if msg:
    sys.exit("savevm %s: %s" % (tag, " ".join(msg)))
PY
    }
    i=0
    stopped_on=""
    ff_reason=""
    rootwait_since=0
    rootstill_since=0
    fw_seen=0
    kr_seen=0
    ld_seen=0
    lp_seen=0
    ckpt_done=""
    qstart=$(date +%s)
    while { [ "$SECS" -eq 0 ] || [ "$i" -lt "$SECS" ]; } && qemu_alive "$qpid"; do
        # Y8 flake triage: record when the guest first emits firmware output.
        # An empty serial.log until QEMU exits is "no firmware output", not a
        # guest hang; the delta from QEMU-START says whether QEMU was starved.
        if [ "$fw_seen" -eq 0 ] && [ -s "$OUT/serial.log" ]; then
            fw_seen=1
            log_info "FW-FIRST-OUTPUT epoch=$(date +%s) delta=$(( $(date +%s) - qstart ))s"
        fi
        # A4 phase epochs: when the guest reached each milestone.  The 1 s poll
        # gives second granularity, matching the host-side setup epochs.
        if [ "$kr_seen" -eq 0 ] && grep -a -q 'BSD root:' "$OUT/serial.log" 2>/dev/null; then
            kr_seen=1; log_info "KERNEL-ROOT epoch=$(date +%s)"
        fi
        if [ "$ld_seen" -eq 0 ] && grep -a -q 'launchd\[1\] has started up' "$OUT/serial.log" 2>/dev/null; then
            ld_seen=1; log_info "LAUNCHD-UP epoch=$(date +%s)"
        fi
        if [ "$lp_seen" -eq 0 ] && grep -a -q -E '(^|[^[:alpha:]])login:' "$OUT/serial.log" 2>/dev/null; then
            lp_seen=1; log_info "LOGIN-PROMPT epoch=$(date +%s)"
        fi
        if [ -n "$CHECKPOINT" ] && [ -z "$ckpt_done" ] &&
           grep -a -q -E "$CHECKPOINT_AFTER" "$OUT/serial.log" 2>/dev/null; then
            ckpt_done=1
            if ckpt_run "$CHECKPOINT"; then
                log_info "C7: checkpoint $CHECKPOINT saved epoch=$(date +%s)"
                stopped_on=1
                break
            fi
            log_warn "C7: savevm $CHECKPOINT failed (see monitor reply above)"
        fi
        [ -z "$SCREENDUMPS" ] || sd_check 0
        if [ -n "$SERIAL_AFTER" ] && [ -s "$OUT/serial-after.epoch" ]; then
            stopped_on=1
            log_info "--serial-after matched: $SERIAL_AFTER"
            break
        fi
        if [ -n "$STOP_ON" ] && grep -a -q -E "$STOP_ON" "$OUT/serial.log" 2>/dev/null; then
            stopped_on=1
            break
        fi
        if [ -z "$ff_reason" ] && [ "$INTERACTIVE" = 0 ] &&
           [ "${XNU_BOOT_FASTFAIL:-1}" != 0 ]; then
            if _ff=$(grep -a -m1 -E 'panic\(|Debugger called:|Kernel trap|Fatal trap|double fault|Triple fault|kxld:.*[Ff]ailed|[Kk]ext.*[Ff]ailed to load|[Ff]ailed to load kext|Can.t load kext' "$OUT/serial.log" 2>/dev/null); then
                ff_reason="FAIL fast-fail signature: $_ff"
            else
                _rw=$(awk '/BSD root:/{still=0; wait=0} /Still waiting for root device/{still++} /IOFindBSDRoot: waiting for root device to appear/{if (!wait) wait=1} END{print (still+0), (wait+0)}' "$OUT/serial.log" 2>/dev/null) || _rw="0 0"
                _still=$(printf '%s' "$_rw" | cut -d' ' -f1)
                _wait=$(printf '%s' "$_rw" | cut -d' ' -f2)
                _now=$(date +%s)
                if [ "${_wait:-0}" = 1 ]; then
                    [ "$rootwait_since" -eq 0 ] && rootwait_since=$_now
                else
                    rootwait_since=0
                fi
                if [ "${_still:-0}" -ge 1 ]; then
                    [ "$rootstill_since" -eq 0 ] && rootstill_since=$_now
                else
                    rootstill_since=0
                fi
                if [ "${_still:-0}" -ge 3 ]; then
                    ff_reason="FAIL root-wait: Still waiting for root device x${_still} with no BSD root after it"
                elif [ "${_still:-0}" -ge 1 ] && [ $((_now - rootstill_since)) -ge 20 ]; then
                    ff_reason="FAIL root-wait: Still waiting for root device, no BSD root 20s after first repeat"
                fi
            fi
            if [ -n "$ff_reason" ]; then
                log_warn "$ff_reason"
                break
            fi
        fi
        sleep 1; i=$((i + 1))
    done
    if [ -n "$stopped_on" ] && [ -n "$STOP_ON" ]; then
        log_info "--stop-on matched: $STOP_ON"
    fi
    if [ -z "$ff_reason" ] && [ -z "$stopped_on" ] &&
       [ "$INTERACTIVE" = 0 ] && ! qemu_alive "$qpid"; then
        if [ "$SECS" -eq 0 ] || [ "$i" -lt "$SECS" ]; then
            log_warn "FAIL fast-fail: QEMU exited after ${i}s (before marker/timeout)"
        fi
    fi
    if [ -n "$SCREENDUMPS" ] && qemu_alive "$qpid"; then
        sd_check 1
    fi
    stop_pid "$qpid"
    [ -n "$input_pid" ] && stop_pid "$input_pid" || true
    [ -n "$qmp_pid" ] && stop_pid "$qmp_pid" || true
    qmp_pid=""
    qemu_reaped=1
    if [ "$fw_seen" -eq 0 ]; then
        log_warn "no firmware output: QEMU emitted no serial bytes before exit (taskpolicy -b starvation or QEMU startup failure; not a guest hang)"
    fi
    log_info "QEMU-END epoch=$(date +%s)"
    log_info "QEMU ran ${i}s"
    [ "$INTERACTIVE" = 1 ] && stty sane 2>/dev/null || true
fi
# A4: the serial-input driver wrote the prompt-match epoch to a file (it is a
# background process with no access to log_info); mirror it into host.log so
# the phase table has the real serial-expect row.
if [ -s "$OUT/serial-expect.epoch" ]; then
    log_info "SERIAL-EXPECT-MATCHED epoch=$(cat "$OUT/serial-expect.epoch")"
fi
if [ -s "$OUT/serial-after.epoch" ]; then
    log_info "SERIAL-AFTER-MATCHED epoch=$(cat "$OUT/serial-after.epoch")"
fi

if [ "$INTERACTIVE" = 0 ]; then
echo "---- serial (filtered, last 35) ----"
grep -a -E "RAVYNOS|Darwin|panic|Panic|loader:|\[loader\]|\[kernel\]|handoff|kernel:|Exception|RIP|seed|ACPI|Kext|kext|PCI|IOPanic|BSD root|root on|mount|hfs|devfs|load_init_program|launchd" \
    "$OUT/serial.log" 2>/dev/null | tail -35 || true
echo "---- serial (raw, last 15 lines) ----"
tail -15 "$OUT/serial.log" 2>/dev/null | LC_ALL=C tr -cd '\11\12\15\40-\176' || true
echo
echo "---- first CPU exceptions (vectors 0x00-0x1f) ----"
if [ -s "$OUT/qemu-int.log" ]; then
    grep -n -m5 -E ' v=[01][0-9a-f] ' "$OUT/qemu-int.log" || echo "(none)"
    first=$(grep -n -m1 -E ' v=[01][0-9a-f] ' "$OUT/qemu-int.log" | cut -d: -f1 || true)
    if [ -n "$first" ]; then
        echo "---- registers at the first exception ----"
        sed -n "$((first + 1)),$((first + 22))p" "$OUT/qemu-int.log"
    fi
    grep -a -m1 -E 'Triple fault' "$OUT/qemu-int.log" || true
else
    echo "(no qemu-int.log)"
fi
fi
log_info "full logs in $OUT/serial.log, $OUT/host.log and $OUT/qemu-int.log"

# A4: always leave a phase table next to serial.log/host.log, even when the
# verdict below exits non-zero.
emit_phase_table

# Layered verdict (Docs/Logging.md): classify serial.log and say how far it got.
verdict_rc=0
if command -v python3 >/dev/null 2>&1 && [ -f "$OUT/serial.log" ]; then
    echo "---- boot verdict (tools/bootlog.py) ----"
    vout=$(python3 -I "$ROOT/tools/bootlog.py" "$OUT") || verdict_rc=$?
    printf '%s\n' "$vout"
    printf '%s\n' "$vout" | tail -1 | sed 's/^/verdict: /' >> "$LOG_FILE"
else
    log_warn "no verdict: python3 or $OUT/serial.log missing"
fi
if [ "$STRICT" = 1 ] && [ "$verdict_rc" -eq 1 ]; then
    exit 1
fi
