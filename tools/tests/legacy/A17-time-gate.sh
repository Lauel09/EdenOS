#!/bin/sh
set -u
TOL=""
HOST=""
GUEST=""
LOGS=""
while [ $# -gt 0 ]; do
    case $1 in
        --guest) GUEST=$2; shift ;;
        --host|--host-epoch) HOST=$2; shift ;;
        --tol) TOL=$2; shift ;;
        -h|--help)
            echo "usage: $0 --guest N --host N [--tol N]"
            echo "       $0 [--host-epoch N] [--tol N] LOG..."
            exit 0 ;;
        *) LOGS="$LOGS $1" ;;
    esac
    shift
done
check() {
    _g=$1
    _h=$2
    _tol=$3
    _what=$4
    _d=$((_g - _h))
    if [ "$_d" -le "$_tol" ] && [ "$_d" -ge $((-_tol)) ]; then
        echo "A17-time-gate: PASS $_what guest=$_g host=$_h delta=${_d}s tol=${_tol}s"
        return 0
    fi
    echo "A17-time-gate: FAIL $_what guest=$_g host=$_h delta=${_d}s tol=${_tol}s"
    return 1
}
if [ -n "$GUEST" ] || [ -n "$HOST" ]; then
    if [ -z "$GUEST" ] || [ -z "$HOST" ]; then
        echo "A17-time-gate: FAIL --guest and --host go together" >&2
        exit 2
    fi
    check "$GUEST" "$HOST" "${TOL:-15}" direct
    exit $?
fi
if [ -z "$LOGS" ]; then
    echo "A17-time-gate: SKIP no log or epochs given" >&2
    exit 2
fi
fail=0
seen=0
for f in $LOGS; do
    if [ ! -f "$f" ]; then
        echo "A17-time-gate: FAIL missing $f" >&2
        fail=1
        continue
    fi
    h=$HOST
    if [ -z "$h" ]; then
        h=$(stat -f %m "$f" 2>/dev/null || true)
    fi
    [ -n "$h" ] || h=$(date +%s)
    for g in $(grep -ao 'A17-GUEST-EPOCH-[0-9][0-9]*' "$f" | sed 's/.*-//' | sort -u); do
        seen=$((seen + 1))
        check "$g" "$h" "${TOL:-120}" "$f" || fail=1
    done
done
if [ "$seen" -eq 0 ]; then
    echo "A17-time-gate: FAIL no A17-GUEST-EPOCH marker" >&2
    exit 1
fi
[ "$fail" -eq 0 ] && echo "A17-time-gate: PASS ($seen reading(s))"
exit $fail
