#!/bin/sh
# D0 backlog gates 2 and 4: accented strcoll ordering and a login-shell
# `locale` with LANG=en_US.UTF-8 must match the Apple host byte for byte.
# Expected output is generated at gate time (host probe + /usr/bin/locale).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D0-ext}
cd "$ROOT" || exit 2
mkdir -p "$OUT"

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

clang -O2 -std=c11 -o "$OUT/d0collate-host" "$HERE/D0-collate.c" \
    > "$OUT-host-build.log" 2>&1 || {
        echo "D0-ext: host probe build failed"; tail -10 "$OUT-host-build.log"; exit 2; }
LC_ALL=C TZ=UTC "$OUT/d0collate-host" > "$OUT.probe.host.txt" 2>&1
env -u LC_ALL LANG=en_US.UTF-8 TZ=UTC /usr/bin/locale > "$OUT.locale.host.txt" 2>&1

"$TC/usr/bin/clang" -O2 -std=c11 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/bin/d0collate" "$HERE/D0-collate.c" -lSystem \
    > "$OUT-build.log" 2>&1 || {
        echo "D0-ext: guest probe build failed"; tail -20 "$OUT-build.log"; exit 2; }
chmod 755 "$BUILD/sysroot/usr/bin/d0collate"

sh "$HERE/C8-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/D0-ext.serial.txt" \
    --stop-on 'D0END-42' --secs 600 > "$OUT-run.log" 2>&1 || {
        echo "D0-ext: boot failed (see $OUT-run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.probe.host.txt" "$OUT.locale.host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read().replace("\r", "")
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
a = next((i for i,l in enumerate(lines) if l.startswith("D0BEG-")), None)
b = next((i for i,l in enumerate(lines) if l.startswith("D0END-")), None)
seg = lines[a+1:b] if a is not None and b is not None else []
fail = 0
if not seg:
    print("  FAIL marker segment present: D0BEG/D0END missing"); fail += 1
rc = next((l for l in seg if l.startswith("D0RC-")), "")
print("  %s probe exit 0 (%s)" % ("PASS" if rc == "D0RC-42:0" else "FAIL", rc))
if rc != "D0RC-42:0": fail += 1

want_probe = [l.strip() for l in open(sys.argv[2]) if l.startswith("D0C-")]
got_probe = [l for l in seg if l.startswith("D0C-")]
for w in want_probe:
    ok = w in got_probe
    print("  %s %s" % ("PASS" if ok else "FAIL", w[:110]))
    if not ok: fail += 1

want_locale = [l.strip() for l in open(sys.argv[3]) if l.startswith(("LANG=", "LC_"))]
got_locale = [l for l in seg if l.startswith(("LANG=", "LC_"))]
for w in want_locale:
    ok = w in got_locale
    print("  %s %s" % ("PASS" if ok else "FAIL", w))
    if not ok: fail += 1
print("D0-EXT-GATE: %s" % ("PASS" if fail == 0 else "FAIL (%d differences)" % fail))
sys.exit(1 if fail else 0)
PY
