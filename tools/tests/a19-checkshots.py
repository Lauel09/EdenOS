#!/usr/bin/env python3
# a19-checkshots: PPM pixel assertions for the A19 commit gate.
#
# Gating (programmatic phase B, input-independent):
#   shot1 main window green (0x0cbf26 family) >= 15000 px (desktop drawn
#         with the host-SDK Cocoa window on the scanout)
#   shot5 button-click feedback orange (0.80/0.45/0.10) >= 15000 px
#   shot6 terminal window present: near-white pixels >= 10000
#   shot7 terminal text drawn: >=100 changed px (step-1) inside the
#         terminal region shot6->shot7 (glyph ink+AA of the pty echo of
#         "echo hi" + "hi" output rendered by NSTextView; round-2
#         measured 234)
# INFO-only: phase A shots 2-4 (real QMP input may be blocked by the A13
# HID path; counts are printed, never gated).
# compat21 (argv2 == "compat21", A21 live-only): shots 1-4 ARE the gate
# (shot1 green, shot2 orange, shot3 near-white bg, shot4 region-diff
# >=100 vs shot3); shots 5-7 are not taken and not required.
#
# Usage: a19-checkshots.py OUT_DIR
import os
import sys
from collections import Counter

out = sys.argv[1] if len(sys.argv) > 1 else "."
mode = sys.argv[2] if len(sys.argv) > 2 else "compat19"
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
    print("A19-SHOT %s:%s %s %s" %
          (shot, name, "PASS" if ok else "FAIL", detail), flush=True)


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
    return hit * 4


def describe(name, w, h, px):
    cnt = Counter()
    for y in range(0, h, 4):
        row = y * w * 3
        for x in range(0, w, 4):
            o = row + x * 3
            cnt[(px[o], px[o + 1], px[o + 2])] += 1
    top = cnt.most_common(3)
    print("A19-SHOT %s:INFO size=%dx%d dominant=%s" %
          (name, w, h, ", ".join("#%02x%02x%02x(x%d)" % (c[0], c[1], c[2], n)
                                 for c, n in top)), flush=True)


def load(name):
    path = os.path.join(out, name)
    if not os.path.exists(path):
        return None
    try:
        return read_ppm(path)
    except Exception as e:
        print("A19-SHOT %s:PARSE FAIL %r" % (name, e), flush=True)
        return None


def term_rect(w, h, px):
    def isw(x, y):
        o = (y * w + x) * 3
        return (abs(px[o] - 250) <= 5 and abs(px[o + 1] - 250) <= 5
                and abs(px[o + 2] - 250) <= 5)
    rowmin = max(40, min(200, w // 4))
    rows = [y for y in range(24, h)
            if sum(1 for x in range(w) if isw(x, y)) >= rowmin]
    if not rows:
        return None
    y0, y1 = min(rows), max(rows)
    colmin = max(20, (y1 - y0 + 1) // 2)
    cols = [x for x in range(w)
            if sum(1 for y in range(y0, y1 + 1) if isw(x, y)) >= colmin]
    if not cols:
        return None
    return (min(cols), y0, max(cols), y1)


GREEN = (0x0C, 0xBF, 0x26)
ORANGE = (0xCC, 0x73, 0x1A)
WHITE = (255, 255, 255)
BLACK = (0, 0, 0)

if mode in ("compat21", "compat22"):
    def _rdiff(pxa, pxb, w, h, x0, y0, x1, y1):
        n = 0
        for y in range(y0, min(y1, h)):
            row = y * w * 3
            for x in range(x0, min(x1, w)):
                o = row + x * 3
                if (abs(pxa[o] - pxb[o]) > 30
                        or abs(pxa[o + 1] - pxb[o + 1]) > 30
                        or abs(pxa[o + 2] - pxb[o + 2]) > 30):
                    n += 1
        return n

    s1 = load("shot1.ppm")
    if s1 is None:
        check("shot1.ppm", "MISSING", False, "no shot1.ppm")
    else:
        w, h, px = s1
        green = count_close(px, w, h, GREEN, 16)
        check("shot1.ppm", "cocoa-green-live", green >= 15000,
              "got=%d want>=15000 px rgb=0cbf26 (desktop drawn)" % green)
        describe("shot1.ppm", w, h, px)
    s2 = load("shot2.ppm")
    if s2 is None:
        check("shot2.ppm", "MISSING", False, "no shot2.ppm")
    else:
        w, h, px = s2
        orange = count_close(px, w, h, ORANGE, 20)
        check("shot2.ppm", "button-orange-live", orange >= 15000,
              "got=%d want>=15000 px rgb=cc731a (live QMP click)" % orange)
        describe("shot2.ppm", w, h, px)
    s3 = load("shot3.ppm")
    if s3 is None:
        check("shot3.ppm", "MISSING", False, "no shot3.ppm")
    else:
        w, h, px = s3
        white = count_close(px, w, h, WHITE, 24)
        # R1: menubar+popup alone measured 18336 near-white px with
        # no terminal open; a real terminal window is ~122k (A19 R1
        # shot6). 40000 separates the two.
        check("shot3.ppm", "term-bg-live", white >= 40000,
              "got=%d want>=40000 px near-white (live menu opened term)"
              % white)
        describe("shot3.ppm", w, h, px)
    rect3 = term_rect(s3[0], s3[1], s3[2]) if s3 else None
    print("A19-SHOT shot3.ppm:INFO derived-term-rect=%s" % (rect3,),
          flush=True)
    s4 = load("shot4.ppm")
    if s4 is None or s3 is None:
        check("shot4.ppm", "MISSING", False, "no shot4.ppm (or no shot3)")
    else:
        w, h, px = s4
        if rect3:
            diff = _rdiff(s3[2], px, w, h, rect3[0], rect3[1],
                          rect3[2] + 1, rect3[3] + 1)
            _where = "derived-rect%s" % (rect3,)
        else:
            diff = _rdiff(s3[2], px, w, h, 40, 20, 520, 240)
            _where = "fallback-fixed-rect(40,20,520,240)"
        check("shot4.ppm", "term-text-live", diff >= 100,
              "region-diff got=%d want>=100 px vs shot3 (typed echo hi "
              "drawn, %s)" % (diff, _where))
        describe("shot4.ppm", w, h, px)
    if mode == "compat22":
        def _rectdiff(sa, sb, rect):
            if not sa or not sb or not rect:
                return -1
            return _rdiff(sa[2], sb[2], sb[0], sb[1], rect[0], rect[1],
                          rect[2] + 1, rect[3] + 1)
        s5 = load("shot5.ppm")
        if s5 is None or s4 is None:
            check("shot5.ppm", "MISSING", False, "no shot5.ppm (or shot4)")
        else:
            d5 = _rectdiff(s4, s5, rect3)
            check("shot5.ppm", "pwd-text-live", d5 >= 40,
                  "region-diff got=%d want>=40 px vs shot4 (typed pwd "
                  "drawn)" % d5)
            describe("shot5.ppm", s5[0], s5[1], s5[2])
        s6 = load("shot6.ppm")
        if s6 is None or s5 is None:
            check("shot6.ppm", "MISSING", False, "no shot6.ppm (or shot5)")
        else:
            d6 = _rectdiff(s5, s6, rect3)
            check("shot6.ppm", "ls-text-live", d6 >= 100,
                  "region-diff got=%d want>=100 px vs shot5 (typed ls "
                  "drawn)" % d6)
            describe("shot6.ppm", s6[0], s6[1], s6[2])
        rect6 = term_rect(s6[0], s6[1], s6[2]) if s6 else None
        s7 = load("shot7.ppm")
        rect7 = term_rect(s7[0], s7[1], s7[2]) if s7 else None
        if s7 is None:
            check("shot7.ppm", "MISSING", False, "no shot7.ppm")
        else:
            _base = rect6 or rect3
            _mv = bool(_base and rect7 and rect7[0] - _base[0] >= 50
                       and rect7[1] - _base[1] >= 25
                       and abs((rect7[2] - rect7[0]) - (_base[2] - _base[0]))
                       <= max(20, (_base[2] - _base[0]) // 4)
                       and abs((rect7[3] - rect7[1]) - (_base[3] - _base[1]))
                       <= max(20, (_base[3] - _base[1]) // 4))
            check("shot7.ppm", "win-drag-live", _mv,
                  "term-rect before=%s after=%s want moved>=(50,25)px "
                  "same size" % (_base, rect7))
            describe("shot7.ppm", s7[0], s7[1], s7[2])
        s8 = load("shot8.ppm")
        rect8 = term_rect(s8[0], s8[1], s8[2]) if s8 else None
        if s8 is None:
            check("shot8.ppm", "MISSING", False, "no shot8.ppm")
        else:
            _gr = bool(rect7 and rect8
                       and (rect8[2] - rect8[0]) >= (rect7[2] - rect7[0]) + 50
                       and (rect8[3] - rect8[1]) >= (rect7[3] - rect7[1]) + 40)
            check("shot8.ppm", "win-resize-live", _gr,
                  "term-rect before=%s after=%s want grew>=(50,40)px"
                  % (rect7, rect8))
            describe("shot8.ppm", s8[0], s8[1], s8[2])
        s9 = load("shot9.ppm")
        if s9 is None:
            check("shot9.ppm", "MISSING", False, "no shot9.ppm")
        else:
            _or9 = count_close(s9[2], s9[0], s9[1], ORANGE, 20)
            _rect9 = term_rect(s9[0], s9[1], s9[2])
            check("shot9.ppm", "menu-quit-live",
                  _or9 <= 1000 and _rect9 is None,
                  "orange got=%d want<=1000, term-rect=%s want None "
                  "(app Quit via menu)" % (_or9, _rect9))
            describe("shot9.ppm", s9[0], s9[1], s9[2])
    print("A19-SHOT SUMMARY %s (%d failures)" %
          ("PASS" if fails == 0 else "FAIL", fails))
    sys.exit(0 if fails == 0 else 1)


s1 = load("shot1.ppm")
if s1 is None:
    check("shot1.ppm", "MISSING", False, "no shot1.ppm")
else:
    w, h, px = s1
    green = count_close(px, w, h, GREEN, 16)
    check("shot1.ppm", "cocoa-green", green >= 15000,
          "got=%d want>=15000 px rgb=0cbf26" % green)
    describe("shot1.ppm", w, h, px)

for n in ("shot2.ppm", "shot3.ppm", "shot4.ppm"):
    s = load(n)
    if s is None:
        print("A19-SHOT %s:INFO missing (phase A)" % n, flush=True)
        continue
    w, h, px = s
    print("A19-SHOT %s:INFO phaseA orange=%d white=%d black=%d" %
          (n, count_close(px, w, h, ORANGE, 20),
           count_close(px, w, h, WHITE, 24),
           count_close(px, w, h, BLACK, 24)), flush=True)
    describe(n, w, h, px)

s5 = load("shot5.ppm")
if s5 is None:
    check("shot5.ppm", "MISSING", False, "no shot5.ppm")
else:
    w, h, px = s5
    orange = count_close(px, w, h, ORANGE, 20)
    check("shot5.ppm", "button-orange", orange >= 15000,
          "got=%d want>=15000 px rgb=cc731a (prog button click feedback)"
          % orange)
    describe("shot5.ppm", w, h, px)

black6 = None
s6 = load("shot6.ppm")
if s6 is None:
    check("shot6.ppm", "MISSING", False, "no shot6.ppm")
else:
    w, h, px = s6
    white = count_close(px, w, h, WHITE, 24)
    black6 = count_close(px, w, h, BLACK, 24)
    check("shot6.ppm", "term-bg", white >= 10000,
          "got=%d want>=10000 px near-white" % white)
    describe("shot6.ppm", w, h, px)

def region_diff(pxa, pxb, w, h, x0, y0, x1, y1):
    n = 0
    for y in range(y0, min(y1, h)):
        row = y * w * 3
        for x in range(x0, min(x1, w)):
            o = row + x * 3
            if (abs(pxa[o] - pxb[o]) > 30 or abs(pxa[o+1] - pxb[o+1]) > 30
                    or abs(pxa[o+2] - pxb[o+2]) > 30):
                n += 1
    return n


s7 = load("shot7.ppm")
if s7 is None or black6 is None:
    check("shot7.ppm", "MISSING", False, "no shot7.ppm (or no shot6)")
else:
    w, h, px = s7
    black7 = count_close(px, w, h, BLACK, 24)
    # Region = terminal window (40,20,480,220 top-origin in the 800x600
    # frame; the app prints A19-TERM-RECT-TOP from the same geometry).
    # Round-2 measured: echo-hi text ink+AA = 234 changed px step-1.
    _rect6 = term_rect(s6[0], s6[1], s6[2])
    if _rect6:
        diff = region_diff(s6[2], px, w, h, _rect6[0], _rect6[1],
                           _rect6[2] + 1, _rect6[3] + 1)
    else:
        print("A19-SHOT shot7.ppm:INFO no derived term rect in shot6; "
              "fallback fixed rect", flush=True)
        diff = region_diff(s6[2], px, w, h, 40, 20, 520, 240)
    check("shot7.ppm", "term-text", diff >= 100,
          "region-diff got=%d want>=100 px (echo hi drawn); black=%d "
          "(shot6 %d)" % (diff, black7, black6))
    describe("shot7.ppm", w, h, px)

print("A19-SHOT SUMMARY %s (%d failures)" %
      ("PASS" if fails == 0 else "FAIL", fails))
sys.exit(0 if fails == 0 else 1)
