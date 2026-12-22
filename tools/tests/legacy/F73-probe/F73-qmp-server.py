#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# H4 qmp hook: run the F73 TLS test server on the host for the duration of the
# boot and stop it once the guest probe prints its done marker.
# Usage: F73-qmp-server.py <qmp-sock> <serial-log> <out-dir>

import os
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
WSS_PORT = "27373"
STREAM_PORT = "27374"


def kill_stale_servers():
    try:
        pids = subprocess.check_output(["pgrep", "-f", "F73-tls-server.py"]).split()
    except subprocess.CalledProcessError:
        return
    for pid in pids:
        try:
            os.kill(int(pid), signal.SIGTERM)
        except OSError:
            pass
    time.sleep(0.5)


def main():
    serial = sys.argv[2]
    kill_stale_servers()
    server = subprocess.Popen(
        [sys.executable, os.path.join(HERE, "F73-tls-server.py"),
         os.path.join(HERE, "F73-server-cert.pem"),
         os.path.join(HERE, "F73-server-key.pem"),
         WSS_PORT, STREAM_PORT],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.time() + 900
    rc = 0
    try:
        while time.time() < deadline:
            try:
                with open(serial, "rb") as f:
                    data = f.read()
            except OSError:
                data = b""
            if b"F73-TLS DONE" in data or b"F73-GATE" in data:
                break
            if server.poll() is not None:
                rc = 1
                break
            time.sleep(1)
    finally:
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
    return rc


if __name__ == "__main__":
    sys.exit(main())
