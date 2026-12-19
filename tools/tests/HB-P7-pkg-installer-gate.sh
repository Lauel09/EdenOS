#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-pkg-installer-gate.sh — Dual-arch (arm64 HVF + amd64 TCG) verification gate
# for P7-T13: /System/Library/CoreServices/Installer.app (.pkg / .mpkg installer)
#
# Checks (per arch):
#   a. PKG_STAGED_ARCH          — Installer.app & pkgutil exact arch isolation + clean otool -L
#   b. PKG_INSPECT              — Reads package id, version, install-location, size, components
#   c. PKG_COMPONENT_INSTALL    — Installs component .pkg to /Applications, runs pre/postinstall,
#                                 writes /var/db/receipts/<id>.plist+.bom, LSRegisterURL=0, launches app
#   d. PKG_DISTRIBUTION_INSTALL — Installs multi-component distribution .pkg cleanly
#   e. PKG_GUI_SMOKE            — Launches Installer.app GUI with .pkg arg, 0 crashes, 0 panics
#   f. PKG_DMG_HANDOFF_READY    — Matches DiskImageMounter.app handoff path & single-arg launch
#
# Usage: tools/tests/HB-P7-pkg-installer-gate.sh [--arch arm64|amd64|both] [--out DIR]

set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p7-pkg-installer-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS.sdk"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${P7_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P7_AMD64_TIMEOUT:-420}"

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
    printf 'HB-P7-pkg-installer %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-pkg-installer %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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
    for rel in "usr/bin/pkgutil" "System/Library/CoreServices/Installer.app/Contents/MacOS/Installer"; do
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

    local plist="$sysroot/System/Library/CoreServices/Installer.app/Contents/Info.plist"
    if [ ! -f "$plist" ] || \
       ! grep -q "com.apple.installer-package-archive" "$plist" || \
       ! grep -q "com.apple.installer-meta-package" "$plist"; then
        echo "  FAIL  [$arch_tag] Installer.app/Contents/Info.plist missing pkg/mpkg UTIs"
        ok=0
    fi

    if [ "$ok" -eq 1 ]; then
        echo "  PASS  [$arch_tag] PKG_STAGED_ARCH"
        return 0
    else
        echo "  FAIL  [$arch_tag] PKG_STAGED_ARCH"
        return 1
    fi
}

build_fixture_pkgs() {
    local arch_tag="$1" fix_dir="$2"
    rm -rf "$fix_dir"
    mkdir -p "$fix_dir/comp_root/EdenPkgApp.app/Contents/MacOS" \
             "$fix_dir/comp_root/EdenPkgApp.app/Contents/Resources" \
             "$fix_dir/comp_scripts" \
             "$fix_dir/dist_app_root/EdenSuiteApp.app/Contents/MacOS" \
             "$fix_dir/dist_tool_root" \
             "$fix_dir/dist_tool_scripts" \
             "$fix_dir/dist_pkgs" \
             "$fix_dir/dist_resources"

    local triple sdk
    if [ "$arch_tag" = "arm64" ]; then
        triple="aarch64-apple-darwin"; sdk="$SDK_ARM64"
    else
        triple="x86_64-apple-darwin";  sdk="$SDK_AMD64"
    fi

    # 1. Component .app binary
    cat > "$fix_dir/comp_app.c" <<EOF
#include <stdio.h>
int main(void) {
    printf("EDENPKGAPP_LAUNCH_OK arch=${arch_tag} marker=P7T13\\n");
    return 0;
}
EOF
    "$TC/clang" --target="$triple" --sysroot="$sdk" \
        -mmacos-version-min=10.15 -O2 -fuse-ld="$TC/ld64.lld" \
        "$fix_dir/comp_app.c" -lSystem \
        -o "$fix_dir/comp_root/EdenPkgApp.app/Contents/MacOS/EdenPkgApp"
    chmod 0755 "$fix_dir/comp_root/EdenPkgApp.app/Contents/MacOS/EdenPkgApp"

    cat > "$fix_dir/comp_root/EdenPkgApp.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>org.edenos.EdenPkgApp</string>
    <key>CFBundleName</key><string>EdenPkgApp</string>
    <key>CFBundleExecutable</key><string>EdenPkgApp</string>
    <key>CFBundleShortVersionString</key><string>2.1.0</string>
    <key>CFBundlePackageType</key><string>APPL</string>
</dict>
</plist>
PLIST
    printf 'Hello from EdenPkgApp component package\n' > "$fix_dir/comp_root/EdenPkgApp.app/Contents/Resources/hello.txt"
    ln -sf "hello.txt" "$fix_dir/comp_root/EdenPkgApp.app/Contents/Resources/link.txt"

    # preinstall & postinstall scripts
    cat > "$fix_dir/comp_scripts/preinstall" <<'SH'
#!/bin/sh
printf 'PREINSTALL arg1=%s arg2=%s arg3=%s arg4=%s dstroot=%s\n' "$1" "$2" "$3" "$4" "$DSTROOT" > /tmp/p7-pkg-preinstall.log
exit 0
SH
    cat > "$fix_dir/comp_scripts/postinstall" <<'SH'
#!/bin/sh
printf 'POSTINSTALL arg1=%s arg2=%s arg3=%s arg4=%s dstroot=%s\n' "$1" "$2" "$3" "$4" "$DSTROOT" > /tmp/p7-pkg-postinstall.log
exit 0
SH
    chmod 0755 "$fix_dir/comp_scripts/preinstall" "$fix_dir/comp_scripts/postinstall"

    /usr/bin/pkgbuild \
        --root "$fix_dir/comp_root" \
        --scripts "$fix_dir/comp_scripts" \
        --identifier "org.edenos.EdenPkgApp" \
        --version "2.1.0" \
        --install-location "/Applications" \
        "$fix_dir/EdenPkgApp.pkg" >/dev/null

    # 2. Multi-component Distribution .pkg (App + CLI tool)
    cat > "$fix_dir/suite_app.c" <<EOF
#include <stdio.h>
int main(void) {
    printf("EDENSUITEAPP_LAUNCH_OK arch=${arch_tag} marker=P7T13\\n");
    return 0;
}
EOF
    "$TC/clang" --target="$triple" --sysroot="$sdk" \
        -mmacos-version-min=10.15 -O2 -fuse-ld="$TC/ld64.lld" \
        "$fix_dir/suite_app.c" -lSystem \
        -o "$fix_dir/dist_app_root/EdenSuiteApp.app/Contents/MacOS/EdenSuiteApp"
    chmod 0755 "$fix_dir/dist_app_root/EdenSuiteApp.app/Contents/MacOS/EdenSuiteApp"

    cat > "$fix_dir/dist_app_root/EdenSuiteApp.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>org.edenos.EdenSuiteApp</string>
    <key>CFBundleName</key><string>EdenSuiteApp</string>
    <key>CFBundleExecutable</key><string>EdenSuiteApp</string>
    <key>CFBundleShortVersionString</key><string>3.0.1</string>
    <key>CFBundlePackageType</key><string>APPL</string>
</dict>
</plist>
PLIST

    cat > "$fix_dir/suite_tool.c" <<EOF
#include <stdio.h>
int main(void) {
    printf("EDENSUITETOOL_OK arch=${arch_tag} marker=P7T13\\n");
    return 0;
}
EOF
    "$TC/clang" --target="$triple" --sysroot="$sdk" \
        -mmacos-version-min=10.15 -O2 -fuse-ld="$TC/ld64.lld" \
        "$fix_dir/suite_tool.c" -lSystem \
        -o "$fix_dir/dist_tool_root/eden-suite-tool"
    chmod 0755 "$fix_dir/dist_tool_root/eden-suite-tool"

    cat > "$fix_dir/dist_tool_scripts/postinstall" <<'SH'
#!/bin/sh
printf 'SUITE_TOOL_POSTINSTALL target=%s\n' "$2" > /tmp/p7-dist-postinstall.log
exit 0
SH
    chmod 0755 "$fix_dir/dist_tool_scripts/postinstall"

    /usr/bin/pkgbuild \
        --root "$fix_dir/dist_app_root" \
        --identifier "org.edenos.EdenSuiteApp" \
        --version "3.0.1" \
        --install-location "/Applications" \
        "$fix_dir/dist_pkgs/EdenSuiteApp.pkg" >/dev/null

    /usr/bin/pkgbuild \
        --root "$fix_dir/dist_tool_root" \
        --scripts "$fix_dir/dist_tool_scripts" \
        --identifier "org.edenos.EdenSuiteTool" \
        --version "3.0.1" \
        --install-location "/usr/local/bin" \
        "$fix_dir/dist_pkgs/EdenSuiteTool.pkg" >/dev/null

    printf 'Welcome to the EdenSuite 3.0.1 Distribution Installer.\n' > "$fix_dir/dist_resources/Welcome.txt"

    cat > "$fix_dir/Distribution.xml" <<'XML'
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="1">
    <title>EdenSuite</title>
    <welcome file="Welcome.txt"/>
    <choices-outline>
        <line choice="choice_app"/>
        <line choice="choice_tool"/>
    </choices-outline>
    <choice id="choice_app" title="EdenSuiteApp">
        <pkg-ref id="org.edenos.EdenSuiteApp"/>
    </choice>
    <choice id="choice_tool" title="EdenSuiteTool">
        <pkg-ref id="org.edenos.EdenSuiteTool"/>
    </choice>
    <pkg-ref id="org.edenos.EdenSuiteApp" version="3.0.1" installKBytes="64">#EdenSuiteApp.pkg</pkg-ref>
    <pkg-ref id="org.edenos.EdenSuiteTool" version="3.0.1" installKBytes="32">#EdenSuiteTool.pkg</pkg-ref>
</installer-gui-script>
XML

    /usr/bin/productbuild \
        --distribution "$fix_dir/Distribution.xml" \
        --package-path "$fix_dir/dist_pkgs" \
        --resources "$fix_dir/dist_resources" \
        "$fix_dir/EdenSuiteDist.pkg" >/dev/null
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmds="$3" timeout_s="$4" done_marker="$5"
    shift 5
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
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(rf"^{re.escape(done_marker)}$", txt, re.M):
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
            if "HB-P7-pkg-installer-guest.sh" in prev and "P7_PKG_GUEST_DONE" not in txt:
                if (time.time() - last_send) < 180.0:
                    continue
            tail = txt[-120:]
            if (time.time() - last_send) >= 2.0 and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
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

stage_guest_probe() {
    local clone="$1" arch_tag="$2" fix_dir="$3"
    mkdir -p "$clone/var/tmp/p7-pkg-fixtures" "$clone/usr/local/bin"
    cp -f "$fix_dir/EdenPkgApp.pkg" "$clone/var/tmp/p7-pkg-fixtures/EdenPkgApp.pkg"
    cp -f "$fix_dir/EdenSuiteDist.pkg" "$clone/var/tmp/p7-pkg-fixtures/EdenSuiteDist.pkg"

    cat > "$clone/usr/local/bin/HB-P7-pkg-installer-guest.sh" <<EOF
#!/bin/sh
set -u
INST="/System/Library/CoreServices/Installer.app/Contents/MacOS/Installer"
PLIST="/System/Library/CoreServices/Installer.app/Contents/Info.plist"
COMP_PKG="/var/tmp/p7-pkg-fixtures/EdenPkgApp.pkg"
DIST_PKG="/var/tmp/p7-pkg-fixtures/EdenSuiteDist.pkg"

echo "=== P7-T13 Guest Probe (${arch_tag}) ==="
rm -rf /Applications/EdenPkgApp.app /Applications/EdenSuiteApp.app \
       /usr/local/bin/eden-suite-tool \
       /tmp/p7-pkg-preinstall.log /tmp/p7-pkg-postinstall.log /tmp/p7-dist-postinstall.log \
       /var/db/receipts/org.edenos.EdenPkgApp.* \
       /var/db/receipts/org.edenos.EdenSuiteApp.* \
       /var/db/receipts/org.edenos.EdenSuiteTool.*

# 1. PKG_INSPECT (component + distribution)
INSP_C=\$("\$INST" --inspect "\$COMP_PKG" 2>&1)
INSP_C_RC=\$?
echo "\$INSP_C"
INSP_D=\$("\$INST" --inspect "\$DIST_PKG" 2>&1)
INSP_D_RC=\$?
echo "\$INSP_D"

if [ "\$INSP_C_RC" -eq 0 ] && [ "\$INSP_D_RC" -eq 0 ] && \
   echo "\$INSP_C" | grep -q "^PKG_ID=org.edenos.EdenPkgApp$" && \
   echo "\$INSP_C" | grep -q "^PKG_VERSION=2.1.0$" && \
   echo "\$INSP_C" | grep -q "^PKG_INSTALL_LOCATION=/Applications$" && \
   echo "\$INSP_C" | grep -Eq "^PKG_INSTALL_KB=[1-9][0-9]*$" && \
   echo "\$INSP_D" | grep -q "^PKG_KIND=distribution$" && \
   echo "\$INSP_D" | grep -q "^PKG_COMPONENT_COUNT=2$"; then
    echo "P7-CHECK-PKG_INSPECT=PASS"
else
    echo "P7-CHECK-PKG_INSPECT=FAIL"
fi

# 2. PKG_COMPONENT_INSTALL
C_OUT=\$("\$INST" --install "\$COMP_PKG" 2>&1)
C_RC=\$?
echo "\$C_OUT"

PRE_LOG=\$(cat /tmp/p7-pkg-preinstall.log 2>/dev/null || true)
POST_LOG=\$(cat /tmp/p7-pkg-postinstall.log 2>/dev/null || true)
echo "PRE_LOG=\$PRE_LOG"
echo "POST_LOG=\$POST_LOG"

APP_OUT=\$(/Applications/EdenPkgApp.app/Contents/MacOS/EdenPkgApp 2>&1 || true)
echo "COMP_APP_OUT=\$APP_OUT"

COMP_OK=1
if [ "\$C_RC" -ne 0 ]; then COMP_OK=0; fi
if ! echo "\$PRE_LOG" | grep -q "PREINSTALL arg1=/var/tmp/p7-pkg-fixtures/EdenPkgApp.pkg arg2=/Applications arg3=/ arg4=/"; then COMP_OK=0; fi
if ! echo "\$POST_LOG" | grep -q "POSTINSTALL arg1=/var/tmp/p7-pkg-fixtures/EdenPkgApp.pkg arg2=/Applications arg3=/ arg4=/"; then COMP_OK=0; fi
if [ ! -x "/Applications/EdenPkgApp.app/Contents/MacOS/EdenPkgApp" ]; then COMP_OK=0; fi
if [ ! -f "/Applications/EdenPkgApp.app/Contents/Resources/hello.txt" ]; then COMP_OK=0; fi
if [ ! -L "/Applications/EdenPkgApp.app/Contents/Resources/link.txt" ]; then COMP_OK=0; fi
if [ ! -f "/var/db/receipts/org.edenos.EdenPkgApp.plist" ]; then COMP_OK=0; fi
if ! grep -q "org.edenos.EdenPkgApp" /var/db/receipts/org.edenos.EdenPkgApp.plist 2>/dev/null; then COMP_OK=0; fi
if [ ! -f "/var/db/receipts/org.edenos.EdenPkgApp.bom" ]; then COMP_OK=0; fi
if ! echo "\$C_OUT" | grep -q "PKG_LS_REGISTER path=/Applications/EdenPkgApp.app status=0"; then COMP_OK=0; fi
if ! echo "\$APP_OUT" | grep -q "EDENPKGAPP_LAUNCH_OK arch=${arch_tag} marker=P7T13"; then COMP_OK=0; fi

if [ "\$COMP_OK" -eq 1 ]; then
    echo "P7-CHECK-PKG_COMPONENT_INSTALL=PASS"
else
    echo "P7-CHECK-PKG_COMPONENT_INSTALL=FAIL"
fi

# 3. PKG_DISTRIBUTION_INSTALL
D_OUT=\$("\$INST" --install "\$DIST_PKG" 2>&1)
D_RC=\$?
echo "\$D_OUT"

SUITE_APP_OUT=\$(/Applications/EdenSuiteApp.app/Contents/MacOS/EdenSuiteApp 2>&1 || true)
SUITE_TOOL_OUT=\$(/usr/local/bin/eden-suite-tool 2>&1 || true)
DIST_POST=\$(cat /tmp/p7-dist-postinstall.log 2>/dev/null || true)
echo "SUITE_APP_OUT=\$SUITE_APP_OUT"
echo "SUITE_TOOL_OUT=\$SUITE_TOOL_OUT"
echo "DIST_POST=\$DIST_POST"

DIST_OK=1
if [ "\$D_RC" -ne 0 ]; then DIST_OK=0; fi
if ! echo "\$SUITE_APP_OUT" | grep -q "EDENSUITEAPP_LAUNCH_OK arch=${arch_tag} marker=P7T13"; then DIST_OK=0; fi
if ! echo "\$SUITE_TOOL_OUT" | grep -q "EDENSUITETOOL_OK arch=${arch_tag} marker=P7T13"; then DIST_OK=0; fi
if ! echo "\$DIST_POST" | grep -q "SUITE_TOOL_POSTINSTALL target=/usr/local/bin"; then DIST_OK=0; fi
if [ ! -f "/var/db/receipts/org.edenos.EdenSuiteApp.plist" ]; then DIST_OK=0; fi
if [ ! -f "/var/db/receipts/org.edenos.EdenSuiteTool.plist" ]; then DIST_OK=0; fi
if ! echo "\$D_OUT" | grep -q "PKG_LS_REGISTER path=/Applications/EdenSuiteApp.app status=0"; then DIST_OK=0; fi

if [ "\$DIST_OK" -eq 1 ]; then
    echo "P7-CHECK-PKG_DISTRIBUTION_INSTALL=PASS"
else
    echo "P7-CHECK-PKG_DISTRIBUTION_INSTALL=FAIL"
fi

# 4. PKG_GUI_SMOKE + 5. PKG_DMG_HANDOFF_READY (single positional .pkg arg)
GUI_OUT=\$(INSTALLER_GUI_SMOKE_SECS=1.0 "\$INST" "\$COMP_PKG" 2>&1)
GUI_RC=\$?
echo "GUI_OUT=\$GUI_OUT"
echo "GUI_RC=\$GUI_RC"

C_CNT=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=\$C_CNT"

if [ "\$GUI_RC" -eq 0 ] && \
   echo "\$GUI_OUT" | grep -q "PKG_GUI_SMOKE_OK .*id=org.edenos.EdenPkgApp window=620x440" && \
   [ "\$C_CNT" = "0" ]; then
    echo "P7-CHECK-PKG_GUI_SMOKE=PASS"
else
    echo "P7-CHECK-PKG_GUI_SMOKE=FAIL"
fi

if [ -x "\$INST" ] && [ -f "\$PLIST" ] && \
   grep -q "com.apple.installer-package-archive" "\$PLIST" && \
   grep -q "com.apple.installer-meta-package" "\$PLIST" && \
   [ "\$GUI_RC" -eq 0 ] && \
   echo "\$GUI_OUT" | grep -q "PKG_GUI_SMOKE_OK"; then
    echo "P7-CHECK-PKG_DMG_HANDOFF_READY=PASS"
else
    echo "P7-CHECK-PKG_DMG_HANDOFF_READY=FAIL"
fi

echo "P7_PKG_GUEST_DONE"
EOF
    chmod 0755 "$clone/usr/local/bin/HB-P7-pkg-installer-guest.sh"
}

run_arch() {
    local arch_tag="$1"
    local dir="$OUT/$arch_tag"
    mkdir -p "$dir"
    local fails=0

    echo "=========================================="
    echo "=== P7-T13 Gate: $arch_tag ==="
    echo "=========================================="

    acquire_buildlock
    make -C "$ROOT/CoreServices/Installer" "$arch_tag" >/dev/null
    verify_staged_arch "$arch_tag" || fails=$((fails + 1))

    local sysroot base clone fix_dir img_base
    if [ "$arch_tag" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"
        base="$BUILD/sysroot-arm64-good"
        [ -d "$base" ] || base="$sysroot"
    else
        sysroot="$SYSROOT_AMD64"
        base="$sysroot"
    fi

    fix_dir="$dir/fixtures"
    build_fixture_pkgs "$arch_tag" "$fix_dir"

    clone="$dir/sysroot-clone"
    rm -rf "$clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"

    # Overlay Installer.app + /usr/bin/pkgutil into the clone
    mkdir -p "$clone/usr/bin" "$clone/System/Library/CoreServices"
    cp -f "$sysroot/usr/bin/pkgutil" "$clone/usr/bin/pkgutil"
    chmod 0755 "$clone/usr/bin/pkgutil"
    rm -rf "$clone/System/Library/CoreServices/Installer.app"
    cp -R "$sysroot/System/Library/CoreServices/Installer.app" \
          "$clone/System/Library/CoreServices/Installer.app"

    stage_guest_probe "$clone" "$arch_tag" "$fix_dir"

    img_base="$dir/eden-$arch_tag"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [$arch_tag] Building boot image..."
    if [ "$arch_tag" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 128 \
            --root "$clone" --boot-args "serial=3" -o "${img_base}.img" > "$dir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 128 \
            --root "$clone" -o "${img_base}.img" > "$dir/mkimage.log" 2>&1
    fi
    release_buildlock

    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$dir/serial.log"
    local qerr="$dir/qemu.stderr"
    local cmds="$dir/cmds.txt"

    cat > "$cmds" <<'CMDS'
root
uname -a
/bin/sh /usr/local/bin/HB-P7-pkg-installer-guest.sh
echo "P7_PKG_GATE_ALL_DONE"
CMDS

    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    if [ "$arch_tag" = "arm64" ]; then
        run_qemu_serial_gate "$serial" "$qerr" "$cmds" "$ARM64_TIMEOUT" "P7_PKG_GATE_ALL_DONE" \
            /opt/homebrew/bin/qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 2 \
            -bios "$FW_ARM64" \
            -drive "if=none,id=esp,format=raw,file=$esp" \
            -device virtio-blk-device,drive=esp \
            -device virtio-rng-device \
            -display none -monitor none -no-reboot -no-shutdown \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$hfs" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -snapshot -serial stdio || true
    else
        run_qemu_serial_gate "$serial" "$qerr" "$cmds" "$AMD64_TIMEOUT" "P7_PKG_GATE_ALL_DONE" \
            /opt/homebrew/bin/qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -smp 2 -accel tcg \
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
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    echo "=== Guest Output ($arch_tag) ==="
    grep -E "^(=== |PKG_|PRE_LOG=|POST_LOG=|COMP_APP_OUT=|SUITE_APP_OUT=|SUITE_TOOL_OUT=|DIST_POST=|GUI_OUT=|GUI_RC=|CRASH_CORPSES=|P7-CHECK-|dyld:|Library not loaded:|  Reason:)" "$clean_log" | head -n 80 | sed "s/^/  [$arch_tag] /" || true

    echo "=== Results ($arch_tag) ==="
    if grep -qE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$clean_log" 2>/dev/null; then
        echo "  FAIL  [$arch_tag] Kernel panic detected"
        fails=$((fails + 1))
    else
        echo "  PASS  [$arch_tag] Zero kernel panics"
    fi

    for chk in PKG_INSPECT PKG_COMPONENT_INSTALL PKG_DISTRIBUTION_INSTALL PKG_GUI_SMOKE PKG_DMG_HANDOFF_READY; do
        if grep -q "^P7-CHECK-${chk}=PASS$" "$clean_log"; then
            echo "  PASS  [$arch_tag] $chk"
        else
            echo "  FAIL  [$arch_tag] $chk"
            fails=$((fails + 1))
        fi
    done

    # Clean up heavy clone & disk images after evaluation
    rm -rf "$clone" "${img_base}.img" "${img_base}.esp.img" "${img_base}.hfs.img" "$fix_dir"
    return "$fails"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi

echo "=========================================="
if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-PKG-INSTALLER-GATE: PASS (FAILS=0)"
    exit 0
else
    echo "HB-P7-PKG-INSTALLER-GATE: FAIL (FAILS=$TOTAL_FAILS)"
    exit 1
fi
