#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-APP-sysinfo-hardware-gate.sh
# End-to-end dual-arch build + arm64 2560x1600 @2x HiDPI EdenOS desktop VM gate
# for System Information.app (Issue #142):
#   1. Builds and stages System Information.app for arm64 and amd64, passing verify-bin.sh.
#   2. Runs host unit suites (si_outline_keys_test.m + si_model_test.m) and host --self-test.
#   3. Boots an arm64 2560x1600 @2x HiDPI EdenOS desktop VM, verifies --self-test against
#      live guest sysctl (model, RAM, core count), launches System Information.app,
#      tests Up/Down/Left/Right arrow-key navigation & group collapse/expand, tests mouse
#      wheel scrolling, clicks every sidebar row across Hardware/Network/Software (all 52 rows),
#      saves the full report via Save As Text... (Cmd+S), and verifies Storage against live
#      guest `mount`, SATA (8086:2922) and Ethernet (1af4:1000) against the PCI pane,
#      Graphics model (never IOPCIDevice) and UI Looks like (1280 x 800 points vs 2560 x 1600 px),
#      and clean relevant-only pane outputs with zero panics or crashes.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_OUT_ENV="${GATE_OUT:-}"
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SYSINFO-HARDWARE"
GATE_OUT="${GATE_OUT_ENV:-$GATE_OUT_DEFAULT}"
gate_init "APP-SYSINFO-HARDWARE" "$@"

HOST_SDK=$(xcrun --show-sdk-path)
APP_DIR="$GATE_ROOT/Applications/SystemInformation"
UNIT_SRC="$GATE_ROOT/tools/tests/unittests/sysinfo/si_model_test.m"
KEYS_UNIT_SRC="$GATE_ROOT/tools/tests/unittests/sysinfo/si_outline_keys_test.m"
KEYEQUIV_UNIT_SRC="$GATE_ROOT/tools/tests/unittests/sysinfo/si_table_keyequiv_test.m"
MULTICLICK_UNIT_SRC="$GATE_ROOT/tools/tests/unittests/sysinfo/si_table_multiclick_test.m"

[ -d "$APP_DIR" ] || gate_die "Missing app directory: $APP_DIR"
[ -f "$UNIT_SRC" ] || gate_die "Missing unit test: $UNIT_SRC"
[ -f "$KEYS_UNIT_SRC" ] || gate_die "Missing outline keys unit test: $KEYS_UNIT_SRC"
[ -f "$KEYEQUIV_UNIT_SRC" ] || gate_die "Missing table keyEquivalent unit test: $KEYEQUIV_UNIT_SRC"
[ -f "$MULTICLICK_UNIT_SRC" ] || gate_die "Missing table multiclick unit test: $MULTICLICK_UNIT_SRC"

if [ "${SYSINFO_GATE_SKIP_BUILD:-0}" != "1" ]; then
    gate_info "Building & staging System Information.app (arm64 + amd64)"
    make -C "$APP_DIR" stage >"$GATE_OUT/build-sysinfo.log" 2>&1 || {
        tail -n 40 "$GATE_OUT/build-sysinfo.log" >&2
        gate_die "make -C Applications/SystemInformation stage failed"
    }
    make -C "$APP_DIR" clean >/dev/null 2>&1 || true
fi

ARM64_APP="$GATE_BUILD/sysroot-arm64/System/Applications/Utilities/System Information.app"
AMD64_APP="$GATE_BUILD/sysroot-amd64/System/Applications/Utilities/System Information.app"
ARM64_BIN="$ARM64_APP/Contents/MacOS/System Information"
AMD64_BIN="$AMD64_APP/Contents/MacOS/System Information"

gate_verify_bin arm64 "$ARM64_BIN"
gate_verify_bin amd64 "$AMD64_BIN"

KEYS_BIN="$GATE_OUT/si_outline_keys_test"
KEYEQUIV_BIN="$GATE_OUT/si_table_keyequiv_test"
MULTICLICK_BIN="$GATE_OUT/si_table_multiclick_test"
xcrun clang -arch arm64 -mmacosx-version-min=11.0 -isysroot "$HOST_SDK" \
    -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -framework Cocoa "$KEYS_UNIT_SRC" -o "$KEYS_BIN"
xcrun clang -arch arm64 -mmacosx-version-min=11.0 -isysroot "$HOST_SDK" \
    -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -framework Cocoa "$KEYEQUIV_UNIT_SRC" -o "$KEYEQUIV_BIN"
xcrun clang -arch arm64 -mmacosx-version-min=11.0 -isysroot "$HOST_SDK" \
    -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -framework Cocoa "$MULTICLICK_UNIT_SRC" -o "$MULTICLICK_BIN"
gate_verify_bin arm64 "$KEYS_BIN"
gate_verify_bin arm64 "$KEYEQUIV_BIN"
gate_verify_bin arm64 "$MULTICLICK_BIN"

if [ "${SYSINFO_GATE_SKIP_HOST_UNIT:-0}" != "1" ]; then
    gate_info "Running host outline arrow-key & collapse-selection unit test (si_outline_keys_test)"
    "$KEYS_BIN" >"$GATE_OUT/keys-unit-host.out" 2>&1 || {
        cat "$GATE_OUT/keys-unit-host.out" >&2
        gate_die "si_outline_keys_test failed on host"
    }
    cat "$GATE_OUT/keys-unit-host.out"

    gate_info "Running host table Return/Escape keyEquivalent unit test (si_table_keyequiv_test)"
    "$KEYEQUIV_BIN" >"$GATE_OUT/keyequiv-unit-host.out" 2>&1 || {
        cat "$GATE_OUT/keyequiv-unit-host.out" >&2
        gate_die "si_table_keyequiv_test failed on host"
    }
    cat "$GATE_OUT/keyequiv-unit-host.out"

    gate_info "Running host table modifier multi-click unit test (si_table_multiclick_test)"
    "$MULTICLICK_BIN" >"$GATE_OUT/multiclick-unit-host.out" 2>&1 || {
        cat "$GATE_OUT/multiclick-unit-host.out" >&2
        gate_die "si_table_multiclick_test failed on host"
    }
    cat "$GATE_OUT/multiclick-unit-host.out"

    gate_info "Running host model unit test (si_model_test)"
    UNIT_BIN="$GATE_OUT/si_model_test"
    xcrun clang -arch arm64 -mmacosx-version-min=11.0 -isysroot "$HOST_SDK" \
        -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations \
        -I"$GATE_ROOT/include" \
        -framework Cocoa -framework CoreAudio -framework CoreFoundation -framework CoreGraphics \
        -framework CoreWLAN -framework IOKit -framework SystemConfiguration \
        "$APP_DIR/SIHardwareModel.m" "$APP_DIR/SIIconFactory.m" "$APP_DIR/SIMainWindowController.m" \
        "$UNIT_SRC" -o "$UNIT_BIN"
    "$UNIT_BIN" >"$GATE_OUT/unit-host.out" 2>&1 || {
        cat "$GATE_OUT/unit-host.out" >&2
        gate_die "si_model_test failed on host"
    }
    cat "$GATE_OUT/unit-host.out"

    gate_info "Running host System Information --self-test"
    "$ARM64_BIN" --self-test >"$GATE_OUT/selftest-host.out" 2>"$GATE_OUT/selftest-host.err" || {
        cat "$GATE_OUT/selftest-host.out" "$GATE_OUT/selftest-host.err" >&2
        gate_die "System Information --self-test failed on host"
    }
    grep -q '^SYSINFO_SELF_TEST_RESULT=PASS FAILS=0$' "$GATE_OUT/selftest-host.out" ||
        gate_die "Host --self-test did not report PASS FAILS=0"
    grep -q '^CHECK SYSINFO_NO_RAVYNOS_OK: 1$' "$GATE_OUT/selftest-host.out" ||
        gate_die "Host --self-test overview or title contains ravynOS"
fi

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) gate_die "arm64 HVF only: refusing to boot non-arm64 VM ($GATE_ARCHES)" ;;
esac

OUTDIR="$GATE_OUT/arm64"
rm -rf "$OUTDIR"
mkdir -p "$OUTDIR"

# Preferences with a configured ComputerName: the status bar must show it
# instead of configd's localhost hostname placeholder.
PREFS_PLIST="$GATE_OUT/preferences.plist"
cat >"$PREFS_PLIST" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>System</key>
    <dict>
        <key>System</key>
        <dict>
            <key>ComputerName</key>
            <string>EdenTest</string>
        </dict>
    </dict>
</dict>
</plist>
PLIST

# Prepare a 2560x1600 @2x HiDPI desktop image (1280x800 logical points at 2x backing scale).
GATE_VM_SIZE="2560x1600" GATE_VM_HIDPI="2" gate_vm_image "$OUTDIR/img" \
    "$ARM64_BIN:/System/Applications/Utilities/System Information.app/Contents/MacOS/System Information" \
    "$ARM64_APP/Contents/Info.plist:/System/Applications/Utilities/System Information.app/Contents/Info.plist" \
    "$ARM64_APP/Contents/PkgInfo:/System/Applications/Utilities/System Information.app/Contents/PkgInfo" \
    "$ARM64_APP/Contents/Resources/system-information.svg:/System/Applications/Utilities/System Information.app/Contents/Resources/system-information.svg" \
    "$ARM64_APP/Contents/Resources/system-information-modern.svg:/System/Applications/Utilities/System Information.app/Contents/Resources/system-information-modern.svg" \
    "$ARM64_APP/Contents/Resources/system-information-classic.svg:/System/Applications/Utilities/System Information.app/Contents/Resources/system-information-classic.svg" \
    "$PREFS_PLIST:/Library/Preferences/SystemConfiguration/preferences.plist" \
    "$KEYS_BIN:/usr/local/bin/si_outline_keys_test" \
    "$KEYEQUIV_BIN:/usr/local/bin/si_table_keyequiv_test" \
    "$MULTICLICK_BIN:/usr/local/bin/si_table_multiclick_test"

gate_info "[arm64] Booting 2560x1600 @2x HiDPI EdenOS desktop VM (EDEN_QEMU_REL_MOUSE=0) to verify System Information"
EDEN_QEMU_REL_MOUSE=0 /usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" <<'PY' || gate_die "VM checks failed; see $OUTDIR"
import re
import sys
import time
from pathlib import Path

lib, out_dir = sys.argv[1:3]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

APP_BIN = "'/System/Applications/Utilities/System Information.app/Contents/MacOS/System Information'"
SW_PX = 2560.0
SH_PX = 1600.0
ROW_H_PX = 32  # 16 pt @ 2x


def is_blue_sel(rgb):
    r, g, b = rgb[:3]
    return b >= 170 and r <= 90 and (b - r) >= 90


def find_blue_rows_y(img, x=780, y0=220, y1=1280):
    return [y for y in range(y0, y1) if is_blue_sel(img.pixel(x, y))]


def row_is_selected(img, row0_top, row_idx, x=780):
    cy = row0_top + row_idx * ROW_H_PX + (ROW_H_PX // 2)
    if cy < 0 or cy >= img.height:
        return False
    return is_blue_sel(img.pixel(x, cy))


def region_has_dark_ink(img, x0, y0, x1, y1):
    for y in range(max(0, y0), min(img.height, y1), 2):
        for x in range(max(0, x0), min(img.width, x1), 2):
            r, g, b = img.pixel(x, y)[:3]
            if r < 140 and g < 140 and b < 140:
                return True
    return False


def parse_saved_report(text):
    panes = {}
    cur_title = None
    cur_lines = []
    for raw in text.splitlines():
        if raw and not raw.startswith(" ") and not raw.startswith("\t"):
            if cur_title is not None:
                panes[cur_title] = "\n".join(cur_lines)
            cur_title = raw.strip()
            cur_lines = []
        elif cur_title is not None:
            cur_lines.append(raw)
    if cur_title is not None:
        panes[cur_title] = "\n".join(cur_lines)
    return panes


with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc_ok, out_ok = vm.run("chmod +x /usr/local/bin/si_outline_keys_test /usr/local/bin/si_table_keyequiv_test /usr/local/bin/si_table_multiclick_test && HOME=/var/root /usr/local/bin/si_outline_keys_test", 30)
    Path(out_dir, "guest-si-outline-keys.out").write_text(out_ok)
    vm.check("guest_si_outline_keys_test",
             rc_ok == 0 and "CHECK SI_OUTLINE_KEYS_FAIL: 0" in out_ok,
             out_ok)

    rc_ke, out_ke = vm.run("HOME=/var/root /usr/local/bin/si_table_keyequiv_test", 30)
    Path(out_dir, "guest-si-table-keyequiv.out").write_text(out_ke)
    vm.check("guest_si_table_keyequiv_test",
             rc_ke == 0 and "CHECK SI_TABLE_KEYEQUIV_FAIL: 0" in out_ke,
             out_ke)

    rc_mc, out_mc = vm.run("HOME=/var/root /usr/local/bin/si_table_multiclick_test", 30)
    Path(out_dir, "guest-si-table-multiclick.out").write_text(out_mc)
    vm.check("guest_si_table_multiclick_test",
             rc_mc == 0 and "CHECK SI_TABLE_MULTICLICK_FAIL: 0" in out_mc,
             out_mc)

    rc, selftest = vm.run(f"HOME=/var/root {APP_BIN} --self-test", 30)
    Path(out_dir, "guest-selftest.out").write_text(selftest)
    vm.check("guest_selftest_rc", rc == 0 and "SYSINFO_SELF_TEST_RESULT=PASS FAILS=0" in selftest, selftest)
    vm.check("overview_and_title_no_ravynos",
             "CHECK SYSINFO_NO_RAVYNOS_OK: 1" in selftest and rc == 0,
             selftest)
    vm.check("model_name_and_title_readable",
             "CHECK SYSINFO_MODEL_NAME: EdenOS Virtual Machine" in selftest
             and "CHECK SYSINFO_TITLE: EdenOS Virtual Machine" in selftest,
             selftest)
    vm.check("model_identifier_short",
             "CHECK SYSINFO_MODEL_ID: EdenVM1,1" in selftest,
             selftest)
    vm.check("hardware_rows_with_real_sources",
             "CHECK SYSINFO_PROCESSORS: 1" in selftest
             and "CHECK SYSINFO_L2_CACHE: 4 MB" in selftest
             and "CHECK SYSINFO_FIRMWARE: EdenBoot BOOTAA64" in selftest,
             selftest)
    vm.check("computer_name_from_preferences",
             "CHECK SYSINFO_COMPUTER_NAME: EdenTest" in selftest,
             selftest)

    rc_s, sysctl_out = vm.run(
        "printf 'MODEL=%s\\nMEM=%s\\nCORES=%s\\n' "
        "\"$(/usr/sbin/sysctl -n hw.model 2>/dev/null)\" "
        "\"$(/usr/sbin/sysctl -n hw.memsize 2>/dev/null)\" "
        "\"$(/usr/sbin/sysctl -n hw.physicalcpu 2>/dev/null || /usr/sbin/sysctl -n hw.ncpu 2>/dev/null)\"",
        15,
    )
    Path(out_dir, "guest-sysctl.out").write_text(sysctl_out)
    kv = {}
    for ln in sysctl_out.splitlines():
        if "=" in ln:
            k, v = ln.split("=", 1)
            kv[k.strip()] = v.strip()

    vm.check("guest_sysctl_ok", rc_s == 0 and bool(kv.get("MODEL")) and bool(kv.get("MEM")) and bool(kv.get("CORES")), sysctl_out)
    if kv.get("MODEL"):
        vm.check("model_matches_sysctl", f"CHECK SYSINFO_MODEL_ID: {kv['MODEL']}" in selftest,
                 f"sysctl={kv['MODEL']} selftest={selftest}")
        vm.check("hw_model_is_edenvm", kv["MODEL"] == "EdenVM1,1",
                 f"sysctl={kv['MODEL']}")
    if kv.get("MEM"):
        vm.check("memory_reports_installed_2gb",
                 kv["MEM"] == "2147483648" and "CHECK SYSINFO_MEMORY: 2 GB" in selftest,
                 f"sysctl={kv['MEM']} selftest={selftest}")
    if kv.get("MEM"):
        hw_mem = int(kv["MEM"])
        gib = 1024 ** 3
        mib = 1024 ** 2
        if hw_mem >= gib:
            gb = hw_mem / gib
            exp_mem = f"{round(gb):.0f} GB" if abs(gb - round(gb)) < 0.05 else f"{gb:.2f} GB"
        else:
            exp_mem = f"{(hw_mem + mib // 2) // mib} MB"
        vm.check("mem_matches_sysctl", f"CHECK SYSINFO_MEMORY: {exp_mem}" in selftest,
                 f"sysctl={exp_mem} selftest={selftest}")
    if kv.get("CORES"):
        m_cores = re.search(r"CHECK SYSINFO_CORES:\s*(\d+)", selftest)
        got_cores = m_cores.group(1) if m_cores else ""
        vm.check("cores_match_sysctl", got_cores == kv["CORES"],
                 f"sysctl={kv['CORES']} got={got_cores}")

    vm.run("rm -f /var/root/*.txt /tmp/sysinfo-gui.log")
    vm.screenshot("01-desktop-before.png")

    pid = vm.start(f"HOME=/var/root {APP_BIN}", "/tmp/sysinfo-gui.log")
    vm.check("app_pid_started", pid > 0, f"pid={pid}")

    def sysinfo_window_visible(img):
        if img.width != 2560 or img.height != 1600:
            return False
        rr, rg, rb = img.mean_rgb(bbox=(1400, 700, 1700, 900))
        if not (rr >= 242 and rg >= 242 and rb >= 242):
            return False
        sr, sg, sb = img.mean_rgb(bbox=(600, 600, 800, 800))
        if not (sr >= 225 and sg >= 225 and sb >= 225):
            return False
        return len(find_blue_rows_y(img)) >= 20

    shown = vm.wait_screen("02-sysinfo-window-2x.png", sysinfo_window_visible, timeout=45.0)
    time.sleep(0.8)
    init_img = vm.screenshot("02b-sysinfo-settled.png")
    vm.check("sysinfo_window_rendered_2x",
             shown and sysinfo_window_visible(init_img),
             f"shown={shown} size={init_img.width}x{init_img.height}")

    blues0 = find_blue_rows_y(init_img)
    row0_top = blues0[0] if blues0 else 330

    def click_row(row_idx):
        cy = row0_top + row_idx * ROW_H_PX + (ROW_H_PX // 2)
        vm.qmp.click(700.0, float(cy), sw=SW_PX, sh=SH_PX)

    # 0. Menu bar verification: System Information publishes its own NSMenu tree
    #    (System Information, File, Edit, Window, Help -- no fabricated View menu).
    click_row(0)
    have_sui_menus = vm.wait_until(
        lambda: "menubar[1]=System Information " in vm.read("/tmp/systemuiserver.ready"),
        timeout=15.0,
    )
    sui_ready = vm.read("/tmp/systemuiserver.ready")
    Path(out_dir, "systemuiserver-ready.txt").write_text(sui_ready)
    mb_titles = [
        m.group(1)
        for m in re.finditer(r"^menubar\[\d+\]=(.+?)\s+cx=\d+", sui_ready, re.MULTILINE)
    ]
    expected_mb = ["EdenOS", "System Information", "File", "Edit", "Window", "Help"]
    m_file_mb = re.search(r"^menubar\[2\]=File\s+cx=(\d+)\s+cy=(\d+)", sui_ready, re.MULTILINE)
    file_menu_opened = False
    if m_file_mb:
        vm.qmp.click(float(m_file_mb.group(1)), float(m_file_mb.group(2)), sw=1280.0, sh=800.0)
        file_menu_opened = vm.wait_until(
            lambda: " menu=2 " in vm.read("/tmp/systemuiserver.ready"), timeout=5.0
        )
        vm.screenshot("02c-sysinfo-file-menu.png")
        vm.qmp.tap_key("esc")
        vm.wait_until(
            lambda: " menu=-1 " in vm.read("/tmp/systemuiserver.ready"), timeout=5.0
        )
    vm.check(
        "menubar_shows_sysinfo_menus",
        have_sui_menus and mb_titles == expected_mb and file_menu_opened,
        f"titles={mb_titles} file_open={file_menu_opened}",
    )

    # 1. Arrow-key navigation: click row 0 (Hardware), Down -> row 1, Up -> row 0,
    #    Left -> collapse Hardware (52 -> 27 rows, lower sidebar rows 27..28 become blank),
    #    Right -> expand Hardware (rows 27..28 regain text ink).
    click_row(0)
    time.sleep(0.25)
    vm.qmp.tap_key("down")
    time.sleep(0.35)
    img_down = vm.screenshot("03-arrow-down.png")
    down_ok = row_is_selected(img_down, row0_top, 1) and not row_is_selected(img_down, row0_top, 0)
    vm.check("arrow_down_moves_selection", down_ok, f"row0_top={row0_top}")

    vm.qmp.tap_key("up")
    time.sleep(0.35)
    img_up = vm.screenshot("04-arrow-up.png")
    up_ok = row_is_selected(img_up, row0_top, 0) and not row_is_selected(img_up, row0_top, 1)
    vm.check("arrow_up_moves_selection", up_ok, f"row0_top={row0_top}")

    expanded_bottom_ink = region_has_dark_ink(
        img_up, 590, row0_top + 28 * ROW_H_PX + 6, 830, row0_top + 29 * ROW_H_PX - 4
    )
    vm.qmp.tap_key("left")
    time.sleep(0.4)
    img_left = vm.screenshot("05-arrow-left-collapse.png")
    collapsed_bottom_blank = not region_has_dark_ink(
        img_left, 590, row0_top + 28 * ROW_H_PX + 6, 830, row0_top + 29 * ROW_H_PX - 4
    )
    vm.check("arrow_left_collapses_group",
             expanded_bottom_ink and collapsed_bottom_blank,
             f"expanded_ink={expanded_bottom_ink} collapsed_blank={collapsed_bottom_blank}")

    vm.qmp.tap_key("right")
    time.sleep(0.4)
    img_right = vm.screenshot("06-arrow-right-expand.png")
    reexpanded_ink = region_has_dark_ink(
        img_right, 590, row0_top + 28 * ROW_H_PX + 6, 830, row0_top + 29 * ROW_H_PX - 4
    )
    vm.check("arrow_right_expands_group", reexpanded_ink, f"reexpanded_ink={reexpanded_ink}")

    # 2. Mouse wheel scrolling over the expanded 53-row sidebar:
    #    Row 0 is currently selected at row0_top. Scrolling the sidebar down moves row 0's
    #    blue highlight out of row0_top, and scrolling back up restores it.
    vm.qmp.move_abs(700.0, float(row0_top + 320), sw=SW_PX, sh=SH_PX)
    time.sleep(0.15)
    for _ in range(8):
        vm.qmp.send_events([
            {"type": "btn", "data": {"button": "wheel-up", "down": True}},
            {"type": "btn", "data": {"button": "wheel-up", "down": False}},
        ])
        time.sleep(0.03)
    time.sleep(0.35)
    img_scroll = vm.screenshot("07-wheel-scrolled.png")
    used_btn = "wheel-up"
    if row_is_selected(img_scroll, row0_top, 0):
        for _ in range(8):
            vm.qmp.send_events([
                {"type": "btn", "data": {"button": "wheel-down", "down": True}},
                {"type": "btn", "data": {"button": "wheel-down", "down": False}},
            ])
            time.sleep(0.03)
        time.sleep(0.35)
        img_scroll = vm.screenshot("07b-wheel-scrolled-down.png")
        used_btn = "wheel-down"
    scrolled_ok = not row_is_selected(img_scroll, row0_top, 0)
    vm.check("mouse_wheel_scrolls_sidebar", scrolled_ok, f"btn={used_btn}")

    # Scroll back to the top of the sidebar
    rev_btn = "wheel-down" if used_btn == "wheel-up" else "wheel-up"
    for _ in range(12):
        vm.qmp.send_events([
            {"type": "btn", "data": {"button": rev_btn, "down": True}},
            {"type": "btn", "data": {"button": rev_btn, "down": False}},
        ])
        time.sleep(0.025)
    time.sleep(0.3)

    # 3. Click every row in the sidebar (all 53 rows: 26 Hardware + 6 Network + 21 Software):
    #    Pass A: Hardware + all 25 Hardware children (rows 0..25 while Hardware is expanded).
    for r in range(26):
        click_row(r)
    time.sleep(0.25)
    img_hw_end = vm.screenshot("08-clicked-hw-rows.png")
    hw_rows_ok = row_is_selected(img_hw_end, row0_top, 25)

    #    Pass B: Collapse Hardware (click row 0 + Left arrow) so Network (1..6) and
    #    Software (7..27) all fit on screen (rows 1..27 = 27 rows), and click every one.
    click_row(0)
    time.sleep(0.2)
    vm.qmp.tap_key("left")
    time.sleep(0.3)
    for r in range(1, 28):
        click_row(r)
    time.sleep(0.3)
    img_sw_end = vm.screenshot("09-clicked-all-53-rows.png")
    sw_end_blank_below = not region_has_dark_ink(
        img_sw_end, 590, row0_top + 28 * ROW_H_PX + 6, 830, row0_top + 29 * ROW_H_PX - 4
    )
    sw_rows_ok = row_is_selected(img_sw_end, row0_top, 27) and sw_end_blank_below
    vm.check("clicked_every_sidebar_row_53",
             hw_rows_ok and sw_rows_ok,
             f"hw_last={hw_rows_ok} sw_last_selected={row_is_selected(img_sw_end, row0_top, 27)} collapsed={sw_end_blank_below}")

    # 3b. Mouse wheel scrolling over the right detail pane (EDEN_QEMU_REL_MOUSE=0):
    #     While Hardware is collapsed, row 15 is Software -> Frameworks (60+ frameworks,
    #     overflowing the 477 pt detail pane). Scroll over the detail pane and verify it moves.
    click_row(15)
    time.sleep(0.35)
    img_det_before = vm.screenshot("09b-detail-before-scroll.png")
    detail_bbox = (880, 350, 1950, 1250)
    vm.qmp.move_abs(1400.0, 700.0, sw=SW_PX, sh=SH_PX)
    time.sleep(0.15)
    for _ in range(10):
        vm.qmp.send_events([
            {"type": "btn", "data": {"button": used_btn, "down": True}},
            {"type": "btn", "data": {"button": used_btn, "down": False}},
        ])
        time.sleep(0.03)
    time.sleep(0.35)
    img_det_after = vm.screenshot("09c-detail-after-scroll.png")
    crc_before = img_det_before.crc32(bbox=detail_bbox)
    crc_after = img_det_after.crc32(bbox=detail_bbox)
    if crc_before == crc_after:
        alt_btn = "wheel-down" if used_btn == "wheel-up" else "wheel-up"
        for _ in range(10):
            vm.qmp.send_events([
                {"type": "btn", "data": {"button": alt_btn, "down": True}},
                {"type": "btn", "data": {"button": alt_btn, "down": False}},
            ])
            time.sleep(0.03)
        time.sleep(0.35)
        img_det_after = vm.screenshot("09d-detail-after-scroll-alt.png")
        crc_after = img_det_after.crc32(bbox=detail_bbox)
    vm.check("mouse_wheel_scrolls_detail_pane",
             crc_before != crc_after,
             f"crc_before=0x{crc_before:08x} crc_after=0x{crc_after:08x}")

    # 3c. Theme change with Hardware collapsed and Firewall (row 2) selected must preserve
    #     both Hardware's collapsed state and Firewall's selection (not jumping to Apple Pay/Hardware).
    click_row(2)
    time.sleep(0.3)
    m_theme = re.search(r"theme_cx=(\d+)\s+clock_cx=\d+\s+cy=(\d+)", sui_ready)
    theme_preserved_ok = False
    if m_theme:
        tcx, tcy = float(m_theme.group(1)), float(m_theme.group(2))
        vm.qmp.click(tcx, tcy, sw=1280.0, sh=800.0)
        vm.wait_until(lambda: " dark=1 " in vm.read("/tmp/systemuiserver.ready"), timeout=5.0)
        time.sleep(0.4)
        vm.qmp.click(tcx, tcy, sw=1280.0, sh=800.0)
        vm.wait_until(lambda: " dark=0 " in vm.read("/tmp/systemuiserver.ready"), timeout=5.0)
        time.sleep(0.5)
        img_theme = vm.screenshot("09e-theme-toggle-collapsed.png")
        still_collapsed = not region_has_dark_ink(
            img_theme, 590, row0_top + 28 * ROW_H_PX + 6, 830, row0_top + 29 * ROW_H_PX - 4
        )
        theme_preserved_ok = (
            still_collapsed
            and row_is_selected(img_theme, row0_top, 2)
            and not row_is_selected(img_theme, row0_top, 3)
            and not row_is_selected(img_theme, row0_top, 0)
        )
    vm.check("theme_change_preserves_collapsed_selection", theme_preserved_ok,
             f"theme_btn={bool(m_theme)} ok={theme_preserved_ok}")

    # 3d. Expanding & collapsing Hardware above selected Firewall via its disclosure triangle
    #     moves selection with Firewall (row 2 -> row 27 -> row 2, never Sync Services).
    blue_xs = [x for x in range(500, 620) if is_blue_sel(init_img.pixel(x, row0_top + (ROW_H_PX // 2)))]
    disc_x = float((blue_xs[0] if blue_xs else 530) + 18)
    disc_y = float(row0_top + (ROW_H_PX // 2))
    vm.qmp.click(disc_x, disc_y, sw=SW_PX, sh=SH_PX)
    time.sleep(0.45)
    img_exp_above = vm.screenshot("09f-expand-above-firewall.png")
    exp_follows_fw = row_is_selected(img_exp_above, row0_top, 27) and not row_is_selected(img_exp_above, row0_top, 2)
    vm.qmp.click(disc_x, disc_y, sw=SW_PX, sh=SH_PX)
    time.sleep(0.45)
    img_col_above = vm.screenshot("09g-collapse-above-firewall.png")
    col_follows_fw = row_is_selected(img_col_above, row0_top, 2) and not row_is_selected(img_col_above, row0_top, 27)
    vm.check("collapse_above_follows_selected_item",
             exp_follows_fw and col_follows_fw,
             f"disc_x={disc_x} exp_row27={exp_follows_fw} col_row2={col_follows_fw}")

    # Restore initial Hardware Overview state for final 2x screenshot
    click_row(0)
    time.sleep(0.2)
    vm.qmp.tap_key("right")
    time.sleep(0.35)
    final_img = vm.screenshot("sysinfo-2x-final.png")

    # 4. Save the full report via File -> Save As Text... (Cmd+S -> W10PANEL -> Return/Save)
    vm.qmp.chord(["meta_l"], "s")
    have_panel = vm.wait_until(
        lambda: "W10PANEL kind=save" in vm.read("/tmp/sysinfo-gui.log"), timeout=10.0
    )
    if have_panel:
        gui_log_now = vm.read("/tmp/sysinfo-gui.log")
        m_ok = re.search(r"W10PANEL kind=save [^\n]*ok=(\d+),(\d+)", gui_log_now)
        if m_ok:
            # W10PANEL logs logical screen coordinates (1280x800)
            vm.qmp.click(float(m_ok.group(1)), float(m_ok.group(2)), sw=1280.0, sh=800.0)
        else:
            vm.qmp.press_return()
    else:
        vm.qmp.press_return()

    saved_ok = vm.wait_until(
        lambda: vm.run("ls /var/root/*.txt >/dev/null 2>&1")[0] == 0, timeout=10.0
    )
    _, saved_report = vm.run("cat /var/root/*.txt 2>/dev/null", 15)
    Path(out_dir, "saved-report.txt").write_text(saved_report)
    vm.check("save_report_as_text",
             saved_ok and "Hardware Overview:" in saved_report and "System Software Overview:" in saved_report,
             f"saved_ok={saved_ok} bytes={len(saved_report)}")
    vm.check("saved_report_identity_without_ravynos",
             "ravynOS" not in saved_report
             and "Model Name: EdenOS Virtual Machine" in saved_report
             and "Model Identifier: EdenVM1,1" in saved_report
             and "Number of Processors: 1" in saved_report
             and "L2 Cache (per Core): 4 MB" in saved_report
             and "System Firmware Version: EdenBoot BOOTAA64" in saved_report,
             saved_report.splitlines()[0:14])

    # 5. Verify Storage vs `mount`, SATA (8086:2922) & Ethernet (1af4:1000) vs PCI,
    #    Graphics model & UI Looks like (1280 x 800 points vs 2560 x 1600 pixels),
    #    and clean relevant-only pane data.
    panes = parse_saved_report(saved_report)
    rc_m, mount_out = vm.run("mount", 10)
    Path(out_dir, "guest-mount.out").write_text(mount_out)
    root_src = ""
    for mln in mount_out.splitlines():
        parts = mln.split()
        if len(parts) >= 3 and parts[1] == "on" and parts[2] == "/":
            root_src = parts[0]
            break
    root_bsd = root_src[5:] if root_src.startswith("/dev/") else root_src
    storage_body = panes.get("Storage", "")
    vm.check("storage_matches_mount",
             bool(root_bsd) and "Mount Point: /" in storage_body and f"BSD Name: {root_bsd}" in storage_body,
             f"mount_root={root_src!r} storage={storage_body.strip()!r}")

    pci_body = panes.get("PCI", "").lower()
    sata_body = panes.get("SATA/SATA Express", "").lower()
    eth_body = panes.get("Ethernet Cards", "").lower()
    pci_has_ahci = ("0x8086" in pci_body and "0x2922" in pci_body)
    sata_has_ahci = ("0x8086" in sata_body and "0x2922" in sata_body)
    vm.check("sata_agrees_with_pci",
             pci_has_ahci and sata_has_ahci,
             f"pci_ahci={pci_has_ahci} sata_ahci={sata_has_ahci}")

    pci_has_vnet = ("0x1af4" in pci_body and "0x1000" in pci_body)
    eth_has_vnet = ("0x1af4" in eth_body and "0x1000" in eth_body)
    vm.check("ethernet_agrees_with_pci",
             pci_has_vnet and eth_has_vnet,
             f"pci_vnet={pci_has_vnet} eth_vnet={eth_has_vnet}")

    gfx_body = panes.get("Graphics/Displays", "")
    vm.check("graphics_no_iopcidevice",
             bool(gfx_body) and "IOPCIDevice" not in gfx_body and "Chipset Model:" in gfx_body,
             gfx_body.strip())
    vm.check("graphics_ui_size_points_and_pixels",
             "Resolution: 2560 x 1600" in gfx_body and "UI Looks like: 1280 x 800" in gfx_body,
             gfx_body.strip())

    wwan_body = panes.get("WWAN", "")
    apay_body = panes.get("Apple Pay", "")
    fw_body = panes.get("Firewall", "")
    pwr_body = panes.get("Power", "")
    ctrl_body = panes.get("Controller", "")
    relevant_ok = (
        "IOSerialBSDClient" not in wwan_body
        and "AppleSEPManager" not in apay_body
        and "AppleMesaSEPDriver" not in apay_body
        and "/etc/pf.conf" not in fw_body
        and "AC Power" not in pwr_body
        and "No iBridge" not in ctrl_body
        and "were found" not in ctrl_body
    )
    vm.check("relevant_data_only_panes",
             relevant_ok,
             f"wwan={wwan_body.strip()!r} fw={fw_body.strip()!r} pwr={pwr_body.strip()!r} ctrl={ctrl_body.strip()!r}")
    vm.check("no_in_ioregistry_in_report",
             "in IORegistry" not in saved_report,
             f"occurrences={saved_report.count('in IORegistry')}")

    _, fw_count_str = vm.run("ls -1d /System/Library/Frameworks/*.framework 2>/dev/null | wc -l", 10)
    guest_fw_count = int(fw_count_str.strip() or "0")
    fw_pane_body = panes.get("Frameworks", "")
    report_fw_count = sum(
        1 for ln in fw_pane_body.splitlines()
        if ln.strip() and not ln.strip().startswith("Frameworks:") and ": /System/Library/Frameworks/" in ln
    )
    vm.check("frameworks_not_truncated_at_60",
             guest_fw_count > 60 and report_fw_count == guest_fw_count,
             f"guest_fw={guest_fw_count} report_fw={report_fw_count}")

    rc_alive, _ = vm.run(f"kill -0 {pid} 2>/dev/null", 10)
    vm.check("app_alive", rc_alive == 0, f"pid={pid}")

    app_log = vm.read("/tmp/sysinfo-gui.log")
    Path(out_dir, "guest-gui.log").write_text(app_log)

rc_end = vm.finish()
print(f"CHECK SYSINFO_VM_SCREENSHOT: {out_dir}/pngs/sysinfo-2x-final.png")
sys.exit(rc_end)
PY

echo "CHECK SYSINFO_GATE_PASS: 1"
gate_info "APP-SYSINFO-HARDWARE gate PASSED (screenshot: $OUTDIR/pngs/sysinfo-2x-final.png)"
