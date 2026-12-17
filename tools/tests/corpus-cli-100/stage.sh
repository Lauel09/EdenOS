#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Stage the corpus: copied binaries + hostlinks for host runs, Homebrew closure mirror,
# python stdlib zip, golden-compare helpers.
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
HERE=$SRC/tools/tests/corpus-cli-100
OUT=${1:?"usage: stage.sh <outdir>"}
BIN=$OUT/bin
rm -rf "$BIN" "$OUT/hostlinks" "$OUT/hb" "$OUT/python/lib" "$OUT/python/home"
mkdir -p "$BIN" "$OUT/hostlinks" "$OUT/python/lib" "$OUT/python/home/lib/python3.15/lib-dynload"
: > "$OUT/sha256.txt"
: > "$OUT/hb-files.tsv"
: > "$OUT/.hb-seen"
while IFS="$(printf '\t')" read -r name path where; do
	[ -n "$name" ] || continue
	if [ "$where" != abs ]; then
		cp "$path" "$BIN/$name"
		chmod 755 "$BIN/$name"
		ln -sf "$path" "$OUT/hostlinks/$name"
		sha256sum "$BIN/$name" | sed "s|$BIN/|bin/|"
	fi
	for f in $(python3 "$HERE/hb-closure.py" "$path"); do
		if grep -qxF "$f" "$OUT/.hb-seen"; then continue; fi
		printf '%s\n' "$f" >> "$OUT/.hb-seen"
		mkdir -p "$OUT/hb$(dirname "$f")"
		rm -f "$OUT/hb$f"
		cp -L "$f" "$OUT/hb$f"
		printf '%s\t%s\n' "$f" "$f" >> "$OUT/hb-files.tsv"
		sha256sum "$OUT/hb$f" | sed "s|$OUT/hb||"
	done
done < "$HERE/manifest.tsv" >> "$OUT/sha256.txt"
for f in $(cut -f1 "$OUT/hb-files.tsv"); do echo "staged-lib $f"; done
if [ -f /usr/share/file/magic.mgc ]; then
	cp /usr/share/file/magic.mgc "$OUT/magic.mgc"
fi
PYSTD=$(/opt/homebrew/bin/python3 -c 'import sysconfig; print(sysconfig.get_paths()["stdlib"])')
if [ ! -f "$OUT/python/stdlib0.zip" ]; then
	(cd "$PYSTD" && zip -q -0 -r "$OUT/python/stdlib0.zip" .)
fi
cp "$PYSTD"/lib-dynload/*.so "$OUT/python/lib/"
echo keep > "$OUT/python/home/lib/python3.15/.keep"
echo keep > "$OUT/python/home/lib/python3.15/lib-dynload/.keep"
PYROOT=$(awk -F'\t' '$1=="python3"{print $2; exit}' "$HERE/manifest.tsv")
PYAPP=$(dirname "$(dirname "$PYROOT")")/Resources/Python.app/Contents/MacOS/Python
if [ -f "$PYAPP" ] && ! grep -qxF "$PYAPP" "$OUT/.hb-seen"; then
	printf '%s\n' "$PYAPP" >> "$OUT/.hb-seen"
	mkdir -p "$OUT/hb$(dirname "$PYAPP")"
	cp -L "$PYAPP" "$OUT/hb$PYAPP"
	printf '%s\t%s\n' "$PYAPP" "$PYAPP" >> "$OUT/hb-files.tsv"
fi
cp -f "$HERE/run.sh" "$HERE/guest-run.sh" "$HERE/compare.py" "$HERE/manifest.tsv" "$OUT/"
chmod +x "$OUT/run.sh" "$OUT/guest-run.sh"
echo "stage done: $OUT bins=$(wc -l < "$HERE/manifest.tsv" | tr -d ' ') hb-files=$(wc -l < "$OUT/hb-files.tsv" | tr -d ' ')"
