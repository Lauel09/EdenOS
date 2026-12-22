#!/bin/sh
# A9 gate (item 1): host-made .tar.gz (ustar AND Apple-default pax) list and
# extract byte-identically in the guest, and `tar --version` matches the
# host's shape.  The host-made fixtures are staged into the private sysroot's
# usr/local/bin/ tree so the guest sees them at /usr/local/bin/a9-fixture*.tar.gz.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
OUT=$ROOT/out/A9-bsdtar
NAME=A9-bsdtar
SERIAL=$ROOT/out/A9-bsdtar.serial.txt
FX=/tmp/a9-bsdtar-fixture

cd "$ROOT" || exit 1
mkdir -p "$OUT"

# Disk guard (COMMON section 2).
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/A9-*/root.img "$ROOT"/out/A9-*/vars.fd \
          "$ROOT"/out/A9-*/fat "$ROOT"/out/A9-*/root 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    echo "A9-bsdtar: disk under 10 GB, refusing to boot" >&2
    exit 2
fi

# 1. Build host-made fixtures (Apple /usr/bin/tar).
rm -rf "$FX" && mkdir -p "$FX/src/dir"
printf 'ALPHA-DATA-ravynOS-A9\n' > "$FX/src/alpha.txt"
printf 'BETA-DATA-ravynOS-A9\nsecond line\n' > "$FX/src/dir/beta.txt"
( cd "$FX/src" && COPYFILE_DISABLE=1 tar --format=ustar -czf "$FX/fixture.tar.gz" alpha.txt dir )
( cd "$FX/src" && COPYFILE_DISABLE=1 tar -czf "$FX/fixture-pax.tar.gz" alpha.txt dir )
# usr/local/bin/ is one of the sysroot trees xnu-boot.sh stages into root.img.
mkdir -p "$SYS/usr/local/bin"
cp "$FX/fixture.tar.gz" "$SYS/usr/local/bin/a9-fixture.tar.gz"
cp "$FX/fixture-pax.tar.gz" "$SYS/usr/local/bin/a9-fixture-pax.tar.gz"

CLEANUP() {
    rm -f "$SYS/usr/local/bin/a9-fixture.tar.gz" "$SYS/usr/local/bin/a9-fixture-pax.tar.gz"
    if [ -n "${SLOT:-}" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap CLEANUP EXIT HUP INT TERM

# Expected host values.
HOST_VER=$(tar --version 2>&1)
HOST_LIST_U=$(cd "$FX/src" && tar -tzf "$FX/fixture.tar.gz")
HOST_LIST_P=$(cd "$FX/src" && tar -tzf "$FX/fixture-pax.tar.gz")
HOST_A=$(cat "$FX/src/alpha.txt")
HOST_B=$(cat "$FX/src/dir/beta.txt")
printf '%s\n' "$HOST_VER" > "$FX/expected-version.txt"
printf '%s\n' "$HOST_LIST_U" > "$FX/expected-list-ustar.txt"
printf '%s\n' "$HOST_LIST_P" > "$FX/expected-list-pax.txt"
printf '%s\n' "$HOST_A" > "$FX/expected-alpha.txt"
printf '%s\n' "$HOST_B" > "$FX/expected-beta.txt"

# 2. Serial script (markers use $((6*7)) so the echoed command cannot match).
cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
rm -rf /tmp/a9x /tmp/a9xp; mkdir -p /tmp/a9x /tmp/a9xp
echo A9P$((6*7))B0
tar --version 2>&1; echo A9P$((6*7))E0:$?
echo A9P$((6*7))B1
tar -tzf /usr/local/bin/a9-fixture.tar.gz 2>&1; echo A9P$((6*7))E1:$?
echo A9P$((6*7))B2
tar -xzf /usr/local/bin/a9-fixture.tar.gz -C /tmp/a9x 2>&1; echo A9P$((6*7))E2:$?
echo A9P$((6*7))B3
cat /tmp/a9x/alpha.txt 2>&1; echo A9P$((6*7))E3:$?
echo A9P$((6*7))B4
cat /tmp/a9x/dir/beta.txt 2>&1; echo A9P$((6*7))E4:$?
echo A9P$((6*7))B5
tar -tzf /usr/local/bin/a9-fixture-pax.tar.gz 2>&1; echo A9P$((6*7))E5:$?
echo A9P$((6*7))DONE
EOF

# 3. Boot under a shared bootslot.
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
printf 'A9 %s %s bsdtar\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "A9-bsdtar: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'A9P42DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "A9-bsdtar: boot completed"
else
    echo "A9-bsdtar: boot command returned nonzero (see $OUT-run.log)" >&2
fi
CLEANUP
trap - EXIT HUP INT TERM

# 4. Compare guest output to host.
python3 - "$FX" "$OUT/serial.log" <<'PY'
import os, re, sys
fx, serial = sys.argv[1:3]
data = open(serial, errors="replace").read().replace("\r", "")
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r"A9P42B(\d+)", data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r"A9P42E(\d+):(\d+)", data)]
blocks = {}
for start, idx in begins:
    end = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if end is None:
        continue
    pend, rc = end
    chunk = data[start + len("A9P42B%d" % idx):pend]
    keep = []
    for raw in chunk.split("\n"):
        s = raw.rstrip(" \t")
        if not s.strip():
            continue
        # Drop tty echoes of typed commands/markers and shell prompt noise.
        if ("A9P" in s or "$((6*7))" in s or "2>&1" in s or "echo " in s
                or re.match(r"^(tar|cat|mount|mkdir|rm|sleep)\b", s.strip())
                or s.strip().startswith("# ")):
            continue
        s = re.sub(r"^.*?(?:echo|#)\s*", "", s)
        s = re.sub(r"A9P42[BE]\d+:?\$?\??", "", s)
        s = s.strip()
        if s:
            keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)

def expected(name):
    return open(os.path.join(fx, name), errors="replace").read().rstrip("\n")

checks = [
    (0, "version", "expected-version.txt"),
    (1, "list-ustar", "expected-list-ustar.txt"),
    (2, "extract-ustar-rc", None),
    (3, "alpha.txt bytes", "expected-alpha.txt"),
    (4, "beta.txt bytes", "expected-beta.txt"),
    (5, "list-pax", "expected-list-pax.txt"),
]
fail = 0
for idx, label, expfile in checks:
    got, rc = blocks.get(idx, ("<no output>", -1))
    if idx == 2:
        ok = (rc == 0)
        detail = "rc=%d" % rc
    else:
        exp = expected(expfile)
        ok = (got.strip() == exp.strip())
        detail = "" if ok else "guest=%r host=%r" % (got[:200], exp[:200])
    print("%-18s %-4s %s" % (label, "PASS" if ok else "FAIL", detail))
    if not ok:
        fail += 1
print()
if fail:
    print("A9-BSDTAR-GATE: FAIL (%d checks failed)" % fail)
    sys.exit(1)
print("A9-BSDTAR-GATE: PASS (out/A9-bsdtar)")
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
