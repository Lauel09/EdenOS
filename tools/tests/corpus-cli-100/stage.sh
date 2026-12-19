#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Stage the corpus: copied binaries + hostlinks for host runs, Homebrew closure mirror,
# python stdlib zip, golden-compare helpers.
# Usage: stage.sh [--arch arm64|amd64] <outdir>
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
HERE=$SRC/tools/tests/corpus-cli-100

ARCH=arm64
OUT=
while [ $# -gt 0 ]; do
	case "$1" in
	--arch) ARCH=$2; shift 2 ;;
	--arch=*) ARCH=${1#--arch=}; shift ;;
	-*) echo "usage: stage.sh [--arch arm64|amd64] <outdir>" >&2; exit 2 ;;
	*) OUT=$1; shift ;;
	esac
done
[ -n "$OUT" ] || { echo "usage: stage.sh [--arch arm64|amd64] <outdir>" >&2; exit 2; }
case "$ARCH" in
arm64|amd64) ;;
x86_64) ARCH=amd64 ;;
*) echo "stage.sh: unsupported --arch $ARCH (expected arm64|amd64)" >&2; exit 2 ;;
esac

BIN=$OUT/bin
rm -rf "$BIN" "$OUT/hostlinks" "$OUT/hb" "$OUT/python/lib" "$OUT/python/home"
mkdir -p "$BIN" "$OUT/hostlinks"
: > "$OUT/sha256.txt"
: > "$OUT/hb-files.tsv"
: > "$OUT/.hb-seen"
: > "$OUT/manifest.tsv"
: > "$OUT/skipped.tsv"

if [ "$ARCH" = arm64 ]; then
	mkdir -p "$OUT/python/lib" "$OUT/python/home/lib/python3.15/lib-dynload"
	while IFS="$(printf '\t')" read -r name path where; do
		[ -n "$name" ] || continue
		printf '%s\t%s\t%s\n' "$name" "$path" "$where" >> "$OUT/manifest.tsv"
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
else
	# amd64: stage native x86_64 slices from universal macOS binaries; record arm64-only skips.
	while IFS="$(printf '\t')" read -r name path where; do
		[ -n "$name" ] || continue
		archs=$(lipo -archs "$path" 2>/dev/null || true)
		case " $archs " in
		*" x86_64 "*)
			if [ "$archs" = "x86_64" ]; then
				cp "$path" "$BIN/$name"
			else
				lipo -thin x86_64 "$path" -output "$BIN/$name"
			fi
			chmod 755 "$BIN/$name"
			ln -sf "$path" "$OUT/hostlinks/$name"
			printf '%s\t%s\tbin\n' "$name" "$path" >> "$OUT/manifest.tsv"
			sha256sum "$BIN/$name" | sed "s|$BIN/|bin/|" >> "$OUT/sha256.txt"
			;;
		*)
			printf '%s\t%s\t%s\tarm64-only\n' "$name" "$path" "${archs:-unknown}" >> "$OUT/skipped.tsv"
			;;
		esac
	done < "$HERE/manifest.tsv"
fi

if [ -f /usr/share/file/magic.mgc ]; then
	cp /usr/share/file/magic.mgc "$OUT/magic.mgc"
fi
cp -f "$HERE/run.sh" "$HERE/guest-run.sh" "$HERE/compare.py" "$OUT/"
if [ "$ARCH" = amd64 ] && [ -f "$HERE/corpus.host.amd64.txt" ]; then
	cp -f "$HERE/corpus.host.amd64.txt" "$OUT/corpus.host.txt"
elif [ -f "$HERE/corpus.host.txt" ]; then
	cp -f "$HERE/corpus.host.txt" "$OUT/corpus.host.txt"
fi
chmod +x "$OUT/run.sh" "$OUT/guest-run.sh"
echo "stage done ($ARCH): $OUT bins=$(wc -l < "$OUT/manifest.tsv" | tr -d ' ') skipped=$(wc -l < "$OUT/skipped.tsv" | tr -d ' ') hb-files=$(wc -l < "$OUT/hb-files.tsv" | tr -d ' ')"
