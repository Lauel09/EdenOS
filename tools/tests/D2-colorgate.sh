#!/bin/sh
# D2 gate: NSColorSpace properties, standard colors, colorUsingColorSpace:
# conversions and system colors must match the host Mac exactly (tolerance
# 1e-4 on numeric components).  Clean room: SDK headers + host behavior probe.
#
# Usage: sh tools/tests/D2-colorgate.sh [out/D2-color-N]
# Runs the guest boot in the FOREGROUND via C1-runboot.sh (bootslot managed).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D2-color-1}
NAME=$(basename "$OUT")
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
HOSTSDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
mkdir -p "$OUT" "$TMP/D2"
fail() { echo "D2-colorgate: FAIL: $*" >&2; exit 1; }

# --- static: non-Apple color methods are gone -----------------------------
if grep -qE '^\+\(NSColor \*\)(tealColor|indigoColor|pinkColor)' \
      "$ROOT/Frameworks/AppKit/NSColor.subproj/NSColor.m"; then
    fail "non-Apple tealColor/indigoColor/pinkColor still present"
fi

# --- host behavior probe --------------------------------------------------
clang -w -mmacos-version-min=10.15 -isysroot "$HOSTSDK" -framework Cocoa \
      -o "$TMP/D2/colorprobe-host" "$ROOT/tools/tests/D2-colorprobe.m"
"$TMP/D2/colorprobe-host" > "$OUT-host.txt" 2>&1 || fail "host probe crashed"
grep -a -q '^D2 PROBE DONE' "$OUT-host.txt" || fail "host probe incomplete"
cp -f "$OUT-host.txt" "$ROOT/tools/tests/D2-host-values.txt"

# --- guest build + foreground boot ---------------------------------------
sh "$ROOT/tools/tests/D2-build-appkit.sh" > "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest AppKit build"; }
sh "$ROOT/tools/tests/D2-build-colorprobe.sh" >> "$OUT-build.log" 2>&1 || {
    tail -40 "$OUT-build.log" >&2; fail "guest probe build"; }

[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f /Users/ariya/Documents/ravyn-os-test/ravynos/tools/bootloader/BOOTX64.EFI \
          "$ROOT/tools/bootloader/BOOTX64.EFI"

sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$ROOT/tools/tests/D2-color-serial.txt" \
    --stop-on "D2COLOR-DONE-$((6*43))" --secs "${D2_SECS:-900}" --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'D2COLOR-BEGIN' "$log" || fail "guest never reached single-user shell"
grep -a -q 'D2COLOR-RC=0' "$log" || fail "guest probe exited nonzero"

# --- compare every D2 fact, guest vs host --------------------------------
/usr/bin/python3 - "$OUT-host.txt" "$log" "$OUT/guest-vs-host.txt" <<'PY'
import sys, io, re
def norm(s):
    # QEMU serial echo can splice a character into a number ("0..847059").
    return re.sub(r'\.{2,}', '.', s)
htext = open(sys.argv[1]).read()
gtext = open(sys.argv[2], errors='replace').read()
report = open(sys.argv[3], 'w')
def facts(text, tag):
    out = {}
    for line in text.splitlines():
        line = line.strip().replace('\r', '')
        # Serial echo can splice "ech" before a fact; never anchor at ^.
        i = line.find(tag + ' ')
        if i >= 0:
            p = line[i:].split()
            if len(p) >= 3:
                out[p[2]] = (p[3:], ' '.join(p))
    return out
diffs = []
checks = 0
for tag in ('D2 SPACE', 'D2 COLOR', 'D2 SRGB', 'D2 CONV'):
    h, g = facts(htext, tag), facts(gtext, tag)
    report.write(f"{tag}: host {len(h)} facts, guest {len(g)} facts\n")
    for key, (ht, hl) in h.items():
        if key not in g:
            diffs.append(f"{tag} {key}: missing in guest"); continue
        gt, gl = g[key]
        if len(ht) != len(gt):
            diffs.append(f"{tag} {key}: token count H={hl} G={gl}"); continue
        for a, b in zip(ht, gt):
            av, bv = a.split('=', 1), b.split('=', 1)
            if len(av) != 2 or len(bv) != 2 or av[0] != bv[0]:
                diffs.append(f"{tag} {key}: H={hl} G={gl}"); break
            try:
                if abs(float(norm(av[1])) - float(norm(bv[1]))) > 1e-4:
                    diffs.append(f"{tag} {key}: H={a} G={b}"); break
            except ValueError:
                if av[1] != bv[1]:
                    diffs.append(f"{tag} {key}: H={a} G={b}"); break
        checks += 1
# dynamic system colors must resolve to component-based colors
# Exact values are checked per key above; here just require that every
# dynamic system color resolved from catalog to a component color (serial
# echo can corrupt individual characters in a key, so compare counts).
host_types = sum(1 for l in htext.splitlines()
                 if 'D2 TYPE ' in l and 'catalog->component' in l)
guest_types = sum(1 for l in gtext.splitlines()
                  if 'D2 TYPE ' in l and 'catalog->component' in l)
if guest_types < host_types:
    diffs.append("only %d/%d system colors resolved catalog->component" %
                 (guest_types, host_types))
else:
    checks += host_types
report.write("checked %d facts; %d differences\n" % (checks, len(diffs)))
for d in diffs:
    report.write("DIFF " + d + "\n")
report.close()
print("D2-colorgate: checked %d host facts" % checks)
if diffs:
    for d in diffs[:20]:
        print("D2-colorgate: DIFF", d, file=sys.stderr)
    sys.exit(1)
PY

echo "D2-colorgate: PASS (all guest color facts match host; out=$OUT)"
