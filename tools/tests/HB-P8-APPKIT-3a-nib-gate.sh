#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-APPKIT-3a-nib-gate.sh -- Host-first dual-arch (arm64 HVF + amd64 TCG)
# parity & hygiene gate for P8-APPKIT-3a (Slice 1 of 2):
#   - NSNibArchiveDecoder: NSNumber (int/float/double/bool), NSData, NSDate,
#     NSURL, NSUUID, NSSecureCoding, single-init NSClassSwapper (zero double-init)
#   - NSNib -initWithNibData:bundle: + instantiateWithOwner:topLevelObjects:
#     + NSTableView -registerNib:forIdentifier: repeated roundtrip
#   - Post-decode NSLayoutConstraint activation BEFORE awakeFromNib,
#     NSNibOutletConnector (setter + ivar + KVC), NSNibBindingConnector + VT
#   - Dual-arch binary hygiene via tools/fleet/verify-bin.sh
#
# Usage:
#   sh tools/tests/HB-P8-APPKIT-3a-nib-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done
case "$ARCH_MODE" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH_MODE" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-APPKIT-3a-nib}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-APPKIT-3a-nib-probe.m"
HOST_REF="$ROOT/tools/tests/HB-P8-APPKIT-3a-nib-host-ref.txt"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

BOOTSLOT=""

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-APPKIT-3a %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}
release_lock() {
    rm -rf "$LOCK"
}

acquire_bootslot() {
    while true; do
        for _s in "$COORD/bootslot.1" "$COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf 'HB-P8-APPKIT-3a %s %s\n' "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}
release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

echo "=== [host] Compiling & running macOS reference probe ==="
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$OUT_BASE/host-probe"
"$OUT_BASE/host-probe" > "$HOST_REF" 2>&1
if ! grep -q "PROBE_DONE FAILS=0" "$HOST_REF"; then
    echo "FAIL [host] reference probe failed:" >&2
    cat "$HOST_REF" >&2
    exit 1
fi
_host_checks=$(grep -c '^CHECK' "$HOST_REF")
_host_asserts=$(grep -c '^ASSERT' "$HOST_REF")
echo "OK [host] reference probe PASS: $_host_checks CHECK* lines, $_host_asserts ASSERT lines"

build_and_audit_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _ep=""
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"; _ep="$ROOT/out/amd64-bringup/bin"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2 -Wno-incompatible-sysroot"
    fi

    if [ "${SKIP_BUILD:-0}" != "1" ]; then
        _wd="$_obj/tools"; mkdir -p "$_wd"
        for tool in clang clang++; do
            if [ -n "$CCACHE_BIN" ]; then
                printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexport CCACHE_DIR="%s/ccache"\nexec "%s" "%s/usr/bin/%s" --target=%s "$@"\n' \
                    "$BUILD" "$CCACHE_BIN" "$TC" "$tool" "$_tr" > "$_wd/$tool-$_arch"
            else
                printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/%s" --target=%s "$@"\n' \
                    "$TC" "$tool" "$_tr" > "$_wd/$tool-$_arch"
            fi
            chmod +x "$_wd/$tool-$_arch"
        done

        echo "=== [$_arch] Building Frameworks/AppKit ==="
        (
            [ -n "$_ep" ] && [ -d "$_ep" ] && export PATH="$_ep:$PATH"
            export CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch"
            export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
            export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
            export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ CFLAGS="-Wno-incompatible-sysroot"
            unset MACOSX_DEPLOYMENT_TARGET
            if [ "$_arch" = "arm64" ]; then
                VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
                set --; export SUBDIR=""
                for v in $VARS; do val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && set -- "$@" "$v=$val"; done
                unset SUBDIR
                set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" MAKEOBJDIRPREFIX="$_obj" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
                bmake -C "$ROOT/Frameworks/AppKit" "$@" -j4 all > "$OUT_BASE/build-$_arch.log" 2>&1
            else
                bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                    MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                    -j4 TOP_SUBDIR="Frameworks/AppKit" all > "$OUT_BASE/build-$_arch.log" 2>&1
            fi
        ) || { echo "FAIL [$_arch] AppKit build failed:" >&2; tail -n 60 "$OUT_BASE/build-$_arch.log" >&2; exit 1; }
    fi

    echo "=== [$_arch] Binary hygiene audit (verify-bin.sh) ==="
    _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_ak"

    echo "=== [$_arch] Cross-compiling EdenOS probe ==="
    mkdir -p "$_sys/usr/local/bin"
    _probe_bin="$_sys/usr/local/bin/HB-P8-APPKIT-3a-nib-probe"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -fblocks \
        -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        -DEDEN_GUEST_BUILD \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -isystem "$_sys/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        "$PROBE_SRC" -framework AppKit -framework CoreAutoLayout -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -o "$_probe_bin"
    chmod 755 "$_probe_bin"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_probe_bin"
    echo "OK [$_arch] probe compiled & hygiene PASS"
}

stage_guest_cmds() {
    _root="$1"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-APPKIT-3a-GUEST: Running HB-P8-APPKIT-3a-nib-probe ==="
/usr/local/bin/HB-P8-APPKIT-3a-nib-probe
RC=$?
echo "P8-APPKIT-3a-GUEST probe_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-APPKIT-3a-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-APPKIT-3a-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-APPKIT-3a-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
        release_bootslot
    }
    trap cleanup_gate INT TERM EXIT
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    release_lock

    acquire_bootslot
    echo "=== [$_arch] Cold-booting QEMU (slot=$BOOTSLOT) ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 240 if arch == "arm64" else 480
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-APPKIT-3a-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    release_bootslot

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if grep -qE "Illegal instruction|SIGILL|SIGSEGV|Segmentation fault" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] crash/signal detected in $_out/serial.log" >&2
        tail -n 60 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi

    echo "=== [$_arch] Host-vs-Guest parity audit ==="
    python3 - "$_arch" "$HOST_REF" "$_out/serial.log" << 'PYEOF'
import re, sys

arch, host_path, guest_path = sys.argv[1], sys.argv[2], sys.argv[3]

def parse_out(path):
    ints, dbls, strs, asserts = {}, {}, {}, {}
    txt = open(path, "r", errors="replace").read().replace("\r\n", "\n").replace("\r", "")
    for line in txt.splitlines():
        s = line.strip()
        mi = re.match(r"^CHECK_INT\s+(\S+)\s+([-0-9]+)$", s)
        if mi:
            ints[mi.group(1)] = int(mi.group(2))
            continue
        md = re.match(r"^CHECK_DBL\s+(\S+)\s+([-0-9.eE]+)$", s)
        if md:
            dbls[md.group(1)] = float(md.group(2))
            continue
        ms = re.match(r"^CHECK_STR\s+(\S+)\s+(.*)$", s)
        if ms:
            strs[ms.group(1)] = ms.group(2).strip()
            continue
        ma = re.match(r"^ASSERT\s+(\S+)\s+(PASS|FAIL)\b(.*)$", s)
        if ma:
            asserts[ma.group(1)] = (ma.group(2), ma.group(3).strip())
            continue
    return ints, dbls, strs, asserts

h_ints, h_dbls, h_strs, h_asserts = parse_out(host_path)
g_ints, g_dbls, g_strs, g_asserts = parse_out(guest_path)

fails = 0
max_err = 0.0

for tag, hv in sorted(h_ints.items()):
    if tag not in g_ints:
        print(f"FAIL [{arch}] MISSING int {tag}")
        fails += 1
    elif g_ints[tag] != hv:
        print(f"DIFF [{arch}] {tag}: host={hv} guest={g_ints[tag]}")
        fails += 1

for tag, hv in sorted(h_dbls.items()):
    if tag not in g_dbls:
        print(f"FAIL [{arch}] MISSING dbl {tag}")
        fails += 1
    else:
        err = abs(hv - g_dbls[tag])
        if err > max_err: max_err = err
        if err >= 1e-6:
            print(f"DIFF [{arch}] {tag}: host={hv} guest={g_dbls[tag]} err={err}")
            fails += 1

for tag, hv in sorted(h_strs.items()):
    if tag not in g_strs:
        print(f"FAIL [{arch}] MISSING str {tag}")
        fails += 1
    elif g_strs[tag] != hv:
        print(f"DIFF [{arch}] {tag}: host={hv!r} guest={g_strs[tag]!r}")
        fails += 1

for tag in sorted(h_asserts.keys()):
    if tag not in g_asserts:
        print(f"FAIL [{arch}] MISSING assert {tag}")
        fails += 1
    else:
        st, det = g_asserts[tag]
        print(f"ASSERT [{arch}] {tag}: {st} {det}")
        if st != "PASS":
            fails += 1

print(f"PARITY [{arch}] ints={len(h_ints)} dbls={len(h_dbls)} strs={len(h_strs)} asserts={len(h_asserts)} max_err={max_err:.9f} FAILS={fails}")
sys.exit(0 if fails == 0 else 1)
PYEOF

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-APPKIT-3a-NIB-GATE PASS ==="
}

acquire_lock
[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_and_audit_arch arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_and_audit_arch amd64
release_lock

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-APPKIT-3a-NIB-GATE-ALL-PASS"
