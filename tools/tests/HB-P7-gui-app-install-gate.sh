#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-gui-app-install-gate.sh — Master dual-arch (arm64 HVF + amd64 TCG) E2E
# verification gate for Phase 7 Section 7.7:
#   DiskImageMounter.app <-> Installer.app GUI installation pipeline
#
# Flows verified (Host + arm64 HVF + amd64 TCG):
#   Flow 1: Direct .dmg (with /Applications symlink + com.apple.quarantine xattr)
#           -> DiskImageMounter.app GUI -> /Applications/ -> LSRegisterURL -> Launch (host parity)
#   Flow 2: Nested .pkg inside .dmg (no top-level .app)
#           -> DiskImageMounter.app GUI -> Installer.app GUI handoff -> postinstall
#           -> /var/db/receipts/ -> LSRegisterURL -> clean unmount -> Launch (host parity)
#   Flow 3: Standalone Distribution .mpkg -> Installer.app 4-step GUI wizard
#           -> preinstall + postinstall + symlinks + perms + receipts -> Launch (host parity)
#   Flow 4: Architecture Mismatch Rejection Guard (x86_64-only on arm64, arm64-only on amd64)
#   Flow 5: Upgrade / Re-Install v1.0 -> v2.0 over existing /Applications/<App>.app (.dmg & .pkg)
#   Flow 6: Desktop Hygiene & Crash Audit (0 panics, 0 ReportCrash corpses, 0 orphan procs/mounts)
#
# Usage:
#   tools/tests/HB-P7-gui-app-install-gate.sh [--host-only] [--arch arm64|amd64|both] [--out DIR]

set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
HOST_ONLY=0
OUT="/tmp/hb-p7-gui-app-install-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --host-only) HOST_ONLY=1; shift ;;
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        -h|--help)
            echo "Usage: $0 [--host-only] [--arch arm64|amd64|both] [--out DIR]"
            exit 0
            ;;
        *) echo "Usage: $0 [--host-only] [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
HOST_SDK="${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${P7_ARM64_TIMEOUT:-300}"
AMD64_TIMEOUT="${P7_AMD64_TIMEOUT:-540}"

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-gui-app-install %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-5 6 7 8 4 1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-gui-app-install %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_staged_arch() {
    local arch_tag="$1"
    local expected_arch sysroot
    if [ "$arch_tag" = "arm64" ]; then
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
    else
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
    fi

    local ok=1
    for rel in \
        "usr/bin/dmg" \
        "usr/bin/pkgutil" \
        "System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter" \
        "System/Library/CoreServices/Installer.app/Contents/MacOS/Installer"; do
        local bin="$sysroot/$rel"
        if [ ! -x "$bin" ]; then
            echo "  FAIL  [$arch_tag] missing binary: $rel"
            ok=0; continue
        fi
        local got
        got="$(lipo -archs "$bin")"
        if [ "$got" != "$expected_arch" ]; then
            echo "  FAIL  [$arch_tag] lipo -archs $rel = $got (expected $expected_arch)"
            ok=0
        fi
        if otool -L "$bin" | grep -qE '/opt/homebrew|/usr/local'; then
            echo "  FAIL  [$arch_tag] $rel links /opt/homebrew or /usr/local"
            ok=0
        fi
    done

    if [ "$ok" -eq 1 ]; then
        echo "  PASS  [$arch_tag] STAGED_ARCH_ISOLATION"
        return 0
    else
        echo "  FAIL  [$arch_tag] STAGED_ARCH_ISOLATION"
        return 1
    fi
}

build_and_verify_host() {
    local fails=0
    echo "=========================================="
    echo "=== P7-T18 Host Fixture Build & Parity ==="
    echo "=========================================="

    /usr/bin/python3 "$ROOT/tools/tests/gui-install-e2e/build-fixtures.py" \
        --repo-root "$ROOT" --out "$OUT" --sdk "$HOST_SDK"

    # Build tiny universal quarantine xattr helper for Flow 1 FREEDOM check
    cat > "$OUT/set_quarantine.c" <<'C'
#include <stdio.h>
#include <string.h>
#include <sys/xattr.h>
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const char *val = "0081;65536000;Safari;12345678-1234-1234-1234-1234567890AB";
    int rc = setxattr(argv[1], "com.apple.quarantine", val, strlen(val), 0, 0);
    printf("SET_QUARANTINE path=%s rc=%d\n", argv[1], rc);
    return 0;
}
C
    /usr/bin/clang -arch arm64 -O2 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
        "$OUT/set_quarantine.c" -o "$OUT/set_quarantine.arm64"
    /usr/bin/clang -arch x86_64 -O2 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
        "$OUT/set_quarantine.c" -o "$OUT/set_quarantine.x86_64"
    /usr/bin/lipo -create "$OUT/set_quarantine.arm64" "$OUT/set_quarantine.x86_64" \
        -output "$OUT/fixtures/e2e-set-quarantine"
    chmod 0755 "$OUT/fixtures/e2e-set-quarantine"
    rm -f "$OUT/set_quarantine.c" "$OUT/set_quarantine.arm64" "$OUT/set_quarantine.x86_64"

    # Verify universal Mach-O slices on stock-SDK Cocoa .app fixtures
    local u_archs
    u_archs="$(lipo -archs "$OUT/host_apps/EdenDMGApp-v1.app/Contents/MacOS/EdenDMGApp")"
    if echo "$u_archs" | grep -q "arm64" && echo "$u_archs" | grep -q "x86_64"; then
        echo "  PASS  [host] Universal stock-SDK Cocoa .app ($u_archs)"
    else
        echo "  FAIL  [host] Expected universal arm64+x86_64, got: $u_archs"
        fails=$((fails + 1))
    fi

    if otool -L "$OUT/host_apps/EdenDMGApp-v1.app/Contents/MacOS/EdenDMGApp" | grep -qE '/opt/homebrew|/usr/local'; then
        echo "  FAIL  [host] Stock-SDK Cocoa .app has forbidden host dylib reference"
        fails=$((fails + 1))
    else
        echo "  PASS  [host] Clean stock-SDK Cocoa linkage"
    fi

    # Verify host parity reference file has all 6 entries
    local ok_p=1
    for key in FLOW1_V1 FLOW1_V2 FLOW2_V1 FLOW2_V2 FLOW3_APP FLOW3_CLI; do
        if ! grep -q "^${key}=E2E_" "$OUT/host-parity.txt"; then
            echo "  FAIL  [host] Missing host parity entry for $key"
            ok_p=0
        fi
    done
    if [ "$ok_p" -eq 1 ]; then
        echo "  PASS  [host] Host native execution parity captured (6/6)"
        sed 's/^/  [host] /' "$OUT/host-parity.txt"
    else
        fails=$((fails + 1))
    fi

    # Verify sysroot dmg & pkgutil can inspect every generated fixture on arm64 host
    local tmp_v="$OUT/host-verify"
    rm -rf "$tmp_v" && mkdir -p "$tmp_v"
    local tool_ok=1
    for dmg in EdenDMGApp-v1.dmg EdenDMGApp-v2.dmg EdenNestedPkg.dmg WrongArch-for-arm64.dmg WrongArch-for-amd64.dmg; do
        if ! "$SYSROOT_ARM64/usr/bin/dmg" -H "$tmp_v/${dmg}.hfs" "$OUT/fixtures/$dmg" >/dev/null 2>&1; then
            echo "  FAIL  [host] /usr/bin/dmg failed on $dmg"
            tool_ok=0
        fi
    done
    for pkg in EdenSuiteDist.mpkg EdenNestedApp-v2.pkg; do
        if ! "$SYSROOT_ARM64/usr/bin/pkgutil" --expand "$OUT/fixtures/$pkg" "$tmp_v/exp_${pkg}" >/dev/null 2>&1; then
            echo "  FAIL  [host] /usr/bin/pkgutil --expand failed on $pkg"
            tool_ok=0
        fi
    done
    rm -rf "$tmp_v"
    if [ "$tool_ok" -eq 1 ]; then
        echo "  PASS  [host] All .dmg and .pkg/.mpkg fixtures verified by sysroot dmg + pkgutil"
    else
        fails=$((fails + 1))
    fi

    return "$fails"
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmd="$3" marker="$4" timeout_s="$5"
    shift 5
    rm -f "$serial" "$qerr"
    /usr/bin/python3 -u - "$serial" "$qerr" "$cmd" "$marker" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time

ser_p, qerr_p, cmd, marker, timeout_s = sys.argv[1:6]
argv = sys.argv[6:]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")
ser_f = open(ser_p, "wb")
err_f = open(qerr_p, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c:
                ser_f.write(c); ser_f.flush(); buf.extend(c); return len(c)
        except BlockingIOError:
            pass
    return 0

def send_paced(s):
    for ch in s:
        proc.stdin.write(ch.encode("utf-8")); proc.stdin.flush(); pump(0.0); time.sleep(0.02)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data): return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t = time.time() + 2.0
            while time.time() < t: pump(0.1)
            print("  SERIAL-FAIL: kernel panic detected", flush=True); return -2
        if proc.poll() is not None:
            pump(0.0)
            if re.search(pat, bytes(buf[start:])): return len(buf)
            print(f"  SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True); return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"  SERIAL-FAIL: no login prompt (rc={pos})", flush=True); rc = 1
    else:
        time.sleep(0.5); send_paced("root\n")
        t_end = min(deadline, time.time() + 45.0); ok = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send_paced("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail): ok = True; break
        if not ok:
            send_paced("echo P7T18-SHELL-OK\n")
            if wait_for(rb"P7T18-SHELL-OK", pos) < 0:
                print("  SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"  SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
        else:
            print(f"  SERIAL-OK: saw {marker}", flush=True); time.sleep(0.8); pump(0.0)
            proc.terminate()
            try: proc.wait(timeout=5)
            except subprocess.TimeoutExpired: proc.kill(); proc.wait()
finally:
    if proc.poll() is None: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
}

stage_guest_script() {
    local clone="$1" arch_tag="$2"
    mkdir -p "$clone/var/tmp/p7-gui-e2e" "$clone/usr/local/bin"
    cp -f "$OUT/fixtures/"* "$clone/var/tmp/p7-gui-e2e/"
    cp -f "$OUT/host-parity.txt" "$clone/var/tmp/p7-gui-e2e/host-parity.txt"
    chmod 0755 "$clone/var/tmp/p7-gui-e2e/e2e-set-quarantine"

    cat > "$clone/usr/local/bin/HB-P7-gui-app-install-guest.sh" <<EOF
#!/bin/sh
set -u
MOUNTER="/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter"
INSTALLER="/System/Library/CoreServices/Installer.app/Contents/MacOS/Installer"
FIX="/var/tmp/p7-gui-e2e"
PARITY="\$FIX/host-parity.txt"

echo "=== P7-T18 GUI App Install E2E Guest Probe (${arch_tag}) ==="

# Wait for graphical desktop (SkyLightServer) to be active
i=0
while [ "\$i" -lt 25 ]; do
    if ps aux 2>/dev/null | grep -qiE 'SkyLightServer|WindowServer'; then
        break
    fi
    sleep 1
    i=\$((i + 1))
done
sleep 1
echo "DESKTOP_SESSION_CHECK=\$(ps aux 2>/dev/null | grep -iE 'SkyLightServer|WindowServer' | grep -v grep | head -n 1 || echo none)"

# Clean slate
rm -rf /Applications/EdenDMGApp.app /Applications/EdenNestedApp.app \
       /Applications/EdenDistApp.app /Applications/WrongArchApp.app \
       /usr/local/bin/eden-dist-cli \
       /tmp/p7-e2e-nested-post.log /tmp/p7-e2e-dist-pre.log /tmp/p7-e2e-dist-post.log \
       /var/db/receipts/org.edenos.e2e.*

get_expected() {
    grep "^\$1=" "\$PARITY" | head -n 1 | cut -d= -f2-
}

# ============================================================================
# FLOW 1: Direct .dmg (with com.apple.quarantine xattr) -> DiskImageMounter GUI
# ============================================================================
echo "--- FLOW 1: Direct .dmg -> DiskImageMounter.app GUI ---"
"\$FIX/e2e-set-quarantine" "\$FIX/EdenDMGApp-v1.dmg" || true
F1_OUT=\$(DMG_MOUNTER_GUI_AUTO_INSTALL=1 "\$MOUNTER" "\$FIX/EdenDMGApp-v1.dmg" 2>&1)
F1_RC=\$?
echo "\$F1_OUT"
F1_LAUNCH=\$(/Applications/EdenDMGApp.app/Contents/MacOS/EdenDMGApp 2>/dev/null || true)
F1_EXP=\$(get_expected FLOW1_V1)
echo "F1_LAUNCH=\$F1_LAUNCH"
echo "F1_EXP=\$F1_EXP"

F1_OK=1
[ "\$F1_RC" -eq 0 ] || F1_OK=0
echo "\$F1_OUT" | grep -q "DMG_GUI_WINDOW_READY volume=EdenDMGApp window=540x360" || F1_OK=0
echo "\$F1_OUT" | grep -q "DMG_GUI_INSTALL_OK path=/Applications/EdenDMGApp.app ls_rc=0" || F1_OK=0
echo "\$F1_OUT" | grep -q "DMG_UNMOUNTED mount_point=/Volumes/EdenDMGApp ok=1" || F1_OK=0
[ ! -e "/Volumes/EdenDMGApp" ] || F1_OK=0
[ -L "/Applications/EdenDMGApp.app/Contents/Resources/link.txt" ] || F1_OK=0
[ -f "/Applications/EdenDMGApp.app/Contents/Resources/stale_v1.txt" ] || F1_OK=0
[ "\$F1_LAUNCH" = "\$F1_EXP" ] || F1_OK=0
if [ "\$F1_OK" -eq 1 ]; then
    echo "P7T18-CHECK-FLOW1_DIRECT_DMG=PASS"
else
    echo "P7T18-CHECK-FLOW1_DIRECT_DMG=FAIL"
fi

# ============================================================================
# FLOW 2: Nested .pkg inside .dmg -> DiskImageMounter GUI -> Installer.app GUI
# ============================================================================
echo "--- FLOW 2: Nested .pkg inside .dmg -> Installer.app Handoff ---"
F2_OUT=\$(DMG_MOUNTER_GUI_AUTO_INSTALL=1 "\$MOUNTER" "\$FIX/EdenNestedPkg.dmg" 2>&1)
F2_RC=\$?
echo "\$F2_OUT"
F2_LAUNCH=\$(/Applications/EdenNestedApp.app/Contents/MacOS/EdenNestedApp 2>/dev/null || true)
F2_EXP=\$(get_expected FLOW2_V1)
F2_POST=\$(cat /tmp/p7-e2e-nested-post.log 2>/dev/null || true)
echo "F2_LAUNCH=\$F2_LAUNCH"
echo "F2_EXP=\$F2_EXP"
echo "F2_POST=\$F2_POST"

F2_OK=1
[ "\$F2_RC" -eq 0 ] || F2_OK=0
echo "\$F2_OUT" | grep -q "DMG_GUI_WINDOW_READY volume=EdenNestedPkg window=540x360" || F2_OK=0
echo "\$F2_OUT" | grep -q "DMG_PKG_HANDOFF path=/Volumes/EdenNestedPkg/EdenNestedApp.pkg" || F2_OK=0
echo "\$F2_OUT" | grep -q "PKG_GUI_WINDOW_READY .*window=620x440" || F2_OK=0
echo "\$F2_OUT" | grep -q "PKG_GUI_INSTALL_OK .*id=org.edenos.e2e.EdenNestedApp .*success=1" || F2_OK=0
echo "\$F2_OUT" | grep -q "PKG_LS_REGISTER path=/Applications/EdenNestedApp.app status=0" || F2_OK=0
echo "\$F2_OUT" | grep -q "DMG_PKG_HANDOFF_DONE .*rc=0" || F2_OK=0
echo "\$F2_OUT" | grep -q "DMG_UNMOUNTED mount_point=/Volumes/EdenNestedPkg ok=1" || F2_OK=0
[ ! -e "/Volumes/EdenNestedPkg" ] || F2_OK=0
echo "\$F2_POST" | grep -q "NESTED_POSTINSTALL ver=1.0 dst=/Applications" || F2_OK=0
[ -f "/var/db/receipts/org.edenos.e2e.EdenNestedApp.plist" ] || F2_OK=0
[ -f "/var/db/receipts/org.edenos.e2e.EdenNestedApp.bom" ] || F2_OK=0
[ "\$F2_LAUNCH" = "\$F2_EXP" ] || F2_OK=0
if [ "\$F2_OK" -eq 1 ]; then
    echo "P7T18-CHECK-FLOW2_NESTED_PKG_DMG=PASS"
else
    echo "P7T18-CHECK-FLOW2_NESTED_PKG_DMG=FAIL"
fi

# ============================================================================
# FLOW 3: Standalone Distribution .mpkg Wizard (Installer.app GUI)
# ============================================================================
echo "--- FLOW 3: Standalone Distribution .mpkg Wizard ---"
F3_OUT=\$(INSTALLER_GUI_AUTO_INSTALL=1 "\$INSTALLER" "\$FIX/EdenSuiteDist.mpkg" 2>&1)
F3_RC=\$?
echo "\$F3_OUT"
F3_APP=\$(/Applications/EdenDistApp.app/Contents/MacOS/EdenDistApp 2>/dev/null || true)
F3_CLI=\$(/usr/local/bin/eden-dist-cli 2>/dev/null || true)
F3_EXP_APP=\$(get_expected FLOW3_APP)
F3_EXP_CLI=\$(get_expected FLOW3_CLI)
F3_PRE=\$(cat /tmp/p7-e2e-dist-pre.log 2>/dev/null || true)
F3_POST=\$(cat /tmp/p7-e2e-dist-post.log 2>/dev/null || true)
echo "F3_APP=\$F3_APP"
echo "F3_CLI=\$F3_CLI"
echo "F3_PRE=\$F3_PRE"
echo "F3_POST=\$F3_POST"

F3_OK=1
[ "\$F3_RC" -eq 0 ] || F3_OK=0
echo "\$F3_OUT" | grep -q "PKG_GUI_WINDOW_READY title=EdenSuiteE2E .*window=620x440" || F3_OK=0
echo "\$F3_OUT" | grep -q "PKG_GUI_INSTALL_OK title=EdenSuiteE2E .*success=1" || F3_OK=0
echo "\$F3_OUT" | grep -q "PKG_LS_REGISTER path=/Applications/EdenDistApp.app status=0" || F3_OK=0
echo "\$F3_PRE" | grep -q "DIST_PREINSTALL dst=/Applications" || F3_OK=0
echo "\$F3_POST" | grep -q "DIST_POSTINSTALL dst=/Applications" || F3_OK=0
[ -x "/Applications/EdenDistApp.app/Contents/MacOS/EdenDistApp" ] || F3_OK=0
[ -L "/Applications/EdenDistApp.app/Contents/Resources/link.txt" ] || F3_OK=0
[ -x "/usr/local/bin/eden-dist-cli" ] || F3_OK=0
[ -f "/var/db/receipts/org.edenos.e2e.EdenDistApp.plist" ] || F3_OK=0
[ -f "/var/db/receipts/org.edenos.e2e.EdenDistApp.bom" ] || F3_OK=0
[ -f "/var/db/receipts/org.edenos.e2e.EdenDistCLI.plist" ] || F3_OK=0
[ "\$F3_APP" = "\$F3_EXP_APP" ] || F3_OK=0
[ "\$F3_CLI" = "\$F3_EXP_CLI" ] || F3_OK=0
if [ "\$F3_OK" -eq 1 ]; then
    echo "P7T18-CHECK-FLOW3_STANDALONE_MPKG=PASS"
else
    echo "P7T18-CHECK-FLOW3_STANDALONE_MPKG=FAIL"
fi

# ============================================================================
# FLOW 4: Architecture Mismatch Rejection Guard
# ============================================================================
echo "--- FLOW 4: Architecture Mismatch Rejection Guard ---"
F4_OUT=\$(DMG_MOUNTER_GUI_AUTO_INSTALL=1 "\$MOUNTER" "\$FIX/WrongArch-for-${arch_tag}.dmg" 2>&1)
F4_RC=\$?
echo "\$F4_OUT"
echo "F4_RC=\$F4_RC"

F4_OK=1
[ "\$F4_RC" -eq 3 ] || F4_OK=0
echo "\$F4_OUT" | grep -q "DMG_ARCH_CHECK .*match=0" || F4_OK=0
echo "\$F4_OUT" | grep -q "DMG_ARCH_MISMATCH_BLOCKED" || F4_OK=0
echo "\$F4_OUT" | grep -q "DMG_UNMOUNTED .*ok=1" || F4_OK=0
[ ! -e "/Applications/WrongArchApp.app" ] || F4_OK=0
if [ "\$F4_OK" -eq 1 ]; then
    echo "P7T18-CHECK-FLOW4_ARCH_MISMATCH=PASS"
else
    echo "P7T18-CHECK-FLOW4_ARCH_MISMATCH=FAIL"
fi

# ============================================================================
# FLOW 5: Upgrade / Re-Install v1.0 -> v2.0 (.dmg + .pkg)
# ============================================================================
echo "--- FLOW 5: Upgrade v1.0 -> v2.0 (.dmg + .pkg) ---"
F5A_OUT=\$(DMG_MOUNTER_GUI_AUTO_INSTALL=1 "\$MOUNTER" "\$FIX/EdenDMGApp-v2.dmg" 2>&1)
F5A_RC=\$?
echo "\$F5A_OUT"
F5A_LAUNCH=\$(/Applications/EdenDMGApp.app/Contents/MacOS/EdenDMGApp 2>/dev/null || true)
F5A_EXP=\$(get_expected FLOW1_V2)

F5B_OUT=\$(INSTALLER_GUI_AUTO_INSTALL=1 "\$INSTALLER" "\$FIX/EdenNestedApp-v2.pkg" 2>&1)
F5B_RC=\$?
echo "\$F5B_OUT"
F5B_LAUNCH=\$(/Applications/EdenNestedApp.app/Contents/MacOS/EdenNestedApp 2>/dev/null || true)
F5B_EXP=\$(get_expected FLOW2_V2)

echo "F5A_LAUNCH=\$F5A_LAUNCH"
echo "F5B_LAUNCH=\$F5B_LAUNCH"

F5_OK=1
[ "\$F5A_RC" -eq 0 ] || F5_OK=0
[ "\$F5B_RC" -eq 0 ] || F5_OK=0
[ ! -e "/Applications/EdenDMGApp.app/Contents/Resources/stale_v1.txt" ] || F5_OK=0
[ -f "/Applications/EdenDMGApp.app/Contents/Resources/v2_marker.txt" ] || F5_OK=0
grep -q "<string>2.0</string>" /Applications/EdenDMGApp.app/Contents/Info.plist || F5_OK=0
[ "\$F5A_LAUNCH" = "\$F5A_EXP" ] || F5_OK=0

[ ! -e "/Applications/EdenNestedApp.app/Contents/Resources/stale_v1.txt" ] || F5_OK=0
[ -f "/Applications/EdenNestedApp.app/Contents/Resources/v2_marker.txt" ] || F5_OK=0
grep -q "<string>2.0</string>" /Applications/EdenNestedApp.app/Contents/Info.plist || F5_OK=0
grep -q "<string>2.0</string>" /var/db/receipts/org.edenos.e2e.EdenNestedApp.plist || F5_OK=0
[ "\$F5B_LAUNCH" = "\$F5B_EXP" ] || F5_OK=0
if [ "\$F5_OK" -eq 1 ]; then
    echo "P7T18-CHECK-FLOW5_UPGRADE_REINSTALL=PASS"
else
    echo "P7T18-CHECK-FLOW5_UPGRADE_REINSTALL=FAIL"
fi

# ============================================================================
# FLOW 6: Desktop Hygiene & Crash Audit
# ============================================================================
echo "--- FLOW 6: Desktop Hygiene & Crash Audit ---"
SYS_CRASHES=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')
USR_CRASHES=\$(ls "\$HOME/Library/Logs/DiagnosticReports" 2>/dev/null | wc -l | tr -d ' ')
STRAY_PROCS=\$(ps aux 2>/dev/null | grep -E '(DiskImageMounter|CoreServices/Installer)' | grep -v grep | wc -l | tr -d ' ')
STRAY_VOLS=\$(ls /Volumes 2>/dev/null | grep -E '^(EdenDMGApp|EdenNestedPkg|WrongArch)' | wc -l | tr -d ' ')
STRAY_TMP=\$(ls -d /tmp/DiskImageMounter.* /tmp/Installer.stage.* 2>/dev/null | wc -l | tr -d ' ')
echo "HYGIENE sys_crashes=\$SYS_CRASHES usr_crashes=\$USR_CRASHES stray_procs=\$STRAY_PROCS stray_vols=\$STRAY_VOLS stray_tmp=\$STRAY_TMP"

if [ "\$SYS_CRASHES" = "0" ] && [ "\$USR_CRASHES" = "0" ] && \
   [ "\$STRAY_PROCS" = "0" ] && [ "\$STRAY_VOLS" = "0" ] && [ "\$STRAY_TMP" = "0" ]; then
    echo "P7T18-CHECK-FLOW6_HYGIENE_AUDIT=PASS"
else
    echo "P7T18-CHECK-FLOW6_HYGIENE_AUDIT=FAIL"
    ls -la /Library/Logs/DiagnosticReports "\$HOME/Library/Logs/DiagnosticReports" /Volumes 2>/dev/null || true
fi

echo "P7T18_GUEST_ALL_DONE"
EOF
    chmod 0755 "$clone/usr/local/bin/HB-P7-gui-app-install-guest.sh"
}

run_arch() {
    local arch_tag="$1"
    local dir="$OUT/$arch_tag"
    mkdir -p "$dir"
    local fails=0

    echo "=========================================="
    echo "=== P7-T18 Dual-Arch E2E Gate: $arch_tag ==="
    echo "=========================================="

    acquire_buildlock
    make -C "$ROOT/CoreServices/DiskImageMounter" "$arch_tag" >/dev/null
    make -C "$ROOT/CoreServices/Installer" "$arch_tag" >/dev/null
    verify_staged_arch "$arch_tag" || fails=$((fails + 1))

    local sysroot clone img_base
    if [ "$arch_tag" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"
    else
        sysroot="$SYSROOT_AMD64"
    fi

    clone="$dir/sysroot-clone"
    rm -rf "$clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    rm -rf "$clone/System/Library/Kernels/kernel.dSYM"

    stage_guest_script "$clone" "$arch_tag"

    img_base="$dir/eden-$arch_tag"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [$arch_tag] Building cold-boot disk image..."
    if [ "$arch_tag" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 192 \
            --root "$clone" --boot-args "serial=3" -o "${img_base}.img" > "$dir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 192 \
            --root "$clone" -o "${img_base}.img" > "$dir/mkimage.log" 2>&1
    fi
    rm -rf "$clone"
    release_buildlock

    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$dir/serial.log"
    local qerr="$dir/qemu.stderr"
    local guest_cmd="uname -a; /bin/sh /usr/local/bin/HB-P7-gui-app-install-guest.sh"

    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    if [ "$arch_tag" = "arm64" ]; then
        run_qemu_serial_gate "$serial" "$qerr" "$guest_cmd" "P7T18_GUEST_ALL_DONE" "$ARM64_TIMEOUT" \
            /opt/homebrew/bin/qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 2 \
            -bios "$FW_ARM64" \
            -device virtio-gpu-pci \
            -drive "if=none,id=esp,format=raw,file=$esp" \
            -device virtio-blk-device,drive=esp \
            -device virtio-rng-device \
            -display none -monitor none -no-reboot -no-shutdown \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$hfs" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -snapshot -serial stdio || true
    else
        run_qemu_serial_gate "$serial" "$qerr" "$guest_cmd" "P7T18_GUEST_ALL_DONE" "$AMD64_TIMEOUT" \
            /opt/homebrew/bin/qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -smp 2 -accel tcg \
            -vga none -device virtio-gpu-pci \
            -device virtio-rng-pci \
            -drive "file=$esp,format=raw,file.locking=off" \
            -drive "file=$hfs,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio || true
    fi

    if [ "$arch_tag" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    release_bootslot

    local clean_log="$dir/serial-clean.log"
    /usr/bin/python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().replace(b"\x00", b"").decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    echo "=== Guest Output ($arch_tag) ==="
    grep -E "^(=== |--- |DESKTOP_SESSION_CHECK=|SET_QUARANTINE|DMG_|PKG_|F[1-5][AB]?_|HYGIENE |P7T18-CHECK-|dyld:|Library not loaded:|Symbol not found:)" "$clean_log" | head -n 120 | sed "s/^/  [$arch_tag] /" || true

    echo "=== Results ($arch_tag) ==="
    if grep -qE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$clean_log" 2>/dev/null; then
        echo "  FAIL  [$arch_tag] Kernel panic detected"
        fails=$((fails + 1))
    else
        echo "  PASS  [$arch_tag] Zero kernel panics"
    fi

    for chk in \
        FLOW1_DIRECT_DMG \
        FLOW2_NESTED_PKG_DMG \
        FLOW3_STANDALONE_MPKG \
        FLOW4_ARCH_MISMATCH \
        FLOW5_UPGRADE_REINSTALL \
        FLOW6_HYGIENE_AUDIT; do
        if grep -q "^P7T18-CHECK-${chk}=PASS$" "$clean_log"; then
            echo "  PASS  [$arch_tag] $chk"
        else
            echo "  FAIL  [$arch_tag] $chk"
            fails=$((fails + 1))
        fi
    done

    # Clean up heavy disk images after evaluation
    rm -f "${img_base}.img" "${img_base}.esp.img" "${img_base}.hfs.img"
    return "$fails"
}

TOTAL_FAILS=0
build_and_verify_host || TOTAL_FAILS=$((TOTAL_FAILS + $?))

if [ "$HOST_ONLY" -eq 1 ]; then
    echo "=========================================="
    if [ "$TOTAL_FAILS" -eq 0 ]; then
        echo "HB-P7-GUI-APP-INSTALL-GATE (HOST-ONLY): PASS (FAILS=0)"
        exit 0
    else
        echo "HB-P7-GUI-APP-INSTALL-GATE (HOST-ONLY): FAIL (FAILS=$TOTAL_FAILS)"
        exit 1
    fi
fi

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi

echo "=========================================="
if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-GUI-APP-INSTALL-GATE: PASS (FAILS=0)"
    exit 0
else
    echo "HB-P7-GUI-APP-INSTALL-GATE: FAIL (FAILS=$TOTAL_FAILS)"
    exit 1
fi
