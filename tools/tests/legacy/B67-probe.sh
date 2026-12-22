#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B67 probe - CLT breadth 7: xcode-select(1) and xcrun SDK resolution.
#   host: prints deterministic macOS reference values (<2s).
#   gate: runs in the guest (as root) and compares with the host golden.
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
MODE=${1:-gate}
STAGE=/usr/local/share/B67
GOLD=$STAGE/B67-host.golden.txt
LOG=/tmp/b67
CLT=/Library/Developer/CommandLineTools
LINK=/var/db/xcode_select_link
FAKE=/tmp/b67/X.app
CHECK=0
[ "$MODE" = gate ] && CHECK=1
FAILS=0
VARIANTS=0
DIFFS=0
mkdir -p "$LOG"

say() { echo "B67-$*"; }

check() {
	_tag=$1
	_ok=$2
	if [ "$_ok" = 1 ]; then
		say "CHECK-$_tag PASS"
	else
		say "CHECK-$_tag FAIL"
		FAILS=$((FAILS + 1))
	fi
}

# xs_line <key> <command...>: rc, first output line and a checksum of the
# whole output; all three are deterministic on macOS.
xs_line() {
	_k=$1
	shift
	_o=$("$@" 2>&1)
	_r=$?
	_f=$(printf '%s\n' "$_o" | head -1)
	_c=$(printf '%s\n' "$_o" | cksum | awk '{print $1}')
	say "XS $_k rc=$_r cksum=$_c first=$_f"
}

# xc1 <key> <command...>: like xs_line without the checksum, for messages
# that embed the working directory.
xc1() {
	_k=$1
	shift
	_o=$("$@" 2>&1)
	_r=$?
	_f=$(printf '%s\n' "$_o" | head -1)
	say "XC $_k rc=$_r first=$_f"
}

common_run() {
	say "STAGE xcode-select"
	xs_line xs-print /usr/bin/xcode-select -p
	xs_line xs-print-long /usr/bin/xcode-select --print-path
	xs_line xs-print-devenv env DEVELOPER_DIR=/tmp /usr/bin/xcode-select -p
	xs_line xs-print-devenv-empty env DEVELOPER_DIR= /usr/bin/xcode-select -p
	xs_line xs-version /usr/bin/xcode-select -v
	xs_line xs-help /usr/bin/xcode-select -h
	xs_line xs-help-long /usr/bin/xcode-select --help
	xs_line xs-noargs /usr/bin/xcode-select
	xs_line xs-badarg /usr/bin/xcode-select -x
	xs_line xs-multi /usr/bin/xcode-select -v -p
	xs_line xs-switch-missing /usr/bin/xcode-select -s
	xs_line xs-switch-long-missing /usr/bin/xcode-select --switch
	xs_line xs-switch-invalid /usr/bin/xcode-select -s /nonexistent
	xs_line xs-switch-invalid-tmp /usr/bin/xcode-select -s /tmp
	xs_line xs-print-extra /usr/bin/xcode-select -p extra
	xs_line xs-install /usr/bin/xcode-select --install

	say "STAGE xcrun"
	xs_line xc-sdk-path /usr/bin/xcrun --show-sdk-path
	xs_line xc-sdk-alias /usr/bin/xcrun --sdk macosx --show-sdk-path
	xs_line xc-sdk-version /usr/bin/xcrun --show-sdk-version
	xs_line xc-sdk-version-alias /usr/bin/xcrun --sdk macosx --show-sdk-version
	xs_line xc-sdk-version-exact /usr/bin/xcrun --sdk "macosx$(/usr/bin/xcrun --show-sdk-version)" --show-sdk-path
	xc1 xc-sdk-bad /usr/bin/xcrun --sdk nosuch --show-sdk-path
	xs_line xc-sdkroot env SDKROOT=/tmp /usr/bin/xcrun --show-sdk-path
	xs_line xc-sdkroot-version env SDKROOT=/tmp /usr/bin/xcrun --show-sdk-version
	xs_line xc-toolchain /usr/bin/xcrun --show-toolchain-path
	xs_line xc-platform-path /usr/bin/xcrun --show-sdk-platform-path
	xs_line xc-platform-version /usr/bin/xcrun --show-sdk-platform-version
	xs_line xc-find-clang /usr/bin/xcrun --find clang
	xs_line xc-find-make /usr/bin/xcrun --find make
	xs_line xc-find-xcrun /usr/bin/xcrun --find xcrun
	xs_line xc-find-bad /usr/bin/xcrun --find nosuchtool
	xs_line xc-version /usr/bin/xcrun --version
	xs_line xc-help /usr/bin/xcrun -h
	xs_line xc-badopt /usr/bin/xcrun --badopt
	xs_line xc-sdk-missing-arg /usr/bin/xcrun --sdk
	xs_line xc-devenv-bad env DEVELOPER_DIR=/tmp /usr/bin/xcrun --find clang
}

host_mode() {
	common_run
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
	say "STAGE xcode-select root"
	rm -rf "$FAKE" /tmp/b67/plain
	mkdir -p "$FAKE/Contents/Developer/SDKs/Fake.sdk" /tmp/b67/plain
	printf '{"Version":"9.9.9","CanonicalName":"macosx"}\n' > "$FAKE/Contents/Developer/SDKs/Fake.sdk/SDKSettings.json"
	/usr/bin/xcode-select -s "$FAKE"
	_r=$?
	check switch-app-rc "$([ "$_r" -eq 0 ] && echo 1 || echo 0)"
	_t=$(readlink "$LINK" 2>/dev/null)
	check switch-app-target "$([ "$_t" = "$FAKE/Contents/Developer" ] && echo 1 || echo 0)"
	_p=$(/usr/bin/xcode-select -p)
	check print-app "$([ "$_p" = "$FAKE/Contents/Developer" ] && echo 1 || echo 0)"
	_s=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
	check xcrun-app-sdk "$([ "$_s" = "$FAKE/Contents/Developer/SDKs/Fake.sdk" ] && echo 1 || echo 0)"
	/usr/bin/xcode-select -s /tmp/b67/plain
	_r=$?
	check switch-invalid-root "$([ "$_r" -ne 0 ] && echo 1 || echo 0)"
	/usr/bin/xcode-select -s "$CLT/"
	_r=$?
	check switch-clt-rc "$([ "$_r" -eq 0 ] && echo 1 || echo 0)"
	_t=$(readlink "$LINK" 2>/dev/null)
	check switch-clt-target "$([ "$_t" = "$CLT" ] && echo 1 || echo 0)"
	/usr/bin/xcode-select -r
	_r=$?
	check reset-rc "$([ "$_r" -eq 0 ] && echo 1 || echo 0)"
	check reset-gone "$([ ! -e "$LINK" ] && echo 1 || echo 0)"
	_p=$(/usr/bin/xcode-select -p)
	check print-default "$([ "$_p" = "$CLT" ] && echo 1 || echo 0)"
}

diff_run() {
	[ -f "$GOLD" ] || { say DIFF-SKIP no-golden; return 1; }
	common_run > "$LOG/common-guest.txt" 2>&1
	cat "$LOG/common-guest.txt"
	while IFS= read -r _l; do
		case $_l in
		B67-DONE*) continue ;;
		B67-XS\ xs-version\ *|B67-XS\ xc-version\ *|B67-XS\ xc-sdk-version\ *|\
		B67-XS\ xc-sdk-version-alias\ *|B67-XS\ xc-sdkroot-version\ *)
			VARIANTS=$((VARIANTS + 1))
			continue
			;;
		esac
		if ! grep -qxF "$_l" "$LOG/common-guest.txt"; then
			say "DIFF-MISMATCH $_l"
			DIFFS=$((DIFFS + 1))
		fi
	done < "$GOLD"
	check diff-golden "$([ "$DIFFS" -eq 0 ] && echo 1 || echo 0)"
}

gate_mode() {
	save_link
	trap restore_link 0
	diff_run
	root_run
	if [ "$FAILS" -eq 0 ]; then
		say GATE-OK
	else
		say "GATE-FAIL checks=$FAILS"
	fi
}

case $MODE in
host) host_mode ;;
gate) gate_mode ;;
*)
	echo "usage: $0 host|gate" >&2
	exit 2
	;;
esac
say DONE
