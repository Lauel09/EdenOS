#!/bin/sh
# Y5 item 5 gate: re-run the W5 clean-boot gate and report which allowlist
# entries still match, so lines that no longer occur can be removed.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/Y5-cleanboot}
sh "$HERE/Y5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/gates/mu-serial.txt" \
    --test-job "$HERE/gates/org.eden.cn.plist" \
    --test-job "$HERE/gates/org.eden.mu.plist" \
    --stop-on '^MU-SHELL-LATE-56' > "$OUT-run.log" 2>&1 || {
        echo "Y5-cleanboot: boot failed (see $OUT-run.log)" >&2; exit 1; }
python3 tools/bootlog.py "$OUT/serial.log" > "$OUT/bootlog.txt" 2>&1 || exit 1
grep '^L[0-9].* ERROR ' "$OUT/bootlog.txt" \
    | sed -E 's/^L[0-9]+ ERROR +[A-Za-z]+ +//; s/  \(x[0-9]+\)$//' \
    | sort -u > "$OUT/errors.txt"

python3 - "$OUT/errors.txt" "$HERE/w5-cleanboot.allow" <<'PY'
import sys
errs = [l.rstrip("\n") for l in open(sys.argv[1]) if l.strip()]
allow = []
for l in open(sys.argv[2]):
    l = l.rstrip("\n")
    if not l or l.lstrip().startswith("#"): continue
    allow.append((l.split("|")[0].rstrip(), l.split("|",1)[1].strip() if "|" in l else ""))
used = set()
for e in errs:
    for pat, reason in allow:
        if pat and pat in e: used.add(pat)
print("ERROR lines in clean boot:", len(errs))
for e in errs: print("  ERROR:", e)
print("Allowlist entries still matching:")
for pat, reason in allow:
    print("  %s %s | %s" % ("USED  " if pat in used else "UNUSED", pat, reason))
bad = [e for e in errs if not any(p and p in e for p, _ in allow)]
print("Unexpected ERROR lines:", len(bad))
print("Y5-CLEANBOOT-GATE:", "PASS" if not bad else "FAIL")
sys.exit(0 if not bad else 1)
PY
