#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=${GATE_SYSROOT:-$BUILD/sysroot-arm64}
OUT=${1:-$ROOT/out/B13/gate-$(date +%Y%m%d%H%M%S)}
BASE=${B13_PORT_BASE:-$((21000 + ($$ % 1000) * 4))}
PORT_GOOD=${B13_PORT_GOOD:-$BASE}
PORT_WRONG=${B13_PORT_WRONGHOST:-$((BASE + 2))}
PORT_EXP=${B13_PORT_EXPIRED:-$((BASE + 4))}
PORT_UNK=${B13_PORT_UNKNOWNCA:-$((BASE + 6))}
CERTS=$ROOT/out/B13/certs
REPOS=$ROOT/out/B13/repos
cd "$ROOT" || exit 1
mkdir -p "$OUT"
if [ -n "${GATE_SYSROOT:-}" ]; then
    echo "B13-gate: GATE_SYSROOT=$GATE_SYSROOT, skipping B13-build" >"$OUT/build.log"
else
    sh "$ROOT/tools/tests/B13-build.sh" >"$OUT/build.log" 2>&1 || {
        echo "B13-gate: FAIL B13-build (see $OUT/build.log)" >&2
        exit 1
    }
fi
for p in usr/local/bin/B13-https-probe.sh System/Library/Kernels/kernel usr/local/share/B8/git-stage.tar; do
    [ -e "$SYSROOT/$p" ] || {
        echo "B13-gate: SKIP missing $SYSROOT/$p" >&2
        exit 2
    }
done
for _p in $PORT_GOOD $PORT_WRONG $PORT_EXP $PORT_UNK; do
    _pids=$(lsof -ti tcp:$_p 2>/dev/null)
    [ -n "$_pids" ] && kill $_pids 2>/dev/null && sleep 0.5
done
python3 "$ROOT/tools/tests/B13-tls-server.py" "$PORT_GOOD" "$CERTS/good.chain.pem" "$REPOS" >"$OUT/srv-good.log" 2>&1 &
SRV1=$!
python3 "$ROOT/tools/tests/B13-tls-server.py" "$PORT_WRONG" "$CERTS/wronghost.chain.pem" "$REPOS" >"$OUT/srv-wronghost.log" 2>&1 &
SRV2=$!
python3 "$ROOT/tools/tests/B13-tls-server.py" "$PORT_EXP" "$CERTS/expired.chain.pem" "$REPOS" >"$OUT/srv-expired.log" 2>&1 &
SRV3=$!
python3 "$ROOT/tools/tests/B13-tls-server.py" "$PORT_UNK" "$CERTS/selfsigned.chain.pem" "$REPOS" >"$OUT/srv-unknownca.log" 2>&1 &
SRV4=$!
trap 'kill $SRV1 $SRV2 $SRV3 $SRV4 2>/dev/null' EXIT INT TERM
_i=0
while [ $_i -lt 100 ]; do
    grep -q LISTENING "$OUT/srv-good.log" 2>/dev/null && grep -q LISTENING "$OUT/srv-wronghost.log" 2>/dev/null && grep -q LISTENING "$OUT/srv-expired.log" 2>/dev/null && grep -q LISTENING "$OUT/srv-unknownca.log" 2>/dev/null && break
    _i=$((_i + 1))
    sleep 0.2
done
for _f in srv-good srv-wronghost srv-expired srv-unknownca; do
    grep -q LISTENING "$OUT/$_f.log" 2>/dev/null || { echo "B13-gate: FAIL $_f server did not start" >&2; exit 1; }
done
B13_PORT_GOOD=$PORT_GOOD B13_PORT_WRONGHOST=$PORT_WRONG B13_PORT_EXPIRED=$PORT_EXP B13_PORT_UNKNOWNCA=$PORT_UNK \
    EDEN_KCGEN=${EDEN_KCGEN:-python} GATE_SYSROOT="$SYSROOT" GATE_MODE=b13 GATE_OUT="$OUT" \
    sh "$ROOT/tools/tests/A64-gate-boot.sh"
_rc=$?
kill $SRV1 $SRV2 $SRV3 $SRV4 2>/dev/null
trap - EXIT INT TERM
exit $_rc
