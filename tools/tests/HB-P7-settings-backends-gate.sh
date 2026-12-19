#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-settings-backends-gate.sh: Host-first + Dual-arch (arm64 + amd64) gate
# for P7-T7 Live OS Settings Backends (HID / CoreAudio / SystemConfiguration).
# Usage: tools/tests/HB-P7-settings-backends-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-p7-settings-backends-gate"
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

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-P7-settings-backends-probe.c"
ARM64_TIMEOUT="${SETTINGS_BACKENDS_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${SETTINGS_BACKENDS_AMD64_TIMEOUT:-360}"

CCACHE=""
command -v ccache >/dev/null 2>&1 && CCACHE="ccache"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-settings-backends %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-settings-backends %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

check_lipo_and_id() {
    local bin="$1" want_arch="$2" want_id="$3" got_arch got_id
    got_arch=$(lipo -archs "$bin" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: lipo -archs $bin = '$got_arch' (expected '$want_arch')" >&2
        return 1
    fi
    if [ -n "$want_id" ]; then
        got_id=$(otool -D "$bin" 2>/dev/null | tail -n 1 || true)
        if [ "$got_id" != "$want_id" ]; then
            echo "FAIL: otool -D $bin = '$got_id' (expected '$want_id')" >&2
            return 1
        fi
    fi
}

run_host_probe() {
    echo "=== HB-P7-settings-backends-gate: HOST ==="
    clang -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -o "$OUT/host-probe" "$PROBE_SRC" \
        -framework CoreFoundation -framework CoreAudio -framework AudioToolbox -framework SystemConfiguration \
        > "$OUT/host-build.log" 2>&1
    "$OUT/host-probe" | tee "$OUT/host-probe.log"
    grep -q "HB-P7-SETTINGS-BACKENDS-PROBE: FAILS=0 (ALL PASS)" "$OUT/host-probe.log"
}

build_and_stage() {
    local arch_tag="$1" target="$2" sdk="$3" sysroot="$4" lipo_want="$5" bmake_arch="$6" arch_cfg="$7" objdir="$8" dir="$9"

    mkdir -p "$sysroot/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers" \
             "$sysroot/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/Headers" \
             "$sysroot/System/Library/LaunchDaemons" \
             "$sysroot/usr/libexec" \
             "$sysroot/usr/local/bin"

    # 1. Build & stage CoreAudio.framework
    local ca_bin="$sysroot/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio"
    $CCACHE "$TC/usr/bin/clang" --target="$target" -O2 -std=c11 -fblocks -Wall -Wextra -Wno-four-char-constants \
        -mmacos-version-min=10.15 --sysroot="$sdk" \
        -I"$ROOT/Frameworks/CoreAudio" -I"$ROOT/Kernel/Extensions/IOAudioFamily" \
        -dynamiclib -install_name /System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio \
        -Wl,-current_version,5.0 -Wl,-compatibility_version,1.0 \
        -F"$sdk/System/Library/Frameworks" -F"$sysroot/System/Library/Frameworks" -framework CoreFoundation -lSystem \
        -o "$ca_bin" \
        "$ROOT/Frameworks/CoreAudio/AudioHardware.c" \
        "$ROOT/Frameworks/CoreAudio/HALEngine.c" > "$dir/build-coreaudio.log" 2>&1 || { echo "FAIL: build CoreAudio ($arch_tag)" >&2; return 1; }
    cp -f "$ROOT/Frameworks/CoreAudio/CoreAudio.h" "$ROOT/Frameworks/CoreAudio/AudioHardware.h" \
        "$sysroot/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/"
    if [ -d "$sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers" ]; then
        cp -f "$ROOT/Frameworks/CoreAudio/CoreAudio.h" "$ROOT/Frameworks/CoreAudio/AudioHardware.h" \
            "$sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/"
        cp -f "$ca_bin" "$sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio"
    fi

    # 2. Build & stage SystemConfiguration.framework
    local sc_bin="$sysroot/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration"
    $CCACHE "$TC/usr/bin/clang" --target="$target" -O2 -fblocks -Wno-nullability-completeness \
        -mmacos-version-min=10.15 --sysroot="$sdk" \
        -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/SystemConfiguration" \
        -dynamiclib -install_name /System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration \
        -Wl,-current_version,1385.0.7 -Wl,-compatibility_version,1.0.0 \
        -F"$sdk/System/Library/Frameworks" -F"$sysroot/System/Library/Frameworks" -framework CoreFoundation -lSystem \
        -o "$sc_bin" \
        "$ROOT/Frameworks/SystemConfiguration/EdenSC.c" > "$dir/build-sc.log" 2>&1 || { echo "FAIL: build SystemConfiguration ($arch_tag)" >&2; return 1; }
    if [ -d "$sdk/System/Library/Frameworks/SystemConfiguration.framework/Versions/A" ]; then
        cp -f "$sc_bin" "$sdk/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration"
    fi

    # 3. Build & stage IOKit.framework (Kernel/IOKitUser) via bmake
    local wrapdir="$objdir/tools"
    mkdir -p "$wrapdir"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=%s "$@"\n' "$TC" "$target" > "$wrapdir/clang-$arch_tag"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=%s "$@"\n' "$TC" "$target" > "$wrapdir/clang++-$arch_tag"
    chmod +x "$wrapdir/clang-$arch_tag" "$wrapdir/clang++-$arch_tag"
    (
        export ROOT_SOURCE_DIR="$ROOT" SRCROOT="$ROOT" SRCTOP="$ROOT"
        export ROOT_BINARY_DIR="$BUILD"
        export EDEN_SDKROOT="$sdk" SYSROOT_DIR="$sysroot"
        export TOOLCHAIN="$TC" TOOLS="$TC/usr/bin"
        export CC="$wrapdir/clang-$arch_tag" CXX="$wrapdir/clang++-$arch_tag"
        export AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64"
        export MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig"
        export UNIFDEF="$TC/usr/bin/unifdef"
        export MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS="$arch_cfg"
        export TARGET_ARCH="$bmake_arch"
        bmake -m "$ROOT/BSD/share/mk" -C "$ROOT/Kernel/IOKitUser" MAKEOBJDIRPREFIX="$objdir" obj
        bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Kernel/IOKitUser" MAKEOBJDIRPREFIX="$objdir" all
    ) > "$dir/build-iokit.log" 2>&1 || { echo "FAIL: build IOKitUser ($arch_tag)" >&2; return 1; }
    local iokit_bin="$sysroot/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit"
    if [ -d "$sdk/System/Library/Frameworks/IOKit.framework/Versions/A" ]; then
        cp -f "$iokit_bin" "$sdk/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit"
    fi

    # 4. Build, codesign & stage eden-hidd
    local hidd_tmp="$dir/hidd"
    "$TC/usr/bin/clang" -w -O2 --target="$target" -mmacos-version-min=10.15 --sysroot="$sdk" \
        -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
        -framework IOKit -framework CoreFoundation \
        -L"$sdk/usr/lib" -lSystem \
        -o "$hidd_tmp" "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c" > "$dir/build-hidd.log" 2>&1 || { echo "FAIL: build hidd ($arch_tag)" >&2; return 1; }
    codesign -s - --pagesize 4096 \
        --entitlements "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/hidd-Entitlements.plist" \
        --force "$hidd_tmp" >> "$dir/build-hidd.log" 2>&1 || { echo "FAIL: codesign hidd ($arch_tag)" >&2; return 1; }
    cp -f "$hidd_tmp" "$sysroot/usr/libexec/hidd"
    chmod 755 "$sysroot/usr/libexec/hidd"
    cp -f "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/com.apple.hidd.plist" \
        "$sysroot/System/Library/LaunchDaemons/com.apple.hidd.plist"

    # 5. Build & stage HB-P7-settings-backends-probe
    local probe_bin="$sysroot/usr/local/bin/HB-P7-settings-backends-probe"
    $CCACHE "$TC/usr/bin/clang" --target="$target" -O2 -Wall -Wextra -Wno-four-char-constants \
        -DEDEN_GUEST=1 -mmacos-version-min=10.15 --sysroot="$sdk" \
        -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
        -I"$ROOT/Frameworks/CoreAudio" \
        -framework CoreFoundation -framework CoreAudio -framework SystemConfiguration -framework IOKit \
        -L"$sdk/usr/lib" -lSystem \
        -o "$probe_bin" "$PROBE_SRC" > "$dir/build-probe.log" 2>&1 || { echo "FAIL: build probe ($arch_tag)" >&2; return 1; }
    chmod 755 "$probe_bin"

    # 6. Verify lipo -archs & otool -D on all staged artifacts
    check_lipo_and_id "$ca_bin" "$lipo_want" "/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio" || return 1
    check_lipo_and_id "$sc_bin" "$lipo_want" "/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration" || return 1
    check_lipo_and_id "$iokit_bin" "$lipo_want" "/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit" || return 1
    check_lipo_and_id "$sysroot/usr/libexec/hidd" "$lipo_want" "" || return 1
    check_lipo_and_id "$probe_bin" "$lipo_want" "" || return 1
}

run_qemu_probe() {
    local arch_tag="$1" serial="$2" qerr="$3" timeout_s="$4"
    shift 4
    python3 - "$arch_tag" "$serial" "$qerr" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
arch, serial_p, qerr_p, timeout_s = sys.argv[1:5]
argv = sys.argv[5:]
timeout = float(timeout_s)
cmds = [
    "root",
    "ps -axo pid,comm | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 & sleep 2); /usr/local/bin/HB-P7-settings-backends-probe; echo PROBE_RC=$?; echo CRASH_COUNT=$(ls -1 /Library/Logs/DiagnosticReports/*.crash 2>/dev/null | wc -l | tr -d ' ')",
    "echo HB_P7_SETTINGS_BACKENDS_EOF",
]
logf = open(serial_p, "wb", buffering=0)
errf = open(qerr_p, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)
buf = bytearray()
sent_login = False
idx = 0
last_send = 0.0
t0 = time.time()
rc, reason = 1, "timeout"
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
        txt = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "replace").replace("\r", ""))
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            while select.select([fd], [], [], 0.2)[0]:
                c = os.read(fd, 4096)
                if not c: break
                logf.write(c); buf.extend(c)
            reason = "kernel panic detected"
            break
        if re.search(r"^HB_P7_SETTINGS_BACKENDS_EOF$", txt, re.M):
            rc, reason = 0, "completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode()); proc.stdin.flush()
            idx, last_send = 1, time.time()
        elif sent_login and idx < len(cmds):
            prev = cmds[idx - 1]
            if "HB-P7-settings-backends-probe" in prev:
                ready = bool(re.search(r"^CRASH_COUNT=[0-9]+$", txt, re.M))
                if ready and (time.time() - last_send) >= 2.0:
                    proc.stdin.write((cmds[idx] + "\n").encode()); proc.stdin.flush()
                    idx, last_send = idx + 1, time.time()
            else:
                if (time.time() - last_send) >= 4.0:
                    proc.stdin.write((cmds[idx] + "\n").encode()); proc.stdin.flush()
                    idx, last_send = idx + 1, time.time()
finally:
    try:
        proc.terminate(); proc.wait(timeout=3)
    except Exception:
        try: proc.kill(); proc.wait(timeout=2)
        except Exception: pass
    logf.close(); errf.close()
print(f"[{arch}] QEMU rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

verify_log() {
    local arch_tag="$1" serial="$2" clean="$3"
    python3 - "$serial" "$clean" <<'PY'
import re, sys
s = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
open(sys.argv[2], "w", encoding="utf-8").write(s)
PY
    local fails=0
    check() {
        if grep -Eq -- "$2" "$clean"; then printf "  PASS  [%s] %s\n" "$arch_tag" "$1"
        else printf "  FAIL  [%s] %s (missing /%s/)\n" "$arch_tag" "$1" "$2"; fails=$((fails + 1)); fi
    }
    forbid() {
        if grep -Eq -- "$2" "$clean"; then printf "  FAIL  [%s] %s (found /%s/)\n" "$arch_tag" "$1" "$2"; fails=$((fails + 1))
        else printf "  PASS  [%s] %s\n" "$arch_tag" "$1"; fi
    }
    forbid "Zero kernel panics" "panic\(|Kernel panic|Debugger called:"
    check  "Zero ReportCrash corpses" "^CRASH_COUNT=0$"
    check  "CA scalar<->dB conversion" "PASS  CA scalar<->dB conversion"
    check  "CA cross-process sync + listener callbacks" "PASS  CA cross-process sync \+ listener callbacks"
    check  "CA PCM RMS attenuation (1.0 vs 0.5 vs mute)" "PASS  CA PCM RMS attenuation"
    check  "SC /etc/resolv.conf atomic update" "PASS  SC /etc/resolv\.conf atomic update"
    check  "SC cross-process notification callback" "PASS  SC cross-process notification callback"
    check  "SC RemoveValue + resolv.conf restore" "PASS  SC RemoveValue \+ /etc/resolv\.conf clean restore"
    check  "HID SetProperty" "PASS  HID SetProperty"
    check  "HID cross-process CopyProperty" "PASS  HID cross-process CopyProperty visibility"
    check  "HID prefs persisted to disk" "PASS  HID prefs persisted to disk"
    check  "HID live scroll-delta sign flip" "PASS  HID live scroll-delta sign flip"
    check  "HID live pointer tracking scale" "PASS  HID live pointer tracking scale"
    check  "Probe overall ALL PASS" "HB-P7-SETTINGS-BACKENDS-PROBE: FAILS=0 \(ALL PASS\)"
    check  "Probe exit code 0" "^PROBE_RC=0$"
    return "$fails"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage arm64 aarch64-apple-darwin "$SDK_ARM64" "$SYSROOT_ARM64" arm64 arm64 ARM64 "$BUILD/out/arm64-obj" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/settings-backends.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage arm64" >&2; release_buildlock; return 1; }
    release_buildlock

    acquire_bootslot
    run_qemu_probe arm64 "$dir/serial.log" "$dir/qemu.stderr" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/settings-backends.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/settings-backends.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device virtio-rng-device -snapshot -display none \
        -serial stdio -monitor none -no-reboot || true
    release_bootslot

    verify_log arm64 "$dir/serial.log" "$dir/serial.clean.log"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage amd64 x86_64-apple-darwin "$SDK_AMD64" "$SYSROOT_AMD64" x86_64 x86_64 X86_64 "$BUILD/out/amd64-obj" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/settings-backends.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage amd64" >&2; release_buildlock; return 1; }
    release_buildlock

    acquire_bootslot
    run_qemu_probe amd64 "$dir/serial.log" "$dir/qemu.stderr" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$dir/settings-backends.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/settings-backends.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true
    release_bootslot

    verify_log amd64 "$dir/serial.log" "$dir/serial.clean.log"
}

TOTAL_FAILS=0
run_host_probe || TOTAL_FAILS=$((TOTAL_FAILS + 1))

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-settings-backends-gate: ARM64 ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-settings-backends-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-SETTINGS-BACKENDS-GATE: PASS ($ARCH)"
    exit 0
fi
echo "HB-P7-SETTINGS-BACKENDS-GATE: FAIL (failed_lanes=$TOTAL_FAILS)"
exit 1
