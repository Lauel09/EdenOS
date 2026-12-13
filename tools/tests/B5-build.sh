#!/bin/sh
set -eu
cd "$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"
OUT=out/B5
BUILD=${ROOT_BINARY_DIR:-$PWD/../build}
SDK=${RAVYN_SDKROOT:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
CC=$TC/usr/bin/clang
CLT=/Library/Developer/CommandLineTools/usr
mkdir -p "$OUT/prefix/bin" "$OUT/prefix/lib" "$OUT/bin" "$OUT/lib"

clang -arch arm64 -dynamiclib -o "$OUT/prefix/lib/libhello.dylib" \
    tools/tests/B5-libhello.c -install_name @rpath/libhello.dylib
clang -arch arm64 -o "$OUT/prefix/bin/hello" tools/tests/B5-hello.c \
    -L"$OUT/prefix/lib" -lhello -Wl,-rpath,@loader_path/../lib

cat "$CLT/bin/otool-classic" > "$OUT/bin/otool"
cat "$CLT/bin/install_name_tool" > "$OUT/bin/install_name_tool"
cat "$CLT/lib/libcodedirectory.dylib" > "$OUT/lib/libcodedirectory.dylib"
chmod 755 "$OUT/bin/otool" "$OUT/bin/install_name_tool" "$OUT/lib/libcodedirectory.dylib"
cat /usr/bin/sw_vers > "$OUT/sw_vers"
chmod 755 "$OUT/sw_vers"
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -O2 -Wall \
    -o "$OUT/bin/codesign" tools/tests/B5-codesign.c
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -O2 -Wall \
    -o "$OUT/bin/B5hostinfo" tools/tests/B5-hostinfo.c
"$TC/usr/bin/clang++" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall \
    -o "$OUT/bin/B5cxx0" tools/tests/B5-cxx0.cpp
"$TC/usr/bin/clang++" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall \
    -o "$OUT/bin/B5cxx1" tools/tests/B5-cxx1.cpp
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall \
    -o "$OUT/bin/B5dlopen" tools/tests/B5-dlopen.c
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall \
    -o "$OUT/bin/B5dyldapi" tools/tests/B5-dyldapi.c
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall \
    -o "$OUT/bin/B5ttp" tools/tests/B5-ttp.c
"$CC" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall -dynamiclib \
    -o "$OUT/lib/B5trace.dylib" tools/tests/B5-trace.c
rm -rf "$OUT/portable-ruby-4.0.10"
cp -cR /opt/homebrew/Library/Homebrew/vendor/portable-ruby/4.0.10 "$OUT/portable-ruby-4.0.10"

echo "B5-build: artifacts under $OUT"
for f in "$OUT/bin/otool" "$OUT/bin/install_name_tool" \
         "$OUT/lib/libcodedirectory.dylib" "$OUT/bin/codesign" "$OUT/bin/B5hostinfo" \
         "$OUT/bin/B5cxx0" "$OUT/bin/B5cxx1" "$OUT/bin/B5dlopen" \
         "$OUT/bin/B5dyldapi" "$OUT/bin/B5ttp" "$OUT/lib/B5trace.dylib" \
         "$OUT/sw_vers" \
         "$OUT/prefix/bin/hello" "$OUT/prefix/lib/libhello.dylib" \
         "$OUT/portable-ruby-4.0.10/bin/ruby"; do
    shasum -a 256 "$f"
done
