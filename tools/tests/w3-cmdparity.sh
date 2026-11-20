#!/bin/sh
# w3-cmdparity.sh -- run a fixed command list on the host Mac and in the guest
# (one -s boot), normalize only what must differ, and print a per-command
# PASS/DIFF table.  On macOS these tools are Apple's file_cmds/text_cmds/
# shell_cmds; when the FreeBSD port differs, the host wins.
#
# Usage: sh tools/tests/w3-cmdparity.sh [out-name]
#        W3_PARITY_NOFAIL=1 sh ...   # print table but always exit 0
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(CDPATH= cd -- "$ROOT/../../.." && pwd)/coord
NAME=${1:-cmdparity}
OUT=$ROOT/out/W3-$NAME
CMDS=$HERE/w3-parity-cmds.txt
# xnu-boot.sh does `rm -rf "$OUT"`, so keep the generated serial script beside
# the out dir, not inside it.
SERIAL=$ROOT/out/W3-$NAME.serial.txt

cd "$ROOT" || exit 1
rm -rf "$OUT"
mkdir -p "$OUT"

# Disk guard (COMMON section 2).
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -f "$ROOT"/out/W3-*/root.img "$ROOT"/out/W3-*/vars.fd \
          "$ROOT"/out/W3-*/fat 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    echo "w3-cmdparity: disk under 10 GB, refusing to boot" >&2
    exit 2
fi

# 1. Generate the guest serial script (setup + a hidden hostname probe + one
#    block per command).  Markers use $((6*7)) so the echoed command line
#    never contains the literal marker (COMMON section 4).
python3 - "$CMDS" "$SERIAL" <<'PY'
import sys
cmds_file, out = sys.argv[1:3]
setup = [
    "sleep 3",  # let the shell settle before typing setup commands
    "mount -uw /",  # single-user root is read-only
    # No mkdir/printf in the guest yet: flat /tmp files via echo only.
    "echo alpha > /tmp/w3-a.txt",
    "echo beta >> /tmp/w3-a.txt",
    "echo gamma >> /tmp/w3-a.txt",
    "echo 'hello ravyn world' > /tmp/w3-t.txt",
    "echo foo > /tmp/w3-rep.txt",
    "echo bar >> /tmp/w3-rep.txt",
    "echo foo >> /tmp/w3-rep.txt",
    "echo b > /tmp/w3-sortme.txt",
    "echo a >> /tmp/w3-sortme.txt",
    "echo c >> /tmp/w3-sortme.txt",
    "gzip -c /tmp/w3-t.txt > /tmp/w3-t.txt.gz",
]
def marker(kind, n):
    return "W3P$((6*7))%s%s" % (kind, n)
with open(out, "w") as f:
    for line in setup:
        f.write(line + "\n")
    # hidden probe block 99: hostname, for normalization
    f.write("echo " + marker("B", 99) + "\n")
    f.write("hostname 2>&1\n")
    f.write("echo " + marker("E", 99) + ":$?\n")
    n = 0
    for raw in open(cmds_file):
        line = raw.rstrip("\r\n")
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, cmd = line.split("|", 1)
        f.write("echo " + marker("B", n) + "\n")
        f.write(cmd + " 2>&1\n")
        f.write("echo " + marker("E", n) + ":$?\n")
        n += 1
    f.write("echo W3P$((6*7))DONE\n")
PY

# 2. Boot the guest under a shared bootslot (COMMON section 2).
SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    sleep 20
done
printf 'W3 %s %s cmdparity\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "w3-cmdparity: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s \
        --serial-input "$SERIAL" \
        --stop-on 'W3P42DONE' \
        --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "w3-cmdparity: boot completed"
else
    echo "w3-cmdparity: boot command returned nonzero (see $OUT-run.log)" >&2
fi
release
trap - EXIT HUP INT TERM

# 3. Run the same commands on the host, extract guest blocks, normalize, diff.
python3 - "$CMDS" "$OUT/serial.log" <<'PY'
import os, re, socket, subprocess, sys

cmds_file, serial_log = sys.argv[1:3]
setup = [
    "echo alpha > /tmp/w3-a.txt",
    "echo beta >> /tmp/w3-a.txt",
    "echo gamma >> /tmp/w3-a.txt",
    "echo 'hello ravyn world' > /tmp/w3-t.txt",
    "echo foo > /tmp/w3-rep.txt",
    "echo bar >> /tmp/w3-rep.txt",
    "echo foo >> /tmp/w3-rep.txt",
    "echo b > /tmp/w3-sortme.txt",
    "echo a >> /tmp/w3-sortme.txt",
    "echo c >> /tmp/w3-sortme.txt",
    "gzip -c /tmp/w3-t.txt > /tmp/w3-t.txt.gz",
]
for line in setup:
    subprocess.run(["/bin/sh", "-c", line], cwd="/tmp")

cmds = []
for raw in open(cmds_file):
    line = raw.rstrip("\r\n")
    if not line.strip() or line.lstrip().startswith("#"):
        continue
    name, cmd = line.split("|", 1)
    cmds.append((name, cmd))

# --- guest block extraction ------------------------------------------------
data = open(serial_log, "r", errors="replace").read().replace("\r", "")
# The tty echoes typed commands at the same time as command output, so a
# marker line can have echo fragments glued to it.  Match markers as
# substrings of the raw log, not anchored whole lines.
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r"W3P42B(\d+)", data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r"W3P42E(\d+):(\d+)", data)]
blocks = {}
for start, idx in begins:
    match = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if match is None:
        continue
    pend, rc = match
    chunk = data[start + len("W3P42B%d" % idx):pend]
    keep = []
    for raw in chunk.split("\n"):
        s = raw.strip()
        if not s or s.startswith("# ") or "W3P$((6*7" in s:
            continue
        keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)

guest_host = blocks.get(99, ("", 0))[0].split("\n")[0].strip()
host_host = socket.gethostname()

def norm(s, gethost):
    s = s.replace("\r", "")
    s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
    for h in (host_host, guest_host):
        if h:
            s = s.replace(h, "HOST")
    s = re.sub(r"\b[A-Z][a-z]{2} +[A-Z][a-z]{2} +\d{1,2} \d\d:\d\d:\d\d [A-Z]+ \d{4}\b", "DATE", s)
    s = re.sub(r"[ \t]+\n", "\n", s)
    return s.strip("\n")

print("%-12s %-6s %s" % ("COMMAND", "RESULT", "DETAIL"))
print("%-12s %-6s %s" % ("-------", "------", "------"))
nfail = 0
for n, (name, cmd) in enumerate(cmds):
    p = subprocess.run(["/bin/sh", "-c", cmd], cwd="/tmp",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    host_out = p.stdout.decode("utf-8", "replace")
    guest_out, grc = blocks.get(n, ("<no guest output>", -1))
    h, g = norm(host_out, True), norm(guest_out, False)
    if h == g and p.returncode == grc:
        print("%-12s %-6s %s" % (name, "PASS", "rc=%d" % grc))
    else:
        nfail += 1
        detail = []
        if h != g:
            detail.append("host=%r guest=%r" % (h[:160], g[:160]))
        if p.returncode != grc:
            detail.append("rc host=%d guest=%d" % (p.returncode, grc))
        print("%-12s %-6s %s" % (name, "DIFF", " | ".join(detail)))
print()
print("TOTAL %d commands, %d PASS, %d DIFF" % (len(cmds), len(cmds) - nfail, nfail))
sys.exit(0 if nfail == 0 else 1)
PY
rc=$?

# Keep logs; free bulky boot images (COMMON section 2).
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"

if [ "${W3_PARITY_NOFAIL:-0}" = 1 ]; then
    echo "w3-cmdparity: table complete (NOFAIL), see $OUT/serial.log"
    exit 0
fi
exit "$rc"
