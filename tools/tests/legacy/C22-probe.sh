#!/bin/sh
export LC_ALL=C
export TZ=UTC
echo C22-BEGIN
for f in stdin stdout stderr fd; do
  if [ -L "/dev/$f" ]; then
    echo "DEV $f LINK $(readlink "/dev/$f")"
  elif [ -e "/dev/$f" ]; then
    echo "DEV $f NODE"
  else
    echo "DEV $f MISSING"
  fi
done
echo DEVSTDOUT-HELLO > /dev/stdout
printf 'VA-STDIN\n' | cat /dev/stdin
if [ -x /bin/zsh ]; then
  /bin/zsh -c 'printf "PROC %s\n" "$(cat <(printf procsub))"'
else
  echo PROC NOZSH
fi
if [ -L /tmp ]; then
  echo "TMP LINK $(readlink /tmp)"
else
  echo "TMP NOTLINK"
fi
ls -ld /private/tmp | cut -c1-10
W=/tmp/C22probe-work
rm -rf "$W"
mkdir -p "$W"
cd "$W" || exit 1
printf 'alpha\nbeta\ngamma\n' > a.txt
printf 'alpha\nBETA\ngamma\ndelta\n' > b.txt
touch -t 202001010000 a.txt b.txt
if [ -x /bin/cp ]; then
  /bin/cp a.txt c.txt && cat c.txt && cmp a.txt c.txt && echo CP-SAME
else
  echo CP-MISSING
fi
echo DIFF-NORMAL-BEGIN
/usr/bin/diff a.txt b.txt
echo "DIFF-NORMAL-RC=$?"
echo DIFF-UNIFIED-BEGIN
/usr/bin/diff -u a.txt b.txt
echo "DIFF-UNIFIED-RC=$?"
echo DIFF-CONTEXT-BEGIN
/usr/bin/diff -c a.txt b.txt
echo "DIFF-CONTEXT-RC=$?"
/usr/bin/diff a.txt a.txt
echo "DIFF-SAME-RC=$?"
MD5HOST=${C22_MD5HOST:-/usr/local/libexec/C22/md5-host}
if [ -x "$MD5HOST" ]; then
  echo "MD5HOST $(printf 'abc' | "$MD5HOST" -q /dev/stdin 2>&1)"
  printf 'abc' > md5in.txt
  "$MD5HOST" md5in.txt
  "$MD5HOST" -q md5in.txt
  "$MD5HOST" -s hello
else
  echo MD5HOST-ABSENT
fi
if [ -x /usr/bin/md5 ]; then
  /usr/bin/md5 -q md5in.txt
fi
if [ -x /bin/dd ]; then
  /bin/dd if=a.txt of=d.txt bs=3 count=1 2>/dev/null && cat d.txt && echo
else
  echo DD-MISSING
fi
if [ -x /bin/stty ]; then
  echo STTY-PRESENT
else
  echo STTY-MISSING
fi
echo DIFF-SBS-BEGIN
/usr/bin/diff -y -W 80 a.txt b.txt
echo "DIFF-SBS-RC=$?"
mkdir -p paxsrc/sub paxout
printf 'pax-one\n' > paxsrc/sub/f.txt
printf 'pax-two\n' > paxsrc/g.txt
(cd paxsrc && /bin/pax -w -f ../a.pax sub g.txt) && (cd paxout && /bin/pax -r -f ../a.pax) && find paxout -type f | sort && cat paxout/sub/f.txt paxout/g.txt
if /bin/link a.txt linka.txt && cmp a.txt linka.txt; then
  echo LINK-SAME
fi
/bin/unlink linka.txt && echo UNLINK-OK
/bin/sync && echo SYNC-OK
/bin/link >/dev/null 2>&1
echo "LINK-USAGE-RC=$?"
STATPROBE=${C22_STATPROBE:-/usr/local/libexec/C22/statprobe}
if [ -x "$STATPROBE" ]; then
  echo "C22STATMODE $($STATPROBE /private/tmp)"
fi
echo C22-END
