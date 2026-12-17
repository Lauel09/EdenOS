#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Stage the corpus into $SYSROOT and write the warm-guest req block for B129.
set -eu
LANE=${LANE:-B129}
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
HERE=$SRC/tools/tests/corpus-cli-100
BUILD=${BUILD:-$SRC/../build}
FLEET=${FLEET:-$SRC/../fleet}
SYS=${SYSROOT:-$BUILD/sysroot-$LANE}
COORD=${COORD:-$SRC/../../coord}
L=${CORPUS_OUT:-$SRC/out/$LANE}
STAGE=$L/stage
DST=$SYS/usr/local/share/$LANE/corpus
mkdir -p "$L"
sh "$HERE/stage.sh" "$STAGE" > "$L/stage.log" 2>&1
tail -1 "$L/stage.log"
dl=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
	if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
	[ "$(date +%s)" -lt "$dl" ] || { echo "buildlock timeout" >&2; exit 1; }
	sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT
printf '%s %s reqgen\n' "$LANE" "$$" > "$COORD/buildlock/owner"
rm -rf "$DST"
mkdir -p "$DST"
cp -R "$STAGE/bin" "$STAGE/python" "$DST/"
cp "$STAGE/run.sh" "$STAGE/guest-run.sh" "$STAGE/compare.py" "$STAGE/manifest.tsv" "$DST/"
[ -f "$STAGE/magic.mgc" ] && cp "$STAGE/magic.mgc" "$DST/"
cp "$HERE/corpus.host.txt" "$DST/"
mkdir -p "$SYS/usr/local/libexec/$LANE"
cp /usr/bin/base64 "$SYS/usr/local/libexec/$LANE/base64"
chmod 755 "$SYS/usr/local/libexec/$LANE/base64"
: > "$L/artifacts.txt"
printf '%s %s\n' "usr/local/libexec/$LANE/base64" "$(shasum -a 256 "$SYS/usr/local/libexec/$LANE/base64" | cut -d' ' -f1)" >> "$L/artifacts.txt"
(cd "$DST" && find . -type f | sed 's|^\./||' | sort | while IFS= read -r f; do
	printf '%s %s\n' "usr/local/share/$LANE/corpus/$f" "$(shasum -a 256 "$DST/$f" | cut -d' ' -f1)"
done) >> "$L/artifacts.txt"
while IFS="$(printf '\t')" read -r abs src; do
	[ -n "$abs" ] || continue
	mkdir -p "$SYS$(dirname "$abs")"
	rm -f "$SYS$abs"
	cp -L "$src" "$SYS$abs"
	printf '%s %s\n' "${abs#/}" "$(shasum -a 256 "$SYS$abs" | cut -d' ' -f1)" >> "$L/artifacts.txt"
done < "$STAGE/hb-files.tsv"
{
	printf '# %s: CORPUS-CLI-100 (%s unmodified arm64 CLIs, one non-trivial case each)\n\n' "$LANE" "$(wc -l < "$HERE/manifest.tsv" | tr -d ' ')"
	printf 'Warm userspace request: run the corpus, dump it base64, compare in-guest against the host-pinned golden.\n'
	printf 'Host golden: tools/tests/corpus-cli-100/corpus.host.txt (two identical host runs).\n\n'
	echo '```req'
	echo 'ready: yes'
	echo 'warm: auto'
	echo 'timeout_s: 600'
	echo 'artifacts:'
	sed 's/^/  /' "$L/artifacts.txt"
	echo 'probes:'
	echo "  CORPUS_B64=/usr/local/libexec/$LANE/base64 sh /usr/local/share/$LANE/corpus/guest-run.sh => SUMMARY pass=100 diff=0 missing=0 total=100"
	echo '```'
} > "$FLEET/test-requests/$LANE.md"
echo "request: $FLEET/test-requests/$LANE.md artifacts=$(wc -l < "$L/artifacts.txt" | tr -d ' ')"
