#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F42
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=$EDEN/build/sysroot-F42
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f42" "$EDEN/out/F42"
clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/out/F42/F42-formatters-host" "$WT/tools/tests/F42-probe/formatters.m" 2>"$EDEN/out/F42/host-fmt.log"
"$EDEN/out/F42/F42-formatters-host" -AppleLocale en_US -AppleLanguages '(en)' > "$EDEN/out/F42/F42-formatters.host.txt" 2>&1
diff -u "$WT/tools/tests/F42-probe/formatters.host.txt" "$EDEN/out/F42/F42-formatters.host.txt" > "$EDEN/out/F42/host-diff.txt" || {
    echo "HOST GOLDEN MISMATCH"; head -n 30 "$EDEN/out/F42/host-diff.txt"; exit 1; }
echo "HOSTOK F42-formatters"
clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/out/F42/F42-measfmt-host" "$WT/tools/tests/F42-probe/measfmt.m" 2>"$EDEN/out/F42/host-meas.log"
"$EDEN/out/F42/F42-measfmt-host" -AppleLocale en_US -AppleLanguages '(en)' > "$EDEN/out/F42/F42-measfmt.host.txt" 2>&1
diff -u "$WT/tools/tests/F42-probe/measfmt.host.txt" "$EDEN/out/F42/F42-measfmt.host.txt" > "$EDEN/out/F42/host-meas-diff.txt" || {
    echo "HOST GOLDEN MISMATCH measfmt"; head -n 30 "$EDEN/out/F42/host-meas-diff.txt"; exit 1; }
echo "HOSTOK F42-measfmt"
clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/out/F42/F42-person-host" "$WT/tools/tests/F42-probe/person.m" 2>"$EDEN/out/F42/host-person.log"
"$EDEN/out/F42/F42-person-host" -AppleLocale en_US -AppleLanguages '(en)' > "$EDEN/out/F42/F42-person.host.txt" 2>&1
diff -u "$WT/tools/tests/F42-probe/person.host.txt" "$EDEN/out/F42/F42-person.host.txt" > "$EDEN/out/F42/host-person-diff.txt" || {
    echo "HOST GOLDEN MISMATCH person"; head -n 30 "$EDEN/out/F42/host-person-diff.txt"; exit 1; }
echo "HOSTOK F42-person"
clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/out/F42/F42-ordered-host" "$WT/tools/tests/F42-probe/ordered.m" 2>"$EDEN/out/F42/host-ordered.log"
"$EDEN/out/F42/F42-ordered-host" > "$EDEN/out/F42/F42-ordered.host.txt" 2>&1
diff -u "$WT/tools/tests/F42-probe/ordered.host.txt" "$EDEN/out/F42/F42-ordered.host.txt" > "$EDEN/out/F42/host-ordered-diff.txt" || {
    echo "HOST GOLDEN MISMATCH ordered"; head -n 30 "$EDEN/out/F42/host-ordered-diff.txt"; exit 1; }
echo "HOSTOK F42-ordered"
clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/out/F42/F42-morphology-host" "$WT/tools/tests/F42-probe/morphology.m" 2>"$EDEN/out/F42/host-morphology.log"
"$EDEN/out/F42/F42-morphology-host" -AppleLocale en_US -AppleLanguages '(en)' > "$EDEN/out/F42/F42-morphology.host.txt" 2>&1
diff -u "$WT/tools/tests/F42-probe/morphology.host.txt" "$EDEN/out/F42/F42-morphology.host.txt" > "$EDEN/out/F42/host-morphology-diff.txt" || {
    echo "HOST GOLDEN MISMATCH morphology"; head -n 30 "$EDEN/out/F42/host-morphology-diff.txt"; exit 1; }
echo "HOSTOK F42-morphology"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
    -o "$SYSROOT/usr/local/bin/F42-formatters" "$WT/tools/tests/F42-probe/formatters.m" \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation \
    2>"$EDEN/out/F42/guest-fmt.log"
echo "GUESTOK F42-formatters"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
    -o "$SYSROOT/usr/local/bin/F42-measfmt" "$WT/tools/tests/F42-probe/measfmt.m" \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation \
    2>"$EDEN/out/F42/guest-meas.log"
echo "GUESTOK F42-measfmt"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
    -o "$SYSROOT/usr/local/bin/F42-person" "$WT/tools/tests/F42-probe/person.m" \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation \
    2>"$EDEN/out/F42/guest-person.log"
echo "GUESTOK F42-person"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
    -o "$SYSROOT/usr/local/bin/F42-ordered" "$WT/tools/tests/F42-probe/ordered.m" \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation \
    2>"$EDEN/out/F42/guest-ordered.log"
echo "GUESTOK F42-ordered"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
    -o "$SYSROOT/usr/local/bin/F42-morphology" "$WT/tools/tests/F42-probe/morphology.m" \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation \
    2>"$EDEN/out/F42/guest-morphology.log"
echo "GUESTOK F42-morphology"
cp "$WT/tools/tests/F42-probe/formatters.host.txt" "$SYSROOT/usr/local/share/f42/F42-formatters.host.txt"
cp "$WT/tools/tests/F42-probe/measfmt.host.txt" "$SYSROOT/usr/local/share/f42/F42-measfmt.host.txt"
cp "$WT/tools/tests/F42-probe/F42-gate.sh" "$SYSROOT/usr/local/bin/F42-gate"
cp "$WT/tools/tests/F42-probe/F42-meas-gate.sh" "$SYSROOT/usr/local/bin/F42-meas-gate"
cp "$WT/tools/tests/F42-probe/person.host.txt" "$SYSROOT/usr/local/share/f42/F42-person.host.txt"
cp "$WT/tools/tests/F42-probe/F42-person-gate.sh" "$SYSROOT/usr/local/bin/F42-person-gate"
cp "$WT/tools/tests/F42-probe/ordered.host.txt" "$SYSROOT/usr/local/share/f42/F42-ordered.host.txt"
cp "$WT/tools/tests/F42-probe/F42-ordered-gate.sh" "$SYSROOT/usr/local/bin/F42-ordered-gate"
cp "$WT/tools/tests/F42-probe/morphology.host.txt" "$SYSROOT/usr/local/share/f42/F42-morphology.host.txt"
cp "$WT/tools/tests/F42-probe/F42-morphology-gate.sh" "$SYSROOT/usr/local/bin/F42-morphology-gate"
chmod +x "$SYSROOT/usr/local/bin/F42-gate" "$SYSROOT/usr/local/bin/F42-formatters" \
         "$SYSROOT/usr/local/bin/F42-meas-gate" "$SYSROOT/usr/local/bin/F42-measfmt" \
         "$SYSROOT/usr/local/bin/F42-person-gate" "$SYSROOT/usr/local/bin/F42-person" \
         "$SYSROOT/usr/local/bin/F42-ordered-gate" "$SYSROOT/usr/local/bin/F42-ordered" \
         "$SYSROOT/usr/local/bin/F42-morphology-gate" "$SYSROOT/usr/local/bin/F42-morphology"
for f in System/Library/Frameworks/Foundation.framework/Versions/C/Foundation usr/local/bin/F42-formatters usr/local/share/f42/F42-formatters.host.txt usr/local/bin/F42-gate usr/local/bin/F42-measfmt usr/local/share/f42/F42-measfmt.host.txt usr/local/bin/F42-meas-gate usr/local/bin/F42-person usr/local/share/f42/F42-person.host.txt usr/local/bin/F42-person-gate usr/local/bin/F42-ordered usr/local/share/f42/F42-ordered.host.txt usr/local/bin/F42-ordered-gate usr/local/bin/F42-morphology usr/local/share/f42/F42-morphology.host.txt usr/local/bin/F42-morphology-gate; do
    printf '%s %s\n' "$f" "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
echo "STAGED into $SYSROOT"
