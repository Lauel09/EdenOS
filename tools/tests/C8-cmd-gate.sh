#!/bin/sh
# C8 backlog item 3 gate: `locale -a` and `locale` from Apple's adv_cmds
# source, built for the guest, must match the Apple host's command format
# and include en_US.UTF-8 / C.  Multi-user boot; host output is generated
# from /usr/bin/locale at gate time.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/C8-cmd}
cd "$ROOT" || exit 2
mkdir -p "$OUT"

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

# Apple's locale semantics must reproduce the host command before we trust
# the guest.  Built natively for the host, then against the private SDK.
clang -O2 -std=c11 -o "$OUT/locale-host" "$HERE/C8-locale-cmd.c" \
    > "$OUT-host-build.log" 2>&1 || {
        echo "C8-cmd: host build of Apple locale port failed"; tail -20 "$OUT-host-build.log"; exit 2; }
LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 "$OUT/locale-host" > "$OUT.host.env" 2>&1
LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 /usr/bin/locale > "$OUT.host.ref" 2>&1
diff -u "$OUT.host.ref" "$OUT.host.env" > "$OUT.host.diff" 2>&1 || {
    echo "C8-cmd: Apple source does not match host /usr/bin/locale"; head -30 "$OUT.host.diff"; exit 2; }

"$TC/usr/bin/clang" -O2 -std=c11 --sysroot="$SDK" \
    -mmacos-version-min=10.15 -o "$BUILD/sysroot/usr/bin/locale" \
    "$HERE/C8-locale-cmd.c" -lSystem \
    > "$OUT-build.log" 2>&1 || {
        echo "C8-cmd: guest build failed"; tail -20 "$OUT-build.log"; exit 2; }
chmod 755 "$BUILD/sysroot/usr/bin/locale"
LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 /usr/bin/locale -a \
    | grep -E '^(C|POSIX|C\.UTF-8|en_US\.UTF-8)$' > "$OUT.host.list"

sh "$HERE/C8-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/C8-cmd.serial.txt" \
    --stop-on 'C8END-42' --secs 600 > "$OUT-run.log" 2>&1 || {
        echo "C8-cmd: boot failed (see $OUT-run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.host.env" "$OUT.host.list" <<'PY'
import sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read().replace("\r", "").splitlines()
lines = [l.strip() for l in s]
a = next((i for i,l in enumerate(lines) if l.startswith("C8BEG-")), None)
b = next((i for i,l in enumerate(lines) if l.startswith("C8END-")), None)
seg = lines[a+1:b] if a is not None and b is not None else []
fail = 0
def chk(ok, name, why):
    global fail
    print("  %s %s" % ("PASS" if ok else "FAIL", name))
    if not ok: print("       reason: %s" % why); fail += 1

chk(bool(seg), "marker segment present", "C8BEG/C8END missing")
listing = sorted({l for l in seg if l in ("C","POSIX","C.UTF-8","en_US.UTF-8")})
want_list = sorted(set(x.strip() for x in open(sys.argv[3]) if x.strip()))
chk(listing == want_list, "locale -a includes C and en_US.UTF-8",
    "guest=%r host=%r" % (listing, want_list))
chk(all(not l.startswith(("'", '"')) for l in listing), "locale -a format",
    "guest lines quoted: %r" % listing)
rc_a = next((l for l in seg if l.startswith("C8ALLC-")), "")
rc_e = next((l for l in seg if l.startswith("C8ENV-")), "")
chk(rc_a == "C8ALLC-42:0" and rc_e == "C8ENV-42:0", "command exit 0",
    "got %r / %r" % (rc_a, rc_e))
import re as _re
env_re = _re.compile(r'^(LANG|LC_ALL|LC_COLLATE|LC_CTYPE|LC_MESSAGES|LC_MONETARY|LC_NUMERIC|LC_TIME)=("[^"]*"|)$')
want_env = [l.strip() for l in open(sys.argv[2]) if env_re.match(l.strip())]
got_env = [l for l in seg if env_re.match(l)]
chk(got_env == want_env, "locale output = host format/values",
    "guest=%r host=%r" % (got_env, want_env))
print("C8-CMD-GATE: %s" % ("PASS" if fail == 0 else "FAIL (%d)" % fail))
sys.exit(1 if fail else 0)
PY
