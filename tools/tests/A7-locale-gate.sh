#!/bin/sh
# A7 UTF-8 locale gate.  One multi-user boot runs A7-locale.c in the guest;
# every line must match the Apple host probe (/tmp/a7-locale-host) exactly.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/A7-locale}
cd "$ROOT" || exit 2

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
"$TC/usr/bin/clang" -O2 -std=gnu11 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/bin/a7locale" "$HERE/A7-locale.c" -lSystem \
    > "$OUT-build.log" 2>&1 || { echo "A7-locale: probe build failed"; exit 2; }

sh "$HERE/Z5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/A7-locale.serial.txt" \
    --stop-on 'A7LOCALEEND-42' > "$OUT-run.log" 2>&1 || {
        echo "A7-locale: boot failed (see $OUT-run.log)"; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
expect = {
 "A7LC-ENUS":   "en_US.UTF-8",
 "A7LC-CUTF8":  "C.UTF-8",
 "A7LC-CTYPE":  "en_US.UTF-8",
 "A7WC-ASCII":  "1",
 "A7WC-LATIN1": "1",
 "A7WC-CJK":    "2",
 "A7WC-HIRAGANA":"2",
 "A7MBS-N":     "3",
 "A7MBS-W1":    "41",
 "A7MBS-W2":    "e9",
 "A7MBS-W3":    "4e16",
}
ok = True
for k, v in expect.items():
    got = next((l.split("=",1)[1] for l in lines if l.startswith(k+"=")), None)
    good = got == v
    ok &= good
    print("%-14s got=%-14s want=%-14s %s" % (k, got, v, "OK" if good else "FAIL"))
rc0 = any(l == "A7LOCALE-RC=0" for l in lines)
print("probe exit 0                :", rc0)
ok &= rc0
print("A7-LOCALE-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
