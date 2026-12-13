#!/usr/bin/env python3
"""F9 text probe compare: host (macOS, Apple CG/CT) vs guest (ravynOS).

Thresholds stated here, per check:
  exact   : ctx, cgfont, ctfont, ctline, adv A/g in 1000-unit em, w1000
  tol     : showtext pos +/-0.5 pt, bounds width +/-0.5 pt
  pixels  : ink bbox each edge +/-2 px, coverage relative +/-20%
            (different font file + rasterizer), SSIM (8x8 windowed, grayscale) >= 0.80
  info    : asc/desc/lead (font-substitution vertical metrics), fnv
"""
import sys, os, re, math

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'diff-cg'))
from compare import read_png64, decode_png

SSIM_MIN = 0.80

def parse(text):
    d = {}
    pngs = read_png64(text)
    for line in text.splitlines():
        if not line.startswith('TXT ') or line.startswith('TXT-'):
            continue
        tokens = line[4:].split()
        keyparts = []
        for t in tokens:
            if '=' in t:
                break
            keyparts.append(t)
        key = ' '.join(keyparts) if keyparts else tokens[0].split('=')[0]
        rest = ' '.join(tokens[len(keyparts):])
        kv = dict(re.findall(r'(\w+)=([-\d.,a-f]+)', rest))
        d.setdefault(key, {}).update(kv)
    return d, pngs

def gray(pixels):
    return [0.299*r + 0.587*g + 0.114*b for (r, g, b, a) in pixels]

def ssim(a, b, w, h, win=8):
    ga, gb = gray(a), gray(b)
    total, n = 0.0, 0
    c1, c2 = (0.01*255)**2, (0.03*255)**2
    for y in range(0, h - win + 1, win):
        for x in range(0, w - win + 1, win):
            sa = sb = saa = sbb = sab = 0.0
            cnt = win * win
            for yy in range(y, y + win):
                for xx in range(x, x + win):
                    i = yy * w + xx
                    va, vb = ga[i], gb[i]
                    sa += va; sb += vb; saa += va*va; sbb += vb*vb; sab += va*vb
            ma, mb = sa/cnt, sb/cnt
            va = saa/cnt - ma*ma; vb = sbb/cnt - mb*mb; cab = sab/cnt - ma*mb
            total += ((2*ma*mb + c1) * (2*cab + c2)) / ((ma*ma + mb*mb + c1) * (va + vb + c2))
            n += 1
    return total / n if n else 0.0

def num(kv, k):
    try: return float(kv.get(k, 'nan'))
    except ValueError: return float('nan')

def main():
    host_txt = open(sys.argv[1], errors='replace').read()
    guest_txt = open(sys.argv[2], errors='replace').read()
    h, hp = parse(host_txt)
    g, gp = parse(guest_txt)
    fails = 0
    print('== text metrics ==')
    for key, parent in (('ctx', 'ctx'), ('cgfont', 'ctx'), ('ctfont', 'ctfont'), ('ctline', 'ctline')):
        a = h.get(parent, {}).get(key)
        b = g.get(parent, {}).get(key)
        ok = a == b and a is not None
        if not ok: fails += 1
        print(f'{key:8s} {"PASS" if ok else "FAIL"} host={a} guest={b}')
    print(f'upem     INFO host={h.get("ctx", {}).get("upem")} guest={g.get("ctx", {}).get("upem")} (font file)')
    for chk in ('A', 'g'):
        a = h.get('adv', {}).get(chk); b = g.get('adv', {}).get(chk)
        ok = a == b and a is not None
        if not ok: fails += 1
        print(f'adv{chk:7s} {"PASS" if ok else "FAIL"} host={a} guest={b}')
    a = h.get('bounds', {}).get('w1000'); b = g.get('bounds', {}).get('w1000')
    ok = a == b and a is not None
    if not ok: fails += 1
    print(f'w1000    {"PASS" if ok else "FAIL"} host={a} guest={b}')
    hw = num(h.get('bounds', {}), 'width'); gw = num(g.get('bounds', {}), 'width')
    ok = abs(hw - gw) <= 0.5
    if not ok: fails += 1
    print(f'width    {"PASS" if ok else "FAIL"} host={hw:.2f} guest={gw:.2f} tol=0.5')
    hx, hy = h.get('showtext', {}).get('pos', 'nan,nan').split(',')
    gx, gy = g.get('showtext', {}).get('pos', 'nan,nan').split(',')
    ok = abs(float(hx)-float(gx)) <= 0.5 and abs(float(hy)-float(gy)) <= 0.5
    if not ok: fails += 1
    print(f'textpos  {"PASS" if ok else "FAIL"} host={hx},{hy} guest={gx},{gy} tol=0.5')
    for f in ('asc', 'desc', 'lead'):
        print(f'{f:8s} INFO host={h.get("bounds", {}).get(f)} guest={g.get("bounds", {}).get(f)} (font substitution)')
    for f in ('g0', 'g1'):
        print(f'ctglyph{f:5s} INFO host={h.get("ctglyphs", {}).get(f)} guest={g.get("ctglyphs", {}).get(f)} (font-file glyph ids)')
    for f in ('adv0', 'adv1'):
        hv, gv = num(h.get('ctglyphs', {}), f), num(g.get('ctglyphs', {}), f)
        ok = hv == hv and gv == gv and abs(hv - gv) <= 0.05
        if not ok: fails += 1
        print(f'ct{f:6s} {"PASS" if ok else "FAIL"} host={hv:.3f} guest={gv:.3f} tol=0.05pt')
    print('== pixels ==')
    for n in sorted(set(hp) | set(gp)):
        if n not in hp or n not in gp:
            print(f'p{n:02d} FAIL missing host={n in hp} guest={n in gp}'); fails += 1; continue
        hw_, hh_, hpx = decode_png(hp[n]); gw_, gh_, gpx = decode_png(gp[n])
        if (hw_, hh_) != (gw_, gh_):
            print(f'p{n:02d} FAIL size host={hw_}x{hh_} guest={gw_}x{gh_}'); fails += 1; continue
        s = ssim(hpx, gpx, hw_, hh_)
        ok = s >= SSIM_MIN
        if not ok: fails += 1
        print(f'p{n:02d} {"PASS" if ok else "FAIL"} ssim={s:.4f} min={SSIM_MIN}')
    for tag in ('cgtext', 'ctline'):
        hi, gi = h.get(tag + ' ink', {}), g.get(tag + ' ink', {})
        hb = [int(num(hi, k)) for k in ('x0','y0','x1','y1')]
        gb = [int(num(gi, k)) for k in ('x0','y0','x1','y1')]
        ok = all(abs(a-b) <= 2 for a, b in zip(hb, gb)) and hb[2] >= 0 and gb[2] >= 0
        if not ok: fails += 1
        print(f'{tag:8s} bbox {"PASS" if ok else "FAIL"} host={hb} guest={gb} tol=2px')
        hc, gc = num(hi, 'cov'), num(gi, 'cov')
        ok = hc > 0 and abs(hc - gc) <= 0.20 * hc
        if not ok: fails += 1
        print(f'{tag:8s} cov  {"PASS" if ok else "FAIL"} host={hc:.5f} guest={gc:.5f} tol=20%')
        print(f'{tag:8s} fnv  INFO host={hi.get("fnv")} guest={gi.get("fnv")} (rasterizer)')
    print(f'RESULT fails={fails}')
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
