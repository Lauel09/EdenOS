#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B126 probe: host-pinned CLI checks for pboard, defaults, archives, file, vm_stat.
# usage: B126-probe.sh <pboard|defaults|archive|file|vmstat> [gen|check]
# gen runs on the macOS host to write the golden; check runs in the guest.
set -u
LC_ALL=C
TZ=UTC
export LC_ALL TZ
group=${1:-}
mode=${2:-check}
d=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
if [ -d /usr/local/share/B126/fixtures ]; then S=/usr/local/share/B126; FIX=$S/fixtures; else S=$d; FIX=$d/B126-fixtures; fi
T=$(mktemp -d "${TMPDIR:-/tmp}/b126.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT INT TERM
FILT=cat

sec() { echo "## $*"; }
emit() { sed -e "s|$T|@T@|g" -e "s|$FIX|@FIX@|g" -e "s|$S|@S@|g" -e 's/[[:space:]]*$//' "$1" | $FILT; }
run() {
	l=$1; shift
	sec "$l"
	"$@" >"$T/.o" 2>"$T/.e" </dev/null
	echo "rc=$?"
	echo "[out]"; emit "$T/.o"
	echo "[err]"; emit "$T/.e"
}
run_in() {
	l=$1; inp=$2; shift 2
	sec "$l"
	printf '%b' "$inp" | "$@" >"$T/.o" 2>"$T/.e"
	echo "rc=$?"
	echo "[out]"; emit "$T/.o"
	echo "[err]"; emit "$T/.e"
}
runp() {
	l=$1; code=$2
	sec "$l"
	( eval "$code" ) >"$T/.o" 2>"$T/.e" </dev/null
	echo "rc=$?"
	echo "[out]"; emit "$T/.o"
	echo "[err]"; emit "$T/.e"
}
tree() {
	( cd "$1" && find . | LC_ALL=C sort | while read -r f; do
		if [ -L "$f" ]; then printf 'l %s -> %s\n' "$f" "$(readlink "$f")"
		elif [ -d "$f" ]; then printf 'd %s %s\n' "$f" "$(stat -f %Lp "$f")"
		else printf 'f %s %s %s\n' "$f" "$(stat -f %Lp "$f")" "$(cksum < "$f" | cut -d' ' -f1)"; fi
	done )
}
normdef() { awk '!/^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] /'; }

g_pboard() {
	N=com.eden.b126.probe
	run pboard-reset sh -c "printf '' | pbcopy -pboard $N"
	run pboard-read-empty pbpaste -pboard $N
	run_in pboard-copy "b126-hello\n" pbcopy -pboard $N
	run pboard-paste pbpaste -pboard $N
	run pboard-prefer-txt pbpaste -pboard $N -Prefer txt
	run pboard-prefer-rtf-fallback pbpaste -pboard $N -Prefer rtf
	run pboard-badopt-paste pbpaste -Z -pboard $N
	run_in pboard-badopt-copy "x" pbcopy -Z -pboard $N
	run pboard-badopt-paste2 pbpaste -pboard $N
	run_in pboard-copy-empty "" pbcopy -pboard $N
	run pboard-paste-empty pbpaste -pboard $N
	run pboard-reset-end sh -c "printf '' | pbcopy -pboard $N"
}

g_defaults() {
	D=com.eden.b126.probe
	defaults delete "$D" >/dev/null 2>&1
	FILT=normdef
	run defaults-noargs defaults
	run defaults-bogus defaults bogus
	run defaults-read-missing defaults read "$D"
	run defaults-read-missing-key defaults read "$D" key
	run defaults-read-type-missing defaults read-type "$D" key
	run defaults-delete-missing defaults delete "$D"
	run defaults-write-string defaults write "$D" s -string hello
	run defaults-read-string defaults read "$D" s
	run defaults-read-type-string defaults read-type "$D" s
	run defaults-write-int defaults write "$D" n -int 42
	run defaults-read-int defaults read "$D" n
	run defaults-write-bool defaults write "$D" b -bool YES
	run defaults-read-bool defaults read "$D" b
	run defaults-write-float defaults write "$D" f -float 1.5
	run defaults-read-float defaults read "$D" f
	run defaults-write-array defaults write "$D" a -array x y
	run defaults-read-array defaults read "$D" a
	run defaults-write-dict defaults write "$D" d -dict k1 v1 k2 v2
	run defaults-read-dict defaults read "$D" d
	run defaults-read-domain defaults read "$D"
	run defaults-delete-key defaults delete "$D" s
	run defaults-read-deleted defaults read "$D" s
	run defaults-delete-domain defaults delete "$D"
	run defaults-read-after-delete defaults read "$D"
	FILT=cat
	defaults delete "$D" >/dev/null 2>&1
}

g_archive() {
	mkdir -p "$T/src/sub"
	printf 'one\n' > "$T/src/a.txt"
	printf 'two\n' > "$T/src/sub/b.txt"
	ln -s a.txt "$T/src/link"
	chmod 640 "$T/src/sub/b.txt"
	( cd "$T/src" && tar -cf "$T/a.tar" . )
	runp tar-list 'tar -tf "$T/a.tar" | LC_ALL=C sort'
	mkdir "$T/x"
	run tar-extract tar -xf "$T/a.tar" -C "$T/x"
	sec tar-extracted; tree "$T/x"
	run tar-read-fixture tar -tf "$FIX/data.tar"
	run_in gzip-roundtrip "b126 gzip payload\n" sh -c 'gzip -c | gzip -d'
	run gzip-test gzip -t "$FIX/data.gz"
	run_in bzip2-roundtrip "b126 bzip2 payload\n" sh -c 'bzip2 -c | bzip2 -d'
	run bzip2-test bzip2 -t "$FIX/data.bz2"
	run_in xz-roundtrip "b126 xz payload\n" sh -c 'xz -c | xz -d'
	run xz-test xz -t "$FIX/data.xz"
	runp xz-list 'xz -l "$FIX/data.xz" | sed -E "s/[[:space:]]+/ /g"'
	run unzip-list unzip -l "$FIX/data.zip"
	run unzip-stream unzip -p "$FIX/data.zip" hello.txt
	mkdir "$T/z"
	run unzip-extract unzip -q -o -d "$T/z" "$FIX/data.zip"
	sec unzip-extracted; tree "$T/z"
	mkdir "$T/dsrc"
	printf 'ditto file\n' > "$T/dsrc/f.txt"
	chmod 750 "$T/dsrc/f.txt"
	ln -s f.txt "$T/dsrc/l"
	mkdir "$T/ddst"
	run ditto-copy ditto "$T/dsrc" "$T/ddst"
	sec ditto-copied; tree "$T/ddst"
	run ditto-create ditto -c -k "$T/dsrc" "$T/d.zip"
	run ditto-extract ditto -x -k "$T/d.zip" "$T/dext"
	sec ditto-extracted; tree "$T/dext"
}

g_file() {
	[ -e "$FIX/empty" ] || : > "$FIX/empty"
	runp file-fixtures 'cd "$FIX" && file *'
	run file-dir file "$FIX"
	run file-empty file "$FIX/empty"
}

g_vmstat() {
	runp vmstat-shape 'vm_stat | sed -E "s/ +[0-9]+\.$/ #./; s/\(page size of [0-9]+ bytes\)/(page size of # bytes)/"'
	runp vmstat-width 'vm_stat | awk "NR>1 {print length(\$0)}" | LC_ALL=C sort -u'
	runp vmstat-labels 'vm_stat | sed -E "s/:.*//" | LC_ALL=C sort'
	runp vmstat-rc 'vm_stat >/dev/null; echo rc=$?'
	runp vmstat-pages-free 'vm_stat | grep "^Pages free" | grep -cE "[0-9]+\."'
}

case "$group" in
pboard) g_pboard ;;
defaults) g_defaults ;;
archive) g_archive ;;
file) g_file ;;
vmstat) g_vmstat ;;
*) echo "usage: $0 <pboard|defaults|archive|file|vmstat> [gen|check]" >&2; exit 2 ;;
esac >"$T/actual"

G=$S/B126-$group-golden.txt
[ -f "$G" ] || G=$d/B126-$group-golden.txt
if [ "$mode" = gen ]; then
	cp "$T/actual" "$G"
	echo "B126-$group golden written: $G"
	exit 0
fi
if [ ! -f "$G" ]; then
	echo "B126-$group GATE FAIL (no golden $G)" | tee "$T/verdict"
	exit 1
fi
if diff -u "$G" "$T/actual" >"$T/diff"; then
	echo "B126-$group GATE PASS"
else
	echo "B126-$group GATE FAIL (see diff)"
	head -200 "$T/diff"
	exit 1
fi
