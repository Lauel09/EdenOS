#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export LC_ALL=C
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BASE=${C27_BASE:-"$HERE"}
FARM=${C27_FARM:-/tmp/c27farm}
MANIFEST_CLI=${C27_MANIFEST_CLI:-"$BASE/manifest.tsv"}
MANIFEST_INTERP=${C27_MANIFEST_INTERP:-"$BASE/../corpus-interp/manifest.tsv"}
CLI_RUN=${C27_CLI_RUN:-"$BASE/run.sh"}
INTERP_RUN=${C27_INTERP_RUN:-"$BASE/../corpus-interp/run.sh"}
WORK=${C27_WORK:-/tmp/c27-system-work}
case "$WORK" in /*) ;; *) WORK=$PWD/$WORK ;; esac
case "$FARM" in /*) ;; *) FARM=$PWD/$FARM ;; esac
rm -rf "$FARM"
mkdir -p "$FARM"
for man in "$MANIFEST_CLI" "$MANIFEST_INTERP"; do
	while IFS="$(printf '\t')" read -r name path; do
		[ -n "$name" ] || continue
		case "$path" in \#*) continue ;; esac
		ln -sf "$path" "$FARM/$name"
	done < "$man"
done
mkdir -p "$WORK"
CORPUS_OUT="$WORK/cli.out"
CORPUS_BIN="$FARM" CORPUS_WORK="$WORK/cli" sh "$CLI_RUN" > "$CORPUS_OUT"
cat "$CORPUS_OUT"
INTERP_TMP="$WORK/interp-raw.txt"
INTERP_BIN="$FARM" INTERP_WORK="$WORK/interp" sh "$INTERP_RUN" > "$INTERP_TMP"
INTERP_OUT="$WORK/interp.out"
sed '$d' "$INTERP_TMP" > "$INTERP_OUT"
run() {
	name=$1
	shift
	echo "CASE-BEGIN $name" >> "$INTERP_OUT"
	"$@" > "$WORK/.out" 2> "$WORK/.err"
	rc=$?
	sed 's/^/| /' "$WORK/.out" >> "$INTERP_OUT"
	grep -v '^\[EDEN-UNIMPL\]' "$WORK/.err" | sed 's/^/|ERR| /' >> "$INTERP_OUT"
	echo "CASE-END $name rc=$rc" >> "$INTERP_OUT"
}
mkdir -p "$WORK/mod"
cd "$WORK/mod"
run perl-mod-strict /usr/bin/perl -e 'use strict; use warnings; my $x=40+2; print "strict=$x\n"'
run perl-mod-filespec /usr/bin/perl -e 'use File::Spec; print join("|", File::Spec->splitpath("/a/b/c.txt")), "\n"; print File::Spec->catfile("a","b","c.txt"), "\n"; print File::Spec->canonpath("/a/./b/../c"), "\n"'
run perl-mod-dumper /usr/bin/perl -e 'use Data::Dumper; $Data::Dumper::Sortkeys=1; print Dumper([1,"x",{k=>42}])'
echo INTERP-END >> "$INTERP_OUT"
cat "$INTERP_OUT"
