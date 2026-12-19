#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# One case per binary in manifest.tsv; same script runs on the macOS host and in the guest.
export LC_ALL=C
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BIN=${CORPUS_BIN:-$HERE/bin}
WORK=${CORPUS_WORK:-/tmp/corpus-work}
PYZIP=${CORPUS_PY:-$HERE/python/stdlib0.zip}
PYLIB=${CORPUS_PYLIB:-$HERE/python/lib}
PYHOME=${CORPUS_PYHOME:-$HERE/python/home}

p() {
	line=$(awk -F'\t' -v n="$1" '$1==n{print; exit}' "$HERE/manifest.tsv")
	path=$(printf '%s' "$line" | cut -f2)
	where=$(printf '%s' "$line" | cut -f3)
	if [ "$where" = abs ]; then
		printf '%s\n' "$path"
	else
		printf '%s\n' "$BIN/$(basename "$path")"
	fi
}

rm -rf "$WORK"
mkdir -p "$WORK/sub" "$WORK/tree/deep"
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
printf 'alpha one\nbeta two\ngamma three\n' > "$WORK/tree/a.txt"
printf 'alpha beta\ngamma alpha\n' > "$WORK/tree/b.log"
printf 'delta\n' > "$WORK/tree/deep/c.txt"
cat > "$WORK/data.json" <<'EOF'
{"users":[{"name":"carol","age":41},{"name":"alice","age":29},{"name":"bob","age":35}],"meta":{"v":2}}
EOF
cat > "$WORK/filter.jq" <<'EOF'
.users | map(select(.age >= 30)) | sort_by(.name) | map(.name + ":" + (.age|tostring))
EOF
cat > "$WORK/case.sql" <<'EOF'
CREATE TABLE t(k TEXT, v INTEGER);
BEGIN;
INSERT INTO t VALUES('a',1),('b',2);
ROLLBACK;
BEGIN;
INSERT INTO t VALUES('c',3);
INSERT INTO t VALUES('d',4);
COMMIT;
EOF
cat > "$WORK/pycase.py" <<'EOF'
import json, re, collections, math
words = open("f.txt").read().split()
data = json.load(open("data.json"))
ages = [u["age"] for u in data["users"]]
print("words", len(words), sorted(collections.Counter(words).items()))
print("ages", sorted(ages), "sum", sum(ages), "isqrt", math.isqrt(sum(ages)))
print("re", re.sub(r"[a-z]", ".", " ".join(sorted(data["meta"]))))
print("json", json.dumps({"n": len(ages), "names": sorted(u["name"] for u in data["users"])}, sort_keys=True))
EOF
cat > "$WORK/nodecase.js" <<'EOF'
const fs = require("fs");
const data = JSON.parse(fs.readFileSync("data.json", "utf8"));
const ages = data.users.map(u => u.age);
const lines = fs.readFileSync("f.txt", "utf8").trim().split("\n");
console.log("ages", ages.slice().sort((a, b) => a - b).join(","), "max", Math.max(...ages));
console.log("lines", lines.length, lines.map(l => l.replace(/[0-9]/g, "#").toUpperCase()).join("|"));
console.log("json", JSON.stringify({ meta: data.meta, names: data.users.map(u => u.name).sort() }));
EOF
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
CASES=":$(awk -F'\t' '{printf "%s:", $1}' "$HERE/manifest.tsv")"
has_case() {
	case "$CASES" in *":$1:"*) return 0 ;; *) return 1 ;; esac
}
run() {
	name=$1
	shift
	has_case "$name" || return 0
	[ -n "${CORPUS_TRACE_DEV:-}" ] && echo "CORPUS_TRACE $name" > "$CORPUS_TRACE_DEV"
	echo "CASE-BEGIN $name"
	"$@" < /dev/null > "$WORK/.out" 2> "$WORK/.err"
	rc=$?
	if [ -s "$WORK/.out" ]; then
		while IFS= read -r _l || [ -n "$_l" ]; do
			printf '| %s\n' "$_l"
		done < "$WORK/.out"
	fi
	if [ -s "$WORK/.err" ]; then
		while IFS= read -r _l || [ -n "$_l" ]; do
			case "$_l" in '[EDEN-UNIMPL]'*) continue ;; esac
			printf '|ERR| %s\n' "$_l"
		done < "$WORK/.err"
	fi
	echo "CASE-END $name rc=$rc"
}
echo CORPUS-BEGIN
run zsh "$BIN/zsh" -c 'echo hello-zsh; x=5; echo $((x*2)); print -l b a | sort'
run env "$BIN/env" -i CORPUS=1
run uname "$BIN/uname" -s
run tar sh -c 'LC_ALL=C "$1" -cf a.tar f.txt sub/g.txt && LC_ALL=C "$1" -tf a.tar' _ "$BIN/tar"
run gzip sh -c 'printf "hello\n" | "$1" -9 | "$1" -dc' _ "$BIN/gzip"
run bzip2 sh -c 'printf "hello\n" | "$1" -1 | "$1" -dc' _ "$BIN/bzip2"
run xz sh -c 'printf "hello\n" | "$1" -0 | "$1" -dc' _ "$BIN/xz"
run sed sh -c 'printf "a1\nb2\n" | "$1" "s/[0-9]/X/"' _ "$BIN/sed"
run awk sh -c 'printf "x y z\n" | "$1" "{print \$2}"' _ "$BIN/awk"
run grep "$BIN/grep" -c two f.txt
run find sh -c '"$1" sub -type f | sort' _ "$BIN/find"
run sqlite3 sh -c 'printf "CREATE TABLE t(v); INSERT INTO t VALUES(42);\nBEGIN;\nINSERT INTO t VALUES(7);\nROLLBACK;\nSELECT v FROM t ORDER BY v;\n" | "$1" :memory:' _ "$BIN/sqlite3"
run file env MAGIC="$(dirname "$BIN")/magic.mgc" "$BIN/file" f.txt in.plist
run cat "$BIN/cat" f.txt
run ls "$BIN/ls" sub
run echo "$BIN/echo" hello-echo
run cp sh -c '"$1" f.txt copy.txt && "$2" copy.txt' _ "$BIN/cp" "$BIN/cat"
run mkdir sh -c '"$1" newdir && "$2" -d newdir' _ "$BIN/mkdir" "$BIN/ls"
run rmdir sh -c 'mkdir d2 && "$1" d2 && test ! -d d2 && echo gone' _ "$BIN/rmdir"
run rm sh -c 'touch x.txt && "$1" x.txt && test ! -e x.txt && echo gone' _ "$BIN/rm"
run mv sh -c 'cp f.txt m.txt && "$1" m.txt m2.txt && cat m2.txt' _ "$BIN/mv"
run chmod sh -c 'touch c.txt && "$1" 400 c.txt && ls -l c.txt | cut -c1-10' _ "$BIN/chmod"
run ln sh -c '"$1" -s f.txt link && "$2" link && "$3" link' _ "$BIN/ln" "$BIN/readlink" "$BIN/cat"
run readlink sh -c '"$1" -s f.txt l2 && "$2" l2' _ "$BIN/ln" "$BIN/readlink"
run sort sh -c 'printf "b\na\nc\n" | "$1"' _ "$BIN/sort"
run uniq sh -c 'printf "a\na\nb\n" | "$1" -c' _ "$BIN/uniq"
run head sh -c 'printf "1\n2\n3\n" | "$1" -2' _ "$BIN/head"
run tail "$BIN/tail" -n 2 f.txt
run wc "$BIN/wc" -l f.txt
run tr sh -c 'printf "abc\n" | "$1" a-z A-Z' _ "$BIN/tr"
run basename "$BIN/basename" /a/b/c.txt .txt
run dirname "$BIN/dirname" /a/b/c.txt
run printf "$BIN/printf" '%s-%d\n' x 42
run true "$BIN/true"
run false sh -c '"$1" || echo rc=$?' _ "$BIN/false"
run cut sh -c 'printf "a:b:c\n" | "$1" -d: -f2' _ "$BIN/cut"
run tee sh -c 'printf "hi\n" | "$1" tee-out.txt && "$2" tee-out.txt' _ "$BIN/tee" "$BIN/cat"
run yes sh -c '"$1" hi | head -n 3' _ "$BIN/yes"
run date "$BIN/date" -u -r 1234567890 +%Y-%m-%dT%H:%M:%SZ
run pwd sh -c 'cd sub && "$1"' _ "$BIN/pwd"
run expr sh -c '"$1" 2 + 3; "$1" 10 % 3' _ "$BIN/expr"
run seq "$BIN/seq" -w 8 11
run od "$BIN/od" -An -c f.txt
run xxd "$BIN/xxd" -p f.txt
run hexdump "$BIN/hexdump" -C f.txt
run base64 sh -c '"$1" -i f.txt | "$1" -D' _ "$BIN/base64"
run cksum "$BIN/cksum" f.txt sub/g.txt
run paste "$BIN/paste" -d: f.txt sub/g.txt
run expand sh -c '"$1" -t 4 tabs.txt' _ "$BIN/expand"
run unexpand sh -c '"$1" -t 4 spaces.txt' _ "$BIN/unexpand"
run fold "$BIN/fold" -s -w 10 f.txt
run nl "$BIN/nl" f.txt
run split sh -c '"$1" -l 1 f.txt part- && cat part-aa part-ab part-ac' _ "$BIN/split"
run cmp sh -c '"$1" f.txt f.txt; echo same=$?; "$1" f.txt sub/g.txt; echo diff=$?' _ "$BIN/cmp"
run diff sh -c '"$1" f.txt sub/g.txt; echo rc=$?' _ "$BIN/diff"
run iconv sh -c '"$1" -f UTF-8 -t UTF-16LE f.txt | "$2" -An -tx1' _ "$BIN/iconv" "$BIN/od"
run pr sh -c '"$1" -t -2 f.txt' _ "$BIN/pr"
run stat sh -c '"$1" -f %z f.txt; "$1" -f %N sub/g.txt' _ "$BIN/stat"
run touch sh -c '"$1" new.txt && test -f new.txt && echo created' _ "$BIN/touch"
run xargs sh -c 'printf "a b c\n" | "$1" echo' _ "$BIN/xargs"
run fmt "$BIN/fmt" f.txt
run join "$BIN/join" j1.txt j2.txt
run comm "$BIN/comm" j1.txt j2.txt
run colrm sh -c 'printf "abcdef\n" | "$1" 2 4' _ "$BIN/colrm"
run mkfifo sh -c '"$1" fifo && "$2" -f %HT fifo && rm fifo' _ "$BIN/mkfifo" "$BIN/stat"
run unlink sh -c 'cp f.txt u.txt && "$1" u.txt && test ! -e u.txt && echo gone' _ "$BIN/unlink"
run tsort sh -c 'printf "a b\nb c\n" | "$1"' _ "$BIN/tsort"
run uudecode sh -c '"$1" sub/g.txt g.txt > enc.txt && "$2" enc.txt && cat g.txt' _ "$BIN/uuencode" "$BIN/uudecode"
run uuencode sh -c '"$1" sub/g.txt g.txt' _ "$BIN/uuencode"
run dd sh -c '"$1" if=f.txt of=o.txt bs=4 count=2 2>/dev/null && cat o.txt; echo' _ "$BIN/dd"
run bash "$BIN/bash" -c 'trap "echo trapped" USR1; kill -USR1 $$; echo after-trap; (echo subshell; exit 3); echo sub-rc=$?; set -o pipefail; false | true; echo pipe-rc=$?'
run getopt "$BIN/getopt" ab:c -a -b val x
run zip sh -c '"$1" -q -X a.zip f.txt && "$2" -p a.zip f.txt' _ "$BIN/zip" "$BIN/unzip"
run unzip sh -c '"$1" -q -X b.zip f.txt && "$2" -l b.zip | tail -n 2' _ "$BIN/zip" "$BIN/unzip"
run gunzip sh -c '"$1" -c f.txt > g.gz && "$2" -c g.gz' _ "$BIN/gzip" "$BIN/gunzip"
run bunzip2 sh -c '"$1" -c f.txt | "$2" -c' _ "$BIN/bzip2" "$BIN/bunzip2"
run lzma sh -c '"$1" -c f.txt | "$1" -dc' _ "$BIN/lzma"
run csplit sh -c '"$1" -f part f.txt 2 && cat part00 part01' _ "$BIN/csplit"
run unxz sh -c '"$1" -c f.txt > u.xz && "$2" -c u.xz' _ "$BIN/xz" "$BIN/unxz"
run xattr sh -c '"$1" -w user.corpus hello f.txt && "$1" f.txt && "$1" -p user.corpus f.txt && "$1" -d user.corpus f.txt && "$1" f.txt; echo rc=$?' _ "$BIN/xattr"
run getconf sh -c '"$1" PAGESIZE; "$1" _POSIX_PATH_MAX' _ "$BIN/getconf"
run which sh -c 'env PATH=/usr/bin:/bin "$1" sh cat nosuch; echo rc=$?' _ "$BIN/which"
run mktemp sh -c 'd=$("$1" /tmp/corpus.XXXXXX) && [ -f "$d" ] && echo created && rm -f "$d"' _ "$BIN/mktemp"
run ksh "$BIN/ksh" -c 'echo hello-ksh; x=5; echo $((x*2)); echo sub-$(echo inner)'
run md5 "$BIN/md5" f.txt
run du sh -c '"$1" -k f.txt' _ "$BIN/du"
run test sh -c '"$1" -f f.txt; echo rc=$?; "$1" -d f.txt; echo rc=$?' _ "$BIN/test"
run link sh -c '"$1" f.txt l2.txt && "$2" l2.txt && "$3" f.txt l2.txt' _ "$BIN/link" "$BIN/cat" "$BIN/cmp"
run arch sh -c 'printf "%s|%s\n" "$("$1")" "$("$1" | wc -c | tr -d " ")"' _ "$BIN/arch"
run rg sh -c '"$1" -n "alpha|gamma" tree | sort' _ "$(p rg)"
run git sh -c 'export HOME=$PWD GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_COUNT=2 GIT_CONFIG_KEY_0=gc.auto GIT_CONFIG_VALUE_0=0 GIT_CONFIG_KEY_1=maintenance.auto GIT_CONFIG_VALUE_1=false GIT_AUTHOR_DATE="2020-01-01T00:00:00Z" GIT_COMMITTER_DATE="2020-01-01T00:00:00Z"; mkdir empty-tpl repo && cd repo && "$1" init -q -b main --template=../empty-tpl && printf "one\n" > a.txt && "$1" add a.txt && "$1" -c user.name=T -c user.email=t@x commit -q -m first && printf "two\n" >> a.txt && "$1" diff && "$1" log --oneline' _ "$(p git)"
run python3 sh -c 'PYTHONPATH="$2:$3" PYTHONHOME="$4" "$1" pycase.py' _ "$(p python3)" "$PYZIP" "$PYLIB" "$PYHOME"
run node sh -c '"$1" nodecase.js' _ "$(p node)"
run zstd sh -c 'printf "hello zstd\n" | "$1" -3 -c | "$1" -dc' _ "$(p zstd)"
run fd sh -c '"$1" -t f . tree | sort' _ "$(p fd)"
run bat sh -c '"$1" --style=plain --color=never --paging=never f.txt' _ "$(p bat)"
run openssl sh -c '"$1" dgst -sha256 f.txt; printf "secret\n" | "$1" enc -aes-256-cbc -pbkdf2 -S 0001020304050607 -pass pass:pw | "$1" enc -d -aes-256-cbc -pbkdf2 -S 0001020304050607 -pass pass:pw' _ "$(p openssl)"
run sqlite3-hb sh -c '"$1" t.db < case.sql && "$1" t.db "SELECT k||\":\"||v FROM t ORDER BY k"' _ "$(p sqlite3-hb)"
run curl sh -c '"$1" -s "file://$PWD/f.txt"' _ "$BIN/curl"
run jq sh -c '"$1" -c -f filter.jq data.json' _ "$BIN/jq"
echo CORPUS-END
