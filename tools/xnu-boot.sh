#!/bin/sh
# Boot the built XNU kernel through our UEFI loader in QEMU and print a short
# verdict: filtered serial output plus the first CPU exceptions.  This is the
# Docs/archive/DarwinBoot-log.md §3 fat:rw recipe as one command (D6 inner loop).
#
# Usage: tools/xnu-boot.sh [--kernel PATH] [--root-dir PATH] [--no-root]
#                          [--secs N] [--cpu MODEL] [--gdb] [--no-build]
#                          [--boot-args STRING] [--serial-input FILE]
#                          [--test-job PLIST] [--fast] [--trace]
#                          [--stop-on REGEX] [--out DIR]
#   --kernel PATH    Mach-O kernel (default ../build/sysroot/System/Library/Kernels/kernel)
#   --root-dir PATH  Directory to stage into Apple_HFS root.img (default: minimal / + sysroot userland)
#   --no-root        Omit the HFS+ root disk (stop at IOFindBSDRoot)
#   --secs N         let QEMU run N seconds, then kill it (default 60)
#   --cpu MODEL      QEMU -cpu model (default Penryn: XNU checks for an Intel vendor)
#   --gdb            start QEMU halted with a gdbstub on :1234 and wait for it to
#                    exit; attach with the lldb line printed below
#   --no-build       reuse tools/bootloader/BOOTX64.EFI instead of rebuilding it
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
#   --test-job PLIST install a launchd plist (D9b gate) into
#                    /System/Library/LaunchDaemons; repeatable; not staged by default
#   --fast           do not put QEMU on efficiency cores (taskpolicy -b)
#   --trace          enable QEMU -d int,cpu_reset (only for fault debugging)
#   --gdbstub        open a QEMU monitor on $OUT/monitor.sock; send it
#                    `gdbserver tcp:127.0.0.1:1234` once the guest is where you
#                    want it, then attach lldb (see tools/kstacks.py).  A gdbstub
#                    open from power-on stalls the boot during kext loading.
#   --stop-on REGEX  kill QEMU as soon as serial.log matches REGEX
#   --out DIR        work directory (default out/arena/boot)
#
# Files left in --out: serial.log (COM1), root.img, and qemu-int.log only with
# --trace.  QEMU runs under `taskpolicy -b` by default to keep the host cool.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BUILD_DIR="$ROOT/../build"
KERNEL="$BUILD_DIR/sysroot/System/Library/Kernels/kernel"
EXT_SRC="$BUILD_DIR/sysroot/System/Library/Extensions"
HFS_ENC_SRC="$BUILD_DIR$ROOT/Kernel/Extensions/hfs/hfs_encodings/hfs_encodings.kext"
ROOT_DIR_OPT=""
USE_ROOT=1
SECS=60
CPU=Penryn
GDB=0
BUILD=1
OUT="$ROOT/out/arena/boot"
BOOT_ARGS=""
SERIAL_INPUT=""
SERIAL_EXPECT=""
TEST_JOB=""
FAST=0
TRACE=0
GDBSTUB=0
STOP_ON=""
FW=${QEMU_FW_DIR:-/opt/homebrew/share/qemu}

while [ $# -gt 0 ]; do
    case $1 in
        --kernel) KERNEL=$2; shift 2 ;;
        --root-dir) ROOT_DIR_OPT=$2; shift 2 ;;
        --no-root) USE_ROOT=0; shift ;;
        --secs) SECS=$2; shift 2 ;;
        --cpu) CPU=$2; shift 2 ;;
        --gdb) GDB=1; shift ;;
        --no-build) BUILD=0; shift ;;
        --boot-args) BOOT_ARGS=$2; shift 2 ;;
        --serial-input) SERIAL_INPUT=$2; shift 2 ;;
        --serial-expect) SERIAL_EXPECT=$2; shift 2 ;;
        --test-job) TEST_JOB="$TEST_JOB $2"; shift 2 ;;
        --fast) FAST=1; shift ;;
        --trace) TRACE=1; shift ;;
        --gdbstub) GDBSTUB=1; shift ;;
        --stop-on) STOP_ON=$2; shift 2 ;;
        --out) OUT=$2; shift 2 ;;
        -h|--help) sed -n '2,40p' "$0"; exit 0 ;;
        *) echo "xnu-boot: unknown option $1" >&2; exit 2 ;;
    esac
done

[ -f "$KERNEL" ] || { echo "xnu-boot: no kernel at $KERNEL (build it: tools/macbuild.sh --stage Kernel)" >&2; exit 2; }
for f in "$FW/edk2-x86_64-code.fd" "$FW/edk2-i386-vars.fd"; do
    [ -f "$f" ] || { echo "xnu-boot: missing firmware $f (set QEMU_FW_DIR)" >&2; exit 2; }
done
if [ -n "$SERIAL_INPUT" ]; then
    [ -f "$SERIAL_INPUT" ] || { echo "xnu-boot: no such --serial-input file: $SERIAL_INPUT" >&2; exit 2; }
    command -v python3 >/dev/null 2>&1 || { echo "xnu-boot: --serial-input needs python3" >&2; exit 2; }
fi
for job in $TEST_JOB; do
    [ -f "$job" ] || { echo "xnu-boot: no such --test-job plist: $job" >&2; exit 2; }
done

if [ "$BUILD" = 1 ]; then
    "$ROOT/tools/bootloader/build.sh" -q
fi

rm -rf "$OUT"
mkdir -p "$OUT/fat/EFI/BOOT" "$OUT/fat/System/Library/Kernels" "$OUT/fat/System/Library/Extensions"
cp "$ROOT/tools/bootloader/BOOTX64.EFI" "$OUT/fat/EFI/BOOT/BOOTX64.EFI"
cp "$KERNEL" "$OUT/fat/System/Library/Kernels/kernel"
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
cp "$FW/edk2-i386-vars.fd" "$OUT/vars.fd"

if [ -n "$BOOT_ARGS" ]; then
    printf '%s\n' "$BOOT_ARGS" > "$OUT/fat/boot-args"
    echo "xnu-boot: ESP boot-args '$BOOT_ARGS'"
fi

ROOT_IMG=""
if [ "$USE_ROOT" = 1 ]; then
    ROOT_STAGE="$OUT/root"
    if [ -n "$ROOT_DIR_OPT" ]; then
        [ -d "$ROOT_DIR_OPT" ] || { echo "xnu-boot: --root-dir $ROOT_DIR_OPT is not a directory" >&2; exit 2; }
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
            "$ROOT_STAGE/private/tmp" \
            "$ROOT_STAGE/System/Library/Frameworks" \
            "$ROOT_STAGE/System/Library/CoreServices" \
            "$ROOT_STAGE/System/Library/LaunchDaemons" \
            "$ROOT_STAGE/Library"
        chmod 1777 "$ROOT_STAGE/private/tmp"
        ln -s private/etc "$ROOT_STAGE/etc"
        ln -s private/var "$ROOT_STAGE/var"
        ln -s private/tmp "$ROOT_STAGE/tmp"
        SYSROOT="$BUILD_DIR/sysroot"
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
                cp -RP "$fw" "$ROOT_STAGE/System/Library/Frameworks/"
            done
        fi
        # D10: daemons' launchd plists and their /etc configuration.
        if [ -d "$SYSROOT/System/Library/LaunchDaemons" ]; then
            cp -RP "$SYSROOT/System/Library/LaunchDaemons/." \
                "$ROOT_STAGE/System/Library/LaunchDaemons/"
        fi
        if [ -d "$SYSROOT/private/etc" ]; then
            cp -RP "$SYSROOT/private/etc/." "$ROOT_STAGE/private/etc/"
        fi
        mkdir -p "$ROOT_STAGE/private/var/log/asl" "$ROOT_STAGE/private/var/db" \
            "$ROOT_STAGE/private/var/root" "$ROOT_STAGE/private/var/empty"
        # D12: user and group databases (getpwuid() for NSHomeDirectory etc.).
        for f in master.passwd passwd group; do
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
        # The staged executables must not reference a library the image
        # lacks: symaudit's MISSING LIBS section must be empty.
        audit_roots=""
        for rel in bin usr/bin usr/libexec sbin usr/sbin usr/local/bin; do
            [ -d "$ROOT_STAGE/$rel" ] || continue
            for f in "$ROOT_STAGE/$rel"/*; do
                [ -f "$f" ] || continue
                case $(file -b "$f") in
                    Mach-O*) audit_roots="$audit_roots /$rel/$(basename "$f")" ;;
                esac
            done
        done
        if [ -n "$audit_roots" ] && [ -f "$ROOT/tools/symaudit.py" ] && command -v otool >/dev/null 2>&1; then
            if audit=$(python3 -I "$ROOT/tools/symaudit.py" "$SYSROOT" $audit_roots); then
                audit_rc=0
            else
                audit_rc=$?
            fi
            missing=$(printf '%s\n' "$audit" | awk '/^MISSING LIBS:/{f=1;next}/^LOAD-TIME/{f=0}f&&NF')
            if [ -n "$missing" ]; then
                echo "xnu-boot: staged userland has MISSING LIBS:" >&2
                printf '%s\n' "$missing" >&2
                exit 1
            fi
            if [ "$audit_rc" -ne 0 ]; then
                echo "xnu-boot: staged userland has unresolved load-time symbols:" >&2
                printf '%s\n' "$audit" | awk '/^LOAD-TIME/{f=1;print;next}/^LAZY/{f=0}f' >&2
                exit 1
            fi
            lazy=$(printf '%s\n' "$audit" | awk '/^LAZY UNRESOLVED/{print;exit}')
            echo "xnu-boot: userland audit clean ($(printf '%s\n' "$audit" | sed -n 's/^images: //p') images)"
            [ -z "$lazy" ] || echo "xnu-boot: $lazy (call-time only)"
        fi
    fi
    if [ -n "$TEST_JOB" ]; then
        mkdir -p "$ROOT_STAGE/System/Library/LaunchDaemons"
        for job in $TEST_JOB; do
            cp -f "$job" "$ROOT_STAGE/System/Library/LaunchDaemons/$(basename "$job")"
            echo "xnu-boot: staged test job /System/Library/LaunchDaemons/$(basename "$job")"
        done
    fi
    ROOT_IMG="$OUT/root.img"
    python3 "$ROOT/tools/image/hfs.py" build -o "$ROOT_IMG" --root "$ROOT_STAGE"
    python3 "$ROOT/tools/image/hfs.py" verify "$ROOT_IMG"
fi

echo "xnu-boot: kernel $(shasum -a 256 "$KERNEL" | cut -c1-16) $(ls -l "$KERNEL" | awk '{print $6, $7, $8}')"
echo "xnu-boot: loader $(shasum -a 256 "$OUT/fat/EFI/BOOT/BOOTX64.EFI" | cut -c1-16), kext_bundles $kext_count, cpu $CPU"

set -- qemu-system-x86_64 -machine q35 -cpu "$CPU" -m 2048 \
    -display none -no-reboot -no-shutdown \
    -drive if=pflash,format=raw,readonly=on,file="$FW/edk2-x86_64-code.fd" \
    -drive if=pflash,format=raw,file="$OUT/vars.fd" \
    -drive format=raw,file=fat:rw:"$OUT/fat" \
    -device virtio-rng-pci
if [ -n "$ROOT_IMG" ]; then
    set -- "$@" -drive format=raw,file="$ROOT_IMG"
fi
[ "$GDBSTUB" = 1 ] || set -- "$@" -monitor none
set -- "$@" \
    -chardev socket,id=s0,path="$OUT/serial.sock",server=on,wait=off,logfile="$OUT/serial.log" \
    -serial chardev:s0
if [ "$TRACE" = 1 ]; then
    set -- "$@" -d int,cpu_reset -D "$OUT/qemu-int.log"
fi
if [ "$GDBSTUB" = 1 ] && [ "$GDB" = 0 ]; then
    rm -f "$OUT/monitor.sock"
    set -- "$@" -monitor unix:"$OUT/monitor.sock",server=on,wait=off
fi
if [ "$FAST" = 0 ] && command -v taskpolicy >/dev/null 2>&1; then
    set -- taskpolicy -b "$@"
fi

if [ "$GDB" = 1 ]; then
    echo "xnu-boot: QEMU halted, gdbstub on localhost:1234. In another terminal:"
    echo "  lldb \"$KERNEL\" -o 'gdb-remote 1234'"
    echo "  (kslide is 0, so kernel symbols resolve at their link addresses; use"
    echo "   'breakpoint set -H -n <func>' for hardware breakpoints)"
    echo "xnu-boot: stop QEMU with 'kill' in lldb or Ctrl-C here."
    "$@" -S -s || true
else
    "$@" &
    qpid=$!
    input_pid=""
    if [ -n "$SERIAL_INPUT" ]; then
        python3 - "$OUT/serial.sock" "$OUT/serial.log" "$SERIAL_INPUT" "$SECS" "$SERIAL_EXPECT" <<'PY' &
import re, socket, sys, time

sock_path, log_path, script, timeout, expect = sys.argv[1:6]
timeout = float(timeout)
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
if expect:
    prompt = re.compile(expect.encode("utf-8"))
else:
    prompt = re.compile(rb"(^|\n)#[ \t]")
deadline = time.time() + timeout
seen = False
while time.time() < deadline:
    try:
        with open(log_path, "rb") as f:
            data = f.read()
    except OSError:
        data = b""
    if prompt.search(data):
        seen = True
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

for line in lines:
    sock.sendall(line.encode("utf-8") + b"\n")
    time.sleep(1.0)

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
    i=0
    stopped_on=""
    while [ "$i" -lt "$SECS" ] && kill -0 "$qpid" 2>/dev/null; do
        if [ -n "$STOP_ON" ] && grep -a -q -E "$STOP_ON" "$OUT/serial.log" 2>/dev/null; then
            stopped_on=1
            break
        fi
        sleep 1; i=$((i + 1))
    done
    if [ -n "$stopped_on" ]; then
        echo "xnu-boot: --stop-on matched: $STOP_ON"
    fi
    kill "$qpid" 2>/dev/null || true
    wait "$qpid" 2>/dev/null || true
    if [ -n "$input_pid" ]; then
        kill "$input_pid" 2>/dev/null || true
        wait "$input_pid" 2>/dev/null || true
    fi
    echo "xnu-boot: QEMU ran ${i}s"
fi

echo "---- serial (filtered, last 35) ----"
grep -a -E "RAVYNOS|Darwin|panic|Panic|loader:|handoff|kernel:|Exception|RIP|seed|ACPI|Kext|kext|PCI|IOPanic|BSD root|root on|mount|hfs|devfs|load_init_program|launchd" \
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
echo "xnu-boot: full logs in $OUT/serial.log and $OUT/qemu-int.log"
