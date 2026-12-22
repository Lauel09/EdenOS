#!/usr/bin/env python3
"""A6 gate: check FIFO, extended kqueue flags and syscalls 538/539 from one boot.

Usage: A6-gate.py <serial.log> <host-fifo.txt> <host-kqueue.txt>

FIFO and kqueue lines are deterministic and must match the host byte for byte.
taskport lines follow the guest's raw-syscall convention (the kernel int is
returned directly), so we accept either rc==errno or rc==-1 with that errno.
Prints one PASS/FAIL per backlog item and an overall result.
"""
import re
import sys

KQUEUE_KEYS = (
    "KQUEUE-OPEN", "TIMER-SEC", "TIMER-USEC", "TIMER-ABS",
    "VNODE-WRITE", "PROC-EXIT", "PROC-FORK",
)
FIFO_KEYS = ("MKFIFO", "FIFO-ISFIFO", "FIFO-ROUNDTRIP", "READER-READ")
TASKPORT_PREFIXES = ("TASKREAD-", "TASKINSPECT-", "TASKPORT-DONE")
# Apple errno values (bsd/sys/errno.h): EPERM=1, ESRCH=3, EINVAL=22.
EXPECTED = {
    "TASKREAD-PID0": 1,
    "TASKINSPECT-PID0": 1,
    "TASKREAD-BADPORT": 22,
    "TASKINSPECT-BADPORT": 22,
    "TASKREAD-PID999999": 3,
    "TASKINSPECT-PID999999": 3,
}


def keypairs(data):
    out = {}
    for raw in data.decode("utf-8", "replace").splitlines():
        line = raw.replace("\r", "").strip()
        key = re.split(r"[ =\t]", line, maxsplit=1)[0]
        if key:
            out[key] = line
    return out


def main():
    serial, *hosts = sys.argv[1:]
    with open(serial, "rb") as f:
        guest = keypairs(f.read())
    host = {}
    for path in hosts:
        with open(path, "rb") as f:
            host.update(keypairs(f.read()))

    ok = True

    # Item 1: FIFO on the merged tree.
    bad = [k for k in FIFO_KEYS
           if guest.get(k) is None or host.get(k) is None or guest[k] != host[k]]
    if bad:
        ok = False
        print("A6-FIFO FAIL: " + "; ".join(
            "%s(host=%r guest=%r)" % (k, host.get(k), guest.get(k)) for k in bad))
    else:
        print("A6-FIFO PASS")

    # Item 3: extended kqueue flags.
    bad = [k for k in KQUEUE_KEYS
           if guest.get(k) is None or host.get(k) is None or guest[k] != host[k]]
    # The final marker can pick up the head of the next echoed command on the
    # guest serial line ("/usr/local/biKQUEUE-DONE=42"); match as a substring.
    raw_serial = open(serial, "rb").read().decode("utf-8", "replace")
    if bad or "KQUEUE-DONE=42" not in raw_serial:
        ok = False
        print("A6-KQUEUE FAIL: " + "; ".join(
            "%s(host=%r guest=%r)" % (k, host.get(k), guest.get(k)) for k in bad)
            + ("; KQUEUE-DONE marker missing" if "KQUEUE-DONE=42" not in raw_serial else ""))
    else:
        print("A6-KQUEUE PASS")

    # Item 2: syscalls 538/539.
    tbad = []
    for prefix in ("TASKREAD", "TASKINSPECT"):
        # find the self-probe line (PID is dynamic)
        selfline = next((v for k, v in guest.items()
                         if k.startswith(prefix + "-PID") and "port=valid" in v
                         and "rc=0" in v), None)
        if selfline is None:
            tbad.append("%s self port not valid" % prefix)
    for key, want in EXPECTED.items():
        line = guest.get(key)
        if line is None:
            tbad.append("%s missing" % key)
            continue
        m = re.search(r"rc=(-?\d+)\s+errno=(\d+)", line)
        if not m:
            tbad.append("%s malformed (%r)" % (key, line))
            continue
        rc, errno = int(m.group(1)), int(m.group(2))
        if not ((rc == want) or (rc == -1 and errno == want)):
            tbad.append("%s rc=%d errno=%d want %d" % (key, rc, errno, want))
    if guest.get("TASKPORT-DONE") != "TASKPORT-DONE=42":
        tbad.append("probe did not complete")
    if tbad:
        ok = False
        print("A6-TASKPORT FAIL: " + "; ".join(tbad))
    else:
        print("A6-TASKPORT PASS")

    print("A6-GATE %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
