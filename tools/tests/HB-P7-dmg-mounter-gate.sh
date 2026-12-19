#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-dmg-mounter-gate.sh — Dual-arch (arm64 HVF + amd64 TCG) verification gate
# for P7-T12: /System/Library/CoreServices/DiskImageMounter.app + /usr/bin/dmg
#
# Checks (per arch):
#   a. DMG_CLI_STAGED           — /usr/bin/dmg & DiskImageMounter.app exact arch isolation + clean otool -L
#   b. DMG_MOUNT_AND_INSPECT    — UDZO .dmg mount/extract to /Volumes/<Vol>, .app detection, Mach-O arch OK
#   c. DMG_INSTALL_AND_PROGRESS — Atomic install into /Applications, live 0%->100% progress, perms & symlinks
#   d. DMG_LS_REGISTER_AND_LAUNCH — LSRegisterURL status=0 + native .app launch marker
#   e. DMG_WRONG_ARCH_DETECTED  — Wrong-arch .dmg flagged cleanly without crashing
#   f. DMG_CLEAN_UNMOUNT        — 0 stray mounts under /Volumes, 0 panics, 0 ReportCrash corpses
#
# Usage: tools/tests/HB-P7-dmg-mounter-gate.sh [--arch arm64|amd64|both] [--out DIR]

set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p7-dmg-mounter-gate"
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
    printf 'HB-P7-dmg-mounter %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-dmg-mounter %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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
    for rel in "usr/bin/dmg" "System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter"; do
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

    if [ ! -f "$sysroot/System/Library/CoreServices/DiskImageMounter.app/Contents/Info.plist" ]; then
        echo "  FAIL  [$arch_tag] missing DiskImageMounter.app/Contents/Info.plist"
        ok=0
    fi

    if [ "$ok" -eq 1 ]; then
        echo "  PASS  [$arch_tag] DMG_CLI_STAGED"
        return 0
    else
        echo "  FAIL  [$arch_tag] DMG_CLI_STAGED"
        return 1
    fi
}

build_fixture_dmgs() {
    local arch_tag="$1" fix_dir="$2"
    rm -rf "$fix_dir"
    mkdir -p "$fix_dir/src_good/EdenDemo.app/Contents/MacOS" \
             "$fix_dir/src_good/EdenDemo.app/Contents/Resources" \
             "$fix_dir/src_bad/WrongArch.app/Contents/MacOS"

    local good_triple good_sdk bad_triple bad_sdk
    if [ "$arch_tag" = "arm64" ]; then
        good_triple="aarch64-apple-darwin"; good_sdk="$SDK_ARM64"
        bad_triple="x86_64-apple-darwin";   bad_sdk="$SDK_AMD64"
    else
        good_triple="x86_64-apple-darwin";  good_sdk="$SDK_AMD64"
        bad_triple="aarch64-apple-darwin";  bad_sdk="$SDK_ARM64"
    fi

    cat > "$fix_dir/demo.c" <<EOF
#include <stdio.h>
int main(void) {
    printf("EDENDEMO_LAUNCH_OK arch=${arch_tag} marker=P7T12\\n");
    return 0;
}
EOF

    "$TC/clang" --target="$good_triple" --sysroot="$good_sdk" \
        -mmacos-version-min=10.15 -O2 -fuse-ld="$TC/ld64.lld" \
        "$fix_dir/demo.c" -lSystem \
        -o "$fix_dir/src_good/EdenDemo.app/Contents/MacOS/EdenDemo"
    chmod 0755 "$fix_dir/src_good/EdenDemo.app/Contents/MacOS/EdenDemo"

    "$TC/clang" --target="$bad_triple" --sysroot="$bad_sdk" \
        -mmacos-version-min=10.15 -O2 -fuse-ld="$TC/ld64.lld" \
        "$fix_dir/demo.c" -lSystem \
        -o "$fix_dir/src_bad/WrongArch.app/Contents/MacOS/WrongArch"
    chmod 0755 "$fix_dir/src_bad/WrongArch.app/Contents/MacOS/WrongArch"

    cat > "$fix_dir/src_good/EdenDemo.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>org.edenos.EdenDemo</string>
    <key>CFBundleName</key><string>EdenDemo</string>
    <key>CFBundleExecutable</key><string>EdenDemo</string>
    <key>CFBundleShortVersionString</key><string>1.2.3</string>
    <key>CFBundlePackageType</key><string>APPL</string>
</dict>
</plist>
PLIST

    printf 'Hello from EdenDemo.app inside UDZO DMG\n' > "$fix_dir/src_good/EdenDemo.app/Contents/Resources/hello.txt"
    ln -sf "hello.txt" "$fix_dir/src_good/EdenDemo.app/Contents/Resources/link.txt"

    cat > "$fix_dir/src_bad/WrongArch.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>org.edenos.WrongArch</string>
    <key>CFBundleName</key><string>WrongArch</string>
    <key>CFBundleExecutable</key><string>WrongArch</string>
    <key>CFBundleShortVersionString</key><string>1.0</string>
    <key>CFBundlePackageType</key><string>APPL</string>
</dict>
</plist>
PLIST

    python3 "$ROOT/tools/image/hfs.py" build \
        --root "$fix_dir/src_good" --label "EdenDemo" \
        --partition none --free-mb 1 --hfsplus \
        -o "$fix_dir/EdenDemo.hfs" >/dev/null
    python3 "$ROOT/tools/image/hfs.py" build \
        --root "$fix_dir/src_bad" --label "WrongArch" \
        --partition none --free-mb 1 --hfsplus \
        -o "$fix_dir/WrongArch.hfs" >/dev/null

    python3 - "$fix_dir/EdenDemo.hfs" "$fix_dir/EdenDemo.dmg" "disk image (Apple_HFS : 1)" \
              "$fix_dir/WrongArch.hfs" "$fix_dir/WrongArch.dmg" "disk image (Apple_HFS : 1)" <<'PY'
import base64, struct, sys, zlib

def pack_udzo_dmg(hfs_path, dmg_path, part_name):
    raw = open(hfs_path, "rb").read()
    rem = len(raw) % 512
    if rem:
        raw += b"\x00" * (512 - rem)
    total_sectors = len(raw) // 512

    chunk_sectors = 256
    data_fork = bytearray()
    runs = []
    sec = 0
    while sec < total_sectors:
        cnt = min(chunk_sectors, total_sectors - sec)
        chunk = raw[sec * 512 : (sec + cnt) * 512]
        comp = zlib.compress(chunk, 6)
        runs.append((0x80000005, 0, sec, cnt, len(data_fork), len(comp)))
        data_fork.extend(comp)
        sec += cnt
    runs.append((0xFFFFFFFF, 0, total_sectors, 0, len(data_fork), 0))

    mish = bytearray(204)
    mish[0:4] = b"mish"
    struct.pack_into(">I", mish, 4, 1)
    struct.pack_into(">Q", mish, 8, 0)
    struct.pack_into(">Q", mish, 16, total_sectors)
    struct.pack_into(">Q", mish, 24, 0)
    struct.pack_into(">I", mish, 32, 0)
    struct.pack_into(">I", mish, 36, 0)
    struct.pack_into(">I", mish, 200, len(runs))
    for rtype, rcomment, s_num, s_cnt, c_off, c_len in runs:
        mish.extend(struct.pack(">IIQQQQ", rtype, rcomment, s_num, s_cnt, c_off, c_len))

    b64 = base64.b64encode(bytes(mish)).decode("ascii")
    xml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
        '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
        '<plist version="1.0">\n<dict>\n'
        '  <key>resource-fork</key>\n  <dict>\n'
        '    <key>blkx</key>\n    <array>\n      <dict>\n'
        f'        <key>Name</key><string>{part_name}</string>\n'
        '        <key>ID</key><string>0</string>\n'
        f'        <key>Data</key><data>{b64}</data>\n'
        '      </dict>\n    </array>\n  </dict>\n'
        '</dict>\n</plist>\n'
    ).encode("utf-8")

    data_len = len(data_fork)
    xml_off = data_len
    xml_len = len(xml)

    koly = bytearray(512)
    koly[0:4] = b"koly"
    struct.pack_into(">I", koly, 4, 4)
    struct.pack_into(">I", koly, 8, 512)
    struct.pack_into(">I", koly, 12, 1)
    struct.pack_into(">Q", koly, 24, 0)
    struct.pack_into(">Q", koly, 32, data_len)
    struct.pack_into(">Q", koly, 216, xml_off)
    struct.pack_into(">Q", koly, 224, xml_len)
    struct.pack_into(">Q", koly, 492, total_sectors)

    with open(dmg_path, "wb") as f:
        f.write(data_fork)
        f.write(xml)
        f.write(koly)

args = sys.argv[1:]
for i in range(0, len(args), 3):
    pack_udzo_dmg(args[i], args[i+1], args[i+2])
PY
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
            if "HB-P7-dmg-mounter-guest.sh" in prev and "P7_DMG_GUEST_DONE" not in txt:
                if (time.time() - last_send) < 120.0:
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
    mkdir -p "$clone/var/tmp/p7-dmg-fixtures" "$clone/usr/local/bin"
    cp -f "$fix_dir/EdenDemo.dmg" "$clone/var/tmp/p7-dmg-fixtures/EdenDemo.dmg"
    cp -f "$fix_dir/WrongArch.dmg" "$clone/var/tmp/p7-dmg-fixtures/WrongArch.dmg"

    cat > "$clone/usr/local/bin/HB-P7-dmg-mounter-guest.sh" <<EOF
#!/bin/sh
set -u
MOUNTER="/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter"
GOOD_DMG="/var/tmp/p7-dmg-fixtures/EdenDemo.dmg"
BAD_DMG="/var/tmp/p7-dmg-fixtures/WrongArch.dmg"

echo "=== P7-T12 Guest Probe (${arch_tag}) ==="
rm -rf /Applications/EdenDemo.app /Applications/WrongArch.app /Volumes/EdenDemo /Volumes/WrongArch

# 1. DMG_MOUNT_AND_INSPECT
MNT_OUT=\$("\$MOUNTER" --mount-only "\$GOOD_DMG" 2>&1)
MNT_RC=\$?
echo "\$MNT_OUT"
if [ "\$MNT_RC" -eq 0 ] && \
   echo "\$MNT_OUT" | grep -q "DMG_MOUNTED volume=EdenDemo mount_point=/Volumes/EdenDemo" && \
   echo "\$MNT_OUT" | grep -q "DMG_APP_FOUND name=EdenDemo " && \
   echo "\$MNT_OUT" | grep -q "DMG_ARCH_CHECK .*match=1" && \
   [ -d "/Volumes/EdenDemo/EdenDemo.app" ]; then
    echo "P7-CHECK-DMG_MOUNT_AND_INSPECT=PASS"
else
    echo "P7-CHECK-DMG_MOUNT_AND_INSPECT=FAIL"
fi

# Eject from mount-only before full install test
"\$MOUNTER" --eject /Volumes/EdenDemo

# 2. DMG_INSTALL_AND_PROGRESS + 3. DMG_LS_REGISTER_AND_LAUNCH
INST_OUT=\$("\$MOUNTER" --install "\$GOOD_DMG" 2>&1)
INST_RC=\$?
echo "\$INST_OUT"

INST_OK=1
if [ "\$INST_RC" -ne 0 ]; then INST_OK=0; fi
if ! echo "\$INST_OUT" | grep -q "DMG_PROGRESS .*(100%)"; then INST_OK=0; fi
if ! echo "\$INST_OUT" | grep -q "DMG_INSTALLED path=/Applications/EdenDemo.app"; then INST_OK=0; fi
if [ ! -x "/Applications/EdenDemo.app/Contents/MacOS/EdenDemo" ]; then INST_OK=0; fi
if [ ! -f "/Applications/EdenDemo.app/Contents/Resources/hello.txt" ]; then INST_OK=0; fi
if [ ! -L "/Applications/EdenDemo.app/Contents/Resources/link.txt" ]; then INST_OK=0; fi
if [ "\$INST_OK" -eq 1 ]; then
    echo "P7-CHECK-DMG_INSTALL_AND_PROGRESS=PASS"
else
    echo "P7-CHECK-DMG_INSTALL_AND_PROGRESS=FAIL"
fi

LAUNCH_OUT=\$(/Applications/EdenDemo.app/Contents/MacOS/EdenDemo 2>&1 || true)
echo "LAUNCH_OUT=\$LAUNCH_OUT"
if echo "\$INST_OUT" | grep -q "DMG_LS_REGISTER path=/Applications/EdenDemo.app status=0" && \
   echo "\$LAUNCH_OUT" | grep -q "EDENDEMO_LAUNCH_OK arch=${arch_tag} marker=P7T12"; then
    echo "P7-CHECK-DMG_LS_REGISTER_AND_LAUNCH=PASS"
else
    echo "P7-CHECK-DMG_LS_REGISTER_AND_LAUNCH=FAIL"
fi

# 4. DMG_WRONG_ARCH_DETECTED
BAD_OUT=\$("\$MOUNTER" --install "\$BAD_DMG" 2>&1)
BAD_RC=\$?
echo "\$BAD_OUT"
echo "BAD_RC=\$BAD_RC"
if [ "\$BAD_RC" -eq 3 ] && \
   echo "\$BAD_OUT" | grep -q "DMG_ARCH_CHECK .*match=0" && \
   echo "\$BAD_OUT" | grep -q "DMG_ARCH_MISMATCH_BLOCKED" && \
   [ ! -e "/Applications/WrongArch.app" ]; then
    echo "P7-CHECK-DMG_WRONG_ARCH_DETECTED=PASS"
else
    echo "P7-CHECK-DMG_WRONG_ARCH_DETECTED=FAIL"
fi

# 5. DMG_CLEAN_UNMOUNT + 0 crash corpses
C_CNT=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=\$C_CNT"
if [ ! -e "/Volumes/EdenDemo" ] && [ ! -e "/Volumes/WrongArch" ] && [ "\$C_CNT" = "0" ]; then
    echo "P7-CHECK-DMG_CLEAN_UNMOUNT=PASS"
else
    echo "P7-CHECK-DMG_CLEAN_UNMOUNT=FAIL"
    ls -la /Volumes 2>/dev/null || true
    ls -la /Library/Logs/DiagnosticReports 2>/dev/null || true
fi

echo "P7_DMG_GUEST_DONE"
EOF
    chmod 0755 "$clone/usr/local/bin/HB-P7-dmg-mounter-guest.sh"
}

run_arch() {
    local arch_tag="$1"
    local dir="$OUT/$arch_tag"
    mkdir -p "$dir"
    local fails=0

    echo "=========================================="
    echo "=== P7-T12 Gate: $arch_tag ==="
    echo "=========================================="

    acquire_buildlock
    make -C "$ROOT/CoreServices/DiskImageMounter" "$arch_tag" >/dev/null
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
    build_fixture_dmgs "$arch_tag" "$fix_dir"

    clone="$dir/sysroot-clone"
    rm -rf "$clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"

    # Overlay our owned staged artifacts into the clone
    mkdir -p "$clone/usr/bin" "$clone/System/Library/CoreServices"
    cp -f "$sysroot/usr/bin/dmg" "$clone/usr/bin/dmg"
    chmod 0755 "$clone/usr/bin/dmg"
    rm -rf "$clone/System/Library/CoreServices/DiskImageMounter.app"
    cp -R "$sysroot/System/Library/CoreServices/DiskImageMounter.app" \
          "$clone/System/Library/CoreServices/DiskImageMounter.app"

    # Also ensure DiskArbitration.framework is synced in clone if arm64-good predated it
    if [ -d "$sysroot/System/Library/Frameworks/DiskArbitration.framework" ]; then
        rm -rf "$clone/System/Library/Frameworks/DiskArbitration.framework"
        cp -R "$sysroot/System/Library/Frameworks/DiskArbitration.framework" \
              "$clone/System/Library/Frameworks/DiskArbitration.framework"
    fi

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
/bin/sh /usr/local/bin/HB-P7-dmg-mounter-guest.sh
echo "P7_DMG_GATE_ALL_DONE"
CMDS

    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    if [ "$arch_tag" = "arm64" ]; then
        run_qemu_serial_gate "$serial" "$qerr" "$cmds" "$ARM64_TIMEOUT" "P7_DMG_GATE_ALL_DONE" \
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
        run_qemu_serial_gate "$serial" "$qerr" "$cmds" "$AMD64_TIMEOUT" "P7_DMG_GATE_ALL_DONE" \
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
    grep -E "^(=== |DMG_|LAUNCH_OUT=|BAD_RC=|CRASH_CORPSES=|P7-CHECK-|dyld:|Library not loaded:|  Reason:)" "$clean_log" | head -n 60 | sed "s/^/  [$arch_tag] /" || true

    echo "=== Results ($arch_tag) ==="
    if grep -qE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$clean_log" 2>/dev/null; then
        echo "  FAIL  [$arch_tag] Kernel panic detected"
        fails=$((fails + 1))
    else
        echo "  PASS  [$arch_tag] Zero kernel panics"
    fi

    for chk in DMG_MOUNT_AND_INSPECT DMG_INSTALL_AND_PROGRESS DMG_LS_REGISTER_AND_LAUNCH DMG_WRONG_ARCH_DETECTED DMG_CLEAN_UNMOUNT; do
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
    echo "HB-P7-DMG-MOUNTER-GATE: PASS (FAILS=0)"
    exit 0
else
    echo "HB-P7-DMG-MOUNTER-GATE: FAIL (FAILS=$TOTAL_FAILS)"
    exit 1
fi
