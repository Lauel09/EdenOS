#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
SYSROOT=${GATE_SYSROOT:-$ROOT/../build/sysroot-arm64}
HOSTSDK=$(xcrun --show-sdk-path)
OUT=$ROOT/out/F13
mkdir -p "$OUT"
fail=0
for fw in ApplicationServices Cocoa CoreServices; do
    case $fw in
    ApplicationServices) bin=$SYSROOT/System/Library/Frameworks/$fw.framework/Versions/A/$fw ;;
    Cocoa) bin=$SYSROOT/System/Library/Frameworks/$fw.framework/Versions/A/$fw ;;
    CoreServices) bin=$SYSROOT/System/Library/Frameworks/$fw.framework/Versions/A/$fw ;;
    esac
    tbd=$HOSTSDK/System/Library/Frameworks/$fw.framework/$fw.tbd
    [ -f "$bin" ] || { echo "$fw: SKIP no binary"; fail=1; continue; }
    awk '/^---/{n++; next} n==1&&/^reexported-libraries:/{r=1; next} r&&/libraries:/{l=1} l{print; if ($0 ~ /\]/) exit}' "$tbd" \
        | grep -o "'/System/Library/Frameworks/[^']*'" | tr -d "'" | sort > "$OUT/$fw-tbd.txt"
    otool -l "$bin" | awk '/LC_REEXPORT_DYLIB/{r=1} r&&/name /{print $2; r=0}' | sort > "$OUT/$fw-actual.txt"
    sed 's|/AppKit.framework/Versions/[AC]/AppKit|/AppKit.framework/AppKit|' "$OUT/$fw-tbd.txt" | sort > "$OUT/$fw-tbd.norm"
    sed 's|/AppKit.framework/Versions/[AC]/AppKit|/AppKit.framework/AppKit|' "$OUT/$fw-actual.txt" | sort > "$OUT/$fw-actual.norm"
    missing=$(comm -23 "$OUT/$fw-tbd.norm" "$OUT/$fw-actual.norm" | tr '\n' ' ')
    extra=$(comm -13 "$OUT/$fw-tbd.norm" "$OUT/$fw-actual.norm" | tr '\n' ' ')
    unresolved=0
    while IFS= read -r lib; do
        [ -f "$SYSROOT$lib" ] || unresolved=$((unresolved + 1))
    done < "$OUT/$fw-actual.txt"
    nt=$(wc -l < "$OUT/$fw-tbd.txt" | tr -d ' ')
    na=$(wc -l < "$OUT/$fw-actual.txt" | tr -d ' ')
    printf '%s tbd=%s actual=%s unresolved=%s\n' "$fw" "$nt" "$na" "$unresolved"
    [ -n "$missing" ] && printf '%s missing=%s\n' "$fw" "$missing"
    [ -n "$extra" ] && printf '%s extra=%s\n' "$fw" "$extra"
    if [ -z "$missing" ] && [ -z "$extra" ] && [ "$unresolved" -eq 0 ]; then
        echo "$fw: PASS"
    else
        echo "$fw: FAIL"
        fail=1
    fi
done
exit $fail
