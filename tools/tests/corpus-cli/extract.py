#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import base64
import re
import sys


def main():
    if len(sys.argv) != 3:
        print("usage: extract.py <serial.log> <guest.txt>", file=sys.stderr)
        return 2
    src, dst = sys.argv[1], sys.argv[2]
    lines = open(src, errors="replace").read().split("\n")
    payload = []
    cur = None
    for raw in lines:
        line = raw.rstrip("\r")
        if line == "CORPUS-B64-BEGIN":
            cur = []
            continue
        if line == "CORPUS-B64-END":
            if cur is not None:
                payload = cur
            cur = None
            continue
        if cur is not None:
            s = line.strip()
            if re.fullmatch(r"[A-Za-z0-9+/]+={0,2}", s):
                cur.append(s)
    data = "".join(payload)
    data = data[:len(data) - len(data) % 4]
    if not data:
        print("EXTRACT-MISSING: no CORPUS-B64 block in %s" % src, file=sys.stderr)
        return 1
    text = base64.b64decode(data, validate=False).decode("utf-8", errors="replace")
    open(dst, "w").write(text)
    print("EXTRACT cases=%d bytes=%d -> %s" % (text.count("CASE-BEGIN"), len(text), dst))
    return 0


if __name__ == "__main__":
    sys.exit(main())
