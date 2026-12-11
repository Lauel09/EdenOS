#!/usr/bin/env python3
# a14-checkshots: PPM pixel assertions for the A14 WindowServer draw gate.
#
# WindowServer with RV_DRAW_PROOF=1 fills the desktop with its default
# background (O2 fill 0.10/0.16/0.26, Apple-style opaque dark blue) and
# paints one 200x100 magenta rect at (100,100) in context space, then
# presents the whole frame to /dev/fb (BSDFramebuffer -draw memcpy).
# The QMP screendump is what QEMU actually scans out, i.e. the visible
# screen, so this separates "WS wrote fb memory" (guest probes) from
# "the drawn desktop is on screen" (this check).
#
# Expectations:
#   * non-black share of the whole shot >= 0.90 (desktop fill everywhere)
#   * the dominant colour is the desktop background in either byte order
#     (0x1A2942 for BGRX scanout, 0x42291A if EDK2 reports RGBX) -- the
#     arm64 GOP format is discovered, never assumed; we print which.
#   * >= 15000 pixels of magenta (the proof rect is 200x100 = 20000)
#
# Usage: a14-checkshots.py OUT_DIR [MODE]
#   MODE=wswin additionally asserts shot3.ppm (taken after the AppKit client
#   created its window) contains a large solid-green client area.
import os
import sys
from collections import Counter

out = sys.argv[1] if len(sys.argv) > 1 else "."
qmode = sys.argv[2] if len(sys.argv) > 2 else "wsdraw"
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
        raise ValueError("short PPM body (%d < %d)" % (len(px), w * h * 3))
    return w, h, px


def check(shot, name, ok, detail):
    global fails
    if not ok:
        fails += 1
    print("A14-SHOT %s:%s %s %s" %
          (shot, name, "PASS" if ok else "FAIL", detail), flush=True)


BG_BGRX = (0x1A, 0x29, 0x42)   # bytes seen by an RGB scanout: R=26 G=41 B=66
BG_RGBX = (0x42, 0x29, 0x1A)   # swapped if the panel reports RGBX
MAGENTA = (0xFF, 0x00, 0xFF)
# a14wsclient fills its content view with NSColor (0.0, 0.75, 0.10) ->
# sRGB (0, 191, 26); the composited window is that solid green area.
CLIENT_GREEN = (0x00, 0xBF, 0x1A)


def share_close(px, w, h, rgb, tol):
    hit = tot = 0
    for y in range(0, h, 2):
        row = y * w * 3
        for x in range(0, w, 2):
            o = row + x * 3
            tot += 1
            if (abs(px[o] - rgb[0]) <= tol and
                    abs(px[o + 1] - rgb[1]) <= tol and
                    abs(px[o + 2] - rgb[2]) <= tol):
                hit += 1
    return hit / tot if tot else 0.0


def count_close(px, w, h, rgb, tol):
    hit = 0
    for y in range(0, h, 2):
        row = y * w * 3
        for x in range(0, w, 2):
            o = row + x * 3
            if (abs(px[o] - rgb[0]) <= tol and
                    abs(px[o + 1] - rgb[1]) <= tol and
                    abs(px[o + 2] - rgb[2]) <= tol):
                hit += 1
    return hit * 4  # sampled every other pixel in both axes


for name in ("shot1.ppm", "shot2.ppm"):
    path = os.path.join(out, name)
    if not os.path.exists(path):
        check(name, "MISSING", False, "no %s" % path)
        continue
    try:
        w, h, px = read_ppm(path)
    except Exception as e:
        check(name, "PARSE", False, repr(e))
        continue

    nonblack = 1.0 - share_close(px, w, h, (0, 0, 0), 8)
    check(name, "nonblack", nonblack >= 0.90,
          "got=%.4f want>=0.90" % nonblack)

    bg_a = share_close(px, w, h, BG_BGRX, 12)
    bg_b = share_close(px, w, h, BG_RGBX, 12)
    bg, order = (bg_a, "BGRX/1a2942") if bg_a >= bg_b else (bg_b, "RGBX/42291a")
    check(name, "desktop-bg", bg >= 0.50,
          "got=%.4f want>=0.50 order=%s" % (bg, order))

    mag = count_close(px, w, h, MAGENTA, 12)
    check(name, "magenta-rect", mag >= 15000,
          "got=%d want>=15000 px" % mag)

    # Dominant colour, as evidence for the byte-order report above.
    cnt = Counter()
    for y in range(0, h, 4):
        row = y * w * 3
        for x in range(0, w, 4):
            o = row + x * 3
            cnt[(px[o], px[o + 1], px[o + 2])] += 1
    top = cnt.most_common(3)
    print("A14-SHOT %s:INFO size=%dx%d dominant=%s" %
          (name, w, h, ", ".join("#%02x%02x%02x(x%d)" % (c[0], c[1], c[2], n)
                                 for c, n in top)), flush=True)

if qmode == "compat":
    # A18: the host-SDK Cocoa client (320x220 content view filled with
    # NSColor 0.05/0.75/0.15 -> ~0x0cbf26) must be visible on the scanout.
    path = os.path.join(out, "shot3.ppm")
    if not os.path.exists(path):
        check("shot3.ppm", "MISSING", False, "no %s" % path)
    else:
        try:
            w, h, px = read_ppm(path)
            green = count_close(px, w, h, (0x0C, 0xBF, 0x26), 16)
            check("shot3.ppm", "cocoa-green", green >= 20000,
                  "got=%d want>=20000 px rgb=0cbf26" % green)
            cnt = Counter()
            for y in range(0, h, 4):
                row = y * w * 3
                for x in range(0, w, 4):
                    o = row + x * 3
                    cnt[(px[o], px[o + 1], px[o + 2])] += 1
            top = cnt.most_common(3)
            print("A14-SHOT shot3.ppm:INFO size=%dx%d dominant=%s" %
                  (w, h, ", ".join("#%02x%02x%02x(x%d)" % (c[0], c[1], c[2], n)
                                   for c, n in top)), flush=True)
        except Exception as e:
            check("shot3.ppm", "PARSE", False, repr(e))

if qmode == "wswin":
    # Milestone 2: the client window must be visible on the real scanout.
    # The content view is 360x240 = 86400 px; decorations trim a little.
    path = os.path.join(out, "shot3.ppm")
    if not os.path.exists(path):
        check("shot3.ppm", "MISSING", False, "no %s" % path)
    else:
        try:
            w, h, px = read_ppm(path)
            green = count_close(px, w, h, CLIENT_GREEN, 14)
            check("shot3.ppm", "client-green", green >= 20000,
                  "got=%d want>=20000 px rgb=00bf1a" % green)
            cnt = Counter()
            for y in range(0, h, 4):
                row = y * w * 3
                for x in range(0, w, 4):
                    o = row + x * 3
                    cnt[(px[o], px[o + 1], px[o + 2])] += 1
            top = cnt.most_common(3)
            print("A14-SHOT shot3.ppm:INFO size=%dx%d dominant=%s" %
                  (w, h, ", ".join("#%02x%02x%02x(x%d)" % (c[0], c[1], c[2], n)
                                   for c, n in top)), flush=True)
        except Exception as e:
            check("shot3.ppm", "PARSE", False, repr(e))

print("A14-SHOT SUMMARY %s (%d failures)" %
      ("PASS" if fails == 0 else "FAIL", fails))
sys.exit(0 if fails == 0 else 1)
