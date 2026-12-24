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
#   sh tools/tests/diff-oracle.sh is-aqua [--verbose]
#   sh tools/tests/diff-oracle.sh cache-key <probe.c|m|cpp|swift> [-- compiler-args...]
#   sh tools/tests/diff-oracle.sh run-host [--cache-key <id>] [--cache-dir <dir>] <probe.c|m|cpp|swift> <out-log> [-- compiler-args...]
#   sh tools/tests/diff-oracle.sh compare <host-log> <eden-log> [label]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
_BUILD_BASE="${EDEN_BUILD_DIR:-$REPO_ROOT/../build}"
DEFAULT_CACHE_DIR="${EDEN_ORACLE_CACHE_DIR:-$_BUILD_BASE/oracle-cache}"

usage() {
    cat <<'EOF'
Usage:
  sh tools/tests/diff-oracle.sh is-aqua [--verbose]
  sh tools/tests/diff-oracle.sh cache-key <probe.c|m|cpp|swift> [-- compiler-args...]
  sh tools/tests/diff-oracle.sh run-host [--cache-key <id>] [--cache-dir <dir>] <probe.c|m|cpp|swift> <out-log> [-- compiler-args...]
  sh tools/tests/diff-oracle.sh compare <host-log> <eden-log> [label]

Cache contract (default derived key or explicit --cache-key <id>):
  - Cache directory defaults to <repo-root>/../build/oracle-cache (or $EDEN_ORACLE_CACHE_DIR).
  - When --cache-key is omitted, derives a stable SHA-256 key from the canonical probe command line.
  - Stores <key>.log, <key>.sha (SHA-256 of probe source), and <key>.log.sha256 (integrity digest).
  - In an Aqua session (launchctl managername == Aqua), runs the probe and refreshes cache
    (also indexing the derived key when --cache-key <id> is given), refusing to overwrite an
    existing cache entry whose <key>.sha differs from the probe hash.
  - Outside an Aqua session (headless nightly), reuses the cached reference without executing
    the host probe; fails loudly on cache miss (HOST-ORACLE-CACHE MISS), stale probe hash,
    or corrupt/empty/tampered cache log.

Probe output contract:
  CHECK <key>: <observed-value>      # Must match host macOS byte-for-byte
  FREEDOM <key>: <reason>            # Documented intentional EdenOS freedom divergence
                                     # (exempts <key> from host equality mismatch)
EOF
}

oracle_session_name() {
    if [ "${EDEN_ORACLE_FORCE_HEADLESS:-0}" = "1" ]; then
        printf '%s\n' "headless-forced"
        return 0
    fi
    if command -v launchctl >/dev/null 2>&1; then
        _sess=$(launchctl managername 2>/dev/null | tr -d '\r\n' || true)
        if [ -n "$_sess" ]; then
            printf '%s\n' "$_sess"
            return 0
        fi
    fi
    printf '%s\n' "unknown"
}

oracle_is_aqua() {
    [ "$(oracle_session_name)" = "Aqua" ]
}

oracle_hash_file() {
    _f="$1"
    if command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$_f" | awk '{print $1}'
    elif command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$_f" | awk '{print $1}'
    else
        /usr/bin/python3 - "$_f" <<'PY'
import hashlib, sys
h = hashlib.sha256()
with open(sys.argv[1], "rb") as f:
    for chunk in iter(lambda: f.read(65536), b""):
        h.update(chunk)
print(h.hexdigest())
PY
    fi
}

oracle_validate_key() {
    _k="$1"
    [ -n "$_k" ] || return 1
    case "$_k" in
        .|..|*/*) return 1 ;;
    esac
    case "$_k" in
        *[!A-Za-z0-9._-]*) return 1 ;;
    esac
    return 0
}

oracle_validate_sha_format() {
    _s="$1"
    [ "${#_s}" -eq 64 ] || return 1
    case "$_s" in
        *[!0-9a-fA-F]*) return 1 ;;
    esac
    return 0
}

oracle_derive_key() {
    _src="$1"
    shift
    /usr/bin/python3 - "$REPO_ROOT" "$_src" "$@" <<'PY'
import hashlib, os, sys

repo_root = os.path.realpath(sys.argv[1])
src = os.path.realpath(sys.argv[2])
try:
    rel = os.path.relpath(src, repo_root)
    if not rel.startswith("..") and not os.path.isabs(rel):
        src_norm = rel
    else:
        src_norm = src
except ValueError:
    src_norm = src

parts = [src_norm] + sys.argv[3:]
print(hashlib.sha256("\0".join(parts).encode("utf-8")).hexdigest())
PY
}

oracle_write_cache_entry() {
    _dir="$1"
    _key="$2"
    _out="$3"
    _psha="$4"
    _lsha="$5"
    mkdir -p "$_dir"
    _tclog="$_dir/.${_key}.log.tmp.$$"
    _tcsha="$_dir/.${_key}.sha.tmp.$$"
    _tclsha="$_dir/.${_key}.log.sha256.tmp.$$"
    cp -f "$_out" "$_tclog"
    printf '%s\n' "$_psha" > "$_tcsha"
    printf '%s\n' "$_lsha" > "$_tclsha"
    mv -f "$_tclog" "$_dir/${_key}.log"
    mv -f "$_tcsha" "$_dir/${_key}.sha"
    mv -f "$_tclsha" "$_dir/${_key}.log.sha256"
}

oracle_validate_log() {
    _log="$1"
    [ -f "$_log" ] && [ -s "$_log" ] || return 1
    /usr/bin/python3 - "$_log" <<'PY'
import re, sys

path = sys.argv[1]
check_re = re.compile(r"^CHECK\s+([^:\s]+)(?::\s*(.*)|\s+(\S.*))$")
with open(path, "rb") as f:
    raw = f.read()
if not raw or b"\x00" in raw:
    sys.exit(1)
try:
    text = raw.decode("utf-8")
except UnicodeDecodeError:
    sys.exit(1)
count = 0
for line in text.splitlines():
    if check_re.match(line.strip()):
        count += 1
if count < 1:
    sys.exit(1)
PY
}

[ $# -ge 1 ] || { usage >&2; exit 2; }
CMD="$1"
shift

case "$CMD" in
    -h|--help)
        usage
        exit 0
        ;;
    is-aqua)
        _verbose=0
        if [ "${1:-}" = "--verbose" ]; then
            _verbose=1
        fi
        _sess=$(oracle_session_name)
        if [ "$_verbose" -eq 1 ]; then
            echo "DIFF-ORACLE [session]: $_sess"
        fi
        [ "$_sess" = "Aqua" ]
        exit $?
        ;;
    cache-key)
        [ $# -ge 1 ] || { usage >&2; exit 2; }
        SRC="$1"
        shift
        [ "${1:-}" = "--" ] && shift
        [ -f "$SRC" ] || { echo "diff-oracle: source not found: $SRC" >&2; exit 2; }
        oracle_derive_key "$SRC" "$@"
        exit 0
        ;;
    run-host)
        CACHE_KEY=""
        CACHE_DIR="$DEFAULT_CACHE_DIR"
        while [ $# -gt 0 ]; do
            case "$1" in
                --cache-key)
                    [ $# -ge 2 ] || { echo "diff-oracle: --cache-key requires an id" >&2; exit 2; }
                    CACHE_KEY="$2"
                    shift 2
                    ;;
                --cache-key=*)
                    CACHE_KEY="${1#--cache-key=}"
                    shift
                    ;;
                --cache-dir)
                    [ $# -ge 2 ] || { echo "diff-oracle: --cache-dir requires a path" >&2; exit 2; }
                    CACHE_DIR="$2"
                    shift 2
                    ;;
                --cache-dir=*)
                    CACHE_DIR="${1#--cache-dir=}"
                    shift
                    ;;
                --)
                    shift
                    break
                    ;;
                -*)
                    echo "diff-oracle: unknown run-host option '$1'" >&2
                    usage >&2
                    exit 2
                    ;;
                *)
                    break
                    ;;
            esac
        done

        [ $# -ge 2 ] || { usage >&2; exit 2; }
        SRC="$1"
        OUT_LOG="$2"
        shift 2
        [ "${1:-}" = "--" ] && shift
        [ -f "$SRC" ] || { echo "diff-oracle: source not found: $SRC" >&2; exit 2; }

        DERIVED_KEY=$(oracle_derive_key "$SRC" "$@")
        CACHE_KEY_DERIVED=0
        if [ -z "$CACHE_KEY" ]; then
            CACHE_KEY="$DERIVED_KEY"
            CACHE_KEY_DERIVED=1
        fi

        oracle_validate_key "$CACHE_KEY" || {
            echo "diff-oracle: invalid --cache-key '$CACHE_KEY'" >&2
            exit 2
        }
        PROBE_SHA=$(oracle_hash_file "$SRC")
        CACHE_LOG="$CACHE_DIR/$CACHE_KEY.log"
        CACHE_SHA="$CACHE_DIR/$CACHE_KEY.sha"
        CACHE_LOG_SHA="$CACHE_DIR/$CACHE_KEY.log.sha256"

        if ! oracle_is_aqua; then
            _sess=$(oracle_session_name)
            if [ ! -f "$CACHE_LOG" ]; then
                if [ "$CACHE_KEY_DERIVED" -eq 1 ]; then
                    echo "HOST-ORACLE-CACHE MISS key=$CACHE_KEY (session=$_sess, cache_dir=$CACHE_DIR; refresh in an Aqua session)" >&2
                else
                    echo "HOST-ORACLE-CACHE MISS for $CACHE_KEY (key=$CACHE_KEY, session=$_sess, cache_dir=$CACHE_DIR; refresh in an Aqua session)" >&2
                fi
                exit 1
            fi
            if [ ! -f "$CACHE_SHA" ]; then
                echo "HOST-ORACLE-CACHE CORRUPT for $CACHE_KEY: missing probe hash file $CACHE_SHA" >&2
                exit 1
            fi
            CACHED_SHA=$(tr -d '[:space:]' < "$CACHE_SHA" 2>/dev/null || true)
            if ! oracle_validate_sha_format "$CACHED_SHA"; then
                echo "HOST-ORACLE-CACHE CORRUPT for $CACHE_KEY: invalid probe hash in $CACHE_SHA" >&2
                exit 1
            fi
            if [ "$CACHED_SHA" != "$PROBE_SHA" ]; then
                echo "HOST-ORACLE-CACHE STALE for $CACHE_KEY: probe hash mismatch (cached=$CACHED_SHA current=$PROBE_SHA)" >&2
                exit 1
            fi
            if [ -f "$CACHE_LOG_SHA" ]; then
                EXPECTED_LOG_SHA=$(tr -d '[:space:]' < "$CACHE_LOG_SHA" 2>/dev/null || true)
                ACTUAL_LOG_SHA=$(oracle_hash_file "$CACHE_LOG")
                if ! oracle_validate_sha_format "$EXPECTED_LOG_SHA" || [ "$EXPECTED_LOG_SHA" != "$ACTUAL_LOG_SHA" ]; then
                    echo "HOST-ORACLE-CACHE CORRUPT for $CACHE_KEY: cached log checksum mismatch" >&2
                    exit 1
                fi
            fi
            if ! oracle_validate_log "$CACHE_LOG"; then
                echo "HOST-ORACLE-CACHE CORRUPT for $CACHE_KEY: cached log is empty, malformed, or lacks CHECK lines" >&2
                exit 1
            fi
            mkdir -p "$(dirname -- "$OUT_LOG")"
            cp -f "$CACHE_LOG" "$OUT_LOG"
            CHECKS=$(grep -c '^CHECK ' "$OUT_LOG" || true)
            echo "DIFF-ORACLE [host-cache]: reused $CACHE_KEY -> $OUT_LOG ($CHECKS CHECK line(s), session=$_sess)"
            exit 0
        fi

        # Aqua session: refuse to overwrite an existing cache entry with a different probe hash.
        if [ -f "$CACHE_SHA" ]; then
            EXISTING_SHA=$(tr -d '[:space:]' < "$CACHE_SHA" 2>/dev/null || true)
            if [ "$EXISTING_SHA" != "$PROBE_SHA" ]; then
                echo "HOST-ORACLE-CACHE CONFLICT for $CACHE_KEY: refusing to overwrite cache with different probe hash (cached=$EXISTING_SHA current=$PROBE_SHA)" >&2
                exit 1
            fi
        fi

        TMP_BIN="/tmp/eden-oracle-host-$$"
        TMP_OUT="/tmp/eden-oracle-host-out-$$"
        trap 'rm -f "$TMP_BIN" "$TMP_OUT"' EXIT INT TERM
        case "$SRC" in
            *.swift)
                xcrun swiftc -O "$SRC" "$@" -o "$TMP_BIN"
                ;;
            *.mm|*.cpp|*.cc|*.cxx)
                clang++ -O2 -Wall -Wextra "$SRC" "$@" -o "$TMP_BIN"
                ;;
            *)
                clang -O2 -Wall -Wextra "$SRC" "$@" -o "$TMP_BIN"
                ;;
        esac
        "$TMP_BIN" > "$TMP_OUT"
        mkdir -p "$(dirname -- "$OUT_LOG")"
        cp -f "$TMP_OUT" "$OUT_LOG"
        CHECKS=$(grep -c '^CHECK ' "$OUT_LOG" || true)

        if ! oracle_validate_log "$TMP_OUT"; then
            echo "HOST-ORACLE-CACHE CORRUPT for $CACHE_KEY: host probe produced empty/invalid output ($CHECKS CHECK line(s))" >&2
            exit 1
        fi
        LOG_SHA=$(oracle_hash_file "$TMP_OUT")
        oracle_write_cache_entry "$CACHE_DIR" "$CACHE_KEY" "$TMP_OUT" "$PROBE_SHA" "$LOG_SHA"
        if [ "$CACHE_KEY_DERIVED" -eq 0 ] && [ "$CACHE_KEY" != "$DERIVED_KEY" ]; then
            if [ ! -f "$CACHE_DIR/$DERIVED_KEY.sha" ] || [ "$(tr -d '[:space:]' < "$CACHE_DIR/$DERIVED_KEY.sha" 2>/dev/null || true)" = "$PROBE_SHA" ]; then
                oracle_write_cache_entry "$CACHE_DIR" "$DERIVED_KEY" "$TMP_OUT" "$PROBE_SHA" "$LOG_SHA"
            fi
        fi
        echo "DIFF-ORACLE [host]: ran $SRC -> $OUT_LOG ($CHECKS CHECK line(s), cached=$CACHE_KEY)"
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
