#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-SKYLIGHT-fbdev-access-gate.sh -- normal-user check of /dev/fb access and
# display geometry while SkyLightServer is unreachable, to match macOS access
# rules.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "SKYLIGHT-fbdev-access" "$@"
case "$GATE_ARCH_MODE" in
    arm64|both) ;;
    *) gate_die "live check runs on arm64 only" ;;
esac

OUTDIR="$GATE_OUT"
mkdir -p "$OUTDIR"
PROBE_BIN="$OUTDIR/fbdev-access-probe"
HOST_SDK=$(xcrun --show-sdk-path)

xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Werror \
    "$GATE_ROOT/tools/tests/HB-SKYLIGHT-fbdev-access-probe.c" \
    -framework CoreGraphics -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "probe build PASS"
    exit 0
fi

IMG="$OUTDIR/img"
rm -rf "$IMG"
gate_vm_image "$IMG" "$PROBE_BIN:/usr/local/bin/fbdev-access-probe"

/usr/bin/python3 - "$GATE_ROOT" "$IMG" "$OUTDIR" <<'PY'
import re
import sys
import time
from pathlib import Path

root, img, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
sys.path.insert(0, str(root / "tools/tests/lib"))
from eden_vm import EdenVM


def server_pid(vm):
    _, ps = vm.run("ps -axo pid,command | grep SkyLightServer | grep -v grep")
    match = re.search(r"(?m)^\s*(\d+)\s", ps)
    return match.group(1) if match else ""


with EdenVM(img, str(out)) as vm:
    pid = server_pid(vm)
    stopped = bool(pid) and vm.run(f"kill -STOP {pid}")[0] == 0
    rc, output = 1, ""
    try:
        if stopped:
            rc, output = vm.run("/usr/local/bin/fbdev-access-probe", 20)
    finally:
        if stopped:
            vm.run(f"kill -CONT {pid}", 5)
    line = next((l for l in output.splitlines() if l.startswith("FBDEV-ACCESS ")), "")
    vm.check("fbdev-access", stopped and rc == 0 and line.startswith("FBDEV-ACCESS PASS"),
             f"stopped={stopped} pid={pid} rc={rc} {line or output}")

    # Query while the server is up, stop it, query again in the same process,
    # then restart SkyLightServer, change its scale, and query again in that
    # same process so the answer must come from the new server, not the cache.
    time.sleep(0.5)
    vm.run("rm -f /tmp/fbdev-access-go /tmp/fbdev-access-go2 /tmp/fbdev-access-cache.out")
    probe_pid = vm.start("/usr/local/bin/fbdev-access-probe --cache",
                         "/tmp/fbdev-access-cache.out")
    ready = vm.wait_until(
        lambda: "FBDEV-CACHE FIRST " in vm.read("/tmp/fbdev-access-cache.out"), 10)
    cache_pid = server_pid(vm) if ready else ""
    cache_stopped = bool(cache_pid) and vm.run(f"kill -STOP {cache_pid}")[0] == 0
    cache_stop_ok = cache_stopped
    second_seen = False
    restarted = False
    scale_set = False
    new_pid = ""
    finished = False
    restart_rc = -1
    try:
        if cache_stopped:
            vm.run("touch /tmp/fbdev-access-go")
            second_seen = vm.wait_until(
                lambda: "FBDEV-CACHE SECOND " in vm.read("/tmp/fbdev-access-cache.out"), 10)
        if cache_stopped:
            vm.run(f"kill -CONT {cache_pid}", 5)
            cache_stopped = False

        if ready and second_seen:
            time.sleep(0.5)
            restart_rc, _ = vm.run("launchctl stop com.apple.WindowServer", 10)
            for _ in range(100):
                p = server_pid(vm)
                if p and p != cache_pid:
                    new_pid = p
                    break
                time.sleep(0.1)
            restarted = bool(new_pid)

        if restarted:
            cache_out = vm.read("/tmp/fbdev-access-cache.out")
            first = re.search(
                r"FBDEV-CACHE FIRST display=\d+ bounds=\S+ mode=\S+ scale=([0-9.]+)",
                cache_out)
            first_scale = float(first.group(1)) if first else 0.0
            if first_scale > 0.0:
                target = 1.0 if first_scale >= 1.5 else 2.0
                for _ in range(20):
                    src_rc, src_out = vm.run(
                        f"/usr/local/bin/fbdev-access-probe --set-scale {target:.0f}", 20)
                    if src_rc == 0 and "FBDEV-SCALE PASS" in src_out:
                        scale_set = True
                        break
                    time.sleep(0.2)

        if ready and restarted and scale_set:
            vm.run("touch /tmp/fbdev-access-go2")
            finished = vm.wait_exit(probe_pid, 15)
    finally:
        if cache_stopped:
            vm.run(f"kill -CONT {cache_pid}", 5)
        if not finished:
            vm.run("touch /tmp/fbdev-access-go /tmp/fbdev-access-go2")
            vm.wait_exit(probe_pid, 5)
        cache_out = vm.read("/tmp/fbdev-access-cache.out")

    first = re.search(
        r"FBDEV-CACHE FIRST display=(\d+) bounds=(\S+) mode=(\S+) scale=([0-9.]+)",
        cache_out)
    second = re.search(
        r"FBDEV-CACHE SECOND display=(\d+) bounds=(\S+) mode=(\S+) scale=([0-9.]+) "
        r"elapsed_ms=([0-9.]+)", cache_out)
    restart = re.search(
        r"FBDEV-CACHE RESTART display=(\d+) bounds=(\S+) mode=(\S+) scale=([0-9.]+) "
        r"elapsed_ms=([0-9.]+)", cache_out)
    same = bool(first and second and first.group(1, 2, 3, 4) == second.group(1, 2, 3, 4))
    elapsed = float(second.group(5)) if second else 1e9
    vm.check("display-cache",
             ready and cache_stop_ok and second_seen and finished and
             same and elapsed <= 250.0,
             f"ready={ready} stopped={cache_stop_ok} second_seen={second_seen} "
             f"finished={finished} same={same} elapsed_ms={elapsed:.1f} "
             f"{cache_out.replace(chr(10), ' | ')}")
    refreshed = bool(
        first and restart and first.group(1, 2) == restart.group(1, 2) and
        abs(float(first.group(4)) - float(restart.group(4))) >= 0.5 and
        first.group(3) != restart.group(3))
    restart_elapsed = float(restart.group(5)) if restart else 1e9
    vm.check("display-restart",
             ready and restart_rc == 0 and restarted and scale_set and finished and
             refreshed and restart_elapsed <= 250.0,
             f"restart_rc={restart_rc} old_pid={cache_pid} new_pid={new_pid} "
             f"restarted={restarted} scale_set={scale_set} finished={finished} "
             f"refreshed={refreshed} restart_ms={restart_elapsed:.1f} "
             f"{cache_out.replace(chr(10), ' | ')}")
    sys.exit(vm.finish())
PY
