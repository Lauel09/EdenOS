#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-DEV-1-clt-sdk-gate.sh: Unified Dual-Arch CLT, Self-Hosted EdenOS.sdk,
# Denim macho-tools, and Permissive Build Tools Gate (arm64 + amd64).
#
# Host mode:
#   tools/tests/HB-P8-DEV-1-clt-sdk-gate.sh [--arch arm64|amd64|both] [--no-stage]
# Guest mode:
#   sh /usr/local/bin/HB-P8-DEV-1-clt-sdk-gate.sh --guest

set -eu

for _p in /usr/local/bin /opt/homebrew/bin; do [ -d "$_p" ] && case ":$PATH:" in *":$_p:"*) ;; *) PATH="$_p:$PATH" ;; esac; done
export PATH

run_guest_gate() {
    PASS=0
    FAILS=0
    pass() { PASS=$((PASS + 1)); echo "  [PASS] $1"; }
    fail() { FAILS=$((FAILS + 1)); echo "  [FAIL] $1"; }

    CLT="/Library/Developer/CommandLineTools"
    CBIN="$CLT/usr/bin"
    WORK="/tmp/hb-p8-dev-1-work"
    rm -rf "$WORK"
    mkdir -p "$WORK"

    echo "=== HB-P8-DEV-1 Guest Gate ($(uname -m)) ==="

    # --- Group A: Zero GPL-3.0, Permissive Build Tools, & Zero Leaks ---
    MAKE_VER=$(make --version 2>&1 || true)
    if echo "$MAKE_VER" | grep -qi "bmake" && ! echo "$MAKE_VER" | grep -qi "GNU Make"; then
        pass "make --version reports bmake ($MAKE_VER)"
    else
        fail "make --version unexpected: $MAKE_VER"
    fi

    if [ ! -e /usr/bin/gmake ] && [ ! -e "$CBIN/gmake" ]; then
        pass "zero GPL-3.0 gmake binary present"
    else
        fail "legacy gmake still present"
    fi

    NINJA_VER=$(ninja --version 2>&1 || true)
    if [ -n "$NINJA_VER" ] && echo "$NINJA_VER" | grep -qE '^[0-9]+\.[0-9]+'; then
        pass "ninja --version ($NINJA_VER)"
    else
        fail "ninja --version failed: $NINJA_VER"
    fi

    PKG_VER=$(pkg-config --version 2>&1 || true)
    if [ -n "$PKG_VER" ] && echo "$PKG_VER" | grep -qE '^[0-9]+\.[0-9]+'; then
        pass "pkg-config --version ($PKG_VER)"
    else
        fail "pkg-config --version failed: $PKG_VER"
    fi

    XCB_VER=$(xcodebuild -version 2>&1 | head -n 1 || true)
    if [ -n "$XCB_VER" ] && echo "$XCB_VER" | grep -qiE 'xcbuild|xcode'; then
        pass "xcodebuild -version ($XCB_VER)"
    else
        fail "xcodebuild -version failed: $XCB_VER"
    fi

    TAPI_VER=$(tapi --version 2>&1 | head -n 1 || true)
    if echo "$TAPI_VER" | grep -qi "TAPI"; then
        pass "tapi --version ($TAPI_VER)"
    else
        fail "tapi --version failed: $TAPI_VER"
    fi

    CLANG_VER=$(clang --version 2>&1 | head -n 1 || true)
    if echo "$CLANG_VER" | grep -q "Apple clang" && [ -f "$CBIN/clang.cfg" ] && head -c 4 "$CBIN/clang-17" | grep -qv '#!'; then
        pass "native clang + clang.cfg ($CLANG_VER)"
    else
        fail "clang wrapper or vendor issue: $CLANG_VER"
    fi

    # Check zero shell tool-proxy.sh shims in /usr/bin/*
    SHIM_BAD=""
    for t in xcrun clang clang++ cc c++ ld ar ranlib nm otool lipo install_name_tool strip dsymutil codesign make xcodebuild; do
        p="/usr/bin/$t"
        if [ ! -x "$p" ]; then
            SHIM_BAD="$SHIM_BAD missing:$t"
        elif head -c 2 "$p" 2>/dev/null | grep -q '^#!'; then
            SHIM_BAD="$SHIM_BAD shell:$t"
        fi
    done
    if [ -z "$SHIM_BAD" ]; then
        pass "zero tool-proxy.sh shell shims in /usr/bin/*"
    else
        fail "bad /usr/bin shims:$SHIM_BAD"
    fi

    # Check zero leaked /usr/local/lib, /opt/homebrew, /Users/ deps via guest otool -L
    LEAK_BAD=""
    for b in "$CBIN"/* /usr/bin/xcrun /usr/bin/xcode-select; do
        [ -f "$b" ] && [ ! -L "$b" ] || continue
        case "$b" in *.cfg) continue ;; esac
        if otool -L "$b" 2>/dev/null | grep -qE '(/opt/homebrew|/usr/local/lib|/Users/)'; then
            LEAK_BAD="$LEAK_BAD $(basename "$b")"
        fi
    done
    if [ -z "$LEAK_BAD" ]; then
        pass "zero /usr/local/lib, /opt/homebrew, or /Users/ otool -L leaks"
    else
        fail "leaked deps in:$LEAK_BAD"
    fi

    # --- Group B: SDK & xcrun Parity ---
    XCR_VER=$(xcrun --version 2>&1 || true)
    if echo "$XCR_VER" | grep -q "xcrun version 70\."; then
        pass "xcrun --version ($XCR_VER)"
    else
        fail "xcrun --version expected 70, got: $XCR_VER"
    fi

    SDK_PATH=$(xcrun --show-sdk-path 2>&1 || true)
    SDK_VER=$(xcrun --show-sdk-version 2>&1 || true)
    SDK_BLD=$(xcrun --show-sdk-build-version 2>&1 || true)
    SDK_PVER=$(xcrun --show-sdk-platform-version 2>&1 || true)
    if [ -d "$SDK_PATH" ] && [ -n "$SDK_VER" ] && [ -n "$SDK_BLD" ] && [ -n "$SDK_PVER" ]; then
        pass "xcrun SDK queries (path=$SDK_PATH ver=$SDK_VER build=$SDK_BLD plat=$SDK_PVER)"
    else
        fail "xcrun SDK queries failed (path=$SDK_PATH ver=$SDK_VER build=$SDK_BLD plat=$SDK_PVER)"
    fi

    if grep -q '"CODE_SIGNING_REQUIRED": "NO"' "$SDK_PATH/SDKSettings.json" \
       && grep -q '"ENTITLEMENTS_REQUIRED": "NO"' "$SDK_PATH/SDKSettings.json"; then
        pass "SDKSettings.json enforces FREEDOM policy (CODE_SIGNING_REQUIRED=NO, ENTITLEMENTS_REQUIRED=NO)"
    else
        fail "SDKSettings.json FREEDOM policy check failed"
    fi

    if [ -L "$CLT/SDKs/MacOSX26.sdk" ] && [ -L "$CLT/SDKs/MacOSX26.3.sdk" ] \
       && [ -f "$CLT/SDKs/MacOSX26.sdk/usr/include/module.modulemap" ] \
       && [ -f "$CLT/SDKs/MacOSX26.sdk/usr/include/Darwin.modulemap" ]; then
        pass "MacOSX26.sdk + MacOSX26.3.sdk symlinks & Darwin.modulemap present"
    else
        fail "versioned SDK symlinks or Darwin.modulemap missing"
    fi

    # --- Group C: End-to-End Native Compilation, Mach-O Toolchain, & Execution ---
    cat > "$WORK/hello.c" << 'EOF'
#include <stdio.h>
int main(void) { puts("EDEN_C_OK"); return 0; }
EOF
    cat > "$WORK/hello.cpp" << 'EOF'
#include <iostream>
#include <vector>
int main() { std::vector<int> v{10, 20, 30}; std::cout << "EDEN_CPP_OK:" << v.size() << "\n"; return 0; }
EOF
    cat > "$WORK/hello_mod.m" << 'EOF'
@import Darwin;
@import Foundation;
int main(void) {
    @autoreleasepool {
        NSString *s = @"EDEN_OBJC_MODULES_OK";
        printf("%s\n", [s UTF8String]);
    }
    return 0;
}
EOF
    cat > "$WORK/ent.plist" << 'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>com.apple.security.get-task-allow</key><true/></dict></plist>
EOF

    if clang -g "$WORK/hello.c" -o "$WORK/hello_c" && [ "$("$WORK/hello_c")" = "EDEN_C_OK" ]; then
        pass "C compile (native clang.cfg) & execute"
    else
        fail "C compile or execute failed"
    fi

    if clang++ -std=c++17 "$WORK/hello.cpp" -o "$WORK/hello_cpp" && [ "$("$WORK/hello_cpp")" = "EDEN_CPP_OK:3" ]; then
        pass "C++17 compile & execute"
    else
        fail "C++17 compile or execute failed"
    fi

    if clang -fmodules -fobjc-arc -fmodules-cache-path="$WORK/mcache" "$WORK/hello_mod.m" -framework Foundation -o "$WORK/hello_mod" \
       && [ "$("$WORK/hello_mod")" = "EDEN_OBJC_MODULES_OK" ]; then
        pass "ObjC -fmodules (@import Darwin; @import Foundation;) compile & execute"
    else
        fail "ObjC -fmodules compile or execute failed"
    fi

    # Universal fat binary (-arch arm64 -arch x86_64 via clang + lipo)
    if clang -arch arm64 -arch x86_64 "$WORK/hello.c" -o "$WORK/hello_fat" \
       && lipo -archs "$WORK/hello_fat" | grep -q "arm64" \
       && lipo -archs "$WORK/hello_fat" | grep -q "x86_64" \
       && [ "$("$WORK/hello_fat")" = "EDEN_C_OK" ]; then
        pass "universal fat binary (-arch arm64 -arch x86_64) compile, lipo -archs & execute"
    else
        fail "universal fat binary compile/lipo/execute failed"
    fi

    # dsymutil
    if dsymutil "$WORK/hello_c" -o "$WORK/hello_c.dSYM" && [ -d "$WORK/hello_c.dSYM/Contents/Resources/DWARF" ]; then
        pass "dsymutil generated .dSYM bundle"
    else
        fail "dsymutil failed"
    fi

    # ar, ranlib, nm, size, strings, strip
    if clang -c "$WORK/hello.c" -o "$WORK/hello.o" \
       && ar rcs "$WORK/libhello.a" "$WORK/hello.o" \
       && ranlib "$WORK/libhello.a" \
       && nm "$WORK/hello_c" | grep -q "_main" \
       && size "$WORK/hello_c" >/dev/null \
       && strings "$WORK/hello_c" | grep -q "EDEN_C_OK" \
       && cp "$WORK/hello_c" "$WORK/hello_stripped" \
       && strip "$WORK/hello_stripped" \
       && [ "$("$WORK/hello_stripped")" = "EDEN_C_OK" ]; then
        pass "Denim macho-tools (ar/ranlib/nm/size/strings/strip)"
    else
        fail "Denim macho-tools (ar/ranlib/nm/size/strings/strip) failed"
    fi

    # install_name_tool -add_rpath + auto-resign + codesign --verify + execute
    if clang -Wl,-headerpad_max_install_names "$WORK/hello.c" -o "$WORK/hello_rpath" \
       && codesign --force --sign - "$WORK/hello_rpath" \
       && install_name_tool -add_rpath /opt/eden/lib "$WORK/hello_rpath" \
       && otool -l "$WORK/hello_rpath" | grep -q "/opt/eden/lib" \
       && codesign --verify "$WORK/hello_rpath" \
       && [ "$("$WORK/hello_rpath")" = "EDEN_C_OK" ]; then
        pass "install_name_tool -add_rpath + auto-resign + codesign --verify + execute"
    else
        fail "install_name_tool -add_rpath or auto-resign failed"
    fi

    # codesign fat + --entitlements + -o runtime + --verify + otool -L + execute
    if codesign --force --sign - -o runtime --entitlements "$WORK/ent.plist" "$WORK/hello_fat" \
       && codesign --verify "$WORK/hello_fat" \
       && codesign -dvv --entitlements :- "$WORK/hello_fat" 2>&1 | grep -q "com.apple.security.get-task-allow" \
       && otool -L "$WORK/hello_fat" | grep -q "libSystem.B.dylib" \
       && [ "$("$WORK/hello_fat")" = "EDEN_C_OK" ]; then
        pass "codesign fat + --entitlements + -o runtime + --verify + otool -L + execute"
    else
        fail "codesign fat + entitlements verification failed"
    fi

    rm -rf "$WORK"
    echo "HB-P8-DEV-1-SUMMARY PASS=$PASS FAILS=$FAILS"
    [ "$FAILS" -eq 0 ]
}

MODE="host"
ARCH_MODE="both"
DO_STAGE=1

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        MODE="guest"
    fi
done

if [ "$MODE" = "guest" ]; then
    run_guest_gate
    exit $?
fi

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*) ARCH_MODE="${1#--arch=}" ;;
        --no-stage) DO_STAGE=0 ;;
        --guest) run_guest_gate; exit $? ;;
        -h|--help) echo "Usage: $0 [--arch arm64|amd64|both] [--no-stage] [--guest]"; exit 0 ;;
        *) echo "FAIL: unknown argument: $1" >&2; exit 2 ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
OUT_ROOT="${P8_DEV1_GATE_OUT:-$PARENT/out/hb-p8-dev-1-gate}"
mkdir -p "$OUT_ROOT"

acquire_lock() {
    local i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1))
        [ "$i" -le 120 ] || { echo "FAIL: timeout waiting for buildlock $LOCK" >&2; exit 1; }
        sleep 1
    done
}
release_lock() { rmdir "$LOCK" 2>/dev/null || true; }

run_qemu_gate() {
    local arch="$1" esp="$2" hfs="$3" outdir="$4" timeout_s="$5"
    local serial_log="$outdir/serial.log"
    local clean_log="$outdir/serial.clean.log"
    local qerr_log="$outdir/qemu.stderr"

    python3 - "$arch" "$esp" "$hfs" "$serial_log" "$clean_log" "$qerr_log" "$timeout_s" <<'PY'
import os, re, select, shutil, subprocess, sys, time

arch, esp, hfs, serial_path, clean_path, qerr_path, timeout_s = sys.argv[1:8]
timeout = float(timeout_s)

def resolve_qemu_and_edk2(arch):
    qname = "qemu-system-aarch64" if arch == "arm64" else "qemu-system-x86_64"
    fname = "edk2-aarch64-code.fd" if arch == "arm64" else "edk2-x86_64-code.fd"
    qbin = os.environ.get("EDEN_QEMU_BIN") or shutil.which(qname)
    if not qbin or not os.access(qbin, os.X_OK):
        raise SystemExit(f"FAIL [{arch}]: {qname} not found (set EDEN_QEMU_BIN or add to PATH)")
    fw_env = os.environ.get("EDEN_EDK2_FD") or (
        os.environ.get("LADDER_FW") if arch == "arm64" else os.environ.get("OVMF_CODE")
    )
    candidates = [fw_env] if fw_env else []
    qprefix = os.path.dirname(os.path.dirname(os.path.realpath(qbin)))
    candidates.extend([
        os.path.join(qprefix, "share", "qemu", fname),
        f"/usr/local/share/qemu/{fname}",
        f"/usr/share/qemu/{fname}",
        f"/usr/share/edk2/aarch64/{fname}" if arch == "arm64" else f"/usr/share/edk2/ovmf/{fname}",
    ])
    fw = next((c for c in candidates if c and os.path.isfile(c)), None)
    if not fw:
        raise SystemExit(f"FAIL [{arch}]: {fname} not found (set EDEN_EDK2_FD)")
    return qbin, fw

qbin, edk2_fd = resolve_qemu_and_edk2(arch)

if arch == "arm64":
    cmd = [
        qbin,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", edk2_fd,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qbin,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-smp", "2", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fd}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-P8-DEV-1-clt-sdk-gate.sh --guest",
    "echo P8_DEV1_GATE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
start = time.monotonic()
done = False
end_re = re.compile(r"P8_DEV1_GATE_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[-200:] or "~ #" in text[-200:] or "~#" in text[-200:]):
                sent_cmds = True
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

for line in clean.splitlines():
    if any(k in line for k in ("=== HB-P8-DEV-1", "[PASS]", "[FAIL]", "HB-P8-DEV-1-SUMMARY", "P8_DEV1_GATE_END_RC=", "panic(", "Segmentation fault", "Bus error", "Abort trap", "dyld:")):
        print(f"  [{arch}] {line}")

passed = ("FAILS=0" in clean) and ("P8_DEV1_GATE_END_RC=0" in clean)
crashed = any(tok in clean for tok in ["panic(", "Segmentation fault", "Bus error", "Abort trap"])
elapsed = time.monotonic() - start

if not done:
    print(f"HB-P8-DEV-1-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if crashed or not passed:
    print(f"HB-P8-DEV-1-FAIL [{arch}] reason=check_or_crash_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-P8-DEV-1-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    local arch="$1" mkimage_arch sysroot timeout_s
    if [ "$arch" = "arm64" ]; then
        mkimage_arch="arm64"
        sysroot="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-$arch}"
        timeout_s="${ARM64_GATE_TIMEOUT:-240}"
    else
        mkimage_arch="x86_64"
        sysroot="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-$arch}"
        timeout_s="${AMD64_GATE_TIMEOUT:-600}"
    fi
    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        sysroot="$EDEN_SYSROOT"
    fi

    local outdir="$OUT_ROOT/$arch"
    mkdir -p "$outdir"

    if [ "$DO_STAGE" = "1" ]; then
        echo "==> [HB-P8-DEV-1][$arch] Staging guest gate script into $sysroot"
        if [ "$arch" = "arm64" ]; then
            acquire_lock
            trap release_lock EXIT
        fi
        mkdir -p "$sysroot/usr/local/bin"
        cp -f "$ROOT/tools/tests/HB-P8-DEV-1-clt-sdk-gate.sh" "$sysroot/usr/local/bin/HB-P8-DEV-1-clt-sdk-gate.sh"
        chmod 755 "$sysroot/usr/local/bin/HB-P8-DEV-1-clt-sdk-gate.sh"
        if [ "$arch" = "arm64" ]; then
            release_lock
            trap - EXIT
        fi
    fi

    echo "==> [HB-P8-DEV-1][$arch] Building cold boot image from $sysroot"
    if [ "$arch" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" --boot-args "serial=3" \
            -o "$outdir/gate.img" --verify > "$outdir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" \
            -o "$outdir/gate.img" > "$outdir/mkimage.log" 2>&1
    fi

    echo "==> [HB-P8-DEV-1][$arch] Booting cold QEMU ($arch)"
    run_qemu_gate "$arch" "$outdir/gate.esp.img" "$outdir/gate.hfs.img" "$outdir" "$timeout_s"
}

case "$ARCH_MODE" in
    arm64) run_arch arm64 ;;
    amd64) run_arch amd64 ;;
    both)
        run_arch arm64
        run_arch amd64
        echo "HB-P8-DEV-1-ALL-PASS arches=arm64,amd64"
        ;;
esac
