#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B87 probe - curl CLI parity against the macOS host golden.
#   host golden: CURL=/usr/bin/curl B87_SRV=<server> sh B87-probe.sh gen > B87-golden.txt
#   guest gate:  B87-probe.sh   (CURL=/usr/bin/curl, B87_SRV=/usr/local/bin/B87-httpsrv)
set -u
LC_ALL=C; export LC_ALL
C=${CURL:-/usr/bin/curl}
SRV=${B87_SRV:-/usr/local/bin/B87-httpsrv}
GOLD=${B87_GOLDEN:-/usr/local/share/B87/B87-golden.txt}
mode=${1:-check}
T=${TMPDIR:-/tmp}/B87-probe.$$
mkdir -p "$T" || exit 1
srvpid=
port=
cleanup() { if [ -n "$srvpid" ]; then kill "$srvpid" 2>/dev/null; fi; rm -rf "$T"; }
trap cleanup EXIT

EXC_PROTOCOLS="ftps gophers https imaps ldap ldaps pop3s smb smbs smtps"
EXC_FEATURES="HTTP2 HTTPS-proxy IDN IPv6 MultiSSL NTLM SPNEGO SSL libz GSS-API Kerberos"

norm() {
	sed -e "s|$T|@T@|g" \
	    -e 's/after [0-9][0-9]* ms/after @MS@ ms/' \
	    -e 's/after [0-9][0-9]* milliseconds/after @MS@ milliseconds/' \
	    -e 's/^Last-Modified: .*/Last-Modified: @DATE@/'
}

filter_fields() {
	awk -v pre="$1" -v exc="$2" '
	    BEGIN { n = split(exc, e, " "); for (i = 1; i <= n; i++) x[e[i]] = 1 }
	    index($0, pre) == 1 {
	        s = substr($0, length(pre) + 1); m = split(s, f, " ")
	        for (i = 1; i <= m; i++) if (!(f[i] in x)) keep[f[i]] = 1
	    }
	    END { for (k in keep) print k }' | sort | tr '\n' ' ' | sed 's/ $//'
}

section() { echo "## $*"; }

file_case() {
	label=$1
	shift
	section "file $label"
	"$C" "$@" >"$T/o" 2>"$T/e"
	rc=$?
	norm <"$T/o"
	norm <"$T/e"
	section "file $label rc=$rc"
}

srv_start() {
	d=$1
	mkdir -p "$d"
	"$SRV" "$d" >/dev/null 2>&1 &
	srvpid=$!
	i=0
	while [ ! -f "$d/ready" ]; do
		i=$((i + 1))
		if [ "$i" -gt 300 ]; then
			echo "server did not start" >&2
			exit 1
		fi
		sleep 0.1
	done
	port=$(cat "$d/port")
}

srv_stop() {
	kill "$srvpid" 2>/dev/null
	wait "$srvpid" 2>/dev/null
	srvpid=
}

http_case() {
	label=$1
	path=$2
	shift 2
	d=$T/srv.$label
	srv_start "$d"
	w=$T/w.$label
	mkdir -p "$w"
	section "http $label"
	(cd "$w" && "$C" -s "$@" "http://127.0.0.1:$port$path" >"$T/o" 2>"$T/e")
	rc=$?
	srv_stop
	sed -e "s/:$port/:@PORT@/g" -e "s|$T|@T@|g" "$T/o"
	sed -e "s/:$port/:@PORT@/g" -e "s|$T|@T@|g" "$T/e"
	section "http $label rc=$rc"
	section "http $label requests"
	sed -e "s/:$port/:@PORT@/g" "$d/requests.log" 2>/dev/null
	for b in "$d"/body.*; do
		[ -f "$b" ] || continue
		section "http $label $(basename "$b")"
		cat "$b"
		section "http $label $(basename "$b") end"
	done
	section "http $label files"
	(cd "$w" && ls | sort)
	for f in "$w"/*; do
		[ -f "$f" ] || continue
		section "http $label saved $(basename "$f")"
		cat "$f"
		section "http $label saved $(basename "$f") end"
	done
}

printf 'hello file\n' >"$T/src.txt"
printf 'data body\n' >"$T/body.bin"
mkdir -p "$T/dl" "$T/o1"

section version
"$C" --version >"$T/v" 2>&1
vrc=$?
sed -n '1p' "$T/v" | sed -e 's/([^)]*)/(@PLATFORM@)/' -e 's/\(libcurl\/[0-9.]*\).*/\1/'
sed -n '2p' "$T/v"
section protocols
filter_fields "Protocols: " "$EXC_PROTOCOLS" <"$T/v"
section features
filter_fields "Features: " "$EXC_FEATURES" <"$T/v"
section "version rc=$vrc"

section help-short
"$C" -h >"$T/h" 2>&1
hrc=$?
cat "$T/h"
section "help-short rc=$hrc"

section help-all
"$C" --help all >"$T/ha" 2>&1
harc=$?
optraw=$(awk '/^ +(-[a-zA-Z], )?--[a-z0-9-]+/ { for (i = 1; i <= NF; i++) if ($i ~ /^--[a-z0-9-]+$/) { print $i; break } }' "$T/ha")
opt=$(printf '%s\n' "$optraw" | sort -u)
n=$(printf '%s\n' "$opt" | grep -c .)
if printf '%s\n' "$optraw" | sort -c 2>/dev/null; then sorted=yes; else sorted=no; fi
badfmt=$(grep -vE '^( |$)|^Usage:|^This is not the full help|^Use "--help|^For all options' "$T/ha" | grep -vcE '^ +(-[a-zA-Z], )?--[a-z0-9-]+( <[^>]+>)?( +.*)?$')
echo "options-many: $([ "$n" -ge 100 ] && echo yes || echo no)"
echo "sorted: $sorted"
echo "bad-format-lines: $badfmt"
for o in --data --data-binary --fail --help --max-time --output --remote-name --show-error --silent --upload-file --version; do
	if printf '%s\n' "$opt" | grep -qx -- "$o"; then echo "has $o: yes"; else echo "has $o: no"; fi
done
section "help-all rc=$harc"

file_case get -s "file://$T/src.txt"
file_case get-silent-out -s -o "$T/o1/out1.txt" "file://$T/src.txt"
section "file get-silent-out content"
cat "$T/o1/out1.txt" 2>/dev/null
section "file get-silent-out content end"
file_case missing -s "file://$T/missing.txt"
file_case missing-sS -sS "file://$T/missing.txt"
file_case missing-f -f -s "file://$T/missing.txt"
file_case head -sI "file://$T/src.txt"
file_case put -s -T "$T/src.txt" "file://$T/dst.txt"
section "file put content"
cat "$T/dst.txt" 2>/dev/null
section "file put content end"
file_case dir -s "file://$T"
file_case root -s "file:///"
section "file remote-name"
(cd "$T/dl" && "$C" -s -O "file://$T/src.txt")
drc=$?
section "file remote-name rc=$drc"
(cd "$T/dl" && ls | sort)
section "file remote-name content"
cat "$T/dl/src.txt" 2>/dev/null
section "file remote-name content end"

section "error unknown-option"
"$C" --bogus >"$T/o" 2>"$T/e"
rc=$?
cat "$T/o"; cat "$T/e"
section "error unknown-option rc=$rc"
section "error malformed-url"
"$C" 'http://' >"$T/o" 2>"$T/e"
rc=$?
cat "$T/o"; cat "$T/e"
section "error malformed-url rc=$rc"
section "error refused"
"$C" --max-time 5 http://127.0.0.1:1/ >"$T/o" 2>"$T/e"
rc=$?
norm <"$T/o"; norm <"$T/e"
section "error refused rc=$rc"
section "error refused-silent"
"$C" -s http://127.0.0.1:1/ >"$T/o" 2>"$T/e"
rc=$?
norm <"$T/o"; norm <"$T/e"
section "error refused-silent rc=$rc"

http_case get /ok
http_case data /echo -d key=value
http_case data-binary /echo --data-binary @$T/body.bin
http_case data-file /echo -d @$T/body.bin
http_case head /ok -I
http_case missing /missing
http_case missing-fail /missing -f
http_case missing-fail-sS /missing -sS -f
http_case output /ok -o saved.txt
http_case remote-name /ok -O
http_case delete /ok -X DELETE
http_case max-time /slow --max-time 1

if [ "$mode" = gen ]; then
	exit 0
fi
if [ ! -f "$GOLD" ]; then
	echo "B87-GATE FAIL no golden at $GOLD"
	exit 1
fi
"$0" gen >"$T/now" 2>&1
if diff -u "$GOLD" "$T/now" >"$T/diff"; then
	echo "B87-GATE PASS $(grep -c . "$GOLD") lines"
	exit 0
fi
echo "B87-GATE FAIL golden diff"
sed -n '1,200p' "$T/diff"
exit 1
