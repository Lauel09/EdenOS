#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
DEST=${1:?usage: C27-stage.sh <dest-root> [arch] [--corpus]}
ARCH=${2:-arm64}
CORPUS=0
[ "${3:-}" = "--corpus" ] && CORPUS=1
command -v lipo >/dev/null 2>&1 || { echo "C27-stage: SKIP no lipo on host"; exit 0; }
have_slice() {
	case " $(lipo -archs "$1" 2>/dev/null | tr '\n' ' ') " in
	*" $2 "*) return 0 ;;
	esac
	if [ "$2" = arm64 ]; then
		case " $(lipo -archs "$1" 2>/dev/null | tr '\n' ' ') " in
		*" arm64e "*) return 0 ;;
		esac
	fi
	return 1
}
want_arch=$ARCH
[ "$want_arch" = aarch64 ] && want_arch=arm64
stage_bin() {
	src=$1
	dst=$2
	[ -f "$src" ] || { echo "C27-stage: SKIP missing host $src"; return 0; }
	# Never overwrite an already-staged pure-arch EdenOS binary with a host binary.
	if [ -f "$DEST/$dst" ]; then
		cur_archs=$(lipo -archs "$DEST/$dst" 2>/dev/null || true)
		if [ "$cur_archs" = "$want_arch" ]; then
			echo "C27-stage: KEEP existing pure-$want_arch $dst"
			return 0
		fi
	fi
	have_slice "$src" "$want_arch" || { echo "C27-stage: SKIP $src has no $want_arch slice ($(lipo -archs "$src" 2>/dev/null | tr '\n' ' '))"; return 0; }
	mkdir -p "$DEST/$(dirname "$dst")"
	# Only stage a pure single-arch slice (never copy fat multi-arch host binaries).
	src_archs=$(lipo -archs "$src" 2>/dev/null || true)
	if [ "$src_archs" = "$want_arch" ]; then
		cp -f "$src" "$DEST/$dst.tmp.$$"
	elif [ "$want_arch" = x86_64 ] && echo " $src_archs " | grep -q " x86_64 "; then
		lipo -thin x86_64 "$src" -output "$DEST/$dst.tmp.$$"
	else
		echo "C27-stage: SKIP fat host $src ($src_archs) — build pure $want_arch from in-tree source"
		return 0
	fi
	chmod 755 "$DEST/$dst.tmp.$$"
	mv -f "$DEST/$dst.tmp.$$" "$DEST/$dst"
	printf '%s %s\n' "$dst" "$(shasum -a 256 "$DEST/$dst" | cut -d' ' -f1)"
}
stage_bin /bin/bash bin/bash
stage_bin /usr/bin/perl usr/bin/perl
stage_bin /usr/bin/sqlite3 usr/bin/sqlite3
stage_bin /usr/bin/vim usr/bin/vim
stage_bin /usr/bin/bsdtar usr/bin/bsdtar
stage_bin /usr/bin/file usr/bin/file
if [ -f /usr/share/file/magic.mgc ]; then
	mkdir -p "$DEST/usr/share/file"
	cp -f /usr/share/file/magic.mgc "$DEST/usr/share/file/magic.mgc"
	chmod 644 "$DEST/usr/share/file/magic.mgc"
	printf '%s %s\n' "usr/share/file/magic.mgc" "$(shasum -a 256 "$DEST/usr/share/file/magic.mgc" | cut -d' ' -f1)"
fi
if [ -f /usr/share/file/magic ]; then
	mkdir -p "$DEST/usr/share/file"
	cp -f /usr/share/file/magic "$DEST/usr/share/file/magic"
	chmod 644 "$DEST/usr/share/file/magic"
	printf '%s %s\n' "usr/share/file/magic" "$(shasum -a 256 "$DEST/usr/share/file/magic" | cut -d' ' -f1)"
fi
PERLCORE=System/Library/Perl/5.34/darwin-thread-multi-2level/CORE
if [ -f "/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib" ]; then
	have_slice "/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib" "$want_arch" || { echo "C27-stage: SKIP libperl.dylib has no $want_arch slice"; }
	if have_slice "/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib" "$want_arch"; then
		mkdir -p "$DEST/$PERLCORE"
		cp -f "/System/Library/Perl/5.34/darwin-thread-multi-2level/CORE/libperl.dylib" "$DEST/$PERLCORE/libperl.dylib"
		chmod 755 "$DEST/$PERLCORE/libperl.dylib"
		printf '%s %s\n' "$PERLCORE/libperl.dylib" "$(shasum -a 256 "$DEST/$PERLCORE/libperl.dylib" | cut -d' ' -f1)"
	fi
fi
if [ -d /System/Library/Perl ]; then
	mkdir -p "$DEST/System/Library/Perl"
	rm -rf "$DEST/System/Library/Perl/Perl"
	cp -cR /System/Library/Perl/. "$DEST/System/Library/Perl/" 2>/dev/null || cp -R /System/Library/Perl/. "$DEST/System/Library/Perl/"
	echo "C27-stage: perl-tree files=$(find "$DEST/System/Library/Perl" -type f | wc -l | tr -d ' ') dest=$DEST"
fi
if [ "$CORPUS" = 1 ]; then
	SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
	while IFS="$(printf '\t')" read -r name path; do
		[ -n "$name" ] || continue
		case "$path" in \#*) continue ;; esac
		stage_bin "$path" "${path#/}"
	done < "$SRC/tools/tests/corpus-cli/manifest.tsv"
fi
for lib in usr/lib/libncurses.5.4.dylib usr/lib/libedit.3.dylib usr/lib/libz.1.dylib usr/lib/libiconv.2.dylib usr/lib/libbz2.1.0.dylib usr/lib/liblzma.5.dylib usr/lib/libpcre.0.dylib usr/lib/libutil.dylib usr/lib/system/libsystem_sandbox.dylib; do
	[ -e "$DEST/$lib" ] || echo "C27-stage: WARN closure missing in dest: $lib"
done
echo "C27-stage: DONE dest=$DEST arch=$want_arch corpus=$CORPUS"
