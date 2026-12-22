#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B51 probe - Homebrew breadth 5: installer pinning, ripgrep, CLT substitute
# for --build-from-source (hello must build), doctor triage, nice(1).
#   host: prints deterministic macOS reference values (<2s).
#   gate: runs as root in the guest.
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
STAGE=/usr/local/share/B51
LOG=/tmp/b51
USER_NAME=brew
USER_ID=501
GROUP_ID=20
GROUP_NAME=staff
HOME_DIR=/Users/brew
PREFIX=/opt/homebrew
BASH=/usr/local/bin/bash
GITSTAGE=/tmp/b51-git
CLT=/Library/Developer/CommandLineTools
SDK=$CLT/SDKs/MacOSX.sdk
FIX=/tmp/b51-fix
PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
export PATH
MODE=${1:-gate}
CHECK=0
[ "$MODE" = gate ] && CHECK=1
FAILS=0
mkdir -p "$LOG"

say() { echo "B51-$*"; }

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

fixture_setup() {
	mkdir -p "$FIX"
	printf 'alpha foo\nbeta bar\ngamma foo bar\n' > "$FIX/a.txt"
	printf 'int foo;\nint bar;\n' > "$FIX/b.c"
	printf 'foo\n' > "$FIX/c.md"
}

fixture_run() {
	_rg=$1
	cd "$FIX" || return 1
	printf 'B51-FIX n %s\n' "$("$_rg" -n foo a.txt | tr '\n' '|')"
	printf 'B51-FIX count %s\n' "$("$_rg" -c foo a.txt | tr '\n' '|')"
	printf 'B51-FIX files %s\n' "$("$_rg" -l --sort path bar a.txt b.c c.md | tr '\n' '|')"
	printf 'B51-FIX word %s\n' "$("$_rg" -w foo a.txt | tr '\n' '|')"
	printf 'B51-FIX icase %s\n' "$("$_rg" -i ALPHA a.txt | tr '\n' '|')"
	printf 'B51-FIX glob %s\n' "$("$_rg" -g '*.c' foo . | tr '\n' '|')"
	printf 'B51-FIX invert %s\n' "$("$_rg" -v foo a.txt | tr '\n' '|')"
	printf 'B51-FIX noheading %s\n' "$("$_rg" --no-heading -n foo . | sort | tr '\n' '|')"
	"$_rg" zzz a.txt > /dev/null 2>&1
	printf 'B51-FIX rc-nomatch %s\n' "$?"
	"$_rg" '(' a.txt > /dev/null 2>&1
	printf 'B51-FIX rc-badregex %s\n' "$?"
	cd / || return 1
}

nice_lines() {
	_n=$1
	_base=$(ps -o nice= -p $$ | tr -d ' ')
	_i5=$("$_n" -n 5 /bin/sh -c 'ps -o nice= -p $$' 2>/dev/null | tr -d ' ')
	_i10=$("$_n" /bin/sh -c 'ps -o nice= -p $$' 2>/dev/null | tr -d ' ')
	echo "B51-NICE inc5 $((_i5 - _base))"
	echo "B51-NICE default $((_i10 - _base))"
	"$_n" >/dev/null 2>&1
	echo "B51-NICE usage-rc $?"
	"$_n" -n abc /usr/bin/true >/dev/null 2>&1
	echo "B51-NICE badinc-rc $?"
	"$_n" /nonexistent >/dev/null 2>&1
	echo "B51-NICE notfound-rc $?"
	"$_n" -n 0 /usr/bin/true >/dev/null 2>&1
	echo "B51-NICE zero-rc $?"
}

host_mode() {
	echo "B51-HOST machine $(uname -m)"
	echo "B51-HOST os $(sw_vers -productVersion)"
	echo "B51-HOST brew-prefix $(HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ANALYTICS=1 /opt/homebrew/bin/brew --prefix 2>/dev/null)"
	echo "B51-HOST brew-version $(HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ANALYTICS=1 /opt/homebrew/bin/brew --version 2>/dev/null | head -1)"
	echo "B51-HOST rg-version $(/opt/homebrew/bin/rg --version 2>/dev/null | head -1)"
	echo "B51-HOST clt-clang $( [ -x /Library/Developer/CommandLineTools/usr/bin/clang ] && echo yes || echo no)"
	echo "B51-HOST sdk $( [ -d /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk ] && echo yes || echo no)"
	fixture_setup
	fixture_run /opt/homebrew/bin/rg
	nice_lines /usr/bin/nice
}

nice_run() {
	say "STAGE nice"
	if [ ! -x /usr/bin/nice ]; then
		say NICE-MISSING
		[ "$CHECK" = 1 ] && check nice-bin 0 "no /usr/bin/nice"
		return 1
	fi
	nice_lines /usr/bin/nice > "$LOG/nice-guest.txt" 2>&1
	cat "$LOG/nice-guest.txt"
	if [ "$CHECK" = 1 ]; then
		check nice-bin 1
	fi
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
	say "ENVS TMPDIR=${TMPDIR:-unset} HOME=${HOME:-unset}"
	ls -ld /tmp /private/tmp 2>/dev/null | sed 's/^/B51-TMPMODE /'
	/usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" /bin/sh -c \
	    'touch /tmp/b51-brew-touch && echo tmp-ok || echo tmp-fail; touch "${TMPDIR:-/tmp}/b51-brew-touch2" && echo tmenv-ok || echo tmenv-fail' \
	    2>&1 | sed 's/^/B51-BREWTMP /'
	chown -R "$USER_NAME:$GROUP_NAME" "$HOME_DIR" "$PREFIX" 2>/dev/null
	chmod -R a+rwX "$PREFIX" 2>/dev/null
	[ -e /bin/bash ] || ln -s "$BASH" /bin/bash
	if [ -x /usr/bin/git ] && [ ! -e /usr/local/bin/git ]; then
		cp /usr/bin/git /usr/local/bin/git
	fi
	id "$USER_NAME" 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B51-ID /'
	"$BASH" -c 'echo "B51-BASH-VERSION=$BASH_VERSION"' 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | head -2
	say SETUP-OK
	say "UNAME $(uname -srm)"
	say "SWVERS $(sw_vers -productVersion 2>/dev/null)"
	_major=$(uname -r | cut -d. -f1)
	case $_major in
	''|*[!0-9]*) say "KERNEL-UNPARSEABLE release=$(uname -r)" ;;
	*) [ "$_major" -gt 100 ] && say "KERNEL-INVALID darwin-major=$_major clang-default-min=$((_major - 9)).0.0 (stale version.o; K12 owns the kernel fix)" ;;
	esac
}

net_up() {
	_w=0
	until { [ -x /usr/sbin/ifconfig ] && /usr/sbin/ifconfig en0 2>/dev/null | grep -q 'inet ' \
		&& grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; } || [ "$_w" -ge 30 ]; do
		[ "$_w" -eq 0 ] && [ -x /usr/local/bin/B1-netprobe ] && /usr/local/bin/B1-netprobe > "$LOG/net.log" 2>&1
		_w=$((_w + 1))
		sleep 1
	done
	/usr/sbin/ifconfig -a 2>/dev/null | awk '/^[a-z]/{i=$1} /inet /{print "B51-IFACE " i " " $0}' | head -6
	if ! grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; then
		printf 'nameserver 10.0.2.3\n' > /etc/resolv.conf
		say NET-RESOLV-FALLBACK
	fi
	awk '{print "B51-RESOLV " $0}' /etc/resolv.conf 2>/dev/null | head -3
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
	say NET-OK
}

heartbeat() {
	_pid=$1
	_tag=$2
	while kill -0 "$_pid" 2>/dev/null; do
		echo "B51-HEARTBEAT $_tag $(date +%H:%M:%S) lines=$(wc -l < "$LOG/$_tag.log" 2>/dev/null | tr -d ' ')"
		sleep 20
	done
}

git_up() {
	if [ ! -x "$GITSTAGE/bin/git" ]; then
		mkdir -p "$GITSTAGE"
		tar xf "$STAGE/git-stage.tar" -C "$GITSTAGE" 2> "$LOG/tar.log"
	fi
	git --version 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | head -1 | sed 's/^/B51-GIT /'
	git --homebrew=print-path 2>&1 | sed 's/^/B51-GIT-PATH /'
}

brew_as_user() {
	HOME="$HOME_DIR" /usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" "$@" 2>/dev/null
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
				/usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" "$BASH" "$STAGE/install.sh"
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
	grep -aE '^(==>|Error|Warning|fatal|Failed|curl: )' "$LOG/install.log" | head -60 | sed 's/^/B51-I /'
	tail -n 8 "$LOG/install.log" | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B51-TAIL /'
	if [ "$CHECK" = 1 ]; then
		check install-rc "$([ "$_rc" -eq 0 ] && echo 1 || echo 0)" "rc=$_rc"
		check brew-bin "$([ -x "$PREFIX/bin/brew" ] && echo 1 || echo 0)" "no $PREFIX/bin/brew"
	fi
}

pin_installer() {
	say STAGE pin
	[ -x "$PREFIX/bin/brew" ] || { say PIN-SKIP no-brew; return 1; }
	_p=$(brew_as_user --prefix)
	_r=$(brew_as_user --repository)
	_v=$(brew_as_user --version | head -1)
	say "INSTALL-PREFIX $_p"
	say "INSTALL-REPOSITORY $_r"
	say "INSTALL-VERSION $_v"
	grep -aE '^==> ' "$LOG/install.log" | sed 's/^/B51-INSTALL-STEP /' | head -40
	if [ "$CHECK" = 1 ]; then
		check prefix "$([ "$_p" = /opt/homebrew ] && echo 1 || echo 0)" "prefix=$_p"
		check repository "$([ -d "$_r/Library/Homebrew" ] && echo 1 || echo 0)" "repository=$_r"
		check brew-version "$(printf '%s' "$_v" | grep -q '^Homebrew ' && echo 1 || echo 0)" "$_v"
		check installer-clone "$({ [ -d "$_r/.git" ] || [ -d "$_r/Homebrew/.git" ]; } && echo 1 || echo 0)" "no git clone under $_r"
		check installer-ruby "$([ -x "$_r/Library/Homebrew/vendor/portable-ruby/current/bin/ruby" ] && echo 1 || echo 0)" "no portable ruby under $_r"
		check installer-steps "$([ "$(grep -acE '^==> ' "$LOG/install.log")" -ge 3 ] && echo 1 || echo 0)" "steps=$(grep -acE '^==> ' "$LOG/install.log")"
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
			/usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" "$@"
	) > "$LOG/$_tag.log" 2>&1 &
	_pid=$!
	heartbeat "$_pid" "$_tag"
	wait "$_pid"
	_rc=$?
	say "$(echo "$_tag" | tr 'a-z' 'A-Z')-RC=$_rc"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | head -30 | sed "s/^/B51-$_tag /"
	if [ "$_rc" -ne 0 ]; then
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | tail -n 20 | sed "s/^/B51-$_tag-ERR /"
	fi
	if [ "$CHECK" = 1 ]; then
		_ok=$([ "$_rc" -eq 0 ] && echo 1 || echo 0)
		check "$_tag-rc" "$_ok" "rc=$_rc"
	fi
	return $_rc
}

update_run() {
	brew_run update update
	grep -aE 'Already up-to-date|Updated [0-9]+|update-report|Homebrew is up to date' "$LOG/update.log" | head -5 | sed 's/^/B51-UPDATE /'
}

rg_run() {
	brew_run install-rg install ripgrep
	RG=$PREFIX/bin/rg
	[ -x "$RG" ] || RG=$(ls "$PREFIX"/opt/ripgrep/bin/rg 2>/dev/null | head -1)
	_v=$("$RG" --version 2>&1 | head -1 | tr -d '\r')
	say "RG-VERSION $_v"
	say "RG-PATH $RG"
	if [ "$CHECK" = 1 ]; then
		check rg-bin "$([ -x "$RG" ] && echo 1 || echo 0)" "no rg"
		check rg-version "$(printf '%s' "$_v" | grep -q '^ripgrep ' && echo 1 || echo 0)" "$_v"
	fi
	[ -x "$RG" ] || return 1
	fixture_setup
	fixture_run "$RG" > "$LOG/fixture-guest.txt" 2>&1
	cat "$LOG/fixture-guest.txt"
	_rg_fail=0
	while IFS= read -r _l; do
		case $_l in
		'B51-FIX rc-nomatch 1') ;;
		'B51-FIX rc-badregex 2') ;;
		'B51-FIX '*)
			if ! grep -qxF "$_l" "$STAGE/B51-host.golden.txt" 2>/dev/null; then
				_rg_fail=1
				say "FIX-DIFF $_l"
			fi
			;;
		esac
	done < "$LOG/fixture-guest.txt"
	if [ "$CHECK" = 1 ]; then
		check rg-fix-diff "$([ "$_rg_fail" -eq 0 ] && echo 1 || echo 0)" "guest fixture lines differ from host golden"
	fi
}

doctor_warnings() {
	_tag=$1
	if [ -f "$LOG/doctor$_tag.log" ]; then
		awk '/^Warning:/{print}' "$LOG/doctor$_tag.log" | sed "s/^/B51-DOCTOR-$_tag /" | head -20
	fi
}

doctor_classify() {
	_tag=$1
	_out=$2
	_triage=0
	_unknown=0
	_warn=$(awk '/^Warning:/{print}' "$LOG/doctor$_tag.log" 2>/dev/null)
	_old_ifs=$IFS
	IFS='
'
	for _w in $_warn; do
		_triage=$((_triage + 1))
		case $_w in
		*ase*ensitiv*|*HFS*) _c=IMAGE-HFSX ;;
		*certificate*|*cert.pem*) _c=STAGED-CA ;;
		*Command\ Line\ Tools*|*CLT*|*developer\ tools*) _c=TOOLCHAIN ;;
		*nbrewed*) _c=STAGED-LIBS ;;
		*Xcode*) _c=CLT-VERSION-MESSAGE ;;
		*) _c=UNKNOWN; _unknown=$((_unknown + 1)) ;;
		esac
		echo "B51-DOCTOR-$_tag-TRIAGE $_c $_w" >> "$_out"
	done
	IFS=$_old_ifs
	if [ "$CHECK" = 1 ]; then
		check "doctor-$_tag-triage" "$([ "$_unknown" -eq 0 ] && echo 1 || echo 0)" "unknown warnings=$_unknown"
	fi
}

doctor_run() {
	_save=$CHECK
	CHECK=0
	brew_run doctor1 doctor
	CHECK=$_save
	doctor_warnings 1 || true
	doctor_classify 1 "$LOG/triage.txt"

	_save=$CHECK
	CHECK=0
	brew_run doctor2 doctor
	CHECK=$_save
	doctor_warnings 2 || true
	doctor_classify 2 "$LOG/triage.txt"
	cat "$LOG/triage.txt" 2>/dev/null

	if [ "$CHECK" = 1 ]; then
		check doctor-ran "$(grep -aqE 'ready to brew|^Warning:' "$LOG/doctor1.log" 2>/dev/null && echo 1 || echo 0)" "no doctor output"
	fi
}

source_try() {
	_tag=$1
	say "STAGE $_tag"
	(
		cd "$HOME_DIR" || exit 1
		env HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp \
			PATH="$CLT/usr/bin:$PREFIX/bin:$PREFIX/sbin:$PATH" \
			HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ENV_HINTS=1 \
			HOMEBREW_CC=clang HOMEBREW_SDKROOT="$SDK" SDKROOT="$SDK" \
			MACOSX_DEPLOYMENT_TARGET=11.0 \
			/usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" install --build-from-source --keep-tmp hello
	) > "$LOG/$_tag.log" 2>&1 &
	_pid=$!
	_n=0
	while kill -0 "$_pid" 2>/dev/null; do
		[ $((_n % 4)) -eq 0 ] && echo "B51-HEARTBEAT $_tag $(date +%H:%M:%S) lines=$(wc -l < "$LOG/$_tag.log" 2>/dev/null | tr -d ' ')"
		_n=$((_n + 1))
		if [ "$_n" -ge 120 ]; then
			say "$_tag-TIMEOUT-KILL after=600s"
			kill "$_pid" 2>/dev/null
			sleep 2
			kill -9 "$_pid" 2>/dev/null
			break
		fi
		sleep 5
	done
	wait "$_pid"
	_rc=$?
	say "$_tag-RC=$_rc"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | grep -aE 'Error|error:|fatal|requires|not found|No such|undefined|ld:|clang:|configure:|make' | head -20 | sed "s/^/B51-$_tag /"
	return $_rc
}

source_run() {
	say STAGE source
	if [ ! -f "$STAGE/clt.tar.gz" ]; then
		say SOURCE-SKIP no-clt-tar
		return 1
	fi
	tar xzf "$STAGE/clt.tar.gz" -C / 2> "$LOG/clt-tar.log" || { say CLT-TAR-FAIL; return 1; }
	say "XCRUN bin=$([ -x /usr/bin/xcrun ] && echo yes || echo no) clang=$([ -x /usr/bin/clang ] && echo yes || echo no)"
	[ -x /usr/bin/xcrun ] && /usr/bin/xcrun --find clang 2>&1 | sed 's/^/B51-XCRUN-FIND /'
	chown -R "$USER_NAME:$GROUP_NAME" "$PREFIX/opt" 2>/dev/null
	ln -sf "$CLT/usr/bin/clang" "$PREFIX/bin/clang"
	ln -sf "$CLT/usr/bin/ld" "$PREFIX/bin/ld"
	"$PREFIX/bin/clang" --version 2>&1 | head -1 | sed 's/^/B51-SRC-CLANG /'
	say "CLT-READY clang=$([ -x "$CLT/usr/bin/clang" ] && echo yes || echo no) sdk=$([ -d "$SDK" ] && echo yes || echo no)"
	"$CLT/usr/bin/clang" --version 2>&1 | head -3 | sed 's/^/B51-CLANG /'
	brew_as_user config 2>/dev/null | grep -aE '^(CLT|Xcode|macOS|CPU|Rosetta|Clang)' | head -8 | sed 's/^/B51-CONFIG /'
	printf '#include <stdio.h>\nint main(void){puts("b44");return 0;}\n' > /tmp/b44-t.c
	(
		cd /tmp || exit 1
		PATH="$CLT/usr/bin:$PATH" clang -arch "$(uname -m)" -isysroot "$SDK" -mmacosx-version-min=11.0 -o /tmp/b44-t /tmp/b44-t.c
	) > "$LOG/directcc.log" 2>&1
	_rc=$?
	say "DIRECTCC-RC=$_rc"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/directcc.log" | head -10 | sed 's/^/B51-DIRECTCC /'
	_tout=$(/tmp/b44-t 2>&1 | head -1)
	say "DIRECTCC-OUT $_tout"
	if [ "$CHECK" = 1 ]; then
		check directcc-rc "$([ "$_rc" -eq 0 ] && echo 1 || echo 0)" "rc=$_rc"
		check directcc-run "$([ "$_tout" = b44 ] && echo 1 || echo 0)" "out=$_tout"
	fi
	(
		cd /tmp || exit 1
		PATH="$CLT/usr/bin:$PATH" clang -o /tmp/b44-t2 /tmp/b44-t.c
	) > "$LOG/directcc2.log" 2>&1
	say "DIRECTCC2-RC=$?"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/directcc2.log" | head -5 | sed 's/^/B51-DIRECTCC2 /'
	printf '#include <stdio.h>\nint main(void){puts("b51c3");return 0;}\n' > /tmp/b51-t3.c
	chmod 644 /tmp/b51-t3.c
	(
		cd /tmp || exit 1
		env TMPDIR=/tmp HOME="$HOME_DIR" USER="$USER_NAME" PATH="$CLT/usr/bin:$PATH" /usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" clang \
		    -isysroot "$SDK" -mmacosx-version-min=26.3 \
		    -Wl,-headerpad_max_install_names -o /tmp/b51-t3 /tmp/b51-t3.c
	) > "$LOG/directcc3.log" 2>&1
	say "DIRECTCC3-RC=$?"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/directcc3.log" | head -10 | sed 's/^/B51-DIRECTCC3 /'
	printf 'int main(void){return 0;}\n' > /tmp/b51-cc.c
	chmod 644 /tmp/b51-cc.c
	for _lib in "-liconv" ""; do
		(
			cd /tmp || exit 1
			env HOME="$HOME_DIR" USER="$USER_NAME" TMPDIR=/tmp PATH="$CLT/usr/bin:$PATH" \
			    /usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" clang \
			    -Os $_lib /tmp/b51-cc.c -isysroot "$SDK" --sysroot="$SDK" \
			    -isystem"$PREFIX/include" -ffile-prefix-map=/tmp=. -L"$PREFIX/lib" \
			    -Wl,-headerpad_max_install_names -o /tmp/b51-cc
		) > "$LOG/cc-repro.log" 2>&1
		say "CC-REPRO lib=${_lib:-none} rc=$?"
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/cc-repro.log" | head -8 | sed 's/^/B51-CC-REPRO /'
	done
	printf 'char fcntl();\nint main(void){if (fcntl) return 0; return 0;}\n' > /tmp/b51-fc1.c
	printf '#include <fcntl.h>\n#include <stdio.h>\nint main(void){int r=fcntl(0,F_GETFD); printf("getfd=%%d\\n",r); return 0;}\n' > /tmp/b51-fc2.c
	chmod 644 /tmp/b51-fc1.c /tmp/b51-fc2.c
	for _fc in fc1 fc2; do
		(
			cd /tmp || exit 1
			env HOME="$HOME_DIR" USER="$USER_NAME" TMPDIR=/tmp PATH="$CLT/usr/bin:$PATH" \
			    /usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" clang \
			    -Os /tmp/b51-$_fc.c -isysroot "$SDK" --sysroot="$SDK" \
			    -Wl,-headerpad_max_install_names -o /tmp/b51-$_fc
		) > "$LOG/fc-$_fc.log" 2>&1
		_frc=$?
		_fout=$(env TMPDIR=/tmp /usr/local/bin/B51-runas "$USER_ID" "$GROUP_ID" /tmp/b51-$_fc 2>&1 | head -2)
		say "FC-REPRO $_fc link-rc=$_frc run-out=$_fout"
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/fc-$_fc.log" | head -6 | sed 's/^/B51-FC-REPRO /'
	done
	_save=$CHECK
	CHECK=0
	brew_run install-make install make
	CHECK=$_save
	if [ -x "$PREFIX/bin/gmake" ] && [ ! -e "$PREFIX/bin/make" ]; then
		ln -s gmake "$PREFIX/bin/make"
		say MAKE-LINK gmake-to-make
	fi
	ls -l /usr/bin/make /bin/make 2>&1 | sed 's/^/B51-MAKEPATH /'
	/usr/bin/make --version 2>&1 | head -1 | sed 's/^/B51-SYSMAKE /'
	if [ -x "$PREFIX/bin/gmake" ]; then
		ln -sf "$PREFIX/bin/gmake" /usr/bin/make
		say MAKE-LINK usrbin-to-gmake
	fi
	/usr/bin/make --version 2>&1 | head -1 | sed 's/^/B51-SYSMAKE2 /'
	for _t in ar ranlib nm strip dsymutil; do
		if [ -x "$CLT/usr/bin/$_t" ] && [ ! -e "/usr/bin/$_t" ]; then
			ln -sf "$CLT/usr/bin/$_t" "/usr/bin/$_t"
			say TOOLLINK usrbin-$_t
		fi
	done
	source_try source1
	if [ -x "$PREFIX/bin/hello" ]; then
		_hout=$("$PREFIX/bin/hello" 2>&1 | head -1 | tr -d '\r')
		say "HELLO-RUN $_hout"
		if [ "$CHECK" = 1 ]; then
			check source-built 1 "hello built from source"
		fi
	else
		_bl=$(grep -aE 'Error|error:|fatal|ld:|clang:|configure:|requires|No such' "$LOG/source1.log" 2>/dev/null | head -3 | tr '\n' '|')
		say "SOURCE-BLOCKER $_bl"
		_cfg=$(ls -t /private/tmp/hello-*/hello-*/config.log 2>/dev/null | head -1)
		[ -n "$_cfg" ] || _cfg=$(find /private/tmp -maxdepth 3 -name config.log -path '*hello*' 2>/dev/null | head -1)
		if [ -n "$_cfg" ]; then
			say "CONFIGLOG-FILE $_cfg"
			grep -aE "^configure:.*(error|failed|cannot)|^clang: error|^ld: |error:|undefined|Undefined|Failed to execute" "$_cfg" | tail -25 | sed 's/^/B51-CONFIGLOG-ERR /'
			head -n 220 "$_cfg" | sed 's/^/B51-CONFIGLOG-HEAD /'
			tail -n 20 "$_cfg" | sed 's/^/B51-CONFIGLOG /'
		else
			say CONFIGLOG-MISSING
		fi
		_hlog=$HOME_DIR/Library/Logs/Homebrew/hello
		if [ -d "$_hlog" ]; then
			ls "$_hlog" | sed 's/^/B51-HLOG-FILE /'
			for _f in "$_hlog"/*; do
				[ -f "$_f" ] && tail -n 30 "$_f" | sed "s|^|B51-HLOG ${_f##*/} |"
			done
		fi
		ls -laR "$PREFIX/Cellar/hello" 2>&1 | head -20 | sed 's/^/B51-CELLAR /'
		grep -a -A30 'checking for fcntl' "$_cfg" 2>/dev/null | head -35 | sed 's/^/B51-FCNTLCHK /'
		grep -a 'HAVE_FCNTL\|HAVE_FCHDIR\|REPLACE_FCNTL\|HAVE_DUPFD' "$(dirname "$_cfg")/config.h" 2>/dev/null | sed 's/^/B51-CFGH /'
		find /private/tmp -maxdepth 4 -name hello -type f 2>/dev/null | head -3 | sed 's/^/B51-BUILT /'
		tail -n 15 "$LOG/source1.log" 2>/dev/null | sed 's/^/B51-SRCLOG-TAIL /'
		if [ "$CHECK" = 1 ]; then
			check source-blocker-named "$([ -n "$_bl" ] && echo 1 || echo 0)" "no blocker line"
			check source-built 0 "hello not built"
		fi
	fi
}

diff_run() {
	GOLD=$STAGE/B51-host.golden.txt
	[ -f "$GOLD" ] || { say DIFF-SKIP no-golden; return 1; }
	g_machine=$(uname -m)
	g_os=$(sw_vers -productVersion)
	g_bp=$(brew_as_user --prefix)
	g_bv=$(brew_as_user --version | head -1)
	g_rv=$("$PREFIX/bin/rg" --version 2>/dev/null | head -1)
	g_clt=$([ -x "$CLT/usr/bin/clang" ] && echo yes || echo no)
	g_sdk=$([ -d "$SDK" ] && echo yes || echo no)
	fixture_setup
	fixture_run "$PREFIX/bin/rg" > "$LOG/fixture-diff.txt" 2>&1
	_dbad=0
	while IFS= read -r _l; do
		_k=${_l#B51-HOST }
		_key=${_k%% *}
		_val=${_k#* }
		case $_key in
		machine) _g=$g_machine ;;
		os) _g=$g_os ;;
		brew-prefix) _g=$g_bp ;;
		brew-version) _g=$g_bv ;;
		rg-version) _g=$g_rv ;;
		clt-clang) _g=$g_clt ;;
		sdk) _g=$g_sdk ;;
		*) continue ;;
		esac
		case $_key in
		os|brew-version|rg-version)
			if [ "$_val" = "$_g" ]; then
				say "MATCH $_key $_g"
			else
				case $_key in
				os) _why=guest-SystemVersion-vs-host-macOS ;;
				brew-version) _why=fresh-clone-vs-host-dev-build ;;
				rg-version) _why=bottle-vs-host-version ;;
				esac
				say "VARIANT $_key host=$_val guest=$_g reason=$_why"
			fi
			;;
		*)
			if [ "$_val" = "$_g" ]; then
				say "MATCH $_key $_g"
			else
				_dbad=$((_dbad + 1))
				say "DIFF $_key host=$_val guest=$_g"
			fi
			;;
		esac
	done < "$GOLD"
	_fdiff=$(grep '^B51-FIX ' "$GOLD" | diff - "$LOG/fixture-diff.txt" 2>&1 | head -20)
	if [ -n "$_fdiff" ]; then
		_dbad=$((_dbad + 1))
		say "DIFF fixture $_fdiff"
	fi
	_ndiff=$(grep '^B51-NICE ' "$GOLD" | diff - "$LOG/nice-guest.txt" 2>&1 | head -20)
	if [ -n "$_ndiff" ]; then
		_dbad=$((_dbad + 1))
		say "DIFF nice $_ndiff"
	fi
	if [ "$CHECK" = 1 ]; then
		check diff-golden "$([ "$_dbad" -eq 0 ] && echo 1 || echo 0)" "diffs=$_dbad"
	fi
}

case $MODE in
host)
	host_mode
	;;
gate)
	setup
	nice_run
	net_up
	install_brew
	pin_installer
	rg_run
	doctor_run
	source_run
	diff_run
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
