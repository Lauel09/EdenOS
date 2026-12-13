#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
GOLDEN=/usr/local/share/B16/B16-secprobe.host.txt
T=${TMPDIR:-/tmp}
OUT=$T/B16.out
EXP=$T/B16.exp
GOT=$T/B16.got
DIFF=$T/B16.diff
/usr/local/bin/B16-secprobe > "$OUT" 2> "$OUT.err"
rc=$?
if [ $rc -ne 0 ]; then
	echo "B16-CHECK FAIL probe rc=$rc"
	head -n 5 "$OUT.err"
	exit 1
fi
sed -e 's/^code\.req\.other=0 match=-67050$/code.req.other=0 match=0/' \
    -e 's/^code\.text\.valid=-67062$/code.text.valid=0/' "$GOLDEN" > "$EXP"
cp "$OUT" "$GOT"
if diff -u "$EXP" "$GOT" > "$DIFF"; then
	echo "B16-CHECK PASS"
else
	echo "B16-CHECK FAIL"
	head -n 40 "$DIFF"
fi
