#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# D4 probe: what clt-install.sh stages at <root>/usr/bin/{xcrun,xcode-select}.
#   host: fake CLT payload under $TMPDIR; a Denim run (default) and a
#   --no-denim fallback run, then marker, behaviour and layout checks.
# The report is path- and build-independent: two runs print identical lines.
set -u
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
CLT_INSTALL=$REPO/tools/clt/clt-install.sh
T=$(mktemp -d "${TMPDIR:-/tmp}/d4probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
FAILS=0

say() { echo "D4-$*"; }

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

macho_arm64() { [ "$(od -An -tx1 -N4 "$1" 2>/dev/null | tr -d ' \n')" = cffaedfe ]; }
proxy_is() { cmp -s "$1" "$REPO/tools/clt/$2"; }
ok() { if "$@"; then echo 1; else echo 0; fi; }

mkfake() {
	mkdir -p "$T/tc/usr/bin" "$T/tc/usr/lib/clang/17/include" "$T/sdk/usr/include" \
	    "$T/sdk/usr/lib" "$T/hostsdk/usr/lib"
	for f in clang-17 ld64 ar ranlib nm strip dsymutil; do
		cp /bin/echo "$T/tc/usr/bin/$f"
	done
	echo '#define D4 1' >"$T/tc/usr/lib/clang/17/include/d4.h"
	cp /bin/echo "$T/tc/usr/lib/libtapi.dylib"
	echo '#define D4 1' >"$T/sdk/usr/include/d4.h"
	: >"$T/sdk/usr/lib/libSystem.tbd"
	: >"$T/hostsdk/usr/lib/crt1.o"
}

install_run() {
	_root=$1
	shift
	sh "$CLT_INSTALL" "$_root" --toolchain "$T/tc" --sdk "$T/sdk" \
	    --host-sdk "$T/hostsdk" "$@" >"$T/install.log" 2>&1
}

install_run_broken() {
	env HOME="$T/nohome" DENIM=/bin/false sh "$CLT_INSTALL" "$1" \
	    --toolchain "$T/tc" --sdk "$T/sdk" --host-sdk "$T/hostsdk" \
	    >"$T/install.log" 2>&1
}

install_fail() {
	say "NOTE $1-failed"
	sed -n '1,5p' "$T/install.log"
	check "$1" 0
}

denim_mode() {
	R=$T/root-denim
	install_run "$R" || { install_fail denim-run; return; }
	check denim-run 1
	CLT=$R/Library/Developer/CommandLineTools
	check denim-xcrun-macho "$(ok macho_arm64 "$R/usr/bin/xcrun")"
	check denim-xcode-select-macho "$(ok macho_arm64 "$R/usr/bin/xcode-select")"
	check denim-xcrun-exec "$(ok test -x "$R/usr/bin/xcrun")"
	check denim-xcrun-not-proxy "$(proxy_is "$R/usr/bin/xcrun" xcrun.sh && echo 0 || echo 1)"
	check denim-xcode-select-not-proxy "$(proxy_is "$R/usr/bin/xcode-select" xcode-select.sh && echo 0 || echo 1)"
	check denim-xcrun-libsystem "$([ -z "$(otool -L "$R/usr/bin/xcrun" | awk 'NR > 1 && $1 !~ /^\/usr\/lib\/libSystem/')" ] && echo 1 || echo 0)"
	# The Denim xcrun accepts the CLT path only when it holds usr/bin/xcrun;
	# on the host the constant path cannot be the fake root, so plant one.
	cp "$R/usr/bin/xcrun" "$CLT/usr/bin/xcrun"
	xc() { DEVELOPER_DIR=$CLT "$R/usr/bin/xcrun" "$@" 2>&1; }
	check denim-xcrun-version "$([ "$(xc --version)" = 'xcrun version 1.' ] && echo 1 || echo 0)"
	check denim-xcrun-sdk-path "$([ "$(xc --show-sdk-path)" = "$CLT/SDKs/MacOSX.sdk" ] && echo 1 || echo 0)"
	check denim-xcrun-find-clang "$([ "$(xc --find clang)" = "$CLT/usr/bin/clang" ] && echo 1 || echo 0)"
	check denim-xcrun-find-ld "$([ "$(xc --find ld)" = "$CLT/usr/bin/ld" ] && echo 1 || echo 0)"
	check denim-xcrun-run "$([ "$(xc echo hi)" = hi ] && echo 1 || echo 0)"
	check denim-xcode-select-version "$([ "$("$R/usr/bin/xcode-select" -v)" = 'xcode-select version 1.' ] && echo 1 || echo 0)"
	check denim-xcode-select-print "$([ "$(DEVELOPER_DIR=$CLT "$R/usr/bin/xcode-select" -p)" = "$CLT" ] && echo 1 || echo 0)"
	check denim-tree "$([ -f "$CLT/usr/bin/clang-17" ] && [ -L "$CLT/usr/bin/ld" ] && [ -d "$CLT/SDKs/MacOSX.sdk/usr/include" ] && [ -f "$CLT/SDKs/MacOSX.sdk/SDKSettings.json" ] && echo 1 || echo 0)"
	check denim-root-clean "$([ "$(ls "$R" | tr '\n' ' ')" = 'Library usr ' ] && echo 1 || echo 0)"
	_proxies=1
	for t in clang cc ld ar ranlib nm strip dsymutil; do
		proxy_is "$R/usr/bin/$t" tool-proxy.sh || _proxies=0
	done
	check denim-clang-proxies "$_proxies"
}

proxy_mode() {
	R=$T/root-proxy
	install_run "$R" --no-denim || { install_fail proxy-run; return; }
	check proxy-run 1
	check proxy-xcrun "$(proxy_is "$R/usr/bin/xcrun" xcrun.sh && echo 1 || echo 0)"
	check proxy-xcode-select "$(proxy_is "$R/usr/bin/xcode-select" xcode-select.sh && echo 1 || echo 0)"
	check proxy-xcrun-version "$([ "$("$R/usr/bin/xcrun" --version 2>&1)" = 'xcrun version 1.' ] && echo 1 || echo 0)"
	check proxy-xcode-select-version "$([ "$("$R/usr/bin/xcode-select" -v 2>&1)" = 'xcode-select version 1.' ] && echo 1 || echo 0)"
	_proxies=1
	for t in clang cc ld ar ranlib nm strip dsymutil; do
		proxy_is "$R/usr/bin/$t" tool-proxy.sh || _proxies=0
	done
	check proxy-clang-proxies "$_proxies"
}

broken_mode() {
	R=$T/root-broken
	install_run_broken "$R" || { install_fail broken-run; return; }
	check broken-run 1
	check broken-xcrun-proxy "$(proxy_is "$R/usr/bin/xcrun" xcrun.sh && echo 1 || echo 0)"
	check broken-xcode-select-proxy "$(proxy_is "$R/usr/bin/xcode-select" xcode-select.sh && echo 1 || echo 0)"
}

case $MODE in
host)
	[ "$(uname -m)" = arm64 ] || { say NOTE skip-non-arm64; exit 0; }
	mkfake
	denim_mode
	proxy_mode
	broken_mode
	if [ "$FAILS" -eq 0 ]; then say GATE-OK; else say "GATE-FAIL checks=$FAILS"; exit 1; fi
	;;
*)
	echo "usage: $0 host" >&2
	exit 2
	;;
esac
say DONE
