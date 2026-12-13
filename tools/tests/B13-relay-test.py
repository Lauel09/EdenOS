#!/usr/bin/env python3
import re, select, socket, sys, threading, time
ROOT = sys.argv[1] if len(sys.argv) > 1 else "tools/tests/A64-interactive.py"
src = open(ROOT).read()
i = src.index("def b4_stdio_relay")
j = src.index("\ndef verdict", i)
code = src[i:j]
FLIGHT = b"S" * 100
RESP = b"R" * 20
def run_scenario(name, coalesced):
    logs = []
    fake_log = bytearray()
    lock = threading.Lock()
    def read_log():
        with lock:
            return bytes(fake_log)
    def flog(b):
        with lock:
            fake_log.extend(b)
    srv_seen = []
    ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind(("127.0.0.1", 0))
    ls.listen(1)
    port = ls.getsockname()[1]
    def server():
        ls.settimeout(10)
        try:
            c, _ = ls.accept()
        except OSError:
            return
        c.settimeout(10)
        buf = b""
        try:
            while b"CLIENTHELLO" not in buf:
                d = c.recv(4096)
                if not d:
                    break
                buf += d
            srv_seen.append(buf)
            c.sendall(FLIGHT)
            d = c.recv(4096)
            srv_seen.append(d or b"")
            if d:
                c.sendall(RESP)
            time.sleep(3)
        except OSError:
            pass
        try:
            c.close()
        except OSError:
            pass
        ls.close()
    st = threading.Thread(target=server, daemon=True)
    st.start()
    a, b = socket.socketpair()
    guest_done = threading.Event()
    def guest():
        b.settimeout(10)
        buf = b""
        try:
            while b"\n" not in buf:
                d = b.recv(4096)
                if not d:
                    return
                buf += d
        except OSError:
            guest_done.set()
            return
        ch = b"CLIENTHELLO"
        burst = b"B4-STDIO-BEGIN\nTX " + ch.hex().encode() + b"\nRR 0\n"
        if coalesced:
            flog(burst)
            b.sendall(burst)
        else:
            for piece in (b"B4-STDIO-BEGIN\n", b"TX " + ch.hex().encode() + b"\n", b"RR 0\n"):
                flog(piece)
                b.sendall(piece)
                time.sleep(0.15)
        collected = b""
        want = 0
        stage = 0
        try:
            while time.time() < time.time() + 12:
                d = b.recv(65536)
                if not d:
                    break
                buf += d
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    line = line.rstrip(b"\r")
                    if line.startswith(b"RX "):
                        parts = line.split(b" ")
                        if len(parts) < 4:
                            continue
                        off = int(parts[1])
                        chunk = bytes.fromhex(parts[2].decode())
                        collected += chunk
                        nxt = off + len(chunk)
                        if stage == 0 and len(collected) >= len(FLIGHT):
                            stage = 1
                            tx = b"TX " + b"CLIENT2".hex().encode() + b"\nRR %d\n" % nxt
                            flog(tx)
                            b.sendall(tx)
                        elif stage == 1 and len(collected) >= len(FLIGHT) + len(RESP):
                            flog(b"done\nB4-STDIO-END\nB4-STDIO-RC-0\n")
                            b.sendall(b"done\nB4-STDIO-END\n")
                            guest_done.set()
                            return
                        else:
                            rr = b"RR %d\n" % nxt
                            flog(rr)
                            b.sendall(rr)
                    elif line.startswith(b"RE "):
                        flog(b"done\nB4-STDIO-END\nB4-STDIO-RC-0\n")
                        b.sendall(b"done\nB4-STDIO-END\n")
                        guest_done.set()
                        return
        except (OSError, ValueError):
            pass
        guest_done.set()
    gt = threading.Thread(target=guest, daemon=True)
    gt.start()
    g = {"socket": socket, "time": time, "select": select, "CHAR_GAP_S": 0.0005,
         "log": lambda m: logs.append(m), "read_log": read_log,
         "wait_count": lambda *a, **k: True, "b4_hung": False, "sock": a}
    exec(code, g)
    t0 = time.time()
    ok = g["b4_stdio_relay"](name, port, 0.001, 6.0)
    el = time.time() - t0
    guest_done.wait(3)
    a.close()
    b.close()
    try:
        ls.close()
    except OSError:
        pass
    seen = b"".join(srv_seen)
    good = bool(ok) and b"CLIENTHELLO" in seen and b"CLIENT2" in seen and el < 5.0
    print("B13-RELAY %s ok=%s elapsed=%.2f seen=%r stats=%s" % (name, good, el, seen[:40], [x for x in logs if "stats" in x]))
    return good
r1 = run_scenario("coalesced", True)
r2 = run_scenario("split", False)
print("B13-RELAY-TEST", "PASS" if (r1 and r2) else "FAIL")
sys.exit(0 if (r1 and r2) else 1)
