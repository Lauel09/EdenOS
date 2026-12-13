#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
OUT=${C26_OUT:-"$SRC/out/C26"}
MODE=${1:-host}
cd "$SRC"
stage_only() {
	sh tools/tests/corpus-cli/stage.sh "$OUT/stage-cli" > "$OUT/stage-cli.log" 2>&1
	sh tools/tests/corpus-interp/stage.sh "$OUT/stage-interp" > "$OUT/stage-interp.log" 2>&1
}
host_run() {
	mkdir -p "$OUT"
	stage_only
	CORPUS_BIN="$OUT/stage-cli/hostlinks" sh tools/tests/corpus-cli/run.sh > "$OUT/corpus.host.txt" 2> "$OUT/corpus.host.err"
	INTERP_BIN="$OUT/stage-interp/hostlinks" sh tools/tests/corpus-interp/run.sh > "$OUT/interp.host.txt" 2> "$OUT/interp.host.err"
	echo "== corpus-cli host fresh vs committed =="
	python3 tools/tests/corpus-cli/compare.py tools/tests/corpus-cli/corpus.host.txt "$OUT/corpus.host.txt" | tee "$OUT/host-compare-cli.txt" | grep -E "^(DIFF|MISSING|SUMMARY)" || true
	echo "== corpus-interp host fresh vs committed =="
	python3 tools/tests/corpus-interp/compare.py tools/tests/corpus-interp/interp.host.txt "$OUT/interp.host.txt" | tee "$OUT/host-compare-interp.txt" | grep -E "^(DIFF|MISSING|SUMMARY)" || true
}
stage_guest() {
	mkdir -p "$OUT"
	if [ ! -d "$OUT/stage-cli/bin" ]; then
		stage_only
	fi
	G="$OUT/guest"
	rm -rf "$G"
	mkdir -p "$G/usr/local/share/C26/corpus/bin" "$G/usr/local/share/C26/interp/bin" "$G/usr/local/libexec/C26" "$G/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE"
	cp "$OUT/stage-cli/bin/"* "$G/usr/local/share/C26/corpus/bin/"
	cp "$OUT/stage-cli/run.sh" "$G/usr/local/share/C26/corpus/run.sh"
	if [ -f "$OUT/stage-cli/magic.mgc" ]; then
		cp "$OUT/stage-cli/magic.mgc" "$G/usr/local/share/C26/corpus/magic.mgc"
	fi
	cp "$OUT/stage-interp/bin/"* "$G/usr/local/share/C26/interp/bin/"
	cp "$OUT/stage-interp/run.sh" "$G/usr/local/share/C26/interp/run.sh"
	cp /usr/bin/base64 "$G/usr/local/libexec/C26/base64"
	chmod 755 "$G/usr/local/libexec/C26/base64" "$G/usr/local/share/C26/corpus/run.sh" "$G/usr/local/share/C26/interp/run.sh"
	cp "$OUT/stage-interp/libs/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib" "$G/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib"
	: > "$OUT/artifacts.tsv"
	(cd "$G" && find . -type f | sort | while IFS= read -r f; do
		rel=${f#./}
		sha=$(shasum -a 256 "$G/$rel" | cut -d' ' -f1)
		printf '%s\t%s\t%s\n' "$rel" "$sha" "out/C26/guest/$rel" >> "$OUT/artifacts.tsv"
	done)
	cat "$OUT/artifacts.tsv"
	echo "STAGE-DONE guest=$G artifacts=$(wc -l < "$OUT/artifacts.tsv" | tr -d ' ')"
}
extract() {
	python3 - "$1" "$OUT/guest-cli.txt" "$OUT/guest-interp.txt" <<'PY'
import base64, re, sys
src, cli_out, interp_out = sys.argv[1], sys.argv[2], sys.argv[3]
lines = open(src, errors="replace").read().split("\n")
blocks, cur = [], None
for raw in lines:
    line = raw.rstrip("\r")
    if re.match(r"^REQ-BEGIN-\d+$", line):
        cur = []
        continue
    if re.match(r"^REQ-END-\d+ rc=\d+$", line):
        if cur is not None:
            blocks.append(cur)
        cur = None
        continue
    if cur is not None:
        cur.append(line)
found = {}
for block in blocks:
    joined = "".join(l.strip() for l in block if re.fullmatch(r"[A-Za-z0-9+/]+={0,2}", l.strip()) and len(l.strip()) >= 8)
    if len(joined) < 8:
        continue
    try:
        text = base64.b64decode(joined).decode("utf-8", errors="replace")
    except Exception:
        continue
    if text.startswith("CORPUS-BEGIN"):
        found["cli"] = text
    elif text.startswith("INTERP-BEGIN"):
        found["interp"] = text
if "cli" not in found and "interp" not in found:
    whole = "\n".join(lines)
    if "CORPUS-BEGIN" in whole and "CASE-BEGIN" in whole:
        found["cli"] = whole
    if "INTERP-BEGIN" in whole and "CASE-BEGIN" in whole:
        found["interp"] = whole
for key, path in (("cli", cli_out), ("interp", interp_out)):
    if key in found:
        open(path, "w").write(found[key])
        print("EXTRACT %s cases=%d -> %s" % (key, found[key].count("CASE-BEGIN"), path))
    else:
        print("EXTRACT-MISSING %s" % key)
sys.exit(0 if ("cli" in found and "interp" in found) else 1)
PY
}
compare_guest() {
	SERIAL=${1:?"usage: run-all.sh compare <serial.log>"}
	mkdir -p "$OUT"
	if [ ! -f "$OUT/corpus.host.txt" ]; then
		host_run
	fi
	extract "$SERIAL"
	rc=0
	echo "== corpus-cli guest vs host =="
	if python3 tools/tests/corpus-cli/compare.py "$OUT/corpus.host.txt" "$OUT/guest-cli.txt" > "$OUT/compare-cli.txt"; then cat "$OUT/compare-cli.txt"; else cat "$OUT/compare-cli.txt"; rc=1; fi
	echo "== corpus-interp guest vs host =="
	if python3 tools/tests/corpus-interp/compare.py "$OUT/interp.host.txt" "$OUT/guest-interp.txt" > "$OUT/compare-interp.txt"; then cat "$OUT/compare-interp.txt"; else cat "$OUT/compare-interp.txt"; rc=1; fi
	if [ "$rc" -eq 0 ]; then
		echo "C26-COMPARE PASS"
	else
		echo "C26-COMPARE FAIL"
	fi
	exit "$rc"
}
case "$MODE" in
	host) host_run ;;
	stage) stage_guest ;;
	compare) compare_guest "${2:-}" ;;
	all) host_run; compare_guest "${2:-}" ;;
	*) echo "usage: run-all.sh [host|stage|compare <serial.log>|all <serial.log>]" >&2; exit 2 ;;
esac
