#!/usr/bin/env python3
"""A1 demo pixel checker: prove the window, menu bar and controls rendered in
both an early and a 60-second-later screendump.

Usage: A1-check-demo.py EARLY.ppm LATE.ppm
"""
import sys

REGIONS = {
    # top-left-origin pixel bands inside the window content
    "push":     (322, 262, 448, 288),
    "checkbox": (322, 313, 470, 333),
    "radio":    (322, 348, 470, 368),
    "label":    (322, 385, 450, 403),
    "edit":     (462, 385, 638, 403),
    "slider":   (322, 438, 620, 458),
    "progress": (322, 485, 620, 503),
}
WINDOW = (300, 230, 740, 650)


def read(path):
    data = open(path, "rb").read()
    i = 0
    parts = []
    while len(parts) < 4:
        while data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while data[i:i + 1] not in (b"\n", b""):
                i += 1
            continue
        j = i
        while not data[j:j + 1].isspace():
            j += 1
        parts.append(data[i:j])
        i = j
    w, h = int(parts[1]), int(parts[2])
    return w, h, data[i + 1:]


def check(path, want_controls=True):
    w, h, px = read(path)

    def get(x, y):
        o = (y * w + x) * 3
        return px[o], px[o + 1], px[o + 2]

    # Menu bar: top 24 rows are a light-gray band with dark text runs.
    light = dark = 0
    text_cols = set()
    for y in range(0, 24):
        for x in range(w):
            r, g, b = get(x, y)
            if min(r, g, b) > 180:
                light += 1
            if max(r, g, b) < 110:
                dark += 1
                text_cols.add(x)
    bar_frac = light / (24 * w)
    # group text columns into runs (merge antialias gaps <= 3)
    cs = sorted(text_cols)
    grp = []
    for c in cs:
        if not grp or c - grp[-1][1] > 3:
            grp.append([c, c])
        else:
            grp[-1][1] = c
    runs = len(grp)
    print(f"A1-demo: {path}: menu-bar light={bar_frac:.3f} dark_px={dark} runs={runs}")
    if bar_frac < 0.70:
        raise SystemExit(f"A1-demo: menu bar background not drawn ({bar_frac:.3f})")
    if dark < 120 or runs < 4:
        raise SystemExit(f"A1-demo: menu-bar text missing (dark={dark} runs={runs})")

    # Window content: mostly non-black and non-uniform (controls + title).
    wx0, wy0, wx1, wy1 = WINDOW
    nb = nuniform = 0
    n = 0
    colors = set()
    for y in range(wy0, wy1, 2):
        for x in range(wx0, wx1, 2):
            r, g, b = get(x, y)
            n += 1
            if max(r, g, b) > 16:
                nb += 1
            colors.add((r // 16, g // 16, b // 16))
    print(f"A1-demo: {path}: window nonblack={nb / n:.3f} distinct={len(colors)}")
    if nb / n < 0.5 or len(colors) < 8:
        raise SystemExit(f"A1-demo: window content missing at {path}")

    rendered = []
    for name, (x0, y0, x1, y1) in REGIONS.items():
        nonwhite = darkc = 0
        nn = 0
        for y in range(y0, y1):
            for x in range(x0, x1):
                r, g, b = get(x, y)
                nn += 1
                if min(r, g, b) < 200:
                    nonwhite += 1
                if max(r, g, b) < 120:
                    darkc += 1
        frac = nonwhite / nn
        ok = frac >= 0.02 or darkc >= 20
        print(f"A1-demo: {path}: {name:8s} nonwhite={frac:.3f} dark={darkc} "
              f"{'OK' if ok else 'BLANK'}")
        if ok:
            rendered.append(name)
        elif want_controls:
            raise SystemExit(f"A1-demo: control {name} region blank at {path}")
    return rendered


if __name__ == "__main__":
    early = check(sys.argv[1])
    print("A1-demo: controls rendered (early): " + ", ".join(early))
    late = check(sys.argv[2])
    print("A1-demo: controls rendered (60 s): " + ", ".join(late))
    print("A1-demo: PASS")
