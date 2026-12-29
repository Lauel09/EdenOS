# SPDX-License-Identifier: MPL-2.0
"""Reusable QEMU QMP desktop input driver & serial watcher for EdenOS E2E gates.

Supports both Unix domain sockets (unix:<path>) and QEMU pipe pairs
(pipe:<prefix>, opening <prefix>.in and <prefix>.out).
Provides:
  - human-monitor-command execution
  - screendump (PPM -> PNG conversion via png_verify)
  - absolute pointer move / click / double-click / right-click / drag
  - keyboard typing & modifier chords (Cmd+Tab, Cmd+C, Cmd+V, Cmd+Q,
    Ctrl+Cmd+Q, Esc, Return, etc.)
  - deadline-driven serial prompt/marker polling (no fixed sleep loops)
  - panic & ReportCrash corpse log scanning
  - clean shutdown & process-group teardown
"""

from __future__ import annotations

import json
import os
import re
import select
import signal
import socket
import subprocess
import time
from pathlib import Path
from typing import Iterable, List, Optional, Sequence, Tuple, Union

from png_verify import FrameImage, load_ppm, write_png

ANSI_ESCAPE_RE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")

PANIC_PATTERNS = (
    "panic(",
    "Debugger called",
    "Kernel panic",
)

CRASH_PATTERNS = (
    "ReportCrash: wrote",
    "ReportCrash: crash",
    "EXC_CORPSE_NOTIFY",
    "Segmentation fault",
    "Abort trap",
)

SHIFT_CHAR_MAP = {
    ">": "dot",
    "<": "comma",
    "|": "backslash",
    "&": "7",
    "(": "9",
    ")": "0",
    "_": "minus",
    "+": "equal",
    ":": "semicolon",
    '"': "apostrophe",
    "!": "1",
    "@": "2",
    "#": "3",
    "$": "4",
    "%": "5",
    "^": "6",
    "*": "8",
    "?": "slash",
    "{": "bracket_left",
    "}": "bracket_right",
    "~": "grave_accent",
}

PLAIN_CHAR_MAP = {
    " ": "spc",
    "-": "minus",
    "=": "equal",
    ".": "dot",
    "/": "slash",
    ";": "semicolon",
    ",": "comma",
    "\n": "ret",
    "\r": "ret",
    "\t": "tab",
    "'": "apostrophe",
    "[": "bracket_left",
    "]": "bracket_right",
    "\\": "backslash",
    "`": "grave_accent",
}

MODIFIER_ALIASES = {
    "cmd": "meta_l",
    "command": "meta_l",
    "meta": "meta_l",
    "meta_l": "meta_l",
    "meta_r": "meta_r",
    "ctrl": "ctrl",
    "control": "ctrl",
    "shift": "shift",
    "alt": "alt",
    "opt": "alt",
    "option": "alt",
}


class QMPError(RuntimeError):
    """Raised on QMP transport EOF or protocol error."""


class QMPDriver:
    """QEMU Machine Protocol client for GUI desktop input & screendump capture."""

    def __init__(
        self,
        sock: Optional[socket.socket] = None,
        pipe_w: Optional[int] = None,
        pipe_r: Optional[int] = None,
        slow_mode: bool = False,
    ) -> None:
        self._sock = sock
        self._pipe_w = pipe_w
        self._pipe_r = pipe_r
        self._buf = b""
        self.slow_mode = slow_mode  # True on TCG (amd64) for wider event spacing
        self._closed = False

        # Consume QMP greeting banner and enter command mode
        self.greeting = self._readline()
        self.execute("qmp_capabilities")

    @classmethod
    def connect_unix(
        cls, sock_path: str | os.PathLike, timeout: float = 90.0, slow_mode: bool = False
    ) -> "QMPDriver":
        deadline = time.monotonic() + timeout
        last_err: Optional[Exception] = None
        while time.monotonic() < deadline:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            try:
                s.settimeout(15.0)
                s.connect(str(sock_path))
                return cls(sock=s, slow_mode=slow_mode)
            except OSError as exc:
                last_err = exc
                s.close()
                time.sleep(0.15)
        raise QMPError(f"Timed out connecting to QMP unix socket {sock_path}: {last_err}")

    @classmethod
    def connect_pipe(cls, pipe_prefix: str | os.PathLike, slow_mode: bool = False) -> "QMPDriver":
        prefix = str(pipe_prefix)
        qw = os.open(prefix + ".in", os.O_RDWR)
        qr = os.open(prefix + ".out", os.O_RDWR)
        return cls(pipe_w=qw, pipe_r=qr, slow_mode=slow_mode)

    def _read_chunk(self) -> bytes:
        if self._sock is not None:
            return self._sock.recv(65536)
        assert self._pipe_r is not None
        ready, _, _ = select.select([self._pipe_r], [], [], 15.0)
        if not ready:
            raise QMPError("QMP pipe read timed out")
        return os.read(self._pipe_r, 65536)

    def _write_all(self, data: bytes) -> None:
        if self._sock is not None:
            self._sock.sendall(data)
            return
        assert self._pipe_w is not None
        view = memoryview(data)
        total = 0
        while total < len(data):
            n = os.write(self._pipe_w, view[total:])
            if n <= 0:
                raise QMPError("QMP pipe write failed")
            total += n

    def _readline(self) -> dict:
        while b"\n" not in self._buf:
            chunk = self._read_chunk()
            if not chunk:
                raise QMPError("QMP EOF while reading response")
            self._buf += chunk
        line, self._buf = self._buf.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))

    def execute(self, command: str, arguments: Optional[dict] = None) -> object:
        payload = {"execute": command}
        if arguments is not None:
            payload["arguments"] = arguments
        self._write_all((json.dumps(payload) + "\n").encode("utf-8"))
        while True:
            msg = self._readline()
            if "return" in msg:
                return msg["return"]
            if "error" in msg:
                raise QMPError(f"QMP command {command!r} failed: {msg['error']}")
            # Ignore async QMP events ("event" key)

    def human_monitor_command(self, command_line: str) -> str:
        res = self.execute("human-monitor-command", {"command-line": command_line})
        return str(res) if res is not None else ""

    def screendump(
        self,
        out_path: str | os.PathLike,
        as_png: bool = True,
        keep_ppm: bool = False,
    ) -> Tuple[Path, FrameImage]:
        """Capture framebuffer via QMP screendump; optionally convert PPM -> PNG."""
        target = Path(out_path)
        target.parent.mkdir(parents=True, exist_ok=True)
        if as_png and target.suffix.lower() == ".png":
            ppm_path = target.with_suffix(".ppm")
            png_path = target
        else:
            ppm_path = target
            png_path = target.with_suffix(".png") if as_png else target

        self.execute("screendump", {"filename": str(ppm_path)})
        img = load_ppm(ppm_path)
        if as_png:
            write_png(img, png_path)
            if not keep_ppm and ppm_path != png_path:
                ppm_path.unlink(missing_ok=True)
            return png_path, img
        return ppm_path, img

    def send_events(self, events: Sequence[dict]) -> None:
        self.execute("input-send-event", {"events": list(events)})

    def _gap(self, fast_s: float, slow_s: Optional[float] = None) -> float:
        return (slow_s if slow_s is not None else fast_s * 2.5) if self.slow_mode else fast_s

    def move_abs(self, x: float, y: float, sw: float = 1280.0, sh: float = 800.0) -> None:
        ax = max(0, min(32767, int(round(x * 32767.0 / sw))))
        ay = max(0, min(32767, int(round(y * 32767.0 / sh))))
        self.send_events([
            {"type": "abs", "data": {"axis": "x", "value": ax}},
            {"type": "abs", "data": {"axis": "y", "value": ay}},
        ])

    def button(self, button: str, down: bool) -> None:
        self.send_events([{"type": "btn", "data": {"button": button, "down": bool(down)}}])

    def click(
        self,
        x: float,
        y: float,
        button: str = "left",
        sw: float = 1280.0,
        sh: float = 800.0,
    ) -> None:
        self.move_abs(x, y, sw=sw, sh=sh)
        time.sleep(self._gap(0.06, 0.16))
        self.button(button, True)
        time.sleep(self._gap(0.06, 0.16))
        self.button(button, False)
        time.sleep(self._gap(0.08, 0.20))

    def double_click(
        self,
        x: float,
        y: float,
        button: str = "left",
        sw: float = 1280.0,
        sh: float = 800.0,
    ) -> None:
        self.move_abs(x, y, sw=sw, sh=sh)
        time.sleep(self._gap(0.06, 0.16))
        for _ in range(2):
            self.button(button, True)
            time.sleep(self._gap(0.04, 0.10))
            self.button(button, False)
            time.sleep(self._gap(0.06, 0.14))

    def right_click(self, x: float, y: float, sw: float = 1280.0, sh: float = 800.0) -> None:
        self.click(x, y, button="right", sw=sw, sh=sh)

    def drag(
        self,
        x0: float,
        y0: float,
        x1: float,
        y1: float,
        steps: int = 16,
        step_delay: Optional[float] = None,
        button: str = "left",
        sw: float = 1280.0,
        sh: float = 800.0,
    ) -> None:
        steps = max(1, int(steps))
        delay = step_delay if step_delay is not None else self._gap(0.016, 0.032)
        self.move_abs(x0, y0, sw=sw, sh=sh)
        time.sleep(self._gap(0.06, 0.15))
        self.button(button, True)
        time.sleep(self._gap(0.05, 0.12))
        for i in range(1, steps + 1):
            frac = i / steps
            self.move_abs(x0 + (x1 - x0) * frac, y0 + (y1 - y0) * frac, sw=sw, sh=sh)
            time.sleep(delay)
        self.button(button, False)
        time.sleep(self._gap(0.08, 0.20))

    def key_down(self, qcode: str) -> None:
        self.send_events([{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}])

    def key_up(self, qcode: str) -> None:
        self.send_events([{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}])

    def tap_key(self, qcode: str) -> None:
        self.key_down(qcode)
        time.sleep(self._gap(0.04, 0.10))
        self.key_up(qcode)
        time.sleep(self._gap(0.04, 0.10))

    def chord(self, modifiers: Iterable[str], key: str) -> None:
        mods = [MODIFIER_ALIASES.get(m.lower(), m) for m in modifiers]
        for m in mods:
            self.key_down(m)
            time.sleep(self._gap(0.03, 0.08))
        self.tap_key(key)
        for m in reversed(mods):
            time.sleep(self._gap(0.03, 0.08))
            self.key_up(m)
        time.sleep(self._gap(0.06, 0.15))

    def cmd_tab(self) -> None:
        self.chord(["cmd"], "tab")

    def cmd_c(self) -> None:
        self.chord(["cmd"], "c")

    def cmd_v(self) -> None:
        self.chord(["cmd"], "v")

    def cmd_q(self) -> None:
        self.chord(["cmd"], "q")

    def ctrl_cmd_q(self) -> None:
        self.chord(["ctrl", "cmd"], "q")

    def press_esc(self) -> None:
        self.tap_key("esc")

    def press_return(self) -> None:
        self.tap_key("ret")

    def type_text(self, text: str) -> None:
        for ch in text:
            if "a" <= ch <= "z" or "0" <= ch <= "9":
                self.tap_key(ch)
            elif "A" <= ch <= "Z":
                self.chord(["shift"], ch.lower())
            elif ch in SHIFT_CHAR_MAP:
                self.chord(["shift"], SHIFT_CHAR_MAP[ch])
            elif ch in PLAIN_CHAR_MAP:
                self.tap_key(PLAIN_CHAR_MAP[ch])
            else:
                raise ValueError(f"Unsupported character for QMP typing: {ch!r}")

    def system_powerdown(self) -> None:
        try:
            self.execute("system_powerdown")
        except QMPError:
            pass

    def quit(self) -> None:
        try:
            self.execute("quit")
        except QMPError:
            pass

    def close(self) -> None:
        if self._closed:
            return
        self._closed = True
        if self._sock is not None:
            try:
                self._sock.close()
            except OSError:
                pass
        for fd in (self._pipe_w, self._pipe_r):
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    pass

    def __enter__(self) -> "QMPDriver":
        return self

    def __exit__(self, *_exc) -> None:
        self.close()


class SerialWatcher:
    """Deadline-driven serial stream poller for QEMU subprocess stdout + log file."""

    def __init__(self, proc: subprocess.Popen, log_path: str | os.PathLike) -> None:
        self.proc = proc
        self.log_path = Path(log_path)
        self.log_path.parent.mkdir(parents=True, exist_ok=True)
        self._log_f = open(self.log_path, "wb", buffering=0)
        self.buf = bytearray()

    def pump(self, duration: float = 0.1) -> None:
        end = time.monotonic() + max(0.0, duration)
        fd = self.proc.stdout.fileno() if self.proc.stdout is not None else -1
        while time.monotonic() < end:
            if fd < 0:
                break
            rem = max(0.01, end - time.monotonic())
            r, _, _ = select.select([fd], [], [], min(0.15, rem))
            if r:
                chunk = os.read(fd, 4096)
                if not chunk:
                    break
                self._log_f.write(chunk)
                self.buf.extend(chunk)
            elif self.proc.poll() is not None:
                break

    def text(self, start_pos: int = 0) -> str:
        raw = self.buf[start_pos:].decode("utf-8", "replace").replace("\r", "")
        return ANSI_ESCAPE_RE.sub("", raw)

    def wait_for(
        self,
        pattern: Union[str, re.Pattern],
        timeout: float,
        lookback: int = 0,
        fail_patterns: Sequence[str] = (),
    ) -> Optional[re.Match]:
        rx = re.compile(pattern) if isinstance(pattern, str) else pattern
        start_pos = max(0, len(self.buf) - lookback)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.pump(0.15)
            txt = self.text(start_pos)
            for fp in fail_patterns:
                if fp in txt:
                    return None
            m = rx.search(txt)
            if m:
                return m
            if self.proc.poll() is not None:
                return None
        return None

    def send_command(self, cmd: str) -> None:
        if self.proc.stdin is None:
            raise RuntimeError("QEMU process stdin is not available")
        self.proc.stdin.write((cmd + "\n").encode("utf-8"))
        self.proc.stdin.flush()

    def check_panics_and_crashes(self) -> Tuple[List[str], List[str]]:
        full = self.text(0)
        panics = [p for p in PANIC_PATTERNS if p in full]
        crashes = [c for c in CRASH_PATTERNS if c in full]
        return panics, crashes

    def close(self) -> None:
        try:
            self._log_f.close()
        except OSError:
            pass


def terminate_qemu(proc: subprocess.Popen, qmp: Optional[QMPDriver] = None, wait_s: float = 5.0) -> None:
    """Cleanly shut down a QEMU process and its process group with zero stragglers."""
    if qmp is not None:
        if proc.poll() is None:
            qmp.quit()
        qmp.close()
    if proc.poll() is None:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
        except Exception:
            try:
                proc.terminate()
            except Exception:
                pass
    try:
        proc.wait(timeout=wait_s)
    except Exception:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except Exception:
            try:
                proc.kill()
            except Exception:
                pass
        try:
            proc.wait(timeout=3.0)
        except Exception:
            pass
