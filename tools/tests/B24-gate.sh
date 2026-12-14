#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
GOLDEN=/usr/local/share/B24/B24-probe.host.txt
T=${TMPDIR:-/tmp}
OUT=$T/B24.out
EXP=$T/B24.exp
GOT=$T/B24.got
DIFF=$T/B24.diff
/usr/local/bin/B24-probe > "$OUT" 2> "$OUT.err"
rc=$?
if [ $rc -ne 0 ]; then
	echo "B24-CHECK FAIL probe rc=$rc"
	head -n 5 "$OUT.err"
	exit 1
fi
sed -e 's/^pemtrust\.ok=0$/pemtrust.ok=1/' \
    -e 's/^pemtrust\.result=0$/pemtrust.result=4/' \
    -e 's/^pemtrust\.errcode=-26276$/pemtrust.errcode=0/' \
    -e 's/^pemanchor\.result=0$/pemanchor.result=5/' \
    -e 's/^pemanchor\.errcode=-26276$/pemanchor.errcode=-25318/' \
    -e 's/^trust\.good\.count=1$/trust.good.count=2/' \
    -e 's/^trust\.good\.ok=0$/trust.good.ok=1/' \
    -e 's/^trust\.good\.result=0$/trust.good.result=4/' \
    -e 's/^trust\.good\.errcode=-26276$/trust.good.errcode=0/' \
    -e 's/^trust\.good\.legacy\.status=0 result=0$/trust.good.legacy.status=0 result=4/' \
    -e 's/^trust\.wrong\.result=0$/trust.wrong.result=5/' \
    -e 's/^trust\.wrong\.errcode=-26276$/trust.wrong.errcode=-25318/' \
    -e 's/^item\.add=-50$/item.add=0/' \
    -e 's/^item\.copy=-50 data=(none)$/item.copy=0 data=secret1/' \
    -e 's/^item\.dup=-50$/item.dup=-25299/' \
    -e 's/^item\.update=-50$/item.update=0/' \
    -e 's/^item\.copy2=-50 data=(none)$/item.copy2=0 data=secret2/' \
    -e 's/^item\.delete=-50$/item.delete=0/' \
    -e 's/^item\.delete2=-50$/item.delete2=-25300/' \
    -e 's/^item\.copy\.deleted=-50 out=0$/item.copy.deleted=-25300 out=0/' "$GOLDEN" > "$EXP"
cp "$OUT" "$GOT"
if diff -u "$EXP" "$GOT" > "$DIFF"; then
	echo "B24-CHECK PASS"
else
	echo "B24-CHECK FAIL"
	head -n 60 "$DIFF"
fi
