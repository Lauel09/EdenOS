#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd)
OUT=$ROOT/out/C37
STAGE=$OUT/hoststage
mkdir -p "$STAGE"
clang -arch arm64 -mmacosx-version-min=11.0 -Wl,-fixup_chains -o "$STAGE/base-chained" "$HERE/base.c"
clang -arch arm64 -mmacosx-version-min=11.0 -Wl,-no_fixup_chains -o "$STAGE/base-classic" "$HERE/base.c"
clang -arch arm64 -mmacosx-version-min=11.0 -o "$STAGE/C37-sysctl" "$HERE/sysctl.c"
python3 "$HERE/mutate.py" "$STAGE" "$STAGE"
rm -f "$STAGE/.unsignable"
for f in "$STAGE"/C37-*; do
  if ! codesign -s - -f "$f" >/dev/null 2>&1; then
    echo "SIGN-FAIL $(basename "$f")"
    basename "$f" >> "$STAGE/.unsignable"
  fi
done
cp "$HERE/run.sh" "$STAGE/run.sh"
cp "$HERE/C37-variants.txt" "$STAGE/C37-variants.txt"
chmod +x "$STAGE/run.sh"
sh "$STAGE/run.sh" "$OUT/hostwork" run > "$OUT/probe.host.txt" 2>&1
sh "$STAGE/run.sh" "$OUT/hostwork2" run > "$OUT/probe.host2.txt" 2>&1
grep 'cmp=verdict' "$OUT/probe.host.txt" > "$OUT/host-det1.txt"
grep 'cmp=verdict' "$OUT/probe.host2.txt" > "$OUT/host-det2.txt"
if ! diff "$OUT/host-det1.txt" "$OUT/host-det2.txt"; then
  echo "C37-build: host nondeterministic"; exit 1
fi
cp "$OUT/probe.host.txt" "$HERE/C37-probe.host.txt"
rm -f "$STAGE/C37-probe.host.txt"; cp "$HERE/C37-probe.host.txt" "$STAGE/C37-probe.host.txt"
tar cf "$OUT/C37-stage.tar" -C "$STAGE" .
shasum -a 256 "$OUT/C37-stage.tar"
echo "C37-build: OK"
