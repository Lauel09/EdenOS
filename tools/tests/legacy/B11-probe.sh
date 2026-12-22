#!/bin/sh
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
STAGE=/usr/local/share/B11
LOG=/tmp/b11
USER_NAME=brew
USER_ID=501
GROUP_ID=20
GROUP_NAME=staff
HOME_DIR=/Users/brew
PREFIX=/opt/homebrew
BASH=/usr/local/bin/bash
GITSTAGE=/tmp/b11-git
HOSTREF=$STAGE/probe.host.txt
PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
export PATH
MODE=${1:-all}
CHECK=0
[ "$MODE" = gate ] && CHECK=1
FAILS=0
mkdir -p "$LOG"

say() { echo "B11-$*"; }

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
	id "$USER_NAME" 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B11-ID /'
	if [ -x "$BASH" ]; then
		"$BASH" -c 'echo "B11-BASH-VERSION=$BASH_VERSION"' 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | head -2
	else
		say BASH-MISSING
	fi
	for _t in mv cp flock lockf shasum sha256sum python3 perl install tar codesign otool install_name_tool sw_vers; do
		_say=$(command -v "$_t" 2>/dev/null || echo MISSING)
		say "TOOL $_t $_say"
	done
	echo x > /tmp/b11-sha-test
	say "SHASUM-TEST $(shasum -a 256 /tmp/b11-sha-test 2>&1 | head -1)"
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
	/usr/sbin/ifconfig -a 2>/dev/null | awk '/^[a-z]/{i=$1} /inet /{print "B11-IFACE " i " " $0}' | head -6
	if ! grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; then
		printf 'nameserver 10.0.2.3\n' > /etc/resolv.conf
		say NET-RESOLV-FALLBACK
	fi
	awk '{print "B11-RESOLV " $0}' /etc/resolv.conf 2>/dev/null | head -3
	say "HOSTS $(grep -v '^#' /etc/hosts 2>/dev/null | head -5 | tr '\n' '|')"
	if ps ax 2>/dev/null | grep -q '[m]DNSResponder'; then
		launchctl kickstart -k system/com.apple.mDNSResponder > "$LOG/mdns.log" 2>&1 \
			|| kill $(ps ax 2>/dev/null | awk '/[m]DNSResponder/{print $1; exit}') 2>/dev/null
		say MDNS-RESTART
	else
		if launchctl load -w /System/Library/LaunchDaemons/com.apple.mDNSResponder.plist > "$LOG/mdns.log" 2>&1; then
			say MDNS-LOAD-OK
		else
			/usr/sbin/mDNSResponder -debug >> "$LOG/mdns.log" 2>&1 &
			say "MDNS-EXEC $!"
		fi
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
		echo "B11-HEARTBEAT $_tag $(date +%H:%M:%S) lines=$(wc -l < "$LOG/$_tag.log" 2>/dev/null | tr -d ' ')"
		sleep 20
	done
}

git_up() {
	if [ ! -x "$GITSTAGE/bin/git" ]; then
		mkdir -p "$GITSTAGE"
		tar xf /usr/local/share/B11/git-stage.tar -C "$GITSTAGE" 2> "$LOG/tar.log"
	fi
	git --version 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | head -1 | sed 's/^/B11-GIT /'
	git --homebrew=print-path 2>&1 | sed 's/^/B11-GIT-PATH /'
	_cf=/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
	ls -l "$_cf" 2>&1 | sed 's/^/B11-CF-LS /'
	shasum -a 256 "$_cf" 2>&1 | cut -c1-16 | sed 's/^/B11-CF-SHA /'
	DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib curl -sS -o /dev/null https://api.github.com/ 2>&1 | tail -n 25 | sed "s/^/B11-BT-CURL /"
}

install_brew() {
	say STAGE install
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export TMPDIR=/tmp
		echo "B11-ID2 $(id) umask=$(umask)"
		echo "B11-LS $(ls -ld /tmp /private/tmp /Users/brew /opt/homebrew 2>&1)"
		for d in /tmp /Users/brew /opt/homebrew; do
			f=$d/b11-fifo.$$
			if mkfifo "$f"; then echo "B11-MKFIFO-OK $d"; rm -f "$f"; else echo "B11-MKFIFO-FAIL $d"; fi
		done
		if touch /tmp/b11-touch.$$; then echo B11-TOUCH-OK; rm -f /tmp/b11-touch.$$; else echo B11-TOUCH-FAIL; fi
		_n=0
		while :; do
			DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib GIT_SSL_CAINFO=/etc/ssl/cert.pem GIT_TRACE=1 GIT_CURL_VERBOSE=1 git ls-remote https://github.com/Homebrew/brew.git HEAD > /tmp/b11-warm.log 2>&1 && break
			_n=$((_n + 1))
			[ "$_n" -ge 15 ] && break
			echo "B11-GIT-WARM-RETRY try=$_n $(grep -aE "fatal|error|Curl error|resolv|Trying|Connected" /tmp/b11-warm.log | tail -n 2 | tr "\n" "|")"
			sleep 1
		done
		if [ "$_n" -lt 15 ]; then echo B11-GIT-WARM-OK; else echo B11-GIT-WARM-FAIL; fi
		grep -av '^\[EDEN-UNIMPL\]' /tmp/b11-warm.log | tail -n 25 | sed "s/^/B11-WARM-ERR /"
		env -u GIT_SSL_CAINFO git ls-remote https://github.com/Homebrew/brew.git HEAD >/dev/null 2>&1
		echo "B11-GIT-NOCERT RC=$?"
		B11_CF_DEBUG=1 curl -sS -o /dev/null -w "%{http_code}" https://api.github.com/repos/Homebrew/brew/commits/main > /tmp/b11-api.out 2>/tmp/b11-api.cf
		echo "B11-CURL-API $(cat /tmp/b11-api.out)"
		grep -a "^B11CF" /tmp/b11-api.cf | head -n 80 | sed "s/^/B11-CF-OK /"
	' 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	_attempt=0
	_rc=1
	while [ "$_attempt" -lt 2 ]; do
		_attempt=$((_attempt + 1))
		say "INSTALL-ATTEMPT $_attempt"
		(
			cd "$HOME_DIR" || exit 1
			ulimit -c unlimited 2>/dev/null
			mkdir -p /cores
			HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp NONINTERACTIVE=1 HOMEBREW_NO_ANALYTICS=1 \
				GIT_SSL_CAINFO=/etc/ssl/cert.pem GIT_TRACE=1 B11_CF_DEBUG=1 \
				DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib \
				/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" "$BASH" "$STAGE/install.sh"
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
	grep -aE '^(==>|Error|Warning|fatal|Failed|curl: )' "$LOG/install.log" | head -40 | sed 's/^/B11-I /'
	tail -n 8 "$LOG/install.log" | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B11-TAIL /'
	if [ "$_rc" -ne 0 ]; then
		ls -l "$PREFIX/bin/brew" 2>&1 | sed 's/^/B11-BREWBIN /'
		ls -la /cores 2>/dev/null | head -5 | sed 's/^/B11-CORES /'
		grep -a "^B11CF" "$LOG/install.log" | head -n 500 | sed "s/^/B11-CF /"
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/install.log" | tail -n 200 | sed 's/^/B11-ILOG /'
	fi
	if [ "$CHECK" = 1 ]; then
		check install-rc "$([ "$_rc" -eq 0 ] && echo 1 || echo 0)" "rc=$_rc"
		check brew-bin "$([ -x "$PREFIX/bin/brew" ] && echo 1 || echo 0)" "no $PREFIX/bin/brew"
	fi
}

psub_test() {
	_tag=$1
	shift
	_done=$LOG/$_tag.done
	rm -f "$_done"
	( "$@" > "$LOG/$_tag.out" 2>&1
	  echo "rc=$?" > "$_done" ) &
	_i=0
	while [ ! -f "$_done" ] && [ "$_i" -lt 20 ]; do
		sleep 1
		_i=$((_i + 1))
	done
	if [ -f "$_done" ]; then
		say "PSUB-$_tag OK $(cat "$_done") $(head -c 300 "$LOG/$_tag.out" 2>/dev/null | tr '\n' '|')"
	else
		say "PSUB-$_tag HANG out=$(head -c 300 "$LOG/$_tag.out" 2>/dev/null | tr '\n' '|')"
	fi
}

install_diag() {
	say STAGE install-diag
	git_up
	(
		cd "$HOME_DIR" || exit 1
		HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp NONINTERACTIVE=1 HOMEBREW_NO_ANALYTICS=1 \
			/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" "$BASH" -x "$STAGE/install.sh"
	) > "$LOG/install.log" 2>&1 &
	_i=0
	while [ "$_i" -lt 120 ]; do
		grep -aqE 'Failed during|Downloading and installing|install complete|Error: ' "$LOG/install.log" 2>/dev/null && break
		sleep 2
		_i=$((_i + 2))
	done
	say "INSTALL-WAIT=$_i"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/install.log" 2>/dev/null | tail -n 30 | sed 's/^/B11-TRACE /'
	ls -l /tmp/sh-np.* 2>/dev/null | sed 's/^/B11-FIFO-LEFT /'
}

brew_run() {
	_tag=$1
	shift
	say "STAGE $_tag"
	if [ ! -x "$PREFIX/bin/brew" ]; then
		say "$_tag-SKIP no-brew"
		[ "$CHECK" = 1 ] && check "$_tag" 0 skipped-no-brew
		return 1
	fi
	(
		cd "$HOME_DIR" || exit 1
		HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" \
			/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" "$@"
	) > "$LOG/$_tag.log" 2>&1 &
	_pid=$!
	heartbeat "$_pid" "$_tag"
	wait "$_pid"
	_rc=$?
	say "$(echo "$_tag" | tr 'a-z' 'A-Z')-RC=$_rc"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | head -60 | sed "s/^/B11-$_tag /"
	if [ "$_rc" -ne 0 ]; then
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | tail -n 30 | sed "s/^/B11-$_tag-ERR /"
	fi
	[ "$CHECK" = 1 ] && check "$_tag-rc" "$([ "$_rc" -eq 0 ] && echo 1 || echo 0)" "rc=$_rc"
	return $_rc
}

ruby_run() {
	_r=$PREFIX/Library/Homebrew/vendor/portable-ruby/current/bin/ruby
	say STAGE ruby
	if [ ! -x "$_r" ]; then
		_r=$(ls -d "$PREFIX"/Library/Homebrew/vendor/portable-ruby/*/bin/ruby 2>/dev/null | head -1)
	fi
	if [ ! -x "$_r" ]; then
		say RUBY-SKIP no-portable-ruby
		[ "$CHECK" = 1 ] && check ruby 0 no-portable-ruby
		return 1
	fi
	ruby_check() {
		_tag=$1
		shift
		"$_r" "$@" > "$LOG/ruby-$_tag.out" 2>&1
		_rc=$?
		_out=$(grep -av '^\[EDEN-UNIMPL\]' "$LOG/ruby-$_tag.out" | tr -d '\r')
		echo "B11-RUBY-$_tag $_out"
		say "RUBY-$_tag-RC=$_rc"
		if [ "$CHECK" = 1 ]; then
			_want=$(awk -F= -v t="$_tag" '$1==t{sub(/^[^=]*=/,"");print}' "$HOSTREF" 2>/dev/null)
			if [ "$_tag" = VERSION ]; then
				# Portable Ruby is not the host's /usr/bin/ruby: any x.y.z is fine.
				case $_out in
				[0-9]*.[0-9]*.[0-9]*) _ok=1 ;;
				*) _ok=0 ;;
				esac
			else
				_ok=$([ "$_out" = "$_want" ] && echo 1 || echo 0)
			fi
			check "ruby-$_tag" "$_ok" "want=$_want got=$_out rc=$_rc"
		fi
	}
	ruby_check VERSION -e 'print RUBY_VERSION'
	ruby_check JSON -e 'require "json"; print JSON.generate({"a"=>1})'
	ruby_check YAML -e 'require "yaml"; print YAML.dump({"a"=>1}).strip.gsub("\n","|")'
	ruby_check SHA -e 'require "digest"; print Digest::SHA256.hexdigest("x")'
}

version_run() {
	brew_run version --version
	if [ "$CHECK" = 1 ]; then
		_v=$(grep -m1 '^Homebrew ' "$LOG/version.log" 2>/dev/null)
		case $_v in
		Homebrew\ [0-9]*.[0-9]*.[0-9]*) check brew-version 1 "$_v" ;;
		*) check brew-version 0 "got=$_v" ;;
		esac
	fi
}

config_run() {
	brew_run config config
	if [ "$CHECK" = 1 ]; then
		check config-prefix "$(grep -q '^HOMEBREW_PREFIX: /opt/homebrew$' "$LOG/config.log" && echo 1 || echo 0)" "$(grep -m1 '^HOMEBREW_PREFIX' "$LOG/config.log" 2>/dev/null)"
		check config-macos "$(grep -q '^macOS: .*-arm64$' "$LOG/config.log" && echo 1 || echo 0)" "$(grep -m1 '^macOS' "$LOG/config.log" 2>/dev/null)"
	fi
}

ripgrep_run() {
	brew_run ripgrep install ripgrep
	if [ "$CHECK" = 1 ]; then
		check rg-bin "$([ -x "$PREFIX/bin/rg" ] && echo 1 || echo 0)" "no $PREFIX/bin/rg"
	fi
	if [ -x "$PREFIX/bin/rg" ]; then
		"$PREFIX/bin/rg" --version 2>&1 | head -1 | sed 's/^/B11-RG /'
	fi
}

case $MODE in
install)
	setup
	net_up
	install_brew
	;;
brew)
	setup
	net_up
	version_run
	ruby_run
	config_run
	;;
ripgrep)
	setup
	net_up
	ripgrep_run
	;;
all)
	setup
	net_up
	install_brew
	version_run
	ruby_run
	config_run
	;;
gate)
	setup
	net_up
	install_brew
	version_run
	ruby_run
	config_run
	ripgrep_run
	;;
diag)
	setup
	net_up
	if kill -0 $$ 2>/dev/null; then say KILL0-OK; else say KILL0-FAIL; fi
	say "KILL-CMD $(command -v kill 2>/dev/null || echo none)"
	psub_test readloop "$BASH" -c 'while read -r x; do echo "got=$x"; done < <(printf "a\nb\n")'
	psub_test cat "$BASH" -c 'cat < <(echo psub-fifo)'
	psub_test fifo "$BASH" -c 'rm -f /tmp/b11-df; mkfifo /tmp/b11-df; (echo B > /tmp/b11-df) & cat /tmp/b11-df'
	install_diag
	;;
diag2)
	setup
	psub_test type "$BASH" -c 'type -P -a git; echo TYPE-RC=$?'
	psub_test pipe_now "$BASH" -c 'echo x | cat'
	psub_test pipe_delay "$BASH" -c '(sleep 1; echo x) | cat'
	psub_test cat_now "$BASH" -c 'cat < <(echo x)'
	psub_test cat_delay "$BASH" -c 'cat < <(sleep 1; echo x)'
	psub_test cat_mark "$BASH" -c 'cat < <(echo ran > /tmp/psub-ran; echo x)'
	psub_test read_delay "$BASH" -c 'while read -r x; do echo "got=$x"; done < <(sleep 1; printf "a\nb\n")'
	psub_test fifo_delay "$BASH" -c 'rm -f /tmp/b11-df2; mkfifo /tmp/b11-df2; cat /tmp/b11-df2 & sleep 1; echo y > /tmp/b11-df2; wait'
	psub_test fifo_wrfirst "$BASH" -c 'rm -f /tmp/b11-df3; mkfifo /tmp/b11-df3; (sleep 1; echo z > /tmp/b11-df3) & cat /tmp/b11-df3'
	say "PSUB-RAN $(ls /tmp/psub-ran 2>/dev/null || echo no)"
	ls -l /tmp/sh-np.* 2>/dev/null | sed 's/^/B11-FIFO-LEFT /'
	;;
diag3)
	setup
	psub_test cat_now "$BASH" -c 'cat < <(echo x)'
	psub_test wc "$BASH" -c 'wc -c < <(echo x)'
	psub_test head1 "$BASH" -c 'head -1 < <(echo x)'
	psub_test od "$BASH" -c 'od -c < <(echo x)'
	psub_test cat_sleep0 "$BASH" -c 'cat < <(sleep 0; echo x)'
	psub_test read_now "$BASH" -c 'while read -r x; do echo "got=$x"; done < <(echo x)'
	psub_test post "$BASH" -c 'f=$(ls /tmp/sh-np.* 2>/dev/null | head -1); [ -n "$f" ] || { echo no-fifo; exit 0; }; exec {fd}<>"$f"; read -t 2 -u $fd -r x; echo "POST-READ rc=$? x=[$x] f=$f"'
	ls -l /tmp/sh-np.* 2>/dev/null | sed 's/^/B11-FIFO-LEFT /'
	;;
diag4)
	setup
	psub_test cat_hold "$BASH" -c 'cat < <(echo x; sleep 3)'
	psub_test od_hold "$BASH" -c 'od -c < <(echo x; sleep 3)'
	psub_test rev "$BASH" -c 'echo y > >(cat)'
	psub_test rev_delay "$BASH" -c 'echo y > >(sleep 1; cat)'
	psub_test cat_log "$BASH" -c 'cat < <(echo x 2>/tmp/m2; echo "wrc=$?" >> /tmp/m2; sleep 3)'
	psub_test read_log "$BASH" -c 'exec 0< <(echo x); read -r y; echo "rd rc=$? y=[$y]" > /tmp/rd.log; cat'
	psub_test read_tmo "$BASH" -c 'exec {fd}< <(echo x); read -t 3 -u $fd -r x; echo "RD1 rc=$? x=[$x]"; read -t 3 -u $fd -r y; echo "RD2 rc=$? y=[$y]"'
	psub_test pipetype "$BASH" -c 'type -P -a git | cat'
	say "M2 $(cat /tmp/m2 2>/dev/null | tr '\n' '|')"
	say "RD $(cat /tmp/rd.log 2>/dev/null | tr '\n' '|')"
	ls -l /tmp/sh-np.* 2>/dev/null | sed 's/^/B11-FIFO-LEFT /'
	if [ -x /usr/local/bin/B11-fifotest ]; then
		/usr/local/bin/B11-fifotest all 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	else
		say FIFOTEST-MISSING
	fi
	;;
fifo)
	setup
	if [ -x /usr/local/bin/B11-fifotest ]; then
		/usr/local/bin/B11-fifotest all 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	else
		say FIFOTEST-MISSING
	fi
	ls -l /tmp/B11-fifo-* 2>/dev/null | sed 's/^/B11-FIFO-LEFT /'
	;;
diag5)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew GIT_SSL_CAINFO=/etc/ssl/cert.pem
		echo "B11-D5-CURL $(curl -sS -o /dev/null -w "%{http_code} size=%{size_download} time=%{time_total} http=%{http_version}" https://codeload.github.com/Homebrew/brew/tar.gz/refs/heads/main 2>&1 | head -2)"
		echo "B11-D5-LSREMOTE $(git ls-remote https://github.com/Homebrew/brew.git HEAD 2>&1 | head -2)"
	' 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B11-D5 /'
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew GIT_SSL_CAINFO=/etc/ssl/cert.pem
		rm -rf /tmp/brew-shallow
		git clone --depth 1 --branch main https://github.com/Homebrew/brew.git /tmp/brew-shallow > /tmp/brew-shallow.log 2>&1 &
		_cp=$!
		_i=0
		while kill -0 $_cp 2>/dev/null && [ "$_i" -lt 48 ]; do sleep 5; _i=$((_i + 1)); done
		if kill -0 $_cp 2>/dev/null; then kill $_cp 2>/dev/null; echo "B11-SHALLOW TIMEOUT"; else wait $_cp; echo "B11-SHALLOW RC=$? ticks=$_i"; fi
		du -sh /tmp/brew-shallow 2>/dev/null
		tail -n 5 /tmp/brew-shallow.log
	' 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	;;
diag6)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew GIT_SSL_CAINFO=/etc/ssl/cert.pem
		tryclone() {
			_tag=$1; shift
			rm -rf /tmp/brew-d6
			"$@" > /tmp/brew-d6-$_tag.log 2>&1 &
			_cp=$!
			_i=0
			while kill -0 $_cp 2>/dev/null && [ "$_i" -lt 48 ]; do sleep 5; _i=$((_i + 1)); done
			if kill -0 $_cp 2>/dev/null; then kill $_cp 2>/dev/null; echo "B11-D6-$_tag TIMEOUT ticks=$_i"; else wait $_cp; echo "B11-D6-$_tag RC=$? ticks=$_i"; fi
			du -sh /tmp/brew-d6 2>/dev/null
		}
		df -h /tmp /opt/homebrew 2>/dev/null | sed "s/^/B11-D6-DF /"
		tryclone full env GIT_CURL_VERBOSE=1 git clone https://github.com/Homebrew/brew.git /tmp/brew-d6
		grep -aE "Connected|HTTP/|Content-|transfer|error|Recv|Send|closing|left intact|Receiving|fatal|aborted" /tmp/brew-d6-full.log 2>/dev/null | tail -n 40
		tryclone depth100 git clone --depth 100 https://github.com/Homebrew/brew.git /tmp/brew-d6
		tail -n 5 /tmp/brew-d6-depth100.log 2>/dev/null
		tryclone http11 git -c http.version=HTTP/1.1 clone --depth 100 https://github.com/Homebrew/brew.git /tmp/brew-d6
		tail -n 5 /tmp/brew-d6-http11.log 2>/dev/null
	' 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	;;
diag7)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew GIT_SSL_CAINFO=/etc/ssl/cert.pem
		df -h /tmp 2>/dev/null | sed "s/^/B11-D7-DF /"
		rm -rf /tmp/brew-d7
		git clone https://github.com/Homebrew/brew.git /tmp/brew-d7 > /tmp/brew-d7.log 2>&1 &
		_cp=$!
		_i=0
		while kill -0 $_cp 2>/dev/null && [ "$_i" -lt 48 ]; do
			sleep 5; _i=$((_i + 1))
			if [ $((_i % 6)) -eq 0 ]; then echo "B11-D7-SAMPLE tick=$_i du=$(du -sh /tmp/brew-d7 2>/dev/null | cut -f1)"; fi
		done
		if kill -0 $_cp 2>/dev/null; then kill $_cp 2>/dev/null; echo "B11-D7-full TIMEOUT ticks=$_i"; else wait $_cp; echo "B11-D7-full RC=$? ticks=$_i"; fi
		du -sh /tmp/brew-d7 2>/dev/null
		tail -n 30 /tmp/brew-d7.log 2>/dev/null
	' 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	;;
diag8)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew GIT_SSL_CAINFO=/etc/ssl/cert.pem
		df -h /tmp 2>/dev/null | sed "s/^/B11-D8-DF /"
		rm -rf /tmp/brew-d8; mkdir -p /tmp/brew-d8; cd /tmp/brew-d8 || exit 1
		git init -q . 2>/dev/null
		git remote add origin https://github.com/Homebrew/brew 2>/dev/null
		GIT_CURL_VERBOSE=1 git fetch --force origin > /tmp/brew-d8.log 2>&1 &
		_cp=$!
		_i=0
		while kill -0 $_cp 2>/dev/null && [ "$_i" -lt 96 ]; do
			sleep 5; _i=$((_i + 1))
			if [ $((_i % 12)) -eq 0 ]; then echo "B11-D8-SAMPLE tick=$_i du=$(du -sh /tmp/brew-d8 2>/dev/null | cut -f1)"; fi
		done
		if kill -0 $_cp 2>/dev/null; then kill $_cp 2>/dev/null; echo "B11-D8-fetch TIMEOUT ticks=$_i"; else wait $_cp; echo "B11-D8-fetch RC=$? ticks=$_i"; fi
		du -sh /tmp/brew-d8 2>/dev/null
		tail -n 60 /tmp/brew-d8.log 2>/dev/null
	' 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	;;
diag9)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew GIT_SSL_CAINFO=/etc/ssl/cert.pem
		rm -rf /tmp/brew-d9; mkdir -p /tmp/brew-d9; cd /tmp/brew-d9 || exit 1
		git -c init.defaultBranch=main init -q
		git config remote.origin.url https://github.com/Homebrew/brew
		git config remote.origin.fetch "+refs/heads/*:refs/remotes/origin/*"
		git config --bool fetch.prune true
		git config --bool core.autocrlf false
		git config --bool core.symlinks true
		runfetch() {
			_tag=$1; shift
			GIT_CURL_VERBOSE=1 "$@" > /tmp/brew-d9-$_tag.log 2>&1 &
			_cp=$!
			_i=0
			while kill -0 $_cp 2>/dev/null && [ "$_i" -lt 96 ]; do
				sleep 5; _i=$((_i + 1))
				if [ $((_i % 12)) -eq 0 ]; then echo "B11-D9-SAMPLE $_tag tick=$_i du=$(du -sh /tmp/brew-d9 2>/dev/null | cut -f1)"; fi
			done
			if kill -0 $_cp 2>/dev/null; then kill $_cp 2>/dev/null; echo "B11-D9-$_tag TIMEOUT ticks=$_i"; else wait $_cp; echo "B11-D9-$_tag RC=$? ticks=$_i"; fi
			tail -n 50 /tmp/brew-d9-$_tag.log 2>/dev/null
		}
		runfetch fetch1 git fetch --quiet --force origin
		runfetch tags git fetch --quiet --force --tags origin
		du -sh /tmp/brew-d9 2>/dev/null
	' 2>&1 | grep -v '^\[EDEN-UNIMPL\]'
	;;
diag10)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew
		rm -rf /tmp/brew-d10; mkdir -p /tmp/brew-d10; cd /tmp/brew-d10 || exit 1
		git -c init.defaultBranch=main init -q
		git config remote.origin.url https://github.com/Homebrew/brew
		git config remote.origin.fetch "+refs/heads/*:refs/remotes/origin/*"
		try10() {
			_tag=$1; shift
			_i=0
			"$@" > /tmp/brew-d10-$_tag.log 2>&1 &
			_p=$!
			( sleep 150; kill $_p 2>/dev/null ) &
			_wd=$!
			wait $_p
			_rc=$?
			kill $_wd 2>/dev/null
			echo "B11-D10-$_tag RC=$_rc"
			tail -n 30 /tmp/brew-d10-$_tag.log
		}
		export GIT_CURL_VERBOSE=1 GIT_TRACE=1 DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib
		unset GIT_SSL_CAINFO
		try10 noca git fetch --quiet --force origin
		GIT_SSL_CAINFO=/etc/ssl/cert.pem try10 ca git fetch --quiet --force origin
		GIT_SSL_CAINFO=/etc/ssl/cert.pem try10 http11 git -c http.version=HTTP/1.1 fetch --quiet --force origin
		du -sh /tmp/brew-d10/.git 2>/dev/null
	' 2>&1
	;;
diag11)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew
		rm -rf /tmp/brew-d11; mkdir -p /tmp/brew-d11; cd /tmp/brew-d11 || exit 1
		git -c init.defaultBranch=main init -q
		git config remote.origin.url https://github.com/Homebrew/brew
		git config remote.origin.fetch "+refs/heads/*:refs/remotes/origin/*"
		git config --bool fetch.prune true
		try11() {
			_tag=$1; shift
			"$@" > /tmp/brew-d11-$_tag.log 2>&1 &
			_p=$!
			( sleep 120; kill $_p 2>/dev/null ) &
			_wd=$!
			wait $_p
			_rc=$?
			kill $_wd 2>/dev/null
			echo "B11-D11-$_tag RC=$_rc"
			grep -aE "SSL|TLS|Connected|Trying|cipher|alert|error|fatal|certificate|Closing|Recv failure|Send failure" /tmp/brew-d11-$_tag.log | head -n 12
			tail -n 3 /tmp/brew-d11-$_tag.log
		}
		export GIT_CURL_VERBOSE=1 GIT_SSL_CAINFO=/etc/ssl/cert.pem
		try11 lsr git ls-remote https://github.com/Homebrew/brew.git HEAD
		try11 lsrnodot git ls-remote https://github.com/Homebrew/brew HEAD
		export MallocScribble=1 B11_CF_DEBUG=1 DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib
		try11 scribble git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		unset MallocScribble
		try11 noscribble git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		unset B11_CF_DEBUG DYLD_INSERT_LIBRARIES
		try11 plain git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try11 dotgit git fetch --quiet --force https://github.com/Homebrew/brew.git refs/heads/b11-nope:refs/b11/nope
		try11 http11 git -c http.version=HTTP/1.1 fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try11 dry git fetch --dry-run --quiet --force origin
	' 2>&1
	;;
diag12)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew
		rm -rf /tmp/brew-d12; mkdir -p /tmp/brew-d12; cd /tmp/brew-d12 || exit 1
		git -c init.defaultBranch=main init -q
		git config remote.origin.url https://github.com/Homebrew/brew
		git config remote.origin.fetch "+refs/heads/*:refs/remotes/origin/*"
		git config --bool fetch.prune true
		try12() {
			_tag=$1; _wd_s=$2; shift 2
			"$@" > /tmp/brew-d12-$_tag.log 2>&1 &
			_p=$!
			( sleep "$_wd_s"; kill $_p 2>/dev/null ) &
			_w=$!
			wait $_p
			_rc=$?
			kill $_w 2>/dev/null
			echo "B11-D12-$_tag RC=$_rc"
			grep -aE "BAD|fatal|error|TLS|Connected|Trying|cipher|Closing|died of signal" /tmp/brew-d12-$_tag.log | head -n 10
			tail -n 2 /tmp/brew-d12-$_tag.log
		}
		export GIT_SSL_CAINFO=/etc/ssl/cert.pem
		unset DYLD_INSERT_LIBRARIES B11_CF_DEBUG GIT_TRACE MallocScribble
		try12 clean 90 git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try12 bt 90 env DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try12 cfdebug 90 env B11_CF_DEBUG=1 git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try12 both 90 env B11_CF_DEBUG=1 DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try12 trace 90 env GIT_TRACE=1 B11_CF_DEBUG=1 DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try12 fullclean 300 git fetch --quiet --force origin
	' 2>&1
	;;
diag13)
	setup
	net_up
	git_up
	/usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
		export HOME=/Users/brew
		rm -rf /tmp/brew-d13; mkdir -p /tmp/brew-d13; cd /tmp/brew-d13 || exit 1
		git -c init.defaultBranch=main init -q
		git config remote.origin.url https://github.com/Homebrew/brew
		git config remote.origin.fetch "+refs/heads/*:refs/remotes/origin/*"
		git config --bool fetch.prune true
		try13() {
			_tag=$1; shift
			"$@" > /tmp/brew-d13-$_tag.log 2>&1 &
			_p=$!
			( sleep 90; kill $_p 2>/dev/null ) &
			_w=$!
			wait $_p
			_rc=$?
			kill $_w 2>/dev/null
			echo "B11-D13-$_tag RC=$_rc"
			grep -aE "BAD|B11-BT|fatal|died of signal|Address|malloc.*error|redzone" /tmp/brew-d13-$_tag.log | head -n 30
			grep -aE "^[0-9]+ +lib" /tmp/brew-d13-$_tag.log | head -n 25
			tail -n 3 /tmp/brew-d13-$_tag.log
		}
		export GIT_SSL_CAINFO=/etc/ssl/cert.pem
		try13 guardbt env MallocGuardEdges=all B11_CF_DEBUG=1 DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
		try13 scribreg env MallocScribble=1 B11_CF_DEBUG=1 DYLD_INSERT_LIBRARIES=/usr/local/lib/libb11bt.dylib git fetch --quiet --force origin refs/heads/b11-nope:refs/b11/nope
	' 2>&1
	;;
diag14)
	setup
	net_up
	install_brew
	_r="$PREFIX/Library/Homebrew/vendor/portable-ruby/current/bin/ruby"
	say "D14-CMDLS $(ls "$PREFIX/Library/Homebrew/cmd" 2>/dev/null | wc -l)"
	ls "$PREFIX/Library/Homebrew/cmd" 2>/dev/null | head -5 | sed 's/^/B11-D14-LS /'
	"$_r" -e 'p Dir["/opt/homebrew/Library/Homebrew/cmd/*.rb"].size' 2>&1 | sed 's/^/B11-D14-GLOB /'
	"$_r" -e 'p Dir.entries("/opt/homebrew/Library/Homebrew/cmd").size' 2>&1 | sed 's/^/B11-D14-ENTRIES /'
	"$_r" -e 'p File.realpath("/opt/homebrew/Library/Homebrew/brew.rb")' 2>&1 | sed 's/^/B11-D14-REALPATH /'
	"$_r" -e 'p File.directory?("/opt/homebrew/Library/Homebrew/cmd")' 2>&1 | sed 's/^/B11-D14-ISDIR /'
	( cd "$HOME_DIR" && HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" /usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" commands ) > "$LOG/d14-commands.log" 2>&1
	say "D14-COMMANDS-RC=$?"
	head -20 "$LOG/d14-commands.log" | grep -av '^\[EDEN-UNIMPL\]' | sed 's/^/B11-D14-CMDS /'
	( cd "$HOME_DIR" && HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" /usr/local/bin/B11-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" --config ) > "$LOG/d14-config.log" 2>&1
	say "D14-BREWCONFIGFLAG-RC=$?"
	head -10 "$LOG/d14-config.log" | grep -av '^\[EDEN-UNIMPL\]' | sed 's/^/B11-D14-CFG /'
	;;
esac
if [ "$CHECK" = 1 ]; then
	if [ "$FAILS" -eq 0 ]; then
		say GATE-OK
	else
		say "GATE-FAIL checks=$FAILS"
	fi
fi
say DONE
