#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=$ROOT/out/C28
STAGE=$OUT/hoststage
mkdir -p "$STAGE" "$OUT/hostwork"
RP='@loader_path'
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -fPIC -dynamiclib -o "$STAGE/libC28a.dylib" "$HERE/C28-libA.c" -Wl,-install_name,"$RP/libC28a.dylib" -Wl,-fixup_chains -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=10.15 -fPIC -dynamiclib -o "$STAGE/libC28ac.dylib" "$HERE/C28-libAc.c" -Wl,-install_name,"$RP/libC28ac.dylib" -Wl,-no_fixup_chains -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0 || clang -O2 -std=gnu17 -Wall -mmacosx-version-min=10.15 -fPIC -dynamiclib -o "$STAGE/libC28ac.dylib" "$HERE/C28-libAc.c" -Wl,-install_name,"$RP/libC28ac.dylib" -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -fPIC -dynamiclib -o "$STAGE/libC28b.dylib" "$HERE/C28-libB.c" -L"$STAGE" -lC28a -Wl,-install_name,"$RP/libC28b.dylib" -Wl,-reexport_library,"$STAGE/libC28a.dylib" -Wl,-fixup_chains -Wl,-rpath,"$RP" -Wl,-fixup_chains -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -fPIC -dynamiclib -o "$STAGE/libC28weak.dylib" "$HERE/C28-libWeak.c" -Wl,-install_name,"$RP/libC28weak.dylib" -Wl,-fixup_chains -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -fPIC -dynamiclib -o "$STAGE/libC28int.dylib" "$HERE/C28-libInt.c" -Wl,-install_name,"$RP/libC28int.dylib" -Wl,-flat_namespace -Wl,-undefined,dynamic_lookup -Wl,-fixup_chains -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -fPIC -dynamiclib -o "$STAGE/libC28up.dylib" "$HERE/C28-libUp.c" -L"$STAGE" -lC28a -Wl,-install_name,"$RP/libC28up.dylib" -Wl,-fixup_chains -Wl,-rpath,"$RP" -Wl,-fixup_chains -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -fPIC -dynamiclib -o "$STAGE/libC28up2.dylib" "$HERE/C28-libUp2.c" -Wl,-install_name,"$RP/libC28up2.dylib" -Wl,-fixup_chains -Wl,-upward_library,"$STAGE/libC28a.dylib" -Wl,-current_version,1.0 -Wl,-compatibility_version,1.0
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -o "$STAGE/C28probe" "$HERE/C28-main.c" -L"$STAGE" -lC28a -lC28b -lC28weak -lC28int -Wl,-fixup_chains -Wl,-rpath,"$RP" -Wl,-fixup_chains -Wl,-export_dynamic
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=11.0 -o "$STAGE/C28paths" "$HERE/C28-paths.c" -Wl,-fixup_chains -Wl,-rpath,'@executable_path' -Wl,-fixup_chains -Wl,-rpath,"$RP"
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=10.15 -o "$STAGE/C28classic" "$HERE/C28-classic.c" -L"$STAGE" -lC28ac -Wl,-rpath,"$RP"
for spec in "1015 10.15" "11 11.0" "12 12.0" "13 13.0" "14 14.0" "15 15.0" "26 26.0"; do set -- $spec; clang -O2 -std=gnu17 -Wall -mmacosx-version-min=$2 -o "$STAGE/C28minos$1" "$HERE/C28-minos.c" || echo "BUILD-FAIL minos$1"; done
cp "$STAGE/C28minos11" "$STAGE/C28adhoc"; codesign -s - -f "$STAGE/C28adhoc" >/dev/null 2>&1 || true
cp "$STAGE/C28minos11" "$STAGE/C28unsigned"; codesign --remove-signature "$STAGE/C28unsigned" >/dev/null 2>&1 || true
cp "$STAGE/C28minos11" "$STAGE/C28modified"; perl -pi -e 's/MINOS-OK/MINOS-OL/g' "$STAGE/C28modified"
chmod +x "$STAGE"/C28* "$STAGE"/*.dylib
{
echo "== chained A =="; otool -l "$STAGE/libC28a.dylib" | grep -E "LC_DYLD_CHAINED_FIXUPS|LC_DYLD_INFO" || true
echo "== classic Ac =="; otool -l "$STAGE/libC28ac.dylib" | grep -E "LC_DYLD_CHAINED_FIXUPS|LC_DYLD_INFO" || true
echo "== B reexport =="; otool -L "$STAGE/libC28b.dylib" || true
echo "== minos cmds =="; for v in 1015 11 12 13 14 15 26; do echo "minos$v:"; otool -l "$STAGE/C28minos$v" 2>/dev/null | grep -A3 -E "LC_BUILD_VERSION|LC_VERSION_MIN_MACOSX" | head -8; done
echo "== sigs =="; for f in C28adhoc C28unsigned C28modified; do echo "$f:"; codesign -dv "$STAGE/$f" 2>&1 | head -4; done
} > "$OUT/macho-info.txt" 2>&1
sh "$HERE/C28-run.sh" host > "$OUT/probe.host.txt" 2>&1 || true
sh "$HERE/C28-run.sh" host > "$OUT/probe.host2.txt" 2>&1 || true
sed -E 's/[0-9]+ Killed/Killed/g' "$OUT/probe.host.txt" > "$OUT/probe.host.n1"; sed -E 's/[0-9]+ Killed/Killed/g' "$OUT/probe.host2.txt" > "$OUT/probe.host.n2"
if ! diff "$OUT/probe.host.n1" "$OUT/probe.host.n2" > "$OUT/host-determinism.diff" 2>&1; then echo "C28-build: host nondeterministic, see $OUT/host-determinism.diff"; cat "$OUT/host-determinism.diff"; exit 1; fi
mv "$OUT/probe.host.n1" "$OUT/probe.host.txt"
cp "$OUT/probe.host.txt" "$HERE/C28-probe.host.txt"
echo "C28-build: OK"
shasum -a 256 "$STAGE"/* | sed "s|$STAGE/||" > "$OUT/stage-shas.txt"
cat "$OUT/stage-shas.txt"
