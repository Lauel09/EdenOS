#!/usr/bin/env python3
import sys, re, math
def parse(path):
    cases = {}; px = {}
    for line in open(path, errors="ignore"):
        m = re.match(r"CASE (\S+) fnv=(\S+) pngfnv=(\S+) pnglen=(\d+) pngsig=(\S+)", line)
        if m: cases[m.group(1)] = m.groups()
        m = re.match(r"PX (\S+) (\d+) (\d+) ([0-9a-f]{6})", line)
        if m: px[(m.group(1), int(m.group(2)), int(m.group(3)))] = tuple(int(m.group(4)[i:i+2], 16) for i in (0, 2, 4))
    return cases, px
def ssim(a, b):
    n = len(a); ma = sum(a)/n; mb = sum(b)/n
    va = sum((x-ma)**2 for x in a)/n; vb = sum((x-mb)**2 for x in b)/n
    cv = sum((x-ma)*(y-mb) for x, y in zip(a, b))/n
    c1, c2 = (0.01*255)**2, (0.03*255)**2
    return ((2*ma*mb+c1)*(2*cv+c2))/((ma*ma+mb*mb+c1)*(va+vb+c2))
def main():
    hc, hp = parse(sys.argv[1]); gc, gp = parse(sys.argv[2])
    fails = 0
    for name in sorted(hc):
        if name not in gc: print(f"CASE {name} MISSING-GUEST"); fails += 1; continue
        keys = [k for k in hp if k[0] == name]
        diffs = []
        for k in keys:
            if k not in gp: diffs.append(8); continue
            diffs.append(max(abs(x-y) for x, y in zip(hp[k], gp[k])))
        mad = sum(diffs)/len(diffs); frac = sum(d > 8 for d in diffs)/len(diffs)
        la = [0.299*hp[k][0]+0.587*hp[k][1]+0.114*hp[k][2] for k in keys]
        lb = [0.299*gp.get(k, hp[k])[0]+0.587*gp.get(k, hp[k])[1]+0.114*gp.get(k, hp[k])[2] for k in keys]
        ss = ssim(la, lb)
        fmax, mmax, smax = (0.05, 3.0, 0.90) if name == "text" else (0.02, 2.0, 0.98)
        ok = frac < fmax and mad < mmax and ss > smax and gc[name][4] == "OK"
        exact = hc[name][0] == gc[name][0]
        print(f"CASE {name} {'PASS' if ok else 'FAIL'} mad={mad:.3f} frac={frac:.4f} ssim={ss:.4f} fnvexact={exact} pngsig={gc[name][4]}")
        if not ok: fails += 1
    print(f"RESULT fails={fails}")
    return 1 if fails else 0
if __name__ == "__main__": sys.exit(main())
