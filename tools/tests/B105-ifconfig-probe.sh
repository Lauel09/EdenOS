#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B105 probe - ifconfig link-level report detail parity (-m/-v, ether, media).
#   host golden: IFCONFIG=/sbin/ifconfig sh B105-ifconfig-probe.sh gen
#   gate:        B105-ifconfig-probe.sh   (IFCONFIG defaults to /usr/sbin/ifconfig)
# Output is a list of ## check lines only, so the same script runs on the
# macOS host and in the guest; hardware-specific values are never pinned.
set -u
LC_ALL=C
export LC_ALL
I=${IFCONFIG:-/usr/sbin/ifconfig}
mode=${1:-check}
tab=$(printf '\t')
T=${TMPDIR:-/tmp}/B105-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

block() {
	awk -v n="$1" -v tab="$tab" '$0 ~ "^" n ": " { p = 1 }
	    p && substr($0, 1, 1) != tab && $0 !~ "^" n ": " { p = 0 } p'
}

check() {
	label=$1
	shift
	if "$@" >"$T/c" 2>&1; then
		echo "## check $label: yes"
	else
		echo "## check $label: no"
	fi
}

no_match() { ! grep -qE "$2" "$1"; }
yes_match() { grep -qE "$2" "$1"; }

# Lines added by b that are missing from a, ignoring a header " index N".
added_lines() {
	sed 's/ index [0-9]*$//' "$1" >"$T/m1"
	sed 's/ index [0-9]*$//' "$2" >"$T/m2"
	diff "$T/m1" "$T/m2" | sed -n 's/^> //p'
}

removed_lines() {
	sed 's/ index [0-9]*$//' "$1" >"$T/m1"
	sed 's/ index [0-9]*$//' "$2" >"$T/m2"
	diff "$T/m1" "$T/m2" | sed -n 's/^< //p'
}

bit_lines_wellformed() {
	grep -E '^[[:space:]]+[a-z0-9_]+=[0-9a-f]+<' "$1" | while read -r line; do
		list=${line#*<}
		list=${list%>}
		case $list in
		'') continue ;;
		esac
		echo "$list" | grep -qE '^[A-Z0-9_]+(,[A-Z0-9_]+)*$' || {
			echo "bad: $line"
			continue
		}
	done
	! grep -E '^[[:space:]]+[a-z0-9_]+=[0-9a-f]+<' "$1" |
	    grep -qE '<,|,,|,>|<[^>]*[a-z]'
}

tail_lines_wellformed() {
	awk -v tab="$tab" '
	    /^\tgeneration id: / { if ($0 !~ /^\tgeneration id: [0-9]+$/) bad = 1 }
	    /^\tlink quality: / { if ($0 !~ /^\tlink quality: -?[0-9]+ \((off|unknown|bad|poor|good|\?)\)$/) bad = 1 }
	    /^\tstate/ { if ($0 !~ /^\tstate( rrc: [0-9]+ \((connected|idle|\?)\))?( availability: ([0-9]+ \((true|false|\?)\)|\(not valid\)))?$/) bad = 1 }
	    /^\ttimestamp: / { if ($0 !~ /^\ttimestamp: (enabled|disabled)$/) bad = 1 }
	    /^\tqosmarking enabled: / { if ($0 !~ /^\tqosmarking enabled: (yes|no) mode: (none|fastlane|RFC4594|unknown \([0-9]+\))$/) bad = 1 }
	    /^\tlow power mode: / { if ($0 !~ /^\tlow power mode: (enabled|disabled)$/) bad = 1 }
	    /^\tmulti layer packet logging \(mpklog\): / { if ($0 !~ /mpklog\): (enabled|disabled)$/) bad = 1 }
	    /^\troutermode[46]: / { if ($0 !~ /^\troutermode[46]: (enabled|disabled)$/) bad = 1 }
	    END { exit bad }
	' "$1"
}

media_block_wellformed() {
	# Per interface block: media line first, then optional status, then the
	# supported media list with at least one well-formed entry.
	awk -v tab="$tab" '
	    substr($0, 1, 1) != tab { seen_media = seen_status = seen_sup = nsup = 0; next }
	    /^\tmedia: / { if (seen_media) bad = 1; seen_media = 1 }
	    /^\tstatus: / { if (!seen_media || seen_status) bad = 1; seen_status = 1;
	        if ($0 !~ /^\tstatus: (active|inactive)$/) bad = 1 }
	    /^\tsupported media:$/ { if (!seen_media || seen_sup) bad = 1; seen_sup = 1 }
	    seen_sup && /^\t\t/ {
	        if ($0 !~ /^\t\t(media [^ ]+( mediaopt [a-z0-9-]+)*|<unknown (type|subtype)>)$/) bad = 1
	        nsup++
	    }
	    END { exit bad }
	' "$1"
}

capture() {
	"$I" -a >"$T/a" 2>&1
	"$I" -a -v >"$T/av" 2>&1
	"$I" -a -m >"$T/am" 2>&1
	"$I" -a -m -v >"$T/amv" 2>&1
	"$I" -a inet >"$T/ai4" 2>&1
	"$I" -a inet6 >"$T/ai6" 2>&1
	"$I" -a link >"$T/alk" 2>&1
	"$I" -v lo0 >"$T/vlo" 2>&1
	"$I" -m lo0 >"$T/mlo" 2>&1
	"$I" -m -v lo0 >"$T/mvlo" 2>&1
	"$I" lo0 >"$T/lo" 2>&1
	"$I" -l >"$T/l" 2>&1
	e0=$(tr ' ' '\n' <"$T/l" | grep -v '^lo0$' | grep . | head -1)
	[ -n "${e0:-}" ] || e0=lo0
	"$I" "$e0" >"$T/e" 2>&1
	"$I" -m "$e0" >"$T/em" 2>&1
	"$I" -v "$e0" >"$T/ev" 2>&1
	"$I" -v "$e0" inet >"$T/evi" 2>&1
	"$I" -z >"$T/z" 2>&1
	"$I" bogus0 >"$T/badif" 2>&1
	"$I" lo0 bogus0 >"$T/badval" 2>&1
}

checks() {
	capture

	# -- loopback exact facts
	check lo0-up yes_match "$T/lo" 'flags=[0-9a-f]+<[^>]*UP[^>]*>'
	check lo0-loopback yes_match "$T/lo" 'flags=[0-9a-f]+<[^>]*LOOPBACK[^>]*>'
	check lo0-running yes_match "$T/lo" 'flags=[0-9a-f]+<[^>]*RUNNING[^>]*>'
	check lo0-multicast yes_match "$T/lo" 'flags=[0-9a-f]+<[^>]*MULTICAST[^>]*>'
	check lo0-inet yes_match "$T/lo" "${tab}inet 127\.0\.0\.1 netmask 0xff000000$"
	check lo0-inet6 yes_match "$T/lo" "${tab}inet6 ::1 prefixlen 128 "
	check lo0-no-ether no_match "$T/lo" "^${tab}(ether|lladdr) "
	check lo0-no-media no_match "$T/lo" "^${tab}(media|status): "
	check lo0-nd6-wellformed no_match "$T/lo" "^${tab}nd6 options=[^<]*<[^>]*[a-z]"

	# -- -m / -v gating and composition (code behaviour, no hardware values)
	check plain-no-index no_match "$T/lo" " mtu [0-9]+ index "
	check v-index yes_match "$T/vlo" " mtu [0-9]+ index [0-9]+$"
	check v-no-capabilities no_match "$T/vlo" "^${tab}capabilities="
	check m-no-hwassist no_match "$T/mlo" "^${tab}hwassist="
	check m-no-tail no_match "$T/mlo" "^${tab}(generation id|link quality|state|timestamp|qosmarking|low power|multi layer|routermode)"
	check v-differs-only-adds test -z "$(removed_lines "$T/lo" "$T/vlo")"
	check m-differs-only-adds test -z "$(removed_lines "$T/lo" "$T/mlo")"
	check m-adds-only-capabilities \
	    test -z "$(added_lines "$T/lo" "$T/mlo" | grep -vE "^${tab}capabilities=")"
	check mv-superset-v test -z "$(added_lines "$T/mvlo" "$T/vlo")"
	check mv-superset-m test -z "$(added_lines "$T/mvlo" "$T/mlo")"
	check eflags-before-xflags-before-options sh -c "
	    e=\$(grep -n '^	eflags=' '$T/vlo' | cut -d: -f1)
	    x=\$(grep -n '^	xflags=' '$T/vlo' | cut -d: -f1)
	    o=\$(grep -n '^	options=' '$T/vlo' | cut -d: -f1)
	    [ -z \"\$e\" ] || [ -z \"\$x\" ] || [ \$e -lt \$x ] || exit 1
	    { [ -z \"\$x\" ] || [ -z \"\$o\" ] || [ \$x -lt \$o ]; }"
	check state-after-linkquality sh -c "
	    l=\$(grep -n '^	link quality: ' '$T/vlo' | cut -d: -f1)
	    st=\$(grep -n '^	state' '$T/vlo' | cut -d: -f1)
	    [ -z \"\$l\" ] || [ -z \"\$st\" ] || [ \$l -lt \$st ]"

	# -- generic well-formedness over every interface
	check bit-lists-wellformed bit_lines_wellformed "$T/av"
	check tail-lines-wellformed tail_lines_wellformed "$T/av"
	check media-blocks-wellformed media_block_wellformed "$T/am"
	check media-blocks-wellformed-v media_block_wellformed "$T/av"

	# -- interface selection and family filters
	block lo0 <"$T/a" >"$T/blk"
	check a-lo0-eq-lo0 cmp -s "$T/blk" "$T/lo"
	block "$e0" <"$T/av" >"$T/blk"
	check av-e0-eq-v-e0 cmp -s "$T/blk" "$T/ev"
	check a-inet-no-inet6 no_match "$T/ai4" "^${tab}inet6 "
	check a-inet-no-nd6 no_match "$T/ai4" "^${tab}nd6 "
	check a-inet-no-ether no_match "$T/ai4" "^${tab}(ether|lladdr) "
	check a-inet-no-media no_match "$T/ai4" "^${tab}(media|status): "
	check a-inet6-no-inet no_match "$T/ai6" "^${tab}inet "
	check a-inet6-no-ether no_match "$T/ai6" "^${tab}(ether|lladdr) "
	check a-link-no-addr no_match "$T/alk" "^${tab}(inet |inet6 |nd6 )"
	check a-link-no-media no_match "$T/alk" "^${tab}(media|status): "
	check vi-no-media no_match "$T/evi" "^${tab}(media|status): "

	# -- regression: errors and listing
	check z-usage yes_match "$T/z" 'usage: ifconfig'
	check badif yes_match "$T/badif" 'interface bogus0 does not exist'
	check badval yes_match "$T/badval" 'bogus0: bad value'
	check l-nonempty test -s "$T/l"
	check l-contains-lo0 yes_match "$T/l" '(^| )lo0( |$)'
}

emit() {
	checks
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B105_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B105/B105-ifconfig-golden.txt \
	    "$(dirname "$0")/B105-ifconfig-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B105-PROBE FAIL: golden not found" >&2
	exit 1
fi

emit >"$T/out.txt"
n=$(grep -c '^## ' "$T/out.txt")
if diff -u "$G" "$T/out.txt" >"$T/diff.txt"; then
	echo "B105-GATE PASS $n/$n"
else
	echo "B105-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
