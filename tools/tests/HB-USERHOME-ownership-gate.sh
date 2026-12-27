#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-USERHOME-ownership-gate.sh:
# Verifies that:
#   1. /Users/eden is created at login owned by uid 501 (not missing / not root)
#      with standard macOS folders and permissions.
#   2. Launching Hex Fiend, then Sublime Text, as uid 501 (via launchctl gui/501)
#      with NO chmod/chown workaround leaves ZERO root-owned entries under
#      /Users/eden.
#   3. Sublime Text stays alive and shows a visible window on screen.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO_TOP=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

PYTHON="${PYTHON:-/usr/bin/python3}"
ARCH="arm64"
OUT_DIR=""

while [ $# -gt 0 ]; do
    case "$1" in
        --out) OUT_DIR="$2"; shift 2 ;;
        --arch) ARCH="$2"; shift 2 ;;
        *) echo "Usage: $0 [--out DIR] [--arch arm64]" >&2; exit 2 ;;
    esac
done

gate_init "HB-USERHOME-ownership" --arch "$ARCH"
GATE_SYSROOT="$GATE_BUILD/sysroot-$ARCH"
if [ -z "$OUT_DIR" ]; then
    OUT_DIR="$GATE_BUILD/evidence/userhome-ownership-gate"
fi
mkdir -p "$OUT_DIR"

HEX_APP="$GATE_BUILD/app-corpus/apps/hex-fiend/Hex Fiend.app"
SUB_APP="$GATE_BUILD/app-corpus/apps/sublime-text/Sublime Text.app"
[ -d "$HEX_APP" ] || gate_die "Missing $HEX_APP (run app_scoreboard.py fetch --app hex-fiend)"
[ -d "$SUB_APP" ] || gate_die "Missing $SUB_APP (run app_scoreboard.py fetch --app sublime-text)"

# Build a tiny arm64 window-list probe querying SkyLightServer (CA_MSG_WIN_LIST)
TC="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
SDK="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
PROBE_SRC="$OUT_DIR/check_win.c"
PROBE_BIN="$OUT_DIR/check_win"

cat > "$PROBE_SRC" << 'EOF'
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "CARenderProto.h"

int main(int argc, char **argv) {
    pid_t want = (argc > 1) ? (pid_t)atoi(argv[1]) : 0;
    mach_port_t srv = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &srv);
    if (kr != KERN_SUCCESS || srv == MACH_PORT_NULL) {
        printf("WINDOWS=0 ERR=bootstrap(%d)\n", kr);
        return 1;
    }
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        printf("WINDOWS=0 ERR=alloc\n");
        return 1;
    }
    ca_msg_win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_LIST;

    struct {
        ca_msg_win_list_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));

    int matched = 0;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                 MACH_PORT_NULL, 2500, MACH_PORT_NULL) == KERN_SUCCESS &&
        mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
                 reply, 2500, MACH_PORT_NULL) == KERN_SUCCESS &&
        rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 &&
        rbuf.rep.status == 0) {
        uint32_t n = rbuf.rep.count;
        if (n > CA_WIN_LIST_MAX) n = CA_WIN_LIST_MAX;
        for (uint32_t i = 0; i < n; i++) {
            const ca_win_info_t *wi = &rbuf.rep.wins[i];
            if (want == 0 || wi->owner_pid == (int32_t)want) {
                printf("WIN wid=%u pid=%d onscreen=%u w=%d h=%d app=%s title=%s\n",
                       wi->wid, wi->owner_pid, wi->onscreen, wi->w, wi->h,
                       wi->app_name, wi->title);
                if (wi->onscreen && wi->w >= 50 && wi->h >= 50) matched++;
            }
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), srv);
    printf("MATCHED=%d\n", matched);
    return matched > 0 ? 0 : 1;
}
EOF

MACOSX_DEPLOYMENT_TARGET= "$TC/usr/bin/clang" \
    --target=aarch64-apple-darwin19 --sysroot="$SDK" -mmacos-version-min=11.0 -O2 \
    -I"$SDK/usr/include" -I"$REPO_TOP/CoreServices/SkyLightServer" \
    -L"$GATE_SYSROOT/usr/lib" -L"$SDK/usr/lib" \
    --ld-path="$TC/usr/bin/ld64" \
    -o "$PROBE_BIN" "$PROBE_SRC" \
    -lSystem

STAGE_ROOT="$GATE_BUILD/out/userhome-gate-stage-root"
IMG_DIR="$GATE_BUILD/out/userhome-gate-img"
QMP_PIPE="$OUT_DIR/qmp"
LOCK_HELD=0
cleanup() {
    rm -f "${QMP_PIPE}.in" "${QMP_PIPE}.out"
    rm -rf "$STAGE_ROOT" "$IMG_DIR"
    if [ "$LOCK_HELD" -eq 1 ]; then
        gate_release_lock
    fi
}

gate_acquire_lock
LOCK_HELD=1
trap cleanup EXIT INT TERM HUP

rm -rf "$STAGE_ROOT" "$IMG_DIR"
if ! cp -cR "$GATE_SYSROOT" "$STAGE_ROOT" 2>/dev/null; then
    mkdir -p "$STAGE_ROOT"
    cp -R "$GATE_SYSROOT/." "$STAGE_ROOT/"
fi
rm -rf "$STAGE_ROOT/System/Library/Kernels/kernel.dSYM"
mkdir -p "$STAGE_ROOT/Applications"
rm -rf "$STAGE_ROOT/Applications/Hex Fiend.app" "$STAGE_ROOT/Applications/Sublime Text.app"
cp -cR "$HEX_APP" "$STAGE_ROOT/Applications/Hex Fiend.app" 2>/dev/null || cp -R "$HEX_APP" "$STAGE_ROOT/Applications/Hex Fiend.app"
cp -cR "$SUB_APP" "$STAGE_ROOT/Applications/Sublime Text.app" 2>/dev/null || cp -R "$SUB_APP" "$STAGE_ROOT/Applications/Sublime Text.app"

gate_info "Preparing arm64 disk image..."
EDEN_SYSROOT_ARM64="$STAGE_ROOT" EDEN_BUILD_DIR="$GATE_BUILD" sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
    --arch "$ARCH" --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --prepare-img > "$OUT_DIR/prepare-img.log" 2>&1 || {
        tail -n 40 "$OUT_DIR/prepare-img.log" >&2
        gate_die "eden-desktop.sh --prepare-img failed"
    }

rm -f "${QMP_PIPE}.in" "${QMP_PIPE}.out"
mkfifo "${QMP_PIPE}.in" "${QMP_PIPE}.out"

"$PYTHON" - "$GATE_ROOT" "$GATE_BUILD" "$OUT_DIR" "$IMG_DIR" "$QMP_PIPE" << 'PYEOF'
import atexit
import json
import os
import re
import shlex
import signal
import subprocess
import sys
import time
from pathlib import Path

repo_root = Path(sys.argv[1])
build_dir = Path(sys.argv[2])
out_dir = Path(sys.argv[3])
img_dir = Path(sys.argv[4])
qmp_pipe = sys.argv[5]

sys.path.insert(0, str(repo_root / "tools/tests/desktop-e2e"))
from app_score_driver import build_uid501_launchagent_plist
from qmp_driver import QMPDriver, SerialWatcher, terminate_qemu

qemu_cmd = [
    "/bin/sh",
    str(repo_root / "tools/qemu/eden-desktop.sh"),
    "--arch", "arm64",
    "--autologin",
    "--headless",
    "--preset", "1280x800",
    "--hidpi", "1",
    "--reuse-img",
    "--img-dir", str(img_dir),
    "--qmp", f"pipe:{qmp_pipe}",
    "--share", str(out_dir),
]

env = os.environ.copy()
env["EDEN_BUILD_DIR"] = str(build_dir)
qemu_err = open(out_dir / "qemu.stderr", "wb")
proc = subprocess.Popen(
    qemu_cmd,
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=qemu_err,
    bufsize=0,
    start_new_session=True,
    env=env,
)
atexit.register(lambda: proc.poll() is None and os.killpg(proc.pid, signal.SIGKILL))
watcher = SerialWatcher(proc, out_dir / "serial.log")
seq = 0

def run_guest(cmd: str, wait_s: float = 30.0) -> str:
    global seq
    seq += 1
    bmark = f"__UH_B_{seq}__"
    emark = f"__UH_E_{seq}__"
    start_pos = len(watcher.buf)
    payload = f"printf '\\n__UH_''B_{seq}__\\n'; {cmd}; printf '\\n__UH_''E_{seq}__\\n'"
    raw = ("\n" + payload + "\n").encode("utf-8")
    for i in range(0, len(raw), 40):
        proc.stdin.write(raw[i : i + 40])
        proc.stdin.flush()
        watcher.pump(0.015)
    m = watcher.wait_for(re.escape(emark), wait_s, lookback=max(0, len(watcher.buf) - start_pos))
    if not m:
        return ""
    txt = watcher.text(start_pos)
    ei = txt.rfind(emark)
    bi = txt.rfind(bmark, 0, ei)
    if bi < 0 or ei <= bi:
        return ""
    return txt[bi + len(bmark) : ei].strip()

rc = 1
qmp = None
try:
    qmp = QMPDriver.connect_pipe(qmp_pipe, slow_mode=False)
    if not watcher.wait_for(r"login:", 120, lookback=8192):
        raise RuntimeError("timed out waiting for serial login:")
    watcher.send_command("root")
    if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30, lookback=8192):
        raise RuntimeError("timed out waiting for root shell prompt")
    watcher.send_command("exec /bin/sh")
    watcher.send_command("echo UH_SH_OK")
    if not watcher.wait_for(r"(?:^|\n)UH_SH_OK(?:\r?\n|$)", 20):
        raise RuntimeError("timed out switching to /bin/sh")

    dl = time.monotonic() + 50.0
    while time.monotonic() < dl:
        st = run_guest("test -f /tmp/loginwindow.ready && test -f /tmp/dock.ready && echo READY || echo WAIT", 15.0)
        if "READY" in st:
            break
        watcher.pump(1.5)

    run_guest("killall -9 alacritty 2>/dev/null || true", 15.0)
    run_guest("mkdir -p /mnt/hostshare && /sbin/mount_virtiofs edenhost /mnt/hostshare && chmod +x /mnt/hostshare/check_win", 20.0)
    watcher.pump(2.0)
    qmp.screendump(out_dir / "01-desktop.png", as_png=True)

    post_login = run_guest(
        "ls -ld /Users/eden 2>&1; "
        "stat -f '%u:%g %Lp %N' /Users/eden /Users/eden/Library /Users/eden/Library/Preferences /Users/eden/Public '/Users/eden/Public/Drop Box' 2>&1; "
        "echo ROOT_POST_LOGIN=$(find /Users/eden -uid 0 2>/dev/null | wc -l); "
        "find /Users/eden -uid 0 2>/dev/null | head -n 20",
        20.0,
    )
    print("=== POST-LOGIN ===\n" + post_login, flush=True)

    def launch_uid501(label: str, program_args: list[str], log_path: str):
        plist = build_uid501_launchagent_plist(
            label=label,
            program_args=program_args,
            home_dir="/Users/eden",
            log_path=log_path,
        ).decode("utf-8")
        xml = " ".join(ln.strip() for ln in plist.splitlines() if ln.strip())
        ppath = f"/tmp/{label}.plist"
        return run_guest(
            f": > {shlex.quote(log_path)}; chmod 0666 {shlex.quote(log_path)}; "
            f"printf '%s' {shlex.quote(xml)} > {shlex.quote(ppath)}; chmod 0644 {shlex.quote(ppath)}; "
            f"/bin/launchctl bootstrap gui/501 {shlex.quote(ppath)} 2>&1; echo BOOT_RC=$?",
            20.0,
        )

    # 1. Launch Hex Fiend as uid 501 (NO mkdir/chmod/chown on /Users/eden!)
    hf_out = launch_uid501(
        "com.eden.gate.hexfiend",
        ["/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend"],
        "/tmp/gate-hexfiend.log",
    )
    print("=== HEX FIEND LAUNCH ===\n" + hf_out, flush=True)
    watcher.pump(8.0)
    run_guest("killall -9 'Hex Fiend' 2>/dev/null || true", 15.0)
    watcher.pump(1.5)

    post_hf = run_guest(
        "echo ROOT_POST_HF=$(find /Users/eden -uid 0 2>/dev/null | wc -l); "
        "find /Users/eden -uid 0 2>/dev/null | head -n 30; "
        "ls -la /Users/eden/Library/Preferences 2>&1",
        20.0,
    )
    print("=== POST-HEXFIEND ===\n" + post_hf, flush=True)

    # 2. Launch Sublime Text as uid 501 (NO mkdir/chmod/chown on /Users/eden!)
    run_guest(
        "mkdir -p /tmp/gate-sublime && printf 'hello from userhome gate\\n' > /tmp/gate-sublime/hello.txt "
        "&& chmod 0777 /tmp/gate-sublime && chmod 0666 /tmp/gate-sublime/hello.txt",
        15.0,
    )
    st_out = launch_uid501(
        "com.eden.gate.sublime",
        [
            "/Applications/Sublime Text.app/Contents/MacOS/sublime_text",
            "/tmp/gate-sublime",
            "/tmp/gate-sublime/hello.txt",
        ],
        "/tmp/gate-sublime.log",
    )
    print("=== SUBLIME LAUNCH ===\n" + st_out, flush=True)

    # Poll up to 40s for Sublime Text to open a window (exit early if process dies after 5s)
    st_dl = time.monotonic() + 40.0
    st_t0 = time.monotonic()
    st_check = ""
    while time.monotonic() < st_dl:
        watcher.pump(2.5)
        st_check = run_guest(
            "SPID=$(ps -ax -o pid,comm | awk '/sublime_text/{print $1; exit}'); echo SUBLIME_PID=$SPID; "
            "if [ -n \"$SPID\" ]; then /mnt/hostshare/check_win \"$SPID\"; else echo MATCHED=0; fi",
            15.0,
        )
        m_spid_tmp = re.search(r"SUBLIME_PID=(\d+)", st_check)
        m_win_tmp = re.search(r"MATCHED=(\d+)", st_check)
        if m_win_tmp and int(m_win_tmp.group(1)) > 0:
            watcher.pump(1.5)
            break
        if (not m_spid_tmp) and (time.monotonic() - st_t0 > 6.0):
            break

    qmp.screendump(out_dir / "02-sublime.png", as_png=True)

    st_extra = run_guest(
        "echo ROOT_POST_ST=$(find /Users/eden -uid 0 2>/dev/null | wc -l); "
        "find /Users/eden -uid 0 2>/dev/null | head -n 30; "
        "ls -la '/Users/eden/Library/Application Support/Sublime Text' 2>&1 | head -n 20; "
        "echo SUBLIME_LOG:; cat /tmp/gate-sublime.log 2>/dev/null | head -n 60",
        20.0,
    )
    st_check = st_check + "\n" + st_extra
    print("=== POST-SUBLIME ===\n" + st_check, flush=True)

    home_ok = "501:" in post_login and " 750 /Users/eden" in post_login
    m_root_login = re.search(r"ROOT_POST_LOGIN=\s*(\d+)", post_login)
    m_root_hf = re.search(r"ROOT_POST_HF=\s*(\d+)", post_hf)
    m_root_st = re.search(r"ROOT_POST_ST=\s*(\d+)", st_check)
    m_spid = re.search(r"SUBLIME_PID=(\d+)", st_check)
    m_win = re.search(r"MATCHED=(\d+)", st_check)

    root_login = int(m_root_login.group(1)) if m_root_login else -1
    root_hf = int(m_root_hf.group(1)) if m_root_hf else -1
    root_st = int(m_root_st.group(1)) if m_root_st else -1
    spid = int(m_spid.group(1)) if m_spid else 0
    matched = int(m_win.group(1)) if m_win else 0

    desk_bytes = (out_dir / "01-desktop.png").read_bytes()
    sub_bytes = (out_dir / "02-sublime.png").read_bytes()
    shot_diff = (desk_bytes != sub_bytes)

    result = {
        "home_created_501_0750": home_ok,
        "root_owned_post_login": root_login,
        "root_owned_post_hexfiend": root_hf,
        "root_owned_post_sublime": root_st,
        "sublime_pid": spid,
        "sublime_windows_matched": matched,
        "screenshot_changed": shot_diff,
    }
    (out_dir / "gate_result.json").write_text(json.dumps(result, indent=2) + "\n")
    print("=== RESULT ===\n" + json.dumps(result, indent=2), flush=True)

    if home_ok and root_login == 0 and root_hf == 0 and root_st == 0 and spid > 0 and matched > 0 and shot_diff:
        print("HB-USERHOME-ownership-gate: PASS", flush=True)
        rc = 0
    else:
        print("HB-USERHOME-ownership-gate: FAIL", flush=True)
        rc = 1
finally:
    terminate_qemu(proc, qmp)
    watcher.close()
    qemu_err.close()
sys.exit(rc)
PYEOF
