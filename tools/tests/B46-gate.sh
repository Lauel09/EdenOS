#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
PROBE=${B46_PROBE:-/usr/local/bin/B46-probe}
GOLDEN=${B46_GOLDEN:-/usr/local/share/B46/B46-probe.host.txt}
OUT=${B46_OUT:-/tmp/B46-probe}
IFACE_ADDR=192.0.2.55

if [ ! -x "$PROBE" ] || [ ! -f "$GOLDEN" ]; then
	echo "B46-GATE FAIL probe-or-golden-missing probe=$PROBE golden=$GOLDEN"
	exit 1
fi
"$PROBE" > "$OUT.out" 2> "$OUT.err"
rc=$?
grep -v '^B46-INFO ' "$GOLDEN" > "$OUT.golden"
grep -v '^B46-INFO ' "$OUT.out" > "$OUT.parity"
diff -u "$OUT.golden" "$OUT.parity" > "$OUT.diff"
drc=$?

iface=SKIP
if [ "$(id -u 2>/dev/null)" = 0 ] && command -v ifconfig >/dev/null 2>&1; then
	IFACE=lo0
	MODE=downup
	for n in $(ifconfig -l 2>/dev/null); do
		[ "$n" = lo0 ] && continue
		if ! ifconfig "$n" 2>/dev/null | grep -q 'inet '; then
			IFACE=$n
			MODE=addr
			break
		fi
	done
	if [ "$IFACE" = lo0 ]; then
		for n in $(ifconfig -l 2>/dev/null); do
			[ "$n" = lo0 ] && continue
			IFACE=$n
			MODE=alias
			break
		done
	fi
	if ifconfig "$IFACE" >/dev/null 2>&1; then
		before=$(B46_IFACE=$IFACE "$PROBE" --iface-addrs)
		flags0=$(ifconfig "$IFACE" 2>/dev/null | head -1)
		if [ -z "$before" ] && [ "$MODE" = downup ]; then
			echo "B46-IFACE SKIP if=$IFACE mode=$MODE reason=no-interface-derived-A-record flags=[$flags0]"
		else
			iface=FAIL
			case $MODE in
			addr|alias)
				cleanup() { ifconfig "$IFACE" -alias "$IFACE_ADDR" >/dev/null 2>&1; }
				;;
			*)
				cleanup() { ifconfig "$IFACE" up >/dev/null 2>&1; }
				;;
			esac
			trap cleanup EXIT INT TERM
			"$PROBE" --route-watch 20 > "$OUT.route" 2>&1 &
			rwpid=$!
			i=0
			while [ "$i" -lt 20 ]; do
				grep -q 'route=ready' "$OUT.route" 2>/dev/null && break
				i=$((i + 1))
				sleep 1
			done
			added=0
			down=0
			up=0
			if [ "$MODE" = downup ]; then
				ifconfig "$IFACE" down >/dev/null 2>&1 && added=1
			else
				ifconfig "$IFACE" up >/dev/null 2>&1
				ifconfig "$IFACE" alias "$IFACE_ADDR" netmask 255.255.255.0 >/dev/null 2>&1 &&
				    ifconfig "$IFACE" 2>/dev/null | grep -q "$IFACE_ADDR" && added=1
			fi
			flags1=$(ifconfig "$IFACE" 2>/dev/null | head -1)
			i=0
			while [ "$added" = 1 ] && [ "$i" -lt 10 ]; do
				now=$(B46_IFACE=$IFACE "$PROBE" --iface-addrs)
				if [ "$MODE" = downup ]; then
					[ "$now" != "$before" ] && { down=1; break; }
				else
					case "$now" in *"$IFACE_ADDR"*) down=1; break;; esac
				fi
				i=$((i + 1))
				sleep 1
			done
			mid=$(B46_IFACE=$IFACE "$PROBE" --iface-addrs)
			if [ "$MODE" = downup ]; then
				ifconfig "$IFACE" up >/dev/null 2>&1
			else
				ifconfig "$IFACE" -alias "$IFACE_ADDR" >/dev/null 2>&1
			fi
			i=0
			while [ "$added" = 1 ] && [ "$i" -lt 10 ]; do
				now=$(B46_IFACE=$IFACE "$PROBE" --iface-addrs)
				if [ "$now" = "$before" ]; then up=1; break; fi
				i=$((i + 1))
				sleep 1
			done
			wait "$rwpid" 2>/dev/null
			routes=$(tr '\n' ' ' < "$OUT.route")
			if [ "$added" = 1 ] && [ "$down" = 1 ] && [ "$up" = 1 ]; then
				iface=PASS
			elif [ "$added" = 0 ]; then
				iface=SKIP
			elif [ "$down" = 0 ] && ! printf '%s' "$routes" | grep -q 'route[0-9]*=1[234]@'; then
				iface=SKIP
			fi
			echo "B46-IFACE $iface if=$IFACE mode=$MODE added=$added seen=$down gone=$up before=$before mid=$mid after=$(B46_IFACE=$IFACE "$PROBE" --iface-addrs)"
			echo "B46-IFACE-FLAGS before=[$flags0] after=[$flags1]"
			echo "B46-IFACE-ROUTE $routes"
			trap - EXIT INT TERM
			if [ "$MODE" = downup ]; then
				ifconfig "$IFACE" up >/dev/null 2>&1
			else
				ifconfig "$IFACE" -alias "$IFACE_ADDR" >/dev/null 2>&1
			fi
		fi
	fi
fi

if [ "$rc" -eq 0 ] && [ "$drc" -eq 0 ] && [ "$iface" != FAIL ]; then
	echo "B46-GATE PASS"
	exit 0
fi
echo "B46-GATE FAIL probe-rc=$rc diff-rc=$drc iface=$iface lines=$(grep -c . "$OUT.out")"
head -100 "$OUT.diff"
cat "$OUT.out"
head -20 "$OUT.err"
exit 1
