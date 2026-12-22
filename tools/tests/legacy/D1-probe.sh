#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# D1 probe - the Denim xcode-select(1) against the B67 host golden.
#   host: compares the locally built Denim binary with the committed golden (<2s).
#   gate: runs in the guest as root: golden diff plus root-only -s/-r checks.
# XCODE_SELECT overrides the binary under test; D1_GOLD overrides the golden.
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
MODE=${1:-gate}
BIN=${XCODE_SELECT:-/usr/bin/xcode-select}
GOLD=${D1_GOLD:-/usr/local/share/B67/B67-host.golden.txt}
LOG=/tmp/d1
CLT=/Library/Developer/CommandLineTools
LINK=/var/db/xcode_select_link
FAKE=/tmp/d1/X.app
FAILS=0
mkdir -p "$LOG"

say() { echo "B67-$*"; }
note() { echo "D1-$*"; }

check() {
	_tag=$1
	_ok=$2
	if [ "$_ok" = 1 ]; then
		note "CHECK-$_tag PASS"
	else
		note "CHECK-$_tag FAIL"
		FAILS=$((FAILS + 1))
	fi
}

# xs_line <key> <command...>: rc, first output line and a checksum of the
# whole output, the same shape as tools/tests/B67-probe.sh.
xs_line() {
	_k=$1
	shift
	_o=$("$@" 2>&1)
	_r=$?
	_f=$(printf '%s\n' "$_o" | head -1)
	_c=$(printf '%s\n' "$_o" | cksum | awk '{print $1}')
	say "XS $_k rc=$_r cksum=$_c first=$_f"
}

xs_run() {
	xs_line xs-print "$BIN" -p
	xs_line xs-print-long "$BIN" --print-path
	xs_line xs-print-devenv env DEVELOPER_DIR=/tmp "$BIN" -p
	xs_line xs-print-devenv-empty env DEVELOPER_DIR= "$BIN" -p
	xs_line xs-version "$BIN" -v
	xs_line xs-help "$BIN" -h
	xs_line xs-help-long "$BIN" --help
	xs_line xs-noargs "$BIN"
	xs_line xs-badarg "$BIN" -x
	xs_line xs-multi "$BIN" -v -p
	xs_line xs-switch-missing "$BIN" -s
	xs_line xs-switch-long-missing "$BIN" --switch
	xs_line xs-switch-invalid "$BIN" -s /nonexistent
	xs_line xs-switch-invalid-tmp "$BIN" -s /tmp
	xs_line xs-print-extra "$BIN" -p extra
	xs_line xs-install "$BIN" --install
}

diff_run() {
	[ -f "$GOLD" ] || { note DIFF-SKIP no-golden; return 1; }
	xs_run > "$LOG/xs-guest.txt" 2>&1
	cat "$LOG/xs-guest.txt"
	while IFS= read -r _l; do
		case $_l in
		B67-XS\ xs-version\ *) continue ;;
		B67-XS\ xs-*) ;;
		*) continue ;;
		esac
		if ! grep -qxF "$_l" "$LOG/xs-guest.txt"; then
			note "DIFF-MISMATCH $_l"
			FAILS=$((FAILS + 1))
		fi
	done < "$GOLD"
	check diff-golden "$([ "$FAILS" -eq 0 ] && echo 1 || echo 0)"
}

save_link() {
	LINK_EXISTED=0
	LINK_SAVED=
	if [ -L "$LINK" ]; then
		LINK_EXISTED=1
		LINK_SAVED=$(readlink "$LINK")
	elif [ -e "$LINK" ]; then
		LINK_EXISTED=1
		LINK_SAVED=$(cat "$LINK")
	fi
}

restore_link() {
	if [ "$LINK_EXISTED" = 1 ]; then
		ln -sfn "$LINK_SAVED" "$LINK"
	else
		rm -f "$LINK"
	fi
}

root_run() {
	note "STAGE xcode-select root"
	rm -rf "$FAKE" /tmp/d1/plain
	mkdir -p "$FAKE/Contents/Developer" /tmp/d1/plain
	"$BIN" -s "$FAKE"
	_r=$?
	check switch-app-rc "$([ "$_r" -eq 0 ] && echo 1 || echo 0)"
	_t=$(readlink "$LINK" 2>/dev/null)
	check switch-app-target "$([ "$_t" = "$FAKE/Contents/Developer" ] && echo 1 || echo 0)"
	_p=$("$BIN" -p)
	check print-app "$([ "$_p" = "$FAKE/Contents/Developer" ] && echo 1 || echo 0)"
	"$BIN" -s /tmp/d1/plain
	_r=$?
	check switch-invalid-root "$([ "$_r" -ne 0 ] && echo 1 || echo 0)"
	"$BIN" -s "$CLT/"
	_r=$?
	check switch-clt-rc "$([ "$_r" -eq 0 ] && echo 1 || echo 0)"
	_t=$(readlink "$LINK" 2>/dev/null)
	check switch-clt-target "$([ "$_t" = "$CLT" ] && echo 1 || echo 0)"
	"$BIN" -r
	_r=$?
	check reset-rc "$([ "$_r" -eq 0 ] && echo 1 || echo 0)"
	check reset-gone "$([ ! -e "$LINK" ] && echo 1 || echo 0)"
	_p=$("$BIN" -p)
	check print-default "$([ "$_p" = "$CLT" ] && echo 1 || echo 0)"
}

case $MODE in
host)
	diff_run
	if [ "$FAILS" -eq 0 ]; then note GATE-OK; else note "GATE-FAIL checks=$FAILS"; exit 1; fi
	;;
gate)
	save_link
	trap restore_link 0
	diff_run
	root_run
	if [ "$FAILS" -eq 0 ]; then
		note GATE-OK
	else
		note "GATE-FAIL checks=$FAILS"
	fi
	;;
*)
	echo "usage: $0 host|gate" >&2
	exit 2
	;;
esac
note DONE
