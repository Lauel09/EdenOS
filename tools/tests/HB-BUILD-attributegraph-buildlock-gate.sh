#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-BUILD-attributegraph-buildlock-gate.sh: Host-only tier0 gate proving
# tools/build-attributegraph.sh acquires and releases the buildlock
# unconditionally for every arch around staging + symbol audit, and that the
# verbatim acquire_lock/release_lock functions enforce mutual exclusion.

set -eu

while [ $# -gt 0 ]; do
    case "$1" in
        --host-only) ;;
        --arch) shift ;;
        --arch=*) ;;
        -h|--help)
            echo "Usage: $0 [--host-only]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
TARGET="$REPO_ROOT/tools/build-attributegraph.sh"

if [ ! -f "$TARGET" ]; then
    echo "FAIL: missing target script: $TARGET" >&2
    exit 1
fi

SCRATCH=$(mktemp -d "${TMPDIR:-/tmp}/eden-ag-buildlock-gate.XXXXXX")
B_PID=""
cleanup() {
    if [ -n "$B_PID" ] && kill -0 "$B_PID" 2>/dev/null; then
        kill "$B_PID" 2>/dev/null || true
        wait "$B_PID" 2>/dev/null || true
    fi
    rm -rf "$SCRATCH"
}
trap cleanup EXIT INT TERM

FAILS=0
record_check() {
    _name="$1"
    _ok="$2"
    _detail="${3:-}"
    if [ "$_ok" -eq 1 ]; then
        if [ -n "$_detail" ]; then
            echo "CHECK $_name: 1 ($_detail)"
        else
            echo "CHECK $_name: 1"
        fi
    else
        FAILS=$((FAILS + 1))
        if [ -n "$_detail" ]; then
            echo "CHECK $_name: 0 ($_detail)"
        else
            echo "CHECK $_name: 0"
        fi
    fi
}

# ------------------------------------------------------------------
# (a) Static call-site check: staging + symbol audit in build_arch
#     must call acquire_lock / release_lock unconditionally (not
#     guarded by if [ "$arch" = "arm64" ]).
# ------------------------------------------------------------------
if python3 - "$TARGET" <<'PY'
import re
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as fh:
    lines = fh.readlines()

in_build_arch = False
build_arch_lines = []
for idx, line in enumerate(lines, 1):
    if re.match(r"^build_arch\(\)\s*\{", line):
        in_build_arch = True
        continue
    if in_build_arch:
        if re.match(r"^\}\s*$", line):
            break
        build_arch_lines.append((idx, line))

if not build_arch_lines:
    print("build_arch() not found", file=sys.stderr)
    sys.exit(1)

stage_start = None
for pos, (lineno, line) in enumerate(build_arch_lines):
    if "# 4. Stage" in line:
        stage_start = pos
        break

if stage_start is None:
    print("staging section (# 4. Stage) not found in build_arch()", file=sys.stderr)
    sys.exit(1)

section = build_arch_lines[stage_start:]
errors = []

if_depth = 0
acquire_pos = None
trap_set_pos = None
stage_loop_pos = None
audit_pos = None
release_pos = None
trap_clear_pos = None

for pos, (lineno, raw) in enumerate(section):
    s = raw.strip()
    if not s or s.startswith("#"):
        continue
    if "nm -gU" in s:
        if audit_pos is None:
            audit_pos = pos
    if re.match(r"^if\b", s):
        if "arm64" in s and "$arch" in s:
            errors.append(f"line {lineno}: arm64-only guard in staging section: {s}")
        if_depth += 1
        continue
    if re.match(r"^fi\b", s):
        if_depth = max(0, if_depth - 1)
        continue
    if s == "acquire_lock":
        if if_depth != 0:
            errors.append(f"line {lineno}: acquire_lock is conditional (if_depth={if_depth})")
        if acquire_pos is None:
            acquire_pos = pos
    elif s == "trap release_lock EXIT":
        if if_depth != 0:
            errors.append(f"line {lineno}: trap release_lock EXIT is conditional (if_depth={if_depth})")
        if trap_set_pos is None:
            trap_set_pos = pos
    elif s.startswith("for fw in "):
        if stage_loop_pos is None:
            stage_loop_pos = pos
    elif s == "release_lock":
        if if_depth != 0:
            errors.append(f"line {lineno}: release_lock is conditional (if_depth={if_depth})")
        release_pos = pos
    elif s == "trap - EXIT":
        if if_depth != 0:
            errors.append(f"line {lineno}: trap - EXIT is conditional (if_depth={if_depth})")
        trap_clear_pos = pos

if acquire_pos is None:
    errors.append("missing acquire_lock in staging section")
if trap_set_pos is None:
    errors.append("missing trap release_lock EXIT in staging section")
if stage_loop_pos is None:
    errors.append("missing staging loop in staging section")
if audit_pos is None:
    errors.append("missing nm -gU symbol audit in build_arch()")
if release_pos is None:
    errors.append("missing release_lock in staging section")
if trap_clear_pos is None:
    errors.append("missing trap - EXIT in staging section")

if None not in (acquire_pos, trap_set_pos, stage_loop_pos, audit_pos, release_pos, trap_clear_pos):
    if not (acquire_pos < trap_set_pos < stage_loop_pos < audit_pos < release_pos < trap_clear_pos):
        errors.append(
            "invalid lock ordering (expected acquire_lock < trap_set < stage_loop < audit < release_lock < trap_clear)"
        )

if errors:
    for err in errors:
        print(f"CALLSITE-ERR: {err}", file=sys.stderr)
    sys.exit(1)
PY
then
    record_check "staging_lock_unconditional" 1 "acquire_lock/release_lock wrap staging+audit unconditionally for every arch"
else
    record_check "staging_lock_unconditional" 0 "staging/audit lock is conditional or misordered"
fi

# ------------------------------------------------------------------
# (b) Extract real acquire_lock/release_lock verbatim and prove
#     mutual exclusion with concurrent holder A + contender B.
# ------------------------------------------------------------------
LOCK_FUNCS="$SCRATCH/lock_funcs.sh"
if python3 - "$TARGET" "$LOCK_FUNCS" <<'PY'
import re
import sys

src_path, out_path = sys.argv[1], sys.argv[2]
with open(src_path, "r", encoding="utf-8") as fh:
    lines = fh.readlines()

extracted = []
found = set()
cur = None
for line in lines:
    if cur is None:
        m = re.match(r"^(acquire_lock|release_lock)\(\)\s*\{", line)
        if m:
            cur = m.group(1)
            found.add(cur)
            extracted.append(line)
    else:
        extracted.append(line)
        if re.match(r"^\}\s*$", line):
            extracted.append("\n")
            cur = None

if found != {"acquire_lock", "release_lock"} or cur is not None:
    print(f"failed to extract lock functions cleanly (found={sorted(found)})", file=sys.stderr)
    sys.exit(1)

with open(out_path, "w", encoding="utf-8") as out:
    out.writelines(extracted)
PY
then
    if sh -n "$LOCK_FUNCS"; then
        record_check "extract_lock_funcs" 1 "verbatim acquire_lock/release_lock extracted and valid sh"
    else
        record_check "extract_lock_funcs" 0 "extracted lock functions failed sh -n"
    fi
else
    record_check "extract_lock_funcs" 0 "could not extract acquire_lock/release_lock"
fi

if [ -s "$LOCK_FUNCS" ]; then
    LOCK="$SCRATCH/coord/buildlock"
    export LOCK
    # shellcheck disable=SC1090
    . "$LOCK_FUNCS"

    acquire_lock
    if [ -d "$LOCK" ]; then
        record_check "holder_a_acquire" 1 "holder A created $LOCK"
    else
        record_check "holder_a_acquire" 0 "holder A did not create $LOCK"
    fi

    B_GOT="$SCRATCH/b_acquired"
    B_DONE="$SCRATCH/b_done"
    (
        set -eu
        # shellcheck disable=SC1090
        . "$LOCK_FUNCS"
        acquire_lock
        : > "$B_GOT"
        release_lock
        : > "$B_DONE"
    ) &
    B_PID=$!

    sleep 3
    if [ ! -e "$B_GOT" ] && kill -0 "$B_PID" 2>/dev/null; then
        record_check "contender_b_blocked" 1 "concurrent contender B blocked >3s while A held lock"
    else
        record_check "contender_b_blocked" 0 "contender B did not block while A held lock"
    fi

    release_lock
    if [ ! -d "$LOCK" ]; then
        record_check "holder_a_release" 1 "holder A released lock"
    else
        record_check "holder_a_release" 0 "lock dir still present after A release"
    fi

    _waited=0
    while kill -0 "$B_PID" 2>/dev/null && [ "$_waited" -lt 10 ]; do
        sleep 1
        _waited=$((_waited + 1))
    done

    B_RC=0
    if kill -0 "$B_PID" 2>/dev/null; then
        kill "$B_PID" 2>/dev/null || true
        wait "$B_PID" 2>/dev/null || true
        B_RC=124
    else
        wait "$B_PID" || B_RC=$?
    fi
    B_PID=""

    if [ "$B_RC" -eq 0 ] && [ -e "$B_GOT" ] && [ -e "$B_DONE" ] && [ ! -d "$LOCK" ]; then
        record_check "contender_b_acquire_release" 1 "contender B acquired and released lock cleanly after A released"
    else
        record_check "contender_b_acquire_release" 0 "contender B failed (rc=$B_RC got=$(test -e "$B_GOT" && echo 1 || echo 0) done=$(test -e "$B_DONE" && echo 1 || echo 0))"
    fi
fi

# ------------------------------------------------------------------
# (c) Syntax check on target script
# ------------------------------------------------------------------
if sh -n "$TARGET"; then
    record_check "target_sh_n" 1 "sh -n tools/build-attributegraph.sh PASS"
else
    record_check "target_sh_n" 0 "sh -n tools/build-attributegraph.sh FAIL"
fi

if [ "$FAILS" -eq 0 ]; then
    echo "PASS: HB-BUILD-attributegraph-buildlock-gate (FAILS=0)"
    exit 0
else
    echo "FAIL: HB-BUILD-attributegraph-buildlock-gate (FAILS=$FAILS)"
    exit 1
fi
