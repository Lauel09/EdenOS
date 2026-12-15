#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# D2 probe: the Denim xcrun(1) against the macOS host /usr/bin/xcrun.
set -u
PATH=/usr/bin:/bin:/usr/sbin:/sbin
LC_ALL=C
LANG=C
export PATH LC_ALL LANG
MODE=${1:-gate}
BIN=${XCRUN:-/usr/bin/xcrun}
REF=/usr/bin/xcrun
GOLD=${D2_GOLD:-/usr/local/share/D2/D2-host.golden.txt}
LOG=/tmp/d2probe
FAILS=0
mkdir -p "$LOG"

say() { echo "D2-$*"; }

invoke() {
	_out=$1
	_err=$2
	shift 2
	if [ "${CLEAN_DB:-0}" = 1 ]; then
		rm -f "$TMPDIR"/xcrun_db
	fi
	"$@" >"$_out" 2>"$_err"
}

record() {
	_tag=$1
	_prefix=$2
	_short=$3
	shift 3
	invoke "$LOG/o" "$LOG/e" "$@"
	_r=$?
	if [ "${TWICE:-0}" = 1 ]; then
		invoke "$LOG/o2" "$LOG/e2" "$@"
		_r2=$?
		if [ "$_r" != "$_r2" ] || ! cmp -s "$LOG/o" "$LOG/o2" || ! cmp -s "$LOG/e" "$LOG/e2"; then
			say "DIFF-NONDET $_tag"
			FAILS=$((FAILS + 1))
		fi
	fi
	if [ -s "$LOG/e" ]; then
		grep -v 'Failed to open property list' "$LOG/e" >"$LOG/ef"
	else
		: >"$LOG/ef"
	fi
	_f=""
	_fe=""
	_co=4294967295
	_ce=4294967295
	read -r _f <"$LOG/o" || true
	read -r _fe <"$LOG/ef" || true
	if [ -s "$LOG/o" ]; then
		cksum <"$LOG/o" >"$LOG/co"
		read -r _co _ <"$LOG/co" || true
	fi
	if [ -s "$LOG/ef" ]; then
		cksum <"$LOG/ef" >"$LOG/ce"
		read -r _ce _ <"$LOG/ce" || true
	fi
	if [ "$_short" = 1 ]; then
		echo "$_prefix $_tag rc=$_r out=$_co out1=$_f err1=$_fe" >>"$CUR"
	else
		echo "$_prefix $_tag rc=$_r out=$_co err=$_ce out1=$_f err1=$_fe" >>"$CUR"
	fi
}

rec() { _t=$1; shift; record "$_t" XC 0 "$@"; }
rec1() { _t=$1; shift; record "$_t" XC 1 "$@"; }
recv() { _t=$1; shift; record "$_t" XV 0 "$@"; }

run_cases() {
	_x=$1
	CUR=$2
	: >"$CUR"
	rec help "$_x" -h
	rec help-long "$_x" --help
	rec noargs "$_x"
	rec badopt "$_x" --badopt
	rec sdk-missing "$_x" --sdk
	rec toolchain-missing "$_x" --toolchain
	rec sdk-eq "$_x" --sdk=macosx --show-sdk-path
	rec find-notool "$_x" -f
	rec log-notool "$_x" -l
	rec trailing-action "$_x" --show-sdk-path extra
	rec trailing-action-sdk "$_x" --sdk macosx --show-sdk-path extra
	recv version "$_x" --version
	rec sdk-path "$_x" --show-sdk-path
	rec sdk-alias "$_x" --sdk macosx --show-sdk-path
	_v=$("$_x" --show-sdk-version 2>/dev/null)
	rec sdk-version-exact "$_x" --sdk "macosx$_v" --show-sdk-path
	rec1 sdk-bad "$_x" --sdk nosuch --show-sdk-path
	rec1 sdk-bad-version "$_x" --sdk nosuch --show-sdk-version
	rec1 sdk-no-minor "$_x" --sdk macosx26 --show-sdk-path
	rec1 sdk-upper "$_x" --sdk MacOSX --show-sdk-path
	rec sdkroot-path env SDKROOT=/tmp "$_x" --show-sdk-path
	rec sdkroot-version env SDKROOT=/tmp "$_x" --show-sdk-version
	rec sdkroot-empty env SDKROOT= "$_x" --show-sdk-path
	rec sdkroot-vs-sdk env SDKROOT=/tmp "$_x" --sdk macosx --show-sdk-path
	rec sdkroot-platform env SDKROOT=/tmp "$_x" --show-sdk-platform-path
	recv sdk-version "$_x" --show-sdk-version
	recv sdk-version-alias "$_x" --sdk macosx --show-sdk-version
	rec toolchain "$_x" --show-toolchain-path
	rec toolchain-named "$_x" --toolchain default --show-toolchain-path
	rec toolchain-bad "$_x" --toolchain nosuch --show-toolchain-path
	rec platform-path "$_x" --show-sdk-platform-path
	rec platform-version "$_x" --show-sdk-platform-version
	rec find-clang "$_x" --find clang
	rec find-ar "$_x" --find ar
	rec find-xcrun "$_x" --find xcrun
	rec find-bad "$_x" --find nosuchtool
	rec find-short "$_x" -f clang
	rec log-find "$_x" -l --find echo
	rec run-echo "$_x" echo hi
	rec run-true "$_x" true
	rec run-abs "$_x" /bin/echo hi
	rec run-sh-sdkroot "$_x" sh -c 'echo $SDKROOT'
	rec log-echo "$_x" -l echo hi
	rec log-run-echo "$_x" -l -r echo hi
	rec log-bad "$_x" -l nosuchtool
	rec run-bad "$_x" nosuchtool
	rec devenv-bad-find env DEVELOPER_DIR=/tmp "$_x" --find clang
	rec devenv-bad-show env DEVELOPER_DIR=/tmp "$_x" --show-sdk-path
	rec devenv-badopt env DEVELOPER_DIR=/tmp "$_x" --badopt
	rec devenv-empty env DEVELOPER_DIR= "$_x" --show-sdk-path
	rec devenv-clt env DEVELOPER_DIR=/Library/Developer/CommandLineTools "$_x" --show-sdk-path
	rec action-last-wins "$_x" --show-sdk-version --show-sdk-path
}

diff_golden() {
	sort "$1" >"$LOG/gold.sorted"
	sort "$2" >"$LOG/got.sorted"
	if ! diff "$LOG/gold.sorted" "$LOG/got.sorted" >"$LOG/gold.diff"; then
		while IFS= read -r _l; do
			case $_l in
			---*|+++*|[0-9]*) continue ;;
			esac
			say "DIFF-MISMATCH $_l"
			FAILS=$((FAILS + 1))
		done <"$LOG/gold.diff"
	fi
}

host_mode() {
	if [ -z "${XCRUN:-}" ]; then
		echo "usage: XCRUN=<denim xcrun> D2_GOLD=<golden> $0 host" >&2
		exit 2
	fi
	[ -f "$GOLD" ] || { say "GATE-FAIL no-golden"; exit 1; }
	run_cases "$BIN" "$LOG/bin1.txt"
	grep '^XC ' "$LOG/bin1.txt" >"$LOG/bin.txt"
	diff_golden "$GOLD" "$LOG/bin.txt"
	if [ "$FAILS" -eq 0 ]; then say GATE-OK; else say "GATE-FAIL checks=$FAILS"; fi
}

golden_mode() {
	mkdir -p "$LOG/tmpref"
	TMPDIR=$LOG/tmpref
	export TMPDIR
	CLEAN_DB=1
	TWICE=1
	run_cases "$REF" "$LOG/ref1.txt"
	grep '^XC ' "$LOG/ref1.txt" >"$GOLD.new"
	if [ "$FAILS" -eq 0 ]; then
		mv "$GOLD.new" "$GOLD"
		say "GOLDEN $GOLD"
		say GATE-OK
	else
		say "GATE-FAIL checks=$FAILS"
	fi
}

gate_mode() {
	if [ ! -f "$GOLD" ]; then
		say "GATE-FAIL no-golden"
		exit 1
	fi
	run_cases "$BIN" "$LOG/gate.txt"
	grep '^XC ' "$LOG/gate.txt" >"$LOG/gate-xc.txt"
	diff_golden "$GOLD" "$LOG/gate-xc.txt"
	if [ "$FAILS" -eq 0 ]; then say GATE-OK; else say "GATE-FAIL checks=$FAILS"; fi
}

case $MODE in
host) host_mode ;;
golden) golden_mode ;;
gate) gate_mode ;;
*)
	echo "usage: $0 host|gate|golden" >&2
	exit 2
	;;
esac
say DONE
