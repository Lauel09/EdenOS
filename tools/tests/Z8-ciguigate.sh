#!/bin/sh
# Z8 gate for Y8 next step 3: the real-image GUI gate is wired into nightly CI.
# No QEMU here: parse the workflows, check the job's steps, syntax-check the
# scripts it calls, and prove the fbcheck pixel assertion itself with a
# synthetic green-window screenshot (PASS when green, FAIL when not).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }
T=$(mktemp -d "${TMPDIR:-/tmp}/z8-ci.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT HUP INT TERM

# 1. Every workflow parses as YAML (GitHub Actions files are YAML).
if command -v ruby >/dev/null 2>&1 && ruby -ryaml -e 'exit 0' 2>/dev/null; then
    if ruby -ryaml -e '
        Dir[".github/workflows/*.yml"].sort.each { |f| YAML.load_file(f) }
    ' 2>"$T/yaml.err"; then
        ok "all .github/workflows/*.yml parse as YAML"
    else
        bad "workflow YAML" "$(head -2 "$T/yaml.err")"
    fi
else
    bad "workflow YAML" "no YAML parser available (ruby -ryaml)"
fi

# 2. nightly.yml has a real gui job with the needed steps, and report watches it.
N=.github/workflows/nightly.yml
grep -q '^  gui:' "$N" && ok "nightly.yml defines the gui job" || bad "gui job" "missing"
for step in 'macbuild.sh --target-arch x86_64' 'w4-build-skylight.sh' \
            'w1-build-ws.sh' 'w1-build-appkit.sh' 'w1-appkitwin' \
            'Y8-real-gui.sh --no-lock' 'actions/upload-artifact'; do
    grep -q -- "$step" "$N" && ok "gui job step: $step" || bad "gui job step" "$step missing"
done
ruby -ryaml -e '
    n = YAML.load_file(ARGV[0]).dig("jobs", "report", "needs")
    exit(Array(n).include?("gui") ? 0 : 1)
' "$N" \
    && ok "report job watches the gui result" || bad "report job" "does not need gui"

# 3. The GUI gate is CI-portable: --no-lock skips find-rt/coord, OVMF is
#    overridable through the shared selector, and every script the job calls
#    is syntactically valid.
G=tools/tests/Y8-real-gui.sh
S=tools/lib/qemu.sh
grep -q -- '--no-lock' "$G" && grep -q 'NOLOCK=0' "$G" \
    && ok "$G supports --no-lock" || bad "$G" "no --no-lock support"
grep -q 'eden_qemu_select amd64 --firmware' "$G" && \
    grep -q 'OVMF_CODE:-' "$S" \
    && ok "$G uses shared selector with OVMF override" \
    || bad "$G" "OVMF override not provided by selector"
for s in "$G" tools/macbuild.sh tools/tests/w4-build-skylight.sh \
         tools/tests/w1-build-ws.sh tools/tests/w1-build-appkit.sh; do
    sh -n "$s" && ok "sh -n $s" || bad "sh -n $s" "syntax error"
done

# 4. The fbcheck assertion used by the GUI gate really checks the green window.
python3 - "$T/green.ppm" <<'PY'
import sys
w, h = 640, 480
px = bytearray(w * h * 3)
for y in range(340, 460):
    for x in range(500, 620):
        i = (y * w + x) * 3
        px[i], px[i+1], px[i+2] = 0, 255, 0
open(sys.argv[1], 'wb').write(('P6\n%d %d\n255\n' % (w, h)).encode() + bytes(px))
PY
if python3 tools/fbcheck.py "$T/green.ppm" --expect 500,340,120,120=00ff00:0.8 >"$T/fb.ok" 2>&1; then
    ok "fbcheck accepts a green window at the GUI gate's rectangle"
else
    bad "fbcheck green window" "$(tail -2 "$T/fb.ok")"
fi
python3 - "$T/black.ppm" <<'PY'
import sys
w, h = 640, 480
open(sys.argv[1], 'wb').write(('P6\n%d %d\n255\n' % (w, h)).encode() + bytes(w * h * 3))
PY
python3 tools/fbcheck.py "$T/black.ppm" --expect 500,340,120,120=00ff00:0.8 >"$T/fb.bad" 2>&1; rc=$?
[ $rc -eq 1 ] && ok "fbcheck rejects a frame with no green window (rc=1)" \
    || bad "fbcheck negative" "rc=$rc"

printf 'Z8-ciguigate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
