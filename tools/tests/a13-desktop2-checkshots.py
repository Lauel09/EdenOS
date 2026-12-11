#!/usr/bin/env python3
# a13-desktop2-checkshots: pixel assertions for the AppKit desktop gate.
#
# The app draws (AppKit/WindowServer): desktop window background
# RGB(25,41,66), a centred NSButton, and the WS menu bar RGB(242,242,242).
# A click toggles the window background to RGB(204,115,26).  Terminal.app
# opens a dark pty window; typed "echo hi" changes glyph pixels.
# All regions are fractions of the framebuffer, so the checks are
# resolution-independent.  Colours come from RavynDesktopApp.m drawRect.
#
# Usage: a13-desktop2-checkshots.py OUT_DIR
import os
import sys

out = sys.argv[1] if len(sys.argv) > 1 else "."
fails = 0


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    tokens = []
    i = 0
    while len(tokens) < 4:
        while i < len(data) and data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while i < len(data) and data[i:i + 1] != b"\n":
                i += 1
            continue
        j = i
        while j < len(data) and not data[j:j + 1].isspace():
            j += 1
        tokens.append(data[i:j])
        i = j
    i += 1
    if tokens[0] != b"P6" or int(tokens[3]) > 255:
        raise ValueError("not a P6/<=255 PPM: %r" % (tokens,))
    w, h = int(tokens[1]), int(tokens[2])
    px = data[i:i + w * h * 3]
    if len(px) < w * h * 3:
        raise ValueError("short PPM body")
    return w, h, px


def region(w, h, fx, fy, fw, fh):
    x0 = max(0, int(fx * w)); x1 = min(w, int((fx + fw) * w))
    y0 = max(0, int(fy * h)); y1 = min(h, int((fy + fh) * h))
    return x0, x1, y0, y1


def share_light(w, h, px, fx, fy, fw, fh, level=200):
    x0, x1, y0, y1 = region(w, h, fx, fy, fw, fh)
    hit = tot = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            o = row + x * 3
            tot += 1
            if px[o] >= level and px[o + 1] >= level and px[o + 2] >= level:
                hit += 1
    return hit / tot if tot else 0.0


def share_dark(w, h, px, fx, fy, fw, fh, level=40):
    x0, x1, y0, y1 = region(w, h, fx, fy, fw, fh)
    hit = tot = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            o = row + x * 3
            tot += 1
            if px[o] <= level and px[o + 1] <= level and px[o + 2] <= level:
                hit += 1
    return hit / tot if tot else 0.0


def diff_fraction(w, h, a, b, fx, fy, fw, fh, tol=24):
    x0, x1, y0, y1 = region(w, h, fx, fy, fw, fh)
    changed = tot = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            o = row + x * 3
            tot += 1
            if (abs(a[o] - b[o]) > tol or abs(a[o + 1] - b[o + 1]) > tol
                    or abs(a[o + 2] - b[o + 2]) > tol):
                changed += 1
    return (changed / tot if tot else 0.0), changed


def check(shot, name, ok, detail):
    global fails
    if not ok:
        fails += 1
    print("A13-D2-SHOT %s:%s %s %s"
          % (shot, name, "PASS" if ok else "FAIL", detail), flush=True)


shots = {}
for n in (1, 2, 3, 4):
    p = os.path.join(out, "shot%d.ppm" % n)
    if not os.path.exists(p):
        print("A13-D2-SHOT shot%d:MISSING FAIL no %s" % (n, p), flush=True)
        fails += 1
        continue
    try:
        shots[n] = read_ppm(p)
    except Exception as e:
        print("A13-D2-SHOT shot%d:PARSE FAIL %r" % (n, e), flush=True)
        fails += 1

if 1 in shots:
    w, h, px = shots[1]
    s = share_light(w, h, px, 0.30, 0.004, 0.40, 0.012)
    check("shot1", "menu-bar", s >= 0.80, "light=%.4f want>=0.80" % s)

if 2 in shots:
    w, h, a = shots[1]
    _, _, b = shots[2]
    f, n = diff_fraction(w, h, a, b, 0.30, 0.30, 0.40, 0.40)
    check("shot2", "button-feedback", f >= 0.20,
          "changed=%.4f (%d px) want>=0.20" % (f, n))

if 3 in shots:
    w, h, a = shots[2]
    _, _, b = shots[3]
    d = share_dark(w, h, b, 0.05, 0.05, 0.90, 0.90)
    f, n = diff_fraction(w, h, a, b, 0.02, 0.02, 0.96, 0.96)
    check("shot3", "terminal-window", d >= 0.10 or f >= 0.05,
          "dark=%.4f changed=%.4f (%d px)" % (d, f, n))

if 4 in shots:
    w, h, a = shots[3]
    _, _, b = shots[4]
    f, n = diff_fraction(w, h, a, b, 0.02, 0.02, 0.96, 0.96, tol=16)
    check("shot4", "typed-echo", n >= 150 and f >= 0.0005,
          "changed=%d px (%.5f) want >=150 px" % (n, f))

print("A13-D2-SHOT SUMMARY %s (%d failures)"
      % ("PASS" if fails == 0 else "FAIL", fails), flush=True)
sys.exit(0 if fails == 0 else 1)
