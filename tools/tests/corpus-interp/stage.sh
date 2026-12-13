#!/bin/sh
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
OUT=${1:-"$SRC/out/corpus-interp"}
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
done < "$SRC/tools/tests/corpus-interp/manifest.tsv"
mkdir -p "$OUT/hostlinks"
while IFS="$(printf '\t')" read -r name path; do
	[ -n "$name" ] || continue
	case "$path" in \#*) continue ;; esac
	ln -sf "$path" "$OUT/hostlinks/$name"
done < "$SRC/tools/tests/corpus-interp/manifest.tsv"
mkdir -p "$OUT/libs/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE"
cp "/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib" "$OUT/libs/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib"
chmod 755 "$OUT/libs/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib"
sha256sum "$OUT/libs/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib" | sed "s|$OUT/libs/|lib/|" >> "$OUT/sha256.txt"
echo "staged-lib libperl"
cp -f "$SRC/tools/tests/corpus-interp/run.sh" "$OUT/run.sh"
chmod +x "$OUT/run.sh"
echo "stage done: $OUT"
