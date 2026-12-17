#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C320-probe
GOLDEN=/usr/local/share/C320-probe.host.txt
OUT=${TMPDIR:-/tmp}/C320-probe.out
ERR=${TMPDIR:-/tmp}/C320-probe.err
PATCHED=${TMPDIR:-/tmp}/C320-probe.patched
KNOWN=${TMPDIR:-/tmp}/C320-probe.known
TZ=UTC0 "$BIN" > "$OUT" 2> "$ERR"
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C320-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
: > "$KNOWN"
awk -v known="$KNOWN" '
    function norm(line,   s) {
        s = line
        gsub(/error 141 - Reentrancy avoided/, "error LOOKUP", s)
        gsub(/error 3 - No such process/, "error LOOKUP", s)
        gsub(/error 1 - Operation not permitted/, "error LOOKUP", s)
        return s
    }
    NR == FNR { host[FNR] = $0; next }
    {
        if (host[FNR] ~ /^C201 rich-err: / &&
            $0 ~ /^C201 rich-err: listener_null=0 /) {
            print "named-listener-check-in: launchd/liblaunch lets this process check in an arbitrary Mach service, macOS refuses at activation: " $0 > known
            print host[FNR]
            next
        }
        if ((host[FNR] ~ /^C207 conn-getters: / ||
             host[FNR] ~ /^C201 rich-err: / ||
             host[FNR] ~ /^C207 session-create-invalid: /) &&
            $0 != host[FNR] && norm($0) == norm(host[FNR])) {
            print "lookup-error-code: failed-lookup code is launchd-context dependent (Apple unmanaged 141, Eden 3; cf. C113 managed golden 3): " $0 > known
            print host[FNR]
            next
        }
        if (host[FNR] ~ /^(C282 (pipe-traps|conn-traps|shmem-fd|mut-iter)|C290 mut2): / &&
            $0 != host[FNR]) {
            print "unsafe-input-traps: the host asserts or crashes on NULL args and mutation during apply (SIGTRAP/SIGSEGV), Eden returns an error or succeeds: host=[" host[FNR] "] eden=[" $0 "]" > known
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
' "$GOLDEN" "$OUT" > "$PATCHED"
k=0
if [ -s "$KNOWN" ]; then
    k=$(wc -l < "$KNOWN" | tr -d ' ')
fi
if cmp -s "$GOLDEN" "$PATCHED"; then
    echo "C320-DIFF pass=$(grep -cE '^C[123][0-9][0-9] ' "$OUT") known=$k"
    [ "$k" -gt 0 ] && sed 's/^/C320-KNOWN /' "$KNOWN"
    exit 0
fi
echo "C320-DIFF fail"
echo "counts golden=$(wc -l < "$GOLDEN" | tr -d ' ') guest=$(wc -l < "$OUT" | tr -d ' ')"
diff -U2 "$GOLDEN" "$PATCHED" | head -80
echo "key-summary"
awk '
    NR == FNR {
        key = $1 " " $2
        host[key] = $0
        order[++n] = key
        next
    }
    {
        key = $1 " " $2
        seen[key]++
        if (!(key in host))
            print "GUEST-EXTRA " $0
        else if (host[key] != $0)
            print "GUEST-CHG host=[" host[key] "] guest=[" $0 "]"
    }
    END {
        for (i = 1; i <= n; i++)
            if (!(order[i] in seen))
                print "GUEST-MISSING " host[order[i]]
        for (k in seen)
            if (seen[k] > 1)
                print "GUEST-DUP " k " x" seen[k]
    }
' "$GOLDEN" "$OUT" | head -60
echo "stderr-tail"
tail -5 "$ERR"
exit 1
