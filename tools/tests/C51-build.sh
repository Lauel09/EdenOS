#!/bin/sh
# C51 corpus + host golden. Builds the Mach-O fixture corpus, runs the probe on
# the host twice (determinism), commits tools/tests/C51-probe.host.txt.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=$ROOT/out/C51/corpus
CLANG="xcrun clang"
CFLAGS="-O0 -g0 -fPIC -mmacosx-version-min=11.0"
rm -rf "$OUT"
mkdir -p "$OUT/sub" "$OUT/sub2"
cd "$OUT"

$CLANG $CFLAGS -dynamiclib -install_name @loader_path/libdep.dylib -o libdep.dylib "$HERE/C51-libdep.c"
$CLANG $CFLAGS -arch arm64e -dynamiclib -install_name @loader_path/libdep-e.dylib -o libdep-e.dylib "$HERE/C51-libdep.c"

for m in 11 12 13 14 15 26; do
    $CLANG $CFLAGS -mmacosx-version-min=$m.0 -dynamiclib -install_name @loader_path/good-arm64-$m.dylib -Wl,-undefined,dynamic_lookup -Wl,-fixup_chains -L. -ldep -o good-arm64-$m.dylib "$HERE/C51-libdata.c"
done
$CLANG $CFLAGS -arch arm64e -dynamiclib -install_name @loader_path/good-arm64e-11.dylib -Wl,-undefined,dynamic_lookup -Wl,-fixup_chains -L. -ldep-e -o good-arm64e-11.dylib "$HERE/C51-libdata.c"
$CLANG $CFLAGS -mmacosx-version-min=26.0 -arch arm64e -dynamiclib -install_name @loader_path/good-arm64e-26.dylib -Wl,-undefined,dynamic_lookup -Wl,-fixup_chains -L. -ldep-e -o good-arm64e-26.dylib "$HERE/C51-libdata.c"
$CLANG $CFLAGS -dynamiclib -install_name @loader_path/good-classic.dylib -Wl,-undefined,dynamic_lookup -Wl,-no_fixup_chains -L. -ldep -o good-classic.dylib "$HERE/C51-libdata.c"
$CLANG $CFLAGS -dynamiclib -install_name @loader_path/base.dylib -Wl,-fixup_chains -L. -ldep -o base.dylib "$HERE/C51-libbase.c"
$CLANG $CFLAGS -dynamiclib -install_name @loader_path/good-weak.dylib -Wl,-undefined,dynamic_lookup -Wl,-fixup_chains -L. -ldep -o good-weak.dylib "$HERE/C51-libdata.c"
$CLANG $CFLAGS -dynamiclib -install_name @loader_path/good-reexport.dylib -Wl,-fixup_chains -Wl,-reexport_library,libdep.dylib -o good-reexport.dylib "$HERE/C51-libreexport.c"

$CLANG $CFLAGS -dynamiclib -install_name @rpath/librp.dylib -Wl,-undefined,dynamic_lookup -Wl,-fixup_chains -L. -ldep -o sub/librp.dylib "$HERE/C51-librp.c"
cp libdep.dylib sub/
$CLANG $CFLAGS -dynamiclib -install_name @rpath/librp2.dylib -Wl,-undefined,dynamic_lookup -Wl,-fixup_chains -L. -ldep -o sub2/librp2.dylib "$HERE/C51-librp.c"
cp libdep.dylib sub2/

$CLANG $CFLAGS -o C51probe "$HERE/C51-main.c" -Wl,-fixup_chains -Wl,-rpath,@loader_path/sub2

cp good-arm64-11.dylib good-unsigned.dylib
codesign --remove-signature good-unsigned.dylib
cp good-arm64-11.dylib good-modified.dylib
perl -pi -e 's/C51-MOD-OK/C51-MOD-OL/' good-modified.dylib

python3 "$HERE/C51-mkcorpus.py" base.dylib .
for f in bad-*.dylib chained-*.dylib codesig-*.dylib dylib-name-bad.dylib minos-99.dylib platform-*.dylib segment-*.dylib truncated.dylib; do
    [ -f "$f" ] || continue
    codesign -s - -f "$f" >/dev/null 2>&1 || echo "C51-build: unsigned variant $f"
done

chmod +x C51probe
./C51probe "$OUT" > "$ROOT/out/C51/probe.host.1.txt" 2>&1 || true
./C51probe "$OUT" > "$ROOT/out/C51/probe.host.2.txt" 2>&1 || true
if ! diff "$ROOT/out/C51/probe.host.1.txt" "$ROOT/out/C51/probe.host.2.txt" > "$ROOT/out/C51/host-determinism.diff"; then
    echo "C51-build: host nondeterministic, see out/C51/host-determinism.diff"
    head -20 "$ROOT/out/C51/host-determinism.diff"
    exit 1
fi
cp "$ROOT/out/C51/probe.host.1.txt" "$HERE/C51-probe.host.txt"

tar -cf "$ROOT/out/C51/corpus.tar" -C "$OUT" .
shasum -a 256 "$ROOT/out/C51/corpus.tar" "$OUT/C51probe" | sed "s|$ROOT/out/C51/||"
echo "C51-build: OK lines=$(wc -l < "$HERE/C51-probe.host.txt")"
