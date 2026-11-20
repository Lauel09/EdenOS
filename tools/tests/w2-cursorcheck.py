#!/usr/bin/env python3
"""Gate 2 helper: prove the WS cursor moved by the injected QMP delta.

Two screendumps (before / after relative motion) are compared.  With no app
windows and no draw-proof rect, the only non-black pixels on the framebuffer
are the 24x24 arrow cursor.  Its bright-pixel centroid is computed in each
image and the X delta must match the injected motion (40 px), while Y stays
put.  Prints PASS or a specific reason.
"""

import sys


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(b"P6"):
        raise SystemExit("cursorcheck: %s is not a binary PPM" % path)
    # tokens: P6 width height maxval (skip whitespace and comments)
    pos = 2
    toks = []
    while len(toks) < 3:
        while pos < len(data) and data[pos] in b" \t\r\n":
            pos += 1
        if pos < len(data) and data[pos] == 0x23:  # '#'
            while pos < len(data) and data[pos] not in b"\r\n":
                pos += 1
            continue
        start = pos
        while pos < len(data) and data[pos] not in b" \t\r\n":
            pos += 1
        toks.append(data[start:pos])
    w, h, maxval = int(toks[0]), int(toks[1]), int(toks[2])
    pos += 1  # single whitespace after maxval
    pix = data[pos:]
    if len(pix) < w * h * 3:
        raise SystemExit("cursorcheck: %s truncated (%d < %d)" %
                         (path, len(pix), w * h * 3))
    return w, h, pix


def bright_centroid(path):
    w, h, pix = read_ppm(path)
    sx = sy = n = 0
    minx, miny, maxx, maxy = w, h, -1, -1
    for y in range(h):
        row = y * w * 3
        for x in range(w):
            i = row + x * 3
            if pix[i] + pix[i + 1] + pix[i + 2] > 150:
                sx += x
                sy += y
                n += 1
                minx = min(minx, x)
                maxx = max(maxx, x)
                miny = min(miny, y)
                maxy = max(maxy, y)
    if n < 20:
        return None, (w, h, n)
    return (sx / n, sy / n, n, (minx, miny, maxx, maxy)), (w, h, n)


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: w2-cursorcheck.py BEFORE.ppm AFTER.ppm")
    before, binfo = bright_centroid(sys.argv[1])
    after, ainfo = bright_centroid(sys.argv[2])
    if before is None:
        raise SystemExit("cursorcheck: no cursor found in before image (%r)" %
                         (binfo,))
    if after is None:
        raise SystemExit("cursorcheck: no cursor found in after image (%r)" %
                         (ainfo,))
    dx = after[0] - before[0]
    dy = after[1] - before[1]
    if not (30 <= dx <= 50):
        raise SystemExit("cursorcheck: X delta %.1f, expected ~40 "
                         "(before %r after %r)" %
                         (dx, before[3], after[3]))
    if not (-10 <= dy <= 10):
        raise SystemExit("cursorcheck: Y delta %.1f, expected ~0" % dy)
    print("w2-cursorcheck: PASS cursor moved dx=%.1f dy=%.1f px "
          "(before bbox=%r after bbox=%r)" %
          (dx, dy, before[3], after[3]))


if __name__ == "__main__":
    main()
