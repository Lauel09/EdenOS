#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=${GATE_SYSROOT:-$BUILD/sysroot-arm64}
OUT=${1:-$ROOT/out/B4/gate-$(date +%Y%m%d%H%M%S)}
PORT_RSA=${B4_TLS_PORT_RSA:-$((20000 + ($$ % 1000) * 4))}
PORT_EC=${B4_TLS_PORT_EC:-$((PORT_RSA + 2))}
cd "$ROOT" || exit 1
mkdir -p "$OUT"

if [ -n "${GATE_SYSROOT:-}" ]; then
    echo "B4-gate: GATE_SYSROOT=$GATE_SYSROOT, skipping B4-build" >"$OUT/build.log"
else
    sh "$ROOT/tools/tests/B4-build.sh" >"$OUT/build.log" 2>&1 || {
        echo "B4-gate: FAIL B4-build (see $OUT/build.log)" >&2
        exit 1
    }
fi
for p in usr/local/bin/B4-tls-probe System/Library/Kernels/kernel; do
    [ -e "$SYSROOT/$p" ] || {
        echo "B4-gate: SKIP missing $SYSROOT/$p" >&2
        exit 2
    }
done

for _p in $PORT_RSA $PORT_EC; do
    _pids=$(lsof -ti tcp:$_p 2>/dev/null)
    [ -n "$_pids" ] && kill $_pids 2>/dev/null && sleep 0.5
done

python3 "$ROOT/tools/tests/B4-tls-server.py" "$PORT_RSA" rsaleaf >"$OUT/srv-rsa.log" 2>&1 &
SRV1=$!
python3 "$ROOT/tools/tests/B4-tls-server.py" "$PORT_EC" ecleaf >"$OUT/srv-ec.log" 2>&1 &
SRV2=$!
trap 'kill $SRV1 $SRV2 2>/dev/null' EXIT INT TERM
_i=0
while [ $_i -lt 100 ]; do
    grep -q LISTENING "$OUT/srv-rsa.log" 2>/dev/null && grep -q LISTENING "$OUT/srv-ec.log" 2>/dev/null && break
    _i=$((_i + 1))
    sleep 0.2
done
grep -q LISTENING "$OUT/srv-rsa.log" 2>/dev/null || { echo "B4-gate: FAIL rsa server did not start" >&2; exit 1; }
grep -q LISTENING "$OUT/srv-ec.log" 2>/dev/null || { echo "B4-gate: FAIL ec server did not start" >&2; exit 1; }

B4_TLS_PORT_RSA=$PORT_RSA B4_TLS_PORT_EC=$PORT_EC EDEN_KCGEN=${EDEN_KCGEN:-python} \
    GATE_SYSROOT="$SYSROOT" GATE_MODE=b4 GATE_OUT="$OUT" exec sh "$ROOT/tools/tests/A64-gate-boot.sh"
