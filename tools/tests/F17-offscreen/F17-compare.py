#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import sys, os, re, zlib, base64, struct, math

def read_png64(text):
    imgs, cur, buf = {}, None, []
    for line in text.splitlines():
        mend = re.match(r'PNG64 (\d+) END$', line.strip())
        m = re.match(r'PNG64 (\d+) ([A-Za-z0-9+/=]+)$', line.strip())
        if mend:
            n = int(mend.group(1))
            try: imgs[n] = base64.b64decode(''.join(buf))
            except Exception: pass
            cur, buf = None, []
        elif m:
            n = int(m.group(1))
            if cur != n: cur, buf = n, []
            buf.append(m.group(2))
    return imgs

def decode_png(data):
    assert data[:8] == b'\x89PNG\r\n\x1a\n', 'not png'
    pos, idat, plte, trns = 8, b'', None, None
    w=h=bd=ct=inter=None
    while pos < len(data):
        ln, = struct.unpack('>I', data[pos:pos+4]); typ = data[pos+4:pos+8]; chunk = data[pos+8:pos+8+ln]
        if typ == b'IHDR':
            w,h,bd,ct,_,_,inter = struct.unpack('>IIBBBBB', chunk)
        elif typ == b'PLTE': plte = chunk
        elif typ == b'IDAT': idat += chunk
        elif typ == b'IEND': break
        pos += 12 + ln
    assert bd == 8 and inter == 0, f'bd={bd} inter={inter}'
    ch = {0:1,2:3,3:1,4:2,6:4}[ct]
    raw = zlib.decompress(idat)
    stride = w*ch
    out = bytearray(); prev = bytearray(w*ch); p = 0
    for y in range(h):
        f = raw[p]; p += 1
        row = bytearray(raw[p:p+stride]); p += stride
        for i in range(stride):
            a = row[i-ch] if i >= ch else 0
            b = prev[i]
            c = prev[i-ch] if i >= ch else 0
            if f == 1: row[i] = (row[i] + a) & 255
            elif f == 2: row[i] = (row[i] + b) & 255
            elif f == 3: row[i] = (row[i] + (a+b)//2) & 255
            elif f == 4:
                pa, pb, pc = abs(b-c), abs(a-c), abs(a+b-2*c)
                pr = a if (pa<=pb and pa<=pc) else (b if pb<=pc else c)
                row[i] = (row[i] + pr) & 255
        out += row; prev = row
    px = []
    for i in range(0, len(out), ch):
        if ct == 6: px.append(tuple(out[i:i+4]))
        elif ct == 2: px.append((out[i],out[i+1],out[i+2],255))
        elif ct == 4: px.append((out[i],out[i],out[i],out[i+1]))
        elif ct == 0: px.append((out[i],out[i],out[i],255))
        else:
            idx = out[i]; px.append(tuple(plte[idx*3:idx*3+3])+(255,))
    return w, h, px

def metrics(a, b):
    if len(a) != len(b): return (1.0, 999.0, 'SIZE-DIFF')
    n = len(a); sad = 0; diffpx = 0; refl = []
    for pa, pb in zip(a, b):
        dmax = 0
        for ca, cb in zip(pa, pb):
            d = abs(ca-cb); sad += d; dmax = max(dmax, d)
        if dmax > 8: diffpx += 1
    mad = sad / (n*4)
    mse = sum((x-y)**2 for pa,pb in zip(a,b) for x,y in zip(pa,pb)) / (n*4)
    psnr = 99.0 if mse == 0 else 10*math.log10(255*255/mse)
    return (diffpx/n, mad, psnr)

def parse_txt(text):
    fnv, samples, ctl, ios = {}, {}, {}, []
    for line in text.splitlines():
        m = re.search(r'CGP (\d+) (\S+) FNV=([0-9a-f]+) BPR=(\d+) S0=([0-9a-f]+) S1=([0-9a-f]+) S2=([0-9a-f]+) S3=([0-9a-f]+)', line)
        if m: fnv[int(m.group(1))] = (m.group(3), m.group(4), m.group(5), m.group(6), m.group(7), m.group(8)); continue
        if line.startswith('CTL '): ctl = dict(re.findall(r'(\w+)=([-\d.]+)', line))
        if line.startswith('IOSURF '): ios.append(line.strip())
    return fnv, ctl, ios

def main():
    host_txt, guest_txt = sys.argv[1], sys.argv[2]
    ht = open(host_txt, errors='replace').read(); gt = open(guest_txt, errors='replace').read()
    outdir = sys.argv[3] if len(sys.argv) > 3 else 'out/F3/compare'
    os.makedirs(outdir, exist_ok=True)
    himgs, gimgs = read_png64(ht), read_png64(gt)
    fails = 0
    print('== PNG pixel compare (base64 from probe stdout) ==')
    for n in sorted(set(himgs) | set(gimgs)):
        if n not in himgs or n not in gimgs:
            print(f'p{n:02d} MISSING host={n in himgs} guest={n in gimgs}'); fails += 1; continue
        open(f'{outdir}/host-p{n:02d}.png','wb').write(himgs[n])
        open(f'{outdir}/guest-p{n:02d}.png','wb').write(gimgs[n])
        try:
            hw,hh,hp = decode_png(himgs[n]); gw,gh,gp = decode_png(gimgs[n])
        except Exception as e:
            print(f'p{n:02d} DECODE-FAIL {e}'); fails += 1; continue
        if (hw,hh) != (gw,gh):
            print(f'p{n:02d} SIZE host={hw}x{hh} guest={gw}x{gh}'); fails += 1; continue
        frac, mad, psnr = metrics(hp, gp)
        ok = frac < 0.02 and mad < 2.0
        if not ok: fails += 1
        print(f'p{n:02d} {"PASS" if ok else "FAIL"} diffpx>{8}={frac:.4f} mad={mad:.3f} psnr={psnr:.1f} {hw}x{hh}')
    hf, gf = parse_txt(ht)[0], parse_txt(gt)[0]
    print('== FNV/sample text compare ==')
    for n in sorted(set(hf) | set(gf)):
        h, g = hf.get(n), gf.get(n)
        same = h == g
        if not same: print(f'p{n:02d} TEXT-DIFF host={h} guest={g}')
    hctl, gctl = parse_txt(ht)[1], parse_txt(gt)[1]
    print(f'CTL host={hctl}')
    print(f'CTL guest={gctl}')
    print('== IOSurface lines ==')
    for l in parse_txt(ht)[2]: print('H '+l)
    for l in parse_txt(gt)[2]: print('G '+l)
    print()
    print(f'RESULT png_fails={fails} fnv_host={len(hf)} fnv_guest={len(gf)} pngs_host={len(himgs)} pngs_guest={len(gimgs)}')
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
