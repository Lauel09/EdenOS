#!/usr/bin/env python3
# a13-checkshots: PPM pixel assertions for the A13 desktop gate shots.
#
# Mirrors tools/fbcheck.py semantics (share of pixels within tolerance
# of the expected colour) but takes fractional regions, so expectations
# are resolution-independent. Expected geometry mirrors the layout in
# SysApps/RavynDesktop/ravyndesk.c (button_rect, term_rect, menu bar):
#   button centre (0.50, 0.55), size 0.18W x 0.09H
#   Terminal menu hitbox x 0.10..0.21W, y < 0.035H
#   terminal window x 0.15..0.85W, y 0.15..0.85H, titlebar 32px at top
# Colours are the ravyndesk COL_* constants (RGB; PPM is RGB order).
#
# Usage: a13-checkshots.py OUT_DIR  (shot1..shot4.ppm in OUT_DIR)
# Exit 0 iff every check passes; prints one A13-SHOT line per check.
import os
import sys

out = sys.argv[1] if len(sys.argv) > 1 else "."
fails = 0


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    # Parse P6 header: 4 whitespace-separated tokens, '#' comments ok.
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
    i += 1  # single whitespace after maxval
    if tokens[0] != b"P6" or int(tokens[3]) > 255:
        raise ValueError("not a P6/<=255 PPM: %r" % (tokens,))
    w, h = int(tokens[1]), int(tokens[2])
    px = data[i:i + w * h * 3]
    if len(px) < w * h * 3:
        raise ValueError("short PPM body (%d < %d)" % (len(px), w * h * 3))
    return w, h, px


def share_close(w, h, px, rgb, fx, fy, fw, fh, tol=16):
    """Share of pixels inside fractional box (fx,fy,fw,fh) within tol."""
    x0 = max(0, int(fx * w)); x1 = min(w, int((fx + fw) * w))
    y0 = max(0, int(fy * h)); y1 = min(h, int((fy + fh) * h))
    if x1 <= x0 or y1 <= y0:
        return 0.0
    r, g, b = rgb
    hit = tot = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            o = row + x * 3
            tot += 1
            if (abs(px[o] - r) <= tol and abs(px[o + 1] - g) <= tol
                    and abs(px[o + 2] - b) <= tol):
                hit += 1
    return hit / tot if tot else 0.0


def white_share(w, h, px, fx, fy, fw, fh, level=180):
    x0 = max(0, int(fx * w)); x1 = min(w, int((fx + fw) * w))
    y0 = max(0, int(fy * h)); y1 = min(h, int((fy + fh) * h))
    hit = tot = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            o = row + x * 3
            tot += 1
            if px[o] >= level and px[o + 1] >= level and px[o + 2] >= level:
                hit += 1
    return hit / tot if tot else 0.0


def check(shot, name, got, want, detail=""):
    global fails
    ok = got >= want
    if not ok:
        fails += 1
    print("A13-SHOT %s:%s %s got=%.4f want>=%.4f %s"
          % (shot, name, "PASS" if ok else "FAIL", got, want, detail),
          flush=True)


COL_BG = (26, 41, 66)
COL_MENU = (192, 192, 192)
COL_BTN = (176, 48, 48)
COL_BTN_CLICKED = (46, 139, 46)
COL_TERM_BG = (16, 16, 16)
COL_TERM_TITLE = (120, 120, 120)

DRAW_ONLY = os.environ.get("A13_DRAW_ONLY") == "1"
shots = {}
for n in ((1,) if DRAW_ONLY else (1, 2, 3, 4)):
    p = os.path.join(out, "shot%d.ppm" % n)
    if not os.path.exists(p):
        print("A13-SHOT shot%d:MISSING FAIL no %s" % (n, p), flush=True)
        fails += 1
        continue
    try:
        shots[n] = read_ppm(p)
    except Exception as e:
        print("A13-SHOT shot%d:PARSE FAIL %r" % (n, e), flush=True)
        fails += 1

if 1 in shots:
    w, h, px = shots[1]
    check("shot1", "bg", share_close(w, h, px, COL_BG, 0.88, 0.88, 0.10, 0.10), 0.90)
    check("shot1", "menubar", share_close(w, h, px, COL_MENU, 0.45, 0.004, 0.10, 0.012), 0.90)
    # inside the button, clear of border and label glyphs
    check("shot1", "button-idle", share_close(w, h, px, COL_BTN, 0.425, 0.515, 0.03, 0.02), 0.85)

if 2 in shots:
    w, h, px = shots[2]
    check("shot2", "button-clicked", share_close(w, h, px, COL_BTN_CLICKED, 0.425, 0.515, 0.03, 0.02), 0.85)
    check("shot2", "bg", share_close(w, h, px, COL_BG, 0.88, 0.88, 0.10, 0.10), 0.90)

if 3 in shots:
    w, h, px = shots[3]
    check("shot3", "term-titlebar", share_close(w, h, px, COL_TERM_TITLE, 0.45, 0.165, 0.10, 0.02), 0.85)
    check("shot3", "term-bg", share_close(w, h, px, COL_TERM_BG, 0.18, 0.78, 0.06, 0.05), 0.85)

if 4 in shots:
    w, h, px = shots[4]
    # shell text (prompt + echoed command + output) inside the window:
    # near-white glyph pixels must be present in the text area.
    ws = white_share(w, h, px, 0.17, 0.22, 0.66, 0.30)
    check("shot4", "term-text", ws, 0.002,
          "(white share of terminal text area)")
    check("shot4", "term-bg", share_close(w, h, px, COL_TERM_BG, 0.18, 0.78, 0.06, 0.05), 0.85)

print("A13-SHOT SUMMARY %s (%d failures)%s"
      % ("PASS" if fails == 0 else "FAIL", fails,
         " [draw-only: shot1 only]" if DRAW_ONLY else ""))
sys.exit(0 if fails == 0 else 1)
