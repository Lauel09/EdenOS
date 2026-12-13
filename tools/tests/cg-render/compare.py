#!/usr/bin/env python3
"""F11 cg-render compare: host (macOS Apple CG) vs guest (ravynOS).

Thresholds: PNG pixel frac(diff>8)<0.02 and mad<2.0 (same as diff-cg);
CTM values tol 0.001 (%.4f print); CLIP bbox tol 0.01pt;
API lines (created/enc/dec/type/bbox-notempty) exact; FNV INFO only.
Text glyph cases 12/13/20/21 use same pixel thresholds (rasterizer+font
file differ from Apple; SSIM-style frac/mad bound the error).
"""
import sys, os, re, math

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'diff-cg'))
from compare import read_png64

import zlib, struct

def decode_png(data):
    assert data[:8] == b'\x89PNG\r\n\x1a\n', 'not png'
    pos, idat, plte = 8, b'', None
    w = h = bd = ct = inter = None
    while pos < len(data):
        ln, = struct.unpack('>I', data[pos:pos+4]); typ = data[pos+4:pos+8]; chunk = data[pos+8:pos+8+ln]
        if typ == b'IHDR': w, h, bd, ct, _, _, inter = struct.unpack('>IIBBBBB', chunk)
        elif typ == b'PLTE': plte = chunk
        elif typ == b'IDAT': idat += chunk
        elif typ == b'IEND': break
        pos += 12 + ln
    assert bd == 8 and inter == 0, f'bd={bd} inter={inter}'
    ch = {0:1, 2:3, 3:1, 4:2, 6:4}[ct]
    raw = zlib.decompress(idat)
    stride = w * ch
    out = bytearray(); prev = bytes(stride); p = 0
    for y in range(h):
        f = raw[p]; p += 1
        row0 = raw[p:p+stride]; p += stride
        if f == 0: row = row0
        elif f == 2: row = bytes((a + b) & 255 for a, b in zip(row0, prev))
        elif f == 1:
            rb = bytearray(row0)
            for i in range(ch, stride): rb[i] = (rb[i] + rb[i-ch]) & 255
            row = bytes(rb)
        elif f == 3:
            rb = bytearray(row0)
            for i in range(stride):
                a = rb[i-ch] if i >= ch else 0
                rb[i] = (rb[i] + (a + prev[i]) // 2) & 255
            row = bytes(rb)
        elif f == 4:
            rb = bytearray(row0)
            for i in range(stride):
                a = rb[i-ch] if i >= ch else 0
                b = prev[i]
                c = prev[i-ch] if i >= ch else 0
                pa, pb, pc = abs(b-c), abs(a-c), abs(a+b-2*c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                rb[i] = (rb[i] + pr) & 255
            row = bytes(rb)
        else: raise ValueError(f'filter {f}')
        out += row; prev = row
    if ct == 6: px = [tuple(out[i:i+4]) for i in range(0, len(out), 4)]
    elif ct == 2: px = [(out[i], out[i+1], out[i+2], 255) for i in range(0, len(out), 3)]
    elif ct == 4: px = [(out[i], out[i], out[i], out[i+1]) for i in range(0, len(out), 2)]
    elif ct == 0: px = [(v, v, v, 255) for v in out]
    else: px = [tuple(plte[out[i]*3:out[i]*3+3]) + (255,) for i in range(len(out))]
    return w, h, px

FRAC_MAX, MAD_MAX = 0.02, 2.0

def metrics(a, b):
    if len(a) != len(b): return (1.0, 999.0)
    n = len(a); sad = 0; diffpx = 0
    for pa, pb in zip(a, b):
        if pa == pb: continue
        dmax = 0
        for ca, cb in zip(pa, pb):
            d = abs(ca - cb); sad += d; dmax = max(dmax, d)
        if dmax > 8: diffpx += 1
    return diffpx / n, sad / (n * 4)

def parse_extra(text):
    ctm, clips, apis = {}, [], {}
    for line in text.splitlines():
        m = re.match(r'CGP 15 CTM a=([-\d.]+) b=([-\d.]+) c=([-\d.]+) d=([-\d.]+) tx=([-\d.]+) ty=([-\d.]+)', line)
        if m: ctm = dict(zip(('a','b','c','d','tx','ty'), (float(v) for v in m.groups()))); continue
        m = re.match(r'CGP 18 (CLIP\d) x=([-\d.]+) y=([-\d.]+) w=([-\d.]+) h=([-\d.]+)', line)
        if m: clips.append((m.group(1),) + tuple(float(v) for v in m.groups()[1:])); continue
        m = re.match(r'CGP (11|23) (.*)', line)
        if m and 'enc=' in line: apis[m.group(1)] = line
        m = re.match(r'CGP (06|07|24) (\S+)', line)
        if m and 'created=' in line: apis[m.group(1)] = line
    return ctm, clips, apis

def numdict(line):
    return dict(re.findall(r'(\w+)=([-\d.]+)', line))

def main():
    ht = open(sys.argv[1], errors='replace').read()
    gt = open(sys.argv[2], errors='replace').read()
    outdir = sys.argv[3] if len(sys.argv) > 3 else 'out/F11/compare'
    os.makedirs(outdir, exist_ok=True)
    himgs, gimgs = read_png64(ht), read_png64(gt)
    fails = 0
    print('== PNG pixel compare ==')
    for n in sorted(set(himgs) | set(gimgs)):
        if n not in himgs or n not in gimgs:
            print(f'p{n:02d} FAIL missing host={n in himgs} guest={n in gimgs}'); fails += 1; continue
        open(f'{outdir}/host-p{n:02d}.png', 'wb').write(himgs[n])
        open(f'{outdir}/guest-p{n:02d}.png', 'wb').write(gimgs[n])
        try:
            hw, hh, hp = decode_png(himgs[n]); gw, gh, gp = decode_png(gimgs[n])
        except Exception as e:
            print(f'p{n:02d} FAIL decode {e}'); fails += 1; continue
        if (hw, hh) != (gw, gh):
            print(f'p{n:02d} FAIL size host={hw}x{hh} guest={gw}x{gh}'); fails += 1; continue
        frac, mad = metrics(hp, gp)
        ok = frac < FRAC_MAX and mad < MAD_MAX
        if not ok: fails += 1
        print(f'p{n:02d} {"PASS" if ok else "FAIL"} diffpx={frac:.4f} mad={mad:.3f} {hw}x{hh}')
    print('== CTM ==')
    hctm, hclips, hapis = parse_extra(ht); gctm, gclips, gapis = parse_extra(gt)
    ok = set(hctm) == set(gctm) and all(abs(hctm[k] - gctm[k]) <= 0.001 for k in hctm)
    if not ok: fails += 1
    print(f'ctm15 {"PASS" if ok else "FAIL"} host={hctm} guest={gctm} tol=0.001')
    print('== CLIP bbox ==')
    hd = {c[0]: c[1:] for c in hclips}; gd = {c[0]: c[1:] for c in gclips}
    for tag in sorted(set(hd) | set(gd)):
        if tag not in hd or tag not in gd:
            print(f'{tag} FAIL missing host={tag in hd} guest={tag in gd}'); fails += 1; continue
        ok = all(abs(a - b) <= 0.01 for a, b in zip(hd[tag], gd[tag]))
        if not ok: fails += 1
        print(f'{tag} {"PASS" if ok else "FAIL"} host={hd[tag]} guest={gd[tag]} tol=0.01')
    print('== API lines ==')
    for key in ('06', '07', '11', '23', '24'):
        a, b = hapis.get(key, ''), gapis.get(key, '')
        ka = re.search(r'(created|enc)=(\d)', a); kb = re.search(r'(created|enc)=(\d)', b)
        ok = bool(ka and kb and ka.group(2) == kb.group(2) == '1')
        if key == '23':
            ok = ok and 'dec=1' in b and 'W=32' in b and 'H=32' in b and 'public.jpeg' in b
        if key == '11':
            ok = ok and 'dec=1' in b and 'W=32' in b and 'H=32' in b
        if not ok: fails += 1
        print(f'p{key} api {"PASS" if ok else "FAIL"} host={a!r} guest={b!r}')
    print(f'RESULT fails={fails}')
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
