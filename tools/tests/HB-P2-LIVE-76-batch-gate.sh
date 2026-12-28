#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-76-batch-gate.sh -- Host macOS oracle + arm64 HVF gate for
# P2-LIVE-76 (Dock single-instance activation), P2-LIVE-62 (Dock child reaping,
# 0 zombies after 5 exits + 5 crashes), and P2-LIVE-78 (Lock Screen latency at
# 2560x1600).
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-76-batch-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P2-LIVE-76-batch" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/p2_live_76_batch_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
[ -d "$HOST_SDK" ] || gate_die "macOS SDK not found"

mkdir -p "$GATE_OUT"
HOST_BIN="$GATE_OUT/p2_live_76_batch_host"
HOST_OUT="$GATE_OUT/host.probe.out"

gate_info "[host] Compiling macOS oracle apitest"
xcrun clang -isysroot "$HOST_SDK" -O2 -Wno-deprecated-declarations \
    -fobjc-exceptions -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "[host] Running macOS oracle apitest"
"$HOST_BIN" > "$HOST_OUT" 2>&1 || {
    cat "$HOST_OUT" >&2
    gate_die "[host] macOS oracle apitest FAILED (test must pass on macOS first)"
}
cat "$HOST_OUT"
grep -q "^SUMMARY: FAILS=0$" "$HOST_OUT" \
    || gate_die "[host] macOS oracle did not report SUMMARY: FAILS=0"
echo "CHECK host_oracle_pass: PASS"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS: HB-P2-LIVE-76-batch-gate --host-only (FAILS=0)"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] \
    || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"
_clang="$GATE_TC/usr/bin/clang"
_ld="$GATE_TC/usr/bin/ld64"
[ -x "$_clang" ] || gate_die "EdenOS clang missing: $_clang"
[ -x "$_ld" ] || gate_die "EdenOS ld64 missing: $_ld"

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    if [ -f "$_out/qemu.pid" ]; then
        _qp=$(cat "$_out/qemu.pid" 2>/dev/null || true)
        if [ -n "$_qp" ]; then
            kill "$_qp" 2>/dev/null || true
        fi
        rm -f "$_out/qemu.pid"
    fi
    rm -f "$_out/qmp.in" "$_out/qmp.out" "$_out/gate.esp.img" "$_out/gate.hfs.img" "$_out/gate.img"
    release_bootslot
}

# 1. Cross-compile stock-SDK apitest for arm64
_probe_bin="$_out/p2_live_76_batch_probe"
gate_info "[arm64] Cross-compiling stock-SDK apitest"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

# 2. Compile in-guest loginwindow lock-latency probe for P2-LIVE-78
_lw_src="$_out/p2_live_76_lw_ctl.c"
_lw_bin="$_out/p2_live_76_lw_ctl"
cat > "$_lw_src" << 'CEOF'
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

static int lw_cmd(const char *cmd, char *resp, size_t rcap) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, "/var/run/eden-loginwindow.sock", sizeof(sa.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        close(fd);
        return -1;
    }
    size_t len = strlen(cmd);
    if (write(fd, cmd, len) != (ssize_t)len) {
        close(fd);
        return -1;
    }
    ssize_t n = read(fd, resp, rcap - 1);
    close(fd);
    if (n <= 0)
        return -1;
    resp[n] = '\0';
    return 0;
}

static int wait_state(const char *needle, int timeout_ms, uint64_t *elapsed_ms) {
    uint64_t t0 = now_us();
    char buf[256];
    for (;;) {
        if (lw_cmd("STATUS\n", buf, sizeof(buf)) == 0 && strstr(buf, needle) != NULL) {
            if (elapsed_ms)
                *elapsed_ms = (now_us() - t0) / 1000ULL;
            return 0;
        }
        uint64_t dt = (now_us() - t0) / 1000ULL;
        if ((int)dt >= timeout_ms)
            return -1;
        usleep(2000);
    }
}

int main(void) {
    char resp[256];
    uint64_t lock1_ms = 0, lock2_ms = 0;

    if (wait_state("state=SESSION", 5000, NULL) != 0) {
        printf("LW_ERR not_in_session\n");
        return 1;
    }

    uint64_t t0 = now_us();
    if (lw_cmd("LOCK\n", resp, sizeof(resp)) != 0) {
        printf("LW_ERR lock1_cmd\n");
        return 2;
    }
    if (wait_state("state=LOCKED", 10000, NULL) != 0) {
        printf("LW_ERR lock1_timeout\n");
        return 3;
    }
    lock1_ms = (now_us() - t0) / 1000ULL;

    if (lw_cmd("UNLOCK edenpass\n", resp, sizeof(resp)) != 0) {
        printf("LW_ERR unlock1_cmd\n");
        return 4;
    }
    if (wait_state("state=SESSION", 5000, NULL) != 0) {
        printf("LW_ERR unlock1_timeout\n");
        return 5;
    }
    usleep(100000);

    t0 = now_us();
    if (lw_cmd("LOCK\n", resp, sizeof(resp)) != 0) {
        printf("LW_ERR lock2_cmd\n");
        return 6;
    }
    if (wait_state("state=LOCKED", 10000, NULL) != 0) {
        printf("LW_ERR lock2_timeout\n");
        return 7;
    }
    lock2_ms = (now_us() - t0) / 1000ULL;

    (void)lw_cmd("UNLOCK edenpass\n", resp, sizeof(resp));
    (void)wait_state("state=SESSION", 5000, NULL);

    printf("LW_LOCK_METRICS lock1_ms=%llu lock2_ms=%llu\n",
           (unsigned long long)lock1_ms, (unsigned long long)lock2_ms);
    return 0;
}
CEOF

gate_info "[arm64] Compiling loginwindow lock-latency probe"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 "$_lw_src" -o "$_lw_bin"
gate_verify_bin "arm64" "$_lw_bin"

# 3. Build a temporary staging root and boot image
gate_info "[arm64] Staging binaries and building cold boot image"
gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -a "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp -f "$_probe_bin" "$_stage/usr/local/bin/p2_live_76_batch_probe"
cp -f "$_lw_bin" "$_stage/usr/local/bin/p2_live_76_lw_ctl"
chmod +x "$_stage/usr/local/bin/p2_live_76_batch_probe" "$_stage/usr/local/bin/p2_live_76_lw_ctl"

sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
    --root "$_stage" --boot-args "serial=3" \
    -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 40 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock

trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Booting QEMU HVF (2560x1600) for P2-LIVE-76/62/78 live checks (slot=$BOOTSLOT)"

python3 - "$_out" "$_qbin" "$_edk2" "$GATE_ROOT" << 'PYEOF'
import os, re, select, subprocess, sys, time

out, qbin, edk2, root = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

esp = os.path.join(out, "gate.esp.img")
hfs = os.path.join(out, "gate.hfs.img")
qmp_prefix = os.path.join(out, "qmp")
for suf in (".in", ".out"):
    pf = qmp_prefix + suf
    if os.path.exists(pf):
        os.unlink(pf)
    os.mkfifo(pf)

SW, SH = 2560.0, 1600.0

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=2560,yres=1600",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-chardev", f"pipe,id=qmp0,path={qmp_prefix}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser_path = os.path.join(out, "serial.log")
clean_path = os.path.join(out, "serial.clean.log")
eden_out_path = os.path.join(out, "eden.probe.out")
live_out_path = os.path.join(out, "live.checks.out")

ser = open(ser_path, "wb", buffering=0)
qerr = open(os.path.join(out, "qemu.log"), "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qerr, bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(proc.pid))

qmp = QMPDriver.connect_pipe(qmp_prefix)
buf = bytearray()

def pump_until(pattern, timeout_s=30.0, start_pos=None):
    if start_pos is None:
        start_pos = len(buf)
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout_s:
        if proc.poll() is not None:
            return None
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 8192)
            if not ch:
                return None
            ser.write(ch)
            buf.extend(ch)
        txt = buf[start_pos:].decode("utf-8", "replace")
        m = re.search(pattern, txt)
        if m:
            return m
    return None

def send_cmd(cmd):
    proc.stdin.write((cmd + "\n").encode("utf-8"))
    proc.stdin.flush()

def run_and_capture(cmd, tag, timeout_s=20.0):
    pos = len(buf)
    send_cmd(f"printf '===%s_B===\n' {tag}; {cmd}; printf '\n===%s_E===\n' {tag}")
    m = pump_until(rf"==={tag}_E===", timeout_s=timeout_s, start_pos=pos)
    if not m:
        return ""
    txt = buf[pos:].decode("utf-8", "replace").replace("\r", "")
    bm = re.search(rf"==={tag}_B===\n(.*?)==={tag}_E===", txt, re.S)
    return bm.group(1) if bm else ""

live_checks = []
def live_check(name, cond, detail=""):
    status = "PASS" if cond else "FAIL"
    line = f"CHECK {name}: {status}"
    if detail:
        line += f" # {detail}"
    live_checks.append(line)
    print(f"  [arm64-live] {line}", flush=True)

def get_ss_pids(tag):
    out_txt = run_and_capture("ps -axo pid,ppid,stat,comm | grep 'System Settings' | grep -v grep || true", tag)
    pids = []
    for ln in out_txt.splitlines():
        parts = ln.strip().split(None, 3)
        if len(parts) >= 4 and parts[0].isdigit() and "Z" not in parts[2]:
            pids.append(int(parts[0]))
    return pids

try:
    if not pump_until(r"login:", timeout_s=120.0, start_pos=0):
        raise RuntimeError("Timed out waiting for login:")
    pos = len(buf)
    send_cmd("root")
    pump_until(r"(root@localhost|~ #|~#|\$ )", timeout_s=15.0, start_pos=pos)
    time.sleep(1.0)

    pump_until(r"LOGINWINDOW: login screen ready", timeout_s=30.0, start_pos=0)
    unlock_pos = len(buf)
    qmp.type_text("edenpass")
    time.sleep(0.2)
    qmp.press_return()
    pump_until(r"LOGINWINDOW: desktop session ready", timeout_s=25.0, start_pos=unlock_pos)
    time.sleep(2.0)

    # Part A: Run macOS-clean AppKit oracle apitest
    pos = len(buf)
    send_cmd("printf '===P2_LIVE_76_PROBE_%s===\n' BEGIN; /usr/local/bin/p2_live_76_batch_probe; printf 'P2_LIVE_76_PROBE_RC=%d\n' $?; printf '===P2_LIVE_76_PROBE_%s===\n' END")
    pump_until(r"(?m)^===P2_LIVE_76_PROBE_END===\r?$", timeout_s=45.0, start_pos=pos)

    # Discover Dock PID and System Settings tile coordinates
    dock_pid_txt = run_and_capture("ps -axo pid,comm | awk '$2 ~ /Dock/ {print $1; exit}'", "DOCK_PID").strip()
    dock_pid = int(dock_pid_txt) if dock_pid_txt.isdigit() else 0

    dock_txt = ""
    ss_tile = None
    for _ in range(15):
        dock_txt = run_and_capture("cat /tmp/dock.ready 2>/dev/null || true", "DOCK_RDY")
        m = re.search(r"tile\[\d+\]=System Settings\s+cx=(\d+)\s+cy=(\d+)", dock_txt)
        if m:
            ss_tile = (int(m.group(1)), int(m.group(2)))
            break
        time.sleep(0.5)

    # Part B: P2-LIVE-76 -- rapid double-click + post-launch click on Dock tile
    if not ss_tile:
        live_check("live_76_dock_single_instance", False, f"System Settings tile not found in dock.ready: {dock_txt.strip()}")
    else:
        cx, cy = ss_tile
        # Scale coordinates if dock.ready is in logical points (2x Retina => 1280x800 vs 2560x1600)
        # Check screen_w in dock.ready if present
        d_sw, d_sh = SW, SH
        sm = re.search(r"screen=(\d+)x(\d+)", dock_txt)
        if sm:
            d_sw, d_sh = float(sm.group(1)), float(sm.group(2))
        elif cy < 900:
            d_sw, d_sh = 1280.0, 800.0

        # Rapid double-click on System Settings Dock tile
        qmp.click(cx, cy, sw=d_sw, sh=d_sh)
        time.sleep(0.05)
        qmp.click(cx, cy, sw=d_sw, sh=d_sh)
        time.sleep(3.5)
        pids_after_dbl = get_ss_pids("SS_DBL")

        # Click again while already running
        qmp.click(cx, cy, sw=d_sw, sh=d_sh)
        time.sleep(2.0)
        pids_after_act = get_ss_pids("SS_ACT")

        single_ok = (len(pids_after_dbl) == 1 and len(pids_after_act) == 1 and pids_after_dbl == pids_after_act)
        live_check("live_76_dock_single_instance", single_ok,
                   f"tile=({cx},{cy})/{int(d_sw)}x{int(d_sh)} after_dbl={pids_after_dbl} after_act={pids_after_act}")

        # Clean up System Settings before Part C
        run_and_capture("killall 'System Settings' 2>/dev/null || true", "SS_KILL0")
        time.sleep(1.0)

        # Part C: P2-LIVE-62 -- 5 normal exits + 5 crashes via Dock, 0 zombies after 2s
        launched_exits = 0
        for i in range(5):
            qmp.click(cx, cy, sw=d_sw, sh=d_sh)
            pids = []
            for _ in range(15):
                time.sleep(0.25)
                pids = get_ss_pids(f"SS_EX_{i}")
                if pids:
                    break
            if pids:
                launched_exits += 1
                run_and_capture(f"kill -TERM {pids[0]} 2>/dev/null || true", f"SS_TERM_{i}")
                time.sleep(0.35)

        launched_crashes = 0
        for i in range(5):
            qmp.click(cx, cy, sw=d_sw, sh=d_sh)
            pids = []
            for _ in range(15):
                time.sleep(0.25)
                pids = get_ss_pids(f"SS_CR_{i}")
                if pids:
                    break
            if pids:
                launched_crashes += 1
                run_and_capture(f"kill -ABRT {pids[0]} 2>/dev/null || true", f"SS_ABRT_{i}")
                time.sleep(0.35)

        time.sleep(2.2)
        ps_z = run_and_capture("ps -axo pid,ppid,stat,comm", "PS_ZOMB")
        zombies = []
        dock_zombies = []
        for ln in ps_z.splitlines()[1:]:
            parts = ln.strip().split(None, 3)
            if len(parts) >= 4 and "Z" in parts[2]:
                zombies.append(ln.strip())
                if dock_pid > 0 and parts[1].isdigit() and int(parts[1]) == dock_pid:
                    dock_zombies.append(ln.strip())

        live_check("live_62_dock_launched_10",
                   launched_exits == 5 and launched_crashes == 5,
                   f"exits={launched_exits}/5 crashes={launched_crashes}/5")
        live_check("live_62_zero_zombies",
                   len(dock_zombies) == 0 and len(zombies) == 0,
                   f"dock_pid={dock_pid} dock_zombies={len(dock_zombies)} total_zombies={len(zombies)} sample={zombies[:3]}")

    # Part D: P2-LIVE-78 -- Lock Screen latency at 2560x1600
    lw_out = run_and_capture("/usr/local/bin/p2_live_76_lw_ctl", "LW_LAT", timeout_s=30.0)
    lm = re.search(r"LW_LOCK_METRICS lock1_ms=(\d+) lock2_ms=(\d+)", lw_out)
    if not lm:
        live_check("live_78_lock_latency_cold", False, f"lw_ctl failed: {lw_out.strip()}")
        live_check("live_78_lock_latency_warm", False, "no metrics")
    else:
        l1, l2 = int(lm.group(1)), int(lm.group(2))
        live_check("live_78_lock_latency_cold", l1 <= 90, f"lock1_ms={l1} (target<=90ms at 2560x1600)")
        live_check("live_78_lock_latency_warm", l2 <= 40, f"lock2_ms={l2} (target<=40ms cached at 2560x1600)")

    send_cmd("killall 'System Settings' 2>/dev/null || true; echo P2_LIVE_76_ALL_DONE")
    pump_until(r"P2_LIVE_76_ALL_DONE", timeout_s=10.0, start_pos=len(buf))
finally:
    try:
        qmp.quit()
    except Exception:
        pass
    try:
        qmp.close()
    except Exception:
        pass
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    ser.close()
    qerr.close()

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

probe_lines = []
capture = False
for line in clean.splitlines():
    if "===P2_LIVE_76_PROBE_BEGIN===" in line:
        capture = True
        continue
    if "===P2_LIVE_76_PROBE_END===" in line:
        capture = False
        continue
    if capture and (line.startswith("CHECK ") or line.startswith("SUMMARY: ")):
        probe_lines.append(line)

with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")
for line in probe_lines:
    print(f"  [arm64] {line}")

with open(live_out_path, "w") as f:
    f.write("\n".join(live_checks) + "\n")
PYEOF

gate_assert_serial_clean "$_out/serial.clean.log"
gate_diff_compare "$HOST_OUT" "$_out/eden.probe.out" "arm64"

_live_fails=$(grep -c ": FAIL" "$_out/live.checks.out" 2>/dev/null || true)
[ "$_live_fails" -eq 0 ] || gate_die "[arm64] Live P2-LIVE-76/62/78 checks FAILED ($_live_fails failures)"

gate_info "ALL PASS (FAILS=0)"
