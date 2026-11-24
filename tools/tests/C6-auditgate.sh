#!/bin/sh
# C6 item 2 gate: audit the rebuilt CF/Foundation exports against the host SDK
# .tbd files.  Run after C6-build-cf.sh (CF relink) and w5-build-foundation.sh.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=out/C6-audit-$N
mkdir -p "$OUT"
cd "$ROOT"

export SUBDIR=""
for v in TOOLS RAVYN_SDKROOT; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR

CFOBJ="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Frameworks/CoreFoundation"
FWOBJ="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Frameworks/Foundation"
CF="$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation"
FW="$FWOBJ/Foundation.framework/Versions/C/Foundation"
SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk

python3 "$HERE/C6-symbolaudit.py" "$SDK" "$CF" "$FW" "$OUT" "$TOOLS/nm"
