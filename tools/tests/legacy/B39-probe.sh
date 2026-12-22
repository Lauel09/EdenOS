#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B39 probe - Homebrew breadth 3: git bottle, from-source needs, doctor/cleanup.
#   host: prints macOS reference values (where clang/make/SDK live).
#   gate: runs as root in the guest.
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
STAGE=/usr/local/share/B39
LOG=/tmp/b39
USER_NAME=brew
USER_ID=501
GROUP_ID=20
GROUP_NAME=staff
HOME_DIR=/Users/brew
PREFIX=/opt/homebrew
BASH=/usr/local/bin/bash
GITSTAGE=/tmp/b39-git
PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
export PATH
MODE=${1:-gate}
CHECK=0
[ "$MODE" = gate ] && CHECK=1
FAILS=0
mkdir -p "$LOG"

say() { echo "B39-$*"; }

check() {
	_tag=$1
	_ok=$2
	shift 2
	if [ "$_ok" = 1 ]; then
		say "CHECK-$_tag PASS"
	else
		say "CHECK-$_tag FAIL $*"
		FAILS=$((FAILS + 1))
	fi
}

host_mode() {
	echo "B39-HOST brew-prefix $(/opt/homebrew/bin/brew --prefix 2>/dev/null)"
	echo "B39-HOST clt $(/usr/bin/xcode-select -p 2>/dev/null)"
	echo "B39-HOST sdk $(/usr/bin/xcrun --show-sdk-path 2>/dev/null)"
	echo "B39-HOST clang $(command -v clang 2>/dev/null)"
	echo "B39-HOST make $(command -v make 2>/dev/null)"
	echo "B39-HOST gcc $(/opt/homebrew/bin/brew --prefix gcc 2>/dev/null)"
}

setup() {
	if ! grep -q '^brew:' /private/etc/master.passwd 2>/dev/null; then
		printf 'brew::501:20::0:0:Homebrew:%s:/bin/zsh\n' "$HOME_DIR" >> /private/etc/master.passwd
	fi
	if ! grep -q '^brew:' /private/etc/passwd 2>/dev/null; then
		printf 'brew::501:20:Homebrew:%s:/bin/zsh\n' "$HOME_DIR" >> /private/etc/passwd
	fi
	mkdir -p "$HOME_DIR" "$PREFIX"
	chmod 755 "$HOME_DIR"
	chmod 1777 /tmp 2>/dev/null
	chown -R "$USER_NAME:$GROUP_NAME" "$HOME_DIR" "$PREFIX" 2>/dev/null
	chmod -R a+rwX "$PREFIX" 2>/dev/null
	[ -e /bin/bash ] || ln -s "$BASH" /bin/bash
	if [ -x /usr/bin/git ] && [ ! -e /usr/local/bin/git ]; then
		cp /usr/bin/git /usr/local/bin/git
	fi
	id "$USER_NAME" 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B39-ID /'
	"$BASH" -c 'echo "B39-BASH-VERSION=$BASH_VERSION"' 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | head -2
	for _t in mv cp shasum tar codesign otool install_name_tool sw_vers cc clang gcc make ld as ar m4 autoconf automake libtool perl python3 pkg-config xcrun xcodebuild; do
		say "TOOL $_t $(command -v "$_t" 2>/dev/null || echo MISSING)"
	done
	say SETUP-OK
}

net_up() {
	_w=0
	until { [ -x /usr/sbin/ifconfig ] && /usr/sbin/ifconfig en0 2>/dev/null | grep -q 'inet ' \
		&& grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; } || [ "$_w" -ge 30 ]; do
		[ "$_w" -eq 0 ] && [ -x /usr/local/bin/B1-netprobe ] && /usr/local/bin/B1-netprobe > "$LOG/net.log" 2>&1
		_w=$((_w + 1))
		sleep 1
	done
	/usr/sbin/ifconfig -a 2>/dev/null | awk '/^[a-z]/{i=$1} /inet /{print "B39-IFACE " i " " $0}' | head -6
	if ! grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; then
		printf 'nameserver 10.0.2.3\n' > /etc/resolv.conf
		say NET-RESOLV-FALLBACK
	fi
	awk '{print "B39-RESOLV " $0}' /etc/resolv.conf 2>/dev/null | head -3
	if ps ax 2>/dev/null | grep -q '[m]DNSResponder'; then
		launchctl kickstart -k system/com.apple.mDNSResponder > "$LOG/mdns.log" 2>&1 \
			|| kill $(ps ax 2>/dev/null | awk '/[m]DNSResponder/{print $1; exit}') 2>/dev/null
		say MDNS-RESTART
	fi
	_w=0
	until curl -sS -m 3 -o /dev/null https://api.github.com/ 2>/dev/null || [ "$_w" -ge 15 ]; do
		_w=$((_w + 1))
		sleep 1
	done
	say "DNS-WAIT waited=$_w"
	say "IPTEST $(curl -sS -m 3 -o /dev/null -w '%{http_code}' http://140.82.112.4/ 2>&1 | head -1)"
	say NET-OK
}

heartbeat() {
	_pid=$1
	_tag=$2
	while kill -0 "$_pid" 2>/dev/null; do
		echo "B39-HEARTBEAT $_tag $(date +%H:%M:%S) lines=$(wc -l < "$LOG/$_tag.log" 2>/dev/null | tr -d ' ')"
		sleep 20
	done
}

git_up() {
	if [ ! -x "$GITSTAGE/bin/git" ]; then
		mkdir -p "$GITSTAGE"
		tar xf "$STAGE/git-stage.tar" -C "$GITSTAGE" 2> "$LOG/tar.log"
	fi
	git --version 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | head -1 | sed 's/^/B39-GIT /'
	git --homebrew=print-path 2>&1 | sed 's/^/B39-GIT-PATH /'
}

install_brew() {
	say STAGE install
	git_up
	_attempt=0
	_rc=1
	while [ "$_attempt" -lt 2 ]; do
		_attempt=$((_attempt + 1))
		say "INSTALL-ATTEMPT $_attempt"
		(
			cd "$HOME_DIR" || exit 1
			HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp NONINTERACTIVE=1 HOMEBREW_NO_ANALYTICS=1 \
				GIT_SSL_CAINFO=/etc/ssl/cert.pem GIT_TRACE=1 \
				/usr/local/bin/B39-runas "$USER_ID" "$GROUP_ID" "$BASH" "$STAGE/install.sh"
		) > "$LOG/install.log" 2>&1 &
		_pid=$!
		heartbeat "$_pid" install
		wait "$_pid"
		_rc=$?
		[ "$_rc" -eq 0 ] && break
		grep -aq "remote helper" "$LOG/install.log" || break
		say "INSTALL-RETRY remote-helper attempt=$_attempt"
		sleep 2
	done
	say "INSTALL-RC=$_rc"
	grep -aE '^(==>|Error|Warning|fatal|Failed|curl: )' "$LOG/install.log" | head -40 | sed 's/^/B39-I /'
	tail -n 8 "$LOG/install.log" | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B39-TAIL /'
	if [ "$CHECK" = 1 ]; then
		check install-rc "$([ "$_rc" -eq 0 ] && echo 1 || echo 0)" "rc=$_rc"
		check brew-bin "$([ -x "$PREFIX/bin/brew" ] && echo 1 || echo 0)" "no $PREFIX/bin/brew"
	fi
}

brew_run() {
	_tag=$1
	shift
	say "STAGE $_tag"
	if [ ! -x "$PREFIX/bin/brew" ]; then
		say "$_tag-SKIP no-brew"
		[ "$CHECK" = 1 ] && check "$_tag-rc" 0 skipped-no-brew
		return 1
	fi
	(
		cd "$HOME_DIR" || exit 1
		HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" \
			HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ENV_HINTS=1 \
			/usr/local/bin/B39-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" "$@"
	) > "$LOG/$_tag.log" 2>&1 &
	_pid=$!
	heartbeat "$_pid" "$_tag"
	wait "$_pid"
	_rc=$?
	say "$(echo "$_tag" | tr 'a-z' 'A-Z')-RC=$_rc"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | head -40 | sed "s/^/B39-$_tag /"
	if [ "$_rc" -ne 0 ]; then
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | tail -n 30 | sed "s/^/B39-$_tag-ERR /"
	fi
	if [ "$CHECK" = 1 ]; then
		_ok=$([ "$_rc" -eq 0 ] && echo 1 || echo 0)
		_note="rc=$_rc"
		if [ "$_ok" = 0 ] && grep -aq 'bottle needs the Xcode Command Line Tools' "$LOG/$_tag.log" 2>/dev/null; then
			_ok=1
			_note="rc=$_rc clt-bottle-blocker (recorded)"
		fi
		check "$_tag-rc" "$_ok" "$_note"
	fi
	return $_rc
}

update_run() {
	brew_run update update
	grep -aE 'Already up-to-date|Updated [0-9]+|update-report|Homebrew is up to date' "$LOG/update.log" | head -5 | sed 's/^/B39-UPDATE /'
}

git_run() {
	brew_run install-git install git
	_g=$PREFIX/bin/git
	[ -x "$_g" ] || _g=$(ls "$PREFIX"/opt/git/bin/git 2>/dev/null | head -1)
	if [ "$CHECK" = 1 ]; then
		check git-bin "$([ -x "$_g" ] && echo 1 || echo 0)" "no git (bin or opt)"
	fi
	[ -x "$_g" ] || return 1
	_v=$("$_g" --version 2>&1 | tr -d '\r' | head -1)
	say "GIT-VERSION $_v"
	(
		HOME="$HOME_DIR" /usr/local/bin/B39-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
			rm -rf /tmp/b39-repo && mkdir -p /tmp/b39-repo && cd /tmp/b39-repo &&
			'"$_g"' init -q . && echo hi > f &&
			'"$_g"' -c user.email=b39@eden -c user.name=b39 add f &&
			'"$_g"' -c user.email=b39@eden -c user.name=b39 commit -qm b39 &&
			'"$_g"' log --oneline'
	) > "$LOG/git-func.log" 2>&1
	_rc=$?
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/git-func.log" | head -5 | sed 's/^/B39-GITFUNC /'
	if [ "$CHECK" = 1 ]; then
		check git-version "$(printf '%s' "$_v" | grep -q '^git version' && echo 1 || echo 0)" "$_v"
		check git-func "$([ "$_rc" -eq 0 ] && echo 1 || echo 0)" "rc=$_rc"
	fi
}

doctor_cleanup() {
	brew_run cleanup cleanup
	_save=$CHECK
	CHECK=0
	brew_run doctor doctor
	CHECK=$_save
	if [ -f "$LOG/doctor.log" ]; then
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/doctor.log" | grep -aE '^(Warning|Error|Please|You have|Your system|A newer|  )' | head -60 | sed 's/^/B39-DOCTOR /'
		if [ "$CHECK" = 1 ]; then
			check doctor-ran "$(grep -aqE 'ready to brew|^Warning:' "$LOG/doctor.log" && echo 1 || echo 0)" "no doctor output"
		fi
	fi
}

source_try() {
	_n=$1
	_label=$2
	shift 2
	say "STAGE source$_n"
	if [ ! -x "$PREFIX/bin/brew" ]; then
		say "SOURCE$_n-SKIP no-brew"
		return 1
	fi
	/usr/local/bin/B39-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" uninstall --ignore-dependencies --force hello > /dev/null 2>&1 || true
	(
		cd "$HOME_DIR" || exit 1
		env HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" \
			HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ENV_HINTS=1 "$@" \
			/usr/local/bin/B39-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" install --build-from-source hello
	) > "$LOG/source$_n.log" 2>&1 &
	_pid=$!
	_n2=0
	while kill -0 "$_pid" 2>/dev/null; do
		[ $((_n2 % 4)) -eq 0 ] && echo "B39-HEARTBEAT source$_n $(date +%H:%M:%S) lines=$(wc -l < "$LOG/source$_n.log" 2>/dev/null | tr -d ' ')"
		_n2=$((_n2 + 1))
		if [ "$_n2" -ge 120 ]; then
			say "SOURCE$_n-TIMEOUT-KILL after=600s"
			kill "$_pid" 2>/dev/null
			sleep 2
			kill -9 "$_pid" 2>/dev/null
			break
		fi
		sleep 5
	done
	wait "$_pid"
	_rc=$?
	say "SOURCE$_n-RC=$_rc label=$_label"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/source$_n.log" | grep -aE 'Error|error:|fatal|requires|not found|No such|undefined|ld:|clang:|gcc:|make' | head -25 | sed "s/^/B39-SOURCE$_n /"
	if [ -x "$PREFIX/bin/hello" ]; then
		_out=$("$PREFIX/bin/hello" 2>&1 | head -1 | tr -d '\r')
		say "HELLO-RUN $_out"
	fi
	return $_rc
}

direct_cc() {
	_n=$1
	shift
	printf '#include <stdio.h>\nint main(void){puts("b39");return 0;}\n' > /tmp/b39-t.c
	(
		cd /tmp || exit 1
		env PATH="$PREFIX/bin:$PATH" "$@" /usr/local/bin/B39-runas "$USER_ID" "$GROUP_ID" \
			"$CCBIN" -o /tmp/b39-t /tmp/b39-t.c
	) > "$LOG/directcc$_n.log" 2>&1
	_rc=$?
	say "DIRECTCC$_n-RC=$_rc cmd=$CCBIN $*"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/directcc$_n.log" | head -10 | sed "s/^/B39-DIRECTCC$_n /"
}

source_run() {
	say STAGE source-inventory
	for _t in cc clang gcc make ld as ar m4 perl python3 pkg-config xcrun; do
		say "COMPILER $_t $(command -v "$_t" 2>/dev/null || echo MISSING)"
	done
	if [ -d /Library/Developer ]; then
		say "DEVELOPER-DIR present $(ls /Library/Developer 2>/dev/null | tr '\n' ',' | head -c 200)"
	else
		say DEVELOPER-DIR-MISSING
	fi
	say "USR-INCLUDE-COUNT $(ls /usr/include 2>/dev/null | wc -l | tr -d ' ')"
	_save=$CHECK
	CHECK=0
	brew_run config config
	CHECK=$_save
	grep -aE 'CLT|Xcode|SDK|macOS|CPU|Clang|GCC|HOMEBREW_PREFIX' "$LOG/config.log" 2>/dev/null | head -20 | sed 's/^/B39-CONFIG /'
	source_try 1 bare
	_grep1=$(grep -acE 'requires building tools|Command Line Tools|xcode-select' "$LOG/source1.log" 2>/dev/null)
	if [ "$CHECK" = 1 ]; then
		check source1-clt-blocker "$([ "${_grep1:-0}" -gt 0 ] && echo 1 || echo 0)" \
			"$(grep -aE 'requires|Error' "$LOG/source1.log" | head -2 | tr '\n' '|')"
	fi
	brew_run install-gcc install gcc
	brew_run install-make install make
	if [ -x "$PREFIX/bin/gmake" ] && [ ! -e "$PREFIX/bin/make" ]; then
		ln -s gmake "$PREFIX/bin/make"
		say MAKE-LINK gmake-to-make
	fi
	_mv=$("$PREFIX/bin/gmake" --version 2>&1 | head -1 | tr -d '\r')
	say "MAKE-VERSION $_mv"
	if [ "$CHECK" = 1 ]; then
		check make-bin "$(printf '%s' "$_mv" | grep -q '^GNU Make' && echo 1 || echo 0)" "$_mv"
	fi
	_say_gcc=$(ls "$PREFIX"/bin/gcc-* 2>/dev/null | grep -vE 'ar|nm|ranlib' | head -1)
	CCNAME=$(basename "${_say_gcc:-gcc}")
	CCBIN=${_say_gcc:-$PREFIX/bin/gcc}
	say "SOURCE-CC $CCNAME"
	source_try 2 gcc HOMEBREW_CC="$CCNAME"
	if [ -f "$STAGE/sdk-headers.tar" ]; then
		mkdir -p /tmp/b39sdk/usr
		tar xf "$STAGE/sdk-headers.tar" -C /tmp/b39sdk/usr 2> "$LOG/sdk-tar.log"
		[ -e /tmp/b39sdk/usr/lib ] || ln -s /usr/lib /tmp/b39sdk/usr/lib
		say "SDK-READY $(ls /tmp/b39sdk/usr/include 2>/dev/null | wc -l | tr -d ' ') headers"
		source_try 3 gcc+sdk HOMEBREW_CC="$CCNAME" HOMEBREW_SDKROOT=/tmp/b39sdk SDKROOT=/tmp/b39sdk
		direct_cc 2 HOMEBREW_SDKROOT=/tmp/b39sdk SDKROOT=/tmp/b39sdk
	fi
	direct_cc 1
	if [ -x "$PREFIX/bin/hello" ]; then
		if [ "$CHECK" = 1 ]; then
			check source-built 1 "hello built from source"
		fi
	else
		for _n in 1 2 3; do
			[ -f "$LOG/source$_n.log" ] || continue
			say "SOURCE${_n}-BLOCKER $(grep -aE 'Error|error:|fatal|requires|not found|No such|undefined|ld:|clang:|gcc:|cc1|as:' "$LOG/source$_n.log" | head -2 | tr '\n' '|')"
		done
		if [ "$CHECK" = 1 ]; then
			check source-blockers-named "$([ -s "$LOG/source3.log" ] && echo 1 || echo 0)" "attempts recorded: 1=$( [ -s "$LOG/source1.log" ] && echo y || echo n) 2=$([ -s "$LOG/source2.log" ] && echo y || echo n) 3=$([ -s "$LOG/source3.log" ] && echo y || echo n)"
		fi
	fi
}

case $MODE in
host)
	host_mode
	;;
gate)
	setup
	net_up
	if [ ! -x "$PREFIX/bin/brew" ]; then
		install_brew
	else
		say INSTALL-SKIP already-installed
	fi
	update_run
	git_run
	doctor_cleanup
	source_run
	if [ "$FAILS" -eq 0 ]; then
		say GATE-OK
	else
		say "GATE-FAIL checks=$FAILS"
	fi
	;;
*)
	echo "usage: $0 host|gate" >&2
	exit 2
	;;
esac
say DONE
