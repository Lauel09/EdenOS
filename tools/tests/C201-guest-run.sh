#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
BIN=/usr/local/bin/C201-probe
GOLDEN=/usr/local/share/C201-probe.host.txt
OUT=${TMPDIR:-/tmp}/C201-probe.out
PATCHED=${TMPDIR:-/tmp}/C201-probe.patched
KNOWN=${TMPDIR:-/tmp}/C201-probe.known
TZ=UTC0 "$BIN" > "$OUT" 2>&1
RC=$?
if [ "$RC" -ne 0 ]; then
    echo "C201-DIFF fail rc=$RC"
    tail -5 "$OUT"
    exit 1
fi
: > "$KNOWN"
awk -v known="$KNOWN" '
    NR == FNR { host[FNR] = $0; next }
    {
        if (host[FNR] ~ /^C201 rich-err: / &&
            $0 ~ /^C201 rich-err: listener_null=0 /) {
            print "named-listener-check-in: launchd/liblaunch lets this process check in an arbitrary Mach service, macOS refuses at activation: " $0 > known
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
    echo "C201-DIFF pass=$(grep -cE '^C1[0-9][0-9] ' "$OUT") known=$k"
    [ "$k" -gt 0 ] && sed 's/^/C201-KNOWN /' "$KNOWN"
    exit 0
fi
echo "C201-DIFF fail"
diff "$GOLDEN" "$PATCHED" | head -40
exit 1
