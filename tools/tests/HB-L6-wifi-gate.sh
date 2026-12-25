#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L6-wifi-gate.sh: Dual-arch (arm64 + amd64) cold-boot IO80211Family + airportd +
# CoreWLAN WPA2/WPA3 handshake gate.
# Usage: tools/tests/HB-L6-wifi-gate.sh [--arch arm64|amd64|both] [--skip-build]
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH="both"
SKIP_BUILD=0
BUILD_ONLY=0
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        --build-only) BUILD_ONLY=1; shift ;;
        --run|--dry) shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--skip-build] [--build-only]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
CC_BIN="${EDEN_CC:-$TC/usr/bin/clang}"
CXX_BIN="${EDEN_CXX:-$TC/usr/bin/clang++}"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="$BUILD/sysroot-arm64"
SYSROOT_AMD64="$BUILD/sysroot-amd64"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-wifi}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${WIFI_TIMEOUT:-240}"
AMD64_TIMEOUT="${WIFI_AMD64_TIMEOUT:-420}"

mkdir -p "$OUT" "$COORD"

LOCKED=0
lock_acquire() {
    [ "$LOCKED" = 1 ] && return 0
    local dl=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L6-wifi %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$LOCK"; LOCKED=0; }
trap lock_release EXIT INT TERM

build_and_stage() {
    local arch="$1"
    local adir="$OUT/$arch"
    local stage="$adir/stage"
    mkdir -p "$adir" "$stage"

    local sysroot sdk karch acfg target want_lipo objdir
    if [ "$arch" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"; sdk="$SDK_ARM64"; karch="arm64"; acfg="ARM64"
        target="aarch64-apple-darwin"; want_lipo="arm64"; objdir="$BUILD/out/arm64-obj"
    else
        sysroot="$SYSROOT_AMD64"; sdk="$SDK_AMD64"; karch="x86_64"; acfg="X86_64"
        target="x86_64-apple-darwin"; want_lipo="x86_64"; objdir="$BUILD/out/amd64-obj"
    fi

    [ "$arch" = "arm64" ] && lock_acquire

    echo "HB-L6-wifi [$arch]: 1/6 building IO80211Family.kext and EdenIntelIwx.kext"
    local kdir kobj
    for kname in IO80211Family EdenIntelIwx; do
        kdir="$ROOT/Kernel/Extensions/$kname"
        kobj="$objdir$kdir"
        find "$kdir" \( -name '*.o' -o -name '.depend*' \) -type f -delete
        rm -rf "$kdir/kmod_info.c" "$kdir/$kname.kext" "$kobj/$kname.kext"
        mkdir -p "$kdir/$kname.kext/Contents/MacOS"
        env ROOT_SOURCE_DIR="$ROOT" SRCROOT="$ROOT" SRCTOP="$ROOT" ROOT_BINARY_DIR="$BUILD" \
            EDEN_SDKROOT="$sdk" SYSROOT_DIR="$sysroot" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" \
            CC="$CC_BIN" CXX="$CXX_BIN" AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64" \
            MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig" UNIFDEF="$TC/usr/bin/unifdef" \
            MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS="$acfg" TARGET_ARCH="$karch" CpuArch="$karch" \
            MAKEOBJDIRPREFIX="$objdir" \
            bmake -m "$ROOT/BSD/share/mk" -j2 -C "$kdir" all > "$adir/kext-build-$kname.log" 2>&1
        rm -rf "$sysroot/System/Library/Extensions/$kname.kext"
        if [ -d "$kobj/$kname.kext" ]; then
            cp -Rf "$kobj/$kname.kext" "$sysroot/System/Library/Extensions/"
        else
            cp -Rf "$kdir/$kname.kext" "$sysroot/System/Library/Extensions/"
        fi
        find "$kdir" \( -name '*.o' -o -name '.depend*' \) -type f -delete
        rm -rf "$kdir/kmod_info.c" "$kdir/$kname.kext"
    done

    echo "HB-L6-wifi [$arch]: 1b/6 staging Intel firmware and licence"
    mkdir -p "$sysroot/System/Library/Firmware/non-oss/intel-wifi"
    cp -f "$ROOT/SystemLibrary/Firmware/non-oss/intel-wifi/"* \
        "$sysroot/System/Library/Firmware/non-oss/intel-wifi/"
    chmod 0644 "$sysroot/System/Library/Firmware/non-oss/intel-wifi/"*

    if [ "$arch" = "arm64" ]; then
        echo "HB-L6-wifi [arm64]: 2/6 regenerating arm64 kernelcache"
        sh "$ROOT/tools/tests/B1-kc.sh" "$sysroot" > "$adir/kc-build.log" 2>&1
        grep -q "com.apple.iokit.IO80211Family" "$sysroot/System/Library/Kernels/kernelcache.manifest.json" || {
            echo "FAIL [arm64]: IO80211Family not in kernelcache manifest" >&2; return 1; }
        grep -q "org.edenos.driver.EdenIntelIwx" "$sysroot/System/Library/Kernels/kernelcache.manifest.json" || {
            echo "FAIL [arm64]: EdenIntelIwx not in kernelcache manifest" >&2; return 1; }
    else
        echo "HB-L6-wifi [amd64]: 2/6 staged EdenIntelIwx.kext for kxld boot-time link"
    fi

    echo "HB-L6-wifi [$arch]: 3/6 building airportd + LaunchDaemon plist"
    local cc="$CC_BIN"
    local ld_flag="--ld-path=$TC/usr/bin/ld64"
    local common="--target=$target --sysroot=$sdk -mmacos-version-min=11.0 -O2"
    "$cc" $common -std=c11 -Wall -Wextra -Werror "$ld_flag" \
        -I"$ROOT/CoreServices/airportd" -I"$ROOT/Kernel/Extensions/IO80211Family" \
        -L"$sysroot/usr/lib" \
        -o "$stage/airportd" \
        "$ROOT/CoreServices/airportd/main.c" "$ROOT/CoreServices/airportd/wpa_crypto.c" \
        -lSystem -lpthread
    mkdir -p "$sysroot/usr/libexec" "$sysroot/System/Library/LaunchDaemons"
    install -m 755 "$stage/airportd" "$sysroot/usr/libexec/airportd"
    install -m 644 "$ROOT/SystemLibrary/LaunchDaemons/com.apple.airportd.plist" \
        "$sysroot/System/Library/LaunchDaemons/com.apple.airportd.plist"

    echo "HB-L6-wifi [$arch]: 4/6 building CoreWLAN.framework"
    local fw_stage="$stage/CoreWLAN.framework"
    rm -rf "$fw_stage"
    mkdir -p "$fw_stage/Versions/A/Headers" "$fw_stage/Versions/A/Modules" "$fw_stage/Versions/A/Resources"
    cp -f "$ROOT/Frameworks/CoreWLAN/"*.h "$fw_stage/Versions/A/Headers/"
    cp -f "$ROOT/Frameworks/CoreWLAN/module.modulemap" "$fw_stage/Versions/A/Modules/module.modulemap"
    cp -f "$ROOT/Frameworks/CoreWLAN/Info.plist" "$fw_stage/Versions/A/Resources/Info.plist"
    ln -sfn A "$fw_stage/Versions/Current"
    ln -sfn Versions/Current/CoreWLAN "$fw_stage/CoreWLAN"
    ln -sfn Versions/Current/Headers "$fw_stage/Headers"
    ln -sfn Versions/Current/Modules "$fw_stage/Modules"
    ln -sfn Versions/Current/Resources "$fw_stage/Resources"
    "$cc" $common -dynamiclib -fobjc-arc -fblocks -Wall -Wextra -Wno-nullability-completeness "$ld_flag" \
        -install_name /System/Library/Frameworks/CoreWLAN.framework/Versions/A/CoreWLAN \
        -Wl,-current_version,1657.0.0 -Wl,-compatibility_version,1.0.0 \
        -F"$stage" -I"$ROOT/CoreServices/airportd" -I"$ROOT/Kernel/Extensions/IO80211Family" \
        -F"$sdk/System/Library/Frameworks" -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" \
        -o "$fw_stage/Versions/A/CoreWLAN" \
        "$ROOT/Frameworks/CoreWLAN/CoreWLAN.m" \
        -framework Foundation -lobjc -lSystem
    for _d in "$sdk/System/Library/Frameworks" "$sysroot/System/Library/Frameworks"; do
        rm -rf "$_d/CoreWLAN.framework"
        cp -Rf "$fw_stage" "$_d/"
    done

    echo "HB-L6-wifi [$arch]: 5/6 building unmodified CoreWLAN Objective-C probe"
    "$cc" $common -fobjc-arc -Wall -Wextra -Wno-nullability-completeness "$ld_flag" \
        -F"$sdk/System/Library/Frameworks" -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" \
        -o "$stage/HB-L6-wifi-probe" \
        "$ROOT/tools/tests/HB-L6-wifi-probe.m" \
        -framework CoreWLAN -framework Foundation -lobjc -lSystem
    mkdir -p "$sysroot/usr/local/bin"
    install -m 755 "$stage/HB-L6-wifi-probe" "$sysroot/usr/local/bin/HB-L6-wifi-probe"

    cat > "$stage/HB-L6-wifi-guest.sh" << 'EOF'
#!/bin/sh
set -u
# airportd is a lazy MachServices job (RunAtLoad=false); ask launchd to start it
launchctl start com.apple.airportd >/dev/null 2>&1 || true
# Wait for airportd socket under launchd
i=0
while [ $i -lt 50 ]; do
    [ -S /var/run/airportd.sock ] && break
    sleep 0.2
    i=$((i + 1))
done
if ! ps auxww 2>/dev/null | grep -v grep | grep -q "/usr/libexec/airportd"; then
    echo "FAIL: airportd not live under launchd" >&2; exit 1
fi
echo "LIVE: /usr/libexec/airportd"

# Intel firmware staging for EdenIntelIwx (non-OSS folder, unmodified)
for fw in iwlwifi-Qu-b0-hr-b0-77.ucode iwlwifi-Qu-b0-jf-b0-77.ucode \
         iwlwifi-Qu-c0-hr-b0-77.ucode iwlwifi-Qu-c0-jf-b0-77.ucode \
         iwlwifi-QuZ-a0-hr-b0-77.ucode iwlwifi-QuZ-a0-jf-b0-77.ucode \
         iwlwifi-bz-b0-gf-a0-100.ucode iwlwifi-bz-b0-gf-a0.pnvm \
         iwlwifi-cc-a0-77.ucode iwlwifi-ma-b0-gf-a0-89.ucode \
         iwlwifi-ma-b0-gf-a0.pnvm iwlwifi-ma-b0-gf4-a0-89.ucode \
         iwlwifi-ma-b0-gf4-a0.pnvm iwlwifi-ma-b0-hr-b0-89.ucode \
         iwlwifi-so-a0-gf-a0-77.ucode iwlwifi-so-a0-gf-a0.pnvm \
         iwlwifi-so-a0-gf4-a0-77.ucode iwlwifi-so-a0-gf4-a0.pnvm \
         iwlwifi-so-a0-hr-b0-77.ucode iwlwifi-so-a0-jf-b0-77.ucode \
         iwlwifi-ty-a0-gf-a0-77.ucode iwlwifi-ty-a0-gf-a0.pnvm \
         LICENCE.iwlwifi_firmware README; do
    if [ ! -f "/System/Library/Firmware/non-oss/intel-wifi/$fw" ]; then
        echo "FAIL: Intel firmware file missing from /System/Library/Firmware/non-oss/intel-wifi: $fw" >&2
        exit 1
    fi
done
echo "FIRMWARE: intel-wifi staged"

# Verify IO80211Family attached in kernel boot log & BSD interface
/usr/bin/log show --source kernel 2>/dev/null | grep -q "IO80211VirtualRadio" && echo "KEXT: IO80211VirtualRadio attached"

# Run CoreWLAN Objective-C probe (scan, neg WPA2, pos WPA2 4-way + CCMP, disassoc, WPA3, power)
/usr/local/bin/HB-L6-wifi-probe || exit 1

# Verify airportd structured os_log entries in logd
OUT=/tmp/hb-l6-wifi-log.txt
/usr/bin/log show --subsystem com.apple.airportd > "$OUT" 2>&1 || true
if ! grep -q "associated en0 to SSID=EdenOS-Lab-WPA2" "$OUT" || ! grep -q "4-way handshake" "$OUT"; then
    echo "FAIL: missing airportd os_log entries in logd" >&2
    cat "$OUT" >&2
    exit 1
fi
echo "OSLOG: com.apple.airportd verified ($(wc -l < "$OUT" | tr -d ' ') lines)"
echo "HB-L6-WIFI-GATE ALL-PASS"
EOF
    chmod 755 "$stage/HB-L6-wifi-guest.sh"
    install -m 755 "$stage/HB-L6-wifi-guest.sh" "$sysroot/usr/local/bin/HB-L6-wifi-guest.sh"

    # Verify lipo -archs on all staged binaries
    for b in \
        "$sysroot/System/Library/Extensions/IO80211Family.kext/Contents/MacOS/IO80211Family" \
        "$sysroot/System/Library/Extensions/EdenIntelIwx.kext/Contents/MacOS/EdenIntelIwx" \
        "$sysroot/usr/libexec/airportd" \
        "$sysroot/System/Library/Frameworks/CoreWLAN.framework/Versions/A/CoreWLAN" \
        "$sysroot/usr/local/bin/HB-L6-wifi-probe"; do
        local a; a=$(lipo -archs "$b")
        [ "$a" = "$want_lipo" ] || { echo "FAIL [$arch]: $b arch=$a (expected $want_lipo)" >&2; return 1; }
    done

    if [ "$arch" = "arm64" ]; then lock_release; fi
}

run_qemu_arch() {
    local arch="$1"
    local adir="$OUT/$arch"
    mkdir -p "$adir"
    local sysroot mkarch fw timeout_s
    if [ "$arch" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"; mkarch="arm64"; fw="$FW_ARM64"; timeout_s="$ARM64_TIMEOUT"
    else
        sysroot="$SYSROOT_AMD64"; mkarch="x86_64"; fw="$FW_AMD64"; timeout_s="$AMD64_TIMEOUT"
    fi

    local img="$adir/wifi.img"
    local ser_log="$adir/serial.log"
    local qemu_log="$adir/qemu.err"
    rm -f "$ser_log" "$qemu_log"

    if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$img" ]; then
        [ "$arch" = "arm64" ] && lock_acquire
        echo "=== [$arch] Building real image for HB-L6-wifi-gate ==="
        sh "$ROOT/tools/mkimage.sh" --arch "$mkarch" --format real --hfs-free-mb 64 \
            --root "$sysroot" -o "$img" > "$adir/mkimage.log" 2>&1
        if [ "$arch" = "arm64" ]; then
            python3 - "$img" << 'PYMBR'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PYMBR
            lock_release
        fi
    fi

    local esp_img="$adir/wifi.esp.img"
    local hfs_img="$adir/wifi.hfs.img"
    local run_hfs="$adir/run.hfs.img"
    rm -f "$run_hfs"
    cp -c "$hfs_img" "$run_hfs" 2>/dev/null || cp "$hfs_img" "$run_hfs"

    echo "=== [$arch] Cold booting QEMU for HB-L6-wifi-gate ==="
    /usr/bin/python3 -u - "$arch" "$ser_log" "$qemu_log" "$timeout_s" "$fw" "$esp_img" "$run_hfs" << 'PYEOF'
import os, re, select, subprocess, sys, time

arch, ser_path, qemu_path, timeout_s, fw, esp_img, hfs_img = sys.argv[1:8]
deadline = time.time() + float(timeout_s)

if arch == "arm64":
    qemu_argv = [
        "qemu-system-aarch64",
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", fw,
        "-drive", f"if=none,id=esp,format=raw,file={esp_img}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs_img}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot",
    ]
else:
    qemu_argv = [
        "qemu-system-x86_64",
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp_img},format=raw,file.locking=off",
        "-drive", f"file={hfs_img},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
        "-snapshot", "-display", "none", "-monitor", "none",
        "-no-reboot", "-no-shutdown", "-serial", "stdio",
    ]

ser_f = open(ser_path, "wb")
err_f = open(qemu_path, "wb")
proc = subprocess.Popen(qemu_argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            chunk = os.read(proc.stdout.fileno(), 65536)
            if chunk:
                ser_f.write(chunk)
                ser_f.flush()
                buf.extend(chunk)
                return len(chunk)
        except BlockingIOError:
            pass
    return 0

def send_paced(text):
    for ch in text:
        proc.stdin.write(ch.encode("utf-8"))
        proc.stdin.flush()
        pump(0.0)
        time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data):
            return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t_p = time.time() + 2.0
            while time.time() < t_p:
                pump(0.1)
            print(f"[{arch}] SERIAL-FAIL: kernel panic detected", flush=True)
            return -2
        if proc.poll() is not None:
            pump(0.0)
            data = bytes(buf[start:])
            if re.search(pat, data):
                return len(buf)
            print(f"[{arch}] SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True)
            return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"[{arch}] SERIAL-FAIL: no login prompt (rc={pos})", flush=True)
        rc = 1
    else:
        time.sleep(0.5)
        send_paced("root\n")
        t_end = min(deadline, time.time() + 30.0)
        logged_in = False
        while time.time() < t_end:
            pump(0.1)
            tail = bytes(buf[pos:])
            if b"Password:" in tail:
                send_paced("\n")
                pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail):
                logged_in = True
                break
        if not logged_in:
            send_paced("echo WIFI-SHELL-$((6*7))\n")
            if wait_for(rb"WIFI-SHELL-42", pos) < 0:
                print(f"[{arch}] SERIAL-FAIL: shell did not respond", flush=True)
                rc = 1

    if rc == 0:
        time.sleep(0.5)
        cmd_start = len(buf)
        send_paced("/usr/local/bin/HB-L6-wifi-guest.sh; echo WIFI-GUEST-RC=$?\n")
        pos = wait_for(rb"WIFI-GUEST-RC=[0-9]+", cmd_start)
        if pos < 0 or b"HB-L6-WIFI-GATE ALL-PASS" not in bytes(buf[cmd_start:]):
            print(f"[{arch}] SERIAL-FAIL: wifi guest probe failed (pos={pos})", flush=True)
            rc = 1
        else:
            print(f"[{arch}] SERIAL-OK: HB-L6-WIFI-GATE ALL-PASS", flush=True)
            time.sleep(0.5)
finally:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
    ser_f.close()
    err_f.close()
sys.exit(rc)
PYEOF

    echo "=== [$arch] Auditing serial.log ==="
    local fail=0
    check_re() {
        if grep -aqE "$2" "$ser_log"; then
            echo "  PASS [$arch] $1"
        else
            echo "  FAIL [$arch] $1 (pattern: $2)"
            fail=1
        fi
    }
    check_re "IO80211VirtualRadio attached" "IO80211VirtualRadio"
    check_re "Intel firmware staged"        "FIRMWARE: intel-wifi staged"
    check_re "airportd live"                "LIVE: /usr/libexec/airportd"
    check_re "airportd os_log verified"     "OSLOG: com\.apple\.airportd verified"
    check_re "HB-L6-WIFI-GATE ALL-PASS"     "HB-L6-WIFI-GATE ALL-PASS"
    if grep -aqE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$ser_log"; then
        echo "  FAIL [$arch] kernel panic detected"
        fail=1
    else
        echo "  PASS [$arch] 0 kernel panics"
    fi
    return "$fail"
}

TOTAL_FAIL=0
for a in arm64 amd64; do
    if [ "$ARCH" = "$a" ] || [ "$ARCH" = "both" ]; then
        if [ "$SKIP_BUILD" = "1" ] || build_and_stage "$a"; then
            if [ "$BUILD_ONLY" = "1" ]; then
                echo "=== [$a] build-only PASS ==="
            else
                run_qemu_arch "$a" || TOTAL_FAIL=$((TOTAL_FAIL + 1))
            fi
        else
            TOTAL_FAIL=$((TOTAL_FAIL + 1))
        fi
    fi
done

if [ "$TOTAL_FAIL" -ne 0 ]; then
    echo "HB-L6-wifi-gate: FAIL (arch=$ARCH, logs in $OUT)"
    exit 1
fi
echo "HB-L6-wifi-gate: ALL PASS (arch=$ARCH, logs in $OUT)"
