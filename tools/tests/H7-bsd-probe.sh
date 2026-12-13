#!/bin/sh
export LC_ALL=C
export TZ=UTC
echo H7BEGIN
W=/private/tmp/H7probe-work
rm -rf "$W"
mkdir -p "$W/sub"
cd "$W" || exit 1
printf 'alpha\nbeta\ngamma\n' > a.txt
printf 'alpha\nBETA\ngamma\ndelta\n' > b.txt
printf 'nested\n' > sub/n.txt
touch -t 202001010000 a.txt b.txt sub/n.txt
/bin/cp a.txt c.txt && cat c.txt
cmp a.txt c.txt; echo "CP-CMP-RC=$?"
cmp a.txt b.txt; echo "CP-CMPDIFF-RC=$?"
/bin/cp -R sub subcopy && cat subcopy/n.txt && echo CP-RECURSE-OK
echo DIFF-NORMAL-BEGIN
/usr/bin/diff a.txt b.txt
echo "DIFF-NORMAL-RC=$?"
echo DIFF-UNIFIED-BEGIN
/usr/bin/diff -u a.txt b.txt
echo "DIFF-UNIFIED-RC=$?"
/usr/bin/diff a.txt a.txt
echo "DIFF-SAME-RC=$?"
MD5BIN=${H7_MD5BIN:-/usr/local/libexec/H7/md5-host}
printf 'abc' > md5in.txt
echo "MD5ABC $($MD5BIN -q md5in.txt)"
echo "MD5HELLO $($MD5BIN -s hello)"
echo "MD5FILE $($MD5BIN md5in.txt)"
echo H7END
