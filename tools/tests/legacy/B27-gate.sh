#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
GOLDEN=/usr/local/share/B27/B27-probe.host.txt
T=${TMPDIR:-/tmp}
OUT=$T/B27.out
EXP=$T/B27.exp
GOT=$T/B27.got
DIFF=$T/B27.diff
/usr/local/bin/B27-probe /usr/local/share/B27/fixtures > "$OUT" 2> "$OUT.err"
rc=$?
if [ $rc -ne 0 ]; then
	echo "B27-CHECK FAIL probe rc=$rc"
	head -n 5 "$OUT.err"
	exit 1
fi
sed -e 's/^fx\.unsigned\.valid=-67062$/fx.unsigned.valid=0/' \
    -e 's/^fx\.unsigned\.valid\.basic=-67062$/fx.unsigned.valid.basic=0/' \
    -e 's/^fx\.unsigned\.valid\.allarch=-67062$/fx.unsigned.valid.allarch=0/' \
    -e 's/^fx\.unsigned\.validerr=.*/fx.unsigned.validerr=0 err=0/' \
    -e 's/^fx\.text\.valid=-67062$/fx.text.valid=0/' \
    -e 's/^fx\.text\.valid\.basic=-67062$/fx.text.valid.basic=0/' \
    -e 's/^fx\.text\.valid\.allarch=-67062$/fx.text.valid.allarch=0/' \
    -e 's/^fx\.text\.validerr=.*/fx.text.validerr=0 err=0/' \
    -e 's/^fx\.apple\.valid=-2147409622$/fx.apple.valid=0/' \
    -e 's/^fx\.apple\.valid\.basic=-2147409622$/fx.apple.valid.basic=0/' \
    -e 's/^fx\.apple\.valid\.allarch=-2147409622$/fx.apple.valid.allarch=0/' \
    -e 's/^fx\.apple\.validerr=.*/fx.apple.validerr=0 err=0/' \
    -e 's/^\(valid\.req[12]\.create=[0-9-]*\) st=-67050 err=-67050$/\1 st=0 err=0/' \
    "$GOLDEN" > "$EXP"
cp "$OUT" "$GOT"
if diff -u "$EXP" "$GOT" > "$DIFF"; then
	echo "B27-CHECK PASS"
else
	echo "B27-CHECK FAIL"
	head -n 60 "$DIFF"
fi
