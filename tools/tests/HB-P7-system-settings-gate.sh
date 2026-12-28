#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-system-settings-gate.sh — Host-first + Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P7-T11: /System/Applications/System Settings.app
#
# Usage:
#   tools/tests/HB-P7-system-settings-gate.sh [--arch arm64|amd64|both] [--out DIR]

set -euo pipefail

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
elif [ -x /usr/local/bin/brew ]; then # probe
    BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-p7-system-settings-gate"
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
APPLE_SDK="$(xcrun --sdk macosx --show-sdk-path)"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
find_edk2() {
    local fname="$1" p
    for p in \
        ${BREW_PREFIX:+"$BREW_PREFIX/share/qemu/$fname"} \
        "/usr/local/share/qemu/$fname" \
        "/usr/share/qemu/$fname" \
        "/usr/share/AAVMF/$fname" \
        "/usr/share/OVMF/$fname"; do
        [ -f "$p" ] && { printf '%s
' "$p"; return 0; }
    done
    printf '%s
' "${BREW_PREFIX:-/usr/local}/share/qemu/$fname"
}
FW_ARM64="${LADDER_FW:-$(find_edk2 edk2-aarch64-code.fd)}"
FW_AMD64="${OVMF_CODE:-$(find_edk2 edk2-x86_64-code.fd)}"
ARM64_TIMEOUT="${SS_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${SS_AMD64_TIMEOUT:-420}"

SS_DIR="$ROOT/CoreServices/SystemSettings"
PROBE_SRC="$ROOT/tools/tests/HB-P7-system-settings-probe.m"
WALLPAPERS_DIR="$ROOT/Resources/Wallpapers"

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
    printf 'HB-P7-system-settings %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3 4}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-system-settings %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_arch_and_otool() {
    local bin="$1" want_arch="$2"
    local got_arch
    got_arch="$(lipo -archs "$bin" 2>/dev/null || true)"
    if [ "$got_arch" != "$want_arch" ]; then
        echo "  FAIL  lipo -archs $bin = '$got_arch' (expected '$want_arch')" >&2
        return 1
    fi
    if otool -L "$bin" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|/Users/"; then
        echo "  FAIL  otool -L $bin references host-local library" >&2
        otool -L "$bin" >&2
        return 1
    fi
    printf "  PASS  lipo/otool %s (%s)\n" "$(basename "$bin")" "$got_arch"
}

run_host_checks() {
    echo "=== HB-P7-system-settings-gate: HOST ==="
    make -C "$SS_DIR" wallpapers all > "$OUT/host-build.log" 2>&1

    local host_app="$ROOT/out/system-settings/arm64/System Settings.app/Contents/MacOS/System Settings"
    verify_arch_and_otool "$host_app" "arm64"
    verify_arch_and_otool "$ROOT/out/system-settings/amd64/System Settings.app/Contents/MacOS/System Settings" "x86_64"

    EDEN_WALLPAPERS_DIR="$WALLPAPERS_DIR" "$host_app" --smoke-test-headless | tee "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_PRIVACY_POSTURE=PASS default_off=1 on_posture=1 off_posture=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_RAPID_THEME=PASS steps=1 reentrant=1 final=1 panes=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_IDLE_CLICK_FLUSH=PASS .*unsuppressed=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_COLD_DARK_PAINT=PASS dark=1 win_app=1 unsuppressed=1 content=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_GRID_HITTEST=PASS$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_PAGE_FIT=PASS grid=1 pages=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_MIN_SIZE=PASS " "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_NAV_HISTORY=PASS .*titles=1 onscreen=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_ZOOM_PRESERVE=PASS zoomed=1 pane=1 pane2=1 back=1 forward=1 showall=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_HEADER=PASS rows=2 joined=1 showall=1 search=1 no_title=1 seam=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_KEYBOARD=PASS arrows=1 return=1 escape=1 cmd_f=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_A11Y=PASS labels=1 view_menu=1$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_UI_FONT=PASS family=" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_FIRST_CLICK=PASS first_mouse=1 light_click=1 dark_click=1 no_blank_wipe=1 wipes=0$" "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_ROW_CENTER=PASS " "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_CONTROLS_AUDIT=PASS " "$OUT/host-smoke.log"
    grep -q "^SS_GUI_SMOKE_RESULT=PASS FAILS=0$" "$OUT/host-smoke.log"

    local host_probe="$OUT/host-probe"
    /usr/bin/clang -arch arm64 -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        -mmacosx-version-min=11.0 -isysroot "$APPLE_SDK" \
        -I"$SS_DIR" -I"$ROOT/include" \
        "$PROBE_SRC" "$SS_DIR/SSTheme.m" "$SS_DIR/SSBackend.m" "$SS_DIR/SSPaneViews.m" "$SS_DIR/SSGridView.m" "$SS_DIR/SSAppController.m" \
        -framework Cocoa -framework CoreFoundation -framework CoreGraphics \
        -framework CoreAudio -framework SystemConfiguration -framework CoreWLAN \
        -framework IOKit -framework Security -framework ImageIO -framework QuartzCore \
        -o "$host_probe" >> "$OUT/host-build.log" 2>&1

    EDEN_WALLPAPERS_DIR="$WALLPAPERS_DIR" "$host_probe" | tee "$OUT/host-probe.log"
    grep -q "HB-P7-SYSTEM-SETTINGS-PROBE: FAILS=0 (ALL PASS)" "$OUT/host-probe.log"
}

stage_for_arch() {
    local arch_tag="$1" clang_arch="$2" sysroot="$3" dir="$4"
    make -C "$SS_DIR" "stage-$arch_tag" > "$dir/stage.log" 2>&1

    mkdir -p "$sysroot/usr/local/bin"
    local probe_bin="$sysroot/usr/local/bin/HB-P7-system-settings-probe"
    /usr/bin/clang -arch "$clang_arch" -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        -DEDEN_GUEST=1 -mmacosx-version-min=11.0 -isysroot "$APPLE_SDK" \
        -I"$SS_DIR" -I"$ROOT/include" \
        "$PROBE_SRC" "$SS_DIR/SSTheme.m" "$SS_DIR/SSBackend.m" "$SS_DIR/SSPaneViews.m" "$SS_DIR/SSGridView.m" "$SS_DIR/SSAppController.m" \
        -framework Cocoa -framework CoreFoundation -framework CoreGraphics \
        -framework CoreAudio -framework SystemConfiguration -framework CoreWLAN \
        -framework IOKit -framework Security -framework ImageIO -framework QuartzCore \
        -o "$probe_bin" > "$dir/build-probe.log" 2>&1
    chmod 755 "$probe_bin"

    local staged_app="$sysroot/System/Applications/System Settings.app/Contents/MacOS/System Settings"
    verify_arch_and_otool "$staged_app" "$clang_arch"
    verify_arch_and_otool "$probe_bin" "$clang_arch"

    local wp_cnt
    wp_cnt="$(ls -1 "$sysroot/System/Library/Desktop Pictures/"*.png 2>/dev/null | wc -l | tr -d ' ')"
    if [ "${wp_cnt:-0}" -lt 4 ]; then
        echo "  FAIL  [$arch_tag] expected >=4 staged wallpapers, found ${wp_cnt:-0}" >&2
        return 1
    fi
    printf "  PASS  [%s] staged wallpapers=%s\n" "$arch_tag" "$wp_cnt"
}

run_qemu_guest() {
    local arch_tag="$1" serial="$2" qerr="$3" timeout_s="$4"
    shift 4
    python3 - "$arch_tag" "$serial" "$qerr" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
arch, serial_p, qerr_p, timeout_s = sys.argv[1:5]
argv = sys.argv[5:]
timeout = float(timeout_s)
cmds = [
    "root",
    "export HOME=/var/root; ps -axo pid,comm | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 & sleep 2); '/System/Applications/System Settings.app/Contents/MacOS/System Settings' --smoke-test-headless; echo GUI_SMOKE_RC=$?; /usr/local/bin/HB-P7-system-settings-probe; echo PROBE_RC=$?; echo CRASH_COUNT=$(ls -1 /Library/Logs/DiagnosticReports/*.crash 2>/dev/null | wc -l | tr -d ' ')",
    "echo HB_P7_SYSTEM_SETTINGS_EOF",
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
        if re.search(r"^HB_P7_SYSTEM_SETTINGS_EOF$", txt, re.M):
            rc, reason = 0, "completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode()); proc.stdin.flush()
            idx, last_send = 1, time.time()
        elif sent_login and idx < len(cmds):
            prev = cmds[idx - 1]
            if "HB-P7-system-settings-probe" in prev:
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

verify_guest_log() {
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
    check  "GUI shell grid window 640x495 default" "^SS_GUI_SMOKE_WINDOW=PASS"
    check  "GUI shell all 8 panes + URL scheme" "^SS_GUI_SMOKE_PANES=PASS count=8/8"
    check  "GUI shell live search filter" "^SS_GUI_SMOKE_SEARCH=PASS"
    check  "GUI shell 15s revert timer" "^SS_GUI_SMOKE_REVERT_TIMER=PASS"
    check  "GUI shell grid 8-tile centre+corner hit-test" "^SS_GUI_SMOKE_GRID_HITTEST=PASS"
    check  "GUI shell immediate external theme sync" "^SS_GUI_SMOKE_THEME=PASS dark_sync=1 light_sync=1"
    check  "GUI shell display scale readback" "^SS_GUI_SMOKE_DISPLAY_SCALE=PASS"
    check  "GUI shell Privacy Posture live toggle" "^SS_GUI_SMOKE_PRIVACY_POSTURE=PASS default_off=1 on_posture=1 off_posture=1$"
    check  "GUI shell rapid Light<->Dark theme stress" "^SS_GUI_SMOKE_RAPID_THEME=PASS steps=1 reentrant=1 final=1 panes=1$"
    check  "GUI shell immediate idle click flush" "^SS_GUI_SMOKE_IDLE_CLICK_FLUSH=PASS .*unsuppressed=1$"
    check  "GUI shell fresh Dark Mode cold paint" "^SS_GUI_SMOKE_COLD_DARK_PAINT=PASS dark=1 win_app=1 unsuppressed=1 content=1$"
    check  "GUI shell page fit: no scrolling, on-screen" "^SS_GUI_SMOKE_PAGE_FIT=PASS grid=1 pages=1$"
    check  "GUI shell min size fits shortest page" "^SS_GUI_SMOKE_MIN_SIZE=PASS "
    check  "GUI shell Back/Forward/Show-All history" "^SS_GUI_SMOKE_NAV_HISTORY=PASS"
    check  "GUI shell #150 zoomed window keeps size" "^SS_GUI_SMOKE_ZOOM_PRESERVE=PASS zoomed=1 pane=1 pane2=1 back=1 forward=1 showall=1$"
    check  "GUI shell two-row header + seam" "^SS_GUI_SMOKE_HEADER=PASS rows=2 joined=1 showall=1 search=1 no_title=1 seam=1$"
    check  "GUI shell keyboard grid navigation" "^SS_GUI_SMOKE_KEYBOARD=PASS arrows=1 return=1 escape=1 cmd_f=1$"
    check  "GUI shell accessibility labels + View menu" "^SS_GUI_SMOKE_A11Y=PASS labels=1 view_menu=1$"
    check  "GUI shell one UI font throughout" "^SS_GUI_SMOKE_UI_FONT=PASS "
    check  "GUI shell 1st grid click Light+Dark zero-blank" "^SS_GUI_SMOKE_FIRST_CLICK=PASS first_mouse=1 light_click=1 dark_click=1 no_blank_wipe=1 wipes=0$"
    check  "GUI shell issue #100 row label/value centre line" "^SS_GUI_SMOKE_ROW_CENTER=PASS "
    check  "GUI shell #150 Users privileged controls disabled when non-root" "^SS_GUI_SMOKE_CONTROLS_AUDIT=PASS root=0 "
    check  "GUI shell #150 Users privileged controls enabled when root" "^SS_GUI_SMOKE_CONTROLS_AUDIT=PASS root=1 "
    check  "GUI smoke exit code 0" "^GUI_SMOKE_RC=0$"
    check  "Pane 1: About sysctl/statvfs" "PASS  ABOUT_SYSCTL_STATVFS"
    check  "Pane 2: Wallpapers staged & thumbnail" "PASS  WALLPAPER_STAGED_AND_THUMBNAIL"
    check  "Pane 2: Appearance Light<->Dark + notif" "PASS  APPEARANCE_LIGHT_DARK_ROUNDTRIP"
    check  "Pane 2: Wallpaper pref roundtrip" "PASS  WALLPAPER_PREF_ROUNDTRIP"
    check  "Pane 3: Displays mode enum" "PASS  DISPLAYS_MODE_ENUM"
    check  "Pane 3: Displays HiDPI & 15s revert" "PASS  DISPLAYS_HIDPI_AND_15S_REVERT"
    check  "Pane 3: Displays Apply Mode non-crash" "PASS  DISPLAYS_APPLY_MODE_NO_CRASH"
    check  "Pane 4: Sound CoreAudio roundtrip" "PASS  SOUND_COREAUDIO_ROUNDTRIP"
    check  "Pane 5: Network interfaces & Wi-Fi" "PASS  NETWORK_INTERFACES_AND_WIFI"
    check  "Pane 5: Network en0 enumerated" "PASS  NETWORK_EN0_ENUM"
    check  "Pane 5: Network DNS->resolv.conf roundtrip" "PASS  NETWORK_DNS_RESOLV_ROUNDTRIP"
    check  "Pane 6: HID settings roundtrip (eden-hidd)" "PASS  HID_SETTINGS_ROUNDTRIP"
    check  "Pane 7: Users identity" "PASS  USERS_IDENTITY"
    check  "Pane 7: Users autoLoginUser & eden-auth" "PASS  USERS_AUTOLOGIN_AND_EDEN_AUTH"
    check  "Pane 8: Privacy & Security defaults OFF" "PASS  PRIVACY_OPT_IN_DEFAULTS_OFF"
    check  "Grid 8-tile hit-test (1x & 2x + round-trips)" "PASS  GRID_8TILE_HITTEST"
    check  "Probe overall ALL PASS" "HB-P7-SYSTEM-SETTINGS-PROBE: FAILS=0 \(ALL PASS\)"
    check  "Probe exit code 0" "^PROBE_RC=0$"
    return "$fails"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    stage_for_arch arm64 arm64 "$SYSROOT_ARM64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/system-settings.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage arm64 (see $dir/mkimage.log)" >&2
        tail -n 20 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_guest arm64 "$dir/serial.log" "$dir/qemu.stderr" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/system-settings.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/system-settings.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device virtio-rng-device \
        -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
        -snapshot -display none \
        -serial stdio -monitor none -no-reboot || true
    release_bootslot

    verify_guest_log arm64 "$dir/serial.log" "$dir/serial.clean.log"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    acquire_buildlock
    stage_for_arch amd64 x86_64 "$SYSROOT_AMD64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/system-settings.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage amd64 (see $dir/mkimage.log)" >&2
        tail -n 20 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_guest amd64 "$dir/serial.log" "$dir/qemu.stderr" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
        -drive "file=$dir/system-settings.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/system-settings.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true
    release_bootslot

    verify_guest_log amd64 "$dir/serial.log" "$dir/serial.clean.log"
}

TOTAL_FAILS=0
run_host_checks || TOTAL_FAILS=$((TOTAL_FAILS + 1))

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-system-settings-gate: ARM64 ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-system-settings-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-SYSTEM-SETTINGS-GATE: PASS ($ARCH)"
    exit 0
fi
echo "HB-P7-SYSTEM-SETTINGS-GATE: FAIL (failed_lanes=$TOTAL_FAILS)"
exit 1
