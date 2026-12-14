#!/bin/sh
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
OUT=${1:-"$SRC/out/corpus-cli"}
BIN=$OUT/bin
rm -rf "$BIN"
mkdir -p "$BIN"
: > "$OUT/sha256.txt"
while IFS="$(printf '\t')" read -r name path; do
	[ -n "$name" ] || continue
	case "$path" in \#*) continue ;; esac
	cp "$path" "$BIN/$name"
	chmod 755 "$BIN/$name"
	sha256sum "$BIN/$name" | sed "s|$BIN/|bin/|" >> "$OUT/sha256.txt"
	echo "staged $name archs=$(lipo -archs "$BIN/$name" | tr '\n' ' ') from $path"
done < "$SRC/tools/tests/corpus-cli/manifest.tsv"
mkdir -p "$OUT/hostlinks"
while IFS="$(printf '\t')" read -r name path; do
	[ -n "$name" ] || continue
	case "$path" in \#*) continue ;; esac
	ln -sf "$path" "$OUT/hostlinks/$name"
done < "$SRC/tools/tests/corpus-cli/manifest.tsv"
mkdir -p "$OUT/libs"
while IFS="$(printf '\t')" read -r rel path; do
	[ -n "$rel" ] || continue
	mkdir -p "$OUT/libs/$(dirname "$rel")"
	cp -L "$path" "$OUT/libs/$rel"
	chmod 755 "$OUT/libs/$rel"
	echo "staged-lib $rel from $path"
done < "$SRC/tools/tests/corpus-cli/libs.tsv"
if [ -f /usr/share/file/magic.mgc ]; then
	cp /usr/share/file/magic.mgc "$OUT/magic.mgc"
	echo "staged magic.mgc from host /usr/share/file"
fi
cp -f "$SRC/tools/tests/corpus-cli/run.sh" "$OUT/run.sh"
cp -f "$SRC/tools/tests/corpus-cli/guest-run.sh" "$OUT/guest-run.sh"
chmod +x "$OUT/run.sh" "$OUT/guest-run.sh"
echo "stage done: $OUT"
