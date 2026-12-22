#!/bin/sh
export LC_ALL=C
export TZ=UTC
MP=${C24_MODEPROBE:-/usr/local/libexec/C24/modeprobe}
echo C24-BEGIN
echo "MODE-PRE-PRIVATETMP $($MP stat /private/tmp)"
W=/tmp/C24probe-work
rm -rf "$W"
mkdir -p "$W"
cd "$W" || exit 1
umask 022
$MP mkdir 755 d1777 && $MP chmod 1777 d1777
echo "MODE-D1-DIR1777 $($MP stat d1777)"
$MP mkdir 755 d2777 && $MP chmod 2777 d2777
echo "MODE-D2-DIR2777 $($MP stat d2777)"
$MP mkdir 755 d4755 && $MP chmod 4755 d4755
echo "MODE-D3-DIR4755 $($MP stat d4755)"
$MP touch f4755 && $MP chmod 4755 f4755
echo "MODE-F1-FILE4755 $($MP stat f4755)"
$MP touch f2755 && $MP chmod 2755 f2755
echo "MODE-F2-FILE2755 $($MP stat f2755)"
$MP touch f1755 && $MP chmod 1755 f1755
echo "MODE-F3-FILE1755 $($MP stat f1755)"
$MP touch f6755 && $MP chmod 6755 f6755
echo "MODE-F4-FILE6755 $($MP stat f6755)"
$MP mkdir 755 d0000 && $MP chmod 0000 d0000
echo "MODE-D4-DIR0000 $($MP stat d0000)"
echo "W4-EXIST-BEGIN"
/bin/wait4path /tmp
echo "W4-EXIST-RC=$?"
/bin/wait4path 2>w4usage.txt
echo "W4-USAGE-RC=$?"
echo "W4-USAGE-TEXT $(cat w4usage.txt)"
/bin/wait4path "$W/never-c24" &
_p=$!
sleep 1
if kill -0 $_p 2>/dev/null; then
  echo "W4-MISSING BLOCKED"
  kill $_p
  wait $_p 2>/dev/null
else
  wait $_p
  echo "W4-MISSING EXITED-$?"
fi
echo "DF-HDR $(df / 2>/dev/null | head -1 | tr -s ' ')"
echo "DF-HDR-H $(df -h / 2>/dev/null | head -1 | tr -s ' ')"
echo "DF-HDR-P $(df -P / 2>/dev/null | head -1 | tr -s ' ')"
echo "DF-HDR-I $(df -ih / 2>/dev/null | head -1 | tr -s ' ')"
df /nonexistent-c24probe-xyz 2>dfbad.txt
echo "DF-BADPATH-RC=$? MSG $(cat dfbad.txt)"
df -Z / 2>dfbadopt.txt
echo "DF-BADOPT-RC=$?"
cat dfbadopt.txt
echo "DF-C-TOTAL $(df -c / 2>/dev/null | tail -1 | awk '{print $1, NF}')"
awk 'BEGIN{s=""; for(i=0;i<200;i++)s=s"A"; for(j=0;j<3;j++)print s}' > longA.txt
awk 'BEGIN{s=""; for(i=0;i<200;i++)s=s"B"; for(j=0;j<3;j++)print s}' > longB.txt
printf 'alpha\nbeta\ngamma\n' > s1.txt
printf 'alpha\nBETA\ngamma\ndelta\n' > s2.txt
echo "DIFFY-LEN-W80 $(diff -y -W 80 longA.txt longB.txt 2>/dev/null | head -1 | awk '{print length($0)}')"
echo "DIFFY-LEN-W120 $(diff -y -W 120 longA.txt longB.txt 2>/dev/null | head -1 | awk '{print length($0)}')"
echo "DIFFY-LEN-DEF $(diff -y longA.txt longB.txt 2>/dev/null | head -1 | awk '{print length($0)}')"
echo "DIFFY-SHORT-BEGIN"
diff -y -W 80 s1.txt s2.txt
echo "DIFFY-SHORT-RC=$?"
echo "DIFFY-SHORT-END"
mkdir -p paxsrc
printf 'hello\n' > paxsrc/f.txt
$MP setxattr paxsrc/f.txt userXattrTest VAL
echo "PAX-SETXATTR-RC=$?"
(cd paxsrc && pax -w -f ../a.tar .)
echo "PAX-WRITE-RC=$?"
echo "PAX-LIST-BEGIN"
pax -f a.tar
echo "PAX-LIST-END"
mkdir -p paxout
(cd paxout && pax -r -f ../a.tar)
echo "PAX-EXTRACT-RC=$?"
echo "PAX-FILES $(ls paxout | tr '\n' ' ')"
echo "PAX-XATTR $($MP getxattr paxout/f.txt userXattrTest 2>/dev/null)"
echo "PAX-CONTENT $(cat paxout/f.txt 2>/dev/null)"
echo "PAXH-BEGIN"
mkdir -p paxhout
(cd paxhout && pax -r -f ${C24_HOSTTAR:-/usr/local/libexec/C24/host-pax.tar})
echo "PAXH-EXTRACT-RC=$?"
echo "PAXH-FILES $(ls paxhout | tr '\n' ' ')"
echo "PAXH-XATTR $($MP getxattr paxhout/f.txt userXattrTest 2>/dev/null)"
echo "PAXH-CONTENT $(cat paxhout/f.txt 2>/dev/null)"
echo "PAXH-END"
echo C24-END
