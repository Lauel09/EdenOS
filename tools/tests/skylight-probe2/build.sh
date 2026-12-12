#!/bin/sh
set -eu
cd "$(dirname "$0")"
ROOT=$(cd ../../.. && pwd)
OUT="$ROOT/out/W3"
mkdir -p "$OUT"
clang -fobjc-arc -o "$OUT/hello2" hello2.m -framework AppKit -framework Foundation -framework CoreGraphics -F/System/Library/PrivateFrameworks -framework SkyLight -Wl,-undefined,dynamic_lookup 2> "$OUT/build-hello.log" || { cat "$OUT/build-hello.log"; exit 1; }
codesign -s - -f --entitlements ent.plist "$OUT/hello2"
clang -c -o "$OUT/interpose2.o" interpose2.c 2> "$OUT/build-interpose.log" || { cat "$OUT/build-interpose.log"; exit 1; }
clang -dynamiclib -o "$OUT/libskylight-interpose2.dylib" "$OUT/interpose2.o" -Wl,-undefined,dynamic_lookup -framework CoreGraphics -F/System/Library/PrivateFrameworks -framework SkyLight 2>> "$OUT/build-interpose.log" || { cat "$OUT/build-interpose.log"; exit 1; }
codesign -s - -f "$OUT/libskylight-interpose2.dylib"
rm -f "$OUT/trace.txt" "$OUT/hello.log"
perl -e 'alarm shift @ARGV; exec @ARGV' 40 env DYLD_INSERT_LIBRARIES="$OUT/libskylight-interpose2.dylib" SKYLIGHT_TRACE="$OUT/trace.txt" "$OUT/hello2" > "$OUT/hello.log" 2>&1 || echo "hello exit: $?" >> "$OUT/hello.log"
cp "$OUT/trace.txt" host-trace.txt 2>/dev/null || true
cp "$OUT/hello.log" host-hello.log 2>/dev/null || true
echo BUILD-RUN-DONE
