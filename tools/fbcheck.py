#!/usr/bin/env python3
"""Check a QEMU screendump (PPM) to prove the guest really drew pixels.

  tools/fbcheck.py FILE.ppm                       # summary only
  tools/fbcheck.py FILE.ppm --min-nonblack 0.05   # at least 5% non-black
  tools/fbcheck.py FILE.ppm --expect 64,608,128,128=ff0000 \
                            --expect 0,0,50,50=0000ff:0.99

Report: size, share of non-black pixels, the dominant colours.  Each
--expect X,Y,W,H=RRGGBB[:SHARE][~TOL] asserts that at least SHARE (default
0.95) of the pixels in the rectangle (top-left origin, pixels) are within TOL
(default 8, per channel) of the colour.  Exit status: 0 all assertions hold,
1 an assertion failed, 2 bad input.  Produce dumps with
tools/xnu-boot.sh --screendump FILE[@MARKER].
"""
import argparse
import re
import sys
from collections import Counter


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    pos = 0
    toks = []
    while len(toks) < 4:
        while pos < len(data) and data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            while pos < len(data) and data[pos:pos + 1] != b"\n":
                pos += 1
            continue
        start = pos
        while pos < len(data) and not data[pos:pos + 1].isspace():
            pos += 1
        toks.append(data[start:pos])
    pos += 1  # single whitespace after maxval
    if toks[0] != b"P6":
        raise ValueError("not a binary PPM (P6): %r" % toks[0])
    w, h, maxv = int(toks[1]), int(toks[2]), int(toks[3])
    if maxv != 255:
        raise ValueError("unsupported maxval %d" % maxv)
    px = data[pos:pos + w * h * 3]
    if len(px) != w * h * 3:
        raise ValueError("truncated PPM: %d of %d pixel bytes" % (len(px), w * h * 3))
    return w, h, px


def colour_counts(px, w, h, rect=None):
    x0, y0, rw, rh = rect if rect else (0, 0, w, h)
    cnt = Counter()
    for y in range(y0, y0 + rh):
        row = px[(y * w + x0) * 3:(y * w + x0 + rw) * 3]
        cnt.update(zip(row[0::3], row[1::3], row[2::3]))
    return cnt


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("ppm")
    ap.add_argument("--top", type=int, default=6, help="dominant colours to list")
    ap.add_argument("--min-nonblack", type=float, metavar="SHARE",
                    help="fail unless this share (0-1) of pixels is non-black")
    ap.add_argument("--expect", action="append", default=[], metavar="X,Y,W,H=RRGGBB[:SHARE][~TOL]")
    args = ap.parse_args()

    try:
        w, h, px = read_ppm(args.ppm)
    except (OSError, ValueError) as e:
        print("fbcheck: %s: %s" % (args.ppm, e), file=sys.stderr)
        return 2
    total = w * h
    cnt = colour_counts(px, w, h)
    black = cnt.get((0, 0, 0), 0)
    nonblack = (total - black) / total if total else 0.0
    print("fbcheck: %s %dx%d non-black %.2f%% (%d of %d pixels)" %
          (args.ppm, w, h, nonblack * 100, total - black, total))
    for (r, g, b), n in cnt.most_common(args.top):
        print("  dominant #%02x%02x%02x  %6.2f%%" % (r, g, b, n * 100.0 / total))

    rc = 0
    if args.min_nonblack is not None:
        ok = nonblack >= args.min_nonblack
        print("%s non-black %.4f >= %.4f" % ("PASS" if ok else "FAIL", nonblack, args.min_nonblack))
        rc |= 0 if ok else 1
    for spec in args.expect:
        m = re.fullmatch(r"(\d+),(\d+),(\d+),(\d+)=([0-9a-fA-F]{6})(?::([0-9.]+))?(?:~(\d+))?", spec)
        if not m:
            print("fbcheck: bad --expect %r" % spec, file=sys.stderr)
            return 2
        x, y, rw, rh = map(int, m.groups()[:4])
        want = tuple(int(m.group(5)[i:i + 2], 16) for i in (0, 2, 4))
        share = float(m.group(6) or 0.95)
        tol = int(m.group(7) or 8)
        if rw <= 0 or rh <= 0 or x + rw > w or y + rh > h:
            print("fbcheck: rect %r outside %dx%d" % (spec, w, h), file=sys.stderr)
            return 2
        rcnt = colour_counts(px, w, h, (x, y, rw, rh))
        hit = sum(n for c, n in rcnt.items() if all(abs(c[i] - want[i]) <= tol for i in range(3)))
        got = hit / float(rw * rh)
        ok = got >= share
        top = rcnt.most_common(1)[0][0]
        print("%s rect (%d,%d %dx%d) want #%s: %.2f%% match (need %.0f%%, tol %d); dominant #%02x%02x%02x" %
              ("PASS" if ok else "FAIL", x, y, rw, rh, m.group(5).lower(), got * 100, share * 100, tol, *top))
        rc |= 0 if ok else 1
    return rc


if __name__ == "__main__":
    sys.exit(main())
