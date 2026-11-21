#!/bin/sh
# X1-scripts.sh -- item 4 gate: five real-world shell idioms must produce
# identical output under /bin/sh and zsh on both the host Mac and the guest.
# Reuses the w3-cmdparity harness with a dedicated command list so the same
# setup, marker extraction and normalization are used.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1

if sh tools/tests/w3-cmdparity.sh X1-scripts "$HERE/X1-script-cmds.txt"; then
    echo "X1-scripts: PASS (all idioms identical on host and guest, sh + zsh)"
    echo "X1-scripts: out dir out/W3-X1-scripts"
    exit 0
fi
echo "X1-scripts: FAIL -- see the table above and out/W3-X1-scripts/serial.log" >&2
exit 1
