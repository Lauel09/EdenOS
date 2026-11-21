#!/usr/bin/env python3
"""Z6 gate: compare Z6 probe output from the guest serial log with host output.

Usage: Z6-gate.py <serial.log> <host-fifo.txt> <host-kqueue.txt> <host-signal.txt>

Only deterministic key/value lines (known prefixes) are compared; INFO lines
such as errno strings are ignored.  Prints one PASS/FAIL per backlog item and
overall PASS/FAIL.
"""
import re
import sys

PREFIXES = (
    "MKFIFO", "FIFO-", "READER-", "WRITER-",
    "KQUEUE-", "PIPE-", "SOCK-", "TIMER-", "VNODE-", "PROC-",
    "SIG-", "SIGCHLD-", "WAITPID-", "SIGCONT-",
    "SETPGID-", "GETPGID-", "KILLPG-",
)

ITEMS = {
    "fifo": ("MKFIFO", "FIFO-ISFIFO", "FIFO-ROUNDTRIP", "READER-READ"),
    "kqueue": ("KQUEUE-OPEN", "PIPE-READ-FIRED", "SOCK-WRITE-FIRED",
               "SOCK-READ-FIRED", "TIMER-FIRED", "VNODE-FIRED",
               "PROC-ADD", "PROC-EXIT-FIRED"),
    "signal": ("SIG-SIGCHLD", "SIGCHLD-DELIVERED", "WAITPID-WNOHANG-live",
               "WAITPID-WUNTRACED", "SIGCONT-RESUME", "SETPGID-CHILD",
               "GETPGID-CHILD", "KILLPG-SIGNALED"),
}


def keypairs(path):
    out = {}
    with open(path, "rb") as f:
        data = f.read().decode("utf-8", "replace")
    for raw in data.splitlines():
        line = raw.replace("\r", "").strip()
        if not any(line.startswith(p) for p in PREFIXES):
            continue
        key = re.split(r"[ =\t]", line, maxsplit=1)[0]
        out[key] = line
    return out


def main():
    serial, *hosts = sys.argv[1:]
    guest = keypairs(serial)
    host = {}
    for h in hosts:
        host.update(keypairs(h))
    ok = True
    for item, keys in ITEMS.items():
        bad = []
        for k in keys:
            g = guest.get(k)
            h = host.get(k)
            if g is None or h is None or g != h:
                bad.append("%s(host=%r guest=%r)" % (k, h, g))
        if bad:
            ok = False
            print("Z6-%s FAIL: %s" % (item, "; ".join(bad)))
        else:
            print("Z6-%s PASS" % item)
    print("Z6-GATE %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
