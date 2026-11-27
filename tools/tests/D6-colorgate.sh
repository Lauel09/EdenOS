#!/bin/sh
# D6 colour-space gate.  Host probe pins NSCustomColorSpace (SDK NSGraphics.h),
# availableColorSpacesWithModel: order/names, and ICCProfileData /
# initWithICCProfileData: observable facts (length, description, colorants,
# TRCs as numbers).  No Apple profile bytes are embedded or committed.
# One foreground boot proves items 1-3 plus the D2 regression probe.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D6-color-1}
NAME=$(basename "$OUT")
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode/D6
HOSTSDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
mkdir -p "$OUT" "$TMP"
fail() { echo "D6-colorgate: FAIL: $*" >&2; exit 1; }

# --- static: local declaration removed, SDK-placed declaration present ----
grep -q 'APPKIT_EXPORT NSColorSpaceName NSCustomColorSpace' \
  "$ROOT/Frameworks/AppKit/NSGraphics.h" || fail "NSGraphics.h lacks NSCustomColorSpace"
if grep -qE 'APPKIT_EXPORT NSString \*const NSCustomColorSpace' \
      "$ROOT/Frameworks/AppKit/NSColor.subproj/NSColor.h"; then
    fail "local NSCustomColorSpace declaration still present"
fi

# --- host probes ----------------------------------------------------------
clang -w -fobjc-arc -mmacos-version-min=10.15 -isysroot "$HOSTSDK" -framework Cocoa \
      -o "$TMP/d6-hostprobe" "$ROOT/tools/tests/D6-colorprobe.m"
"$TMP/d6-hostprobe" > "$OUT-host.txt" 2>&1 || fail "host D6 probe crashed"
grep -a -q '^D6 PROBE DONE' "$OUT-host.txt" || fail "host D6 probe incomplete"
cp -f "$OUT-host.txt" "$ROOT/tools/tests/D6-host-values.txt"

clang -w -fobjc-arc -mmacos-version-min=10.15 -isysroot "$HOSTSDK" \
      -framework AppKit -framework Foundation \
      -o "$TMP/d6-custom-host" "$ROOT/tools/tests/D6-customspace.m"
"$TMP/d6-custom-host" >> "$OUT-host.txt" 2>&1 || fail "host declaration probe crashed"
grep -a -q '^D6 CUSTOM name=NSCustomColorSpace' "$OUT-host.txt" || \
    fail "host SDK does not declare NSCustomColorSpace in NSGraphics.h"

# --- guest build + foreground boot ---------------------------------------
sh "$ROOT/tools/tests/D2-build-appkit.sh" > "$OUT-build.log" 2>&1 || {
    tail -50 "$OUT-build.log" >&2; fail "guest AppKit build"; }
sh "$ROOT/tools/tests/D2-build-colorprobe.sh" >> "$OUT-build.log" 2>&1 || {
    tail -50 "$OUT-build.log" >&2; fail "guest D2 probe build"; }
sh "$ROOT/tools/tests/D6-build-colorprobe.sh" >> "$OUT-build.log" 2>&1 || {
    tail -50 "$OUT-build.log" >&2; fail "guest D6 probe build"; }
echo "D6 CUSTOM guest-probe compiled against ravyn headers" >> "$OUT-build.log"

[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f /Users/ariya/Documents/ravyn-os-test/ravynos/tools/bootloader/BOOTX64.EFI \
          "$ROOT/tools/bootloader/BOOTX64.EFI"

sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$ROOT/tools/tests/D6-color-serial.txt" \
    --stop-on "D6COLOR-DONE-$((6*47))" --secs "${D6_SECS:-1200}" --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'D6COLOR-BEGIN' "$log" || fail "guest never reached single-user shell"
grep -a -q 'D6COLOR-RC=0' "$log" || fail "guest D6 probe exited nonzero"
grep -a -q 'D2COLOR-RC=0' "$log" || fail "guest D2 probe exited nonzero"

/usr/bin/python3 - "$OUT-host.txt" "$ROOT/tools/tests/D2-host-values.txt" \
                  "$log" "$OUT/guest-vs-host.txt" <<'PY'
import sys, re
def norm(s):
    return re.sub(r'\.{2,}', '.', s)
def echo_splice(a, b):
    # QEMU serial echo can splice one echoed character into a printed word.
    # Accept only a single extra character in the guest string.
    return len(b) == len(a) + 1 and any(b[:i] + b[i+1:] == a for i in range(len(b)))
htext, d2htext, gtext = [open(p, errors='replace').read()
                         for p in sys.argv[1:4]]
report = open(sys.argv[4], 'w')
def facts(text, tag, keylen):
    out = {}
    for line in text.splitlines():
        line = line.strip().replace('\r', '')
        i = line.find(tag + ' ')
        if i >= 0:
            p = line[i:].split()
            if len(p) >= 2 + keylen:
                out[' '.join(p[2:2+keylen])] = (p[2+keylen:], ' '.join(p))
    return out
def compare(tag, keylen, h, g, tol=1e-6):
    diffs, checks = [], 0
    for key, (ht, hl) in h.items():
        if key not in g:
            diffs.append(f"{tag} {key}: missing in guest"); continue
        gt, gl = g[key]
        if len(ht) != len(gt):
            diffs.append(f"{tag} {key}: token count H={hl} G={gl}"); continue
        for a, b in zip(ht, gt):
            if '=' not in a and '=' not in b:
                if norm(a) != norm(b):
                    diffs.append(f"{tag} {key}: H={a} G={b}"); break
                continue
            av, bv = a.split('=', 1), b.split('=', 1)
            if len(av) != 2 or len(bv) != 2 or av[0] != bv[0]:
                diffs.append(f"{tag} {key}: H={hl} G={gl}"); break
            try:
                if abs(float(norm(av[1])) - float(norm(bv[1]))) > tol:
                    diffs.append(f"{tag} {key}: H={a} G={b}"); break
            except ValueError:
                if av[1] != bv[1] and not echo_splice(av[1], bv[1]):
                    diffs.append(f"{tag} {key}: H={a} G={b}"); break
        checks += 1
    report.write(f"{tag}: {checks} host facts checked, {len(diffs)} differences\n")
    for d in diffs: report.write("DIFF " + d + "\n")
    return diffs, checks

all_diffs, total = [], 0
d6cfg = [('D6 CUSTOM', 0), ('D6 AVAIL', 1), ('D6 ICC', 1),
         ('D6 TAG', 2), ('D6 TRCSUM', 2), ('D6 INIT', 1)]
for tag, kl in d6cfg:
    d, c = compare(tag, kl, facts(htext, tag, kl), facts(gtext, tag, kl))
    all_diffs += d; total += c
for tag in ('D2 SPACE', 'D2 COLOR', 'D2 SRGB', 'D2 CONV'):
    d, c = compare(tag, 1, facts(d2htext, tag, 1), facts(gtext, tag, 1), 1e-4)
    all_diffs += d; total += c
host_types = sum(1 for l in d2htext.splitlines()
                 if 'D2 TYPE ' in l and 'catalog->component' in l)
guest_types = sum(1 for l in gtext.splitlines()
                  if 'D2 TYPE ' in l and 'catalog->component' in l)
if guest_types < host_types:
    all_diffs.append(f"only {guest_types}/{host_types} system colors resolved")
else:
    total += host_types
report.write(f"checked {total} facts; {len(all_diffs)} differences\n")
for d in all_diffs: report.write("DIFF " + d + "\n")
report.close()
print(f"D6-colorgate: checked {total} host facts")
if all_diffs:
    for d in all_diffs[:30]: print("D6-colorgate: DIFF", d, file=sys.stderr)
    sys.exit(1)
PY

echo "D6-colorgate: PASS item1 (NSCustomColorSpace from NSGraphics.h)"
echo "D6-colorgate: PASS item2 (availableColorSpacesWithModel: names/order)"
echo "D6-colorgate: PASS item3 (ICCProfileData / initWithICCProfileData: facts)"
echo "D6-colorgate: PASS D2 regression probe (guest facts match host)"
echo "D6-colorgate: PASS (out=$OUT)"
