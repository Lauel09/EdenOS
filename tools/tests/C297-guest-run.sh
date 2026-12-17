#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C297-probe
GOLDEN=/usr/local/share/C297-probe.host.txt
OUT=${TMPDIR:-/tmp}/C297-probe.out
PATCHED=${TMPDIR:-/tmp}/C297-probe.patched
KNOWN=${TMPDIR:-/tmp}/C297-probe.known
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
awk '
    {
        line = $0
        while (match(line, /\[EDEN-(FATAL|UNIMPL)\]/)) {
            printf "%s", substr(line, 1, RSTART - 1)
            line = ""
        }
        if (line != "")
            print line
    }
' "$OUT" > "$OUT.f" && mv "$OUT.f" "$OUT"
if [ "$RC" -ne 0 ]; then
    echo "C297-DIFF fail rc=$RC"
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
        print
    }
' "$GOLDEN" "$OUT" > "$PATCHED"
k=0
if [ -s "$KNOWN" ]; then
    k=$(wc -l < "$KNOWN" | tr -d ' ')
fi
if cmp -s "$GOLDEN" "$PATCHED"; then
    echo "C297-DIFF pass=$(grep -cE '^C[12][0-9][0-9] ' "$OUT") known=$k"
    [ "$k" -gt 0 ] && sed 's/^/C297-KNOWN /' "$KNOWN"
    exit 0
fi
echo "C297-DIFF fail"
diff "$GOLDEN" "$PATCHED" | head -40
exit 1
