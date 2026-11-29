#!/bin/bash
# E4: one boot, dump a list of IORegistry classes the guest actually has.
# Evidence for candidate selection; takes/releases one bootslot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=$RT/coord
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
OUT=out/E4-survey
fail() { echo "E4-survey: FAIL $*"; exit 1; }
cd "$ROOT" || exit 2
sh tools/tests/E4-build-ioreg.sh >/dev/null 2>&1 || fail "probe build"

CLASSES="IOResources IOBSD IOService IOPlatformExpertDevice IOPlatformDevice IOCPU \
IOPCIBridge IOPCIDevice IOMedia IOCDMedia IODVDMedia IOBDMedia \
IOCDMediaBSDClient IODVDBlockStorageDevice IOUSBInterface IOFireWireNub \
IOHIDInterface IOEthernetController IONetworkStack IOSMBusController \
AppleSMBIOS IOFramebuffer IOStorage IOSerialStreamSync"
INPUT=$TMP/E4-survey-input.txt
mkdir -p "$TMP"
{
  printf '/usr/local/bin/E4-ioreg'
  for c in $CLASSES; do printf ' class %s' "$c"; done
  printf '\n'
  for c in IOPlatformDevice IOPCIDevice IOMedia IOFramebuffer; do printf '/usr/local/bin/E4-names %s\n' "$c"; done
  printf 'echo "E4-SURVEY-$((6*7))"\n'
} > "$INPUT"

SLOT=
release() { if [ -n "$SLOT" ]; then rm -f "$COORD/$SLOT/owner" 2>/dev/null || true; rmdir "$COORD/$SLOT" 2>/dev/null || true; SLOT=; fi; }
trap release EXIT HUP INT TERM
while :; do
  for n in 1 2 3; do if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break; fi; done
  [ -n "$SLOT" ] && break
  sleep 20
done
printf 'E4 %s %s survey\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "E4-survey: took $SLOT"
tools/xnu-boot.sh --fast --boot-args -s --serial-expect '# ' --serial-input "$INPUT" \
  --stop-on 'E4-SURVEY-42' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
[ "$rc" -eq 0 ] || fail "boot rc=$rc (see $OUT-run.log)"
tr -d '\r' < "$OUT/serial.log" | grep -a '^E4C ' | sort -u
echo "E4-survey: PASS (out=$OUT)"
