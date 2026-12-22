#!/usr/bin/env python3
"""C1 item 2 checker: the WS arrow is visible over an app window, and moving
it off the window leaves no cursor pixels behind at the old position.

Usage: C1-cursorwincheck.py P-OUTSIDE P-INWINDOW P-OUTSIDE2

The window and menu bar contain black text and white controls, so a plain
colour search finds far more than the arrow.  Instead, the three screendumps
have identical static window content and differ only where the arrow was, so
the arrow in each frame is isolated by differencing consecutive frames and
keeping only black/white pixels that changed.

Prints PASS or a specific reason.  The A1-Demo window rect (from
A1-check-demo.py) is 300,230 - 740,650 in screendump coordinates.
"""
import sys

WINDOW = (300, 230, 740, 650)   # x0, y0, x1, y1
BG = (0x1A, 0x29, 0x42)         # ravyn desktop fill


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(b"P6"):
        raise SystemExit("C1-cursorwincheck: %s is not a binary PPM" % path)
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
        raise SystemExit("C1-cursorwincheck: %s truncated" % path)
    return w, h, pix


def is_dark(pix, i):
    return max(pix[i], pix[i + 1], pix[i + 2]) <= 12


def is_light(pix, i):
    return min(pix[i], pix[i + 1], pix[i + 2]) >= 200


def arrow_mask(frame, other, w, h):
    """Pixels where `frame` holds an arrow (dark/light) and `other` does not."""
    pts = []
    for y in range(h):
        row = y * w * 3
        for x in range(w):
            i = row + x * 3
            if frame[i:i + 3] == other[i:i + 3]:
                continue
            if is_dark(frame, i) or is_light(frame, i):
                pts.append((x, y))
    if not pts:
        return None
    # The old arrow position leaves a light-only patch when the window
    # background is repainted; the arrow itself has a DARK core plus a light
    # outline.  Keep the x-cluster with the most dark pixels that also has a
    # light outline.
    buckets = {}
    for x, y in pts:
        buckets.setdefault(x // 40, []).append((x, y))
    candidates = []
    for cluster in buckets.values():
        dark = sum(1 for x, y in cluster if is_dark(frame, (y * w + x) * 3))
        light = len(cluster) - dark
        if dark >= 40 and light >= 15:
            candidates.append((dark, cluster))
    if not candidates:
        return None
    arrow_pts = max(candidates, key=lambda c: c[0])[1]
    xs = [p[0] for p in arrow_pts]
    ys = [p[1] for p in arrow_pts]
    return dict(n=len(arrow_pts), box=(min(xs), min(ys), max(xs), max(ys)),
                center=((min(xs) + max(xs)) / 2.0, (min(ys) + max(ys)) / 2.0),
                pts=set(arrow_pts))


def main():
    args = sys.argv[1:]
    if len(args) != 3:
        raise SystemExit("usage: C1-cursorwincheck.py P-OUT P-IN P-OUT2")
    (w, h, p1), (w2, h2, p2), (w3, h3, p3) = (read_ppm(p) for p in args)
    if not (w, h) == (w2, h2) == (w3, h3):
        raise SystemExit("C1-cursorwincheck: screendump sizes differ")

    # The static window content is identical in all three frames, so the
    # arrow in each frame is the changed black/white mask against another
    # frame.  Use the neighbouring frame that shows it (p1 may equal p2 if a
    # QMP move landed late, so prefer the p2/p3 difference for the middle).
    a2 = arrow_mask(p2, p3, w, h) or arrow_mask(p2, p1, w, h)
    info = {
        "out1": arrow_mask(p1, p3, w, h) or arrow_mask(p1, p2, w, h),
        "in": a2,
        "out2": arrow_mask(p3, p2, w, h),
    }

    bad = []
    for name in ("out1", "in", "out2"):
        m = info[name]
        if not m or m["n"] < 60:
            bad.append("%s: arrow not isolated (%s px)" %
                       (name, m["n"] if m else 0))
            continue
        x0, y0, x1, y1 = m["box"]
        bw, bh = x1 - x0 + 1, y1 - y0 + 1
        print("C1-cursorwincheck: %s arrow centre (%.1f,%.1f) box %dx%d %dpx" %
              (name, m["center"][0], m["center"][1], bw, bh, m["n"]))
        if not (10 <= bw <= 30 and 14 <= bh <= 34):
            bad.append("%s: arrow box %dx%d unexpected" % (name, bw, bh))
    if bad:
        raise SystemExit("C1-cursorwincheck: FAIL\n  " + "\n  ".join(bad))

    def inside(center):
        x, y = center
        return WINDOW[0] <= x <= WINDOW[2] and WINDOW[1] <= y <= WINDOW[3]

    if not inside(info["in"]["center"]):
        bad.append("in-window arrow centre %r is outside the demo window" %
                   (info["in"]["center"],))
    if inside(info["out1"]["center"]) or inside(info["out2"]["center"]):
        bad.append("an outside arrow is still inside the window")

    # The middle arrow must sit on window pixels, not the desktop background.
    cx, cy = info["in"]["center"]
    tot = hit = 0
    for yy in range(max(0, int(cy) - 60), min(h, int(cy) + 61)):
        for xx in range(max(0, int(cx) - 60), min(w, int(cx) + 61)):
            d2 = (xx - cx) ** 2 + (yy - cy) ** 2
            if not (26 ** 2 <= d2 <= 60 ** 2):
                continue
            tot += 1
            i = (yy * w + xx) * 3
            if all(abs(p2[i + k] - BG[k]) <= 14 for k in range(3)):
                hit += 1
    frac = hit / tot if tot else 0.0
    print("C1-cursorwincheck: in-window desktop-BG ring fraction %.3f" % frac)
    if frac > 0.25:
        bad.append("arrow is not over window pixels (desktop BG %.3f)" % frac)

    # No trail: where the arrow was in the middle dump must be clean in the last.
    cx, cy = int(cx), int(cy)
    leftover = 0
    for yy in range(max(0, cy - 24), min(h3, cy + 25)):
        for xx in range(max(0, cx - 24), min(w3, cx + 25)):
            i = (yy * w3 + xx) * 3
            # Only a dark arrow core counts: the window background itself is
            # light, so counting white pixels would falsely flag a clean frame.
            if is_dark(p3, i):
                leftover += 1
    print("C1-cursorwincheck: pixels at old position after move: %d" % leftover)
    if leftover > 8:
        bad.append("cursor trail at old in-window position: %d px" % leftover)

    if bad:
        raise SystemExit("C1-cursorwincheck: FAIL\n  " + "\n  ".join(bad))
    print("C1-cursorwincheck: PASS (arrow over window, crossed edge, no trail)")


if __name__ == "__main__":
    main()
