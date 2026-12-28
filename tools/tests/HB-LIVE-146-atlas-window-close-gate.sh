#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-LIVE-146-atlas-window-close-gate.sh -- Live arm64 HVF regression gate for
# #146: Atlas opens and closes 20 windows in one process without crashing, and
# a Dock click with no window open reopens a window in that same process.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "LIVE-146-ATLAS-CLOSE" "$@"

if [ "$GATE_ARCH_MODE" != "arm64" ] && [ "$GATE_HOST_ONLY" -eq 0 ]; then
    gate_die "Live #146 gate supports --arch arm64 only (got $GATE_ARCH_MODE)"
fi

FAILS=0
check() {
    key="$1"
    val="$2"
    printf 'CHECK %s: %s\n' "$key" "$val"
    case "$val" in
        FAIL*) FAILS=$((FAILS + 1)) ;;
    esac
}

ROOT="$GATE_ROOT"
EFFECT_SRC="$ROOT/Frameworks/AppKit/NSVisualEffectView.m"

# 1. Source guard for the root cause: never schedule a delayed visual-effect
# refresh on an old window that AppKit is already deallocating.
if grep -q '_isDeallocating' "$EFFECT_SRC" && \
   grep -q 'oldWindow _isDeallocating' "$EFFECT_SRC"; then
    check "source-dealloc-guard" "PASS"
else
    check "source-dealloc-guard" "FAIL"
fi

# 2. Binary hygiene on both requested architectures where present.
for arch in $GATE_ARCHES; do
    gate_arch_vars "$arch"
    _appkit="$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    _atlas="$EDEN_SYSROOT/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas"
    if [ -f "$_appkit" ] && [ -f "$_atlas" ]; then
        gate_verify_bin "$arch" "$_appkit" || check "verify-bin-$arch-appkit" "FAIL"
        gate_verify_bin "$arch" "$_atlas" || check "verify-bin-$arch-atlas" "FAIL"
    fi
done

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    [ "$FAILS" -eq 0 ] || gate_die "LIVE-146 host checks failed"
    echo "PASS: HB-LIVE-146-atlas-window-close-gate --host-only (FAILS=0)"
    exit 0
fi

gate_arch_vars "arm64"
WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/hb-live146.XXXXXX")
IMG_DIR="$WORKDIR/img"
SERIAL_LOG="$WORKDIR/serial.log"
QMP_PREFIX="$WORKDIR/qmp"
cleanup() {
    rm -rf "$WORKDIR"
}
trap cleanup EXIT INT TERM
mkdir -p "$IMG_DIR"
mkfifo "${QMP_PREFIX}.in" "${QMP_PREFIX}.out"

gate_info "Booting arm64 HVF VM via eden-desktop.sh for 20 Atlas window close cycles + same-PID Dock reopen"
set +e
python3 - "$ROOT" "$EDEN_SYSROOT" "$IMG_DIR" "$SERIAL_LOG" "$QMP_PREFIX" <<'PYEOF'
import os
import re
import subprocess
import sys
import time

root, sysroot_dir, img_dir, serial_log, qmp_prefix = sys.argv[1:6]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

SW, SH = 1280.0, 800.0
vm_env = os.environ.copy()
vm_env["EDEN_SYSROOT_ARM64"] = sysroot_dir
vm_cmd = [
    "sh", os.path.join(root, "tools", "qemu", "eden-desktop.sh"),
    "--arch", "arm64", "--autologin", "--headless",
    "--preset", "1280x800", "--hidpi", "1", "--no-audio",
    "--img-dir", img_dir, "--qmp", f"pipe:{qmp_prefix}",
    "--serial-log", serial_log,
]
proc = subprocess.Popen(vm_cmd, env=vm_env, stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL)

def read_serial():
    if not os.path.exists(serial_log):
        return ""
    with open(serial_log, "r", errors="replace") as f:
        return f.read()

def wait_for(pattern, timeout=60.0, start_pos=0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        txt = read_serial()
        m = re.search(pattern, txt[start_pos:])
        if m:
            return m, txt[start_pos:]
        if proc.poll() is not None:
            return None, txt[start_pos:]
        time.sleep(0.25)
    return None, read_serial()[start_pos:]

def report(key, ok, detail=""):
    status = "PASS" if ok else "FAIL"
    print(f"CHECK {key}: {status}" + (f" ({detail})" if detail else ""), flush=True)
    return ok

all_ok = True
q = None
try:
    q = QMPDriver.connect_pipe(qmp_prefix)
    m_boot, _ = wait_for(r"W6SKY 30263 create wid=\d+ bounds=0,(\d+),(\d+),(\d+)", timeout=80.0)
    if not report("desktop-boot", m_boot is not None):
        sys.exit(1)
    ty = int(m_boot.group(1))
    tw = int(m_boot.group(2))
    th = int(m_boot.group(3))
    term_x = 100
    term_y = ty + th - 100
    time.sleep(2.0)

    def console_capture(cmd, tag, timeout=30.0):
        line = (f"echo LIVE146_{tag}_B > /dev/console; ( {cmd} ) > /dev/console 2>&1; "
                f"echo LIVE146_{tag}_E > /dev/console\n")
        for attempt in range(2):
            q.click(term_x, term_y, sw=SW, sh=SH)
            time.sleep(0.9)
            mark = len(read_serial())
            # Leading spaces absorb any keys lost while focus is settling.
            q.type_text("          " + line)
            m, txt = wait_for(rf"LIVE146_{tag}_B[\s\S]*?LIVE146_{tag}_E",
                              timeout=timeout, start_pos=mark)
            if m:
                return txt
            time.sleep(0.5)
        print(f"--- CAPTURE {tag} TIMEOUT (term={term_x},{term_y}) ---", flush=True)
        print(read_serial()[mark:][-600:], flush=True)
        return ""

    def parse_state(txt):
        tiles = {}
        for tm in re.finditer(
            r"tile\[\d+\]=([^\s]+)\s+cx=(-?\d+)\s+cy=(-?\d+)\s+running=(\d+)\s+min=(\d+)\s+"
            r"badge=(\S*)\s+pinned=(\d+)\s+scale=[0-9.]+\s+icon_src=(\d+)\s+"
            r"pid=(\d+)\s+wid=(\d+)\s+wids=(\d+)", txt):
            tiles[tm.group(1)] = {
                "cx": int(tm.group(2)), "cy": int(tm.group(3)),
                "running": int(tm.group(4)), "pid": int(tm.group(9)),
                "wid": int(tm.group(10)), "wids": int(tm.group(11)),
            }
        pids = []
        for ln in txt.splitlines():
            parts = ln.strip().split(None, 2)
            if len(parts) < 3 or not parts[0].isdigit():
                continue
            base = os.path.basename(parts[2].strip()).lower()
            if base in ("atlas", "filer"):
                pids.append(int(parts[0]))
        return tiles, sorted(set(pids))

    dock_txt = ""
    tiles = {}
    atlas = None
    deadline = time.time() + 25.0
    while time.time() < deadline:
        dock_txt = console_capture("cat /tmp/dock.ready 2>/dev/null", "DOCK", timeout=30.0)
        tiles, _ = parse_state(dock_txt)
        atlas = tiles.get("Atlas")
        if atlas is not None:
            break
        time.sleep(0.5)
    if not report("dock-tile", atlas is not None, f"tile={atlas}"):
        print("--- DOCK CAPTURE ---", flush=True)
        print(dock_txt[-2000:], flush=True)
        sys.exit(1)
    atlas_cx, atlas_cy = atlas["cx"], atlas["cy"]

    def wait_no_atlas_window():
        deadline = time.time() + 4.0
        while time.time() < deadline:
            txt = console_capture("cat /tmp/dock.ready; echo ---PS---; ps -axo pid,stat,comm",
                                  "STATE")
            tiles, pids = parse_state(txt)
            info = tiles.get("Atlas", {})
            if info and info.get("wids", -1) == 0 and info.get("wid", -1) == 0:
                return info, pids
            time.sleep(0.25)
        tiles, pids = parse_state(txt)
        return tiles.get("Atlas", {}), pids

    # Cycle 1 launches Atlas by clicking its Dock icon; every later cycle
    # reopens from the previous close with another Dock click.
    orig_pid = 0
    cycles_ok = 0
    for i in range(1, 21):
        mark = len(read_serial())
        q.click(atlas_cx, atlas_cy, sw=SW, sh=SH)
        m_open, txt = wait_for(r"W7SKY set_title wid=(\d+) titled=0 title=Atlas(?:\r?\n| b)",
                               timeout=8.0, start_pos=mark)
        if not m_open:
            # Occasionally a Dock click lands while the previous close is
            # still settling; retry once on the now-idle Atlas tile.
            mark = len(read_serial())
            q.click(atlas_cx, atlas_cy, sw=SW, sh=SH)
            m_open, txt = wait_for(r"W7SKY set_title wid=(\d+) titled=0 title=Atlas(?:\r?\n| b)",
                                   timeout=15.0, start_pos=mark)
        if not m_open:
            report(f"cycle-{i}-open", False, "no Atlas window title after Dock click")
            all_ok = False
            break
        time.sleep(1.5)
        q.chord(["cmd"], "w")
        time.sleep(1.5)
        cycles_ok += 1
        if i == 1:
            info, pids = wait_no_atlas_window()
            orig_pid = info.get("pid", 0)
            all_ok &= report("atlas-launch-pid", orig_pid > 0 and pids == [orig_pid],
                             f"pid={orig_pid} pids={pids} wids={info.get('wids')}")
            all_ok &= report("cycle-1-close", info.get("wids") == 0,
                             f"wids={info.get('wids')} pid={info.get('pid')}")

    all_ok &= report("twenty-open-close-cycles", cycles_ok == 20,
                     f"cycles_completed={cycles_ok}")

    # After the 20th close: no Atlas window, same live process.
    pre_info, pre_pids = wait_no_atlas_window()
    all_ok &= report("twenty-closed-no-window",
                     pre_info.get("wids") == 0 and pre_info.get("pid") == orig_pid,
                     f"wids={pre_info.get('wids')} pid={pre_info.get('pid')} orig_pid={orig_pid}")
    all_ok &= report("twenty-same-process",
                     orig_pid > 0 and pre_pids == [orig_pid] and pre_info.get("pid") == orig_pid,
                     f"orig_pid={orig_pid} pids={pre_pids} tile_pid={pre_info.get('pid')}")

    # Dock click with no window open must reopen a window in the same process.
    mark = len(read_serial())
    q.click(atlas_cx, atlas_cy, sw=SW, sh=SH)
    m_reopen, _ = wait_for(r"W7SKY set_title wid=\d+ titled=0 title=Atlas(?:\r?\n| b)",
                           timeout=20.0, start_pos=mark)
    time.sleep(0.35)
    post_txt = console_capture("cat /tmp/dock.ready; echo ---PS---; ps -axo pid,stat,comm",
                               "POST")
    post_tiles, post_pids = parse_state(post_txt)
    post_info = post_tiles.get("Atlas", {})
    all_ok &= report("dock-reopen-same-window",
                     m_reopen is not None and (post_info.get("wids", 0) >= 1 or
                                               post_info.get("wid", 0) > 0),
                     f"title_seen={m_reopen is not None} wids={post_info.get('wids')} "
                     f"wid={post_info.get('wid')}")
    all_ok &= report("dock-reopen-same-process",
                     post_pids == [orig_pid] and post_info.get("pid") == orig_pid,
                     f"orig_pid={orig_pid} pids={post_pids} tile_pid={post_info.get('pid')}")

    crash_txt = console_capture(
        "echo LIVE146_CRASHCOUNT=$(ls /Library/Logs/DiagnosticReports/Atlas* 2>/dev/null | wc -l | tr -d ' ')",
        "CRASH")
    m_crash = re.search(r"LIVE146_CRASHCOUNT=(\d+)", crash_txt)
    crash_n = int(m_crash.group(1)) if m_crash else -1
    all_ok &= report("zero-atlas-crash-reports", crash_n == 0, f"crash_reports={crash_n}")
    sys.exit(0 if all_ok else 1)
finally:
    if q is not None:
        try:
            q.quit()
            q.close()
        except Exception:
            pass
    try:
        proc.terminate()
        proc.wait(timeout=8)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
PYEOF
PY_RC=$?
set -e

if [ "$PY_RC" -ne 0 ]; then
    FAILS=$((FAILS + 1))
fi
if gate_assert_serial_clean "$SERIAL_LOG"; then
    check "serial-clean" "PASS"
else
    check "serial-clean" "FAIL"
fi
[ "$FAILS" -eq 0 ] || gate_die "HB-LIVE-146-atlas-window-close-gate FAILED ($FAILS failure(s))"
gate_info "PASS: 20 Atlas open/close cycles + same-PID Dock reopen verified on arm64"
