#!/bin/sh
set -eu
cd "$(dirname "$0")"
ROOT=$(cd ../../.. && pwd)
OUT="$ROOT/out/W1"
mkdir -p "$OUT"
clang -fobjc-arc -o "$OUT/hello" hello.m -framework AppKit -framework Foundation -framework CoreGraphics -F/System/Library/PrivateFrameworks -framework SkyLight
codesign -s - -f --entitlements ent.plist "$OUT/hello"
clang -c -o "$OUT/interpose.o" interpose.c
clang -dynamiclib -o "$OUT/libskylight-interpose.dylib" "$OUT/interpose.o" -Wl,-undefined,dynamic_lookup
codesign -s - -f "$OUT/libskylight-interpose.dylib"
rm -f "$OUT/trace.txt"
perl -e 'alarm shift @ARGV; exec @ARGV' 30 env DYLD_INSERT_LIBRARIES="$OUT/libskylight-interpose.dylib" SKYLIGHT_TRACE="$OUT/trace.txt" "$OUT/hello" > "$OUT/hello.log" 2>&1 || echo "hello exit: $?" >> "$OUT/hello.log"
cp "$OUT/trace.txt" host-trace.txt 2>/dev/null || true
cp "$OUT/hello.log" host-hello.log 2>/dev/null || true
echo BUILD-RUN-DONE
