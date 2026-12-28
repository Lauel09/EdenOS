#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: EdenOS Contributors
# Contributor email: contributors@edenos.org
# Year: 2026
#
# HB-SUI-menubar-theme-gate.sh -- arm64 live desktop gate for issue #186 item 1:
# switching Light <-> Dark without clicking must keep the logo, app menu titles,
# status icons and clock readable on every switch; every menu and popover must
# open and close in both themes, and an outside click in the menu bar closes a
# popover.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "SUI-MENUBAR-THEME" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/systemuiserver/sui_live_theme_probe.c"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

compile_probe() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    case "$_arch" in
        arm64) _target="aarch64-apple-darwin"; _extra="" ;;
        amd64) _target="x86_64-apple-darwin"
               _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma" ;;
    esac
    # shellcheck disable=SC2086
    "$GATE_TC/usr/bin/clang" -target "$_target" $_extra -O2 -Wall -Wextra \
        -Wno-nullability-completeness -mmacosx-version-min=10.15 --sysroot="$EDEN_SDK" \
        --ld-path="$GATE_TC/usr/bin/ld64" -I"$GATE_ROOT/CoreServices/SkyLightServer" \
        -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$EDEN_SYSROOT/usr/include" -isystem "$EDEN_SDK/usr/include" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" -L"$EDEN_SDK/usr/lib/system" \
        "$PROBE_SRC" -framework SkyLight -framework CoreFoundation -lSystem \
        -o "$_out/sui-live-theme-probe"
    chmod 755 "$_out/sui-live-theme-probe"
    gate_verify_bin "$_arch" "$_out/sui-live-theme-probe" >/dev/null
    echo "OK [$_arch] compiled theme toggle probe"
}

for _a in $GATE_ARCHES; do
    compile_probe "$_a"
done

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) echo "OK [amd64] compile-only per arm64 HVF rule"; exit 0 ;;
esac

OUTDIR="$GATE_OUT/arm64"
GATE_VM_SIZE=1920x1080 GATE_VM_HIDPI=1 \
    gate_vm_image "$OUTDIR/img" "$OUTDIR/sui-live-theme-probe:/usr/local/bin/sui-live-theme-probe"

/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$GATE_ROOT/tools/tests/desktop-e2e" "$OUTDIR" <<'PYEOF'
import re
import statistics
import sys
import time

sys.path.insert(0, sys.argv[1])
sys.path.insert(0, sys.argv[2])
from eden_vm import EdenVM
from png_verify import load_png

OUT = sys.argv[3]
SW, SH = 1920, 1080


def lum(p):
    return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]


def ink_stats(img, box):
    x0, y0, x1, y1 = box
    vals = []
    for y in range(y0, y1):
        for x in range(x0, x1):
            vals.append(lum(img.pixel(x, y)))
    vals.sort()
    bg = statistics.median(vals)
    lo = vals[int(len(vals) * 0.02)]
    hi = vals[int(len(vals) * 0.98)]
    return bg, lo, hi


def check_bar(vm, img, dark, key):
    regions = {
        "logo": (6, 0, 44, 30),
        "titles": (44, 0, 350, 30),
        "icons": (1694, 0, 1806, 30),
        "clock": (1806, 0, 1914, 30),
    }
    ok = True
    parts = []
    for name, box in regions.items():
        bg, lo, hi = ink_stats(img, box)
        contrast = (hi - bg) if dark else (bg - lo)
        good = contrast >= 80.0 and ((bg < 110.0) if dark else (bg > 150.0))
        ok = ok and good
        parts.append(f"{name}=bg{bg:.0f}/ink{hi if dark else lo:.0f}/c{contrast:.0f}")
    vm.check(key, ok, " ".join(parts))


def parse_ready(text):
    d = {}
    for key in ("popover", "menu", "submenu", "hover_builtin"):
        m = re.search(key + r"=(-?\d+)", text)
        d[key] = int(m.group(1)) if m else -1
    d["dark"] = " dark=1 " in text
    d["titles"] = [
        (int(m.group(1)), m.group(2), int(m.group(3)), int(m.group(4)))
        for m in re.finditer(
            r"menubar\[(\d+)\]=(\S+) cx=(-?\d+) cy=(\d+) x=(-?\d+) w=(-?\d+)", text
        )
    ]
    for m in re.finditer(r"(sound|net|theme|clock)_cx=(-?\d+)", text):
        d[m.group(1)] = int(m.group(2))
    m = re.search(r"cy=(\d+)", text)
    d["cy"] = int(m.group(1)) if m else 15
    return d


with EdenVM(f"{OUT}/img", OUT) as vm:
    def ready():
        txt = vm.run("cat /tmp/systemuiserver.ready")[1]
        return parse_ready(txt), txt

    def wait_state(pred, timeout=4.0):
        end = time.monotonic() + timeout
        while True:
            st, txt = ready()
            if pred(st):
                return True, st, txt
            if time.monotonic() >= end:
                return False, st, txt
            time.sleep(0.08)

    def click(x, y, wait=0.12):
        vm.qmp.click(x, y, sw=SW, sh=SH)
        time.sleep(wait)

    def press_esc(wait=0.12):
        vm.qmp.press_esc()
        time.sleep(wait)

    # Launch Atlas from the Dock so the left menu bar has the logo and real app menus.
    click(866, 1032, 0.0)
    ok, st, _ = wait_state(lambda s: len(s["titles"]) >= 6 and s["titles"][1][1] == "Atlas", 8.0)
    vm.check("atlas_menu_titles", ok, f"titles={[t[1] for t in st['titles']]}")

    def set_theme(dark):
        rc, out = vm.run(f"/usr/local/bin/sui-live-theme-probe {1 if dark else 0} 0", 15)
        ok, st, txt = wait_state(lambda s: s["dark"] == bool(dark), 4.0)
        time.sleep(0.30)
        return rc == 0 and ok, st, txt

    # Switch Light <-> Dark 20 times without clicking; every bar element must be readable at once.
    set_theme(False)
    for i in range(20):
        dark = (i % 2 == 0)
        ok, st, txt = set_theme(dark)
        img = vm.screenshot(f"toggle-{i:02d}-{'dark' if dark else 'light'}")
        check_bar(vm, img, dark, f"menubar_toggle_{i:02d}")
        vm.check(f"toggle_{i:02d}_ready", ok and st["dark"] == dark, txt.split("\n")[0][:80])

    for dark in (True, False):
        theme = "dark" if dark else "light"
        ok, st, _ = set_theme(dark)
        vm.check(f"{theme}_theme_ready", ok and st["dark"] == dark, theme)
        base = vm.screenshot(f"{theme}-base")
        check_bar(vm, base, dark, f"{theme}_base_bar")

        for kind, coord_key, pop in (("sound", "sound", 1), ("network", "net", 2),
                                     ("appearance", "theme", 3), ("clock", "clock", 4)):
            click(st[coord_key], st["cy"])
            opened, st_o, _ = wait_state(lambda s, p=pop: s["popover"] == p, 3.0)
            press_esc()
            closed, st_c, _ = wait_state(
                lambda s: s["popover"] == 0 and s["menu"] == -1 and s["submenu"] == -1, 3.0
            )
            time.sleep(0.15)
            after = vm.screenshot(f"{theme}-popover-{kind}-closed")
            diff = after.diff_ratio(load_png(f"{OUT}/pngs/{theme}-base.png"), (1380, 40, 1920, 700), step=3)
            vm.check(f"{theme}_popover_{kind}_open_close", opened and closed and diff["diff_ratio"] < 0.001,
                     f"open={opened} close={closed} ghost={diff['diff_ratio']}")

        # Clicking the empty menu bar closes an open popover.
        click(st["sound"], st["cy"])
        wait_state(lambda s: s["popover"] == 1, 3.0)
        click(600, 15)
        ok_empty, st_e, _ = wait_state(lambda s: s["popover"] == 0 and s["menu"] == -1, 3.0)
        vm.check(f"{theme}_popover_empty_menubar_dismiss", ok_empty, f"popover={st_e['popover']}")

        for idx, title, cx, cy in st["titles"]:
            click(cx, cy)
            opened, _, _ = wait_state(lambda s, i=idx: s["menu"] == i, 3.0)
            press_esc()
            closed, _, _ = wait_state(lambda s: s["menu"] == -1 and s["submenu"] == -1, 3.0)
            time.sleep(0.15)
            after = vm.screenshot(f"{theme}-menu-{idx}-{title}-closed")
            diff = after.diff_ratio(load_png(f"{OUT}/pngs/{theme}-base.png"), (0, 30, 620, 720), step=3)
            vm.check(f"{theme}_menu_{idx}_{title}_open_close", opened and closed and diff["diff_ratio"] < 0.001,
                     f"open={opened} close={closed} ghost={diff['diff_ratio']}")

        # Open and close the Recent Items submenu.
        if st["titles"]:
            idx, title, cx, cy = st["titles"][0]
            click(cx, cy)
            wait_state(lambda s: s["menu"] == 0, 3.0)
            log_txt = vm.run("tail -n 8 /tmp/systemuiserver.log")[1]
            m = re.search(r"opened menu idx=0 title='EdenOS' rect=\((-?\d+),(-?\d+) (\d+)x(\d+)\)", log_txt)
            if m:
                rx, ry, rw = int(m.group(1)), int(m.group(2)), int(m.group(3))
                click(rx + rw // 2, ry + 5 + 24 + 11 + 24 + 12)
                sub_open, st_s, _ = wait_state(lambda s: s["submenu"] >= 0, 3.0)
                press_esc()
                sub_closed, st_sc, _ = wait_state(lambda s: s["submenu"] == -1 and s["menu"] == 0, 3.0)
                press_esc()
                top_closed, _, _ = wait_state(lambda s: s["menu"] == -1, 3.0)
                vm.check(f"{theme}_submenu_Recent_Items_open_close",
                         sub_open and sub_closed and top_closed,
                         f"sub={st_s['submenu']} after={st_sc['submenu']}/{st_sc['menu']}")
            else:
                vm.check(f"{theme}_submenu_Recent_Items_open_close", False, "menu rect missing")
    sys.exit(vm.finish())
PYEOF
gate_info "HB-SUI-MENUBAR-THEME-PASS"
