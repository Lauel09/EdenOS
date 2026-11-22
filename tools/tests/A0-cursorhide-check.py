#!/usr/bin/env python3
"""A0 item 4 helper: prove CGDisplayHideCursor/ShowCursor reach WindowServer.

The probe hides the cursor, warps it, then shows it.  In the HIDDEN dump no
arrow may exist at the old (centre) position; in the SHOWN dump an arrow must
be present near the warp target.  Prints PASS or a specific reason.
"""
import sys

OLD = (640, 400)   # pointer starts at display centre (PPM centre too)
# CGWarpMouseCursorPosition(900,600) in CG coordinates; the QEMU screendump is
# vertically flipped (PPM y = 800 - CG y on the 1280x800 framebuffer).
WARP = (900, 200)


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(b"P6"):
        raise SystemExit("A0-cursorhide-check: %s is not a binary PPM" % path)
    pos, toks = 2, []
    while len(toks) < 3:
        while pos < len(data) and data[pos] in b" \t\r\n":
            pos += 1
        if pos < len(data) and data[pos] == 0x23:
            while pos < len(data) and data[pos] not in b"\r\n":
                pos += 1
            continue
        start = pos
        while pos < len(data) and data[pos] not in b" \t\r\n":
            pos += 1
        toks.append(data[start:pos])
    w, h = int(toks[0]), int(toks[1])
    pix = data[pos + 1:]
    if len(pix) < w * h * 3:
        raise SystemExit("A0-cursorhide-check: %s truncated" % path)
    return w, h, pix


def region_stats(path, center, radius):
    w, h, pix = read_ppm(path)
    cx, cy = center
    black, white = [], []
    for y in range(max(0, cy - radius), min(h, cy + radius + 1)):
        for x in range(max(0, cx - radius), min(w, cx + radius + 1)):
            i = (y * w + x) * 3
            r, g, b = pix[i], pix[i + 1], pix[i + 2]
            if max(r, g, b) <= 12:
                black.append((x, y))
            elif min(r, g, b) >= 200:
                white.append((x, y))
    center_pt = None
    if black and white:
        pts = black + white
        center_pt = (sum(p[0] for p in pts) / len(pts),
                     sum(p[1] for p in pts) / len(pts))
    bset = set(black)
    adjacent = sum(1 for (x, y) in white
                   if any((x + dx, y + dy) in bset
                          for dx in (-2, -1, 0, 1, 2) for dy in (-2, -1, 0, 1, 2)))
    return dict(black=len(black), white=len(white),
                adjacent=adjacent, center=center_pt)


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: A0-cursorhide-check.py HIDDEN.ppm SHOWN.ppm")
    hidden = region_stats(sys.argv[1], OLD, 45)
    shown = region_stats(sys.argv[2], WARP, 45)
    print("A0-cursorhide-check: hidden=%r shown=%r" % (hidden, shown))
    bad = []
    if hidden["black"] > 8 or hidden["white"] > 8:
        bad.append("cursor still drawn after hide: %r" % hidden)
    if shown["black"] < 40 or shown["white"] < 20 or shown["adjacent"] < 15:
        bad.append("no arrow at warp target after show: %r" % shown)
    if shown["center"] is None or (abs(shown["center"][0] - WARP[0]) > 55 or
                                   abs(shown["center"][1] - WARP[1]) > 55):
        bad.append("shown arrow centre %r not at warp %r" %
                   (shown["center"], WARP))
    if bad:
        sys.exit("A0-cursorhide-check: FAIL\n  " + "\n  ".join(bad))
    print("A0-cursorhide-check: PASS (hide removes cursor, warp+show places it "
          "at the requested point)")


if __name__ == "__main__":
    main()
