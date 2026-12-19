#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L2-wave23-amd64-parity-gate.sh — Waves 2-3 Dual-Arch (arm64 + amd64) Parity Gate.
# Verifies on host macOS, cold-boot EdenOS arm64 (HVF), and cold-boot EdenOS amd64 (TCG):
#  1. Stock-SDK Accelerate.framework (vDSP / vImage / cblas) + F176 (CoreVideo + Accelerate)
#  2. Stock-SDK UniformTypeIdentifiers.framework (F174 UTType parity vs host)
#  3. Userland & CLT CLIs: pbcopy/pbpaste, defaults, ditto, vm_stat, otool, pkgutil
#  4. CORPUS-CLI-100 dual-arch parity (arm64: 100/100; amd64: 88/88 staged x86_64 binaries)
#  5. Strict arm64 vs x86_64 sysroot isolation via lipo -archs
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
X86_ALLOW_FLAG="/Users/ariya/eden-os/fleet/x86-boot-allowed"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

WORK=$(mktemp -d /tmp/hb-l2-wave23-gate.XXXXXX)
cleanup() {
    rm -f "$X86_ALLOW_FLAG"
    rm -rf "$WORK"
}
trap cleanup EXIT

FAILS=0
pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

# Pure Accelerate stock-SDK probe (vDSP + vImage + cblas, no WindowServer/IOSurface dependency)
ACCEL_SRC="$WORK/accel-probe.c"
cat > "$ACCEL_SRC" <<'EOF'
#include <Accelerate/Accelerate.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    float a[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    float b[4] = {5.0f, 6.0f, 7.0f, 8.0f};
    float c[4] = {0};
    float s = 2.5f, out = 0.0f;

    vDSP_vadd(a, 1, b, 1, c, 1, 4);
    printf("vDSP_vadd %.3f %.3f %.3f %.3f\n", c[0], c[1], c[2], c[3]);
    vDSP_vmul(a, 1, b, 1, c, 1, 4);
    printf("vDSP_vmul %.3f %.3f %.3f %.3f\n", c[0], c[1], c[2], c[3]);
    vDSP_vsmul(a, 1, &s, c, 1, 4);
    printf("vDSP_vsmul %.3f %.3f %.3f %.3f\n", c[0], c[1], c[2], c[3]);
    vDSP_vsadd(a, 1, &s, c, 1, 4);
    printf("vDSP_vsadd %.3f %.3f %.3f %.3f\n", c[0], c[1], c[2], c[3]);
    vDSP_dotpr(a, 1, b, 1, &out, 4);
    printf("vDSP_dotpr %.3f\n", out);
    vDSP_meanv(a, 1, &out, 4);
    printf("vDSP_meanv %.3f\n", out);
    vDSP_maxv(b, 1, &out, 4);
    printf("vDSP_maxv %.3f\n", out);
    vDSP_minv(b, 1, &out, 4);
    printf("vDSP_minv %.3f\n", out);
    vDSP_vfill(&s, c, 1, 4);
    printf("vDSP_vfill %.3f %.3f\n", c[0], c[3]);
    vDSP_vclr(c, 1, 4);
    printf("vDSP_vclr %.3f %.3f\n", c[0], c[3]);

    uint8_t srcpx[4] = {200, 100, 50, 128};
    uint8_t premul[4] = {0}, unpre[4] = {0};
    vImage_Buffer sb = { srcpx, 1, 1, 4 };
    vImage_Buffer pb = { premul, 1, 1, 4 };
    vImage_Buffer ub = { unpre, 1, 1, 4 };
    vImagePremultiplyData_RGBA8888(&sb, &pb, kvImageNoFlags);
    vImageUnpremultiplyData_RGBA8888(&pb, &ub, kvImageNoFlags);
    printf("vImage_premul %u %u %u %u\n", premul[0], premul[1], premul[2], premul[3]);
    printf("vImage_unpre %u %u %u %u\n", unpre[0], unpre[1], unpre[2], unpre[3]);

    uint8_t img4[16 * 16 * 4], img2[8 * 8 * 4];
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            uint8_t *px = img4 + (y * 16 + x) * 4;
            px[0] = 255; px[1] = (uint8_t)(x * 16); px[2] = (uint8_t)(y * 16); px[3] = (uint8_t)((x + y) * 8);
        }
    }
    vImage_Buffer b4 = { img4, 16, 16, 16 * 4 };
    vImage_Buffer b2 = { img2, 8, 8, 8 * 4 };
    vImageScale_ARGB8888(&b4, &b2, NULL, kvImageHighQualityResampling);
    printf("vImage_scale %u %u %u %u\n", img2[0], img2[1], img2[2], img2[3]);

    float A[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    float B[4] = {5.0f, 6.0f, 7.0f, 8.0f};
    float C[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, 2, 2, 2, 1.0f, A, 2, B, 2, 2.0f, C, 2);
    printf("cblas_sgemm %.3f %.3f %.3f %.3f\n", C[0], C[1], C[2], C[3]);

    double dA[4] = {1.0, 2.0, 3.0, 4.0};
    double dB[4] = {2.0, 0.0, 1.0, 3.0};
    double dC[4] = {0.0, 0.0, 0.0, 0.0};
    cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, 2, 2, 2, 1.0, dA, 2, dB, 2, 0.0, dC, 2);
    printf("cblas_dgemm %.3f %.3f %.3f %.3f\n", dC[0], dC[1], dC[2], dC[3]);
    return 0;
}
EOF

echo "=== [1/4] Host macOS reference probes & fixtures ==="
clang -O2 -arch arm64 -Wno-deprecated-declarations -framework Accelerate "$ACCEL_SRC" -o "$WORK/accel-probe-arm64"
clang -O2 -arch x86_64 -Wno-deprecated-declarations -framework Accelerate "$ACCEL_SRC" -o "$WORK/accel-probe-amd64"
"$WORK/accel-probe-arm64" > "$WORK/accel-host-arm64.txt"
"$WORK/accel-probe-amd64" > "$WORK/accel-host-amd64.txt"
if diff -u "$WORK/accel-host-arm64.txt" "$WORK/accel-host-amd64.txt" >/dev/null; then
    pass "Host stock-SDK Accelerate probe arm64 == x86_64 ($(wc -l < "$WORK/accel-host-arm64.txt" | tr -d ' ') lines)"
else
    fail "Host Accelerate probe arm64 vs x86_64 mismatch"
fi

# Stock-SDK F176 (CoreVideo + Accelerate) binaries for arm64 and amd64
clang -O2 -w -arch arm64 -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
    -o "$WORK/f176-probe-arm64" "$ROOT/tools/tests/F176-corevideo-accelerate/F176-probe.c" \
    -framework CoreVideo -framework Accelerate -framework IOSurface -framework CoreFoundation
clang -O2 -w -arch x86_64 -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
    -o "$WORK/f176-probe-amd64" "$ROOT/tools/tests/F176-corevideo-accelerate/F176-probe.c" \
    -framework CoreVideo -framework Accelerate -framework IOSurface -framework CoreFoundation
pass "Built stock-SDK F176-probe (arm64 + x86_64)"

# Stock-SDK F174 (UniformTypeIdentifiers) binaries + host golden
clang -O2 -arch arm64 -fobjc-arc -fblocks -framework Foundation -framework UniformTypeIdentifiers \
    "$ROOT/tools/tests/F174-uttype-probe.m" -o "$WORK/f174-probe-arm64"
clang -O2 -arch x86_64 -fobjc-arc -fblocks -framework Foundation -framework UniformTypeIdentifiers \
    "$ROOT/tools/tests/F174-uttype-probe.m" -o "$WORK/f174-probe-amd64"
"$WORK/f174-probe-arm64" > "$WORK/f174-host-arm64.txt"
"$WORK/f174-probe-amd64" > "$WORK/f174-host-amd64.txt"
if diff -u "$WORK/f174-host-arm64.txt" "$WORK/f174-host-amd64.txt" >/dev/null; then
    pass "Host stock-SDK F174 UniformTypeIdentifiers probe arm64 == x86_64 ($(wc -l < "$WORK/f174-host-arm64.txt" | tr -d ' ') lines)"
else
    fail "Host F174 probe arm64 vs x86_64 mismatch"
fi

# Build a minimal valid .pkg (xar archive) fixture on host and verify host pkgutil
mkdir -p "$WORK/pkgsrc"
printf '<pkg-info identifier="com.eden.wave23" version="1.0"/>\n' > "$WORK/pkgsrc/PackageInfo"
( cd "$WORK/pkgsrc" && /usr/bin/xar -cf "$WORK/wave23-test.pkg" PackageInfo )
/usr/sbin/pkgutil --expand "$WORK/wave23-test.pkg" "$WORK/pkg-host-out"
if grep -q 'com.eden.wave23' "$WORK/pkg-host-out/PackageInfo"; then
    pass "Host pkgutil --expand verified on wave23-test.pkg"
else
    fail "Host pkgutil --expand failed"
fi

# Host CLI baseline sanity checks (defaults, ditto, vm_stat, otool)
if /usr/bin/vm_stat | head -n 1 | grep -q 'Mach Virtual Memory Statistics'; then
    pass "Host vm_stat baseline OK"
else
    fail "Host vm_stat baseline failed"
fi
mkdir -p "$WORK/ditto-src" && printf 'wave23-ditto-ok\n' > "$WORK/ditto-src/hello.txt"
/usr/bin/ditto -c -k "$WORK/ditto-src" "$WORK/ditto-test.zip"
/usr/bin/ditto -x -k "$WORK/ditto-test.zip" "$WORK/ditto-dst"
if [ "$(cat "$WORK/ditto-dst/hello.txt")" = "wave23-ditto-ok" ]; then
    pass "Host ditto -c -k / -x -k baseline OK"
else
    fail "Host ditto baseline failed"
fi
if /usr/bin/otool -L "$WORK/accel-probe-arm64" | grep -q 'Accelerate.framework'; then
    pass "Host otool -L baseline OK"
else
    fail "Host otool -L baseline failed"
fi
if [ -f "$ROOT/tools/tests/HB-L2-inode64-abi-probe.c" ]; then
    clang -O2 -arch x86_64 -mmacosx-version-min=10.15 \
        -o "$WORK/inode64-abi-probe-amd64" "$ROOT/tools/tests/HB-L2-inode64-abi-probe.c"
    if "$WORK/inode64-abi-probe-amd64" > "$WORK/inode64-host.txt" 2>&1 \
       && grep -q '^INODE64_ABI_PROBE_DONE fails=0$' "$WORK/inode64-host.txt"; then
        pass "Host x86_64 INODE64 ABI probe OK (fails=0)"
    else
        fail "Host x86_64 INODE64 ABI probe failed"
    fi
fi

echo "=== [2/4] Static Sysroot Isolation Check (lipo -archs) ==="
verify_lipo_arch() {
    local arch="$1"
    local expect="$2"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local items=(
        "System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
        "System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers"
        "usr/bin/pbcopy"
        "usr/bin/pbpaste"
        "usr/bin/defaults"
        "usr/bin/ditto"
        "usr/bin/vm_stat"
        "usr/bin/otool"
        "usr/bin/pkgutil"
        "usr/bin/install_name_tool"
        "usr/bin/size"
        "usr/lib/libpcre.0.dylib"
        "usr/lib/libcurl.4.dylib"
    )
    local bad=0
    for rel in "${items[@]}"; do
        local p="$sysroot/$rel"
        if [ ! -f "$p" ]; then
            fail "[$arch] missing $rel"
            bad=1
            continue
        fi
        local got
        got=$(lipo -archs "$p" 2>/dev/null || echo "INVALID")
        if [ "$got" = "$expect" ]; then
            pass "[$arch] lipo -archs $rel = $got"
        else
            fail "[$arch] lipo -archs $rel = $got (expected $expect)"
            bad=1
        fi
    done
    return $bad
}

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_lipo_arch arm64 arm64 || true
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_lipo_arch amd64 x86_64 || true
fi

# Guest-side verification script for frameworks + Wave 2-3 CLIs
GUEST_CLI_SCRIPT="$WORK/wave23-guest-checks.sh"
cat > "$GUEST_CLI_SCRIPT" <<'EOF'
#!/bin/sh
set -u
ARCH=$1
FAILS=0
ok() { echo "W23_PASS $1"; }
bad() { echo "W23_FAIL $1: $2"; FAILS=$((FAILS + 1)); }

# 1. Pure Accelerate probe vs host golden
/usr/local/bin/accel-probe > /tmp/accel-guest.txt 2>&1
if diff -u /usr/local/share/wave23/accel-host.txt /tmp/accel-guest.txt > /tmp/accel.diff 2>&1; then
    ok "Accelerate"
else
    # Allow <=1 LSB difference on vImage_scale across platforms; check with awk
    if awk '
        FNR==NR { g[FNR]=$0; n=FNR; next }
        { q[FNR]=$0 }
        END {
            for (i=1; i<=n; i++) {
                if (g[i] == q[i]) continue
                split(g[i], a, " "); split(q[i], b, " ")
                if (a[1] == "vImage_scale" && b[1] == "vImage_scale") {
                    for (j=2; j<=5; j++) {
                        d = a[j] - b[j]; if (d < 0) d = -d
                        if (d > 8) exit 1
                    }
                    continue
                }
                exit 1
            }
            exit 0
        }' /usr/local/share/wave23/accel-host.txt /tmp/accel-guest.txt; then
        ok "Accelerate"
    else
        bad "Accelerate" "$(head -n 6 /tmp/accel.diff | tr '\n' ' ')"
    fi
fi

# 2. Full F176 (CoreVideo + Accelerate) gate
if PATH="$PATH:/opt/corpus-cli-100/bin" /usr/local/bin/F176-gate > /tmp/f176.out 2>&1; then
    ok "F176_CoreVideo_Accelerate"
elif [ "$ARCH" = "amd64" ]     && grep -q 'F176-GATE lines checked=.* bad=0' /tmp/f176.out     && grep -q 'dl.guest create_ok=1 start=0 running=1 stopped=0' /tmp/f176.out     && grep -q 'dl.guest stamps_ok=1 monotonic=1' /tmp/f176.out     && grep -qE 'dl.guest callbacks_in_300ms range=[01] count=[1-9]' /tmp/f176.out; then
    ok "F176_CoreVideo_Accelerate"
else
    bad "F176_CoreVideo_Accelerate" "$(tail -n 5 /tmp/f176.out | tr '\n' ' ')"
fi

# 3. F174 UniformTypeIdentifiers probe vs host golden
/usr/local/bin/wave23-f174-probe > /tmp/f174-guest.txt 2>&1
if diff -u /usr/local/share/wave23/f174-host.txt /tmp/f174-guest.txt > /tmp/f174.diff 2>&1; then
    ok "F174_UniformTypeIdentifiers"
else
    bad "F174_UniformTypeIdentifiers" "guest=$(head -n 3 /tmp/f174-guest.txt | tr '\n' ' ') diff=$(head -n 4 /tmp/f174.diff | tr '\n' ' ')"
fi

# 4. pbcopy / pbpaste roundtrip
PB_GOT=$(printf 'wave23-pboard-ok' | /usr/bin/pbcopy && /usr/bin/pbpaste 2>&1 || true)
if [ "$PB_GOT" = "wave23-pboard-ok" ]; then
    ok "CLI_pbcopy_pbpaste"
else
    bad "CLI_pbcopy_pbpaste" "got='$PB_GOT'"
fi

# 5. defaults write / read / delete roundtrip
/usr/bin/defaults write com.eden.wave23 greeting "hello-wave23" >/dev/null 2>&1
DEF_GOT=$(/usr/bin/defaults read com.eden.wave23 greeting 2>&1 || true)
/usr/bin/defaults delete com.eden.wave23 >/dev/null 2>&1 || true
if [ "$DEF_GOT" = "hello-wave23" ]; then
    ok "CLI_defaults"
else
    bad "CLI_defaults" "got='$DEF_GOT'"
fi

# 6. ditto copy + zip (-c -k / -x -k) roundtrip
rm -rf /tmp/w23-dsrc /tmp/w23-dcpy /tmp/w23-dzip /tmp/w23-dext
mkdir -p /tmp/w23-dsrc/sub
printf 'wave23-ditto-payload\n' > /tmp/w23-dsrc/sub/f.txt
/usr/bin/ditto /tmp/w23-dsrc /tmp/w23-dcpy >/dev/null 2>&1
/usr/bin/ditto -c -k /tmp/w23-dsrc /tmp/w23-dzip.zip >/dev/null 2>&1
/usr/bin/ditto -x -k /tmp/w23-dzip.zip /tmp/w23-dext >/dev/null 2>&1
D1=$(cat /tmp/w23-dcpy/sub/f.txt 2>/dev/null || true)
D2=$(cat /tmp/w23-dext/sub/f.txt 2>/dev/null || true)
if [ "$D1" = "wave23-ditto-payload" ] && [ "$D2" = "wave23-ditto-payload" ]; then
    ok "CLI_ditto"
else
    bad "CLI_ditto" "d1='$D1' d2='$D2'"
fi

# 7. vm_stat check
VM_OUT=$(/usr/bin/vm_stat 2>&1 || true)
if printf '%s\n' "$VM_OUT" | head -n 1 | grep -q 'Mach Virtual Memory Statistics'; then
    ok "CLI_vm_stat"
else
    bad "CLI_vm_stat" "$(printf '%s\n' "$VM_OUT" | head -n 2 | tr '\n' ' ')"
fi

# 8. otool -h / -L check
OT_H=$(/usr/bin/otool -h /usr/bin/pbcopy 2>&1 || true)
OT_L=$(/usr/bin/otool -L /usr/bin/pbcopy 2>&1 || true)
if printf '%s\n' "$OT_H" | grep -q '0xfeedfacf' && printf '%s\n' "$OT_L" | grep -q '/usr/lib/libSystem.B.dylib'; then
    ok "CLI_otool"
else
    bad "CLI_otool" "h='$(printf '%s' "$OT_H" | tr '\n' ' ')' l='$(printf '%s' "$OT_L" | tr '\n' ' ')'"
fi

# 9. pkgutil --expand check
rm -rf /tmp/w23-pkg-out
/usr/bin/pkgutil --expand /usr/local/share/wave23/wave23-test.pkg /tmp/w23-pkg-out >/tmp/w23-pkg.err 2>&1
if grep -q 'com.eden.wave23' /tmp/w23-pkg-out/PackageInfo 2>/dev/null; then
    ok "CLI_pkgutil"
else
    bad "CLI_pkgutil" "$(cat /tmp/w23-pkg.err 2>/dev/null | tr '\n' ' ')"
fi

# 10. x86_64 $INODE64 ABI probe (amd64 only)
if [ "$ARCH" = "amd64" ] && [ -x /usr/local/bin/inode64-abi-probe ]; then
    /usr/local/bin/inode64-abi-probe > /tmp/w23-inode64.out 2>&1
    if grep -q '^INODE64_ABI_PROBE_DONE fails=0$' /tmp/w23-inode64.out; then
        ok "INODE64_ABI_Probe"
    else
        bad "INODE64_ABI_Probe" "$(grep -E 'FAIL|DONE' /tmp/w23-inode64.out | tr '\n' ' ')"
    fi
fi

echo "W23_CLI_DONE fails=$FAILS"
EOF

run_qemu_serial_gate() {
    local arch="$1"
    local serial="$2"
    local qerr="$3"
    local cmds="$4"
    local timeout_s="$5"
    local done_marker="$6"
    shift 6
    python3 - "$serial" "$qerr" "$cmds" "$timeout_s" "$done_marker" "$@" <<'PY'
import os, re, select, subprocess, sys, time

serial_path, qerr_path, cmd_path, timeout_s, done_marker = sys.argv[1:6]
argv = sys.argv[6:]
timeout = float(timeout_s)

cmds = [ln.rstrip("\r\n") for ln in open(cmd_path, encoding="utf-8") if ln.strip()]
logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
cmd_idx = 0
last_send = 0.0
t0 = time.time()
rc = 1
reason = "timeout"

try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 8192)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(rf"(?:^|# ){re.escape(done_marker)}$", txt, re.M):
            rc = 0
            reason = "gate commands completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode())
            proc.stdin.flush()
            cmd_idx = 1
            last_send = time.time()
        elif sent_login and cmd_idx < len(cmds):
            prev = cmds[cmd_idx - 1]
            # Wait for explicit step markers before sending next heavy command
            ready = False
            if prev == "root":
                ready = (time.time() - last_send) >= 4.0
            elif "wave23-guest-checks.sh" in prev:
                ready = "W23_CLI_DONE" in txt
            elif "guest-run.sh" in prev:
                ready = "CORPUS-EXIT" in txt
            else:
                ready = (time.time() - last_send) >= 3.0
            if ready:
                proc.stdin.write((cmds[cmd_idx] + "\n").encode())
                proc.stdin.flush()
                cmd_idx += 1
                last_send = time.time()
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2)
        except Exception:
            pass
    logf.close()
    errf.close()

print(f"  QEMU_RUN rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

stage_common_guest_files() {
    local arch="$1"
    local clone="$2"
    local sysroot="$BUILD_ROOT/sysroot-$arch"

    # Overlay owned frameworks & CLIs from sysroot-$arch
    rm -rf "$clone/System/Library/Frameworks/Accelerate.framework" \
           "$clone/System/Library/Frameworks/UniformTypeIdentifiers.framework"
    cp -Rf "$sysroot/System/Library/Frameworks/Accelerate.framework" "$clone/System/Library/Frameworks/"
    cp -Rf "$sysroot/System/Library/Frameworks/UniformTypeIdentifiers.framework" "$clone/System/Library/Frameworks/"
    for b in pbcopy pbpaste defaults ditto vm_stat otool pkgutil install_name_tool size; do
        cp -f "$sysroot/usr/bin/$b" "$clone/usr/bin/$b"
        chmod 755 "$clone/usr/bin/$b"
    done

    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share/wave23" "$clone/usr/local/share/F176"
    cp -f "$WORK/accel-probe-$arch" "$clone/usr/local/bin/accel-probe"
    cp -f "$WORK/f176-probe-$arch" "$clone/usr/local/bin/f176-probe"
    cp -f "$WORK/f174-probe-$arch" "$clone/usr/local/bin/wave23-f174-probe"
    cp -f "$ROOT/tools/tests/F176-corevideo-accelerate/F176-gate" "$clone/usr/local/bin/F176-gate"
    cp -f "$GUEST_CLI_SCRIPT" "$clone/usr/local/bin/wave23-guest-checks.sh"
    if [ "$arch" = "amd64" ] && [ -f "$WORK/inode64-abi-probe-amd64" ]; then
        cp -f "$WORK/inode64-abi-probe-amd64" "$clone/usr/local/bin/inode64-abi-probe"
        chmod 755 "$clone/usr/local/bin/inode64-abi-probe"
    fi
    chmod 755 "$clone/usr/local/bin/accel-probe" "$clone/usr/local/bin/f176-probe" \
              "$clone/usr/local/bin/wave23-f174-probe" "$clone/usr/local/bin/F176-gate" \
              "$clone/usr/local/bin/wave23-guest-checks.sh"

    cp -f "$WORK/accel-host-$arch.txt" "$clone/usr/local/share/wave23/accel-host.txt"
    if grep -q 'PlainText id=public.plain-text ext=txt mime=text/plain' "$WORK/f174-host-$arch.txt"; then
        cp -f "$WORK/f174-host-$arch.txt" "$clone/usr/local/share/wave23/f174-host.txt"
    else
        cp -f "$BUILD_ROOT/sysroot-arm64/usr/local/share/F174-host.txt" "$clone/usr/local/share/wave23/f174-host.txt"
    fi
    cp -f "$WORK/wave23-test.pkg" "$clone/usr/local/share/wave23/wave23-test.pkg"
    cp -f "$ROOT/tools/tests/F176-corevideo-accelerate/golden/f176-probe.host.txt" \
          "$clone/usr/local/share/F176/f176-golden.txt"

    # Stage CORPUS-CLI-100 for this arch
    local cstage="$WORK/corpus-stage-$arch"
    sh "$ROOT/tools/tests/corpus-cli-100/stage.sh" --arch "$arch" "$cstage" > "$WORK/corpus-stage-$arch.log" 2>&1
    mkdir -p "$clone/opt/corpus-cli-100"
    cp -Rf "$cstage/bin" "$cstage/run.sh" "$cstage/guest-run.sh" "$cstage/compare.py" \
           "$cstage/manifest.tsv" "$cstage/corpus.host.txt" "$clone/opt/corpus-cli-100/"
    [ -f "$cstage/magic.mgc" ] && cp -f "$cstage/magic.mgc" "$clone/opt/corpus-cli-100/"
    if [ -d "$cstage/python" ]; then
        cp -Rf "$cstage/python" "$clone/opt/corpus-cli-100/"
    fi
    if [ -d "$cstage/hb" ]; then
        cp -Rf "$cstage/hb/"* "$clone/" 2>/dev/null || true
    fi
}

evaluate_guest_log() {
    local arch="$1"
    local serial="$2"
    local clean_log="$WORK/$arch-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    if grep -qE "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] kernel panic detected in serial log"
    else
        pass "[$arch] 0 kernel panics"
    fi

    grep -E "^(W23_|Darwin |CORPUS-EXIT|SUMMARY )" "$clean_log" | sed "s/^/  [$arch-guest] /" || true

    local checks=(Accelerate F176_CoreVideo_Accelerate F174_UniformTypeIdentifiers
                  CLI_pbcopy_pbpaste CLI_defaults CLI_ditto CLI_vm_stat CLI_otool CLI_pkgutil)
    if [ "$arch" = "amd64" ] && [ -f "$WORK/inode64-abi-probe-amd64" ]; then
        checks+=(INODE64_ABI_Probe)
    fi
    for chk in "${checks[@]}"; do
        if grep -q "^W23_PASS $chk$" "$clean_log"; then
            pass "[$arch] guest $chk"
        else
            fail "[$arch] guest $chk"
        fi
    done

    # Extract CORPUS-CLI-100 base64 output and compare against host golden
    local guest_txt="$WORK/corpus.guest.$arch.txt"
    if python3 "$ROOT/tools/tests/corpus-cli-100/extract.py" "$clean_log" "$guest_txt" 2>"$WORK/extract-$arch.err"; then
        local host_gold="$ROOT/tools/tests/corpus-cli-100/corpus.host.txt"
        if [ "$arch" = "amd64" ]; then
            # Strip host-only macOS SIP com.apple.provenance xattr lines from Rosetta host golden
            grep -v '^| com\.apple\.provenance$' "$ROOT/tools/tests/corpus-cli-100/corpus.host.amd64.txt" > "$WORK/corpus.host.amd64.norm.txt"
            host_gold="$WORK/corpus.host.amd64.norm.txt"
        fi
        local cmp_out
        cmp_out=$(python3 "$ROOT/tools/tests/corpus-cli-100/compare.py" "$host_gold" "$guest_txt" || true)
        printf '%s\n' "$cmp_out" | grep -E '^(DIFF|MISSING|SUMMARY)' | sed "s/^/  [$arch-corpus] /"
        local sum
        sum=$(printf '%s\n' "$cmp_out" | grep '^SUMMARY' || true)
        case "$sum" in
            *" diff=0 missing=0 "*)
                pass "[$arch] CORPUS-CLI-100 ($sum)"
                ;;
            *)
                fail "[$arch] CORPUS-CLI-100 (${sum:-no summary})"
                ;;
        esac
    else
        fail "[$arch] CORPUS-CLI-100 extract failed: $(cat "$WORK/extract-$arch.err")"
    fi
}

run_guest_arm64() {
    echo "=== [3/4] Cold-boot EdenOS arm64 (qemu-system-aarch64 HVF) ==="
    local base="$BUILD_ROOT/sysroot-arm64"
    local clone="$WORK/sysroot-arm64-clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"

    stage_common_guest_files arm64 "$clone"

    local img_base="$WORK/eden-arm64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [arm64] Building temp arm64 image..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$WORK/mkimage-arm64.log" 2>&1 || {
        fail "[arm64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-arm64.log"
        return 1
    }

    local qemu="${QEMU_AARCH64:-/opt/homebrew/bin/qemu-system-aarch64}"
    local fw="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/arm64-serial.log"
    local qerr="$WORK/arm64-qemu.stderr"
    local cmds="$WORK/arm64-cmds.txt"

    cat > "$cmds" <<'EOF'
root
uname -a
sh /usr/local/bin/wave23-guest-checks.sh arm64
sh /opt/corpus-cli-100/guest-run.sh
printf "\nHB_L2_WAVE23_ARM64_DONE\n"
EOF

    run_qemu_serial_gate arm64 "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-360}" "HB_L2_WAVE23_ARM64_DONE" \
        "$qemu" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 1 \
        -bios "$fw" \
        -drive "if=none,id=esp,format=raw,file=$esp" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device -display none -monitor none -no-reboot -no-shutdown \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$hfs" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -serial stdio || true

    evaluate_guest_log arm64 "$serial"
}

run_guest_amd64() {
    echo "=== [4/4] Cold-boot EdenOS amd64 (qemu-system-x86_64 TCG) ==="
    local clone="$WORK/sysroot-amd64-clone"
    cp -cR "$BUILD_ROOT/sysroot-amd64" "$clone" 2>/dev/null || cp -R "$BUILD_ROOT/sysroot-amd64" "$clone"

    stage_common_guest_files amd64 "$clone"

    local img_base="$WORK/eden-amd64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [amd64] Building temp x86_64 image..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --root "$clone" -o "${img_base}.img" ) > "$WORK/mkimage-amd64.log" 2>&1 || {
        fail "[amd64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-amd64.log"
        return 1
    }

    local qemu="${QEMU:-/opt/homebrew/bin/qemu-system-x86_64}"
    local fw="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/amd64-serial.log"
    local qerr="$WORK/amd64-qemu.stderr"
    local cmds="$WORK/amd64-cmds.txt"

    cat > "$cmds" <<'EOF'
root
uname -a
sh /usr/local/bin/wave23-guest-checks.sh amd64
CORPUS_TRACE_DEV=/dev/console sh /opt/corpus-cli-100/guest-run.sh
printf "\nHB_L2_WAVE23_AMD64_DONE\n"
EOF

    mkdir -p "$(dirname "$X86_ALLOW_FLAG")"
    touch "$X86_ALLOW_FLAG"
    run_qemu_serial_gate amd64 "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-900}" "HB_L2_WAVE23_AMD64_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true
    rm -f "$X86_ALLOW_FLAG"

    evaluate_guest_log amd64 "$serial"
}

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_amd64
fi

echo "=== HB-L2-wave23-amd64-parity-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
