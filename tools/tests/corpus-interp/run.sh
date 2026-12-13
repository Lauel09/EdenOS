#!/bin/sh
export LC_ALL=C
export TERM=dumb
BIN=${INTERP_BIN:-/usr/local/share/C23/bin}
WORK=${INTERP_WORK:-/tmp/interp-work}
rm -rf "$WORK"
mkdir -p "$WORK/sub"
printf 'alpha one\nbeta two\ngamma three\n' > "$WORK/f.txt"
printf 'x y z\n' > "$WORK/sub/g.txt"
printf 'apple\nbanana\n' > "$WORK/words.txt"
cd "$WORK"
run() {
	name=$1
	shift
	echo "CASE-BEGIN $name"
	"$@" > "$WORK/.out" 2> "$WORK/.err"
	rc=$?
	sed 's/^/| /' "$WORK/.out"
	grep -v '^\[EDEN-UNIMPL\]' "$WORK/.err" | sed 's/^/|ERR| /'
	echo "CASE-END $name rc=$rc"
}
echo INTERP-BEGIN
run zsh-basic "$BIN/zsh" -c 'echo hello-zsh'
run zsh-arith "$BIN/zsh" -c 'x=0; for i in 1 2 3 4; do x=$((x+i)); done; echo sum=$x'
run zsh-string "$BIN/zsh" -c 's="a:b:c"; echo ${s//:/-}; echo ${#s}'
run zsh-job "$BIN/zsh" -c 'sleep 0.05 & wait; echo bgdone'
run zsh-exit "$BIN/zsh" -c 'echo out-zsh; exit 7'
run bash-basic "$BIN/bash" -c 'echo hello-bash; echo err-bash >&2; exit 4'
run bash-arith "$BIN/bash" -c 'x=0; for i in 1 2 3 4; do x=$((x+i)); done; echo sum=$x'
run bash-pipe "$BIN/bash" -c 'printf "b\na\n" | sort | tr "\n" " "; echo'
run bash-job "$BIN/bash" -c 'sleep 0.05 & wait $!; echo rc=$?'
run bash-trap "$BIN/bash" -c 'trap "echo trapped" EXIT; echo body'
run awk-fields sh -c 'printf "x y z\na b c\n" | "$1" "{print \$2}"' _ "$BIN/awk"
run awk-compute sh -c 'printf "1\n2\n3\n" | "$1" "BEGIN{s=0} {s+=\$1} END{print s}"' _ "$BIN/awk"
run awk-func "$BIN/awk" 'function sq(x){return x*x} BEGIN{print sq(9)}'
run awk-regex sh -c '"$1" "/^ba/ {print}" words.txt' _ "$BIN/awk"
run perl-basic "$BIN/perl" -e 'print join(",", map {$_*2} 1..3), "\n"'
run perl-sub "$BIN/perl" -e '$s="a1b2"; $s=~s/\d/X/g; print "$s\n"'
run perl-exit "$BIN/perl" -e 'print "per-out\n"; exit 3'
run perl-read "$BIN/perl" -e 'open(F,"f.txt"); while(<F>){chomp; print "L:$_\n"}'
run sqlite-mem sh -c 'printf "CREATE TABLE t(v); INSERT INTO t VALUES(42); SELECT v FROM t;\n" | "$1" :memory:' _ "$BIN/sqlite3"
run sqlite-agg sh -c 'printf "CREATE TABLE t(v); INSERT INTO t VALUES(3); INSERT INTO t VALUES(4); SELECT sum(v),count(*) FROM t;\n" | "$1" :memory:' _ "$BIN/sqlite3"
run sqlite-file sh -c '"$1" db.sqlite "CREATE TABLE t(v); INSERT INTO t VALUES(7);" && "$1" db.sqlite "SELECT v FROM t;"' _ "$BIN/sqlite3"
run bsdtar-list sh -c 'LC_ALL=C "$1" -cf a.tar f.txt sub/g.txt && LC_ALL=C "$1" -tf a.tar' _ "$BIN/bsdtar"
run bsdtar-extract sh -c 'LC_ALL=C "$1" -cf b.tar f.txt sub && mkdir x && cd x && LC_ALL=C "$1" -xf ../b.tar && cat f.txt sub/g.txt' _ "$BIN/bsdtar"
run bsdtar-gzip sh -c 'LC_ALL=C "$1" -czf c.tgz f.txt && LC_ALL=C "$1" -tzf c.tgz' _ "$BIN/bsdtar"
run vim-sub sh -c 'cp f.txt v.txt && TERM=dumb "$1" -es -c "%s/one/1/" -c "wq" v.txt </dev/null; echo rc=$?; cat v.txt' _ "$BIN/vim"
run vim-lines sh -c 'cp f.txt v2.txt && TERM=dumb "$1" -es -c "2d" -c "call append(line(\"\$\"), \"added\")" -c "wq!" v2.txt </dev/null; echo rc=$?; cat v2.txt' _ "$BIN/vim"
run vim-version sh -c 'TERM=dumb "$1" --version </dev/null | head -n 2' _ "$BIN/vim"
run bash-signal "$BIN/bash" -c 'trap "echo got-term" TERM; kill -TERM $$; echo after'
run perl-signal "$BIN/perl" -e '$SIG{TERM}=sub{print "perl-term\n"}; kill "TERM", $$; print "after\n"'
run perl-system "$BIN/perl" -e 'system("echo sys-ok"); print "rc=$?\n"'
run awk-getline "$BIN/awk" 'BEGIN{while((getline line < "f.txt")>0) print line}'
run bsdtar-stdin sh -c 'LC_ALL=C "$1" -cf a2.tar f.txt && LC_ALL=C "$1" -tf - < a2.tar' _ "$BIN/bsdtar"
run zsh-procsub "$BIN/zsh" -c 'cat <(echo inner)'
echo INTERP-END
