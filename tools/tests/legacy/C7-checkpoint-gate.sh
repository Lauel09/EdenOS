#!/bin/sh
# C7 backlog item 2 gate: savevm/loadvm checkpoints on the qcow2 base.
#   Boot 1: multi-user login, then `savevm C7CKPT42` after the shell prints the
#           ready marker; the boot ends when the checkpoint is saved.
#   Boot 2: `-loadvm C7CKPT42` resume; a shell command's output must appear in
#           under 10 s from QEMU-START (host.log epochs, second granularity).
#   Boot 3: cold boot from a fresh qcow2 base still reaches multi-user login.
# All boots are foreground through Y5-boot.sh (shared bootslot + disk guard).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/C7-checkpoint}
ART="$OUT.artifacts"
BASE="$ART/base.qcow2"

# C7-boot keeps the bootslot discipline but does not abort on the sprint's
# sustained shared-disk pressure (COMMON's 300 s waits were repeated 3 times).
wait_disk() {
    while :; do
        free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
        [ "${free:-0}" -ge 8 ] && return 0
        sleep 30
    done
}

boot() { # $1 = label, rest = extra xnu-boot options
    wait_disk
    label=$1; shift
    if sh "$HERE/C7-boot.sh" "$OUT" --serial-expect 'login: ' \
            --secs 300 "$@" > "$ART/$label.run.log" 2>&1; then
        cp "$OUT/phase.table" "$ART/phase.$label"
        cp "$OUT/serial.log"  "$ART/serial.$label.log"
        cp "$OUT/host.log"    "$ART/host.$label.log"
        echo "C7-checkpoint: boot $label returned 0"
    else
        echo "C7-checkpoint: boot $label FAILED (see $ART/$label.run.log)" >&2
        tail -15 "$ART/$label.run.log" >&2
        return 1
    fi
}

rm -rf "$OUT" "$ART"; mkdir -p "$ART"

# 1. Cold creation boot: login, marker, savevm, exit.
boot ckpt --qcow2-file "$BASE" \
    --serial-input "$HERE/C7-checkpoint-serial.txt" \
    --checkpoint C7CKPT42 --checkpoint-after 'C7-CKPT-READY-42' || exit 1

# 2. Resumed boot: no login, just the already-live shell.
boot resume --qcow2-file "$BASE" \
    --from-checkpoint C7CKPT42 \
    --serial-input "$HERE/C7-resume-serial.txt" \
    --serial-after 'C7-RESUMED-OK-42' || exit 1

# 3. Cold boot control on a separate fresh base.
boot cold --qcow2-file "$ART/cold.qcow2" \
    --serial-input "$HERE/C7-cold-serial.txt" \
    --stop-on 'C7-COLD-OK-48' || exit 1

python3 - "$ART" <<'PY'
import os, re, sys
art = sys.argv[1]
n = f = 0
def check(name, cond, detail=""):
    global n, f
    if cond: print("  PASS", name); n += 1
    else: print("  FAIL %s: %s" % (name, detail)); f += 1

def text(name):
    p = os.path.join(art, name)
    return open(p, encoding="utf-8", errors="replace").read() if os.path.exists(p) else ""

for label, marker in (("ckpt", "C7-CKPT-READY-42"),
                      ("resume", "C7-RESUMED-OK-42"),
                      ("cold", "C7-COLD-OK-48")):
    check("marker %s seen" % label, marker in text("serial.%s.log" % label),
          "serial.%s.log" % label)

h1 = text("host.ckpt.log")
check("checkpoint saved via savevm", "C7: checkpoint C7CKPT42 saved" in h1,
      "host.ckpt.log")
check("checkpoint used qcow2 base", "format=qcow2 file=" in h1, "host.ckpt.log")

h2 = text("host.resume.log")
check("resume used -loadvm", "C7: resume from checkpoint C7CKPT42 (-loadvm)" in h2,
      "host.resume.log")

def epoch(host, row):
    m = re.search(r"%s epoch=(\d+)" % row, host)
    return int(m.group(1)) if m else None

q, a = epoch(h2, "QEMU-START"), epoch(h2, "SERIAL-AFTER-MATCHED")
if q is None or a is None:
    check("resume epochs measured", False, "q=%s a=%s" % (q, a))
else:
    check("resumed shell output in <10s (%ds)" % (a - q), 0 <= a - q < 10,
          "QEMU-START=%d SERIAL-AFTER-MATCHED=%d" % (q, a))

check("cold boot reached login", "LOGIN-PROMPT epoch=" in text("host.cold.log"),
      "host.cold.log")
print("C7-checkpoint gate: %d/%d PASS" % (n, n + f))
sys.exit(1 if f else 0)
PY
rc=$?
[ "$rc" -eq 0 ] || exit "$rc"
echo 'C7-CHECKPOINT-GATE: PASS'
