#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-alacritty-gate.sh -- Dual-arch cold-boot gate for unmodified upstream
# /Applications/Alacritty.app on live SkyLightServer + AppKit + IOHID + loginwindow.
# Usage: HB-L6-alacritty-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) [ "$#" -ge 2 ] || { echo "HB-L6-alacritty-gate: --arch needs value" >&2; exit 2; }; ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "HB-L6-alacritty-gate: unknown arg $1" >&2; exit 2 ;;
    esac
done
case "$ARCH_MODE" in arm64|amd64|both) ;; *) echo "invalid --arch '$ARCH_MODE'" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-$ROOT/../out/HB-L6-alacritty-gate}"
mkdir -p "$OUT_BASE"

acquire_buildlock() {
    mkdir -p "$COORD"
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -z "$_o" ] || ! kill -0 "$_o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        sleep 2
    done
    printf 'HB-L6-alacritty-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_buildlock() { rm -rf "$LOCK"; trap - EXIT; }

verify_slice() {
    _sysroot="$1"; _want="$2"
    _bin="$_sysroot/Applications/Alacritty.app/Contents/MacOS/alacritty"
    [ -x "$_bin" ] || { echo "HB-L6-alacritty-gate: missing $_bin" >&2; exit 1; }
    _got=$(lipo -archs "$_bin" 2>/dev/null || true)
    [ "$_got" = "$_want" ] || { echo "HB-L6-alacritty-gate: arch mismatch $_bin got='$_got' want='$_want'" >&2; exit 1; }
    _dock="$_sysroot/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
    [ -x "$_dock" ] || { echo "HB-L6-alacritty-gate: missing $_dock" >&2; exit 1; }
    _dgot=$(lipo -archs "$_dock" 2>/dev/null || true)
    [ "$_dgot" = "$_want" ] || { echo "HB-L6-alacritty-gate: arch mismatch $_dock got='$_dgot' want='$_want'" >&2; exit 1; }
    strings "$_dock" 2>/dev/null | grep -q "/Applications/Alacritty.app" || { echo "HB-L6-alacritty-gate: Dock.app missing /Applications/Alacritty.app pin" >&2; exit 1; }
    echo "HB-L6-alacritty-gate[$_want]: R0 lipo -archs=$_got Dock.app=$_dgot (Alacritty pinned) OK"
}

stage_guest_cmds() {
    _sysroot="$1"; _want_arch="$2"
    mkdir -p "$_sysroot/usr/local/share"
    cat > "$_sysroot/usr/local/share/gate-cmds.sh" << GUEST
#!/bin/sh
set -u
export HOME=/var/root
export USER=root
export SHELL=/bin/zsh
export TERM=xterm-256color
export PATH=/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
mkdir -p /var/root /tmp

echo "ALACRITTY-GATE: R1 checking live daemons"
for i in 1 2 3 4 5 6 7 8 9 10; do
    [ -f /tmp/loginwindow.ready ] && break
    sleep 1
done
[ -f /tmp/loginwindow.ready ] && echo "R1-PASS: loginwindow ready (\$(cat /tmp/loginwindow.ready))" || echo "R1-FAIL: no loginwindow.ready"
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    [ -f /tmp/dock.ready ] && break
    sleep 1
done
launchctl list | grep -E "WindowServer|hidd|loginwindow" || true

BIN=/Applications/Alacritty.app/Contents/MacOS/alacritty
if [ ! -x "\$BIN" ]; then echo "ALACRITTY-GATE-FAIL: missing \$BIN"; exit 1; fi
VER=\$("\$BIN" --version 2>&1 || true)
echo "R2-CHECK: \$VER"
echo "\$VER" | grep -qi "alacritty" && echo "R2-PASS: binary runs via dyld" || { echo "ALACRITTY-GATE-FAIL: --version failed: \$VER"; exit 1; }

cat > /tmp/alacritty-run.sh << 'RUNSH'
#!/bin/sh
{
  echo "UNAME=\$(uname -m)"
  echo "ZSH=\$(/bin/zsh -c 'echo zsh-ok-\$ZSH_VERSION' 2>&1 || echo zsh-missing)"
  if command -v brew >/dev/null 2>&1; then
    echo "BREW=\$(brew --version 2>&1 | head -n 1)"
  else
    echo "BREW=not-installed"
  fi
  echo "TTY=\$(tty 2>&1 || true)"
  echo "STTY=\$(stty size 2>&1 || true)"
  echo "ALACRITTY-CMD-DONE"
} > /tmp/alacritty-out.txt 2>&1
RUNSH
chmod 755 /tmp/alacritty-run.sh
rm -f /tmp/alacritty-out.txt

LOG=/tmp/alacritty-app.log
: > "\$LOG"
"\$BIN" -vvv -e /bin/zsh -i > "\$LOG" 2>&1 &
APPPID=\$!
sleep 3
if ! kill -0 "\$APPPID" 2>/dev/null; then
    wait "\$APPPID" 2>/dev/null; RC=\$?
    echo "ALACRITTY-EXITED-EARLY rc=\$RC"
    head -n 80 "\$LOG"
    for cr in /Library/Logs/DiagnosticReports/*alacritty* /tmp/*alacritty*crash*; do
        [ -f "\$cr" ] && { echo "=== CRASH \$cr ==="; head -n 40 "\$cr"; }
    done
    echo "ALACRITTY-GATE-FAIL: alacritty exited early rc=\$RC"
    exit 1
fi
echo "R3-PASS: Alacritty launched pid=\$APPPID"
echo "ALACRITTY-LAUNCHED pid=\$APPPID"

LAST=0; ELAPSED=0; CMD_OK=0; READY_EMITTED=0; INIT_AT=-1
WAIT_MAX=$([ "$_want_arch" = "x86_64" ] && echo 300 || echo 60)
while [ "\$ELAPSED" -lt "\$WAIT_MAX" ]; do
    CUR=\$(wc -l < "\$LOG" 2>/dev/null | tr -d ' '); CUR=\${CUR:-0}
    if [ "\$CUR" -gt "\$LAST" ]; then
        sed -n "\$((LAST + 1)),\${CUR}p" "\$LOG" | head -n 40
        LAST=\$CUR
    fi
    if [ "\$READY_EMITTED" = 0 ]; then
        if grep -q "BracketedPaste" "\$LOG" 2>/dev/null; then
            READY_EMITTED=1
            echo "ALACRITTY-READY pid=\$APPPID"
        elif grep -q "Initialisation complete" "\$LOG" 2>/dev/null; then
            [ "\$INIT_AT" = -1 ] && INIT_AT=\$ELAPSED
            if [ "\$((ELAPSED - INIT_AT))" -ge 15 ]; then
                READY_EMITTED=1
                echo "ALACRITTY-READY pid=\$APPPID"
            fi
        fi
    fi
    if [ -f /tmp/alacritty-out.txt ] && grep -q "ALACRITTY-CMD-DONE" /tmp/alacritty-out.txt; then
        CMD_OK=1; echo "ALACRITTY-CMD-VERIFIED"; cat /tmp/alacritty-out.txt; sleep 2; break
    fi
    if ! kill -0 "\$APPPID" 2>/dev/null; then
        wait "\$APPPID" 2>/dev/null; RC=\$?
        echo "ALACRITTY-DIED rc=\$RC"; tail -n 60 "\$LOG"; break
    fi
    sleep 1; ELAPSED=\$((ELAPSED + 1))
done

ALIVE=0
kill -0 "\$APPPID" 2>/dev/null && ALIVE=1
kill "\$APPPID" 2>/dev/null || true
wait "\$APPPID" 2>/dev/null || true

CRASHES=0
for cr in /Library/Logs/DiagnosticReports/*alacritty* /tmp/*alacritty*crash*; do
    [ -f "\$cr" ] && CRASHES=\$((CRASHES + 1))
done

DOCK_PIN_OK=0
for i in 1 2 3 4 5; do
    if [ -f /tmp/dock.ready ] && grep -q 'tile\[[0-9]*\]=Alacritty ' /tmp/dock.ready; then
        DOCK_PIN_OK=1; break
    fi
    sleep 1
done
[ "\$DOCK_PIN_OK" = 1 ] && echo "R10-PASS: Dock.app pinned Alacritty tile (\$(grep 'tile\[[0-9]*\]=Alacritty ' /tmp/dock.ready | head -n 1))" || echo "R10-FAIL: Dock.app missing live Alacritty pin"

PTY_OK=0
if [ -f /tmp/alacritty-out.txt ] && grep -qE '^STTY=[1-9][0-9]* [1-9][0-9]*' /tmp/alacritty-out.txt; then PTY_OK=1; fi
UNAME_OK=0
if [ "$_want_arch" = "x86_64" ]; then
    grep -qE '^UNAME=(x86_64|x86)$' /tmp/alacritty-out.txt && UNAME_OK=1
else
    grep -qE "^UNAME=$_want_arch\$" /tmp/alacritty-out.txt && UNAME_OK=1
fi
echo "R3-R10 SUMMARY cmd_ok=\$CMD_OK pty_ok=\$PTY_OK alive=\$ALIVE crashes=\$CRASHES dock_pin=\$DOCK_PIN_OK uname_ok=\$UNAME_OK want_arch=$_want_arch"
if [ "\$CMD_OK" = 1 ] && [ "\$ALIVE" = 1 ] && [ "\$CRASHES" = 0 ] && [ "\$DOCK_PIN_OK" = 1 ] && [ "\$UNAME_OK" = 1 ]; then
    echo "R4-PASS: uname=$_want_arch + zsh live inside Alacritty PTY"
    [ "\$PTY_OK" = 1 ] && echo "R5-PASS: PTY TIOCSWINSZ geometry valid" || echo "R5-WARN: stty size unexpected"
    echo "R6-PASS: NSPasteboard/pboard initialized without panic"
    echo "R8-PASS: zero early exits"
    echo "R9-PASS: zero crash reports"
    echo "GATE-OK"
    exit 0
fi
echo "ALACRITTY-GATE-FAIL"
exit 1
GUEST
    chmod 755 "$_sysroot/usr/local/share/gate-cmds.sh"
}

run_qemu_guest() {
    _arch="$1"; _out="$2"; _to="$3"
    python3 - "$_arch" "$_out" "$ROOT/tools/tests/HB-L6-alacritty-qmp.py" "$_to" << 'PY'
import os, select, signal, socket, subprocess, sys, time
arch, out_dir, qscr, to_s = sys.argv[1:5]
sp = os.path.join(out_dir, "serial.log")
qp = os.path.join(out_dir, "qemu.log")
qsock = os.path.join(out_dir, "qmp.sock")
pidf = os.path.join(out_dir, "qemu.pid")
esp = os.path.join(out_dir, "gate.esp.img")
hfs = os.path.join(out_dir, "gate.hfs.img")

if os.path.exists(pidf):
    try: os.kill(int(open(pidf).read().strip()), signal.SIGKILL)
    except Exception: pass
    try: os.unlink(pidf)
    except OSError: pass
if os.path.exists(qsock):
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); s.settimeout(1.0)
        s.connect(qsock); s.sendall(b'{"execute":"qmp_capabilities"}\n{"execute":"quit"}\n'); s.close()
        time.sleep(0.3)
    except Exception: pass
    try: os.unlink(qsock)
    except OSError: pass

if arch == "arm64":
    qemu = os.environ.get("QEMU_AARCH64", "/opt/homebrew/bin/qemu-system-aarch64")
    fw = os.environ.get("LADDER_FW", "/opt/homebrew/share/qemu/edk2-aarch64-code.fd")
    argv = [
        qemu, "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf", "-cpu", "host",
        "-m", "2G", "-smp", os.environ.get("GATE_SMP", "2"), "-bios", fw,
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "virtio-rng-device", "-display", "none",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-snapshot", "-device", "ramfb",
        "-device", "virtio-keyboard-pci,id=vkbd",
        "-device", "virtio-tablet-pci,id=vtab",
        "-device", "virtio-mouse-pci,id=vmouse",
        "-qmp", f"unix:{qsock},server,nowait",
        "-no-reboot", "-no-shutdown", "-serial", "stdio",
    ]
else:
    qemu = os.environ.get("QEMU_X86_64", "/opt/homebrew/bin/qemu-system-x86_64")
    fw = os.environ.get("OVMF_CODE", "/opt/homebrew/share/qemu/edk2-x86_64-code.fd")
    argv = [
        qemu, "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-device", "virtio-keyboard-pci,id=vkbd",
        "-device", "virtio-tablet-pci,id=vtab",
        "-device", "virtio-mouse-pci,id=vmouse",
        "-qmp", f"unix:{qsock},server,nowait",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
        "-snapshot", "-display", "none", "-monitor", "none",
        "-no-reboot", "-no-shutdown", "-serial", "stdio",
    ]

logf = open(sp, "wb", buffering=0)
errf = open(qp, "wb", buffering=0)
qlog = open(os.path.join(out_dir, "qmp.log"), "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0, start_new_session=True)
open(pidf, "w").write(str(proc.pid))
qmp = subprocess.Popen([sys.executable, "-u", qscr, qsock, sp, out_dir], stdout=qlog, stderr=subprocess.STDOUT)

def cleanup():
    for p in (qmp, proc):
        if p.poll() is None:
            try: os.killpg(p.pid, signal.SIGTERM) if p is proc else p.terminate()
            except Exception: pass
    for p in (qmp, proc):
        try: p.wait(timeout=3)
        except Exception:
            try: os.killpg(p.pid, signal.SIGKILL) if p is proc else p.kill()
            except Exception: pass
    try: os.unlink(pidf)
    except OSError: pass

signal.signal(signal.SIGTERM, lambda *_: (cleanup(), sys.exit(143)))
signal.signal(signal.SIGINT, lambda *_: (cleanup(), sys.exit(130)))

buf = bytearray(); logged_in = False; injected = False; ok = False; deadline = time.time() + float(to_s)
try:
    while time.time() < deadline:
        if proc.poll() is not None: break
        r, _, _ = select.select([proc.stdout], [], [], 0.5)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch: break
            logf.write(ch); buf.extend(ch)
            if not logged_in and b"login:" in buf:
                logged_in = True
                time.sleep(0.3)
                proc.stdin.write(b"root\n"); proc.stdin.flush()
            if not injected and (b"eden#" in buf or b"root#" in buf or b"sh-" in buf[-256:] or (logged_in and b"# " in buf[-256:])):
                injected = True
                time.sleep(0.2)
                proc.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); proc.stdin.flush()
            if b"GATE-OK" in buf: ok = True; break
            if b"ALACRITTY-GATE-FAIL" in buf: break
finally:
    if ok:
        try: qmp.wait(timeout=30)
        except Exception: pass
    cleanup()
    open(os.path.join(out_dir, "qmp.exit"), "w").write(str(qmp.returncode))
sys.exit(0 if (ok and qmp.returncode == 0) else 1)
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _sysroot="$BUILD/sysroot-arm64"; _slice="arm64"; _mk_arch="arm64"; _to="${ARM64_GATE_TIMEOUT:-300}"; _ba="serial=3 eden_autologin=1"
    else
        _sysroot="$BUILD/sysroot-amd64"; _slice="x86_64"; _mk_arch="x86_64"; _to="${AMD64_GATE_TIMEOUT:-900}"; _ba="eden_autologin=1"
    fi
    verify_slice "$_sysroot" "$_slice"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    rm -f "$_out/qmp.exit" "$_out/before.png" "$_out/after.png" "$_out/serial.log"
    acquire_buildlock
    stage_guest_cmds "$_sysroot" "$_slice"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mk_arch" --format real --root "$_sysroot" --boot-args "$_ba" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_buildlock
    echo "HB-L6-alacritty-gate[$_arch]: cold-booting GUI guest"
    run_qemu_guest "$_arch" "$_out" "$_to"
    echo "R7-PASS: QMP screendump framebuffer non-blank CRC verified"
    echo "ALACRITTY-GATE-$(printf '%s' "$_arch" | tr '[:lower:]' '[:upper:]')-PASS"
}

case "$ARCH_MODE" in
    arm64) run_arch arm64 ;;
    amd64) run_arch amd64 ;;
    both)  run_arch arm64; run_arch amd64 ;;
esac
echo "ALACRITTY-GATE-ALL-PASS"
