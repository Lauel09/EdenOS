#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd)
OUT=${1:-$ROOT/out/C20/loader-matrix}
SDK=$(xcrun --show-sdk-path)
CLANG="xcrun clang"
case "$OUT" in /*) ;; *) OUT="$PWD/$OUT" ;; esac
mkdir -p "$OUT/bin/variants" "$OUT/bin/dlvars"
cd "$HERE"
BASE="-arch arm64 -isysroot $SDK -O1 -g0 -Wall -Wno-unused-parameter -Wno-deprecated-declarations"
$CLANG $BASE -mmacosx-version-min=13.0 -dynamiclib -install_name @rpath/libclassic.dylib -Wl,-no_fixup_chains -o "$OUT/bin/libclassic.dylib" libclassic.c
$CLANG $BASE -mmacosx-version-min=13.0 -dynamiclib -install_name @rpath/libchained.dylib -Wl,-fixup_chains -o "$OUT/bin/libchained.dylib" libchained.c
$CLANG $BASE -mmacosx-version-min=13.0 -dynamiclib -install_name @rpath/libdup1.dylib -o "$OUT/bin/libdup1.dylib" libdup1.c
$CLANG $BASE -mmacosx-version-min=13.0 -dynamiclib -install_name @rpath/libdup2.dylib -o "$OUT/bin/libdup2.dylib" libdup2.c
$CLANG $BASE -mmacosx-version-min=13.0 -dynamiclib -install_name @rpath/libdlchain.dylib -Wl,-fixup_chains -o "$OUT/bin/libdlchain.dylib" libdlchain.c
$CLANG $BASE -mmacosx-version-min=13.0 -dynamiclib -install_name @rpath/libdlclass.dylib -Wl,-no_fixup_chains -o "$OUT/bin/libdlclass.dylib" libdlclass.c
$CLANG $BASE -mmacosx-version-min=13.0 -dynamiclib -install_name @rpath/libdlvar.dylib -Wl,-fixup_chains -o "$OUT/bin/libdlvar.dylib" libdlvar.c
codesign -f -s - "$OUT/bin/libdlvar.dylib"
SYMOFF=$(nm "$OUT/bin/libdlvar.dylib" | awk '/_dlvar_value$/{print $1}')
python3 "$HERE/../codesign-parity/makevariants.py" "$OUT/bin/libdlvar.dylib" "$OUT/bin/dlvars" "$SYMOFF"
rm -f "$OUT/bin/libdlvar.dylib"
$CLANG $BASE -mmacosx-version-min=13.0 -o "$OUT/bin/varbase" varbase.c
codesign -f -s - "$OUT/bin/varbase"
SYMOFF=$(nm "$OUT/bin/varbase" | awk '/_c20_target$/{print $1}')
python3 "$HERE/../codesign-parity/makevariants.py" "$OUT/bin/varbase" "$OUT/bin/variants" "$SYMOFF"
chmod +x "$OUT/bin/variants/"*
rm -f "$OUT/bin/varbase"
head -c 65536 /dev/zero | tr '\0' 'A' > "$OUT/bin/textfile"
for m in 11 12 13 14 15 26 27; do
  for cf in chained classic; do
    if [ "$cf" = chained ]; then FF=-fixup_chains; else FF=-no_fixup_chains; fi
    EXTRA=""
    if [ "$m" = 13 ] && [ "$cf" = chained ]; then EXTRA="-L$OUT/bin -ldup1 -ldup2"; fi
    $CLANG $BASE -mmacosx-version-min=$m.0 -o "$OUT/bin/lcprobe-m$m-$cf" lcprobe.c -Wl,$FF -Wl,-undefined,dynamic_lookup -Wl,-rpath,@executable_path -L"$OUT/bin" -lclassic -lchained $EXTRA
  done
done
$CLANG $BASE -mmacosx-version-min=13.0 -o "$OUT/bin/lcprobe-flat" lcprobe.c -Wl,-flat_namespace -Wl,-undefined,dynamic_lookup -Wl,-rpath,@executable_path -L"$OUT/bin" -lclassic -lchained -ldup1 -ldup2
cp "$HERE/run.sh" "$OUT/run.sh"
echo "build.sh: probe built in $OUT"
