#!/usr/bin/env python3
"""D7 parity harness generator: deterministic fixtures + per-tool check lists.

Usage: python3 D7-gen.py <fxdir> <checkdir>

Creates byte-identical fixture files in <fxdir> and one <tool>.txt check list
per tool in <checkdir>.  Each check line is "name<TAB>shell command"; the
guest/host probe runs every command with sh -c in <fxdir> and emits
    D7P:<tool>:<name>:<rc>:<output>
The same generator is run on the host only; its fixture bytes are staged into
the guest image at test time by D7-parity-gate.sh.

All fixtures and outputs are 7-bit ASCII (the QEMU console is ISTRIP).
"""
import os, sys, gzip, bz2, shutil

fxdir, checkdir = sys.argv[1], sys.argv[2]
# Idempotent: checks mutate fixtures (mkdir, ln, tee, ...), so start clean
# every run or the host reference drifts from a fresh checkout.
shutil.rmtree(fxdir, ignore_errors=True)
os.makedirs(fxdir, exist_ok=True)
os.makedirs(checkdir, exist_ok=True)

# ---- fixtures ----------------------------------------------------------
def w(name, data):
    with open(os.path.join(fxdir, name), 'wb') as f:
        f.write(data if isinstance(data, bytes) else data.encode())

w('txt',     'hello ravyn world\n')
w('empty',   '')
w('lines',   'alpha\nbeta\ngamma\nalpha\n')
w('nums',    '10\n2\n31\n4\n')
w('tabbed',  'a\tb\tc\n1\t2\t3\n')
w('crlf',    'a\r\nb\r\n')
w('spaces',  '  lead  \n')
w('one',     'a')
w('long',    'abcdefghijklmnopqrstuvwxyz0123456789\n')
w('bin',     bytes(range(256)))
os.makedirs(os.path.join(fxdir, 'sub'), exist_ok=True)
w('sub/a.txt', 'sub a\n')
w('sub/b.txt', 'sub b\n')
os.makedirs(os.path.join(fxdir, 'sub/deep'), exist_ok=True)
w('sub/deep/c.txt', 'deep c\n')
try:
    os.symlink('txt', os.path.join(fxdir, 'link'))
except FileExistsError:
    pass
# gzip/bzip2 with fixed mtime so the bytes are deterministic.
with open(os.path.join(fxdir, 'txt.gz'), 'wb') as f:
    g = gzip.GzipFile(filename='', mode='wb', fileobj=f, mtime=0)
    g.write(b'hello ravyn world\n'); g.close()
with open(os.path.join(fxdir, 'txt.bz2'), 'wb') as f:
    f.write(bz2.compress(b'hello ravyn world\n'))

# ---- checks ------------------------------------------------------------
# Each entry: tool -> list of (name, command).  Commands run via sh -c in the
# fixture directory.  Paths are relative so host and guest see the same
# arguments; the probe normalises the fixture-directory prefix in output.
C = {
'cat': [
 ('def',      'cat txt'),
 ('numbered', 'cat -n txt'),
 ('empty',    'cat empty'),
 ('missing',  'cat nosuchfile'),
 ('stdin',    'cat < txt'),
],
'chmod': [
 ('mode755',  'chmod 755 sub/a.txt; stat -f %Lp sub/a.txt; chmod 644 sub/a.txt'),
 ('mode600',  'chmod 600 sub/a.txt; stat -f %Lp sub/a.txt; chmod 644 sub/a.txt'),
 ('plusx',    'chmod +x sub/a.txt; stat -f %Lp sub/a.txt; chmod 644 sub/a.txt'),
 ('minusx',   'chmod -x sub/a.txt; stat -f %Lp sub/a.txt; chmod 644 sub/a.txt'),
 ('badmode',  'chmod 999 sub/a.txt'),
],
'date': [
 ('epoch',    "date -r 0 -u '+%Y-%m-%d %H:%M:%S'"),
 ('seconds',  "date -r 1234567890 -u '+%s'"),
 ('weekday',  "date -r 0 -u '+%a %b %d'"),
 ('yearday',  "date -r 0 -u '+%j'"),
 ('badeval',  'date -r notanumber'),
],
'echo': [
 ('plain',    'echo hello'),
 # Call the echo(1) binary, not the shell builtin: the host's /bin/sh
 # (bash in POSIX mode) prints "-n hello" for the builtin, which is a
 # shell difference, not an echo(1) difference.
 ('nonewline','/bin/echo -n hello; /bin/echo END'),
 ('empty',    'echo; echo END'),
 ('quoted',   "echo 'a b c'"),
 ('dollar',   "echo '$HOME'"),
],
'expr': [
 ('add',      'expr 1 + 2'),
 ('mul',      'expr 7 \\* 6'),
 ('div',      'expr 10 / 3'),
 ('match',    'expr abc : a'),
 ('length',   'expr length abc'),
],
'grep': [
 ('basic',    'grep hello txt'),
 ('count',    'grep -c alpha lines'),
 ('ignore',   'grep -i HELLO txt'),
 (' lineno',  'grep -n beta lines'),
 ('nomatch',  'grep nosuchpattern txt; echo rc=$?'),
],
'head': [
 ('lines2',   'head -n 2 lines'),
 ('bytes5',   'head -c 5 txt'),
 ('zero',     'head -n 0 lines'),
 ('large',    'head -n 99 lines'),
 ('missing',  'head nosuchfile'),
],
'sed': [
 ('subst',    "sed 's/ravyn/RA/' txt"),
 ('first',    "sed -n '1p' lines"),
 ('delete',   "sed '1d' lines"),
 ('last',     "sed -n '$p' lines"),
 ('multi',    "sed -e 's/a/A/' -e 's/b/B/' lines"),
],
'sort': [
 ('plain',    'sort lines'),
 ('unique',   'sort -u lines'),
 ('reverse',  'sort -r nums'),
 ('numeric',  'sort -n nums'),
 ('missing',  'sort nosuchfile'),
],
'tr': [
 ('upper',    'echo abc | tr a-z A-Z'),
 ('squeeze',  'echo aaab | tr -s a'),
 ('map',      'echo abc | tr abc xyz'),
 ('delete',   'echo abc | tr -d b'),
 ('combo',    'echo abc | tr a-z A-Z | tr -d A'),
],
'uniq': [
 ('plain',    'sort lines | uniq'),
 ('count',    'sort lines | uniq -c'),
 ('dup',      'sort lines | uniq -d'),
 ('unique',   'sort lines | uniq -u'),
 ('missing',  'uniq nosuchfile'),
],
'wc': [
 ('lines',    'wc -l lines'),
 ('bytes',    'wc -c txt'),
 ('words',    'wc -w txt'),
 ('stdin',    'wc -l < lines'),
 ('missing',  'wc nosuchfile'),
],
'cut': [
 ('field2',   "cut -d '\t' -f2 tabbed"),
 ('chars',    'cut -c1-3 txt'),
 ('default',  'cut -f2 tabbed'),
 ('comma',    "printf 'a,b,c\\n' | cut -d, -f2"),
 ('nofield',  "cut -d, -f2 txt"),
],
'awk': [
 ('field1',   "awk '{print $1}' txt"),
 ('arith',    'awk \'BEGIN{print 6*7}\''),
 ('fieldtab', "awk -F '\t' '{print $2}' tabbed"),
 ('sum',      "awk '{s+=$1}END{print s}' nums"),
 ('concat',   'awk \'BEGIN{print "a" "b"}\''),
],
'basename': [
 ('plain',    'basename /a/b/c.txt'),
 ('suffix',   'basename /a/b/c.txt .txt'),
 ('root',     'basename /'),
 ('trailing', 'basename /a/b/'),
 ('none',     'basename'),
],
'dirname': [
 ('plain',    'dirname /a/b/c'),
 ('one',      'dirname /a'),
 ('root',     'dirname /'),
 ('trailing', 'dirname /a/b/'),
 ('none',     'dirname'),
],
'expr2': [
 ('sub',      'expr 10 - 3'),
 ('mod',      'expr 10 % 3'),
 ('compare',  'expr 5 \\> 3'),
 ('index',    'expr index abc bc'),
 ('quote',    'expr "a b" : "a b"'),
],
'printf': [
 ('fmt',      "printf '%s|%d\\n' hi 42"),
 ('pad',      "printf '%05d\\n' 42"),
 ('hex',      "printf '%x\\n' 255"),
 ('two',      "printf '%s %s\\n' a b"),
 ('repeat',   "printf '%.3s\\n' abcdef"),
],
'test': [
 ('eq',       'test 1 -eq 1; echo $?'),
 ('empty',    "test -z ''; echo $?"),
 ('nonempty', 'test -n x; echo $?'),
 ('strings',  'test a = b; echo $?'),
 ('file',     'test -f txt; echo $?'),
],
'stat': [
 ('size',     'stat -f %z txt'),
 ('name',     'stat -f %N txt'),
 ('mode',     'stat -f %Lp txt'),
 ('type',     'stat -f %HT txt'),
 ('missing',  'stat nosuchfile'),
],
'find': [
 ('files',    'find sub -type f'),
 ('byname',   "find sub -name '*.txt'"),
 ('maxdepth', 'find sub -maxdepth 1'),
 ('dirs',     'find sub -type d'),
 ('none',     'find sub -name nomatch'),
],
'xargs': [
 ('plain',    "printf 'a\\nb\\n' | xargs echo"),
 ('n1',       "printf 'a b\\nc\\n' | xargs -n1 echo"),
 ('empty',    "printf '' | xargs echo"),
 ('replace',  "printf 'a\\n' | xargs -I{} echo [{}]"),
 ('noinput',  'xargs echo < empty'),
],
'date2': [
 ('iso',      "date -r 0 -u '+%Y%m%d'"),
 ('time',     "date -r 0 -u '+%H:%M:%S'"),
 ('month',    "date -r 0 -u '+%B'"),
 ('year',     "date -r 0 -u '+%Y'"),
 ('hours',    "date -r 3600 -u '+%H'"),
],
'md5': [
 ('file',     'md5 txt'),
 ('quiet',    'md5 -q txt'),
 ('string',   'md5 -s abc'),
 ('reverse',  'md5 -r txt'),
 ('missing',  'md5 nosuchfile'),
],
'shasum': [
 ('sha1',     'shasum -a 1 txt'),
 ('sha256',   'shasum -a 256 txt'),
 ('sha512',   'shasum -a 512 txt'),
 ('binary',   'shasum -b txt'),
 ('missing',  'shasum nosuchfile'),
],
'od': [
 ('hex',      'od -An -tx1 txt'),
 ('char',     'od -c txt'),
 ('uint',     'od -An -tu1 long'),
 ('missing',  'od nosuchfile'),
 ('stdin',    "printf 'abc' | od -An -tx1"),
],
'tail': [
 ('lines2',   'tail -n 2 lines'),
 ('bytes5',   'tail -c 5 txt'),
 ('zero',     'tail -n 0 lines'),
 ('large',    'tail -n 99 lines'),
 ('missing',  'tail nosuchfile'),
],
'uname': [
 ('sys',      'uname -s'),
 ('machine',  'uname -m'),
 ('version',  'uname -r'),
 ('node',     'uname -n'),
 ('badopt',   'uname -z'),
],
'wc2': [
 ('linec',    'wc -l lines nums'),
 ('all',      'wc txt'),
 ('zerobyte', 'wc -c empty'),
 ('dash',     'wc -l -'),
 ('badopt',   'wc -Z txt'),
],
'gzip': [
 ('decomp',   'gzip -cd txt.gz'),
 ('check',    'gzip -t txt.gz; echo rc=$?'),
 ('list',     'gzip -l txt.gz'),
 ('roundtrip','gzip -c txt | gzip -dc'),
 ('missing',  'gzip -cd nosuchfile.gz'),
],
'which': [
 ('sh',       'which sh'),
 ('ls',       'which ls'),
 ('none',     'which nosuchtool_xyz; echo rc=$?'),
 ('all',      'which -a sh'),
 ('noargs',   'which'),
],
'id': [
 ('userroot', 'id -u root'),
 ('grouproot','id -g root'),
 ('nouser',   'id nosuchuser_xyz'),
 ('badopt',   'id -Z'),
 ('unumber',  'id -u'),
],
'ln': [
 # Use ls -l (present in both) rather than readlink (absent from the
 # guest); sed extracts the target after " -> ".
 ('symlink',  'ln -sf txt l1; ls -l l1 | sed "s/.* -> //"'),
 ('dangling', 'ln -sf nosuchfile l2; ls -l l2 | sed "s/.* -> //"'),
 ('hard',     'ln -f txt l3; cat l3'),
 ('noargs',   'ln'),
 ('both',     'ln -sf txt l4; ln -sf txt l4; ls -l l4 | sed "s/.* -> //"'),
],
'mkdir': [
 ('simple',   'mkdir -p m1; echo rc=$?'),
 ('nested',   'mkdir -p m2/m3; echo rc=$?'),
 ('exists',   'mkdir m1'),
 ('mode',     'mkdir -m 700 m4; stat -f %Lp m4; chmod 755 m4'),
 ('noargs',   'mkdir'),
],
'rm': [
 ('force',    'rm -f nofile; echo rc=$?'),
 ('noargs',   'rm'),
 ('recursive','mkdir -p rd/x; rm -r rd; echo rc=$?'),
 ('badopt',   'rm -Z txt'),
 ('dir',      'rm sub'),
],
'env': [
 ('set',      'env -i FOO=bar printenv FOO'),
 ('unset',    'env -i printenv FOO; echo rc=$?'),
 ('two',      'env -i A=1 B=2 sh -c \'echo $A $B\''),
 ('path',     'env -i PATH=/usr/bin:/bin sh -c \'echo $PATH\''),
 ('badopt',   'env -Z'),
],
'ps': [
 ('badopt',   'ps -Z'),
 ('badfmt',   'ps -o nosuchcolumn'),
 ('nopid',    'ps -p 999999'),
 ('help',     'ps --help'),
 ('pid1',     'ps -p 1 -o comm='),
],
'kill': [
 ('sig9',     'kill -l 9'),
 ('sig15',    'kill -l 15'),
 ('sig1',     'kill -l 1'),
 ('badsig',   'kill -l 999'),
 ('noargs',   'kill -l 9 15'),
],
'sh': [
 ('echo',     'sh -c \'echo hi\''),
 ('arith',    'sh -c \'echo $((6*7))\''),
 ('exit',     'sh -c \'exit 7\''),
 ('dollar0',  'sh -c \'echo $0\''),
 ('badcmd',   'sh -c \'nosuchcmd_xyz\''),
],
'zsh': [
 ('echo',     'zsh -c \'echo hi\''),
 ('arith',    'zsh -c \'echo $((6*7))\''),
 ('exit',     'zsh -c \'exit 7\''),
 ('dollar0',  'zsh -c \'echo $0\''),
 ('badcmd',   'zsh -c \'nosuchcmd_xyz\''),
],
'gzip2': [
 ('bunzip',   'bzip2 -cd txt.bz2'),
 ('bzcat',    'bzcat txt.bz2'),
 ('bzt',      'bzip2 -t txt.bz2; echo rc=$?'),
 ('bzround',  'bzip2 -c txt | bzip2 -dc'),
 ('bzmissing','bzip2 -cd nosuchfile.bz2'),
],
'xxd': [
 ('plain',    'xxd txt'),
 ('limit',    'xxd -l 4 txt'),
 ('plainhex', 'xxd -p txt'),
 ('missing',  'xxd nosuchfile'),
 ('stdin',    "printf 'abc' | xxd -p"),
],
'comm': [
 ('common',   'printf "a\\nb\\n" > c1; printf "b\\nc\\n" > c2; comm c1 c2'),
 ('one',      'printf "a\\n" > c3; printf "b\\n" > c4; comm -23 c3 c4'),
 ('two',      'comm -13 c3 c4'),
 ('three',    'comm -12 c1 c2'),
 ('missing',  'comm nosuch1 nosuch2'),
],
'paste': [
 ('two',      'printf "a\\nb\\n" > p1; printf "c\\nd\\n" > p2; paste p1 p2'),
 ('comma',    'paste -d, p1 p2'),
 ('serial',   'paste -s p1'),
 ('dash',     "printf 'a\\nb\\n' | paste - -"),
 ('missing',  'paste nosuchfile'),
],
'rev': [
 ('file',     'rev txt'),
 ('two',      "printf 'abc\\ndef\\n' | rev"),
 ('lines',    'rev lines'),
 ('missing',  'rev nosuchfile'),
 ('one',      "printf 'a' | rev"),
],
'nl': [
 ('file',     'nl txt'),
 ('all',      'nl -ba lines'),
 ('nonempty', 'nl -bn lines'),
 ('blank',    "printf 'a\\n\\nb\\n' | nl -ba"),
 ('missing',  'nl nosuchfile'),
],
'split': [
 ('lines',    'split -l 2 lines s1_; ls s1_*'),
 ('bytes',    'split -b 5 txt s2_; wc -c s2_*'),
 ('bad',      'split -l 0 lines s3_'),
 ('missing',  'split nosuchfile'),
 ('count',    'split -l 1 lines s4_; wc -l s4_aa'),
],
'tee': [
 ('basic',    "printf 'abc\\n' | tee t1"),
 ('append',   "printf 'def\\n' | tee -a t1"),
 ('result',   'cat t1'),
 ('twice',    "printf 'x\\n' | tee t2 t3"),
 ('bad',      "printf 'x\\n' | tee no/such/dir/f"),
],
'hexdump': [
 ('plain',    'hexdump txt'),
 ('canon',    'hexdump -C txt'),
 ('limit',    'hexdump -n 4 txt'),
 ('missing',  'hexdump nosuchfile'),
 ('stdin',    "printf 'abc' | hexdump"),
],
'strings': [
 ('text',     'strings txt'),
 ('minlen',   'strings -n 10 txt'),
 ('long',     'strings long'),
 ('missing',  'strings nosuchfile'),
 ('stdin',    "printf 'abc\\0def\\n' | strings"),
],
'fold': [
 ('width',    'fold -w 5 txt'),
 ('space',    'fold -s -w 5 txt'),
 ('nums',     'fold -w 3 nums'),
 ('missing',  'fold nosuchfile'),
 ('stdin',    "printf 'abcdef' | fold -w 2"),
],
'join': [
 ('basic',    'printf "1 a\\n2 b\\n" > j1; printf "1 x\\n2 y\\n" > j2; join j1 j2'),
 ('field',    'join -1 1 -2 1 j1 j2'),
 ('missing',  'join nosuch1 nosuch2'),
 ('nosort',   'printf "2 b\\n1 a\\n" > j3; join j3 j2'),
 ('empty',    'join empty j2'),
],
'tee2': [
 ('touch',    'touch tt1; echo rc=$?'),
 ('timestamp','touch -t 202001010000 tt2; stat -f %Sm -t %Y tt2'),
 ('reference','touch -r txt tt3; stat -f %z tt3'),
 ('missing',  'touch no/such/dir/f'),
 ('noargs',   'touch'),
],
'pkill': [
 ('nomatch',  'pkill -f nosuchproc_xyz; echo rc=$?'),
 ('badopt',   'pgrep -Z'),
 ('nomatch2', 'pgrep -f nosuchproc_xyz; echo rc=$?'),
 ('selfno',   'pgrep -f $$; echo rc=$?'),
 ('badregex', 'pgrep "["; echo rc=$?'),
],
'mkfifo': [
 ('make',     'mkfifo f1; echo rc=$?'),
 ('type',     'stat -f %HT f1'),
 ('exists',   'mkfifo f1'),
 ('mode',     'mkfifo -m 600 f2; stat -f %Lp f2'),
 ('noargs',   'mkfifo'),
],
'sysctl': [
 ('ostype',   'sysctl -n kern.ostype'),
 ('badname',  'sysctl nosuch.name.xyz'),
 ('badnameN', 'sysctl -n nosuch.name.xyz'),
 ('hostname', 'sysctl -n kern.hostname'),
 ('maxproc',  'sysctl -n kern.maxproc'),
],
'whoami': [
 ('badopt',   'whoami -Z'),
 ('extra',    'whoami extra'),
 ('help',     'whoami --help'),
 ('empty',    'whoami < empty'),
 ('env',      'USER=nobody whoami'),
],
'true': [
 ('plain',    'true; echo $?'),
 ('args',     'true x y; echo $?'),
 ('or',       'sh -c \'true || echo no; echo done\''),
 ('not',      'sh -c \'! true; echo $?\''),
 ('and',      'sh -c \'true && echo yes\''),
],
'false': [
 ('plain',    'false; echo $?'),
 ('args',     'false x y; echo $?'),
 ('or',       'sh -c \'false || echo yes\''),
 ('not',      'sh -c \'! false; echo $?\''),
 ('and',      'sh -c \'false && echo yes; echo done\''),
],
'tar': [
 ('one',      'tar -cf - txt | tar -tf -'),
 ('tree',     'tar -cf - sub | tar -tf - | sort'),
 ('three',    'tar -cf - txt empty lines | tar -tf -'),
 ('empty',    'tar -tf empty; echo rc=$?'),
 ('missing',  'tar -tf nosuchfile; echo rc=$?'),
],
'pwd': [
 ('here',     'pwd'),
 ('physical', 'pwd -P'),
 ('sub',      'cd sub && pwd'),
 ('logical',  'cd link && pwd -L'),
 ('badopt',   'pwd -Z'),
],
}

# Fix a couple of check names that had a leading space.
C['grep'] = [(n.strip(), c) for n, c in C['grep']]

count = 0
for tool in sorted(C):
    p = os.path.join(checkdir, tool + '.txt')
    with open(p, 'w') as f:
        for name, cmd in C[tool]:
            f.write('%s\t%s\n' % (name, cmd))
            count += 1
print('D7-gen: %d tools, %d checks, fx=%s checks=%s' % (len(C), count, fxdir, checkdir))
