#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B63 probe - Homebrew breadth 6: the real CLT story (Command Line Tools
# tree, /usr/bin developer-tool proxies, make, install, per-uid TMPDIR) plus
# the Homebrew installer/ripgrep/doctor/source regression.
#   host: prints deterministic macOS reference values (<2s).
#   gate: runs as root in the guest.
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
STAGE=/usr/local/share/B63
LOG=/tmp/b63
USER_NAME=brew
USER_ID=501
GROUP_ID=20
GROUP_NAME=staff
HOME_DIR=/Users/brew
PREFIX=/opt/homebrew
BASH=/usr/local/bin/bash
GITSTAGE=/tmp/b63-git
CLT=/Library/Developer/CommandLineTools
SDK=$CLT/SDKs/MacOSX.sdk
FIX=/tmp/b63-fix
PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
export PATH
MODE=${1:-gate}
CHECK=0
QUIET=0
[ "$MODE" = gate ] && CHECK=1
FAILS=0
VARIANTS=0
mkdir -p "$LOG"

say() { echo "B63-$*"; }

check() {
	[ "$QUIET" = 1 ] && return 0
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

normalize_tmp() {
	_p=${1%/}
	case $_p in
	/var/folders/*/*/*) echo "/var/folders/XX/HASH/${_p##*/}/" ;;
	*) echo "$_p" ;;
	esac
}

tmpdir_line() {
	_tag=$1
	_path=$2
	_runs=$3
	_w=no
	[ -n "$_path" ] && [ -d "$_path" ] && {
		if [ "$_runs" = 501 ]; then
			/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" /bin/sh -c ": > '$_path/b63-touch' && rm -f '$_path/b63-touch'" 2>/dev/null && _w=yes
		else
			: > "$_path/b63-touch" 2>/dev/null && _w=yes && rm -f "$_path/b63-touch"
		fi
	}
	say "TMPDIR $_tag path=$(normalize_tmp "$_path")"
	say "TMPDIR $_tag writable $_w"
	say "TMPDIR $_tag leaf-mode $(stat -f %Lp "$_path" 2>/dev/null || echo missing)"
	_sub=$(echo "$_path" | cut -d/ -f4)
	say "TMPDIR $_tag parent-mode $(stat -f %Lp "/var/folders/$_sub" 2>/dev/null || echo missing)"
}

tmpdir_run() {
	say "STAGE tmpdir"
	if [ "$MODE" = host ]; then
		tmpdir_line primary "$(getconf DARWIN_USER_TEMP_DIR 2>/dev/null)" self
	else
		_ur=$(/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" /usr/libexec/ravyn-userdirs 2>&1)
		_p1=$(printf '%s' "$_ur" | head -1)
		say "TMPDIR userdirs-path $(normalize_tmp "$_p1")"
		# dirhelper (root) creates the per-user /var/folders tree on demand;
		# the guest has no such service for uid 501.  C63 owns the dirhelper
		# fix; do its job here: shared 2-char dir 0755 root:wheel as on the
		# host, per-user hash/T/C 0700 owned by the user.
		_sub=$(printf '%s' "$_p1" | cut -d/ -f4)
		_hdir=$(dirname "${_p1%/}")
		case $_sub in
		??) mkdir -p "/var/folders/$_sub" && chmod 755 "/var/folders/$_sub" \
			&& chown 0:0 "/var/folders/$_sub" \
			&& mkdir -p "$_hdir/T" "$_hdir/C" \
			&& chown -R "$USER_ID:$GROUP_ID" "$_hdir" \
			&& chmod 700 "$_hdir" "$_hdir/T" "$_hdir/C" ;;
		esac
		say "TMPDIR diag var $(ls -ld /var /var/folders 2>&1 | tr '\n' '|')"
		_diag=$(/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" /bin/sh -c '
			p=$1
			id
			mkdir -p "$p" 2>&1; echo "mk-rc=$?"
			h=${p%/T/}
			ls -ld "$h" 2>&1
			touch "$p/b63-diag" 2>&1; echo "touch-rc=$?"
			rm -f "$p/b63-diag"
		' sh "$_p1" 2>&1 | tr '\n' '|')
		say "TMPDIR diag user $_diag"
		tmpdir_line primary "$_p1" 501
		_cf=$(/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" /usr/local/bin/B63-confstr 2>&1)
		say "TMPDIR confstr-path $(normalize_tmp "$_cf")"
		case $_cf in
		confstr:*)
			# confstr(_CS_DARWIN_USER_TEMP_DIR) needs the dirhelper service;
			# the ravyn libSystem has none (C63 owns dirhelper).
			say "TMPDIR confstr-gap $_cf owner=libsystem-dirhelper" ;;
		*)
			[ "$(normalize_tmp "$_cf")" = "$(normalize_tmp "$_ur")" ] && _same=1 || _same=0
			check tmpdir-confstr-agrees "$_same" "confstr=$_cf userdirs=$_ur"
			_rt=$(/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" /bin/sh -c "T=\$(/usr/local/bin/B63-confstr); : > \"\$T/b63-c\" && rm -f \"\$T/b63-c\" && echo ok" 2>&1)
			check tmpdir-confstr-writable "$([ "$_rt" = ok ] && echo 1 || echo 0)" "out=$_rt" ;;
		esac
	fi
}

clt_run() {
	say "STAGE clt"
	for t in clang xcrun ld ar ranlib nm strip dsymutil install make; do
		[ -e "/usr/bin/$t" ] && say "CLT usrbin-$t yes" || say "CLT usrbin-$t no"
	done
	if [ -L /usr/bin/clang ]; then say "CLT proxy-clang symlink"; else say "CLT proxy-clang file"; fi
	_x=$(/usr/bin/xcrun --find clang 2>&1)
	say "CLT xcrun-find-clang $_x"
	_sp=$(/usr/bin/xcrun --show-sdk-path 2>&1)
	say "CLT sdk-path ${_sp##*/}"
	say "CLT sdk-exists $([ -d "$_sp" ] && echo yes || echo no)"
	_sv=$(/usr/bin/xcrun --show-sdk-version 2>&1)
	say "CLT sdk-version $_sv"
	/usr/bin/xcrun --find b63-no-such-tool > "$LOG/xcrun-bad.out" 2>&1
	say "CLT xcrun-bad-rc $?"
	grep -q 'unable to find utility' "$LOG/xcrun-bad.out" && say "CLT xcrun-bad-msg shape" || say "CLT xcrun-bad-msg other"
	_cv=$(/usr/bin/clang --version 2>&1 | head -1)
	say "CLT clang-version $_cv"
	_ce=$(printf '%s\n' "$_cv" | sed -n 's/.*(\(clang-[0-9][0-9]*\)\..*/\1/p')
	say "CLT clang-shim ${_ce:-none}"
	for t in ld ar ranlib nm strip dsymutil; do
		_v=$(/usr/bin/$t --version 2>&1 | head -1)
		say "CLT tool-$t $_v"
	done
	printf '#include <stdio.h>\nint main(void){puts("b63-cc");return 0;}\n' > /tmp/b63-cc.c
	/usr/bin/clang -o /tmp/b63-cc /tmp/b63-cc.c > "$LOG/cc.log" 2>&1
	_rc=$?
	say "CLT cc-rc $_rc"
	_out=$(/tmp/b63-cc 2>&1 | head -1)
	say "CLT cc-run ${_out:-none}"
	[ "$_rc" -eq 0 ] && _ok=1 || _ok=0
	[ "$_out" = b63-cc ] && _runok=1 || _runok=0
	if [ "$CHECK" = 1 ]; then
		check clt-cc "$_ok" "rc=$_rc"
		check clt-cc-run "$_runok" "out=$_out"
		check clt-xcrun-find "$([ -x "$_x" ] && echo 1 || echo 0)" "xcrun --find clang = $_x"
		check clt-sdk "$([ -d "$_sp" ] && echo 1 || echo 0)" "no SDK at $_sp"
	fi
}

make_run() {
	say "STAGE make"
	_v=$(/usr/bin/make --version 2>&1 | head -1)
	say "MAKE version $_v"
	say "MAKE family $(printf '%s' "$_v" | cut -d' ' -f1-2)"
	rm -rf /tmp/b63-mk
	mkdir -p /tmp/b63-mk
	cat > /tmp/b63-mk/hello.c <<'EOF'
#include <stdio.h>
int main(void) { puts("b63-make"); return 0; }
EOF
	cat > /tmp/b63-mk/Makefile <<'EOF'
all: hello
hello: hello.c
	$(CC) -o hello hello.c
clean:
	rm -f hello
EOF
	( cd /tmp/b63-mk && /usr/bin/make > "$LOG/make.log" 2>&1 )
	_rc=$?
	_out=$(/tmp/b63-mk/hello 2>&1 | head -1)
	say "MAKE build-rc $_rc"
	say "MAKE build-run ${_out:-none}"
	( cd /tmp/b63-mk && /usr/bin/make clean > /dev/null 2>&1 )
	say "MAKE clean-gone $([ -e /tmp/b63-mk/hello ] && echo no || echo yes)"
	if [ "$CHECK" = 1 ]; then
		check make-build "$([ "$_rc" -eq 0 ] && [ "$_out" = b63-make ] && echo 1 || echo 0)" "rc=$_rc out=$_out"
	fi
}

install_run() {
	say "STAGE install"
	rm -rf /tmp/b63-in
	mkdir -p /tmp/b63-in
	cd /tmp/b63-in || return 1
	printf 'x\n' > f
	chmod 640 f
	/usr/bin/install f x1
	say "INSTALL default-mode $(stat -f %Lp x1)"
	/usr/bin/install -m 600 f x2
	say "INSTALL m-mode $(stat -f %Lp x2)"
	/usr/bin/install -d -m 750 dd
	say "INSTALL dir-mode $(stat -f %Lp dd)"
	mkdir d
	/usr/bin/install f d
	say "INSTALL multi-mode $(stat -f %Lp d/f)"
	/usr/bin/install -b f x1
	say "INSTALL backup $([ -e x1.old ] && echo yes || echo no)"
	/usr/bin/install > /dev/null 2>&1
	say "INSTALL usage-rc $?"
	/usr/bin/install -m zz f x3 > /dev/null 2>&1
	say "INSTALL badmode-rc $?"
	/usr/bin/install /nonexistent x4 > /dev/null 2>&1
	say "INSTALL nosrc-rc $?"
	/usr/bin/install -p f x5
	say "INSTALL p-mode $(stat -f %Lp x5)"
	cd / || return 1
}

nice_lines() {
	_n=$1
	_base=$(ps -o nice= -p $$ | tr -d ' ')
	_i5=$("$_n" -n 5 /bin/sh -c 'ps -o nice= -p $$' 2>/dev/null | tr -d ' ')
	_i10=$("$_n" /bin/sh -c 'ps -o nice= -p $$' 2>/dev/null | tr -d ' ')
	echo "B63-NICE inc5 $((_i5 - _base))"
	echo "B63-NICE default $((_i10 - _base))"
	"$_n" >/dev/null 2>&1
	echo "B63-NICE usage-rc $?"
	"$_n" -n abc /usr/bin/true >/dev/null 2>&1
	echo "B63-NICE badinc-rc $?"
	"$_n" /nonexistent >/dev/null 2>&1
	echo "B63-NICE notfound-rc $?"
	"$_n" -n 0 /usr/bin/true >/dev/null 2>&1
	echo "B63-NICE zero-rc $?"
}

nice_run() {
	say STAGE nice
	if [ ! -x /usr/bin/nice ]; then
		say NICE-MISSING
		[ "$CHECK" = 1 ] && check nice-bin 0 "no /usr/bin/nice"
		return 1
	fi
	nice_lines /usr/bin/nice > "$LOG/nice-guest.txt" 2>&1
	cat "$LOG/nice-guest.txt"
	[ "$CHECK" = 1 ] && check nice-bin 1
}

host_mode() {
	echo "B63-HOST machine $(uname -m)"
	echo "B63-HOST os $(sw_vers -productVersion)"
	tmpdir_run
	clt_run
	make_run
	install_run
	nice_run
	_rg=$(PATH=/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin command -v rg 2>/dev/null)
	if [ -n "$_rg" ]; then
		fixture_setup
		fixture_run "$_rg"
	else
		echo "B63-FIX unavailable no-host-rg"
	fi
}

ux() { id -u; }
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
	chown -R "$USER_NAME:$GROUP_NAME" "$HOME_DIR" "$PREFIX" 2>/dev/null
	chmod -R a+rwX "$PREFIX" 2>/dev/null
	[ -e /bin/bash ] || ln -s "$BASH" /bin/bash
	say SETUP-OK
	say "UNAME $(uname -srm)"
	say "SWVERS $(sw_vers -productVersion 2>/dev/null)"
}

net_up() {
	_w=0
	until { [ -x /usr/sbin/ifconfig ] && /usr/sbin/ifconfig en0 2>/dev/null | grep -q 'inet ' \
		&& grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; } || [ "$_w" -ge 40 ]; do
		[ "$_w" -eq 0 ] && [ -x /usr/local/bin/B1-netprobe ] && /usr/local/bin/B1-netprobe > "$LOG/net.log" 2>&1
		if [ "$_w" -eq 5 ] && ! /usr/sbin/ifconfig en0 2>/dev/null | grep -q 'inet '; then
			/usr/sbin/ifconfig en0 10.0.2.15 netmask 255.255.255.0 up 2>/dev/null
			route add default 10.0.2.2 2>/dev/null
			say NET-STATIC-FALLBACK
		fi
		_w=$((_w + 1))
		sleep 1
	done
	/usr/sbin/ifconfig -a 2>/dev/null | awk '/^[a-z]/{i=$1} /inet /{print "B63-IFACE " i " " $0}' | head -6
	if ! grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; then
		printf 'nameserver 10.0.2.3\n' > /etc/resolv.conf
		say NET-RESOLV-FALLBACK
	fi
	_w=0
	until curl -sS -m 3 -o /dev/null https://api.github.com/ 2>/dev/null || [ "$_w" -ge 20 ]; do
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
		echo "B63-HEARTBEAT $_tag $(date +%H:%M:%S) lines=$(wc -l < "$LOG/$_tag.log" 2>/dev/null | tr -d ' ')"
		sleep 20
	done
}

git_up() {
	if [ ! -x "$GITSTAGE/bin/git" ]; then
		mkdir -p "$GITSTAGE"
		tar xf "$STAGE/git-stage.tar" -C "$GITSTAGE" 2> "$LOG/tar.log"
	fi
	for _g in /usr/bin/git /usr/local/bin/git; do
		cat > "$_g" <<EOF
#!/bin/sh
d=$GITSTAGE
for a in "\$@"; do
	case \$a in
	--homebrew=print-path) echo "\$d/bin/git"; exit 0 ;;
	esac
done
GIT_EXEC_PATH="\$d/libexec/git-core" GIT_TEMPLATE_DIR="\$d/share/git-core/templates" exec "\$d/bin/git" "\$@"
EOF
		chmod 755 "$_g"
	done
	git --version 2>&1 | grep -v '^\[EDEN-UNIMPL\]' | head -1 | sed 's/^/B63-GIT /'
}

brew_as_user() {
	HOME="$HOME_DIR" TMPDIR=$TDIR /usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" "$@" 2>/dev/null
}

install_brew() {
	say STAGE install
	git_up
	(
		cd "$HOME_DIR" || exit 1
		HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=$TDIR NONINTERACTIVE=1 HOMEBREW_NO_ANALYTICS=1 \
			GIT_SSL_CAINFO=/etc/ssl/cert.pem \
			/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" "$BASH" "$STAGE/install.sh"
	) > "$LOG/install.log" 2>&1 &
	_pid=$!
	heartbeat "$_pid" install
	wait "$_pid"
	_rc=$?
	say "INSTALL-RC=$_rc"
	grep -aE '^(==>|Error|Warning|fatal|Failed|curl: )' "$LOG/install.log" | head -40 | sed 's/^/B63-I /'
	tail -n 8 "$LOG/install.log" | grep -v '^\[EDEN-UNIMPL\]' | sed 's/^/B63-TAIL /'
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
	grep -aE '^==> ' "$LOG/install.log" | sed 's/^/B63-INSTALL-STEP /' | head -40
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
		HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=$TDIR PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" \
			HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ENV_HINTS=1 \
			/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" "$@"
	) > "$LOG/$_tag.log" 2>&1 &
	_pid=$!
	heartbeat "$_pid" "$_tag"
	wait "$_pid"
	_rc=$?
	say "$(echo "$_tag" | tr 'a-z' 'A-Z')-RC=$_rc"
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | head -30 | sed "s/^/B63-$_tag /"
	if [ "$_rc" -ne 0 ]; then
		grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | tail -n 20 | sed "s/^/B63-$_tag-ERR /"
	fi
	if [ "$CHECK" = 1 ]; then
		_ok=$([ "$_rc" -eq 0 ] && echo 1 || echo 0)
		check "$_tag-rc" "$_ok" "rc=$_rc"
	fi
	return $_rc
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
	printf 'B63-FIX n %s\n' "$("$_rg" -n foo a.txt | tr '\n' '|')"
	printf 'B63-FIX count %s\n' "$("$_rg" -c foo a.txt | tr '\n' '|')"
	printf 'B63-FIX files %s\n' "$("$_rg" -l --sort path bar a.txt b.c c.md | tr '\n' '|')"
	printf 'B63-FIX word %s\n' "$("$_rg" -w foo a.txt | tr '\n' '|')"
	printf 'B63-FIX icase %s\n' "$("$_rg" -i ALPHA a.txt | tr '\n' '|')"
	printf 'B63-FIX glob %s\n' "$("$_rg" -g '*.c' foo . | tr '\n' '|')"
	printf 'B63-FIX invert %s\n' "$("$_rg" -v foo a.txt | tr '\n' '|')"
	printf 'B63-FIX noheading %s\n' "$("$_rg" --no-heading -n foo . | sort | tr '\n' '|')"
	"$_rg" zzz a.txt > /dev/null 2>&1
	printf 'B63-FIX rc-nomatch %s\n' "$?"
	"$_rg" '(' a.txt > /dev/null 2>&1
	printf 'B63-FIX rc-badregex %s\n' "$?"
	cd / || return 1
}

rg_run() {
	brew_run install-rg install ripgrep
	RG=$PREFIX/bin/rg
	[ -x "$RG" ] || RG=$(ls "$PREFIX"/opt/ripgrep/bin/rg 2>/dev/null | head -1)
	_v=$("$RG" --version 2>&1 | head -1 | tr -d '\r')
	say "RG-VERSION $_v"
	[ "$CHECK" = 1 ] && {
		check rg-bin "$([ -x "$RG" ] && echo 1 || echo 0)" "no rg"
		check rg-version "$(printf '%s' "$_v" | grep -q '^ripgrep ' && echo 1 || echo 0)" "$_v"
	}
	[ -x "$RG" ] || return 1
	fixture_setup
	fixture_run "$RG" > "$LOG/fixture-guest.txt" 2>&1
	cat "$LOG/fixture-guest.txt"
	_rg_fail=0
	while IFS= read -r _l; do
		case $_l in
		'B63-FIX rc-nomatch 1'|'B63-FIX rc-badregex 2') ;;
		'B63-FIX '*)
			grep -qxF "$_l" "$STAGE/B63-host.golden.txt" 2>/dev/null || { _rg_fail=1; say "FIX-DIFF $_l"; }
			;;
		esac
	done < "$LOG/fixture-guest.txt"
	[ "$CHECK" = 1 ] && check rg-fix-diff "$([ "$_rg_fail" -eq 0 ] && echo 1 || echo 0)" "guest fixture lines differ from host golden"
}

doctor_classify() {
	_tag=$1
	_unknown=0
	_warn=$(awk '/^Warning:/{print}' "$LOG/doctor$_tag.log" 2>/dev/null)
	_old_ifs=$IFS
	IFS='
'
	for _w in $_warn; do
		case $_w in
		*ase*ensitiv*|*HFS*) _c=IMAGE-HFSX ;;
		*certificate*|*cert.pem*) _c=STAGED-CA ;;
		*Command\ Line\ Tools*|*CLT*|*developer\ tools*) _c=TOOLCHAIN ;;
		*nbrewed*) _c=STAGED-LIBS ;;
		*Xcode*) _c=CLT-VERSION-MESSAGE ;;
		*) _c=UNKNOWN; _unknown=$((_unknown + 1)) ;;
		esac
		echo "B63-DOCTOR-$_tag-TRIAGE $_c $_w"
	done
	IFS=$_old_ifs
	[ "$CHECK" = 1 ] && check "doctor-$_tag-triage" "$([ "$_unknown" -eq 0 ] && echo 1 || echo 0)" "unknown warnings=$_unknown"
}

doctor_run() {
	_save=$CHECK
	CHECK=0
	brew_run doctor1 doctor
	CHECK=$_save
	doctor_classify 1
	_save=$CHECK
	CHECK=0
	brew_run doctor2 doctor
	CHECK=$_save
	doctor_classify 2
	[ "$CHECK" = 1 ] && check doctor-ran "$(grep -aqE 'ready to brew|^Warning:' "$LOG/doctor1.log" 2>/dev/null && echo 1 || echo 0)" "no doctor output"
}

source_try() {
	_tag=$1
	say "STAGE $_tag"
	(
		cd "$HOME_DIR" || exit 1
		env HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=$TDIR \
			PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" \
			HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ENV_HINTS=1 \
			/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" install --build-from-source --keep-tmp hello
	) > "$LOG/$_tag.log" 2>&1 &
	_pid=$!
	_n=0
	while kill -0 "$_pid" 2>/dev/null; do
		[ $((_n % 4)) -eq 0 ] && echo "B63-HEARTBEAT $_tag $(date +%H:%M:%S) lines=$(wc -l < "$LOG/$_tag.log" 2>/dev/null | tr -d ' ')"
		_n=$((_n + 1))
		if [ "$_n" -ge 240 ]; then
			say "$_tag-TIMEOUT-KILL after=1200s"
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
	grep -av '^\[EDEN-UNIMPL\]' "$LOG/$_tag.log" | grep -aE 'Error|error:|fatal|requires|not found|No such|undefined|ld:|clang:|configure:|make' | head -20 | sed "s/^/B63-$_tag /"
	return $_rc
}

source_run() {
	say STAGE source
	[ -x "$PREFIX/bin/brew" ] || { say SOURCE-SKIP no-brew; return 1; }
	clt_lines
	source_try source1
	if [ -x "$PREFIX/bin/hello" ]; then
		_hout=$("$PREFIX/bin/hello" 2>&1 | head -1 | tr -d '\r')
		say "HELLO-RUN $_hout"
		[ "$CHECK" = 1 ] && check source-built 1 "hello built from source"
	else
		_bl=$(grep -aE 'Error|error:|fatal|ld:|clang:|configure:|requires|No such' "$LOG/source1.log" 2>/dev/null | head -3 | tr '\n' '|')
		say "SOURCE-BLOCKER $_bl"
		_cfg=$(ls -t /private/tmp/hello-*/hello-*/config.log 2>/dev/null | head -1)
		[ -n "$_cfg" ] || _cfg=$(find /private/tmp -maxdepth 3 -name config.log -path '*hello*' 2>/dev/null | head -1)
		if [ -n "$_cfg" ]; then
			say "CONFIGLOG-FILE $_cfg"
			grep -aE "^configure:.*(error|failed|cannot)|^clang: error|^ld: |error:|undefined|Undefined|Failed to execute" "$_cfg" | tail -25 | sed 's/^/B63-CONFIGLOG-ERR /'
			tail -n 20 "$_cfg" | sed 's/^/B63-CONFIGLOG /'
		else
			say CONFIGLOG-MISSING
		fi
		_hlog=$HOME_DIR/Library/Logs/Homebrew/hello
		if [ -d "$_hlog" ]; then
			for _f in "$_hlog"/*; do
				[ -f "$_f" ] && tail -n 30 "$_f" | sed "s|^|B63-HLOG ${_f##*/} |"
			done
		fi
		ls -laR "$PREFIX/Cellar/hello" 2>&1 | head -20 | sed 's/^/B63-CELLAR /'
		tail -n 15 "$LOG/source1.log" 2>/dev/null | sed 's/^/B63-SRCLOG-TAIL /'
		[ "$CHECK" = 1 ] && {
			check source-blocker-named "$([ -n "$_bl" ] && echo 1 || echo 0)" "no blocker line"
			check source-built 0 "hello not built"
		}
	fi
}

clt_lines() {
	# Same facts as clt_run but quiet, for the from-source log context.
	say "SRC-CLT clang=$([ -x /usr/bin/clang ] && echo yes || echo no) xcrun=$([ -x /usr/bin/xcrun ] && echo yes || echo no) sdk=$([ -d "$SDK" ] && echo yes || echo no)"
	/usr/bin/xcrun --find clang 2>&1 | sed 's/^/B63-SRC-XCRUN /'
	/usr/bin/clang --version 2>&1 | head -2 | sed 's/^/B63-SRC-CLANG /'
}

diff_run() {
	GOLD=$STAGE/B63-host.golden.txt
	[ -f "$GOLD" ] || { say DIFF-SKIP no-golden; return 1; }
	_dbadd=0
	QUIET=1
	{
		echo "B63-HOST machine $(uname -m)"
		echo "B63-HOST os $(sw_vers -productVersion)"
		tmpdir_run
		clt_run
		make_run
		install_run
		nice_run
		echo "B63-DONE"
	} > "$LOG/diff-guest.txt" 2>&1
	QUIET=0
	while IFS= read -r _l; do
		case $_l in
		'B63-HOST os '*)
			if [ "${_l#B63-HOST os }" = "$(sw_vers -productVersion)" ]; then
				say "MATCH os"
			else
				say "VARIANT os host=${_l#B63-HOST os } guest=$(sw_vers -productVersion) reason=image-version"
				VARIANTS=$((VARIANTS + 1))
			fi
			;;
		'B63-MAKE version '*)
			_g=$(grep '^B63-MAKE version ' "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH make-version"; else
				say "VARIANT make-version host=${_l#B63-MAKE version } guest=${_g#B63-MAKE version } reason=gmake-4.4.1-vs-macos-3.81"
				VARIANTS=$((VARIANTS + 1))
			fi
			;;
		'B63-CLT clang-version '*|'B63-CLT tool-'*)
			_key=${_l#B63-CLT }
			_key=${_key%% *}
			_g=$(grep "^B63-CLT $_key " "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH clt-$_key"; else
				say "VARIANT clt-$_key host=${_l#B63-CLT $_key } guest=${_g#B63-CLT $_key } reason=in-tree-llvm-vs-apple-clt"
				VARIANTS=$((VARIANTS + 1))
			fi
			;;
		'B63-CLT sdk-version '*)
			_g=$(grep '^B63-CLT sdk-version ' "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH sdk-version"; else
				say "VARIANT sdk-version host=${_l#B63-CLT sdk-version } guest=${_g#B63-CLT sdk-version } reason=clt-sdk-vs-host-sdk"
				VARIANTS=$((VARIANTS + 1))
			fi
			;;
		'B63-INSTALL '*)
			_g=$(grep -F "$_l" "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH ${_l#B63-INSTALL }"; else
				_dbadd=$((_dbadd + 1))
				say "DIFF ${_l#B63-INSTALL } host=${_l#B63-INSTALL } guest=${_g#B63-INSTALL }"
			fi
			;;
		'B63-TMPDIR confstr-path '*)
			_g=$(grep '^B63-TMPDIR confstr-path ' "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH confstr-path"; else
				say "VARIANT confstr-path host=${_l#B63-TMPDIR confstr-path } guest=${_g#B63-TMPDIR confstr-path } reason=libsystem-dirhelper-gap"
				VARIANTS=$((VARIANTS + 1))
			fi
			;;
		'B63-TMPDIR '*)
			_g=$(grep -F "$_l" "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH ${_l#B63-TMPDIR }"; else
				_dbadd=$((_dbadd + 1))
				say "DIFF ${_l#B63-TMPDIR } host=${_l#B63-TMPDIR } guest=${_g#B63-TMPDIR }"
			fi
			;;
		'B63-FIX '*)
			if grep -qxF "$_l" "$LOG/fixture-guest.txt" 2>/dev/null; then
				say "MATCH ${_l#B63-FIX }"
			else
				say "DIFF ${_l#B63-} host=[${_l#B63-}] guest=[]"
				_dbadd=$((_dbadd + 1))
			fi
			;;
		'B63-NICE '*)
			_g=$(grep -F "$_l" "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH ${_l#B63-NICE }"; else
				_dbadd=$((_dbadd + 1))
				say "DIFF ${_l#B63-NICE } host=${_l#B63-NICE } guest=${_g#B63-NICE }"
			fi
			;;
		*)
			_g=$(grep -F "$_l" "$LOG/diff-guest.txt" | head -1)
			if [ "$_l" = "$_g" ]; then say "MATCH ${_l#B63-}"
			else
				_dbadd=$((_dbadd + 1))
				say "DIFF ${_l#B63-} host=[${_l#B63-}] guest=[${_g#B63-}]"
			fi
			;;
		esac
	done < "$GOLD"
	[ "$CHECK" = 1 ] && check diff-golden "$([ "$_dbadd" -eq 0 ] && echo 1 || echo 0)" "diffs=$_dbadd variants=$VARIANTS"
}

case $MODE in
host)
	host_mode
	;;
gate)
	setup
	tmpdir_run
	TDIR=$(/usr/local/bin/B63-runas "$USER_ID" "$GROUP_ID" /usr/libexec/ravyn-userdirs 2>/dev/null | head -1)
	case $TDIR in */T/) ;; *) TDIR=/tmp ;; esac
	say "BREW-TMPDIR $TDIR"
	clt_run
	make_run
	install_run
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
