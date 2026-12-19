#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Guest half: run the corpus, dump it base64 for the serial log, then compare in-guest.
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
B64=${CORPUS_B64:-/usr/bin/base64}
[ -x "$B64" ] || B64="$HERE/bin/base64"
TXT=${CORPUS_TXT:-/tmp/corpus.guest.txt}
echo CORPUS-B64-BEGIN
sh "$HERE/run.sh" > "$TXT" 2>&1
rc=$?
"$B64" < "$TXT" | fold -w 76
echo CORPUS-B64-END
echo CORPUS-EXIT rc=$rc
PYBIN=$(awk -F'\t' '$1=="python3"{print $2}' "$HERE/manifest.tsv" 2>/dev/null || true)
if [ -n "$PYBIN" ] && [ -x "$PYBIN" ] && [ -f "$HERE/python/stdlib0.zip" ]; then
	PYTHONPATH="$HERE/python/stdlib0.zip:$HERE/python/lib" PYTHONHOME="$HERE/python/home" \
		"$PYBIN" "$HERE/compare.py" "$HERE/corpus.host.txt" "$TXT" 2>&1 | grep -E '^SUMMARY'
fi
