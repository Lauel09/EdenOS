#!/bin/sh
set -eu
REPO=$(cd "$(dirname "$0")/../.." && pwd)
SRC="$REPO/tools/fleet"
F=${FLEET:-$(dirname "$REPO")/fleet}
mkdir -p "$F" "$(dirname "$REPO")/coord"
cd "$F"
mkdir -p queue running done logs progress reports test-requests test-results cooldown parked bin oc-xdg/opencode
for f in fleet.sh lane.sh lane-agy.sh wt.sh clean.sh coord-claude.sh coord.engine preamble.txt models-coord.txt coord.txt lane-footer.txt persistent.txt keep.txt models.txt models-deepseek.txt; do
    ln -sfn "$SRC/$f" "$f"
done
for f in "$SRC"/bin/*; do ln -sfn "$f" "bin/$(basename "$f")"; done
[ -f oc-xdg/opencode/cli.json ] || cp "$SRC/oc-xdg/opencode/cli.json" oc-xdg/opencode/cli.json
cp "$SRC/oc-xdg/opencode/opencode.json" oc-xdg/opencode/opencode.json
[ -f max ] || echo 6 > max
command -v opencode >/dev/null || echo "install opencode first (https://opencode.ai)"
command -v qemu-system-aarch64 >/dev/null || echo "install qemu (brew install qemu)"
echo "fleet runtime ready at $F. Start: cd $F && nohup ./fleet.sh > fleet.nohup.log 2>&1 &"
