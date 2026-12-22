#!/bin/sh
# D5-hostbin/determinism.sh -- each committed host expectation must be stable
# across repeated host runs.  A probe whose output drifts (time, locale, path,
# key order) cannot be used for host-vs-guest parity and must be fixed.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BIN="$HERE/bin"
HOSTDIR="$HERE/host"
bad=0
n=0
for f in "$HOSTDIR"/*.txt; do
    name=$(basename "$f" .txt)
    [ "$name" = usrbin.host ] && continue
    bin="$BIN/$name"
    [ -x "$bin" ] || continue
    for i in 1 2 3; do
        python3 - "$bin" "$f" <<'PY' || bad=$((bad + 1))
import subprocess, sys
binp, wantp = sys.argv[1:]
want = open(wantp, 'rb').read()
try:
    p = subprocess.run([binp], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=30)
    data = p.stdout
except subprocess.TimeoutExpired as e:
    data = e.stdout or b''
got = b''.join(l.rstrip(b'\r\n') + b'\n' for l in data.splitlines()
               if l.lstrip().startswith(b'D5P:'))
if got != want:
    print('DRIFT %s: want=%r got=%r' % (binp, want[:120], got[:120]))
    sys.exit(1)
PY
    done
    n=$((n + 1))
done
echo "determinism: $n probes x 3 host runs"
if [ "$bad" -ne 0 ]; then
    echo "determinism: FAIL $bad drift(s)"
    exit 1
fi
echo "determinism: PASS all committed host outputs stable"
