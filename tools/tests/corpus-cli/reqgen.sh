#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
BUILD=${BUILD:-$SRC/../../build}
FLEET=${FLEET:-$SRC/../../fleet}
SYS=${SYSROOT:-$BUILD/sysroot-C48}
COORD=${COORD:-$SRC/../../coord}
L=$SRC/out/C48
DST=$SYS/usr/local/share/C48/corpus
mkdir -p "$L"
dl=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
	if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
	[ "$(date +%s)" -lt "$dl" ] || { echo "buildlock timeout" >&2; exit 1; }
	sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT
printf 'C48 %s reqgen\n' "$$" > "$COORD/buildlock/owner"
sh "$SRC/tools/tests/corpus-cli/stage.sh" "$L/stage" > "$L/stage.log" 2>&1
rm -rf "$DST"
mkdir -p "$DST/bin"
cp "$L/stage/bin/"* "$DST/bin/"
cp "$L/stage/run.sh" "$L/stage/guest-run.sh" "$DST/"
if [ -f "$L/stage/magic.mgc" ]; then
	cp "$L/stage/magic.mgc" "$DST/magic.mgc"
fi
mkdir -p "$SYS/usr/local/libexec/C48"
cp /usr/bin/base64 "$SYS/usr/local/libexec/C48/base64"
chmod 755 "$SYS/usr/local/libexec/C48/base64"
: > "$L/artifacts.txt"
printf '%s %s\n' "usr/local/libexec/C48/base64" "$(shasum -a 256 "$SYS/usr/local/libexec/C48/base64" | cut -d' ' -f1)" >> "$L/artifacts.txt"
(cd "$DST" && find . -type f | sed 's|^\./||' | sort | while IFS= read -r f; do
	printf '%s %s\n' "usr/local/share/C48/corpus/$f" "$(shasum -a 256 "$DST/$f" | cut -d' ' -f1)" >> "$L/artifacts.txt"
done)
while IFS="$(printf '\t')" read -r rel path; do
	[ -n "$rel" ] || continue
	mkdir -p "$SYS/$(dirname "$rel")"
	rm -f "$SYS/$rel"
	cp -L "$path" "$SYS/$rel"
	printf '%s %s\n' "$rel" "$(shasum -a 256 "$SYS/$rel" | cut -d' ' -f1)" >> "$L/artifacts.txt"
done < "$SRC/tools/tests/corpus-cli/libs.tsv"
{
	echo '# C48: CORPUS-CLI-100 differential corpus (100 unmodified macOS arm64 CLIs, 139 cases)'
	echo
	echo '```req'
	echo 'ready: yes'
	echo 'timeout_s: 900'
	echo 'warm: no'
	echo 'artifacts:'
	sed 's/^/  /' "$L/artifacts.txt"
	echo 'probes:'
	echo '  uname -a; echo EDEN-DIAG-END => EDEN-DIAG-END'
	echo '  sh -c "kill -PIPE \$\$; echo survived"; echo kill-rc=$?; sh -c "yes hi | head -n 3"; echo yes-rc=$?; echo EDEN-SIG-END => EDEN-SIG-END'
	echo '  CORPUS_BIN=/usr/local/share/C48/corpus/bin CORPUS_WORK=/tmp/corpus-work sh /usr/local/share/C48/corpus/guest-run.sh => CORPUS-B64-END'
	echo '```'
} > "$FLEET/test-requests/C48.md"
echo "request: $FLEET/test-requests/C48.md artifacts=$(wc -l < "$L/artifacts.txt" | tr -d ' ')"
