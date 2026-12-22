#!/bin/sh
# B4 backlog item 1 gate (defect 6 / A1 cross-lane request): the boot image
# stages System/Library/Colors/*.clr and usr/share/man at Apple paths/modes.
# One single-user boot proves the guest sees them; A4-reuse-gate is run too.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/B4-stage-gate}

sh "$HERE/Y5-boot.sh" "$OUT" --boot-args -s --serial-input "$HERE/B4-stage.serial.txt" \
    --secs 180 --stop-on 'B4END-35' > "$OUT-run.log" 2>&1 || {
        echo "B4-stage: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("B4BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("B4END-")), None)
seg = lines[start+1:stop] if start is not None and stop is not None else []
pass_n = fail_n = 0
def check(name, cond, detail=""):
    global pass_n, fail_n
    if cond:
        print("  PASS", name); pass_n += 1
    else:
        print("  FAIL %s: %s" % (name, detail)); fail_n += 1

blob = "\n".join(seg)
check("marker segment present", bool(seg), "B4BEG/B4END missing from serial.log")
for clr in ("System.clr", "Web.clr", "Basic.clr"):
    check("Colors/%s listed" % clr, clr in blob,
          "guest `ls /System/Library/Colors` omitted %s" % clr)
check("man1/ls.1 present", "/usr/share/man/man1/ls.1" in blob,
      "guest `ls /usr/share/man/man1/ls.1*` omitted ls.1")
# Apple modes (host ls -lde): colors dir + man dirs 755, files 644.
for pat, label in ((r"drwxr-xr-x\s+/System/Library/Colors$", "Colors dir 755"),
                   (r"-rw-r--r--\s+/System/Library/Colors/System\.clr$", "Colors/*.clr 644"),
                   (r"drwxr-xr-x\s+/usr/share/man/man1$", "man1 dir 755"),
                   (r"-rw-r--r--\s+/usr/share/man/man1/ls\.1$", "man1/ls.1 644")):
    check(label, re.search(pat, blob, re.M) is not None, "stat output: %r" % blob[-300:])
print("B4-stage gate: %d/%d PASS" % (pass_n, pass_n + fail_n))
sys.exit(1 if fail_n else 0)
PY
rc=$?
[ "$rc" -eq 0 ] || exit "$rc"

# A4 reuse must survive the new staged inputs.
sh "$HERE/A4-reuse-gate.sh" > "$OUT-reuse.log" 2>&1 || {
    tail -20 "$OUT-reuse.log" >&2; echo 'B4-stage: A4-reuse-gate FAIL' >&2; exit 1; }
tail -1 "$OUT-reuse.log"
echo 'B4-STAGE-GATE: PASS'
