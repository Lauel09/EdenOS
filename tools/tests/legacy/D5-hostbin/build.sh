#!/bin/sh
# D5-hostbin/build.sh -- build the D5 suite on the HOST with Apple's SDK and
# record each binary's host output beside the sources (committed as the probe
# expectation).  Never uses the ravyn SDK.  Binaries stay in bin/ (scratch,
# never committed); they are copied into the guest unchanged by stage.sh.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
BIN="$HERE/bin"
HOSTDIR="$HERE/host"
SDK=$(xcrun --show-sdk-path)
CC="xcrun clang"
BASE_NOARCH="-isysroot $SDK -mmacos-version-min=10.15 -O1 -w"
BASE="-arch x86_64 $BASE_NOARCH"
[ -d "$SDK" ] || { echo "D5-build: no SDK at $SDK" >&2; exit 1; }

mkdir -p "$BIN" "$HOSTDIR"
echo "D5-build: SDK=$SDK clang=$(xcrun clang --version | head -1)"
echo "D5-build: host arch $(uname -m), target x86_64 (Rosetta for host reference)"

built=0
while read -r name src def link; do
    case "$name" in ''|\#*) continue ;; esac
    s="$HERE/$src"
    flags=""
    case "$link" in
        CF) flags="-framework CoreFoundation" ;;
        FOUNDATION) flags="-fobjc-arc -framework Foundation -framework CoreFoundation -lobjc" ;;
        APPKIT) flags="-fobjc-arc -framework AppKit -framework Foundation -lobjc" ;;
        NONE) case "$src" in *.m) flags="-fobjc-arc -lobjc" ;; esac ;;
    esac
    dflag=""; [ "$def" = NONE ] || dflag="-D$def"
    # A weak-import symbol is undefined by design; tell ld64 to leave it for
    # dyld to bind to NULL rather than rejecting the link.
    [ "$def" = CASE_WEAK ] && flags="$flags -Wl,-U,_d5_symbol_that_does_not_exist"
    # shellcheck disable=SC2086
    if [ "$link" = FAT ]; then
        $CC -arch x86_64 -arch arm64 $BASE_NOARCH $dflag \
            -o "$BIN/$name" "$s" $flags || {
            echo "D5-build: FAIL compile $name" >&2; exit 1; }
    else
        $CC $BASE $dflag -o "$BIN/$name" "$s" $flags || {
            echo "D5-build: FAIL compile $name" >&2; exit 1; }
    fi

    # Host reference: run with a hard timeout (the AppKit app self-terminates)
    # and keep only D5P: lines, byte-for-byte as the gate will compare them.
    python3 - "$BIN/$name" "$HOSTDIR/$name.txt" <<'PY' || exit 1
import subprocess, sys
binp, outp = sys.argv[1:]
try:
    p = subprocess.run([binp], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=30)
    data = p.stdout
except subprocess.TimeoutExpired as e:
    data = e.stdout or b''
lines = [l.rstrip(b'\r\n') + b'\n' for l in data.splitlines()
         if l.lstrip().startswith(b'D5P:')]
open(outp, 'wb').write(b''.join(lines))
PY
    if [ "$link" = FAT ]; then
        case "$(lipo -archs "$BIN/$name")" in
            *x86_64*arm64*|*arm64*x86_64*) ;;
            *) echo "D5-build: FAIL $name is not universal" >&2; exit 1 ;;
        esac
    fi
    printf 'D5-build: %-16s %2s host-lines=%s\n' "$name" \
        "$(file -b "$BIN/$name" | awk '{print $1,$2,$3}')" \
        "$(wc -l < "$HOSTDIR/$name.txt" | tr -d ' ')"
    built=$((built + 1))
done < "$HERE/manifest.txt"

# The app bundle needs an Info.plist on the guest just as on the host.  This
# plist is authored here (not an Apple file) and generated at build time.
mkdir -p "$BIN/D5HostApp.app/Contents/MacOS"
cp -f "$BIN/d5_appkit" "$BIN/D5HostApp.app/Contents/MacOS/D5HostApp"
cat > "$BIN/D5HostApp.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>D5HostApp</string>
  <key>CFBundleIdentifier</key><string>local.d5.D5HostApp</string>
  <key>CFBundleExecutable</key><string>D5HostApp</string>
  <key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
PLIST

echo "D5-build: built $built binaries; $built host outputs in $HOSTDIR"
[ "$built" -ge 25 ] || { echo "D5-build: FAIL fewer than 25 binaries" >&2; exit 1; }
echo "D5-build: PASS"
