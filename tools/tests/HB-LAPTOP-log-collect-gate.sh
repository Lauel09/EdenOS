#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: OpenCode
# Contributor email: opencode@edenos.local
# Year: 2026
# HB-LAPTOP-log-collect-gate.sh -- Host gate for issue #414: eden-laptop-log
# collects crash reports from every folder in /Users and tails /tmp/dock.log.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "LAPTOP-log-collect" "$@"

TEST_SRC="$GATE_ROOT/tools/tests/unittests/laptop-log/laptop_log_collect_test.c"
[ -f "$TEST_SRC" ] || gate_die "Missing test source: $TEST_SRC"

WORK=$(mktemp -d "${TMPDIR:-/tmp}/eden-laptop-log.XXXXXX")
trap 'rm -rf "$WORK"' EXIT INT TERM
mkdir -p "$WORK/Users/eden/Library/Logs/DiagnosticReports" \
         "$WORK/Users/alice/Library/Logs/DiagnosticReports" \
         "$WORK/Library/Logs/DiagnosticReports" \
         "$WORK/var/root/Library/Logs/DiagnosticReports"
printf '{"app":"abort-test"}\nUSER_EDEN_MARKER\n' \
    > "$WORK/Users/eden/Library/Logs/DiagnosticReports/abort-test.ips"
printf 'USER_ALICE_MARKER\n' \
    > "$WORK/Users/alice/Library/Logs/DiagnosticReports/crash.ips"
{
    printf 'DOCK_FIRST_LINE\n'
    i=0
    while [ "$i" -lt 400 ]; do
        printf 'dock filler line %04d padded padded padded padded padded\n' "$i"
        i=$((i + 1))
    done
    printf 'DOCK_LAST_LINE\n'
} > "$WORK/dock.log"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
BIN="$WORK/laptop_log_collect_test"
xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-unused-function \
    -D_DARWIN_C_SOURCE -isysroot "$HOST_SDK" \
    -DEDEN_USERS_DIR="\"$WORK/Users\"" \
    -DEDEN_DOCK_LOG_PATH="\"$WORK/dock.log\"" \
    -DEDEN_SYSTEM_CRASH_DIR="\"$WORK/Library/Logs/DiagnosticReports\"" \
    -DEDEN_ROOT_CRASH_DIR="\"$WORK/var/root/Library/Logs/DiagnosticReports\"" \
    -framework CoreFoundation -framework IOKit \
    "$TEST_SRC" -o "$BIN" > "$GATE_OUT/host-build.log" 2>&1 || {
    cat "$GATE_OUT/host-build.log" >&2
    gate_die "host build failed"
}

RC=0
"$BIN" "$WORK/current_boot.log" > "$GATE_OUT/host.out" 2>&1 || RC=$?
cat "$GATE_OUT/host.out"
grep -q "^FAILS=0$" "$GATE_OUT/host.out" || gate_die "checks failed (rc=$RC)"

echo "GATE-OK [LAPTOP-log-collect]: host PASS (FAILS=0)"
