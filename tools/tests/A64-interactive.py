#!/usr/bin/env python3
# A64-interactive: expect-style serial driver for A64-ladder R11/R12 (lane A3e).
#
# QEMU owns the transcript (socket chardev with logfile=, the tools/xnu-boot.sh
# mechanism); this driver only sends input and polls that logfile. Input is
# paced per character because the arm64 PL011 input path is polled by a
# 16 ms kernel thread (osfmk/console/serial_general.c serial_keyboard_poll),
# so a burst can overrun the UART holding register.
#
# Sentinels use shell arithmetic ($((6*7)) -> 42): the input echo in the log
# shows the literal expression, only real execution prints the value.
#
# Usage: A64-interactive.py SOCK LOG DONE SMP TIMEOUT_S [MODE]
# Writes per-check verdicts to stdout and a done-file (R11/R12 PASS|FAIL);
# exit 0 iff R11 and R12 both pass. All waits are bounded by TIMEOUT_S.
# MODE (lane A8 gate command sets, default "ladder" = R11/R12 above):
#   e2         login; settle; `ls /dev` + `mount`; log each diskN[sn] node
#              seen in the ls slice as A8-DISK <name>; done-file E2 PASS|FAIL
#   e3kextstat login; run /usr/local/bin/E3-kextstat (redirected, rc
#              echoed), cat its stdout+stderr, run the D2 probe, computed
#              gate marker; done-file E3KEXTSTAT PASS|FAIL
#   x4cc       login; run /usr/local/bin/X4ccprobe, computed done marker;
#              done-file X4CC PASS|FAIL
#   d9d11      login (lane A11, DarwinBoot D9a/D9b/D10/D11 gates);
#              /usr/local/bin/cftest (CF-PLIST-OK), rngtest (RNG-OK),
#              launchctl load of org.ravyn.d9b.plist written to /tmp by
#              heredoc (D9B-PLIST-OK), com.apple.syslogd/com.apple.notifyd
#              running from their LaunchDaemon plists and still up after
#              30 s (manual-load fallback recorded in evidence), launchctl
#              load of org.ravyn.xpctest.plist + xpctest client
#              (XPCTEST-OK); done-file D9D11 PASS|FAIL
#   e1smp      login (lane A10, E1/D3 gates); sysctl hw.ncpu/hw.activecpu,
#              /usr/local/bin/d3smpprobe, /usr/local/bin/e1commprobe, then a
#              soak (sleep 120 at -smp>1) watching for 'killed by signal'
#              (bsd/kern/kern_exit.c) in the soak window; done-file
#              E1SMP PASS|FAIL. notifyd presence in ps -ax is logged as a
#              non-gating A10-CHECK (notifyd is not staged in sysroot-arm64
#              today; see Docs/arm64/A10.md)
#   d12        login (lane A12, DarwinBoot D12 gate); mathtest (libm line
#              + rc0), fdntest (FDN-OK + rc0, per-check lines logged);
#              done-file D12 PASS|FAIL
#   d14        login (lane A12, DarwinBoot D14 gate); ls -l /dev/fb,
#              d14fbtest (D14-FB-OK + rc0), d14drawtest (D14-DRAW-MEM-OK +
#              D14-DRAW-FB-OK + rc0). The rc terminator after each /dev/fb
#              process is the process-exit-hang regression check (x86 fix
#              6a2dfbd30a); a timeout is FAIL evidence, never silence.
#              done-file D14 PASS|FAIL
#   desktop    login (lane A13, minimal desktop gate); /dev/fb +
#              /dev/input nodes, d16fbprobe precheck (ENXIO here is the
#              BLOCKED-VIDEO evidence: loader GOP handoff missing),
#              launchctl load org.ravyn.desktop, then serial-marker waits
#              DESK-READY -> DESK-CLICK (post-click fbprobe at the button
#              centre parsed from DESK-FB) -> TERM-OPEN -> TERM>> hi.
#              QMP clicks/keys are injected by tools/tests/a13-qmp.py.
#              done-file DESKTOP PASS|FAIL
#   proto      login; run /usr/local/bin/protohello (first protolang
#              program); PASS iff output `hello from protolang on eden`
#              and PROTO-RC=0; done-file PROTO PASS|FAIL
#   proto2     login; run /usr/local/bin/protohello-host (host-built
#              protolang hello) then the protohello control; PASS iff the
#              host binary prints the hello line with PROTO2-RC=0 and the
#              control still prints PROTO-RC=0; done-file PROTO2 PASS|FAIL
# Gate modes share the ladder login discipline (root, empty password,
# paced input, computed terminators) but write A8-CHECK verdicts.
import os
import re
import select
import socket
import sys
import time

CHAR_GAP_S = 0.03   # per-character pacing; poll thread period is 16 ms
SETTLE_S = 0.5      # let getty/shell finish arming input after its prompt
WAIT_CMD_S = 30.0   # per-command terminator deadline
WAIT_SHELL_S = 60.0

sock_path, log_path, done_path = sys.argv[1], sys.argv[2], sys.argv[3]
smp = int(sys.argv[4])
deadline = time.time() + float(sys.argv[5])
mode = sys.argv[6] if len(sys.argv) > 6 else "ladder"
if mode not in ("ladder", "e2", "e3kextstat", "x4cc", "e1smp", "d9d11",
               "d12", "d14", "desktop", "desktop2", "wsdraw", "wswin", "wsapple",
               "proto", "proto2", "compat", "compat19", "compat21", "compat22",
               "hidload",
               "hidboot", "a16", "net", "b4", "b13", "dyldp", "serial"):
    print("A8-CHECK bad-mode FAIL unknown MODE=%r" % mode, flush=True)
    open(done_path, "w").write("%s FAIL\n" % mode.upper())
    sys.exit(1)


def log(msg):
    print(msg, flush=True)


def read_log():
    try:
        with open(log_path, "rb") as f:
            return f.read()
    except OSError:
        return b""


def drain():
    # Keep the QEMU socket backend drained; the logfile is authoritative.
    try:
        while select.select([sock], [], [], 0)[0]:
            if not sock.recv(65536):
                break
    except OSError:
        pass


def send_paced(text):
    for ch in text:
        sock.sendall(ch.encode("utf-8"))
        drain()
        time.sleep(CHAR_GAP_S)


def wait_count(pattern, want, timeout, start=0):
    """True once `pattern` occurs >= want times in log[start:]."""
    end = time.time() + timeout
    while time.time() < end and time.time() < deadline:
        drain()
        if len(re.findall(pattern, read_log()[start:])) >= want:
            return True
        time.sleep(0.1)
    return False


def send_cmd(cmd, term_pat, timeout=WAIT_CMD_S):
    """Send cmd + computed terminator echo; wait for terminator in new output.
    Returns the new-output slice (bytes) or None on timeout."""
    start = len(read_log())
    send_paced(cmd + "\n")
    if not wait_count(term_pat, 1, timeout, start):
        return None
    return read_log()[start:]


b4_hung = False


def b4_stdio_relay(tag, port, pace=0.005, timeout=150.0):
    global b4_hung
    b4_hung = False
    """Bridge the serial socket to the host TLS server while B4-tls-probe
    runs in --stdio mode (no guest network needed). True iff done + rc0."""
    start = len(read_log())
    for _ch in "/usr/local/bin/B4-tls-probe --stdio; echo B4-STDIO-RC-$?\n":
        sock.sendall(_ch.encode("utf-8"))
        time.sleep(CHAR_GAP_S)
    buf = b""
    end = time.time() + 30.0
    while time.time() < end:
        if select.select([sock], [], [], 0.2)[0]:
            try:
                d = sock.recv(4096)
            except OSError:
                return False
            if not d:
                return False
            buf += d
            if b"B4-STDIO-BEGIN" in buf and b"\n" in buf[buf.index(b"B4-STDIO-BEGIN"):]:
                break
    if b"B4-STDIO-BEGIN" not in buf:
        log("B4-DIAG %s stdio-no-begin" % tag)
        return False
    i = buf.index(b"B4-STDIO-BEGIN")
    j = buf.index(b"\n", i)
    pending = buf[j + 1:]
    try:
        srv = socket.create_connection(("127.0.0.1", port), timeout=5)
    except OSError as e:
        log("B4-DIAG %s stdio-connect-fail %r" % (tag, e))
        try:
            sock.sendall(b"\x15\x03\x03\x00\x02\x02\x28")
        except OSError:
            pass
        wait_count(rb"B4-STDIO-RC-\d+", 1, 20.0, start)
        return False
    srv_open = True
    g = pending
    ok_end = False
    srvbuf = b""
    rr = None
    _lastrr = None
    _txb = 0
    CH = 64
    end = time.time() + timeout
    while time.time() < end:
        while b"\n" in g and not ok_end:
            _line, g = g.split(b"\n", 1)
            _line = _line.rstrip(b"\r")
            if _line.startswith(b"TX ") and srv_open:
                try:
                    _raw = bytes.fromhex(_line[3:].decode("ascii", "ignore"))
                    srv.sendall(_raw)
                    _txb += len(_raw)
                except (OSError, ValueError):
                    srv_open = False
            elif _line.startswith(b"RR "):
                try:
                    rr = int(_line[3:])
                    _lastrr = rr
                except ValueError:
                    rr = None
            elif _line.startswith(b"B4-STDIO-END") or _line.strip() == b"done":
                ok_end = True
                srv_open = False
        if ok_end:
            break
        if rr is not None and rr < len(srvbuf):
            _chunk = srvbuf[rr:rr + CH]
            _ck = rr & 0xff
            for _x in _chunk:
                _ck = (_ck + _x) & 0xff
            _frame = ("RX %d %s %02x\n" % (rr, _chunk.hex(), _ck)).encode()
            for _b in _frame:
                sock.sendall(bytes([_b]))
                time.sleep(pace)
            rr = None
        elif rr is not None and not srv_open:
            for _b in ("RE %d\n" % rr).encode():
                sock.sendall(bytes([_b]))
                time.sleep(pace)
            rr = None
        rl = [sock] + ([srv] if srv_open else [])
        r, _, _ = select.select(rl, [], [], 0.5)
        if sock in r:
            try:
                d = sock.recv(65536)
            except OSError:
                break
            if not d:
                break
            g += d
        if srv_open and srv in r:
            try:
                d = srv.recv(65536)
            except OSError:
                srv_open = False
                continue
            if not d:
                srv_open = False
                continue
            srvbuf += d
    log("B4-DIAG %s relay-stats srvbytes=%d txbytes=%d lastrr=%s okend=%d" % (tag, len(srvbuf), _txb, _lastrr, 1 if ok_end else 0))
    srv.close()
    if not ok_end:
        b4_hung = True
        log("B4-DIAG %s stdio-relay-timeout" % tag)
        try:
            for _b in b"AB\n":
                sock.sendall(bytes([_b]))
                time.sleep(pace)
        except OSError:
            pass
    wait_count(rb"B4-STDIO-RC-\d+", 1, 60.0, start)
    text = read_log()[start:].decode("utf-8", "replace")
    okrc = "B4-STDIO-RC-0" in text
    for _ln in text.splitlines():
        if "=" in _ln and "B4-STDIO" not in _ln:
            log("B4-DIAG %s %s" % (tag, _ln.strip()[:200]))
    return bool(okrc and "done" in text)


def verdict(check_id, ok, evidence):
    log("A3E-CHECK %s %s %s" % (check_id, "PASS" if ok else "FAIL", evidence))
    return ok


def recover():
    """Ctrl-C plus a probe command; True if the shell answers again."""
    try:
        send_paced("\x03")
        time.sleep(0.5)
        return send_cmd("echo A3E-RECOVER-$((5*5))", rb"A3E-RECOVER-25") is not None
    except OSError:
        return False


# --- connect (QEMU binds the socket asynchronously) -------------------------
sock = None
while time.time() < deadline:
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.connect(sock_path)
        break
    except OSError:
        if sock is not None:
            sock.close()
        sock = None
        time.sleep(0.25)
if sock is None:
    log("A3E-CHECK connect FAIL cannot connect to %s" % sock_path)
    _done = "R11 FAIL\nR12 FAIL\n" if mode == "ladder" else \
        "%s FAIL\n" % mode.upper()
    open(done_path, "w").write(_done)
    sys.exit(1)

results = {}          # check id -> bool
order = ["shell-alive", "uname", "id", "ls-root", "echo", "hosts",
         "procs", "mount", "ncpu", "date", "pipe-redir", "relogin"]


def run(cmd, term, check_id, patterns=()):
    """One command check. patterns: (regex, description) over new output."""
    out = send_cmd(cmd, term)
    if out is None:
        ok = verdict(check_id, False, "no terminator within %gs for: %s"
                     % (WAIT_CMD_S, cmd))
        results[check_id] = ok
        recover()  # a wedged command must not silently wedge every later check
        return ok
    bad = [d for pat, d in patterns if not re.search(pat, out)]
    ok = verdict(check_id, not bad,
                 "output ok" if not bad else "missing: " + ",".join(bad))
    results[check_id] = ok
    return True


try:
    if mode != "ladder":
        # --- A8 gate modes: same login discipline, gate command sets -------
        def gate_login():
            _end = time.time() + WAIT_SHELL_S
            while time.time() < _end:
                _l = read_log()
                if re.search(rb"login: ", _l) or b"single-user" in _l:
                    break
                drain()
                time.sleep(0.1)
            if re.search(rb"login: ", read_log()):
                time.sleep(SETTLE_S)
                if wait_count(rb"Password: ", 1, 0.2):
                    log("A8-WARN unexpected Password: prompt "
                        "(empty-password root expected)")
                    send_paced("\n")
                send_paced("root\n")
                alive = send_cmd("echo A8-ALIVE-$((6*7))", rb"A8-ALIVE-42",
                                 WAIT_SHELL_S)
                return alive is not None and b"Login incorrect" not in read_log()
            if mode in ("d12", "d14"):
                # Single-user fallback (GATE_BOOT_ARGS="-s"): the kernel passes
                # -s to launchd, which runs `launchctl bootstrap -S System -s`
                # -> a root shell on the console with no getty/login and no
                # LaunchDaemons (so a hanging daemon plist cannot block D12/
                # D14). Retry the alive probe while the shell arms input.
                for _ in range(8):
                    if send_cmd("echo A8-ALIVE-$((6*7))", rb"A8-ALIVE-42",
                                8.0) is not None:
                        return True
                    time.sleep(2)
            return False

        _ck_tag = "A10-CHECK" if mode == "e1smp" else \
            "A11-CHECK" if mode == "d9d11" else \
            "A12-CHECK" if mode in ("d12", "d14") else \
            "A13-CHECK" if mode in ("desktop", "desktop2", "hidload", "hidboot") else \
            "A14-CHECK" if mode in ("wsdraw", "wswin") else \
            "A22-CHECK" if mode == "compat22" else \
            "A21-CHECK" if mode == "compat21" else \
            "A19-CHECK" if mode == "compat19" else \
            "A15-CHECK" if mode == "compat" else \
            "A16-CHECK" if mode == "a16" else \
            "B1-CHECK" if mode == "net" else \
            "B4-CHECK" if mode == "b4" else \
            "PROTO-CHECK" if mode in ("proto", "proto2") else "A8-CHECK"

        def gate_verdict(cid, ok, evidence):
            log("%s %s %s %s" % (_ck_tag, cid, "PASS" if ok else "FAIL",
                                 evidence))
            return ok

        def gate_done(ok):
            with open(done_path, "w") as f:
                f.write("%s %s\n" % (mode.upper(),
                                     "PASS" if ok else "FAIL"))
            log("A8 %s %s" % (mode.upper(), "PASS" if ok else "FAIL"))
            sys.exit(0 if ok else 1)

        _login_ok = gate_login()
        if _login_ok:
            _login_ev = "root shell answered A8-ALIVE-42"
        elif b"ExitBootServices failed after retries" in read_log():
            _login_ev = ("BLOCKED-LOADER-EBS: loader ExitBootServices "
                         "failed after retries (kernel never entered)")
        else:
            _login_ev = "no login prompt / no shell echo within timeout"
        ok_login = gate_verdict("login", _login_ok, _login_ev)
        if not ok_login:
            gate_done(False)
        if mode == "e2":
            # Let IOKit matching settle (the x86 gate sleeps 60s; the root
            # already mounted before login:, so 15s covers a second disk).
            out = send_cmd("sleep 15; ls /dev; echo A8-END-DEV-$((9*9))",
                           rb"A8-END-DEV-81", 120.0)
            ok_dev = gate_verdict("devlist", out is not None,
                                  "ls /dev terminator seen")
            nodes = []
            if out is not None:
                nodes = sorted(set(m.decode() for m in re.findall(
                    rb"(?i)\b(r?disk\d+(?:s\d+)?)\b", out)))
                for n in nodes:
                    log("A8-DISK %s" % n)
            outm = send_cmd("mount; echo A8-END-MOUNT-$((9*9))",
                            rb"A8-END-MOUNT-81", 60.0)
            if outm is not None:
                for ln in outm.decode("utf-8", "replace").splitlines():
                    ln = ln.strip()
                    if " on / " in ln or "disk" in ln:
                        log("A8-DIAG mount %s" % ln[:160])
            gate_done(ok_dev)
        elif mode == "e3kextstat":
            out = send_cmd('/usr/local/bin/E3-kextstat > /tmp/E3KS.out '
                           '2>/tmp/E3KS.err; echo "E3KS-RC-$?"',
                           rb"E3KS-RC-\d+", 120.0)
            rc_ok = out is not None and re.search(rb"E3KS-RC-0\b", out)
            ok_ks = gate_verdict(
                "kextstat", bool(rc_ok),
                "exit 0" if rc_ok else
                ("no terminator in 120s (hang?)" if out is None
                 else "nonzero/silent exit"))
            if out is None:
                recover()
            out1 = send_cmd("cat /tmp/E3KS.out; "
                            "echo A8-END-CATKS-$((9*9))",
                            rb"A8-END-CATKS-81", 60.0)
            ok_cat = gate_verdict("kextstat-out", out1 is not None,
                                  "stdout terminator seen")
            out2 = send_cmd("cat /tmp/E3KS.err; "
                            "echo A8-END-CATERR-$((9*9))",
                            rb"A8-END-CATERR-81", 60.0)
            if out2 is not None:
                for ln in out2.decode("utf-8", "replace").splitlines():
                    ln = ln.strip()
                    if ln and "A8-END" not in ln and "cat " not in ln \
                            and "~ #" not in ln:
                        log("A8-DIAG kextstat-stderr %s" % ln[:160])
            gate_verdict("kextstat-err", out2 is not None,
                         "stderr terminator seen")
            out3 = send_cmd("/usr/local/bin/D2-kpi-kextstat; "
                            "echo A8-END-D2K-$((9*9))",
                            rb"A8-END-D2K-81", 60.0)
            ok_d2 = gate_verdict("d2probe", out3 is not None,
                                 "D2K terminator seen")
            out4 = send_cmd('echo "E3KS-GATE-$((7*8))"',
                            rb"E3KS-GATE-56", 60.0)
            ok_mk = gate_verdict("marker", out4 is not None,
                                 "computed gate marker executed")
            gate_done(bool(ok_ks and ok_cat and ok_d2 and ok_mk))
        elif mode == "e1smp":
            # Lane A10 (E1-smp-login / D3-smp arm64 path): SMP expectations
            # come from the SMP argument (the gate's own -smp value), never
            # from a hardcoded count. Gating checks: sysctl (ncpu and
            # activecpu == SMP), d3smpprobe (same values + threads spread
            # over >= SMP CPUs), e1commprobe (commpage PHYSICAL/LOGICAL/
            # NCPUS bytes == SMP -- the 5d6c00eaff/b2d90ff7c9 regression
            # pin), soak (no 'killed by signal' during the sleep window;
            # that string is the ravyn kernel's abnormal-exit log,
            # bsd/kern/kern_exit.c, so any daemon crash-loop counts).
            out = send_cmd("sysctl hw.ncpu hw.activecpu; "
                           "echo A10-END-SYSCTL-$((9*9))",
                           rb"A10-END-SYSCTL-81", 60.0)
            ncpu_m = re.search(rb"hw\.ncpu:\s*(\d+)", out) if out else None
            act_m = re.search(rb"hw\.activecpu:\s*(\d+)", out) if out else None
            ok_sys = bool(ncpu_m and act_m
                          and int(ncpu_m.group(1)) == smp
                          and int(act_m.group(1)) == smp)
            gate_verdict("sysctl", ok_sys,
                         "hw.ncpu/hw.activecpu == %d" % smp if ok_sys
                         else ("no terminator" if out is None
                               else "values: %r / %r" % (
                                   ncpu_m.group(1) if ncpu_m else None,
                                   act_m.group(1) if act_m else None)))
            outp = send_cmd("/usr/local/bin/d3smpprobe; echo A10-PROBE-RC-$?",
                            rb"A10-PROBE-RC-\d+", 120.0)
            def _int(pat, data):
                m = re.search(pat, data) if data else None
                return int(m.group(1)) if m else None
            p_ncpu = _int(rb"(?m)^D3-NCPU=(\d+)", outp)
            p_act = _int(rb"(?m)^D3-ACTIVECPU=(\d+)", outp)
            p_used = _int(rb"(?m)^D3-CPUS-USED=(\d+)", outp)
            # Guest tty ends lines \r\r\n (cycle312 A3e class): allow any
            # run of CR before end-of-line, not just one.
            ids_m = re.search(rb"(?m)^D3-CPUS=([0-9]+(?:,[0-9]+)*)\r*?$",
                              outp) if outp else None
            nids = len(ids_m.group(1).split(b",")) if ids_m else 0
            ok_probe = bool(p_ncpu == smp and p_act == smp
                            and p_used is not None and p_used >= smp
                            and nids >= p_used)
            gate_verdict("smpprobe", ok_probe,
                         "ncpu=%r active=%r used=%r ids=%d (want >=%d)" % (
                             p_ncpu, p_act, p_used, nids, smp)
                         if not ok_probe else
                         "ncpu/active=%d, %d CPUs used" % (smp, p_used))
            outc = send_cmd("/usr/local/bin/e1commprobe; "
                            "echo A10-END-COMM-$((9*9))",
                            rb"A10-END-COMM-81", 60.0)
            c_phys = _int(rb"(?m)^E1-COMM-PHYS=(\d+)", outc)
            c_log = _int(rb"(?m)^E1-COMM-LOGICAL=(\d+)", outc)
            c_ncpus = _int(rb"(?m)^E1-COMM-NCPUS=(\d+)", outc)
            ok_comm = bool(c_phys == smp and c_log == smp
                           and c_ncpus == smp)
            gate_verdict("commprobe", ok_comm,
                         "PHYS=%r LOGICAL=%r NCPUS=%r (want %d)" % (
                             c_phys, c_log, c_ncpus, smp) if not ok_comm
                         else "commpage PHYS/LOGICAL/NCPUS=%d" % smp)
            soak_s = 120 if smp > 1 else 5
            soak_start = len(read_log())
            outs = send_cmd("sleep %d; ps -ax; echo A10-END-SOAK-$((9*9))"
                            % soak_s, rb"A10-END-SOAK-81",
                            float(soak_s + 120))
            kills = read_log()[soak_start:].count(b"killed by signal")
            ok_soak = bool(outs is not None and kills == 0)
            gate_verdict("soak", ok_soak,
                         "sleep %ds window killed-by-signal=%d" % (
                             soak_s, kills))
            if outs is not None:
                has_notifyd = b"notifyd" in outs
                # Non-gating evidence: notifyd is not staged in
                # sysroot-arm64 today (Docs/arm64/A10.md), so its absence
                # must be visible here without failing the SMP gate.
                gate_verdict("notifyd-present", has_notifyd,
                             "notifyd in ps -ax" if has_notifyd else
                             "absent from ps -ax (not staged; see "
                             "Docs/arm64/A10.md)")
                for _ln in outs.decode("utf-8", "replace").splitlines():
                    _ln = _ln.strip()
                    if _ln and ("launchd" in _ln or "notifyd" in _ln
                                or "getty" in _ln):
                        log("A10-DIAG ps %s" % _ln[:160])
            gate_done(bool(ok_sys and ok_probe and ok_comm and ok_soak))
        elif mode == "d9d11":
            # Lane A11 (DarwinBoot D9a/D9b/D10/D11 on arm64). Same proofs as
            # the x86_64 gates (Docs/archive/DarwinBoot-log.md D9a/D9b/D10/
            # D11) through the interactive multi-user login: the arm64 boot
            # is not single-user, so launchd's builtin
            # `/bin/launchctl bootstrap -S System` (core.c
            # jobmgr_init_session) has already loaded every LaunchDaemon
            # plist before login: -- D10's post-exit multi-user state,
            # reached directly. Test-job plists are written to /tmp by
            # heredoc (verbatim from tools/tests/org.ravyn.{d9b,xpctest}
            # .plist) instead of staged in LaunchDaemons, so a staged
            # RunAtLoad test job can never fire at boot on any gate.
            D9B_PLIST = (
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                "<plist version=\"1.0\">\n<dict>\n"
                "\t<key>Label</key>\n\t<string>org.ravyn.d9b</string>\n"
                "\t<key>ProgramArguments</key>\n\t<array>\n"
                "\t\t<string>/bin/sh</string>\n\t\t<string>-c</string>\n"
                "\t\t<string>echo D9B-PLIST-OK &gt; /dev/console</string>\n"
                "\t</array>\n\t<key>RunAtLoad</key>\n\t<true/>\n"
                "</dict>\n</plist>\n")
            XPCTEST_PLIST = (
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                "<plist version=\"1.0\">\n<dict>\n"
                "\t<key>Label</key>\n\t<string>org.ravyn.xpctest</string>\n"
                "\t<key>ProgramArguments</key>\n\t<array>\n"
                "\t\t<string>/usr/local/bin/xpctest</string>\n"
                "\t\t<string>server</string>\n\t</array>\n"
                "\t<key>MachServices</key>\n\t<dict>\n"
                "\t\t<key>org.ravyn.xpctest</key>\n\t\t<true/>\n\t</dict>\n"
                "\t<key>StandardErrorPath</key>\n"
                "\t<string>/dev/console</string>\n"
                "</dict>\n</plist>\n")

            def write_plist(path, content, tag):
                script = ("cat > %s <<'A11EOF'\n%sA11EOF\n"
                          "echo %s-$((9*9))\n" % (path, content, tag))
                start = len(read_log())
                send_paced(script)
                return wait_count(tag.encode() + rb"-81", 1, 60.0, start)

            def daemons_in_list(out):
                # launchctl list prints labels + PIDs, never paths.
                return bool(out and re.search(rb"com\.apple\.syslogd", out)
                            and re.search(rb"com\.apple\.notifyd", out))

            def daemons_in_ps(out):
                return bool(out and re.search(rb"/usr/sbin/syslogd", out)
                            and re.search(rb"/usr/sbin/notifyd", out))

            # D9a: ICU + CoreFoundation parse an XML plist.
            out = send_cmd("/usr/local/bin/cftest; echo A11-CFTEST-RC-$?",
                           rb"A11-CFTEST-RC-\d+", 120.0)
            ok_cf = bool(out and re.search(
                rb"CF-PLIST-OK ravynos-d9a 42", out)
                and re.search(rb"A11-CFTEST-RC-0\b", out))
            gate_verdict("cftest-d9a", ok_cf,
                         "CF-PLIST-OK ravynos-d9a 42, rc0" if ok_cf
                         else "missing CF-PLIST-OK/rc0: %r" % (
                             out[-200:] if out else None))
            # D10 (entropy half): real getentropy/arc4random, not zeros.
            out = send_cmd("/usr/local/bin/rngtest; echo A11-RNG-RC-$?",
                           rb"A11-RNG-RC-\d+", 120.0)
            ok_rng = bool(out and re.search(rb"RNG-OK", out)
                          and re.search(rb"A11-RNG-RC-0\b", out))
            gate_verdict("rngtest-d10", ok_rng,
                         "RNG-OK rc0" if ok_rng else
                         "missing RNG-OK/rc0: %r" % (out[-200:] if out else None))
            # D9b: Apple launchctl loads a plist job; the job runs.
            ok_w = write_plist("/tmp/org.ravyn.d9b.plist", D9B_PLIST,
                               "A11-END-WD9B")
            _start = len(read_log())
            out = send_cmd("/bin/launchctl load /tmp/org.ravyn.d9b.plist; "
                           "sleep 3; echo A11-END-D9B-$((9*9))",
                           rb"A11-END-D9B-81", 60.0)
            ok_job = wait_count(rb"D9B-PLIST-OK", 1, 30.0, _start)
            ok_d9b = bool(ok_w and out is not None and ok_job)
            gate_verdict("launchctl-load-d9b", ok_d9b,
                         "plist written=%s load terminator=%s job output=%s"
                         % (ok_w, out is not None, ok_job))
            # --- A11 diagnostic (evidence only, never gating): round 2c
            # showed the syslogd plist load failing with `launch_msg(): No
            # such file or directory` while notifyd loads; the host Mac
            # loads the same plist shape (sockets fd passing). syslogd is
            # the only staged plist with a Sockets entry, so isolate:
            # V3 a minimal Sockets plist, V1 the real plist with Sockets
            # renamed, V2 the real plist with its socket path in /tmp.
            # Each job is removed right after, so labels never clash.
            VARIANTS = [
                ("V3", "/tmp/a11v3.plist", "org.ravyn.a11v3",
                 "cat > /tmp/a11v3.plist <<'A11V3EOF'\n"
                 "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                 "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                 "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                 "<plist version=\"1.0\">\n<dict>\n"
                 "\t<key>Label</key>\n\t<string>org.ravyn.a11v3</string>\n"
                 "\t<key>ProgramArguments</key>\n\t<array>\n"
                 "\t\t<string>/bin/sleep</string>\n\t\t<string>20</string>\n"
                 "\t</array>\n\t<key>RunAtLoad</key>\n\t<true/>\n"
                 "\t<key>Sockets</key>\n\t<dict>\n\t\t<key>Probe</key>\n"
                 "\t\t<dict>\n\t\t\t<key>SockPathName</key>\n"
                 "\t\t\t<string>/tmp/a11v3.sock</string>\n"
                 "\t\t\t<key>SockType</key>\n\t\t\t<string>dgram</string>\n"
                 "\t\t</dict>\n\t</dict>\n</dict>\n</plist>\nA11V3EOF\n"),
                ("V1", "/tmp/a11v1.plist", "com.apple.syslogd",
                 "sed 's#<key>Sockets</key>#<key>XSockets</key>#' "
                 "/usr/local/share/A11/LaunchDaemons/com.apple.syslogd.plist "
                 "> /tmp/a11v1.plist\n"),
                ("V2", "/tmp/a11v2.plist", "com.apple.syslogd",
                 "sed 's#/var/run/syslog#/tmp/a11s.sock#' "
                 "/usr/local/share/A11/LaunchDaemons/com.apple.syslogd.plist "
                 "> /tmp/a11v2.plist\n"),
                # V3b repeats V3 after its first run created the socket
                # file: unlink() then succeeds, so a stale errno from
                # unlink cannot explain a repeated ENOENT.
                ("V3b", "/tmp/a11v3.plist", "org.ravyn.a11v3", ""),
                # V7 pre-creates the socket path for the same reason,
                # with a fresh label/path.
                ("V7", "/tmp/a11v7.plist", "org.ravyn.a11v7",
                 "sed 's#/tmp/a11v3.sock#/tmp/a11v7.sock#; "
                 "s#org.ravyn.a11v3#org.ravyn.a11v7#' /tmp/a11v3.plist "
                 "> /tmp/a11v7.plist\n"
                 "touch /tmp/a11v7.sock\n"),
            ]
            for _tag, _path, _label, _prep in VARIANTS:
                _start = len(read_log())
                send_paced(_prep)
                send_cmd("/bin/launchctl load %s; /bin/launchctl remove %s "
                         "2>/dev/null; sleep 1; echo A11-END-%s-$((9*9))"
                         % (_path, _label, _tag),
                         ("A11-END-%s-81" % _tag).encode(), 60.0)
                _chunk = read_log()[_start:].decode("utf-8", "replace")
                _errs = []
                for _ln in _chunk.splitlines():
                    _ln = _ln.replace("\r", "").strip()
                    if ("launch_msg" in _ln or "overrides.plist" in _ln
                            or "Could not" in _ln or "error" in _ln.lower()):
                        _errs.append(_ln[-120:])
                log("A11-DIAG %s load errors: %s"
                    % (_tag, _errs[-3:] if _errs else "none"))
            # fd-passing primitive: launchctl must hand launchd the bound
            # socket fds with SCM_RIGHTS; if the kernel transfer itself
            # fails, no launchd-side fix can help (SCT-OK = kernel fine).
            out = send_cmd("/usr/local/bin/sctest; echo A11-SCT-RC-$?",
                           rb"A11-SCT-RC-\d+", 120.0)
            if out is not None:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    _ln = _ln.replace("\r", "").strip()
                    if _ln.startswith("SCT"):
                        log("A11-DIAG %s" % _ln[:160])
            # ROUND 5: localize the fd-passing failure. sock_dict_edit_entry
            # defaults to passive=true, so launchctl binds the socket and
            # hands launchd a fileport; the failure is in that path, not in
            # the plist or the path. ltest links the job.defs MIG user stub
            # and reports what launch_msg() hides: the kern_return_t, the
            # OOL-ports count sent and the reply. Modes are separate
            # processes (the launch connection is per-process):
            #   fileport  kernel fileport_makeport/makefd round-trip
            #   raw-nofd  SubmitJob without Sockets
            #   raw-empty SubmitJob, empty Sockets array (no fd)
            #   raw-fd1   one bound dgram fd, count n (elements; fixed liblaunch)
            #   raw-fd4   same, count n*4 (the old byte-count convention)
            #   raw-fd8   same, count n*8 (the pre-fix liblaunch line)
            #   msg-fd    public launch_msg() with the fd (launchctl path)
            _lstart = len(read_log())
            for _mode in ("fileport", "raw-nofd", "raw-empty",
                          "raw-fd1", "raw-fd4", "raw-fd8", "msg-fd"):
                out = send_cmd("/usr/local/bin/ltest %s; echo A11-LT-RC-$?"
                               % _mode, rb"A11-LT-RC-\d+", 120.0)
                if out is not None:
                    for _ln in out.decode("utf-8", "replace").splitlines():
                        _ln = _ln.replace("\r", "").strip()
                        if (_ln.startswith("LT")
                                or _ln.startswith("A11-LT-RC")):
                            log("A11-DIAG %s" % _ln[:200])
            for _ln in read_log()[_lstart:].decode("utf-8", "replace").splitlines():
                _ln = _ln.replace("\r", "").strip()
                if "launchd" in _ln and "A11-DIAG" not in _ln:
                    log("A11-DIAG launchd-side %s" % _ln[-160:])
            # D10 (daemons half): syslogd + notifyd from their staged
            # plists, still up 30 s later (D10-REPORT-2 equivalent), no
            # 'killed by signal' in the window. The plists live in
            # /usr/local/share/A11/LaunchDaemons, not LaunchDaemons:
            # BULKTEST cycle320 bisect showed syslogd autoloaded at the
            # multi-user bootstrap hangs the arm64 boot, and the x86_64
            # D10 gate also loaded them only after the single-user shell
            # exited. Load here = same launchd path, post-bootstrap.
            outm = send_cmd(
                "/bin/launchctl load "
                "/usr/local/share/A11/LaunchDaemons/com.apple.syslogd.plist; "
                "/bin/launchctl load "
                "/usr/local/share/A11/LaunchDaemons/com.apple.notifyd.plist; "
                "sleep 5; echo A11-END-MLOAD-$((9*9))",
                rb"A11-END-MLOAD-81", 90.0)
            outl = send_cmd("/bin/launchctl list; echo A11-END-LIST-$((9*9))",
                            rb"A11-END-LIST-81", 60.0)
            outp = send_cmd("/bin/ps axo pid,stat,command; "
                            "echo A11-END-PS-$((9*9))", rb"A11-END-PS-81", 60.0)
            ok_daemons = bool(daemons_in_list(outl) and daemons_in_ps(outp))
            via = "plist-load-post-login"
            if not ok_daemons:
                # notifyd has no KeepAlive: launchd may leave it inactive
                # until its Mach service is looked up. Kickstart both
                # loaded jobs; the plist still defines them, and the
                # evidence names this as a fallback.
                via = "launchctl-start-fallback"
                send_cmd("/bin/launchctl start com.apple.syslogd; "
                         "/bin/launchctl start com.apple.notifyd; "
                         "sleep 3; echo A11-END-MSTART-$((9*9))",
                         rb"A11-END-MSTART-81", 60.0)
                outl = send_cmd("/bin/launchctl list; "
                                "echo A11-END-LIST3-$((9*9))",
                                rb"A11-END-LIST3-81", 60.0)
                outp = send_cmd("/bin/ps axo pid,stat,command; "
                                "echo A11-END-PS3-$((9*9))",
                                rb"A11-END-PS3-81", 60.0)
                ok_daemons = bool(daemons_in_list(outl)
                                  and daemons_in_ps(outp))
            gate_verdict("daemons-from-plists-d10", ok_daemons,
                         "syslogd+notifyd in launchctl list and ps (%s)" % via
                         if ok_daemons else
                         "not both in launchctl list and ps after %s "
                         "(load terminator=%s)" % (via, outm is not None))
            _kstart = len(read_log())
            outs = send_cmd("sleep 30; /bin/ps axo pid,stat,command; "
                            "echo A11-END-STAYUP-$((9*9))",
                            rb"A11-END-STAYUP-81", 120.0)
            kills = read_log()[_kstart:].count(b"killed by signal")
            ok_stay = bool(outs and re.search(rb"/usr/sbin/syslogd", outs)
                           and re.search(rb"/usr/sbin/notifyd", outs)
                           and kills == 0)
            gate_verdict("daemons-stayup-d10", ok_stay,
                         "both Ss after 30s, killed-by-signal=%d" % kills
                         if ok_stay else
                         "gone or killed-by-signal=%d after 30s" % kills)
            # D11: XPC client/server round-trip through launchd.
            ok_w = write_plist("/tmp/org.ravyn.xpctest.plist", XPCTEST_PLIST,
                               "A11-END-WXPC")
            out = send_cmd("/bin/launchctl load /tmp/org.ravyn.xpctest.plist; "
                           "sleep 2; echo A11-END-LXPC-$((9*9))",
                           rb"A11-END-LXPC-81", 60.0)
            ok_load = bool(ok_w and out is not None)
            out = send_cmd("/usr/local/bin/xpctest client; "
                           "echo A11-XPC-RC-$?", rb"A11-XPC-RC-\d+", 120.0)
            ok_xpc = bool(out and re.search(rb"XPCTEST-OK", out)
                          and b"sum=42" in out and b"sum=82" in out
                          and b"sum=122" in out
                          and re.search(rb"A11-XPC-RC-0\b", out))
            retry = ""
            if ok_load and not ok_xpc:
                # Server check-in race (launch-on-demand): one retry after
                # a settle, recorded in the evidence either way.
                retry = " (1 retry after 5s settle)"
                send_cmd("sleep 5; echo A11-END-SETTLE-$((9*9))",
                         rb"A11-END-SETTLE-81", 60.0)
                out = send_cmd("/usr/local/bin/xpctest client; "
                               "echo A11-XPC-RC-$?", rb"A11-XPC-RC-\d+",
                               120.0)
                ok_xpc = bool(out and re.search(rb"XPCTEST-OK", out)
                              and b"sum=42" in out and b"sum=82" in out
                              and b"sum=122" in out
                              and re.search(rb"A11-XPC-RC-0\b", out))
            gate_verdict("xpctest-d11", bool(ok_load and ok_xpc),
                         "XPCTEST-OK sums 42/82/122 rc0%s" % retry
                         if (ok_load and ok_xpc) else
                         "load=%s client-ok=%s%s: %r" % (
                             ok_load, ok_xpc, retry,
                             out[-200:] if out else None))
            gate_done(bool(ok_cf and ok_rng and ok_d9b and ok_daemons
                          and ok_stay and ok_load and ok_xpc))
        elif mode == "d12":
            # Lane A12 (DarwinBoot D12 on arm64): libm (mathtest) and a
            # Foundation tool (fdntest) run in the guest. Same proofs as
            # the x86_64 d12 gate (tools/tests/gates/d12-serial.txt):
            # mathtest prints its value line and exits 0; fdntest prints
            # FDN-OK only when every check passes and exits 0. Per-check
            # fdn: lines are logged as evidence so a failure names itself.
            out = send_cmd("/usr/local/bin/mathtest; echo A12-MATH-RC-$?",
                           rb"A12-MATH-RC-\d+", 120.0)
            ok_math = bool(out and re.search(rb"pow=1448\.", out)
                           and re.search(rb"up=3\.0", out)
                           and re.search(rb"A12-MATH-RC-0\b", out))
            gate_verdict("mathtest-d12", ok_math,
                         "pow=1448.x up=3.0 rc0" if ok_math else
                         "missing pow/up/rc0: %r" % (out[-200:] if out else None))
            out = send_cmd("/usr/local/bin/fdntest; echo A12-FDN-RC-$?",
                           rb"A12-FDN-RC-\d+", 120.0)
            ok_fdn = bool(out and re.search(rb"FDN-OK", out)
                          and re.search(rb"A12-FDN-RC-0\b", out))
            if out is not None:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    _ln = _ln.strip()
                    if _ln.startswith(("fdn:", "A12-NEXT", "A12-CRASH")):
                        log("A12-DIAG %s" % _ln[:160])
            gate_verdict("fdntest-d12", ok_fdn,
                         "FDN-OK rc0" if ok_fdn else
                         "missing FDN-OK/rc0: %r" % (out[-200:] if out else None))
            # Lane A17: arch-neutral wall-clock check. `date -u +%s` is the
            # same gettimeofday(2) source Foundation and the kernel use, so
            # this proves the guest UTC epoch, not just libc formatting;
            # compared against this host's UTC within 15 s.
            out = send_cmd("date -u '+A17-GUEST-EPOCH-%s'; echo A17-DATE-RC-$?",
                           rb"A17-DATE-RC-\d+", 60.0)
            guest_epoch = None
            if out:
                m = re.search(rb"A17-GUEST-EPOCH-(\d+)", out)
                if m:
                    guest_epoch = int(m.group(1))
            host_epoch = int(time.time())
            ok_time = bool(guest_epoch is not None
                           and abs(guest_epoch - host_epoch) <= 15)
            gate_verdict("time-d12", ok_time,
                         "guest=%s host=%s delta=%ss" % (
                             guest_epoch, host_epoch,
                             None if guest_epoch is None
                             else guest_epoch - host_epoch))
            gate_done(bool(ok_math and ok_fdn and ok_time))
        elif mode == "d14":
            # Lane A12 (DarwinBoot D14 on arm64): /dev/fb is a real,
            # mappable GOP framebuffer and CoreGraphics draws into it.
            # The loader must have filled boot_args.Video from EFI GOP
            # (fill_video_from_gop_arm64 in uefi_stub_arm64.c) and QEMU must
            # present a GOP device with a linear framebuffer (gate-boot
            # defaults to -device ramfb; virtio-gpu-pci is Blt-only). Each
            # probe's rc terminator doubles as the process-exit-hang check:
            # the x86_64 defect (close() hang in fileproc_drain, fixed by
            # 6a2dfbd30a) would show as a 120s timeout here, reported as
            # FAIL evidence after Ctrl-C recovery, never as silence.
            for _ln in read_log().decode("utf-8", "replace").splitlines():
                if "GOP framebuffer" in _ln or "no linear framebuffer" in _ln:
                    log("A12-DIAG loader %s" % _ln.strip()[:160])
            outn = send_cmd("ls -l /dev/fb; echo A12-END-FBNODE-$((9*9))",
                            rb"A12-END-FBNODE-81", 60.0)
            ok_node = bool(outn and re.search(rb"/dev/fb", outn))
            gate_verdict("fb-node", ok_node,
                         "/dev/fb listed" if ok_node else
                         "no /dev/fb in ls output: %r" % (
                             outn[-200:] if outn else None))
            out = send_cmd("/usr/local/bin/d14fbtest; echo A12-FB-RC-$?",
                           rb"A12-FB-RC-\d+", 120.0)
            if out is None:
                recover()
                ok_fb = False
                fb_ev = ("no terminator in 120s (exit hang? or "
                         "open/mmap blocked)")
            else:
                m = re.search(rb"D14-FB-(?:OK|FAIL)[^\r\n]*", out)
                ok_fb = bool(re.search(rb"D14-FB-OK", out)
                             and re.search(rb"A12-FB-RC-0\b", out))
                fb_ev = (m.group(0).decode("utf-8", "replace")[:120]
                         if m else "no D14-FB verdict line: %r"
                         % (out[-200:],))
            gate_verdict("d14fbtest", ok_fb, fb_ev)
            out = send_cmd("/usr/local/bin/d14drawtest; echo A12-DRAW-RC-$?",
                           rb"A12-DRAW-RC-\d+", 120.0)
            if out is None:
                recover()
                ok_draw = False
                draw_ev = "no terminator in 120s (exit hang?)"
            else:
                m = re.search(rb"D14-DRAW-[^\r\n]*", out)
                ok_draw = bool(re.search(rb"D14-DRAW-MEM-OK", out)
                               and re.search(rb"D14-DRAW-FB-OK", out)
                               and re.search(rb"A12-DRAW-RC-0\b", out))
                draw_ev = (m.group(0).decode("utf-8", "replace")[:120]
                           if m else "no D14-DRAW verdict: %r"
                           % (out[-200:],))
            gate_verdict("d14drawtest", ok_draw, draw_ev)
            gate_done(bool(ok_node and ok_fb and ok_draw))
        elif mode == "desktop":
            # Lane A13 (minimal desktop): drawn desktop + clickable
            # button + Terminal menu opening a shell on a pty. The
            # serial side launches ravyndesk via launchd; all pointer/
            # keyboard stimulus comes from a13-qmp.py over QMP, synced
            # through the DESK-*/TERM-* markers ravyndesk writes to
            # /dev/console (this serial log). Per-check verdicts name
            # the failing stage; a missing GOP handoff fails fast as
            # BLOCKED-VIDEO evidence instead of a generic timeout.
            for _ln in read_log().decode("utf-8", "replace").splitlines():
                if "GOP framebuffer" in _ln or "no linear framebuffer" in _ln:
                    log("A13-DIAG loader %s" % _ln.strip()[:160])
            outn = send_cmd(
                "ls -l /dev/fb /dev/input/event0 /dev/input/event1 "
                "/usr/local/bin/ravyndesk /usr/local/bin/d16fbprobe "
                "/System/Library/LaunchDaemons/org.ravyn.desktop.plist; "
                "echo A13-END-NODES-$((9*9))", rb"A13-END-NODES-81", 60.0)
            ok_nodes = bool(outn and re.search(rb"/dev/fb", outn)
                            and re.search(rb"ravyndesk", outn))
            gate_verdict("nodes", ok_nodes,
                         "fb+evdev+ravyndesk listed" if ok_nodes else
                         "missing nodes/binaries: %r" % (outn[-200:] if outn else None,))
            out = send_cmd("/usr/local/bin/d16fbprobe pre 10 10; "
                           "echo A13-PROBE-RC-$?", rb"A13-PROBE-RC-\d+", 60.0)
            ok_fb = bool(out and re.search(rb"FBPROBE pre \(10,10\)=0x", out)
                         and re.search(rb"A13-PROBE-RC-0\b", out))
            gate_verdict("fb-open", ok_fb,
                         "FBPROBE pre ok" if ok_fb else
                         "BLOCKED-VIDEO: /dev/fb unusable (loader GOP "
                         "handoff missing?): %r" % (out[-200:] if out else None,))
            if not ok_fb:
                gate_done(False)
            # The staged plist has no RunAtLoad (it must not fire at boot
            # on other gates), so load+start: `launchctl start` is the
            # standard trigger for an already-loaded job.
            out = send_cmd("/bin/launchctl load "
                           "/System/Library/LaunchDaemons/org.ravyn.desktop.plist; "
                           "echo A13-LOAD-RC-$?; "
                           "/bin/launchctl start org.ravyn.desktop; "
                           "echo A13-START-RC-$?", rb"A13-START-RC-\d+", 60.0)
            ok_load = bool(out and re.search(rb"A13-LOAD-RC-0\b", out)
                           and re.search(rb"A13-START-RC-0\b", out))
            gate_verdict("launch-load", ok_load,
                         "load+start rc0" if ok_load else
                         "launchctl load/start failed: %r" % (out[-200:] if out else None,))
            ok_ready = wait_count(rb"DESK-READY", 1, 120.0)
            if not ok_ready:
                m = re.search(rb"DESK-FAIL[^\r\n]*",
                              read_log().decode("utf-8", "replace"))
                gate_verdict("desk-ready", False,
                             "no DESK-READY; %s" % (m.group(0)[:160] if m
                             else "no DESK-FAIL line either"))
                gate_done(False)
            gate_verdict("desk-ready", True, "DESK-READY seen")
            geo = re.search(rb"DESK-FB (\d+)x(\d+)", read_log())
            fb_w = int(geo.group(1)) if geo else 0
            fb_h = int(geo.group(2)) if geo else 0
            log("A13-DIAG geometry %sx%s" % (fb_w, fb_h))
            if os.environ.get("A13_DRAW_ONLY") == "1":
                # Partial evidence mode for kernels without the virtio
                # input producer: the drawn desktop is still provable
                # from shot1; click/terminal checks belong to the full
                # gate and are not counted here (a13-qmp.py and
                # a13-checkshots.py apply the same switch). Wait for
                # the shot first: gate-boot kills QEMU as soon as this
                # driver writes done.
                qmp_log = os.path.join(os.path.dirname(done_path),
                                       "qmp.log")
                shot_ok = False
                deadline2 = time.time() + 60.0
                while time.time() < deadline2:
                    try:
                        with open(qmp_log, "rb") as qf:
                            if b"SHOT shot1.ppm ok" in qf.read():
                                shot_ok = True
                                break
                    except OSError:
                        pass
                    time.sleep(0.25)
                gate_verdict("draw-only", shot_ok,
                             "desktop drawn, shot1 taken "
                             "(click/terminal not exercised)" if shot_ok else
                             "no shot1 from a13-qmp within 60s "
                             "(see qmp.log)")
                gate_done(bool(ok_nodes and ok_fb and ok_load and shot_ok))
            ok_click = wait_count(rb"DESK-CLICK \d+", 1, 180.0)
            gate_verdict("button-click", ok_click,
                         "DESK-CLICK seen (ravyndesk logged the click)"
                         if ok_click else
                         "no DESK-CLICK in 180s (QMP click missed? input producer dead?)")
            ok_btn_px = False
            if ok_click and fb_w and fb_h:
                bx = fb_w // 2
                by = int(fb_h * 55 / 100)
                out = send_cmd("/usr/local/bin/d16fbprobe clicked %d %d; "
                               "echo A13-BTN-RC-$?" % (bx, by),
                               rb"A13-BTN-RC-\d+", 60.0)
                # button centre carries the Clicked xN label glyphs; the
                # persistent state is also in the DESK-CLICK marker, and
                # the PPM shot2 check pins the fill colour host-side.
                ok_btn_px = bool(out and re.search(
                    rb"FBPROBE clicked \(\d+,\d+\)=0x[0-9a-fA-F]+", out))
                if out:
                    for _ln in out.decode("utf-8", "replace").splitlines():
                        if "FBPROBE clicked" in _ln:
                            log("A13-DIAG %s" % _ln.strip()[:160])
            gate_verdict("button-pixel", bool(ok_btn_px),
                         "post-click fbprobe answered" if ok_btn_px else
                         "post-click fbprobe missing: %r" % (out[-200:] if out else None,))
            ok_term = wait_count(rb"TERM-OPEN", 1, 120.0)
            gate_verdict("term-open", ok_term,
                         "TERM-OPEN seen" if ok_term else
                         "no TERM-OPEN in 120s (menu click missed?)")
            out = send_cmd("/bin/ps -ax | grep -E 'ravyndesk|zsh'; "
                           "echo A13-PS-END-$((9*9))", rb"A13-PS-END-81", 60.0)
            if out:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    if "ravyndesk" in _ln or "zsh" in _ln:
                        log("A13-DIAG ps %s" % _ln.strip()[:160])
            ok_hi = wait_count(rb"TERM>> hi\r*\n", 1, 120.0)
            gate_verdict("term-echo-hi", ok_hi,
                         "TERM>> hi mirrored from pty (shell ran echo hi)"
                         if ok_hi else
                         "no TERM>> hi in 120s (keys not reaching shell? pty dead?)")
            gate_done(bool(ok_nodes and ok_fb and ok_load and ok_click
                           and ok_term and ok_hi))
        elif mode == "desktop2":
            # Lane A13 commit-gate path: the desktop through WindowServer +
            # AppKit. A14's WindowServer must be up and composing; this
            # driver then launches RavynDesktop.app (NSMenu Shell>Terminal,
            # NSButton) and waits for the markers its qmp stimulus causes.
            # A24: env-gated key-routing trace markers (WS + AppKit).
            send_cmd("export A24_TRACE=1; echo A24-TRACE-$((3*3))",
                     rb"A24-TRACE-9", 30.0)
            for _ln in read_log().decode("utf-8", "replace").splitlines():
                if "GOP framebuffer" in _ln or "no linear framebuffer" in _ln:
                    log("A13-DIAG loader %s" % _ln.strip()[:160])
            outn = send_cmd(
                "ls -l /dev/fb /usr/local/bin/WindowServer "
                "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist "
                "/Applications/RavynDesktop.app/Contents/MacOS/RavynDesktopApp "
                "/Applications/Terminal.app/Contents/MacOS/Terminal; "
                "echo A13-END-NODES-$((9*9))", rb"A13-END-NODES-81", 60.0)
            ok_nodes = bool(outn and re.search(rb"/dev/fb", outn)
                            and re.search(rb"WindowServer", outn)
                            and re.search(rb"org.ravyn.wsdraw.plist", outn)
                            and re.search(rb"RavynDesktopApp", outn)
                            and re.search(rb"Terminal", outn))
            gate_verdict("nodes", ok_nodes,
                         "fb+WindowServer+apps+plist listed" if ok_nodes else
                         "missing nodes/binaries: %r"
                         % (outn[-240:] if outn else None,))
            out = send_cmd("/usr/local/bin/d16fbprobe pre 10 10; "
                           "echo A13-PROBE-RC-$?", rb"A13-PROBE-RC-\d+", 60.0)
            ok_fb = bool(out and re.search(rb"FBPROBE pre \(10,10\)=0x", out)
                         and re.search(rb"A13-PROBE-RC-0\b", out))
            gate_verdict("fb-open", ok_fb,
                         "FBPROBE pre ok" if ok_fb else
                         "BLOCKED-VIDEO: /dev/fb unusable: %r"
                         % (out[-200:] if out else None,))
            if not ok_fb:
                gate_done(False)
            # A24: launchd-started WindowServer does not inherit the shell
            # export above; setenv makes A24_TRACE visible to it too.
            send_cmd("launchctl setenv A24_TRACE 1; echo A24-LCTL-$?; "
                     "launchctl getenv A24_TRACE; echo A24-LGET-$?",
                     rb"A24-LGET-", 30.0)
            out = send_cmd("/bin/launchctl load "
                           "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist; "
                           "echo A13-WSL-RC-$?; "
                           "/bin/launchctl start com.ravynos.WindowServer; "
                           "echo A13-WSS-RC-$?",
                           rb"A13-WSS-RC-\d+", 60.0)
            ok_ws = bool(out and re.search(rb"A13-WSL-RC-0\b", out)
                         and re.search(rb"A13-WSS-RC-0\b", out))
            ok_draw = wait_count(rb"D16WS-DRAW-OK", 1, 60.0)
            used_direct = False
            if not ok_draw:
                send_cmd("/bin/launchctl unload "
                         "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist; "
                         "RV_DRAW_PROOF=1 LIBINPUT_QUIRKS_DIR=/System/Library/"
                         "CoreServices/WindowServer.app/Contents/Resources "
                         "/System/Library/CoreServices/WindowServer.app/Contents"
                         "/MacOS/WindowServer -x >/dev/console 2>&1 & "
                         "echo A13-WSD-$((7*7))", rb"A13-WSD-49", 30.0)
                used_direct = True
                ok_draw = wait_count(rb"D16WS-DRAW-OK", 1, 120.0)
            gate_verdict("ws-draw", bool(ok_draw),
                         "WindowServer D16WS-DRAW-OK (%s)"
                         % ("direct" if used_direct else "launchd")
                         if ok_draw else
                         "no D16WS-DRAW-OK in 180s (A14 WindowServer)")
            if not ok_draw:
                gate_done(False)
            # Run the AppKit desktop client; stdout to the serial console so
            # its markers are visible to this driver and the host QMP script.
            send_cmd("MallocScribble=1 A13_POOLPRINT=1 "
                     "SHELL=/usr/local/bin/a13-shell "
                     "RAVYN_TERMINAL=/Applications/Terminal.app/Contents/MacOS/"
                     "Terminal /Applications/RavynDesktop.app/Contents/MacOS/"
                     "RavynDesktopApp >/dev/console 2>&1 & "
                     "echo A13-APP-START-$((7*7))", rb"A13-APP-START-49", 30.0)
            ok_ready = wait_count(rb"DESKTOP-APP-READY", 1, 120.0)
            gate_verdict("app-ready", ok_ready,
                         "DESKTOP-APP-READY seen" if ok_ready else
                         "AppKit desktop client did not start (NSApplication/"
                         "WindowServer connection)")
            ok_click = wait_count(rb"DESKTOP-BUTTON-CLICK \d+", 1, 120.0)
            gate_verdict("button-click", ok_click,
                         "DESKTOP-BUTTON-CLICK seen" if ok_click else
                         "no button click in 120s (QMP/tablet -> WSInput)")
            ok_term = wait_count(rb"DESKTOP-TERMINAL-START \d+", 1, 120.0)
            gate_verdict("menu-terminal", ok_term,
                         "NSMenu Terminal item launched Terminal.app" if ok_term
                         else "no DESKTOP-TERMINAL-START (menu click routing: "
                              "SystemUIServer not staged?)")
            ok_shell = wait_count(rb"A13-SHELL-OK", 1, 120.0)
            gate_verdict("term-shell", ok_shell,
                         "Terminal.app started the gate shell" if ok_shell
                         else "no A13-SHELL-OK (terminal app did not run the "
                              "pty shell)")
            # The zsh preexec hook in a13-shell mirrors the typed line to
            # /dev/console: this proves the QMP keystrokes travelled
            # QMP -> WSInput/IOHID -> Terminal.app -> pty -> zsh.
            ok_hi = wait_count(rb"A13-SHELL-CMD echo hi", 1, 120.0)
            gate_verdict("term-echo-hi", ok_hi,
                         "zsh received typed 'echo hi' through the terminal"
                         if ok_hi else
                         "no A13-SHELL-CMD echo hi in 120s (keys not reaching "
                         "the terminal shell)")
            gate_done(bool(ok_nodes and ok_fb and ok_draw and ok_ready
                           and ok_click and ok_term and ok_shell and ok_hi))
        elif mode in ("wsdraw", "wswin", "wsapple"):
            # Lane A14 (WindowServer draws on arm64): launch the staged
            # WindowServer.app under launchd with RV_DRAW_PROOF, wait for
            # its own D16WS-DRAW-OK marker (it cleared the desktop and
            # painted the proof rect through /dev/fb), then read the same
            # framebuffer back with d16fbprobe. The QMP screendump +
            # a14-checkshots.py prove the visible scanout host-side; this
            # side proves the guest-side draw and that the process lives.
            for _ln in read_log().decode("utf-8", "replace").splitlines():
                if "GOP framebuffer" in _ln or "no linear framebuffer" in _ln:
                    log("A14-DIAG loader %s" % _ln.strip()[:160])
            # AppKit load evidence (non-gating): the compositor links the
            # same framework chain; a broken arm64 AppKit would point at
            # the build before any WindowServer diagnosis is attempted.
            outa = send_cmd("/usr/local/bin/d16appkit; echo A14-APPKIT-RC-$?",
                            rb"A14-APPKIT-RC-\d+", 90.0)
            ok_appkit = bool(outa and re.search(rb"D16-APPKIT-OK", outa)
                             and re.search(rb"A14-APPKIT-RC-0\b", outa))
            gate_verdict("appkit-load", ok_appkit,
                         "D16-APPKIT-OK rc0" if ok_appkit else
                         "d16appkit failed (non-gating): %r"
                         % (outa[-200:] if outa else None,))
            # A14 round 4: NSLog() itself SIGSEGVs between main.m's M2b and
            # M2c; this probe announces each Foundation stage with write(2)
            # so the last marker names the faulting call.  Non-gating.
            outl = send_cmd("/usr/local/bin/a14-nslogprobe; "
                            "echo A14-NSLOGP-RC-$?", rb"A14-NSLOGP-RC-\d+", 120.0)
            for _ln in (outl or b"").decode("utf-8", "replace").splitlines():
                if _ln.startswith(("P1", "P3", "P8", "P9", "Q1", "Q2", "Q3",
                                   "Q4", "Q5", "Q6", "A14-NSLOGPROBE",
                                   "A14-PROBE", "BT")) or \
                   "Segmentation" in _ln or "signal" in _ln:
                    log("A14-DIAG nslogprobe %s" % _ln.strip()[:160])
            if not outl:
                log("A14-DIAG nslogprobe no output")
            outn = send_cmd(
                "ls -l /dev/fb /usr/local/bin/WindowServer "
                "/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer "
                "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist; "
                "echo A14-END-NODES-$((9*9))", rb"A14-END-NODES-81", 60.0)
            ok_nodes = bool(outn and re.search(rb"/dev/fb", outn)
                            and re.search(rb"WindowServer", outn)
                            and re.search(rb"org.ravyn.wsdraw.plist", outn))
            gate_verdict("nodes", ok_nodes,
                         "fb+WindowServer+plist listed" if ok_nodes else
                         "missing nodes/binaries: %r" % (outn[-200:] if outn else None,))
            out = send_cmd("/usr/local/bin/d16fbprobe pre 10 10; "
                           "echo A14-PRE-RC-$?", rb"A14-PRE-RC-\d+", 60.0)
            ok_fb = bool(out and re.search(rb"FBPROBE pre \(10,10\)=0x", out)
                         and re.search(rb"A14-PRE-RC-0\b", out))
            gate_verdict("fb-open", ok_fb,
                         "FBPROBE pre ok" if ok_fb else
                         "BLOCKED-VIDEO: /dev/fb unusable (loader GOP "
                         "handoff missing?): %r" % (out[-200:] if out else None,))
            if not ok_fb:
                gate_done(False)
            if mode == "wsapple":
                # Apple job identity: load com.apple.WindowServer.plist and
                # start its label; the server must check in
                # com.apple.windowserver (kr=0) and draw.  The legacy job is
                # unloaded first so it cannot hold any of the names.
                _plist = ("/System/Library/LaunchDaemons/"
                          "com.apple.WindowServer.plist")
                _label = "com.apple.WindowServer"
                _pre = ("/bin/launchctl unload "
                        "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist "
                        ">/dev/null 2>&1; ")
            else:
                _plist = ("/System/Library/LaunchDaemons/"
                          "org.ravyn.wsdraw.plist")
                _label = "com.ravynos.WindowServer"
                _pre = ""
            out = send_cmd(_pre + "/bin/launchctl load " + _plist + "; "
                           "echo A14-LOAD-RC-$?; "
                           "/bin/launchctl start " + _label + "; "
                           "echo A14-START-RC-$?", rb"A14-START-RC-\d+", 60.0)
            ok_launchctl = bool(out and re.search(rb"A14-LOAD-RC-0\b", out)
                                and re.search(rb"A14-START-RC-0\b", out))
            ok_draw = wait_count(rb"D16WS-DRAW-OK", 1, 60.0)
            used_direct = False
            if not ok_draw and mode != "wsapple":
                # A11 r2c: launchctl load/start can return 0 while no daemon
                # process is created.  Prove the compositor itself by running
                # the same binary directly; the marker still comes from its
                # own draw loop, only the launcher differs.  Unload first:
                # while the plist job owns the MachServices name, check-in
                # from a non-job process is BOOTSTRAP_NOT_PRIVILEGED
                # (BSD/sbin/launchd/core.c:9280); unloading releases the
                # name so the direct process can register it (legacy path).
                send_cmd("/bin/launchctl unload "
                         "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist; "
                         "RV_DRAW_PROOF=1 LIBINPUT_QUIRKS_DIR=/System/Library/"
                         "CoreServices/WindowServer.app/Contents/Resources "
                         "/System/Library/CoreServices/WindowServer.app/Contents"
                         "/MacOS/WindowServer -x >/dev/console 2>&1 & "
                         "echo A14-DIRECT-$((7*7))", rb"A14-DIRECT-49", 30.0)
                used_direct = True
                ok_draw = wait_count(rb"D16WS-DRAW-OK", 1, 120.0)
            ok_load = ok_launchctl or (used_direct and ok_draw)
            gate_verdict("launch", ok_load,
                         "launchctl load+start rc0" if ok_launchctl else
                         ("launchd no-exec; direct start used" if used_direct
                          else "launchctl load/start failed: %r"
                          % (out[-200:] if out else None,)))
            if not ok_draw:
                _m = re.search(rb"WindowServer\[[^\r\n]*", read_log())
                gate_verdict("d16ws-draw-ok", False,
                             "no D16WS-DRAW-OK in 180s: %s" %
                             (_m.group(0).decode("utf-8", "replace")[:200]
                              if _m else "no WindowServer log line at all"))
            else:
                gate_verdict("d16ws-draw-ok", True,
                             "WindowServer logged D16WS-DRAW-OK (%s)"
                             % ("direct" if used_direct else "launchd"))
            geo = re.search(rb"fb geometry: (\d+)x(\d+)", read_log())
            fb_w = int(geo.group(1)) if geo else 0
            fb_h = int(geo.group(2)) if geo else 0
            log("A14-DIAG geometry %sx%s" % (fb_w, fb_h))
            ok_px = False
            if fb_h:
                # Proof rect is 200x100 at context (100,100), i.e. 200 px
                # above the bottom row in fb memory; y=50 is outside it.
                yb = fb_h - 150
                outb = send_cmd("/usr/local/bin/d16fbprobe after 200 %d; "
                                "echo A14-RECT-RC-$?" % yb,
                                rb"A14-RECT-RC-\d+", 60.0)
                outt = send_cmd("/usr/local/bin/d16fbprobe after 200 50; "
                                "echo A14-BG-RC-$?", rb"A14-BG-RC-\d+", 60.0)
                mag = re.search(rb"FBPROBE after \(200,%d\)=0x([0-9a-fA-F]+)"
                                % yb, outb or b"")
                bg = re.search(rb"FBPROBE after \(200,50\)=0x([0-9a-fA-F]+)",
                               outt or b"")
                mag_v = int(mag.group(1), 16) & 0xFFFFFF if mag else 0
                bg_v = int(bg.group(1), 16) & 0xFFFFFF if bg else 0
                ok_px = (mag_v == 0xFF00FF and bg_v == 0x1A2942 and
                         re.search(rb"A14-RECT-RC-0\b", outb or b"") and
                         re.search(rb"A14-BG-RC-0\b", outt or b""))
                gate_verdict("fb-pixels", bool(ok_px),
                             "proof rect 0x%06x bg 0x%06x (want ff00ff/1a2942)"
                             % (mag_v, bg_v))
            else:
                gate_verdict("fb-pixels", False,
                             "no 'fb geometry:' line from WindowServer")
            # A14 bring-up diagnosis: the stage trace in the WindowServer
            # binary also lands in /tmp/a14ws.log, independent of how the
            # daemon's stderr is routed.  Dump it so a SIGSEGV's last stage
            # is recorded even when WindowServer never reached NSLog.
            outl = send_cmd("cat /tmp/a14ws.log 2>/dev/null; "
                            "echo A14-WSLOG-END-$((6*7))",
                            rb"A14-WSLOG-END-42", 30.0)
            if outl:
                for _ln in outl.decode("utf-8", "replace").splitlines():
                    if _ln.strip() and "A14-WSLOG-END" not in _ln:
                        log("A14-DIAG wslog %s" % _ln.strip()[:160])
            outp = send_cmd("/bin/ps -ax | grep -E '[W]indowServer'; "
                            "echo A14-PS-END-$((9*9))", rb"A14-PS-END-81", 60.0)
            ok_alive = bool(outp and re.search(rb"WindowServer", outp))
            if outp:
                for _ln in outp.decode("utf-8", "replace").splitlines():
                    if "WindowServer" in _ln:
                        log("A14-DIAG ps %s" % _ln.strip()[:160])
            gate_verdict("ws-alive", ok_alive,
                         "WindowServer process alive" if ok_alive else
                         "WindowServer not in ps (exited after drawing?)")
            # A14 wsapple: the draw proof alone would also pass when check-in
            # failed (RV_DRAW_PROOF draws without a service port), so gate the
            # Apple job identity explicitly on the server's own check-in
            # trace: com.apple.windowserver must return kr=0 with a live port.
            ok_apple = True
            if mode == "wsapple":
                outap = send_cmd("cat /tmp/a14ws.log 2>/dev/null; "
                                 "echo A14-APPLE-END-$((5*5))",
                                 rb"A14-APPLE-END-25", 30.0)
                ok_apple = bool(outap and re.search(
                    rb"I1a check-in com\.apple\.windowserver kr=0 port=[1-9]\d*",
                    outap))
                gate_verdict("apple-checkin", ok_apple,
                             "com.apple.windowserver kr=0 with a port"
                             if ok_apple else
                             "no successful com.apple.windowserver check-in "
                             "in wslog: %r" % (
                                 (outap or b"")[-300:],))
            # A14 milestone 2 (mode wswin): a real AppKit client connects
            # over the WindowServer service port, creates an NSWindow and
            # fills its content green; the compositor must composite that
            # client window surface onto the desktop.
            ok_win = ok_green = True
            if mode == "wswin" and not fb_h:
                # No geometry means no compositor frame at all; the pixel
                # checks above already failed.  Do not probe with a bogus y.
                ok_win = ok_green = False
            if mode == "wswin" and fb_h:
                # The Apple job owns com.apple.windowserver; a client lookup
                # of it would on-demand start a second WindowServer.  Drop
                # that job so the client reaches the wsdraw instance.
                outu = send_cmd(
                    "/bin/launchctl unload "
                    "/System/Library/LaunchDaemons/com.apple.WindowServer.plist "
                    "2>&1; echo A14-UNLOAD-$?",
                    rb"A14-UNLOAD-\d+", 60.0)
                if outu:
                    for _ln in outu.decode("utf-8", "replace").splitlines():
                        if _ln.strip():
                            log("A14-DIAG unload %s" % _ln.strip()[:160])
                outa2 = send_cmd(
                    "/usr/local/bin/a14wsclient > /tmp/a14wsapp.log 2>&1 & "
                    "echo A14-APP-START-$((8*8))",
                    rb"A14-APP-START-64", 60.0)
                ok_start = bool(outa2 and
                                re.search(rb"A14-APP-START-64", outa2))
                outw = send_cmd(
                    "i=0; while [ $i -lt 30 ]; do "
                    "grep -q A14-WSAPP-WINDOW-OK /tmp/a14wsapp.log && break; "
                    "sleep 1; i=$((i+1)); done; "
                    "cat /tmp/a14wsapp.log; echo A14-APP-END-$((8*9))",
                    rb"A14-APP-END-72", 120.0)
                ok_win = bool(outw and b"A14-WSAPP-WINDOW-OK" in outw)
                gate_verdict("client-window", ok_start and ok_win,
                             "a14wsclient WINDOW-OK" if ok_win else
                             "a14wsclient failed: %r"
                             % (outw[-300:] if outw else None,))
                if not ok_win:
                    gate_done(False)
                # Content rect (260,140,360,240) in bottom-left context
                # space: fb_h-200 is inside the green fill.
                yg = fb_h - 200
                outg = send_cmd("/usr/local/bin/d16fbprobe after 400 %d; "
                                "echo A14-GREEN-RC-$?" % yg,
                                rb"A14-GREEN-RC-\d+", 60.0)
                gm = re.search(rb"FBPROBE after \(400,%d\)=0x([0-9a-fA-F]+)"
                               % yg, outg or b"")
                gv = int(gm.group(1), 16) & 0xFFFFFF if gm else 0
                gr, gg, gb = (gv >> 16) & 0xFF, (gv >> 8) & 0xFF, gv & 0xFF
                ok_green = bool(gm is not None and abs(gr - 0x00) <= 10 and
                                abs(gg - 0xBF) <= 10 and abs(gb - 0x1A) <= 10)
                gate_verdict("client-pixel", ok_green,
                             "window pixel 0x%06x (want ~0x00bf1a)" % gv)
            gate_done(bool(ok_nodes and ok_fb and ok_load and ok_draw
                           and ok_px and ok_alive and ok_apple
                           and ok_win and ok_green))
        elif mode == "compat":
            # A15: host-SDK-built arm64 binaries (plain C, C++, Foundation,
            # Cocoa) staged under /usr/local/bin. The three CLIs are the
            # gating set; the Cocoa client needs A14's WindowServer and is
            # reported as PASS/FAIL/BLOCKED without gating yet.
            ok_cli = True
            for name, want in (
                    ("compat-c", rb"A15-C-OK"),
                    ("compat-cxx", rb"A15-CXX-OK"),
                    ("compat-foundation", rb"A15-FOUNDATION-OK")):
                out = send_cmd(
                    "/usr/local/bin/%s > /tmp/%s.log 2>&1; "
                    "echo A15-%s-RC-$?; cat /tmp/%s.log"
                    % (name, name, name.upper(), name),
                    rb"A15-%s-RC-\d+" % name.upper().encode(), 180.0)
                ok_rc = bool(out and re.search(
                    rb"A15-%s-RC-0\b" % name.upper().encode(), out))
                ok_mark = bool(out and want in out)
                diag = ""
                if out is not None:
                    for _ln in out.decode("utf-8", "replace").splitlines():
                        if ("A15-" in _ln or "dyld" in _ln or
                                "Killed" in _ln or "Abort" in _ln or
                                "symbol" in _ln):
                            log("A15-DIAG %s: %s" % (name, _ln.strip()[:200]))
                    if not ok_mark:
                        diag = " missing marker %s" % want.decode()
                ok = gate_verdict(name, ok_rc and ok_mark,
                                  "marker+rc0" if (ok_rc and ok_mark) else
                                  "rc0=%s%s: %r" % (
                                      ok_rc, diag,
                                      out[-300:] if out else None))
                ok_cli = ok_cli and ok
            # Diagnostic only: a flat-namespace run of the same Foundation
            # binary works around CoreFoundation's missing ObjC class
            # exports (A11 gap) so the A15 crash stack can still be
            # captured if Foundation itself faults.
            out = send_cmd(
                "DYLD_FORCE_FLAT_NAMESPACE=1 /usr/local/bin/compat-foundation "
                "> /tmp/a15fndflat.log 2>&1; echo A15-FND-FLAT-RC-$?; "
                "cat /tmp/a15fndflat.log",
                rb"A15-FND-FLAT-RC-\d+", 180.0)
            for _ln in (out or b"").decode("utf-8", "replace").splitlines():
                if ("A15-FND" in _ln or "dyld" in _ln or
                        "SIGSEGV" in _ln or "Segmentation" in _ln):
                    log("A15-DIAG flat: %s" % _ln.strip()[:200])
            # Cocoa client, shared with A14's window gate.
            out = send_cmd("test -x /usr/local/bin/compat-cocoa && echo "
                           "A15-COCOA-PRESENT-$((6*7)); test -c /dev/fb && "
                           "echo A15-FB-PRESENT", rb"A15-COCOA-PRESENT-42",
                           30.0)
            present = bool(out and b"A15-COCOA-PRESENT-42" in out)
            fb_ok = bool(out and b"A15-FB-PRESENT" in out)
            ok_cocoa = False
            if not present:
                gate_verdict("cocoa", False,
                             "BLOCKED: /usr/local/bin/compat-cocoa not staged")
            elif not fb_ok:
                gate_verdict("cocoa", False,
                             "BLOCKED: /dev/fb absent (loader GOP handoff)")
            else:
                # WindowServer: launchctl first, direct fallback (same
                # approach as A14's wswin gate); the Cocoa client is only
                # meaningful once the compositor logged D16WS-DRAW-OK.
                send_cmd("/bin/launchctl load "
                         "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist; "
                         "/bin/launchctl start com.ravynos.WindowServer; "
                         "echo A15-WS-START-$((6*7))", rb"A15-WS-START-42", 60.0)
                ws_ok = wait_count(rb"D16WS-DRAW-OK", 1, 60.0)
                if not ws_ok:
                    send_cmd("/bin/launchctl unload "
                             "/System/Library/LaunchDaemons/"
                             "org.ravyn.wsdraw.plist; "
                             "RV_DRAW_PROOF=1 LIBINPUT_QUIRKS_DIR=/System/"
                             "Library/CoreServices/WindowServer.app/Contents/"
                             "Resources /System/Library/CoreServices/"
                             "WindowServer.app/Contents/MacOS/WindowServer -x "
                             "-v >/dev/console 2>&1 & "
                             "echo A15-WS-DIRECT-$((7*7))",
                             rb"A15-WS-DIRECT-49", 30.0)
                    ws_ok = wait_count(rb"D16WS-DRAW-OK", 1, 90.0)
                if not ws_ok:
                    _m = re.search(rb"WindowServer\[[^\r\n]*", read_log())
                    gate_verdict("cocoa", False,
                                 "BLOCKED: no D16WS-DRAW-OK (A14 WindowServer); "
                                 "%s" % (_m.group(0).decode("utf-8", "replace")
                                         [:160] if _m else "no WS log line"))
                else:
                    outa = send_cmd(
                        "/usr/local/bin/compat-cocoa > /tmp/a15cocoa.log "
                        "2>&1 & echo A15-COCOA-STARTED-$((6*8))",
                        rb"A15-COCOA-STARTED-48", 60.0)
                    outw = send_cmd(
                        "i=0; while [ $i -lt 30 ]; do "
                        "grep -q A15-COCOA-WINDOW-OK /tmp/a15cocoa.log && break; "
                        "sleep 1; i=$((i+1)); done; "
                        "cat /tmp/a15cocoa.log; echo A15-COCOA-END-$((8*9))",
                        rb"A15-COCOA-END-72", 120.0)
                    for _ln in (outw or b"").decode(
                            "utf-8", "replace").splitlines():
                        if "A15-COCOA" in _ln or "dyld" in _ln:
                            log("A15-DIAG cocoa: %s" % _ln.strip()[:200])
                    win_ok = bool(outw and
                                  b"A15-COCOA-WINDOW-OK" in outw)
                    geo = re.search(rb"fb geometry: (\d+)x(\d+)", read_log())
                    fb_h = int(geo.group(2)) if geo else 0
                    px = None
                    if win_ok and fb_h:
                        outp = send_cmd(
                            "/usr/local/bin/d16fbprobe after 400 %d; "
                            "echo A15-PX-RC-$?" % (fb_h - 200),
                            rb"A15-PX-RC-\d+", 60.0)
                        pm = re.search(
                            rb"FBPROBE after \(400,%d\)=0x([0-9a-fA-F]+)"
                            % (fb_h - 200), outp or b"")
                        px = int(pm.group(1), 16) & 0xFFFFFF if pm else None
                    ok_cocoa = bool(win_ok and px is not None and
                                    abs(((px >> 16) & 0xFF) - 0x0C) <= 16 and
                                    abs(((px >> 8) & 0xFF) - 0xBF) <= 16 and
                                    abs((px & 0xFF) - 0x26) <= 16)
                    gate_verdict("cocoa", ok_cocoa,
                                 "window marker + pixel 0x%s (want ~0x0cbf26)"
                                 % ("%06x" % px if px is not None else "none"))
            # A18: A14's WindowServer draws and accepts clients, so the
            # host-SDK Cocoa client is part of the compat gate now.
            gate_done(bool(ok_cli and ok_cocoa))
        elif mode in ("compat19", "compat21", "compat22"):
            # A19 commit gate: host-SDK compat-cocoa with AppKit menu
            # (Shell>Terminal), feedback NSButton and a pty terminal
            # window. Phase A records real QMP input delivery (may be
            # BLOCKED by the A13 HID path; verdicts printed, not gating).
            # Phase B relaunches with --a19-selftest and the same actions
            # run in-process (prog=1); those verdicts gate the driver.
            # compat21 (A21): live-only - no phase B, no Cmd-T; the
            # prog=0 verdicts below are the whole gate (see a19-qmp.py).
            outn = send_cmd(
                "ls -l /dev/fb /usr/local/bin/WindowServer "
                "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist "
                "/usr/local/bin/compat-cocoa /usr/local/bin/d16fbprobe; "
                "echo A19-END-NODES-$((9*9))", rb"A19-END-NODES-81", 60.0)
            ok_nodes = bool(outn and re.search(rb"/dev/fb", outn)
                            and re.search(rb"WindowServer", outn)
                            and re.search(rb"compat-cocoa", outn))
            gate_verdict("nodes", ok_nodes,
                         "fb+WindowServer+compat-cocoa listed" if ok_nodes
                         else "missing nodes: %r" % (outn[-240:] if outn else None,))
            out = send_cmd("/usr/local/bin/d16fbprobe pre 10 10; "
                           "echo A19-PROBE-RC-$?", rb"A19-PROBE-RC-\d+", 60.0)
            ok_fb = bool(out and re.search(rb"FBPROBE pre \(10,10\)=0x", out)
                         and re.search(rb"A19-PROBE-RC-0\b", out))
            gate_verdict("fb-open", ok_fb,
                         "FBPROBE pre ok" if ok_fb else
                         "BLOCKED-VIDEO: /dev/fb unusable: %r"
                         % (out[-200:] if out else None,))
            if not ok_fb:
                gate_done(False)
            send_cmd("/bin/launchctl load "
                     "/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist; "
                     "/bin/launchctl start com.ravynos.WindowServer; "
                     "echo A19-WS-START-$((6*7))", rb"A19-WS-START-42", 60.0)
            ok_draw = wait_count(rb"D16WS-DRAW-OK", 1, 60.0)
            if not ok_draw:
                send_cmd("/bin/launchctl unload "
                         "/System/Library/LaunchDaemons/"
                         "org.ravyn.wsdraw.plist; "
                         "RV_DRAW_PROOF=1 LIBINPUT_QUIRKS_DIR=/System/"
                         "Library/CoreServices/WindowServer.app/Contents/"
                         "Resources /System/Library/CoreServices/"
                         "WindowServer.app/Contents/MacOS/WindowServer -x "
                         "-v >/dev/console 2>&1 & "
                         "echo A19-WS-DIRECT-$((7*7))",
                         rb"A19-WS-DIRECT-49", 30.0)
                ok_draw = wait_count(rb"D16WS-DRAW-OK", 1, 90.0)
            gate_verdict("ws-draw", bool(ok_draw),
                         "WindowServer D16WS-DRAW-OK" if ok_draw else
                         "no D16WS-DRAW-OK in 150s (A14 WindowServer)")
            if not ok_draw:
                gate_done(False)
            send_cmd("/usr/local/bin/compat-cocoa >/dev/console 2>&1 & "
                     "echo A19-APP-A-$((7*7))", rb"A19-APP-A-49", 30.0)
            ok_main = wait_count(rb"A19-MAIN-OK", 1, 120.0)
            gate_verdict("main-window", bool(ok_main),
                         "A19-MAIN-OK seen" if ok_main else
                         "no A19-MAIN-OK (menu/window/button path fault)")
            ok_menu = b"A19-MENU-OK" in read_log()
            gate_verdict("menu-set", bool(ok_menu),
                         "A19-MENU-OK seen" if ok_menu else
                         "no A19-MENU-OK (NSMenu/setMainMenu path)")
            ok_click_q = wait_count(rb"A19-BUTTON-CLICK \d+ prog=0", 1, 120.0)
            gate_verdict("button-click-qmp", bool(ok_click_q),
                         "QMP click reached the NSButton action" if ok_click_q
                         else "BLOCKED-CLICK: no prog=0 button click in 120s "
                              "(A13 HID/WSInput delivery)")
            ok_term_q = wait_count(rb"A19-TERM-OPEN .*prog=0", 1, 120.0)
            gate_verdict("menu-terminal-qmp", bool(ok_term_q),
                         ("live press-drag-release Shell>Terminal opened the terminal"
                           if mode in ("compat21", "compat22") else
                           "menu/Cmd-T opened the terminal via real input")
                         if ok_term_q else
                         "BLOCKED-MENU: no prog=0 terminal open in 120s "
                         "(WS menu tracking / key-equivalent path)")
            ok_echo_q = wait_count(rb"A19-TERM-ECHO-HI src=keyDown", 1, 90.0)
            gate_verdict("term-echo-qmp", bool(ok_echo_q),
                         "typed echo hi reached the pty shell" if ok_echo_q
                         else "BLOCKED-TYPE: no src=keyDown echo-hi in 90s "
                              "(keyboard->AppKit->pty path)")
            ok_pwd_q = ok_ls_q = ok_drag_q = ok_resize_q = ok_quit_q = True
            if mode == "compat22":
                ok_pwd_q = wait_count(
                    rb"(?s)A19-TERM-KEY p.*A19-TERM-KEY w.*A19-TERM-KEY d",
                    1, 90.0)
                gate_verdict("term-pwd-qmp", bool(ok_pwd_q),
                             "typed pwd reached the pty shell" if ok_pwd_q
                             else "BLOCKED-TYPE-PWD: no TERM-KEY p/w/d "
                                  "sequence in 90s")
                ok_ls_q = wait_count(
                    rb"(?s)A19-TERM-KEY l.*A19-TERM-KEY s", 1, 90.0)
                gate_verdict("term-ls-qmp", bool(ok_ls_q),
                             "typed ls reached the pty shell" if ok_ls_q
                             else "BLOCKED-TYPE-LS: no TERM-KEY l/s "
                                  "sequence in 90s")
                ok_drag_q = wait_count(rb"A22-WIN-MOVED Terminal", 1, 60.0)
                gate_verdict("win-drag-qmp", bool(ok_drag_q),
                             "terminal window moved via titlebar drag"
                             if ok_drag_q else
                             "BLOCKED-DRAG: no A22-WIN-MOVED Terminal in 60s "
                             "(WS titlebar drag / client state update)")
                ok_resize_q = wait_count(rb"Z0-RESIZE-START", 1, 60.0)
                gate_verdict("win-resize-qmp", bool(ok_resize_q),
                             "terminal window resize grip drag reached WS"
                             if ok_resize_q else
                             "BLOCKED-RESIZE: no Z0-RESIZE-START in 60s "
                             "(bottom-right grip / resizable mask)")
                ok_quit_q = wait_count(
                    rb"A20-TRACK item=Quit .*action=terminate:", 1, 60.0)
                gate_verdict("menu-quit-qmp", bool(ok_quit_q),
                             "app-menu Quit item fired terminate:"
                             if ok_quit_q else
                             "BLOCKED-QUIT: no Quit terminate: in 60s "
                             "(WS menu tracking)")
            if mode in ("compat21", "compat22"):
                time.sleep(20)
                gate_done(bool(ok_nodes and ok_fb and ok_draw and ok_main
                               and ok_menu and ok_click_q and ok_term_q
                               and ok_echo_q and ok_pwd_q and ok_ls_q
                               and ok_drag_q and ok_resize_q and ok_quit_q))
            send_cmd("kill %1; echo A19-KILL-A-$((6*7))",
                     rb"A19-KILL-A-42", 30.0)
            time.sleep(3)
            send_cmd("echo A19-PHASE-$((2*8+1))", rb"A19-PHASE-17", 30.0)
            send_cmd("/usr/local/bin/compat-cocoa --a19-selftest "
                     ">/dev/console 2>&1 & "
                     "echo A19-APP-B-$((7*7))", rb"A19-APP-B-49", 30.0)
            ok_main_b = wait_count(rb"A19-MAIN-OK", 2, 120.0)
            gate_verdict("main-window-prog", bool(ok_main_b),
                         "second A19-MAIN-OK seen" if ok_main_b else
                         "no second A19-MAIN-OK")
            ok_click_p = wait_count(rb"A19-BUTTON-CLICK \d+ prog=1", 1, 120.0)
            gate_verdict("button-click-prog", bool(ok_click_p),
                         "programmatic button action fired" if ok_click_p
                         else "no prog=1 button click")
            ok_term_p = wait_count(rb"A19-TERM-OPEN .*prog=1", 1, 120.0)
            gate_verdict("menu-terminal-prog", bool(ok_term_p),
                         "programmatic Terminal action opened window" if ok_term_p
                         else "no prog=1 terminal open")
            ok_echo_p = wait_count(rb"A19-TERM-ECHO-HI src=selftest", 1, 120.0)
            gate_verdict("term-echo-prog", bool(ok_echo_p),
                         "pty shell ran echo hi (hi in output)" if ok_echo_p
                         else "no src=selftest echo-hi")
            time.sleep(25)
            gate_done(bool(ok_nodes and ok_fb and ok_draw and ok_main
                           and ok_menu and ok_main_b and ok_click_p
                           and ok_term_p and ok_echo_p))
        elif mode == "proto":
            # First protolang program (coordinator PROTO request): run
            # /usr/local/bin/protohello; PASS iff it prints the expected
            # line and exits 0. Diag lines (hello/PROTO/dyld) logged so a
            # FAIL names the exact error without a second boot.
            out = send_cmd("/usr/local/bin/protohello; echo PROTO-RC=$?",
                           rb"PROTO-RC=\d+", 120.0)
            ok_hello = bool(out and b"hello from protolang on eden" in out)
            ok_rc = bool(out and re.search(rb"PROTO-RC=0\b", out))
            if out is not None:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    _ln = _ln.strip()
                    if ("hello" in _ln or "PROTO" in _ln or "dyld" in _ln):
                        log("PROTO-DIAG %s" % _ln[:200])
            gate_verdict("protohello", bool(ok_hello and ok_rc),
                         "hello line + PROTO-RC=0" if (ok_hello and ok_rc)
                         else "hello=%s rc0=%s: %r" % (
                             ok_hello, ok_rc,
                             out[-300:] if out else None))
            gate_done(bool(ok_hello and ok_rc))
        elif mode == "proto2":
            # PROTO2: the same helloworld built natively on the macOS host
            # (chained fixups, host SDK); does eden's dyld run it? The
            # cross-built protohello is the control in the same boot.
            out = send_cmd("/usr/local/bin/protohello-host; echo PROTO2-RC=$?",
                           rb"PROTO2-RC=\d+", 120.0)
            ok_hello = bool(out and b"hello from protolang on eden" in out)
            ok_rc = bool(out and re.search(rb"PROTO2-RC=0\b", out))
            if out is not None:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    _ln = _ln.strip()
                    if ("hello" in _ln or "PROTO2" in _ln or "dyld" in _ln
                            or "Killed" in _ln or "Abort" in _ln):
                        log("PROTO2-DIAG %s" % _ln[:200])
            gate_verdict("protohello-host", bool(ok_hello and ok_rc),
                         "hello line + PROTO2-RC=0" if (ok_hello and ok_rc)
                         else "hello=%s rc0=%s: %r" % (
                             ok_hello, ok_rc,
                             out[-300:] if out else None))
            out2 = send_cmd("/usr/local/bin/protohello; echo PROTO-RC=$?",
                            rb"PROTO-RC=\d+", 120.0)
            ok_ctl = bool(out2 and b"hello from protolang on eden" in out2
                          and re.search(rb"PROTO-RC=0\b", out2))
            gate_verdict("protohello-control", ok_ctl,
                         "control hello line + PROTO-RC=0" if ok_ctl
                         else "control failed: %r" % (out2[-300:] if out2 else None))
            gate_done(bool(ok_hello and ok_rc and ok_ctl))
        elif mode == "a16":
            # A16: offscreen AppKit menu/button render (no WindowServer).
            out = send_cmd("/usr/local/bin/a16-offscreen; echo A16-RC=$?",
                           rb"A16-RC=\d+", 180.0)
            text = out.decode("utf-8", "replace") if out else ""
            ok_ok = "A16-OFFSCREEN-OK" in text
            ok_rc = bool(out and re.search(rb"A16-RC=0\b", out))
            fails = [l for l in text.splitlines() if "A16-GATE FAIL" in l]
            for _ln in text.splitlines():
                if "A16-GATE" in _ln or "A16-OFFSCREEN" in _ln:
                    log("A16-DIAG %s" % _ln.strip()[:220])
            gate_verdict("offscreen", bool(ok_ok and ok_rc and not fails),
                         "A16-OFFSCREEN-OK + rc0 + no FAIL" if (ok_ok and ok_rc and not fails)
                         else "ok=%s rc0=%s fails=%d tail=%r" % (
                             ok_ok, ok_rc, len(fails), text[-300:]))
            gate_done(bool(ok_ok and ok_rc and not fails))
        elif mode == "net":
            # B1 (CANON Phase 2): guest networking. The kexts are staged
            # prelinked (System/Library/Extensions) and at
            # /usr/local/share/B1 for on-demand load; try the loads
            # (already-loaded errors are expected in the prelinked
            # case), then run the differential probe and gate on its
            # per-check B1-CHECK lines.
            out = send_cmd("if [ -f /usr/local/share/gate-cmds.sh ]; then "
                           "sh /usr/local/share/gate-cmds.sh; "
                           "else echo NO-GATE-CMDS; fi; echo GATE-RC=$?",
                           rb"GATE-RC=\d+", 600.0)
            _text = out.decode("utf-8", "replace") if out else ""
            for _ln in _text.splitlines():
                if _ln.strip():
                    log("NET-PROBE %s" % _ln.strip()[:300])
            if "GATE-OK" in _text:
                _ok = ("GATE-OK" in _text and
                       bool(out and re.search(rb"GATE-RC=0\b", out)))
                gate_verdict("net-probes", _ok,
                             "GATE-OK + rc0" if _ok
                             else "gate-cmds.sh did not complete")
                gate_done(_ok)
            out = send_cmd("/usr/local/bin/A13-kextload "
                           "/usr/local/share/B1/IONetworkingFamily.kext; "
                           "echo B1-LOAD-FAM=$?; "
                           "/usr/local/bin/A13-kextload "
                           "/usr/local/share/B1/RavynVirtIONet.kext; "
                           "echo B1-LOAD-NET=$?", rb"B1-LOAD-NET=\d+", 180.0)
            if out is not None:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    _ln = _ln.strip()
                    if _ln:
                        log("B1-DIAG %s" % _ln[:200])
            ok_ready = wait_count(rb"RavynVirtIONet: ready", 1, 30.0)
            gate_verdict("driver-ready", bool(ok_ready),
                         "RavynVirtIONet ready on serial" if ok_ready
                         else "no ready line (see serial/kextload diag)")
            out = send_cmd("/usr/local/bin/B1-regprobe; "
                           "echo B1REG-RC=$?", rb"B1REG-RC=\d+", 120.0)
            if out is not None:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    _ln = _ln.strip()
                    if "B1-REG" in _ln:
                        log("B1-DIAG %s" % _ln[:220])
            out = send_cmd("/usr/local/bin/B1-netprobe full; "
                           "echo B1PROBE-RC=$?", rb"B1PROBE-RC=\d+", 300.0)
            text = out.decode("utf-8", "replace") if out else ""
            for _ln in text.splitlines():
                _ln = _ln.strip()
                if "B1-CHECK" in _ln or "B1-INTERFACES" in _ln:
                    log("B1-DIAG %s" % _ln[:220])
            _names = ["iface", "iface-up", "dhcp", "addr",
                      "ping", "dns", "name", "tcp"]
            _oks = {}
            for _nm in _names:
                _oks[_nm] = ("B1-CHECK %s PASS" % _nm) in text
                gate_verdict(_nm, _oks[_nm],
                             "%s PASS in probe output" % _nm if _oks[_nm]
                             else "%s missing/FAIL (see B1-DIAG)" % _nm)
            gate_done(bool(ok_ready) and all(_oks.values()))
        elif mode == "b13":
            send_cmd("rm -rf /tmp/g13 && mkdir -p /tmp/g13 && tar xf /usr/local/share/B8/git-stage.tar -C /tmp/g13; echo B13-UNTAR-$?", rb"B13-UNTAR-\d+", 300.0)
            _b = "/tmp/g13/Library/Developer/CommandLineTools"
            _ports = "B13_PORT_GOOD=%s B13_PORT_WRONGHOST=%s B13_PORT_EXPIRED=%s B13_PORT_UNKNOWNCA=%s" % (
                os.environ.get("B13_PORT_GOOD", "23443"), os.environ.get("B13_PORT_WRONGHOST", "23444"),
                os.environ.get("B13_PORT_EXPIRED", "23445"), os.environ.get("B13_PORT_UNKNOWNCA", "23446"))
            _env = "GIT=%s/usr/bin/git GIT_EXEC_PATH=%s/usr/libexec/git-core GIT_TEMPLATE_DIR=%s/usr/share/git-core %s B13_IP=10.0.2.2" % (_b, _b, _b, _ports)
            out = send_cmd(_env + " /usr/local/bin/B13-https-probe.sh --check; echo B13-RC-$?", rb"B13-RC-\d+", 900.0)
            _ok = bool(out and b"B13-HTTPS-OK" in out)
            if out:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    if _ln.strip().startswith("B13-"):
                        log("B13-DIAG %s" % _ln.strip()[:220])
            gate_verdict("https", _ok, "curl+git TLS verdicts identical to host" if _ok else "see B13-DIAG lines")
            gate_done(_ok)
        elif mode == "b4":
            # TLS first over the serial relay: it needs no network stack, so
            # a B1 netprobe hang cannot cost the verdict.
            ok_all = True
            for _tag, _port in (("rsa", os.environ.get("B4_TLS_PORT_RSA", "19443")),
                                ("ec", os.environ.get("B4_TLS_PORT_EC", "19444"))):
                _ok = b4_stdio_relay(_tag, _port, 0.010)
                if not _ok:
                    # make sure the probe exited (AB is understood even in
                    # raw mode; Ctrl-C is not, ISIG is off) before retrying
                    send_paced("AB\n")
                    wait_count(rb"B4-STDIO-RC-\d+", 1, 20.0)
                    _ok = b4_stdio_relay(_tag, _port, 0.025)
                ok_all = gate_verdict("tls-" + _tag, bool(_ok),
                                      "serial relay hs/roundtrip ok" if _ok
                                      else "serial relay failed (see B4-DIAG)") and ok_all
            # Network below is bounded diagnostics only: the TCP path is
            # optional while B1 networking is open, and none of it changes
            # the TLS verdict above.
            send_cmd("/usr/local/bin/A13-kextload "
                     "/usr/local/share/B1/IONetworkingFamily.kext; "
                     "/usr/local/bin/A13-kextload "
                     "/usr/local/share/B1/RavynVirtIONet.kext", rb"$", 60.0)
            wait_count(rb"RavynVirtIONet: ready", 1, 30.0)
            out = send_cmd("ifconfig en0 2>/dev/null | grep 'inet '; echo B4-IFC-$?",
                           rb"B4-IFC-\d+", 30.0)
            _hasaddr = bool(out and re.search(rb"inet ", out))
            gate_verdict("net-addr", _hasaddr,
                         "en0 has an inet address" if _hasaddr
                         else "no en0 address (B1 networking open)")
            _tcp_ports = (("rsa", os.environ.get("B4_TLS_PORT_RSA", "19443")),
                          ("ec", os.environ.get("B4_TLS_PORT_EC", "19444")))
            if _hasaddr:
                for _tag, _port in _tcp_ports:
                    out = send_cmd("/usr/local/bin/B4-tls-probe 10.0.2.2 %s; "
                                   "echo B4-RC-$?" % _port, rb"B4-RC-\d+", 90.0)
                    text = out.decode("utf-8", "replace") if out else ""
                    for _ln in text.splitlines():
                        if "=" in _ln:
                            log("B4-DIAG tcp-%s %s" % (_tag, _ln.strip()[:200]))
                    gate_verdict("tcp-" + _tag,
                                 ("hs.status=0" in text and "done" in text),
                                 "tcp hs/roundtrip ok" if "hs.status=0" in text
                                 else "tcp path failed (diagnostic)")
            else:
                out = send_cmd("/usr/local/bin/B1-netprobe full; "
                               "echo B4-NET-$?", rb"B4-NET-\d+", 90.0)
                for _ln in (out.decode("utf-8", "replace") if out else "").splitlines():
                    if "B1-CHECK" in _ln or "B1-INTERFACES" in _ln:
                        log("B4-NETDIAG %s" % _ln.strip()[:200])
                gate_verdict("net-setup", bool(out and re.search(rb"B4-NET-0\b", out)),
                             "diagnostic only: %r" % (out[-120:] if out else None))
            out = send_cmd("/usr/local/bin/B4-sectrust-probe /usr/local/lib/B2certs; "
                           "echo B2SRC-$?", rb"B2SRC-\d+", 60.0)
            for _ln in (out.decode("utf-8", "replace") if out else "").splitlines():
                log("B2-DIAG %s" % _ln.strip()[:200])
            gate_done(ok_all)
        elif mode == "hidload":
            # A13 R6: load RavynVirtIOHID.kext (Apple IOHID path) into the
            # live kernel and prove it loads and lists. Nub-publish lines
            # (IOHIKeyboard/IOHIPointing) land in serial, read by the caller.
            out = send_cmd("/usr/local/bin/A13-kextload "
                           "/usr/local/share/A13/RavynVirtIOHID.kext; "
                           "echo HIDLOAD=$?", rb"HIDLOAD=\d+", 180.0)
            ok_load = bool(out and re.search(rb"HIDLOAD=0\b", out))
            if out is not None:
                for _ln in out.decode("utf-8", "replace").splitlines():
                    _ln = _ln.strip()
                    if _ln:
                        log("HID-DIAG %s" % _ln[:200])
            ok_point = wait_count(rb"RavynVirtIOHID: IOHIPointing published",
                                  1, 60.0)
            ok_kbd = wait_count(rb"RavynVirtIOHID: IOHIKeyboard published",
                                1, 60.0)
            ok_ready = wait_count(rb"RavynVirtIOHID: ready, ", 2, 60.0)
            gate_verdict("kextload", ok_load,
                         "A13-kextload rc0" if ok_load
                         else "load failed: %r" % (out[-300:] if out else None))
            gate_verdict("hid-nubs", bool(ok_point and ok_kbd),
                         "IOHIPointing+IOHIKeyboard published"
                         if (ok_point and ok_kbd) else
                         "pointing=%s keyboard=%s (see HID-DIAG/serial)"
                         % (bool(ok_point), bool(ok_kbd)))
            gate_verdict("hid-ready", bool(ok_ready),
                         "two kext instances reached ready" if ok_ready else
                         "expected 2 'ready' lines (kbd+tablet)")
            gate_done(bool(ok_load and ok_point and ok_kbd and ok_ready))
        elif mode == "hidboot":
            # A13 R6d: RavynVirtIOHID is prelinked into the kernelcache, so
            # IOKit matches it at boot (no kextd in the guest). Prove the nubs
            # publish and IOHIDSystem is up; serial has the IOLog lines.
            ok_point = wait_count(rb"RavynVirtIOHID: IOHIPointing published",
                                  1, 60.0)
            ok_kbd = wait_count(rb"RavynVirtIOHID: IOHIKeyboard published",
                                1, 60.0)
            ok_ready = wait_count(rb"RavynVirtIOHID: ready, ", 2, 60.0)
            ok_sys = wait_count(rb"IOHIDSystem started", 1, 60.0)
            gate_verdict("hid-nubs", bool(ok_point and ok_kbd),
                         "IOHIPointing+IOHIKeyboard published"
                         if (ok_point and ok_kbd) else
                         "pointing=%s keyboard=%s (see serial)"
                         % (bool(ok_point), bool(ok_kbd)))
            gate_verdict("hid-ready", bool(ok_ready),
                         "two kext instances reached ready" if ok_ready else
                         "expected 2 'ready' lines (kbd+tablet)")
            gate_verdict("hid-system", bool(ok_sys),
                         "IOHIDSystem started" if ok_sys else
                         "IOHIDSystem not started")
            gate_done(bool(ok_point and ok_kbd and ok_ready and ok_sys))
        elif mode == "dyldp":
            # C7: dyld parity differential probe. /usr/local/dyld-parity is
            # staged by the requester; run.sh prints DYLDP-BEGIN, one CASE
            # block per probe (rc=N on its own line) and DYLDP-END. The full
            # output is logged as DYLDP-OUT for the line-by-line host
            # comparison; the gate itself only checks the structure.
            out = send_cmd("sh /usr/local/dyld-parity/run.sh; "
                           "echo DYLDP-RC=$?", rb"DYLDP-RC=\d+", 300.0)
            text = out.decode("utf-8", "replace") if out else ""
            for _ln in text.splitlines():
                if _ln.strip():
                    log("DYLDP-OUT %s" % _ln.strip()[:400])
            ok_end = "DYLDP-END" in text
            ok_rc = bool(out and re.search(rb"DYLDP-RC=0\b", out))
            bad = []
            pending = None
            for _ln in text.splitlines():
                _s = _ln.strip()
                if _s.startswith("CASE "):
                    pending = _s[5:]
                elif pending is not None and re.match(r"rc=\d+$", _s):
                    if _s != "rc=0":
                        bad.append("%s %s" % (pending, _s))
                    pending = None
            gate_verdict("run", bool(ok_end and ok_rc),
                         "DYLDP-END + rc0" if (ok_end and ok_rc) else
                         "end=%s rc0=%s tail=%r" % (
                             ok_end, ok_rc, text[-300:]))
            gate_verdict("cases", not bad,
                         "every CASE rc=0" if not bad else
                         "nonzero: %s" % (", ".join(bad[:6])))
            gate_done(bool(ok_end and ok_rc and not bad))
        elif mode == "serial":
            # Generic staged command script (/usr/local/share/gate-cmds.sh)
            # for requests that only need serial commands run after login.
            # Every output line is logged as SERIAL-OUT; the script must end
            # with GATE-OK and exit 0 for the gate to PASS.
            out = send_cmd("sh /usr/local/share/gate-cmds.sh; echo GATE-RC=$?",
                           rb"GATE-RC=\d+",
                           float(__import__("os").environ.get("GATE_CMD_TIMEOUT_S", "900")))
            text = out.decode("utf-8", "replace") if out else ""
            for _ln in text.splitlines():
                if _ln.strip():
                    log("SERIAL-OUT %s" % _ln.strip()[:400])
            ok_ok = "GATE-OK" in text
            ok_rc = bool(out and re.search(rb"GATE-RC=0\b", out))
            gate_verdict("cmds", bool(ok_ok and ok_rc),
                         "GATE-OK + rc0" if (ok_ok and ok_rc) else
                         "GATE-OK=%s rc0=%s tail=%r" % (
                             ok_ok, ok_rc, text[-300:]))
            gate_done(bool(ok_ok and ok_rc))
        else:  # x4cc
            out = send_cmd("/usr/local/bin/X4ccprobe; "
                           "echo X4CCPROBE-$((6*7))-DONE",
                           rb"X4CCPROBE-42-DONE", 120.0)
            ok_cc = gate_verdict("ccprobe", out is not None,
                                 "probe terminator seen")
            gate_done(ok_cc)

    # --- R11: first login (root has an empty password field) ----------------
    if not wait_count(rb"login: ", 1, WAIT_SHELL_S):
        verdict("shell-alive", False, "no login: prompt")
    else:
        time.sleep(SETTLE_S)
        if wait_count(rb"Password: ", 1, 0.2):
            # login.c only prompts for a non-empty field; an empty line is
            # the matching answer, and the anomaly stays visible in the log.
            log("A3E-WARN unexpected Password: prompt (empty-password root expected)")
            send_paced("\n")
        send_paced("root\n")
        alive = send_cmd("echo A3E-R11-ALIVE-$((6*7))", rb"A3E-R11-ALIVE-42",
                         WAIT_SHELL_S)
        wrong = rb"Login incorrect" in read_log()
        results["shell-alive"] = verdict(
            "shell-alive", alive is not None and not wrong,
            "alive42=%s login_incorrect=%s" % (alive is not None, wrong))

    shell_ok = results.get("shell-alive", False)

    # --- R12 subchecks (skipped fast when there is no shell) ----------------
    if shell_ok:
        # Each line ends with a computed terminator echo so completion (not
        # just output) is proven and the output slice is delimited.
        # \r* not \r?: guest UART sends \r\r\n endings (A2h cycle312
        # byte evidence); the guest uname output itself is correct.
        run("uname -m; uname -a; echo A3E-END-UNAME-$((9*9))", rb"A3E-END-UNAME-81",
            "uname", [(rb"(?m)^arm64\r*$", "arm64-line"), (rb"Darwin", "Darwin")])
        # Diagnostics (non-gating): libsystem uname() is five sysctls; probe
        # each one so a failing uname names its sysctl in evidence.
        for _nm in ("kern.ostype", "kern.hostname", "kern.osrelease",
                    "kern.version", "hw.machine"):
            _out = send_cmd("sysctl %s; echo A3E-END-DIAG-$((9*9))" % _nm,
                            rb"A3E-END-DIAG-81")
            if _out is None:
                _ev = "no-terminator"
            else:
                _lines = _out.decode("utf-8", "replace").splitlines()
                _hits = [_l.strip() for _l in _lines
                         if _l.strip().startswith(_nm + ":")
                         or _l.strip().startswith(_nm + " ")]
                if not _hits:  # failure output, e.g. sysctl: ...: Invalid argument
                    _hits = [_l.strip() for _l in _lines
                             if "sysctl:" in _l and "A3E-END" not in _l]
                # BSD sysctl show_var fails silently (sysctl.c:806-810):
                # an EINVAL value prints NOTHING, terminator still arrives
                # (cycle310 hw.machine) — that is failure evidence, not a
                # missing terminator.
                _ev = _hits[0][:120] if _hits else \
                    "<no output line: sysctl failed silently>"
            log("A3E-DIAG %s %s" % (_nm, _ev))
        run("id; echo A3E-END-ID-$((9*9))", rb"A3E-END-ID-81",
            "id", [(rb"uid=0\(root\)", "uid0root")])
        run("ls /; echo A3E-END-LS-$((9*9))", rb"A3E-END-LS-81",
            "ls-root", [(rb"\betc\b", "etc"), (rb"\bbin\b", "bin")])
        run("echo A3E-ECHO-$((7*8)); echo A3E-END-ECHO-$((9*9))", rb"A3E-END-ECHO-81",
            "echo", [(rb"A3E-ECHO-56", "echo56")])
        run("cat /etc/hosts; echo A3E-END-HOSTS-$((9*9))", rb"A3E-END-HOSTS-81",
            "hosts", [(rb"127\.0\.0\.1", "loopback"), (rb"broadcasthost", "broadcasthost")])
        out1 = send_cmd("launchctl list; echo A3E-END-LC-$((9*9))", rb"A3E-END-LC-81")
        ok_lc = verdict("procs-launchctl", out1 is not None and
                        re.search(rb"com\.apple\.getty", out1) is not None,
                        "getty job listed" if out1 else "no terminator")
        # No-arg ps lists only same-tty processes (BSD semantics, ps.c
        # xkeep filter: launchd has no controlling tty, so plain ps
        # correctly omits pid1 — cycle309); -ax lists every process,
        # which is what proves launchd. Evidence names what is missing.
        out2 = send_cmd("ps -ax; echo A3E-END-PS-$((9*9))", rb"A3E-END-PS-81")
        if out2 is None:
            _ps_ev = "no terminator"
            ok_ps = verdict("procs-ps", False, _ps_ev)
        else:
            _miss = [n for n in (b"zsh", b"launchd")
                     if not re.search(n, out2)]
            ok_ps = verdict("procs-ps", not _miss,
                            "zsh+launchd in ps -ax" if not _miss
                            else "ps -ax missing: " + ",".join(
                                m.decode() for m in _miss))
            for _ln in out2.decode("utf-8", "replace").splitlines():
                _ln = _ln.strip()
                if _ln and "A3E-END-PS" not in _ln and (
                        "launchd" in _ln or "zsh" in _ln or "ps" in _ln
                        or _ln.startswith("PID")):
                    log("A3E-DIAG ps-ax %s" % _ln[:120])
        results["procs"] = ok_lc and ok_ps
        run("mount; echo A3E-END-MOUNT-$((9*9))", rb"A3E-END-MOUNT-81",
            "mount", [(rb"hfs", "hfs"), (rb" on / ", "on-root")])
        run("sysctl hw.ncpu; echo A3E-END-NCPU-$((9*9))", rb"A3E-END-NCPU-81",
            "ncpu", [(rb"hw\.ncpu:\s*%d\b" % smp, "ncpu=%d" % smp)])
        run("date; echo A3E-END-DATE-$((9*9))", rb"A3E-END-DATE-81",
            "date", [(rb"(Mon|Tue|Wed|Thu|Fri|Sat|Sun) ", "weekday")])
        run("echo a3e-pipe-magic | tr a-z A-Z > /tmp/a3e-pipe.txt; "
            "cat /tmp/a3e-pipe.txt; echo A3E-END-PIPE-$((9*9))", rb"A3E-END-PIPE-81",
            "pipe-redir", [(rb"A3E-PIPE-MAGIC", "uppercased-file-content")])

        # exit -> getty respawn (KeepAlive) -> second login -> shell again.
        send_paced("exit\n")
        relog = False
        if wait_count(rb"login: ", 2, WAIT_SHELL_S):
            time.sleep(SETTLE_S)
            send_paced("root\n")
            relog = send_cmd("echo A3E-RELOGIN-$((6*6))", rb"A3E-RELOGIN-36",
                             WAIT_SHELL_S) is not None
        results["relogin"] = verdict("relogin", relog,
                                     "second shell answered" if relog
                                     else "no second login/shell")
    else:
        for cid in order[1:]:
            results[cid] = verdict(cid, False, "skipped: no shell from R11")
except OSError as e:
    if mode != "ladder":
        log("A8-WARN socket error: %s" % e)
        open(done_path, "w").write("%s FAIL\n" % mode.upper())
        sys.exit(1)
    log("A3E-WARN socket error: %s" % e)
    for cid in order:
        if cid not in results:
            verdict(cid, False, "socket error")
            results[cid] = False

r11 = results.get("shell-alive", False)
r12_ids = [c for c in order if c != "shell-alive"]
r12 = all(results.get(c, False) for c in r12_ids)
log("A3E R11 %s" % ("PASS" if r11 else "FAIL"))
log("A3E R12 %s" % ("PASS" if r12 else "FAIL"))
with open(done_path, "w") as f:
    f.write("R11 %s\nR12 %s\n" % ("PASS" if r11 else "FAIL",
                                  "PASS" if r12 else "FAIL"))
sys.exit(0 if (r11 and r12) else 1)
