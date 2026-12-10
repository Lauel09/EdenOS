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
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
NAME=${1:-cmdparity}
OUT=$ROOT/out/W3-$NAME
CMDS=${2:-$HERE/w3-parity-cmds.txt}
# xnu-boot.sh does `rm -rf "$OUT"`, so keep the generated serial script beside
# the out dir, not inside it.  Snapshot the command list once so editing it
# mid-run cannot desync the guest script from the host comparison.
SERIAL=$ROOT/out/W3-$NAME.serial.txt
CMDSNAP=$ROOT/out/W3-$NAME.cmds.txt
cp "$CMDS" "$CMDSNAP"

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
python3 - "$CMDSNAP" "$SERIAL" <<'PY'
import sys
cmds_file, out = sys.argv[1:3]
setup = [
    "sleep 3",  # let the shell settle before typing setup commands
    "mount -uw /",  # single-user root is read-only
    "rm -f /tmp/w3-a.txt /tmp/w3-t.txt /tmp/w3-t.txt.gz /tmp/w3-rep.txt /tmp/y4-ed.txt",
    "rm -f /tmp/w3-sortme.txt /tmp/w3-tee.txt /tmp/w3-touch.txt /tmp/w3-link",
    "rm -rf /tmp/w3dir",
    # No printf in the guest yet: flat /tmp files via echo only.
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
    "rm -f /tmp/w3-j1 /tmp/w3-j2 /tmp/w3-c1 /tmp/w3-c2 /tmp/w3spa* /tmp/w3-fifo /tmp/w3-broken /tmp/w3-sed.txt",
    "echo '1 apple' > /tmp/w3-j1",
    "echo '2 banana' >> /tmp/w3-j1",
    "echo '1 red' > /tmp/w3-j2",
    "echo '3 green' >> /tmp/w3-j2",
    "echo a > /tmp/w3-c1",
    "echo b >> /tmp/w3-c1",
    "echo c >> /tmp/w3-c1",
    "echo b > /tmp/w3-c2",
    "echo c >> /tmp/w3-c2",
    "echo d >> /tmp/w3-c2",
    "echo 1 > /tmp/w3-nums.txt",
    "echo 2 >> /tmp/w3-nums.txt",
    "echo 3 >> /tmp/w3-nums.txt",
    "echo alpha > /tmp/y4-ed.txt",
    # Z4: fixtures for the new developer/network tools.  A single script keeps
    # the in-guest serial short (the tty drops bytes on long typed lines).
    # Short lines only: an 80-column guest tty wrapped the single long
    # printf fixture and dropped its head, so build the script incrementally.
    "printf '%s\\n' 'old' > /tmp/z4-p.txt",
    "printf '%s\\n' '--- a' '+++ b' '@@ -1 +1 @@' '-old' '+new' > /tmp/z4-p.diff",
    "echo 'patch -s /tmp/z4-p.txt /tmp/z4-p.diff' >/tmp/z4-pp.sh",
    "echo 'cat /tmp/z4-p.txt' >>/tmp/z4-pp.sh",
]
def marker(kind, n):
    return "W3P$((6*7))%s%s" % (kind, n)
with open(out, "w") as f:
    # X1: the serial sender types one line per second; a 54-command table at
    # three lines per command overran the guest tty under sprint-3 load and
    # dropped bytes.  Collapse setup into short ';'-joined lines and emit one
    # line per command.  Extraction below is marker-substring based, so the
    # echoed command line does not disturb block boundaries.
    # Z4: two per line, not four.  Four short fixture lines joined exceeded
    # the 80-column guest tty and the head of the line was dropped.
    for i in range(0, len(setup), 2):
        f.write("; ".join(setup[i:i + 2]) + "\n")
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
        # Y4: emit the end marker on the SAME shell line, after the command
        # finishes.  A third line typed while the command is still writing
        # output raced with that output and interleaved the echo into it.
        # The echoed command contains the literal "$((6*7))", so it cannot
        # match the extracted "W3P42E<n>:<rc>" marker (COMMON section 4).
        f.write("echo " + marker("B", n) + "\n")
        f.write(cmd + " 2>&1; y4rc=$?; echo " + marker("E", n) + ":$y4rc\n")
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
    # Defensive: drop any stray slot still owned by this PID.
    for d in "$COORD"/bootslot.*; do
        [ -f "$d/owner" ] || continue
        if grep -q "^W3 $$ " "$d/owner" 2>/dev/null; then
            rm -f "$d/owner"; rmdir "$d" 2>/dev/null || true
        fi
    done
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
printf 'W3 %s %s cmdparity\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "w3-cmdparity: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s \
        --serial-input "$SERIAL" \
        --stop-on 'W3P42DONE' \
        --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "w3-cmdparity: boot completed"
else
    echo "w3-cmdparity: boot command returned nonzero (see $OUT-run.log)" >&2
fi
release
trap - EXIT HUP INT TERM

# 3. Run the same commands on the host, extract guest blocks, normalize, diff.
python3 - "$CMDSNAP" "$OUT/serial.log" <<'PY'
import os, re, socket, subprocess, sys

cmds_file, serial_log = sys.argv[1:3]
setup = [
    "rm -f /tmp/w3-a.txt /tmp/w3-t.txt /tmp/w3-t.txt.gz /tmp/w3-rep.txt /tmp/y4-ed.txt",
    "rm -f /tmp/w3-sortme.txt /tmp/w3-tee.txt /tmp/w3-touch.txt /tmp/w3-link",
    "rm -rf /tmp/w3dir",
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
    "rm -f /tmp/w3-j1 /tmp/w3-j2 /tmp/w3-c1 /tmp/w3-c2 /tmp/w3spa* /tmp/w3-fifo /tmp/w3-broken /tmp/w3-sed.txt",
    "echo '1 apple' > /tmp/w3-j1",
    "echo '2 banana' >> /tmp/w3-j1",
    "echo '1 red' > /tmp/w3-j2",
    "echo '3 green' >> /tmp/w3-j2",
    "echo a > /tmp/w3-c1",
    "echo b >> /tmp/w3-c1",
    "echo c >> /tmp/w3-c1",
    "echo b > /tmp/w3-c2",
    "echo c >> /tmp/w3-c2",
    "echo d >> /tmp/w3-c2",
    "echo 1 > /tmp/w3-nums.txt",
    "echo 2 >> /tmp/w3-nums.txt",
    "echo 3 >> /tmp/w3-nums.txt",
    "echo alpha > /tmp/y4-ed.txt",
    # Z4: fixtures for the new developer/network tools.  A single script keeps
    # the in-guest serial short (the tty drops bytes on long typed lines).
    # Short lines only: an 80-column guest tty wrapped the single long
    # printf fixture and dropped its head, so build the script incrementally.
    "printf '%s\\n' 'old' > /tmp/z4-p.txt",
    "printf '%s\\n' '--- a' '+++ b' '@@ -1 +1 @@' '-old' '+new' > /tmp/z4-p.diff",
    "echo 'patch -s /tmp/z4-p.txt /tmp/z4-p.diff' >/tmp/z4-pp.sh",
    "echo 'cat /tmp/z4-p.txt' >>/tmp/z4-pp.sh",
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
    # The tty can echo the typed marker mid-line and then glue the next
    # command onto it ("echo W3P$# echo W3P$((6*7))E12:$?").  Strip a partial
    # or complete marker and everything up to the first following '#/echo'
    # command echo, then let the normal #-echo rule take over.
    frag = re.compile(r"(?:echo[ \t]+)?W3P(?:\$\(\(6\*7\)\)(?:(?:(?:B|E)\d+(?::\$?[\?\w]*)?)|DONE)?|\$)[ \t]*")
    for raw in chunk.split("\n"):
        # X1: use rstrip, not strip -- tools like nl/wc emit significant
        # leading padding (Apple's %7ju / %6d widths) that must be compared.
        s = raw.rstrip("\r \t")
        if s.lstrip().startswith("# "):
            continue
        # An echoed marker or command can be glued to real output by the tty
        # (e.g. "echo W3P$((6*7))E25:$?alpha").  Strip the noise, keep the
        # output tail, rather than dropping the whole line.  Only shell
        # prompt/echo characters are removed at the front; real leading
        # whitespace from aligned output is preserved.
        s = frag.sub("", s)
        # A truncated ":$?" end-marker can be left glued to the output.
        s = re.sub(r"^:\$?\??", "", s)
        s = re.sub(r"^ech(o)?(?=[^\s])", "", s)
        # A truncated "echo W3P$((6*7))" prefix ("o W3USER...", "o Wa9d0...")
        # can be echoed ahead of real output; strip the longest matching head,
        # but never strip pure leading whitespace from aligned output.
        m = re.match(r"^[echo ]{0,6}W?3?\$?\(?\(?6?\*?7?\)?\)?", s)
        # Z4: only strip this head when it is actually glued to a marker
        # fragment.  Previously "hello ravyn world" matched "he" and the
        # first two bytes of real output were dropped (gzcat/fold DIFFs).
        if (m and m.end() >= 2 and s[:m.end()].strip() and
                m.end() < len(s) and s[m.end()] in "W3$("):
            s = s[m.end():]
        # Only strip a leading '#' comment marker that is followed by a space
        # (the tty echo of "# command").  Tabs are significant output for
        # comm(1)/uniq(1); never strip general leading whitespace here.
        s = re.sub(r"^#[ \t]", "", s)
        for _, c in cmds:
            if s.lstrip().startswith(c):
                s = s.lstrip()[len(c):]
                break
        s = s.rstrip("\r \t")
        # The 2-line protocol's echoed end-marker suffix can wrap into a
        # " 2>&1; y4rc=$?;" fragment; keep only the real output after it.
        if "y4rc=$?" in s:
            s = re.sub(r"^.*?y4rc=\$\?;?", "", s).lstrip("; ")
        # Z4: a wrapped typed end-marker can land on its own line as a bare
        # "rc=$?;" or "...$E20:$y4rc" echo fragment.  Real command output in
        # these tables never contains either token.
        if re.fullmatch(r"rc=\$\?;?", s) or "$y4rc" in s:
            continue
        # Y4: the tty can glue the typed "echo" onto the first output line
        # ("echoa") and leave a marker remnant ("W3P#", "...W3P42DONE").  Clean
        # those before comparing; real command output here never starts with
        # the literal "echo" or contains the harness' W3P marker.
        if s.startswith("echo") and len(s) > 4 and not s[4].isspace():
            s = s[4:]
        # Under load the tty drops bytes mid-echo, leaving partial "echo"
        # ("ech"+digest) and marker arithmetic ("((6*7))B#") fragments.
        s = re.sub(r"^ech(o)?(?=[^\s])", "", s)
        s = re.sub(r"^\S*#[ \t]*", "", s)
        # A command echoed from the *next* line can be interleaved into an
        # output line ("md5 -q /tmp/w3-t.MD5 (...") when the tty drops bytes.
        # Strip the longest leading prefix that belongs to any known command.
        best = 0
        for _, c in cmds:
            k = 0
            while k < len(s) and k < len(c) and s[k] == c[k]:
                k += 1
            if k > best:
                best = k
        if best >= 3:
            s = s[best:].lstrip()
        if "6*7" in s or "((6" in s or "W3P" in s:
            s = re.sub(r"W3P\$?(?:\(\(6\*7\)?)?(?:[BE]\d+(?::\$?\?)?)?", "", s)
            s = re.sub(r"\(?\(6\*7\)?\)?", "", s)
            s = s.strip()
        # A wrapped echo can leave the command text after a "p# " style
        # fragment; strip it now that the fragment is gone.
        for _, c in cmds:
            if s.lstrip().startswith(c):
                s = s.lstrip()[len(c):]
                break
        s = s.rstrip("\r \t")
        # Y4: a long typed command (e.g. the sed -i '' script) wraps on the
        # 80-column guest tty; its continuation line ("...sed.txt 2>&1") is
        # echoed into the block but is not command output.  Drop any line that
        # is just a path fragment followed by the harness' own 2>&1 suffix.
        if re.match(r"^\S*[ \t]+2>&1[ \t]*$", s):
            continue
        # A truncated end marker ("))E5:$?") or a short "#" echo remnant
        # ("o #", "echo #") is pure tty noise.
        if re.match(r"^[)\(]*[BE]\d+(?::\$?\??[\w]*)?$", s):
            continue
        if re.match(r"^\S{0,5}[ \t]*#[ \t]*(?:echo)?[ \t]*$", s):
            continue
        # A lone "echo" byte remnant ("o") at a block edge.
        if s in ("o", "e", "h"):
            continue
        # Skip tty echo fragments, but keep comm/uniq output lines that begin
        # with significant tabs (the old rule dropped a leading '\t\tc').
        if s and not re.match(r"^(?:echo|#|>|2>&1|\$)+[ \t]*$", s):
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

def fmt_norm(name, s):
    """X1: compare the *format* of system tools, not OS-specific values."""
    if name == "sysctl":
        out = []
        for line in s.split("\n"):
            k, sep, v = line.partition(":")
            if not sep:
                out.append(line)
                continue
            v = v.strip()
            if k == "kern.ostype":
                v = "OS" if v else v
            elif k == "kern.osrelease":
                v = "VER" if re.match(r"^[0-9]+\.[0-9]+", v) else v
            elif k in ("hw.ncpu", "hw.memsize"):
                v = "NUM" if re.match(r"^[0-9]+$", v) else v
            out.append(k + ": " + v)
        return "\n".join(out)
    if name == "uname-a":
        # Apple's uname(1) prints 5+ space-separated fields; the exact tail
        # (kernel build string / arch) is OS-specific and longer on the host.
        # Y4: the guest's nodename (field 2) may be empty, leaving two spaces
        # after "Darwin"; normalize on whitespace, not a single literal space.
        return "UNAMEA" if re.match(r"^\S+\s+\S*\s+\S+\s+\S+\s+", s) else s
    if name in ("hostname", "id-un", "whoami"):
        return "TOKEN" if re.fullmatch(r"\S+", s.strip() or "") else s
    if name == "groups":
        # Group membership is OS-specific; only the single token-list format
        # is compared.
        return "GROUPS" if s.split() else s
    # Z4: format of process/network tools; volatile PIDs and interface flags
    # are OS-specific, only Apple's output shape is compared.
    if name == "pgrep-l":
        return "PID NAME" if re.match(r"^\d+\s+\S+", s) else s
    if name == "pgrep":
        return "PID" if re.fullmatch(r"\d+", s.strip() or "") else s
    if name in ("ifconfig", "nc-if"):
        return "IFLAGS MTU" if re.match(r"^\S+: flags=[0-9a-f]+<[^>]*> mtu \d+", s) else s
    return s

print("%-12s %-6s %s" % ("COMMAND", "RESULT", "DETAIL"))
print("%-12s %-6s %s" % ("-------", "------", "------"))
nfail = 0
for n, (name, cmd) in enumerate(cmds):
    p = subprocess.run(["/bin/sh", "-c", cmd], cwd="/tmp",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    host_out = p.stdout.decode("utf-8", "replace")
    guest_out, grc = blocks.get(n, ("<no guest output>", -1))
    h = fmt_norm(name, norm(host_out, True))
    g = fmt_norm(name, norm(guest_out, False))
    if name == "sw_vers":
        # Values are OS-specific (macOS vs ravynOS); only the three-line
        # tab-aligned format must match Apple's.
        pat = r"^(ProductName|ProductVersion|BuildVersion):[ \t]+.*$"
        h = re.sub(pat, r"\1: VAL", h, flags=re.M)
        g = re.sub(pat, r"\1: VAL", g, flags=re.M)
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
