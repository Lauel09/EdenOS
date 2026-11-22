#!/bin/sh
# A9 gate (item 4): `man ls` renders in the guest via man(1) + the clean-room
# mandoc(1) renderer over the shipped ls.1 page.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/A9-man
SERIAL=$ROOT/out/A9-man.serial.txt
NAME=A9-man

cd "$ROOT" || exit 1
mkdir -p "$OUT"
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/A9-*/root.img "$ROOT"/out/A9-*/vars.fd \
          "$ROOT"/out/A9-*/fat "$ROOT"/out/A9-*/root 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then
    echo "A9-man: disk under 10 GB, refusing to boot" >&2
    exit 2
fi

SLOT=
CLEANUP() {
    if [ -n "${SLOT:-}" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap CLEANUP EXIT HUP INT TERM

cat > "$SERIAL" <<'EOF'
sleep 3
echo A9M$((6*7))B0
MANPAGER=cat MANPATH=/usr/local/bin man ls 2>&1; echo A9M$((6*7))E0:$?
echo A9M$((6*7))B1
mandoc /usr/share/man/man1/ls.1 2>&1 | head -5; echo A9M$((6*7))E1:$?
echo A9M$((6*7))DONE
EOF

while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
printf 'A9 %s %s man\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "A9-man: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'A9M42DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "A9-man: boot completed"
else
    echo "A9-man: boot command returned nonzero (see $OUT-run.log)" >&2
fi
CLEANUP
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" <<'PY'
import re, sys
data = open(sys.argv[1], errors="replace").read().replace("\r", "")
m = re.search(r"A9M42B0(.*?)A9M42E0:(\d+)", data, re.S)
block, rc = (m.group(1), int(m.group(2))) if m else ("", -1)
keep = []
for raw in block.split("\n"):
    s = raw.strip()
    if not s: continue
    if ("A9M" in s or "$((6*7))" in s or "2>&1" in s or "echo " in s
            or s.startswith("# ") or s.startswith("MANPAGER")):
        continue
    keep.append(s)
out = "\n".join(keep)
need = ["NAME", "list directory contents", "SYNOPSIS", "DESCRIPTION"]
fail = 0
for token in need:
    ok = token in out
    print("%-24s %s" % ("contains " + token, "PASS" if ok else "FAIL"))
    if not ok: fail += 1
if rc != 0:
    print("man ls rc=%d FAIL" % rc); fail += 1
else:
    print("man ls rc                    PASS")
if "No manual entry" in out:
    print("No manual entry FAIL"); fail += 1
if fail:
    print("A9-MAN-GATE: FAIL (%d)" % fail)
    sys.exit(1)
print("A9-MAN-GATE: PASS (out/A9-man)")
PY
prc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$prc"
