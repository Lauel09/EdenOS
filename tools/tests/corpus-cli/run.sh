#!/bin/sh
export LC_ALL=C
BIN=${CORPUS_BIN:-/usr/local/corpus/bin}
WORK=${CORPUS_WORK:-/tmp/corpus-work}
rm -rf "$WORK"
mkdir -p "$WORK/sub"
printf 'alpha\nbeta one\ngamma two\n' > "$WORK/f.txt"
printf 'x y z\n' > "$WORK/sub/g.txt"
printf 'second file\n' > "$WORK/sub/h.txt"
printf 'a\tb\tc\n' > "$WORK/tabs.txt"
printf 'a    b    c\n' > "$WORK/spaces.txt"
printf 'ab\bc\n' > "$WORK/col.txt"
printf 'a 1\nb 2\nc 3\n' > "$WORK/j1.txt"
printf 'a x\nc z\n' > "$WORK/j2.txt"
printf 'apple\nbanana\n' > "$WORK/words.txt"
printf 'x\n@(#)C9 1.0\n' > "$WORK/what.txt"
printf '.Dd January 1, 2020\n.Dt TEST 1\n.Os TestOS\n.Sh NAME\n.Nm test\n.Nd a test\n.Sh DESCRIPTION\nThe .Nm command.\n' > "$WORK/t.1"
cat > "$WORK/in.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0">
<dict>
<key>alpha</key>
<integer>42</integer>
<key>beta</key>
<array>
<string>one</string>
<string>two</string>
</array>
</dict>
</plist>
EOF
cd "$WORK"
run() {
	name=$1
	shift
	echo "CASE-BEGIN $name"
	"$@" < /dev/null > "$WORK/.out" 2> "$WORK/.err"
	rc=$?
	sed 's/^/| /' "$WORK/.out"
	grep -v '^\[EDEN-UNIMPL\]' "$WORK/.err" | sed 's/^/|ERR| /'
	echo "CASE-END $name rc=$rc"
}
echo CORPUS-BEGIN
run sh-redirect sh -c 'echo out; echo err >&2'
run zsh "$BIN/zsh" -c 'echo hello-zsh'
run env "$BIN/env" -i CORPUS=1
run env-two "$BIN/env" -i A=1 B=2
run uname-s "$BIN/uname" -s
run uname-m "$BIN/uname" -m
run arch sh -c 'printf "%s|%s\n" "$("$1")" "$("$1" | wc -c | tr -d " ")"' _ "$BIN/arch"
run uname-p "$BIN/uname" -p
run tar-list sh -c 'LC_ALL=C "$1" -cf a.tar f.txt sub/g.txt && LC_ALL=C "$1" -tf a.tar' _ "$BIN/tar"
run tar-extract sh -c 'LC_ALL=C "$1" -cf b.tar f.txt sub && mkdir x && cd x && LC_ALL=C "$1" -xf ../b.tar && cat f.txt' _ "$BIN/tar"
run gzip sh -c 'printf "hello\n" | "$1" | "$1" -d' _ "$BIN/gzip"
run gzip-level sh -c 'printf "hello\n" | "$1" -9 | "$1" -dc' _ "$BIN/gzip"
run bzip2 sh -c 'printf "hello\n" | "$1" -c | "$1" -dc' _ "$BIN/bzip2"
run bzip2-level sh -c 'printf "hello\n" | "$1" -1 | "$1" -dc' _ "$BIN/bzip2"
run xz sh -c 'printf "hello\n" | "$1" -c | "$1" -dc' _ "$BIN/xz"
run xz-level sh -c 'printf "hello\n" | "$1" -0 | "$1" -dc' _ "$BIN/xz"
run sed sh -c 'printf "a1\nb2\n" | "$1" "s/[0-9]/X/"' _ "$BIN/sed"
run sed-range sh -c 'printf "a\nb\nc\n" | "$1" -n "2p"' _ "$BIN/sed"
run awk sh -c 'printf "x y z\n" | "$1" "{print \$2}"' _ "$BIN/awk"
run awk-fields sh -c 'printf "a b\nc d\n" | "$1" "{print \$2}"' _ "$BIN/awk"
run grep "$BIN/grep" -c two f.txt
run grep-nomatch "$BIN/grep" zzz f.txt
run grep-v "$BIN/grep" -v one f.txt
run grep-n "$BIN/grep" -n two f.txt
run find sh -c '"$1" sub -type f | sort' _ "$BIN/find"
run find-name sh -c '"$1" sub -name "*.txt" | sort' _ "$BIN/find"
run sqlite3 sh -c 'printf "CREATE TABLE t(v); INSERT INTO t VALUES(42); SELECT v FROM t;\n" | "$1" :memory:' _ "$BIN/sqlite3"
if [ -f "$(dirname "$BIN")/magic.mgc" ]; then
	run file env MAGIC="$(dirname "$BIN")/magic.mgc" "$BIN/file" f.txt
	run file-plist env MAGIC="$(dirname "$BIN")/magic.mgc" "$BIN/file" in.plist
else
	run file "$BIN/file" f.txt
	run file-plist "$BIN/file" in.plist
fi
run cat "$BIN/cat" f.txt
run cat-n "$BIN/cat" -n f.txt
run echo "$BIN/echo" hello-echo
run ls "$BIN/ls" sub
run cp sh -c '"$1" f.txt copy.txt && "$2" copy.txt' _ "$BIN/cp" "$BIN/cat"
run cp-r sh -c '"$1" -R sub sub2 && "$2" sub2/g.txt' _ "$BIN/cp" "$BIN/cat"
run mkdir sh -c '"$1" newdir && "$2" newdir' _ "$BIN/mkdir" "$BIN/ls"
run mkdir-p sh -c '"$1" -p a/b/c && "$2" -d a/b/c && "$2" a/b' _ "$BIN/mkdir" "$BIN/ls"
run sort sh -c 'printf "b\na\nc\n" | "$1"' _ "$BIN/sort"
run sort-n sh -c 'printf "10\n2\n1\n" | "$1" -n' _ "$BIN/sort"
run sort-r sh -c 'printf "a\nc\nb\n" | "$1" -r' _ "$BIN/sort"
run uniq sh -c 'printf "a\na\nb\n" | "$1" -c' _ "$BIN/uniq"
run uniq-d sh -c 'printf "a\na\nb\n" | "$1" -d' _ "$BIN/uniq"
run head sh -c 'printf "1\n2\n3\n" | "$1" -2' _ "$BIN/head"
run head-c sh -c 'printf "abcdef\n" | "$1" -c 3; echo' _ "$BIN/head"
run wc "$BIN/wc" -l f.txt
run wc-w "$BIN/wc" -w f.txt
run wc-c "$BIN/wc" -c f.txt
run tr sh -c 'printf "abc\n" | "$1" a-z A-Z' _ "$BIN/tr"
run tr-d sh -c 'printf "a1b2\n" | "$1" -d 0-9' _ "$BIN/tr"
run basename "$BIN/basename" /a/b/c.txt
run basename-suffix "$BIN/basename" /a/b/c.txt .txt
run dirname "$BIN/dirname" /a/b/c.txt
run dirname-multi "$BIN/dirname" /a/b/c /x/y
run printf "$BIN/printf" '%s-%d\n' x 42
run printf-more "$BIN/printf" '%05d|%x|%s\n' 42 255 hi
run true "$BIN/true"
run false "$BIN/false"
run cut sh -c 'printf "a:b:c\n" | "$1" -d: -f2' _ "$BIN/cut"
run cut-c sh -c 'printf "abcdef\n" | "$1" -c 2-4' _ "$BIN/cut"
run tee sh -c 'printf "hi\n" | "$1" tee-out.txt && "$2" tee-out.txt' _ "$BIN/tee" "$BIN/cat"
run tee-a sh -c 'printf "one\n" | "$1" t.txt && printf "two\n" | "$1" -a t.txt && "$2" t.txt' _ "$BIN/tee" "$BIN/cat"
run date-epoch "$BIN/date" -u -r 1234567890 +%Y-%m-%dT%H:%M:%SZ
run date-seconds "$BIN/date" -u -r 0 +%s
run pwd sh -c 'cd sub && "$1"' _ "$BIN/pwd"
run expr-add "$BIN/expr" 2 + 3
run expr-mod "$BIN/expr" 10 % 3
run seq-simple "$BIN/seq" 5
run seq-step "$BIN/seq" 2 2 10
run seq-width "$BIN/seq" -w 8 11
run od-chars "$BIN/od" -An -c f.txt
run od-hex "$BIN/od" -An -tx1 f.txt
run xxd "$BIN/xxd" f.txt
run xxd-plain "$BIN/xxd" -p f.txt
run hexdump-c "$BIN/hexdump" -C f.txt
run hexdump-d "$BIN/hexdump" -d f.txt
run base64-enc "$BIN/base64" -i f.txt
run base64-dec sh -c '"$1" -i f.txt | "$1" -D' _ "$BIN/base64"
run cksum "$BIN/cksum" f.txt sub/g.txt
run paste "$BIN/paste" f.txt sub/g.txt
run paste-d "$BIN/paste" -d: f.txt sub/g.txt
run expand sh -c '"$1" -t 4 tabs.txt' _ "$BIN/expand"
run unexpand sh -c '"$1" -t 4 spaces.txt' _ "$BIN/unexpand"
run fold-w "$BIN/fold" -w 5 f.txt
run fold-s "$BIN/fold" -s -w 10 f.txt
run nl "$BIN/nl" f.txt
run nl-ba "$BIN/nl" -ba sub/g.txt
run split sh -c '"$1" -l 1 f.txt part- && cat part-aa part-ab part-ac' _ "$BIN/split"
run cmp-same sh -c '"$1" f.txt f.txt; echo rc=$?' _ "$BIN/cmp"
run cmp-diff sh -c '"$1" f.txt sub/g.txt; echo rc=$?' _ "$BIN/cmp"
run diff sh -c '"$1" f.txt sub/g.txt; echo rc=$?' _ "$BIN/diff"
run iconv sh -c '"$1" -f UTF-8 -t UTF-16LE f.txt | "$2" -An -tx1' _ "$BIN/iconv" "$BIN/od"
run col sh -c '"$1" -b < col.txt' _ "$BIN/col"
run pr sh -c '"$1" -t -2 f.txt' _ "$BIN/pr"
run stat-size "$BIN/stat" -f %z f.txt
run stat-name "$BIN/stat" -f %N sub/g.txt
run touch-rmdir sh -c 'mkdir d1 && "$1" d1/x && "$3" d1/x && "$2" d1' _ "$BIN/touch" "$BIN/rmdir" "$BIN/rm"
run ln-readlink sh -c '"$1" -s f.txt link && "$2" link && "$3" link && "$4" link' _ "$BIN/ln" "$BIN/readlink" "$BIN/cat" "$BIN/rm"
run mv-chmod sh -c '"$1" f.txt t.txt && "$2" 400 t.txt && "$3" -f %Sp t.txt && "$4" t.txt u.txt && "$5" u.txt && "$6" u.txt' _ "$BIN/cp" "$BIN/chmod" "$BIN/stat" "$BIN/mv" "$BIN/cat" "$BIN/rm"
run xargs-echo sh -c 'printf "a b c\n" | "$1" echo' _ "$BIN/xargs"
run xargs-n1 sh -c 'printf "1\n2\n" | "$1" -n1 echo' _ "$BIN/xargs"
run tail-n "$BIN/tail" -n 2 f.txt
run tail-c "$BIN/tail" -c 5 f.txt
run yes-head sh -c '"$1" hi | "$2" -n 3' _ "$BIN/yes" "$BIN/head"
run fmt "$BIN/fmt" f.txt
run join "$BIN/join" j1.txt j2.txt
run comm "$BIN/comm" j1.txt j2.txt
run colrm sh -c 'printf "abcdef\n" | "$1" 2 4' _ "$BIN/colrm"
run look "$BIN/look" app words.txt
run vis sh -c 'printf "a\tb\n" | "$1"' _ "$BIN/vis"
run unvis sh -c 'printf "a\\tb\n" | "$1"' _ "$BIN/unvis"
run mkfifo sh -c '"$1" fifo && "$2" -f %HT fifo && "$3" fifo' _ "$BIN/mkfifo" "$BIN/stat" "$BIN/rm"
run unlink sh -c '"$1" f.txt u.txt && "$2" u.txt && test ! -e u.txt && echo gone' _ "$BIN/cp" "$BIN/unlink"
run tsort sh -c 'printf "a b\nb c\n" | "$1"' _ "$BIN/tsort"
run sum "$BIN/sum" f.txt
run banner "$BIN/banner" HI
run what "$BIN/what" what.txt
run rs sh -c 'printf "a b c\nd e f\n" | "$1" -t 2' _ "$BIN/rs"
run chflags sh -c '"$1" uchg f.txt && "$2" -f %Sf f.txt && "$1" nouchg f.txt' _ "$BIN/chflags" "$BIN/stat"
run uuencode sh -c '"$1" sub/g.txt g.txt > enc.txt && "$2" enc.txt && cat g.txt' _ "$BIN/uuencode" "$BIN/uudecode"
run compress sh -c '/bin/cat f.txt > c.txt && "$1" -f c.txt && "$2" -c c.txt.Z' _ "$BIN/compress" "$BIN/uncompress"
run zcat sh -c '/bin/cat f.txt > c2.txt && "$1" -f c2.txt && "$2" c2.txt.Z' _ "$BIN/compress" "$BIN/zcat"
run dd sh -c '"$1" if=f.txt of=o.txt bs=4 count=2 2>/dev/null && cat o.txt; echo' _ "$BIN/dd"
run bash "$BIN/bash" -c 'echo hello-bash; echo err-bash >&2; exit 4'
run csh "$BIN/csh" -f -c 'echo hello-csh'
run tcsh "$BIN/tcsh" -f -c 'echo hello-tcsh'
run getopt "$BIN/getopt" ab:c -a -b val x
run patch sh -c 'printf "a\n" > f2.txt; printf "1c1\n< a\n---\n> b\n" | "$1" f2.txt; cat f2.txt' _ "$BIN/patch"
run mandoc "$BIN/mandoc" t.1
run zip sh -c '"$1" -q -X a.zip f.txt && "$2" -p a.zip f.txt' _ "$BIN/zip" "$BIN/unzip"
run unzip sh -c '"$1" -q -X a.zip f.txt && "$2" -l a.zip | tail -n 2' _ "$BIN/zip" "$BIN/unzip"
run bc sh -c 'printf "2+3\n" | "$1"' _ "$BIN/bc"
run dc sh -c 'printf "2 3 + p\n" | "$1"' _ "$BIN/dc"
run ed sh -c 'printf "a\nhello\n.\nw e.txt\nq\n" | "$1" -s; cat e.txt' _ "$BIN/ed"
run xmllint "$BIN/xmllint" --format in.plist
run cpio sh -c 'printf "f.txt\n" | "$1" -o > c.cpio 2>/dev/null && "$1" -it < c.cpio' _ "$BIN/cpio"
run gunzip sh -c '"$1" -c f.txt > g.gz && "$2" -c g.gz' _ "$BIN/gzip" "$BIN/gunzip"
run bunzip2 sh -c '"$1" -c f.txt | "$2" -c' _ "$BIN/bzip2" "$BIN/bunzip2"
run lzma sh -c '"$1" -c f.txt | "$1" -dc' _ "$BIN/lzma"
run csplit sh -c '"$1" -f part f.txt 2 && cat part00 part01' _ "$BIN/csplit"
run unxz sh -c '"$1" -c f.txt > u.xz && "$2" -c u.xz' _ "$BIN/xz" "$BIN/unxz"
run getconf-pagesize "$BIN/getconf" PAGESIZE
run getconf-pathmax "$BIN/getconf" _POSIX_PATH_MAX
run which sh -c 'env PATH=/usr/bin:/bin "$1" sh cat nosuch; echo rc=$?' _ "$BIN/which"
run mktemp sh -c 'd=$("$1" /tmp/corpus.XXXXXX) && [ -f "$d" ] && echo created && rm -f "$d"' _ "$BIN/mktemp"
run ksh "$BIN/ksh" -c 'echo hello-ksh; x=5; echo $((x*2))'
run md5 "$BIN/md5" f.txt
run du-k "$BIN/du" -k f.txt
run pax sh -c '"$1" -w -f a.pax f.txt sub/g.txt && mkdir pd && cd pd && "$1" -r -f ../a.pax && "$2" f.txt sub/g.txt' _ "$BIN/pax" "$BIN/cat"
run xattr sh -c '"$1" -w user.corpus hello f.txt && "$1" f.txt && "$1" -p user.corpus f.txt && "$1" -d user.corpus f.txt && "$1" f.txt; echo rc=$?' _ "$BIN/xattr"
run test-file sh -c '"$1" -f f.txt; echo rc=$?; "$1" -d f.txt; echo rc=$?' _ "$BIN/test"
run link-hard sh -c '"$1" f.txt l2.txt && "$2" l2.txt && "$3" f.txt l2.txt' _ "$BIN/link" "$BIN/cat" "$BIN/cmp"
echo CORPUS-END
