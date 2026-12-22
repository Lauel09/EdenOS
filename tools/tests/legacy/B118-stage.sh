#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
SYSROOT=${SYSROOT:-$MAIN/../build/sysroot-B118}
COORD=$MAIN/../coord

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B118"

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B118-stage: FAIL buildlock busy >900s" >&2; exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B118 %s B118-stage\n' "$$" > "$COORD/buildlock/owner"

for p in nbr ping scutil netstat2 route; do
	cp -f "$ROOT/tools/tests/B118-$p-probe.sh" "$SYSROOT/usr/local/bin/B118-$p-probe"
	chmod 755 "$SYSROOT/usr/local/bin/B118-$p-probe"
	cp -f "$ROOT/tools/tests/B118-$p-golden.txt" "$SYSROOT/usr/local/share/B118/B118-$p-golden.txt"
done
if [ -f "$ROOT/out/B118/ping" ]; then
	mkdir -p "$SYSROOT/sbin"
	cp -f "$ROOT/out/B118/ping" "$SYSROOT/sbin/ping"
	cp -f "$ROOT/out/B118/ping" "$SYSROOT/sbin/ping6"
	chmod 755 "$SYSROOT/sbin/ping" "$SYSROOT/sbin/ping6"
fi

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

for f in usr/local/bin/B118-nbr-probe usr/local/bin/B118-ping-probe \
    usr/local/bin/B118-scutil-probe usr/local/bin/B118-netstat2-probe \
    usr/local/bin/B118-route-probe \
    usr/local/share/B118/B118-nbr-golden.txt \
    usr/local/share/B118/B118-ping-golden.txt usr/local/share/B118/B118-scutil-golden.txt \
    usr/local/share/B118/B118-netstat2-golden.txt \
    usr/local/share/B118/B118-route-golden.txt sbin/ping sbin/ping6; do
	[ -f "$SYSROOT/$f" ] || continue
	printf 'B118-stage: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
