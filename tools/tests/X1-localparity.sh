#!/bin/sh
# X1-localparity.sh -- fast host-side parity check without a QEMU boot.
# Runs each NAME|COMMAND line from a w3-parity-cmds file twice: once with the
# normal host PATH, once with the private ravynOS sysroot /usr/bin prepended
# (the newly ported Mach-O tools run directly on the macOS host).  Output and
# exit status must match.  This is a *pre-flight* gate only; the authoritative
# gate is the in-guest w3-cmdparity.sh boot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYS=$ROOT/../build/sysroot/usr/bin:$ROOT/../build/sysroot/bin:$ROOT/../build/sysroot/usr/sbin
CMDS=${1:-$HERE/w3-parity-cmds.txt}

setup() {
    rm -f /tmp/w3-a.txt /tmp/w3-t.txt /tmp/w3-t.txt.gz /tmp/w3-rep.txt \
          /tmp/w3-sortme.txt /tmp/w3-tee.txt /tmp/w3-touch.txt /tmp/w3-link \
          /tmp/w3-j1 /tmp/w3-j2 /tmp/w3-c1 /tmp/w3-c2 /tmp/w3spa* /tmp/w3-fifo /tmp/w3-broken
    rm -rf /tmp/w3dir
    echo alpha > /tmp/w3-a.txt
    echo beta >> /tmp/w3-a.txt
    echo gamma >> /tmp/w3-a.txt
    echo 'hello ravyn world' > /tmp/w3-t.txt
    echo foo > /tmp/w3-rep.txt
    echo bar >> /tmp/w3-rep.txt
    echo foo >> /tmp/w3-rep.txt
    echo b > /tmp/w3-sortme.txt
    echo a >> /tmp/w3-sortme.txt
    echo c >> /tmp/w3-sortme.txt
    echo '1 apple' > /tmp/w3-j1
    echo '2 banana' >> /tmp/w3-j1
    echo '1 red' > /tmp/w3-j2
    echo '3 green' >> /tmp/w3-j2
    echo a > /tmp/w3-c1
    echo b >> /tmp/w3-c1
    echo c >> /tmp/w3-c1
    echo b > /tmp/w3-c2
    echo c >> /tmp/w3-c2
    echo d >> /tmp/w3-c2
    gzip -c /tmp/w3-t.txt > /tmp/w3-t.txt.gz
}

python3 - "$CMDS" "$SYS" <<'PY'
import os, re, subprocess, sys
cmds_file, sysbin = sys.argv[1:3]

setup = r'''
rm -f /tmp/w3-a.txt /tmp/w3-t.txt /tmp/w3-t.txt.gz /tmp/w3-rep.txt
rm -f /tmp/w3-sortme.txt /tmp/w3-tee.txt /tmp/w3-touch.txt /tmp/w3-link
rm -f /tmp/w3-j1 /tmp/w3-j2 /tmp/w3-c1 /tmp/w3-c2 /tmp/w3spa* /tmp/w3-fifo /tmp/w3-broken /tmp/w3-sed.txt
rm -rf /tmp/w3dir
echo alpha > /tmp/w3-a.txt
echo beta >> /tmp/w3-a.txt
echo gamma >> /tmp/w3-a.txt
echo 'hello ravyn world' > /tmp/w3-t.txt
echo foo > /tmp/w3-rep.txt
echo bar >> /tmp/w3-rep.txt
echo foo >> /tmp/w3-rep.txt
echo b > /tmp/w3-sortme.txt
echo a >> /tmp/w3-sortme.txt
echo c >> /tmp/w3-sortme.txt
echo '1 apple' > /tmp/w3-j1
echo '2 banana' >> /tmp/w3-j1
echo '1 red' > /tmp/w3-j2
echo '3 green' >> /tmp/w3-j2
echo a > /tmp/w3-c1
echo b >> /tmp/w3-c1
echo c >> /tmp/w3-c1
echo b > /tmp/w3-c2
echo c >> /tmp/w3-c2
echo d >> /tmp/w3-c2
gzip -c /tmp/w3-t.txt > /tmp/w3-t.txt.gz
echo 1 > /tmp/w3-nums.txt
echo 2 >> /tmp/w3-nums.txt
echo 3 >> /tmp/w3-nums.txt
'''

cmds = []
for raw in open(cmds_file):
    line = raw.rstrip("\r\n")
    if not line.strip() or line.lstrip().startswith("#"):
        continue
    name, cmd = line.split("|", 1)
    cmds.append((name, cmd))

def run(cmd, use_ravyn):
    env = dict(os.environ)
    if use_ravyn:
        env["PATH"] = sysbin + ":" + env.get("PATH", "")
    for line in setup.strip().split("\n"):
        subprocess.run(["/bin/sh", "-c", line], cwd="/tmp", env=env,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    p = subprocess.run(["/bin/sh", "-c", cmd], cwd="/tmp", env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return p.stdout.decode("utf-8", "replace"), p.returncode

def norm(s):
    s = s.replace("\r", "")
    s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
    s = re.sub(r"[ \t]+\n", "\n", s)
    return s.strip("\n")

def fmt_norm(name, s):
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
        return "UNAMEA" if re.match(r"^\S+ \S+ \S+ \S+ ", s) else s
    if name in ("hostname", "id-un", "whoami"):
        return "TOKEN" if re.fullmatch(r"\S+", s.strip() or "") else s
    if name == "groups":
        return "GROUPS" if s.split() else s
    return s

print("%-12s %-6s %s" % ("COMMAND", "RESULT", "DETAIL"))
# gzcat needs /usr/lib/libgzip.dylib at its absolute guest path, and `which sh`
# resolves the private sysroot's sh; both are host-run artifacts, not guest bugs.
# They are covered by the authoritative in-guest gate.
HOST_ARTIFACT = {"gzcat", "which"}
nfail = 0
for name, cmd in cmds:
    if name in HOST_ARTIFACT:
        print("%-12s %-6s %s" % (name, "SKIP", "host-run artifact; guest gate covers it"))
        continue
    ho, hrc = run(cmd, False)
    go, grc = run(cmd, True)
    h, g = fmt_norm(name, norm(ho)), fmt_norm(name, norm(go))
    if name == "sw_vers":
        pat = r"^(ProductName|ProductVersion|BuildVersion):[ \t]+.*$"
        h = re.sub(pat, r"\1: VAL", h, flags=re.M)
        g = re.sub(pat, r"\1: VAL", g, flags=re.M)
    if h == g and hrc == grc:
        print("%-12s %-6s %s" % (name, "PASS", "rc=%d" % grc))
    else:
        nfail += 1
        d = []
        if h != g:
            d.append("host=%r ravyn=%r" % (h[:120], g[:120]))
        if hrc != grc:
            d.append("rc %d/%d" % (hrc, grc))
        print("%-12s %-6s %s" % (name, "DIFF", " | ".join(d)))
print("\nTOTAL %d, %d PASS, %d DIFF" % (len(cmds), len(cmds)-nfail, nfail))
sys.exit(0 if nfail == 0 else 1)
PY
