#!/usr/bin/env python3
"""A0 gate helper: prove the WS arrow cursor is visible, has a black core
surrounded by a 1px white outline, sits on the ravyn default background, and
follows QMP pointer motion to two new positions.

Prints PASS or a specific reason.  --calibrate just reports the measured
boxes/deltas so the first boot can pin the guest's y orientation.
"""

import sys

BG = (0x1A, 0x29, 0x42)  # ravyn desktop fill: O2 (0.10, 0.16, 0.26)


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(b"P6"):
        raise SystemExit("A0-cursorcheck: %s is not a binary PPM" % path)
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
    w, h, maxval = int(toks[0]), int(toks[1]), int(toks[2])
    pos += 1
    pix = data[pos:]
    if len(pix) < w * h * 3:
        raise SystemExit("A0-cursorcheck: %s truncated" % path)
    return w, h, pix


def analyze(path):
    w, h, pix = read_ppm(path)
    black, white = [], []
    for y in range(h):
        row = y * w * 3
        for x in range(w):
            i = row + x * 3
            r, g, b = pix[i], pix[i + 1], pix[i + 2]
            if max(r, g, b) <= 12:
                black.append((x, y))
            elif min(r, g, b) >= 200:
                white.append((x, y))
    bg_bad = []
    for x, y in ((6, 6), (w - 7, 6), (6, h - 7), (w - 7, h - 7)):
        i = y * w * 3 + x * 3
        got = (pix[i], pix[i + 1], pix[i + 2])
        if any(abs(got[k] - BG[k]) > 14 for k in range(3)):
            bg_bad.append(((x, y), got))
    pts = black + white
    if not pts:
        return dict(size=(w, h), black=0, white=0, bg_bad=bg_bad)
    x0 = min(p[0] for p in pts)
    y0 = min(p[1] for p in pts)
    x1 = max(p[0] for p in pts)
    y1 = max(p[1] for p in pts)
    # white pixels actually touching the dark core (the outline, not noise)
    bset = set(black)
    adjacent = 0
    for (x, y) in white:
        if any((x + dx, y + dy) in bset
               for dx in (-2, -1, 0, 1, 2) for dy in (-2, -1, 0, 1, 2)):
            adjacent += 1
    return dict(size=(w, h), black=len(black), white=len(white),
                adjacent=adjacent, box=(x0, y0, x1, y1), bg_bad=bg_bad)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    calibrate = "--calibrate" in sys.argv
    if len(args) != 3:
        raise SystemExit("usage: A0-cursorcheck.py [--calibrate] P1 P2 P3")
    a, b, c = (analyze(p) for p in args)

    def tip(info):
        return ((info["box"][0] + info["box"][2]) / 2.0,
                (info["box"][1] + info["box"][3]) / 2.0)

    print("A0-cursorcheck: p1=%r p2=%r p3=%r" % (a, b, c))
    if a.get("box") and b.get("box") and c.get("box"):
        print("A0-cursorcheck: centers %r -> %r -> %r; deltas (%.1f,%.1f) (%.1f,%.1f)" %
              (tip(a), tip(b), tip(c),
               tip(b)[0] - tip(a)[0], tip(b)[1] - tip(a)[1],
               tip(c)[0] - tip(b)[0], tip(c)[1] - tip(b)[1]))
    if calibrate:
        return

    bad = []
    for name, info in (("p1", a), ("p2", b), ("p3", c)):
        if info["bg_bad"]:
            bad.append("%s background corners: %r" % (name, info["bg_bad"]))
        if info["black"] < 60:
            bad.append("%s black core only %d px" % (name, info["black"]))
        if info["white"] < 25:
            bad.append("%s white outline only %d px" % (name, info["white"]))
        if info.get("adjacent", 0) < 20:
            bad.append("%s white outline not adjacent to core (%d)" %
                       (name, info.get("adjacent", 0)))
        if "box" in info:
            x0, y0, x1, y1 = info["box"]
            bw, bh = x1 - x0 + 1, y1 - y0 + 1
            if not (12 <= bw <= 26 and 18 <= bh <= 30):
                bad.append("%s arrow box %dx%d unexpected" % (name, bw, bh))

    if not all("box" in i for i in (a, b, c)):
        bad.append("no arrow found in one or more screendumps")
    else:
        # Move 1 starts from the display centre (640,400 on the 1280x800 fb).
        p1 = tip(a)
        if abs(p1[0] - 880) > 45 or abs(p1[1] - 400) > 45:
            bad.append("move1 arrow centre %r, want ~(880,400)" % (p1,))
        dx12 = tip(b)[0] - p1[0]
        dy12 = tip(b)[1] - p1[1]
        dx23 = tip(c)[0] - tip(b)[0]
        dy23 = tip(c)[1] - tip(b)[1]
        if not -195 <= dx12 <= -125 or abs(dy12 - 180) > 30:
            bad.append("move2 delta (%.1f,%.1f), want ~(-160,+180)" % (dx12, dy12))
        if not 85 <= dx23 <= 155 or abs(dy23 + 90) > 30:
            bad.append("move3 delta (%.1f,%.1f), want ~(+120,-90)" % (dx23, dy23))

        # Item 3: the frame is fully recomposited each pass, so the old
        # cursor position must be clean (no trail) after the next move.
        w, h, pix = read_ppm(args[2])
        px, py = int(tip(b)[0]), int(tip(b)[1])
        leftover = 0
        for y in range(max(0, py - 24), min(h, py + 25)):
            for x in range(max(0, px - 24), min(w, px + 25)):
                i = (y * w + x) * 3
                r, g, blue = pix[i], pix[i + 1], pix[i + 2]
                if max(r, g, blue) <= 12 or min(r, g, blue) >= 200:
                    leftover += 1
        if leftover > 8:
            bad.append("cursor trail at old position: %d px" % leftover)

    if bad:
        sys.exit("A0-cursorcheck: FAIL\n  " + "\n  ".join(bad))
    print("A0-cursorcheck: PASS (visible arrow, 1px white outline, default "
          "background, three QMP moves, no trail)")


if __name__ == "__main__":
    main()
