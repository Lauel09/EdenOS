#!/bin/sh
# C1 item 1 gate: named/system colors come from the .clr catalogs and the
# in-process NSColor fallback table is gone.
#
# Host: compile C1-colorprobe.m against the host SDK and run it on the Mac.
# Guest: rebuild AppKit (C1-build-appkit.sh), cross-build the same probe,
# boot it and compare the reported catalog names.  Component values are
# recorded from both sides (the staged catalogs are Apple's, but a different
# macOS vintage than the host, so exact RGB equality is not expected).
#
# Usage: sh tools/tests/C1-colorgate.sh [out/C1-color-1]
# Takes/releases a shared bootslot via A1-runboot.sh; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/C1-color-1}
NAME=$(basename "$OUT")
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$OUT" "$TMP/C1"
fail() { echo "C1-colorgate: FAIL: $*" >&2; exit 1; }

# --- static: no fallback table remains in the ravyn NSColor source ----------
if grep -q '_aquaSystemColorForName\|AquaSystemColor\|NSColor fallback' \
      "$ROOT/Frameworks/AppKit/NSColor.subproj/NSColor.m"; then
    fail "in-process NSColor fallback still present"
fi

# --- host probe (public AppKit API, no closed binary inspected) ------------
HOSTSDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
clang -w -mmacos-version-min=10.15 -isysroot "$HOSTSDK" -framework Cocoa \
      -o "$TMP/C1/colorprobe-host" "$ROOT/tools/tests/C1-colorprobe.m"
"$TMP/C1/colorprobe-host" > "$OUT/host-color.txt" 2>&1
host_lists=$(grep '^C1 LISTS ' "$OUT/host-color.txt" | sed 's/^C1 LISTS //' || true)
[ -n "$host_lists" ] || fail "host probe printed no availableColorLists names"
case ",$host_lists," in
  *,System,*) ;;
  *) fail "host availableColorLists lacks System: $host_lists" ;;
esac
host_comp=$(grep '^C1 controlColor r=' "$OUT/host-color.txt" || true)
[ -n "$host_comp" ] || fail "host probe printed no controlColor components"

# --- guest build + foreground boot ----------------------------------------
sh "$ROOT/tools/tests/C1-build-appkit.sh"
sh "$ROOT/tools/tests/C1-build-colorprobe.sh"

MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --fast --no-build \
    --serial-input "$ROOT/tools/tests/C1-color-serial.txt" \
    --stop-on "C1COLOR-DONE-$((6*42))" \
    --secs "${C1_SECS:-700}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'C1COLOR-BEGIN' "$log" || fail "guest never reached single-user shell"

# Serial echo can interleave with the next echoed command; never anchor '^'.
guest_lists=$(grep -a -o 'C1 LISTS [A-Za-z,]*' "$log" | tail -1 | sed 's/^C1 LISTS //' || true)
[ -n "$guest_lists" ] || fail "guest probe printed no availableColorLists names"
# The guest must enumerate exactly the catalog files B4 staged.
staged=$(cd "$ROOT/SystemLibrary/Colors" && ls *.clr 2>/dev/null | sed 's/\.clr$//' | sort | paste -sd, - || true)
guest_sorted=$(printf '%s' "$guest_lists" | tr ',' '\n' | sort | paste -sd, - || true)
echo "host lists : $host_lists" > "$OUT/color-compare.txt"
echo "guest lists: $guest_lists" >> "$OUT/color-compare.txt"
echo "staged     : $staged" >> "$OUT/color-compare.txt"
[ "$guest_sorted" = "$staged" ] || \
    fail "guest availableColorLists ($guest_sorted) != staged catalogs ($staged)"
case ",$guest_lists," in
  *,System,*) ;;
  *) fail "guest availableColorLists lacks the System catalog: $guest_lists" ;;
esac

guest_comp=$(grep -a -o 'C1 controlColor r=[0-9.]* g=[0-9.]* b=[0-9.]* a=[0-9.]*' "$log" | tail -1 || true)
[ -n "$guest_comp" ] || fail "guest probe printed no controlColor components"
# Ground truth: the component values decoded from Apple's staged System.clr.
expected=$(/usr/bin/python3 - "$ROOT/SystemLibrary/Colors/System.clr" <<'PY'
import plistlib, sys
p = plistlib.load(open(sys.argv[1], 'rb')); objs = p['$objects']
def d(u):
    return objs[u['CF$UID']] if isinstance(u, dict) and set(u) == {'CF$UID'} else u
keys = [d(x) for x in d(p['$top']['NSKeys'])['NS.objects']]
colors = [d(x) for x in d(p['$top']['NSColors'])['NS.objects']]
c = colors[keys.index('controlColor')]
while c.get('NSColorSpace') == 6:            # catalog alias
    c = d(c['NSColor'])
print(' '.join(c['NSRGB'].decode().split()))
PY
)
[ -n "$expected" ] || fail "could not decode controlColor from System.clr"
echo "host controlColor: $host_comp" >> "$OUT/color-compare.txt"
echo "guest controlColor: $guest_comp" >> "$OUT/color-compare.txt"
echo "catalog controlColor (System.clr): $expected" >> "$OUT/color-compare.txt"
/usr/bin/python3 - "$expected" "$guest_comp" <<'PY'
import re, sys
want = [float(x) for x in sys.argv[1].split()]
got = [float(x) for x in re.findall(r'[rgba]=([+-]?[0-9.]+)', sys.argv[2])]
if len(got) != 4:
    sys.exit("C1-colorgate: FAIL: could not parse guest components")
if any(abs(a - b) > 0.02 for a, b in zip(got, want)):
    sys.exit("C1-colorgate: FAIL: guest controlColor %s != catalog %s "
             "(in-process fallback linked?)" % (got, want))
print("C1-colorgate: guest controlColor matches System.clr catalog values")
PY

if grep -a -q '\*\*\* Unknown color catalog' "$log"; then
    fail "guest logged an unknown color catalog (catalog not loaded)"
fi

echo "C1-colorgate: PASS catalog colors ($guest_comp); lists=$guest_lists"
echo "C1-colorgate: PASS (out=$OUT; host values in $OUT/host-color.txt)"
