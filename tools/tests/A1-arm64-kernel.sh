#!/bin/sh
# A1 (host-only): verify the arm64 XNU kernel artifact produced by
# `bmake -f tools/kbuild-safe.mk TARGET_ARCH=arm64 karm64`:
#   ../build/sysroot-arm64/System/Library/Kernels/kernel
# Checks Mach-O arm64, LC_UNIXTHREAD entry == __start, and that exported
# symbols exactly match the wildcard expansion of all-kpi.exp, which in
# turn covers every component *.arm64.exports (Unused.* excluded by design).
# Host-only build-artifact check (cannot run in guest); not OS parity.
set -eu
REPO=${REPO:-$(cd "$(dirname "$0")/../.." && pwd)}
K=${K:-${REPO}/../build/sysroot-arm64/System/Library/Kernels/kernel}
TC=${REPO}/../build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
OBJ=${REPO}/out/arm64-xnu/RELEASE_ARM64_BCM2837
[ -f "$K" ] || { echo "FAIL kernel missing: $K"; exit 1; }
file "$K" | grep -q "Mach-O 64-bit executable arm64" || { echo "FAIL not arm64 Mach-O"; file "$K"; exit 1; }
$TC/otool -h "$K" | grep -q "16777228" || { echo "FAIL cputype != ARM64 (16777228)"; exit 1; }
ENTRY=$($TC/otool -l "$K" | awk '/pc 0x/{print $NF; exit}')
START=$($TC/nm "$K" | awk '$3=="__start"{print $1; exit}')
[ -n "$ENTRY" ] && [ "$ENTRY" = "0x$START" ] || { echo "FAIL entry $ENTRY != __start $START"; exit 1; }
echo "entry pc=$ENTRY == __start"
python3 - "$K" "$OBJ/all-kpi.exp" "$REPO/Kernel/xnu/config" "$TC" <<'PYEOF'
import subprocess, fnmatch, glob, sys
K, expf, cfg, TC = sys.argv[1:5]
exported = {x.strip() for x in subprocess.run(
    [TC + "/nm", "-gj", K], capture_output=True, text=True).stdout.splitlines() if x.strip()}
pats = {x.strip() for x in open(expf) if x.strip() and not x.startswith("#")}
expanded = set()
for p in pats:
    expanded |= ({u for u in exported if fnmatch.fnmatch(u, p)} if "*" in p else {p})
if exported != expanded:
    print("FAIL exports != expand(all-kpi.exp): only-kernel", sorted(exported - expanded)[:5],
          "only-exp", sorted(expanded - exported)[:5]); sys.exit(1)
print(f"exports == expand(all-kpi.exp): {len(exported)} symbols")
for f in sorted(glob.glob(cfg + "/*.arm64.exports")):
    if "/Unused." in f: continue
    want = set()
    for line in open(f):
        line = line.strip()
        if line and not line.startswith("#"):
            want |= {p.strip() for p in line.split(":")}
    have = set()
    for p in want:
        have |= ({u for u in exported if fnmatch.fnmatch(u, p)} if "*" in p else {p})
    miss = have - exported
    print(f"{f.split('/')[-1]}: {'OK' if not miss else 'MISSING ' + str(sorted(miss)[:5])}")
    if miss: sys.exit(1)
PYEOF
echo "A1-arm64-kernel host check PASS"
