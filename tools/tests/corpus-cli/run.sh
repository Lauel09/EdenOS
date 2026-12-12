#!/bin/sh
BIN=${CORPUS_BIN:-/usr/local/corpus/bin}
WORK=${CORPUS_WORK:-/tmp/corpus-work}
rm -rf "$WORK"
mkdir -p "$WORK/sub"
printf 'alpha\nbeta one\ngamma two\n' > "$WORK/f.txt"
printf 'x y z\n' > "$WORK/sub/g.txt"
printf 'second file\n' > "$WORK/sub/h.txt"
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
	"$@" > "$WORK/.out" 2> "$WORK/.err"
	rc=$?
	sed 's/^/| /' "$WORK/.out"
	sed 's/^/|ERR| /' "$WORK/.err"
	echo "CASE-END $name rc=$rc"
}
echo CORPUS-BEGIN
run sh "$BIN/sh" -c 'echo hello-sh; echo err-sh >&2; exit 3'
run zsh "$BIN/zsh" -c 'echo hello-zsh'
run env "$BIN/env" -i CORPUS=1
run uname-s "$BIN/uname" -s
run uname-m "$BIN/uname" -m
run uname-p "$BIN/uname" -p
run sw_vers "$BIN/sw_vers"
run sw_vers-productVersion "$BIN/sw_vers" -productVersion
run sw_vers-buildVersion "$BIN/sw_vers" -buildVersion
run tar-list sh -c '"$1" -cf a.tar f.txt sub/g.txt && "$1" -tf a.tar' _ "$BIN/tar"
run gzip sh -c 'printf "hello\n" | "$1" | "$1" -d' _ "$BIN/gzip"
run bzip2 sh -c 'printf "hello\n" | "$1" -c | "$1" -dc' _ "$BIN/bzip2"
run xz sh -c 'printf "hello\n" | "$1" -c | "$1" -dc' _ "$BIN/xz"
run sed sh -c 'printf "a1\nb2\n" | "$1" "s/[0-9]/X/"' _ "$BIN/sed"
run awk sh -c 'printf "x y z\n" | "$1" "{print \$2}"' _ "$BIN/awk"
run grep "$BIN/grep" -c two f.txt
run grep-nomatch "$BIN/grep" zzz f.txt
run find sh -c '"$1" sub -type f | sort' _ "$BIN/find"
run sqlite3 sh -c 'printf "CREATE TABLE t(v); INSERT INTO t VALUES(42); SELECT v FROM t;\n" | "$1" :memory:' _ "$BIN/sqlite3"
run plutil "$BIN/plutil" -p in.plist
if [ -f "$(dirname "$BIN")/magic.mgc" ]; then
	run file env MAGIC="$(dirname "$BIN")/magic.mgc" "$BIN/file" f.txt
else
	run file "$BIN/file" f.txt
fi
run cat "$BIN/cat" f.txt
run echo "$BIN/echo" hello-echo
run ls "$BIN/ls" sub
run cp sh -c '"$1" f.txt copy.txt && "$2" copy.txt' _ "$BIN/cp" "$BIN/cat"
run mkdir sh -c '"$1" newdir && "$2" newdir' _ "$BIN/mkdir" "$BIN/ls"
run sort sh -c 'printf "b\na\nc\n" | "$1"' _ "$BIN/sort"
run uniq sh -c 'printf "a\na\nb\n" | "$1" -c' _ "$BIN/uniq"
run head sh -c 'printf "1\n2\n3\n" | "$1" -2' _ "$BIN/head"
run wc "$BIN/wc" -l f.txt
run tr sh -c 'printf "abc\n" | "$1" a-z A-Z' _ "$BIN/tr"
run basename "$BIN/basename" /a/b/c.txt
run dirname "$BIN/dirname" /a/b/c.txt
run printf "$BIN/printf" '%s-%d\n' x 42
run true "$BIN/true"
run false "$BIN/false"
run cut sh -c 'printf "a:b:c\n" | "$1" -d: -f2' _ "$BIN/cut"
run tee sh -c 'printf "hi\n" | "$1" tee-out.txt && "$2" tee-out.txt' _ "$BIN/tee" "$BIN/cat"
echo CORPUS-END
