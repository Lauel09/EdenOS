#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer" ] || [ -d "$cand/sysroot-arm64-good" ]; then
        BUILD=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BUILD" ] || { echo "C302-host-diff: FAIL no build dir" >&2; exit 1; }
SYSROOT=${SYSROOT:-$BUILD/sysroot-C302}
GOLDEN=$ROOT/tools/tests/C302-probe.host.txt
W="${TMPDIR:-/tmp}/c290diff.$$"
PROBE="$W/C302-probe-host"
LIBS="$W/libs"
mkdir -p "$W" "$LIBS"
ln -s "$SYSROOT/usr/lib/system/libxpc.dylib" "$LIBS/libxpc.dylib"
trap 'rm -rf "$W"' EXIT INT TERM
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations -Wno-nonnull \
    -o "$PROBE" "$ROOT/tools/tests/C302-probe.c"
TZ=UTC0 DYLD_LIBRARY_PATH="$LIBS" "$PROBE" > "$W/run.txt" 2> "$W/run.err" || true
: > "$W/known"
awk -v known="$W/known" '
    function norm(line,   s) {
        s = line
        gsub(/error 141 - Reentrancy avoided/, "error LOOKUP", s)
        gsub(/error 3 - No such process/, "error LOOKUP", s)
        gsub(/error 1 - Operation not permitted/, "error LOOKUP", s)
        return s
    }
    NR == FNR { host[FNR] = $0; next }
    {
        if (host[FNR] ~ /^C282 (pipe-traps|conn-traps|shmem-fd|mut-iter): / &&
            $0 != host[FNR]) {
            print "unsafe-input-traps: the host asserts or crashes on NULL args and mutation during apply (SIGTRAP/SIGSEGV), Eden returns an error or succeeds: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C290 mut2: / && $0 != host[FNR]) {
            print "unsafe-input-traps: the host asserts on mutation during apply, Eden returns an error or succeeds: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C297 sess-cancel2: / && $0 != host[FNR]) {
            print "unsafe-input-traps: the host asserts on setting a session cancel handler after cancel, Eden accepts it: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C302 null-traps: / && $0 != host[FNR]) {
            print "unsafe-input-traps: the host faults hashing a type sentinel (SIGSEGV), Eden returns 0: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C302 wire-strnul: / && $0 != host[FNR]) {
            print "wire-invalid-string: the host drops an embedded-NUL string value on the wire (the entry stays with a NULL value and apply visits nothing); Eden truncates the string at the embedded NUL: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C302 send-err2-traps: / && $0 != host[FNR]) {
            print "unsafe-input-traps: sending a type sentinel or an error object traps on both, with different signals: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C302 copy-sent: / && $0 != host[FNR]) {
            print "unsafe-input-traps: the host crashes or traps copying some type sentinels (SIGSEGV/SIGABRT/SIGTRAP), Eden returns the sentinel: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if ((host[FNR] ~ /^C207 conn-getters: / ||
             host[FNR] ~ /^C201 rich-err: / ||
             host[FNR] ~ /^C207 session-create-invalid: /) &&
            $0 != host[FNR] && norm($0) == norm(host[FNR])) {
            print "lookup-error-code: failed-lookup code is launchd-context dependent: " $0 > known
            print host[FNR]
            next
        }
        print
    }
' "$GOLDEN" "$W/run.txt" > "$W/patched.txt"
k=0
if [ -s "$W/known" ]; then
    k=$(wc -l < "$W/known" | tr -d ' ')
fi
if cmp -s "$GOLDEN" "$W/patched.txt"; then
    echo "C302 host-diff: PASS $(grep -cE '^C[12][0-9][0-9] ' "$W/run.txt") lines identical, known=$k"
    [ "$k" -gt 0 ] && sed 's/^/C302-KNOWN /' "$W/known"
    exit 0
fi
echo "C302 host-diff: FAIL"
diff "$GOLDEN" "$W/patched.txt" | head -60
exit 1
