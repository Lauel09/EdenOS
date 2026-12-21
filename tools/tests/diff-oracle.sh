#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# diff-oracle.sh -- Per-check differential oracle: Host macOS vs EdenOS (arm64 + amd64).
#
# Philosophy (LiberNT-grade compatibility verification):
#   Parity is NOT a passing self-written test that checks its own constants.
#   Every probe prints deterministic `CHECK <id>: <value>` lines (plus optional
#   `FREEDOM <id>: <reason>` lines for intentional no-lockdown divergences).
#   This harness compares per-check lines against host macOS ground truth.
#
# Usage:
#   sh tools/tests/diff-oracle.sh compare <host-log> <eden-log> [label]
#   sh tools/tests/diff-oracle.sh run-host <probe.c|m|cpp> <out-log> [-- clang-args...]
set -eu

usage() {
    cat <<'EOF'
Usage:
  sh tools/tests/diff-oracle.sh run-host <probe.c|m|cpp> <out-log> [-- clang-args...]
  sh tools/tests/diff-oracle.sh compare <host-log> <eden-log> [label]

Probe output contract:
  CHECK <key>: <observed-value>      # Must match host macOS byte-for-byte
  FREEDOM <key>: <reason>            # Documented intentional EdenOS freedom divergence
                                     # (exempts <key> from host equality mismatch)
EOF
}

[ $# -ge 1 ] || { usage >&2; exit 2; }
CMD="$1"
shift

case "$CMD" in
    -h|--help)
        usage
        exit 0
        ;;
    run-host)
        [ $# -ge 2 ] || { usage >&2; exit 2; }
        SRC="$1"
        OUT_LOG="$2"
        shift 2
        [ "${1:-}" = "--" ] && shift
        [ -f "$SRC" ] || { echo "diff-oracle: source not found: $SRC" >&2; exit 2; }
        TMP_BIN="/tmp/eden-oracle-host-$$"
        trap 'rm -f "$TMP_BIN"' EXIT INT TERM
        case "$SRC" in
            *.mm|*.cpp|*.cc|*.cxx) COMP="clang++" ;;
            *)                     COMP="clang" ;;
        esac
        "$COMP" -O2 -Wall -Wextra "$SRC" "$@" -o "$TMP_BIN"
        "$TMP_BIN" > "$OUT_LOG"
        CHECKS=$(grep -c '^CHECK ' "$OUT_LOG" || true)
        echo "DIFF-ORACLE [host]: ran $SRC -> $OUT_LOG ($CHECKS CHECK line(s))"
        ;;
    compare)
        [ $# -ge 2 ] || { usage >&2; exit 2; }
        HOST_LOG="$1"
        EDEN_LOG="$2"
        LABEL="${3:-eden}"
        [ -f "$HOST_LOG" ] || { echo "diff-oracle: host log missing: $HOST_LOG" >&2; exit 2; }
        [ -f "$EDEN_LOG" ] || { echo "diff-oracle: eden log missing: $EDEN_LOG" >&2; exit 2; }

        /usr/bin/python3 - "$HOST_LOG" "$EDEN_LOG" "$LABEL" <<'PY'
import re, sys

host_path, eden_path, label = sys.argv[1], sys.argv[2], sys.argv[3]

check_re = re.compile(r"^CHECK\s+([^:\s]+):\s*(.*)$")
freedom_re = re.compile(r"^FREEDOM\s+([^:\s]+):\s*(.*)$")

def parse(path):
    checks = {}
    order = []
    freedoms = {}
    with open(path, errors="replace") as f:
        for raw in f:
            line = raw.strip()
            m = check_re.match(line)
            if m:
                k, v = m.group(1), m.group(2).strip()
                if k not in checks:
                    order.append(k)
                checks[k] = v
                continue
            mf = freedom_re.match(line)
            if mf:
                freedoms[mf.group(1)] = mf.group(2).strip()
    return checks, order, freedoms

h_chk, h_ord, _ = parse(host_path)
e_chk, e_ord, e_free = parse(eden_path)

if not h_chk:
    print(f"DIFF-ORACLE [{label}]: FAIL — host log has 0 'CHECK <key>: <val>' lines", file=sys.stderr)
    sys.exit(1)

mismatches = 0
matched = 0
freedom_ok = 0

for k in h_ord:
    hv = h_chk[k]
    if k not in e_chk:
        if k in e_free:
            print(f"FREEDOM [{label}] {k}: {e_free[k]}")
            freedom_ok += 1
        else:
            print(f"MISMATCH [{label}] {k}: MISSING on Eden (host={hv!r})")
            mismatches += 1
        continue
    ev = e_chk[k]
    if ev == hv:
        matched += 1
    elif k in e_free:
        print(f"FREEDOM [{label}] {k}: host={hv!r} eden={ev!r} ({e_free[k]})")
        freedom_ok += 1
    else:
        print(f"MISMATCH [{label}] {k}: host={hv!r} != eden={ev!r}")
        mismatches += 1

extra = [k for k in e_ord if k not in h_chk]
if extra:
    print(f"NOTE [{label}]: {len(extra)} Eden-only extra check(s): {', '.join(extra[:8])}")

print(f"DIFF-ORACLE [{label}]: matched={matched}/{len(h_ord)} freedom={freedom_ok} mismatches={mismatches}")
sys.exit(1 if mismatches else 0)
PY
        ;;
    *)
        echo "diff-oracle: unknown command '$CMD'" >&2
        usage >&2
        exit 2
        ;;
esac
