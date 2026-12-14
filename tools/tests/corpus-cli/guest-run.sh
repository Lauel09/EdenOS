#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BIN=${CORPUS_BIN:-$HERE/bin}
W=${CORPUS_WORK:-/tmp/corpus-work}
B64=${CORPUS_B64:-/usr/local/libexec/C48/base64}
[ -x "$B64" ] || B64=/usr/bin/base64
echo CORPUS-B64-BEGIN
CORPUS_BIN=$BIN CORPUS_WORK=$W sh "$HERE/run.sh" 2>&1 | "$B64" | fold -w 76
echo CORPUS-B64-END
