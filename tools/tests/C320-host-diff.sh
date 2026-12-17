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
[ -n "$BUILD" ] || { echo "C320-host-diff: FAIL no build dir" >&2; exit 1; }
SYSROOT=${SYSROOT:-$BUILD/sysroot-C320}
GOLDEN=$ROOT/tools/tests/C320-probe.host.txt
W="${TMPDIR:-/tmp}/c314diff.$$"
PROBE="$W/C320-probe-host"
LIBS="$W/libs"
mkdir -p "$W" "$LIBS"
ln -s "$SYSROOT/usr/lib/system/libxpc.dylib" "$LIBS/libxpc.dylib"
trap 'rm -rf "$W"' EXIT INT TERM
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations -Wno-nonnull \
    -o "$PROBE" "$ROOT/tools/tests/C320-probe.c"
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
        if (host[FNR] ~ /^C308 symbols spi: / && $0 != host[FNR]) {
            print "export-set: the host SDK dylib does not export xpc_mach_send_extract_right, Eden does: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C308 conn-state: resume=-1,5 / &&
            $0 ~ /^C308 conn-state: resume=0,0 /) {
            print "unsafe-input-traps: the host asserts on resume after cancel (SIGTRAP), Eden accepts it: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C314 bundle-service [23]: / &&
            $0 != host[FNR] && norm($0) == norm(host[FNR])) {
            print "lookup-error-code: failed-lookup code is launchd-context dependent (Apple unmanaged 141, Eden 3; cf. C113 managed golden 3): " $0 > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C314 bundle-service 4: / && $0 != host[FNR]) {
            print "unsafe-input-traps: the host segfaults on a NULL mach service name in xpc_session_create_mach_service, Eden returns a session: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^C314 copy-equal 1b: / && $0 != host[FNR]) {
            print "primitive-identity: Apple interns primitive objects (bool/null singletons, tagged small ints), Eden allocates fresh objects; xpc_equal matches: host=[" host[FNR] "] eden=[" $0 "]" > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^(C320 pipe [15]|C320 err 7): trap / &&
            $0 != host[FNR]) {
            print "unsafe-input-traps: the host asserts or crashes on invalid input (double pipe invalidate, NULL pipe name, sync send after cancel), Eden returns an error or survives: host=[" host[FNR] "] eden=[" $0 "]" > known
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
    echo "C320 host-diff: PASS $(grep -cE '^C[123][0-9][0-9] ' "$W/run.txt") lines identical, known=$k"
    [ "$k" -gt 0 ] && sed 's/^/C320-KNOWN /' "$W/known"
    exit 0
fi
echo "C320 host-diff: FAIL"
diff "$GOLDEN" "$W/patched.txt" | head -60
exit 1
