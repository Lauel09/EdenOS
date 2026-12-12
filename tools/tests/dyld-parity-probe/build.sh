#!/bin/sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
OUT=${1:-$ROOT/out/C7/dyld-parity}
SDK=$(xcrun --show-sdk-path)
CLANG="xcrun clang"
CFLAGS="-arch arm64 -isysroot $SDK -mmacosx-version-min=13.0 -O1 -g0 -Wall -Wno-unused-parameter -Wno-deprecated-declarations"
mkdir -p "$OUT/bin/frameworks" "$OUT/bin/deps" "$OUT/bin/reexport" "$OUT/weaklink"
cd "$HERE"

$CLANG $CFLAGS -dynamiclib -install_name @rpath/libinit1.dylib -Wl,-fixup_chains -o "$OUT/bin/libinit1.dylib" libinit1.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libinit2.dylib -Wl,-fixup_chains -o "$OUT/bin/libinit2.dylib" libinit2.c -L"$OUT/bin" -linit1
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libweak1.dylib -o "$OUT/bin/libweak1.dylib" libweak1.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libweak2.dylib -Wl,-fixup_chains -o "$OUT/bin/libweak2.dylib" libweak2.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libdup1.dylib -o "$OUT/bin/libdup1.dylib" libdup1.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libdup2.dylib -Wl,-no_fixup_chains -o "$OUT/bin/libdup2.dylib" libdup2.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libtlv.dylib -o "$OUT/bin/libtlv.dylib" libtlv.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libinterpose.dylib -Wl,-undefined,dynamic_lookup -o "$OUT/bin/libinterpose.dylib" libinterpose.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libweakonly.dylib -o "$OUT/weaklink/libweakonly.dylib" libweakonly.c
$CLANG -arch arm64e -isysroot "$SDK" -mmacosx-version-min=13.0 -O1 -g0 -dynamiclib -install_name @rpath/libarm64e.dylib -o "$OUT/bin/libarm64e.dylib" libarm64e.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libtarget.dylib -o "$OUT/bin/libtarget.dylib" libtarget.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/librp2.dylib -o "$OUT/bin/librp2.dylib" librp2.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/librp.dylib -o "$OUT/bin/frameworks/librp.dylib" librp.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libep.dylib -o "$OUT/bin/libep.dylib" libep.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/liblp.dylib -o "$OUT/bin/liblp.dylib" liblp.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libdep.dylib -o "$OUT/bin/deps/libdep.dylib" libdep.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libmid.dylib -Wl,-rpath,@loader_path/../deps -o "$OUT/bin/frameworks/libmid.dylib" libmid.c -L"$OUT/bin/deps" -ldep
$CLANG $CFLAGS -dynamiclib -install_name @rpath/librebase.dylib -o "$OUT/bin/reexport/librebase.dylib" librebase.c
$CLANG $CFLAGS -dynamiclib -install_name @rpath/libreexport.dylib -reexport_library "$OUT/bin/reexport/librebase.dylib" -o "$OUT/bin/reexport/libreexport.dylib" libreexport.c
$CLANG $CFLAGS -o "$OUT/bin/main" main.c -Wl,-fixup_chains -Wl,-rpath,@executable_path -Wl,-rpath,@executable_path/frameworks -Wl,-rpath,@executable_path/reexport -Wl,-undefined,dynamic_lookup -L"$OUT/bin" -linit2 -lweak1 -lweak2 -ldup1 -ldup2 -ltlv -L"$OUT/bin/reexport" -lreexport -lrp2 -ltarget -L"$OUT/weaklink" -Wl,-weak-lweakonly
$CLANG $CFLAGS -o "$OUT/bin/dyldapi" dyldapi.c -Wl,-fixup_chains -Wl,-rpath,@executable_path
cp "$HERE/run.sh" "$OUT/run.sh"
echo "build.sh: probes built in $OUT"
