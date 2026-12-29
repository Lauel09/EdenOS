#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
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
         "$WORK/Users/bob/Library/Logs" \
         "$WORK/Library/Logs/DiagnosticReports" \
         "$WORK/var/root/Library/Logs/DiagnosticReports" \
         "$WORK/private-folder/Library/Logs/DiagnosticReports" \
         "$WORK/private-diag"
printf '{"app":"abort-test"}\nUSER_EDEN_MARKER\n' \
    > "$WORK/Users/eden/Library/Logs/DiagnosticReports/abort-test.ips"
printf 'USER_ALICE_MARKER\n' \
    > "$WORK/Users/alice/Library/Logs/DiagnosticReports/crash.ips"
touch -t 203001010000 "$WORK/Users/eden/Library/Logs/DiagnosticReports/abort-test.ips" \
    "$WORK/Users/alice/Library/Logs/DiagnosticReports/crash.ips"
i=0
while [ "$i" -lt 12 ]; do
    n=$(printf '%02d' "$i")
    printf 'OLD_LIBRARY_MARKER_%s\n' "$n" \
        > "$WORK/Library/Logs/DiagnosticReports/old-$n.ips"
    touch -t "2020010100$n" "$WORK/Library/Logs/DiagnosticReports/old-$n.ips"
    i=$((i + 1))
done
printf 'PRIVATE_FILE_MARKER\n' > "$WORK/private-file.txt"
ln -s "$WORK/private-file.txt" \
    "$WORK/Users/eden/Library/Logs/DiagnosticReports/link.ips"
printf 'LINKED_FOLDER_MARKER\n' \
    > "$WORK/private-folder/Library/Logs/DiagnosticReports/leak.ips"
ln -s "$WORK/private-folder" "$WORK/Users/evil"
printf 'LINKED_DIAG_MARKER\n' > "$WORK/private-diag/leak.ips"
ln -s "$WORK/private-diag" "$WORK/Users/bob/Library/Logs/DiagnosticReports"
printf 'DOCK_LINK_SECRET_MARKER\n' > "$WORK/dock.log.private"
mkfifo "$WORK/Library/Logs/DiagnosticReports/named-pipe.ips"
mkfifo "$WORK/dock.log.fifo"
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
/usr/bin/perl -e 'alarm shift; exec @ARGV' 20 \
    "$BIN" "$WORK/current_boot.log" > "$GATE_OUT/host.out" 2>&1 || RC=$?
cat "$GATE_OUT/host.out"
[ "$RC" != 142 ] || gate_die "host test timed out (named pipe blocked the log tool)"
grep -q "^FAILS=0$" "$GATE_OUT/host.out" || gate_die "checks failed (rc=$RC)"

echo "GATE-OK [LAPTOP-log-collect]: host PASS (FAILS=0)"
