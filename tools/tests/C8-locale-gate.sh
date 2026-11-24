#!/bin/sh
# C8 backlog item 2 gate: setlocale("en_US.UTF-8"), strftime("%c"),
# localeconv() and strcoll() ordering in the guest must equal the Apple host.
# The same source is compiled twice: native for the host probe, against the
# private ravynOS SDK for the guest.  Expected output is generated at gate
# time, never hard-coded.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/C8-locale}
cd "$ROOT" || exit 2
mkdir -p "$OUT"

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

clang -O2 -std=c11 -o "$OUT/c8locale-host" "$HERE/C8-locale.c" \
    > "$OUT-host-build.log" 2>&1 || {
        echo "C8-locale: host probe build failed"; tail -10 "$OUT-host-build.log"; exit 2; }
TZ=UTC LC_ALL=C "$OUT/c8locale-host" > "$OUT.host.txt" 2>&1

"$TC/usr/bin/clang" -O2 -std=c11 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/bin/c8locale" "$HERE/C8-locale.c" -lSystem \
    > "$OUT-build.log" 2>&1 || {
        echo "C8-locale: guest probe build failed"; tail -20 "$OUT-build.log"; exit 2; }
chmod 755 "$BUILD/sysroot/usr/bin/c8locale"

sh "$HERE/C8-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/C8-locale.serial.txt" \
    --stop-on 'C8END-42' --secs 600 > "$OUT-run.log" 2>&1 || {
        echo "C8-locale: boot failed (see $OUT-run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read().replace("\r", "")
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
a = next((i for i,l in enumerate(lines) if l.startswith("C8BEG-")), None)
b = next((i for i,l in enumerate(lines) if l.startswith("C8END-")), None)
seg = lines[a+1:b] if a is not None and b is not None else []
want = {}
for l in open(sys.argv[2]):
    l = l.strip()
    if l.startswith("C8L-") and "=" in l:
        k, v = l.split("=", 1); want[k] = v
got = {}
for l in seg:
    if l.startswith("C8L-") and "=" in l:
        k, v = l.split("=", 1); got[k] = v
fail = 0
if not seg:
    print("  FAIL marker segment present: C8BEG/C8END missing from serial.log")
    fail += 1
rc = next((l for l in seg if l.startswith("C8RC-")), "")
print("  %s probe exit 0 (%s)" % ("PASS" if rc == "C8RC-42:0" else "FAIL", rc))
if rc != "C8RC-42:0": fail += 1
for k in sorted(want):
    ok = got.get(k) == want[k]
    print("  %s %-24s guest=%r host=%r" %
          ("PASS" if ok else "FAIL", k, got.get(k), want[k]))
    if not ok: fail += 1
print("C8-LOCALE-GATE: %s (%d/%d fields match Apple host)" %
      ("PASS" if fail == 0 else "FAIL", len(want) - (fail - (rc != "C8RC-42:0")), len(want)))
sys.exit(1 if fail else 0)
PY
