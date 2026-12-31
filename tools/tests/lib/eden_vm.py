# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Start an EdenOS desktop VM, run commands in it, look at the screen, stop it.

A test holds only its own checks:

    with EdenVM(img_dir, out_dir) as vm:
        rc, text = vm.run("/usr/local/bin/my-probe")
        vm.check("probe", rc == 0, text)
        vm.check("red", vm.wait_screen("red.png", lambda img: is_red(img.pixel(640, 400))))
    sys.exit(vm.finish())

gate_vm_image in gate-common.sh makes img_dir. vm.qmp is the QMPDriver for
mouse and keyboard. A crash or panic on the serial console fails finish().
"""

from __future__ import annotations

import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path
from typing import Callable, List, Optional, Sequence, Tuple

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "tests" / "desktop-e2e"))

from png_verify import FrameImage, write_checkpoint  # noqa: E402
from qmp_driver import QMPDriver, SerialWatcher, terminate_qemu  # noqa: E402

# Same markers as gate_assert_serial_clean in gate-common.sh, plus ReportCrash.
FATAL_RE = re.compile(
    r"panic\(|[Kk]ernel [Pp]anic|Debugger called|SIGSEGV|Segmentation fault|Abort trap|EXC_BAD_ACCESS|"
    r"EXC_BAD_INSTRUCTION|EXC_CRASH|EXC_CORPSE_NOTIFY|corpse|EDEN_ASSERT_FAIL|ReportCrash: (?:wrote|crash)"
)
# gate_vm_image installs eden_dock_window (dock_window.c): the Dock runs and has a window on screen.
DESKTOP_READY = "test -f /tmp/systemuiserver.ready && /usr/local/bin/eden_dock_window"


class VMError(RuntimeError):
    """The VM did not start, answer in time or stay up."""


class EdenVM:
    def __init__(
        self,
        img_dir: str,
        out_dir: str,
        command: Optional[Sequence[str]] = None,
        desktop: bool = True,
    ) -> None:
        """command replaces the QEMU command line; without desktop there is no login, screen or QMP."""
        self.out = Path(out_dir)
        self.out.mkdir(parents=True, exist_ok=True)
        self.pipe = self.out / "qmp"
        self.desktop = desktop
        # eden-desktop.sh rebuilds the image, without the test files, if the size differs.
        size, hidpi = ("", "") if command else (Path(img_dir) / "vm-mode").read_text().split()
        self.command = list(command) if command else [
            "/bin/sh", str(REPO / "tools" / "qemu" / "eden-desktop.sh"),
            "--arch", "arm64", "--autologin", "--headless", "--preset", size, "--hidpi", hidpi,
            "--no-audio", "--reuse-img", "--img-dir", str(img_dir), "--qmp", f"pipe:{self.pipe}",
        ]
        self.qmp: Optional[QMPDriver] = None
        self.checks = 0
        self.failed: List[str] = []
        self._seq = 0
        self._pids: List[int] = []

    # --- start and stop -------------------------------------------------

    def __enter__(self) -> "EdenVM":
        for sig in (signal.SIGTERM, signal.SIGHUP):
            signal.signal(sig, lambda *_: sys.exit(143))
        if self.desktop:
            self._remove_pipes()
            for end in (".in", ".out"):
                os.mkfifo(f"{self.pipe}{end}")
        self._stderr = open(self.out / "qemu.stderr", "wb")
        self.proc = subprocess.Popen(
            self.command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self._stderr,
            bufsize=0, start_new_session=True,
        )
        self.serial = SerialWatcher(self.proc, self.out / "serial.log")
        try:
            if self.desktop:
                self._login()
        except BaseException:
            self._stop()
            raise
        return self

    def __exit__(self, *_exc) -> None:
        self._stop()

    def _login(self) -> None:
        # Wait on the serial console first: opening QMP blocks if QEMU never starts.
        if not self.serial.wait_for(r"login:", 120, lookback=8192):
            raise VMError(f"no login prompt; see {self.out}/serial.log and qemu.stderr")
        self.qmp = QMPDriver.connect_pipe(self.pipe)
        self.serial.send_command("root")
        if not self.serial.wait_for(r"root@localhost[^\n]*# |[#$] \s*$", 30, lookback=8192):
            raise VMError("no root shell after login")
        self.serial.send_command("exec /bin/sh")
        last = ""

        def ready() -> bool:
            nonlocal last
            rc, last = self.run(DESKTOP_READY)
            return rc == 0

        if not self.wait_until(ready, 60):
            raise VMError(f"the desktop did not become ready: {last[-800:]}")
        # Autologin opens a terminal window that would cover the test window.
        self.run("killall -9 alacritty 2>/dev/null")
        self.serial.pump(0.8)

    def _stop(self) -> None:
        if self.proc.poll() is None:
            for pid in self._pids:
                try:
                    self.run(f"kill -9 {pid} 2>/dev/null", 5)
                except VMError:
                    break
        self.serial.pump(0.3)
        try:
            terminate_qemu(self.proc, self.qmp)
        finally:
            self.serial.close()
            for stream in (self.proc.stdin, self.proc.stdout, self._stderr):
                stream.close()
            self._remove_pipes()

    def _remove_pipes(self) -> None:
        for end in (".in", ".out"):
            Path(f"{self.pipe}{end}").unlink(missing_ok=True)

    # --- commands in the VM ---------------------------------------------

    def run(self, cmd: str, timeout: float = 20.0) -> Tuple[int, str]:
        """Run a shell command; return its exit code and output. Raises VMError on timeout."""
        self._seq += 1
        begin, end = f"__VM_B{self._seq}__", f"__VM_E{self._seq}__"
        start = len(self.serial.buf)
        line = f"\nprintf '\\n{begin}\\n'; ( {cmd}\n); printf '\\n{end}%d\\n' $?\n".encode()
        # The console drops input that arrives too fast.
        try:
            for i in range(0, len(line), 40):
                self.proc.stdin.write(line[i:i + 40])
                self.serial.pump(0.012)
        except (OSError, ValueError) as err:
            raise VMError(f"the VM is not running: {cmd}") from err
        # The markers count only on a line of their own, not in the echoed command.
        rx = re.compile(rf"(?:^|\n){begin}\n(.*?)\n{end}(\d+)\n", re.S)
        deadline = time.monotonic() + timeout
        while True:
            found = rx.search(self.serial.text(start))
            if found:
                return int(found.group(2)), found.group(1).strip()
            if self.proc.poll() is not None:
                raise VMError(f"the VM stopped during: {cmd}")
            if time.monotonic() >= deadline:
                raise VMError(f"no answer in {timeout:g} s: {cmd}")
            self.serial.pump(0.1)

    def start(self, cmd: str, log: str) -> int:
        """Start one program in the background with its output in log; return its process id."""
        if re.search(r"[;&|\n]", cmd):
            raise ValueError(f"start() takes one program, not a command list: {cmd}")
        _, text = self.run(f"{cmd} >{log} 2>&1 </dev/null & echo PID=$!")
        found = re.search(r"PID=(\d+)", text)
        if not found:
            raise VMError(f"could not start: {cmd}")
        self._pids.append(int(found.group(1)))
        return self._pids[-1]

    def read(self, path: str) -> str:
        """Return a text file from the VM, or "" if it does not exist."""
        return self.run(f"cat {path} 2>/dev/null")[1]

    def wait_until(self, test: Callable[[], bool], timeout: float = 8.0) -> bool:
        deadline = time.monotonic() + timeout
        while True:
            if test():
                return True
            if time.monotonic() >= deadline:
                return False
            self.serial.pump(0.15)

    def wait_file(self, path: str, timeout: float = 8.0) -> bool:
        return self.wait_until(lambda: self.run(f"test -f {path}")[0] == 0, timeout)

    def wait_exit(self, pid: int, timeout: float = 8.0) -> bool:
        return self.wait_until(lambda: self.run(f"kill -0 {pid} 2>/dev/null")[0] != 0, timeout)

    # --- screen -----------------------------------------------------------

    def screenshot(self, name: str) -> FrameImage:
        path, img = self.qmp.screendump(self.out / "pngs" / name)
        write_checkpoint(img, path, meta={"step": name})
        return img

    def wait_screen(self, name: str, test: Callable[[FrameImage], bool], timeout: float = 8.0) -> bool:
        """Take screenshots until test(image) is true; the last one stays on disk."""
        return self.wait_until(lambda: test(self.screenshot(name)), timeout)

    # --- result -----------------------------------------------------------

    def check(self, key: str, ok: bool, detail: object = "") -> bool:
        self.checks += 1
        if not ok:
            self.failed.append(key)
        print(f"CHECK {key}: {'PASS' if ok else 'FAIL'} {detail}".rstrip(), flush=True)
        return bool(ok)

    def finish(self) -> int:
        """Check the serial log, print the totals and return the exit code."""
        fatal = [ln for ln in self.serial.text().splitlines() if FATAL_RE.search(ln)]
        if self.checks == 0:
            self.check("any_checks_ran", False)
        self.check("serial_clean", not fatal, " | ".join(fatal[:5]))
        print(f"CHECKS={self.checks}\nFAILS={len(self.failed)}", flush=True)
        return 1 if self.failed else 0
