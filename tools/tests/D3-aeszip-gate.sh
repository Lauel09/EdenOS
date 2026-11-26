#!/bin/bash
# D3 item 1 gate: WinZip AES-256 encrypted-zip interoperability between the
# Apple host bsdtar and the guest's Apple-libarchive bsdtar on the real
# clean-room CommonCrypto.  Host -> guest and guest -> host, foreground boot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
OUT=$ROOT/out/D3-aeszip
FX=/tmp/d3-aeszip-fixture
NAME=D3-aeszip
PW=pw123
HOST_PLAIN='SECRET-HOST-AES256-D3'
GUEST_PLAIN='SECRET-GUEST-AES256-D3'
cd "$ROOT" || exit 1
mkdir -p "$OUT"

# Disk guard (COMMON section 2).
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/D3-*/root.img "$ROOT"/out/D3-*/vars.fd \
          "$ROOT"/out/D3-*/fat "$ROOT"/out/D3-*/root 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D3-aeszip: FAIL disk $free GB (<10)"; exit 1; }

# 1. Host fixture, made with Apple bsdtar --format zip --options
#    zip:encryption=aes256 (SDK/Apple docs; host probe).  Host must read it.
rm -rf "$FX" && mkdir -p "$FX/src" "$FX/out"
printf '%s\n' "$HOST_PLAIN" > "$FX/src/secret.txt"
( cd "$FX/src" && /usr/bin/tar --format zip --options zip:encryption=aes256 \
      --passphrase "$PW" -cf "$FX/host.zip" secret.txt ) \
      > "$FX/host-create.log" 2>&1 || {
    echo "D3-aeszip: FAIL host could not create aes256 zip:"; cat "$FX/host-create.log"; exit 1; }
file "$FX/host.zip" | grep -q 'AES Encrypted' || {
    echo "D3-aeszip: FAIL host zip is not AES encrypted ($(file "$FX/host.zip"))"; exit 1; }
( cd "$FX/out" && /usr/bin/tar --passphrase "$PW" -xf "$FX/host.zip" ) \
      > "$FX/host-extract.log" 2>&1 || {
    echo "D3-aeszip: FAIL host could not extract its own aes256 zip:"; cat "$FX/host-extract.log"; exit 1; }
[ "$(cat "$FX/out/secret.txt" 2>/dev/null)" = "$HOST_PLAIN" ] || {
    echo "D3-aeszip: FAIL host round-trip bytes"; exit 1; }
mkdir -p "$SYS/usr/local/bin"
cp "$FX/host.zip" "$SYS/usr/local/bin/d3-host-aes.zip"

SERIAL=$ROOT/out/D3-aeszip.serial.txt
# Apple bsdtar --passphrase avoids the /dev/tty prompt over the serial line.
cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
rm -rf /tmp/d3z; mkdir -p /tmp/d3z/out /tmp/d3z/src
echo D3ZIP$((6*7))-B0
tar --passphrase pw123 -tvf /usr/local/bin/d3-host-aes.zip 2>&1; echo D3ZIP$((6*7))-E0:$?
echo D3ZIP$((6*7))-B1
tar --passphrase pw123 -xf /usr/local/bin/d3-host-aes.zip -C /tmp/d3z/out 2>&1; echo D3ZIP$((6*7))-E1:$?
echo D3ZIP$((6*7))-B2
cat /tmp/d3z/out/secret.txt 2>&1; echo D3ZIP$((6*7))-E2:$?
echo D3ZIP$((6*7))-B3
printf 'SECRET-GUEST-AES256-D3\n' > /tmp/d3z/src/plain.txt
tar --format zip --options zip:encryption=aes256 --passphrase pw123 -cf /tmp/d3z/guest.zip -C /tmp/d3z/src plain.txt 2>&1; echo D3ZIP$((6*7))-E3:$?
echo D3ZIP$((6*7))-HEXBEGIN
xxd -p -c 256 /tmp/d3z/guest.zip
echo D3ZIP$((6*7))-HEXEND
echo D3ZIP$((6*7))-DONE
EOF

SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/d3-host-aes.zip"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
SLOT=""
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D3 %s %s aeszip\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D3-aeszip: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$SERIAL" \
    --stop-on 'D3ZIP42-DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D3-aeszip: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a 'D3ZIP42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D3-aeszip: FAIL no completion marker in serial log"; exit 1; }

# 2. Compare guest output and reconstruct the guest-created zip.
python3 - "$FX" "$OUT/serial.log" "$GUEST_PLAIN" <<'PY'
import os, re, sys
fx, serial, guest_plain = sys.argv[1:4]
data = open(serial, errors="replace").read().replace("\r", "")
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r"D3ZIP42-B(\d+)", data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r"D3ZIP42-E(\d+):(\d+)", data)]
blocks = {}
for start, idx in begins:
    end = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if end is None:
        continue
    pend, rc = end
    chunk = data[start + len("D3ZIP42-B%d" % idx):pend]
    keep = []
    for raw in chunk.split("\n"):
        s = raw.strip()
        if not s:
            continue
        if "D3ZIP" in s or "$((6*7))" in s or "2>&1" in s or "echo " in s:
            continue
        if "passphrase" in s.lower() or s == "pw123":
            continue
        if re.match(r"^(printf|cat|tar|xxd|mount|rm|mkdir|sleep)\b", s):
            continue
        if s.startswith("# ") or s.startswith("sh-"):
            continue
        s = re.sub(r"^.*?(?:echo|#)\s*", "", s).strip()
        if s:
            keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)

fail = 0
def check(label, ok, detail=""):
    global fail
    print("%-28s %-4s %s" % (label, "PASS" if ok else "FAIL", detail))
    if not ok:
        fail += 1

got, rc = blocks.get(0, ("<no output>", -1))
check("guest list host zip", "secret.txt" in got and rc == 0, "rc=%d got=%r" % (rc, got[:120]))
got, rc = blocks.get(1, ("<no output>", -1))
check("guest extract host zip", rc == 0, "rc=%d got=%r" % (rc, got[:120]))
got, rc = blocks.get(2, ("<no output>", -1))
check("host->guest plaintext", got == "SECRET-HOST-AES256-D3", "got=%r" % got[:120])
got, rc = blocks.get(3, ("<no output>", -1))
check("guest create aes256 zip", rc == 0, "rc=%d got=%r" % (rc, got[:160]))

m = re.search(r"D3ZIP42-HEXBEGIN(.*?)D3ZIP42-HEXEND", data, re.S)
hexlines = ""
if m:
    for raw in m.group(1).split("\n"):
        s = raw.replace(" ", "").strip()
        if re.fullmatch(r"[0-9a-fA-F]+", s):
            hexlines += s
if not hexlines:
    check("guest zip hex transport", False, "no hex lines between markers")
else:
    with open(os.path.join(fx, "guest.zip.bin"), "wb") as f:
        f.write(bytes.fromhex(hexlines))
    check("guest zip hex transport", True, "%d bytes" % (len(hexlines)//2))
print()
if fail:
    print("D3-AESZIP-GATE: FAIL (%d checks failed)" % fail)
    sys.exit(1)
print("D3-AESZIP-GATE: PASS (%s; guest bytes pending host extract)" % os.environ.get("OUT", "out/D3-aeszip"))
PY
rc=$?
[ "$rc" -eq 0 ] || { rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit "$rc"; }

# 3. The host extracts the guest-created zip with Apple bsdtar.
rm -rf "$FX/hostout" && mkdir -p "$FX/hostout"
/usr/bin/tar --passphrase "$PW" -xf "$FX/guest.zip.bin" -C "$FX/hostout" \
    > "$FX/host-extract-guest.log" 2>&1
hxrc=$?
if [ "$hxrc" -ne 0 ]; then
    echo "host extract guest zip      FAIL rc=$hxrc"; cat "$FX/host-extract-guest.log"
else
    echo "host extract guest zip      PASS"
fi
got=$(cat "$FX/hostout/plain.txt" 2>/dev/null)
if [ "$got" = "$GUEST_PLAIN" ]; then
    echo "guest->host plaintext       PASS"
else
    echo "guest->host plaintext       FAIL got=$got"
    hxrc=1
fi

rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
if [ "$hxrc" -ne 0 ]; then
    echo "D3-AESZIP-GATE: FAIL (host side)"
    exit 1
fi
echo "D3-AESZIP-GATE: PASS ($OUT)"
