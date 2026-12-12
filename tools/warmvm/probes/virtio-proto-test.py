#!/usr/bin/env python3
"""Host-only protocol test for the H3 virtio-console transport (no QEMU).

Part 1 drives tools/warmvm/run's VirtioLink against a fake guest written in
Python (fragmented frames, xfer sha check, exec frames, error paths).
Part 2 builds the real warmvm-agent for the host and speaks the protocol to
it over a PTY standing in for /dev/virtiocon0 (ping, 1 MiB xfer with sha,
exec, bad-sha rejection, get via /bin/cat).

Usage: python3 tools/warmvm/probes/virtio-proto-test.py
Exit: 0 PASS, 1 FAIL.
"""
import base64
import hashlib
import importlib.machinery
import importlib.util
import os
import pty
import queue
import random
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import tty
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
RUN = ROOT / "tools/warmvm/run"
AGENT_SRC = ROOT / "tools/warmvm/agent/warmvm-agent.c"
OUT = ROOT / "out/H3"

VF_MAGIC = 0x574d5631
VT_PING, VT_PONG, VT_XFER, VT_XFEROK, VT_EXEC, VT_BEGIN, VT_OUT, VT_ERR, VT_END = range(1, 10)
VT_FETCH, VT_DATA, VT_FETCHOK = range(10, 13)
VT_ACK = 13
VT_RESTART = 14

fails = 0


def check(name, cond, detail=""):
    global fails
    print(("PASS " if cond else "FAIL ") + name + ((" " + detail) if detail and not cond else ""))
    if not cond:
        fails += 1


def load_run():
    loader = importlib.machinery.SourceFileLoader("warmvm_run", str(RUN))
    spec = importlib.util.spec_from_loader("warmvm_run", loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def frame(mtype, payload=b""):
    return struct.pack("<III", VF_MAGIC, mtype, len(payload)) + payload


class FrameReader:
    def __init__(self, readfn):
        self.readfn = readfn
        self.buf = b""

    def exact(self, n):
        out = bytearray(n)
        off = 0
        while off < n and self.buf:
            take = min(n - off, len(self.buf))
            out[off:off + take] = self.buf[:take]
            self.buf = self.buf[take:]
            off += take
        while off < n:
            d = self.readfn(n - off)
            if not d:
                raise EOFError
            out[off:off + len(d)] = d
            off += len(d)
        return bytes(out)

    def frame(self):
        magic, mtype, ln = struct.unpack("<III", self.exact(12))
        assert magic == VF_MAGIC, magic
        return mtype, (self.exact(ln) if ln else b"")


class FakeGuest(threading.Thread):
    """Speaks the guest side of the protocol with hostile fragmentation."""

    def __init__(self, path):
        super().__init__(daemon=True)
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(1)
        self.port = self.srv.getsockname()[1]
        self.rng = random.Random(7)
        self.bad_xfer = False
        self.silent_exec = False
        self.xfer_bytes = 0
        self.files = {}

    def send_fragmented(self, conn, data):
        i = 0
        while i < len(data):
            n = self.rng.randint(1, 97)
            conn.sendall(data[i:i + n])
            i += n

    def run(self):
        conn, _ = self.srv.accept()
        rd = FrameReader(conn.recv)
        try:
            while True:
                mtype, p = rd.frame()
                if mtype == VT_PING:
                    self.send_fragmented(conn, frame(VT_PONG))
                elif mtype == VT_XFER:
                    dl = p[0] | (p[1] << 8)
                    dest = p[2:2 + dl].decode()
                    size = struct.unpack("<Q", p[2 + dl:10 + dl])[0]
                    sha = p[10 + dl:42 + dl]
                    data = p[42 + dl:]
                    assert len(data) == size, (len(data), size)
                    got = hashlib.sha256(data).digest()
                    self.xfer_bytes = size
                    if self.bad_xfer or got != sha:
                        self.send_fragmented(conn, frame(VT_XFEROK, b"err fake"))
                    else:
                        self.send_fragmented(conn, frame(
                            VT_XFEROK, b"ok %d %s" % (size, hashlib.sha256(data).hexdigest().encode())))
                elif mtype == VT_EXEC:
                    if self.silent_exec:
                        continue
                    text = p.decode()
                    rid = [ln for ln in text.splitlines() if ln.startswith("id=")][0][3:]
                    self.send_fragmented(conn, frame(VT_BEGIN, rid.encode()))
                    self.send_fragmented(conn, frame(VT_OUT, b"hello "))
                    self.send_fragmented(conn, frame(VT_OUT, b"world"))
                    self.send_fragmented(conn, frame(VT_ERR, b"boo"))
                    self.send_fragmented(conn, frame(VT_END, ("%s 7 0" % rid).encode()))
                elif mtype == VT_FETCH:
                    dl = p[0] | (p[1] << 8)
                    path = p[2:2 + dl].decode()
                    off = struct.unpack("<Q", p[2 + dl:10 + dl])[0] if len(p) >= 10 + dl else 0
                    data = self.files.get(path, b"")
                    stop = threading.Event()

                    def drain_acks(conn=conn, stop=stop):
                        import select
                        while not stop.is_set():
                            r, _, _ = select.select([conn], [], [], 0.05)
                            if not r:
                                continue
                            try:
                                if not conn.recv(65536):
                                    break
                            except OSError:
                                break
                    th = threading.Thread(target=drain_acks, daemon=True)
                    th.start()
                    try:
                        for i in range(off, len(data), 3000):
                            self.send_fragmented(conn, frame(
                                VT_DATA, struct.pack("<Q", i) + data[i:i + 3000]))
                    finally:
                        stop.set()
                        th.join(1)
                    if path in self.files:
                        self.send_fragmented(conn, frame(
                            VT_FETCHOK, b"ok %d %s" % (len(data), hashlib.sha256(data).hexdigest().encode())))
                    else:
                        self.send_fragmented(conn, frame(VT_FETCHOK, b"err open: No such file or directory"))
                elif mtype == VT_ACK:
                    pass
        except (EOFError, OSError):
            pass


def test_runner():
    run = load_run()
    run.EXEC_GRACE = 2
    g = FakeGuest(None)
    g.start()
    run.VPORT = g.port
    link = run.VirtioLink()
    link.connect(5)

    check("runner ping", link.ping())

    data = os.urandom(16 * 1024 * 1024)
    t0 = time.monotonic()
    sha = link.xfer("/private/tmp/.warmvm/big.bin", data)
    dt = time.monotonic() - t0
    check("runner 16 MiB xfer sha", sha == hashlib.sha256(data).hexdigest())
    check("runner 16 MiB xfer host overhead <5s", dt < 5.0, "%.3fs" % dt)
    print("  runner 16 MiB xfer %.3fs" % dt)

    g.files["/private/tmp/.warmvm/big.bin"] = data
    got = link.fetch("/private/tmp/.warmvm/big.bin")
    check("runner 16 MiB fetch sha", got == data)
    try:
        link.fetch("/private/tmp/.warmvm/nope.bin")
        check("runner fetch error path", False)
    except SystemExit:
        check("runner fetch error path", True)

    rid = "abc123"
    req = b"id=abc123\npath_b64=L2Jpbi9lY2hv\n"
    rc, sig, out, err = link.exec_req(req, rid, 10)
    check("runner exec rc/sig", (rc, sig) == (7, 0), f"{rc} {sig}")
    check("runner exec out", out == b"hello world", repr(out))
    check("runner exec err", err == b"boo", repr(err))

    g.bad_xfer = True
    try:
        link.xfer("/private/tmp/.warmvm/x", b"x" * 100)
        check("runner rejects bad xfer reply", False)
    except SystemExit:
        check("runner rejects bad xfer reply", True)
    g.bad_xfer = False

    g.silent_exec = True
    t0 = time.monotonic()
    try:
        link.exec_req(req, rid, 1)
        check("runner exec timeout", False)
    except SystemExit:
        check("runner exec timeout", True, "%.1fs" % (time.monotonic() - t0))
    link.close()


class PtyLink:
    """Agent side of the PTY stand-in. A reader thread always drains the
    master, like QEMU drains the chardev: the PTY only buffers ~1 KiB, so a
    blocking reader would deadlock against the agent's reply writes."""

    def __init__(self, master):
        self.fd = master
        self.lock = threading.Lock()
        self.frames = queue.Queue()
        self.thread = threading.Thread(target=self._reader, daemon=True)
        self.thread.start()

    def _reader(self):
        rd = FrameReader(self.read)
        while True:
            try:
                self.frames.put(rd.frame())
            except (OSError, EOFError, AssertionError) as e:
                self.frames.put(e)
                return

    def read(self, n):
        try:
            return os.read(self.fd, n)
        except OSError:
            return b""

    def send(self, mtype, payload=b""):
        data = frame(mtype, payload)
        with self.lock:
            while data:
                try:
                    k = os.write(self.fd, data)
                    data = data[k:]
                except BlockingIOError:
                    time.sleep(0.0005)

    def recv(self, timeout=120):
        item = self.frames.get(timeout=timeout)
        if isinstance(item, Exception):
            raise SystemExit("agent link reader died: %r" % (item,))
        return item


def test_agent():
    OUT.mkdir(parents=True, exist_ok=True)
    agent = OUT / "warmvm-agent-host"
    r = subprocess.run(["cc", "-Wall", "-Wextra", "-Wno-unused-parameter", "-O2",
                        "-o", str(agent), str(AGENT_SRC)],
                       capture_output=True, text=True)
    check("agent host build", r.returncode == 0, r.stderr[-500:])
    if r.returncode:
        return
    master, slave = pty.openpty()
    tty.setraw(slave)
    slave_name = os.ttyname(slave)
    tmp = tempfile.mkdtemp(prefix="h3agent-")
    env = dict(os.environ,
               WARMVM_VCON_PATH=slave_name,
               WARMVM_TMPDIR=tmp,
               WARMVM_AGENT_NOCONSOLE="1",
               WARMVM_AGENT_NOESP="1")
    logf = open(Path(tmp) / "agent.stdout", "wb")
    p = subprocess.Popen([str(agent), "daemon"], env=env,
                         stdout=logf, stderr=logf, stdin=subprocess.DEVNULL)
    link = None
    try:
        link = PtyLink(master)
        time.sleep(0.3)
        link.send(VT_PING)
        mtype, _ = link.recv()
        check("agent ping", mtype == VT_PONG, str(mtype))

        data = os.urandom(160 * 1024)
        sha = hashlib.sha256(data).hexdigest()
        dest = Path(tmp) / "sub/big.bin"
        d = str(dest).encode()
        link.send(VT_XFER, struct.pack("<H", len(d)) + d +
                  struct.pack("<Q", len(data)) + bytes.fromhex(sha) + data)
        mtype, reply = link.recv()
        check("agent 160 KiB xfer reply", mtype == VT_XFEROK and
              reply == b"ok %d %s" % (len(data), sha.encode()), repr(reply[:120]))
        check("agent 160 KiB xfer file sha",
              dest.exists() and hashlib.sha256(dest.read_bytes()).hexdigest() == sha)

        link.send(VT_FETCH, struct.pack("<H", len(d)) + d + struct.pack("<Q", 0))
        got = b""
        while True:
            mtype, pl = link.recv()
            if mtype == VT_DATA:
                seq = struct.unpack("<Q", pl[:8])[0]
                assert seq == len(got), (seq, len(got))
                got += pl[8:]
                link.send(VT_ACK, struct.pack("<Q", len(got)))
            elif mtype == VT_FETCHOK:
                check("agent fetch reply", pl.startswith(b"ok "), repr(pl[:80]))
                break
        check("agent fetch sha", hashlib.sha256(got).hexdigest() == sha)

        # A RESTART must resume the stream at the requested offset.
        link.send(VT_FETCH, struct.pack("<H", len(d)) + d + struct.pack("<Q", 0))
        got = b""
        restarted = skipped = False
        while True:
            mtype, pl = link.recv()
            if mtype == VT_DATA:
                seq = struct.unpack("<Q", pl[:8])[0]
                if seq == len(got):
                    if not skipped and len(got) >= 64 * 1024:
                        skipped = True  # pretend this frame was lost
                        continue
                    got += pl[8:]
                    link.send(VT_ACK, struct.pack("<Q", len(got)))
                elif seq > len(got) and not restarted:
                    link.send(VT_RESTART, struct.pack("<Q", len(got)))
                    restarted = True
            elif mtype == VT_FETCHOK:
                check("agent fetch after restart reply", pl.startswith(b"ok "), repr(pl[:80]))
                break
        check("agent fetch honors RESTART", restarted and got == data, f"{len(got)}")

        bad = bytearray(data[:4096])
        bad[0] ^= 0xff
        link.send(VT_XFER, struct.pack("<H", len(d)) + d +
                  struct.pack("<Q", len(bad)) + bytes.fromhex(sha) + bytes(bad))
        mtype, reply = link.recv()
        check("agent rejects bad sha", mtype == VT_XFEROK and reply.startswith(b"err"), repr(reply[:120]))

        req = b"id=pty1\npath_b64=L2Jpbi9lY2hv\nargv_b64=L2Jpbi9lY2hvAGhpAA==\n"
        link.send(VT_EXEC, req)
        out = b""
        rc = sig = None
        while True:
            mtype, pl = link.recv()
            if mtype == VT_OUT:
                out += pl
            elif mtype == VT_END:
                _, rc, sig = pl.decode().split()
                rc, sig = int(rc), int(sig)
                break
        check("agent exec echo", out.strip() == b"hi" and rc == 0 and sig == 0,
              repr((out, rc, sig)))

        b64 = lambda x: base64.b64encode(x).decode()
        req = ("id=pty2\npath_b64=%s\nargv_b64=%s\n" % (
            b64(b"/bin/cat"), b64(b"/bin/cat\0" + str(dest).encode() + b"\0"))).encode()
        link.send(VT_EXEC, req)
        out = b""
        while True:
            mtype, pl = link.recv()
            if mtype == VT_OUT:
                out += pl
            elif mtype == VT_END:
                break
        check("agent get via cat sha", hashlib.sha256(out).hexdigest() == sha)
    finally:
        p.terminate()
        try:
            p.wait(5)
        except subprocess.TimeoutExpired:
            p.kill()
        os.close(slave)  # reader thread on master sees EOF, then close is safe
        if link is not None:
            link.thread.join(2)
        os.close(master)
        logf.close()


def test_fetch_recovery():
    """Runner fetch must survive a lost DATA frame and a stall by restarting
    the agent stream at the first missing offset."""
    run = load_run()
    run.VirtioLink.FETCH_TIMEOUT = 0.5
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    run.VPORT = srv.getsockname()[1]
    data = os.urandom(200 * 1024)
    gap = 64 * 1024
    errs = []

    def guest():
        try:
            conn, _ = srv.accept()
            rd = FrameReader(conn.recv)
            mtype, p = rd.frame()
            assert mtype == VT_FETCH, mtype
            dl = p[0] | (p[1] << 8)
            assert struct.unpack("<Q", p[2 + dl:10 + dl])[0] == 0
            conn.sendall(frame(VT_DATA, struct.pack("<Q", 0) + data[:gap]))
            # a frame truncated by the chardev: header + only part of the payload
            cut = frame(VT_DATA, struct.pack("<Q", 2 * gap) + data[2 * gap:3 * gap])
            conn.sendall(cut[:12 + 8 + 4096])
            while True:
                mtype, p = rd.frame()
                if mtype == VT_RESTART and struct.unpack("<Q", p)[0] == gap:
                    break
            time.sleep(1.0)  # stall longer than FETCH_TIMEOUT
            conn.sendall(frame(VT_DATA, struct.pack("<Q", gap) + data[gap:2 * gap]))
            conn.sendall(frame(VT_DATA, struct.pack("<Q", 2 * gap) + data[2 * gap:]))
            conn.sendall(frame(VT_FETCHOK, b"ok %d %s" % (
                len(data), hashlib.sha256(data).hexdigest().encode())))
            conn.settimeout(0.2)
            end = time.time() + 5
            while time.time() < end:  # stay up until the runner is done
                try:
                    if not conn.recv(65536):
                        break
                except socket.timeout:
                    continue
            conn.close()
        except Exception as e:  # noqa: BLE001 - reported as a check below
            errs.append(e)

    th = threading.Thread(target=guest, daemon=True)
    th.start()
    link = run.VirtioLink()
    link.connect(5)
    try:
        got = link.fetch("/fake/gap.bin")
        check("runner fetch recovers from a truncated frame + stall",
              got == data, f"{len(got)} bytes")
    finally:
        link.close()
        srv.close()
        th.join(5)
    check("runner fetch recovery guest script", not errs, repr(errs))


def main():
    test_runner()
    test_fetch_recovery()
    test_agent()
    print("VIRTIO-PROTO-TEST", "PASS" if fails == 0 else f"FAIL ({fails})")
    return 0 if fails == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
