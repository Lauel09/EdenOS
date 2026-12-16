#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
STAGE=/usr/local/share/HB-brew
LOG=/tmp/hb-brew
USER_NAME=brew
USER_ID=501
GROUP_ID=20
GROUP_NAME=staff
HOME_DIR=/Users/brew
PREFIX=/opt/homebrew
BASH=/usr/local/bin/bash
GITSTAGE=/tmp/hb-git-stage
PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
export PATH
FAILS=0
mkdir -p "$LOG"

say() { echo "BREW-GATE $*"; }

check() {
	_tag=$1
	_ok=$2
	shift 2
	if [ "$_ok" = 1 ]; then
		say "CHECK $_tag PASS"
	else
		say "CHECK $_tag FAIL $*"
		FAILS=$((FAILS + 1))
	fi
}

heartbeat() {
	_pid=$1
	_tag=$2
	while kill -0 "$_pid" 2>/dev/null; do
		echo "BREW-GATE-HB $_tag $(date +%H:%M:%S) lines=$(wc -l < "$LOG/$_tag.log" 2>/dev/null | tr -d ' ')"
		sleep 25
	done
}

if ! grep -q '^brew:' /private/etc/master.passwd 2>/dev/null; then
	printf 'brew::501:20::0:0:Homebrew:%s:/bin/zsh\n' "$HOME_DIR" >> /private/etc/master.passwd
fi
if ! grep -q '^brew:' /private/etc/passwd 2>/dev/null; then
	printf 'brew::501:20:Homebrew:%s:/bin/zsh\n' "$HOME_DIR" >> /private/etc/passwd
fi
mkdir -p "$HOME_DIR" "$PREFIX"
rm -f "$PREFIX/bin/lzma" "$PREFIX/bin/unxz" "$PREFIX/bin/xz"
chmod 755 "$HOME_DIR"
chmod 1777 /tmp 2>/dev/null || true
chown -R "$USER_NAME:$GROUP_NAME" "$HOME_DIR" "$PREFIX" 2>/dev/null || true
chmod -R a+rwX "$PREFIX" 2>/dev/null || true
[ -e /bin/bash ] || ln -s "$BASH" /bin/bash

_w=0
until { /usr/sbin/ifconfig en0 2>/dev/null | grep -q 'inet ' && grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; } || [ "$_w" -ge 35 ]; do
	_w=$((_w + 1))
	sleep 1
done
say "NET-WAIT waited=$_w"

_w=0
until /usr/bin/curl -fsSL -m 5 -o /dev/null https://api.github.com/zen 2>/dev/null || [ "$_w" -ge 20 ]; do
	_w=$((_w + 1))
	sleep 1
done
say "HTTPS-WAIT waited=$_w"

_zen=$(/usr/bin/curl -fsSL --cacert /etc/ssl/cert.pem -m 20 https://api.github.com/zen 2>"$LOG/curl-cacert.err" || true)
check curl-https-cacert "$([ -n "$_zen" ] && echo 1 || echo 0)" "err=$(head -1 "$LOG/curl-cacert.err")"

_zen2=$(/usr/bin/curl -fsSL -m 20 https://api.github.com/zen 2>"$LOG/curl-default.err" || true)
check curl-https-default "$([ -n "$_zen2" ] && echo 1 || echo 0)" "err=$(head -1 "$LOG/curl-default.err")"

mkdir -p "$GITSTAGE" /Library/Developer/CommandLineTools/usr/bin
tar xf "$STAGE/git-stage.tar" -C "$GITSTAGE" 2>"$LOG/git-tar.err"
chmod -R a+rX "$GITSTAGE" 2>/dev/null || true
cp -f /usr/bin/git /usr/local/bin/git
chmod 755 /usr/local/bin/git
rm -rf /tmp/hb-git-clone
GIT_SSL_CAINFO=/etc/ssl/cert.pem GIT_EXEC_PATH="$GITSTAGE/libexec/git-core" GIT_TEMPLATE_DIR="$GITSTAGE/share/git-core/templates" \
	"$GITSTAGE/bin/git" clone --depth 1 https://github.com/octocat/Hello-World.git /tmp/hb-git-clone >"$LOG/git-clone.log" 2>&1
_gc_rc=$?
check git-https-clone "$([ "$_gc_rc" -eq 0 ] && [ -f /tmp/hb-git-clone/README ] && echo 1 || echo 0)" "rc=$_gc_rc $(tail -n 2 "$LOG/git-clone.log" | tr '\n' ' ')"

say "USER-GIT $(/usr/local/bin/HB-runas "$USER_ID" "$GROUP_ID" /usr/bin/git --version 2>&1 | head -1)"

_sbo=$(/usr/bin/sandbox-exec -p '(version 1) (allow default)' /bin/sh -c 'echo SBX-OK' 2>&1 || true)
check sandbox-exec-smoke "$([ "$_sbo" = "SBX-OK" ] && echo 1 || echo 0)" "out=$_sbo"

(
	cd "$HOME_DIR" || exit 1
	HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp NONINTERACTIVE=1 HOMEBREW_NO_ANALYTICS=1 \
		GIT_SSL_CAINFO=/etc/ssl/cert.pem \
		/usr/local/bin/HB-runas "$USER_ID" "$GROUP_ID" "$BASH" "$STAGE/install.sh"
) >"$LOG/install.log" 2>&1 &
_pid=$!
heartbeat "$_pid" install
wait "$_pid"
_irc=$?
check brew-install "$([ "$_irc" -eq 0 ] && [ -x "$PREFIX/bin/brew" ] && echo 1 || echo 0)" "rc=$_irc $(tail -n 3 "$LOG/install.log" | tr '\n' ' ')"
# Under EdenOS FREEDOM-policy sandbox-exec (no Seatbelt write lockdown),
# Homebrew's Sandbox.inherited_sandbox? probes File.stat(HOMEBREW_BREW_FILE).writable?
# and falls back to INHERITANCE_FD when mode is read-only (0555).
[ -f "$PREFIX/bin/brew" ] && chmod 555 "$PREFIX/bin/brew"

brew_install_bottle() {
	_f=$1
	if [ ! -x "$PREFIX/bin/brew" ]; then
		check "bottle-$_f" 0 "no-brew"
		return 1
	fi
	(
		cd "$HOME_DIR" || exit 1
		HOME="$HOME_DIR" USER="$USER_NAME" LOGNAME="$USER_NAME" TMPDIR=/tmp \
			PATH="$PREFIX/bin:$PREFIX/sbin:$PATH" \
			HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ENV_HINTS=1 \
			GIT_SSL_CAINFO=/etc/ssl/cert.pem \
			/usr/local/bin/HB-runas "$USER_ID" "$GROUP_ID" "$PREFIX/bin/brew" install --force-bottle "$_f"
	) >"$LOG/install-$_f.log" 2>&1 &
	_pid=$!
	heartbeat "$_pid" "install-$_f"
	wait "$_pid"
	_rc=$?
	if [ "$_rc" -ne 0 ]; then
		grep -E "Error:|Warning:|command not found" "$LOG/install-$_f.log" | tail -n 15 | sed "s/^/BREW-ERR-$_f /"
		tail -n 12 "$LOG/install-$_f.log" | sed "s/^/BREW-TAIL-$_f /"
	fi
	check "bottle-$_f" "$([ "$_rc" -eq 0 ] && echo 1 || echo 0)" "rc=$_rc"
	return "$_rc"
}

brew_install_bottle ripgrep
_rgv=$("$PREFIX/bin/rg" --version 2>&1 | head -1 || true)
_rgm=$(printf 'alpha\nbeta\n' | "$PREFIX/bin/rg" 'beta' 2>/dev/null || true)
check run-ripgrep "$([ "$_rgm" = "beta" ] && echo 1 || echo 0)" "ver=$_rgv"

brew_install_bottle jq
_jqo=$(printf '{"a":42}\n' | "$PREFIX/bin/jq" '.a' 2>/dev/null || true)
check run-jq "$([ "$_jqo" = "42" ] && echo 1 || echo 0)" "out=$_jqo"

brew_install_bottle git
rm -rf /tmp/hb-brew-git-clone
GIT_SSL_CAINFO=/etc/ssl/cert.pem "$PREFIX/bin/git" clone --depth 1 https://github.com/octocat/Hello-World.git /tmp/hb-brew-git-clone >"$LOG/brew-git.log" 2>&1
_bgrc=$?
check run-git "$([ "$_bgrc" -eq 0 ] && [ -f /tmp/hb-brew-git-clone/README ] && echo 1 || echo 0)" "rc=$_bgrc"

brew_install_bottle neovim
_nv=$("$PREFIX/bin/nvim" --version 2>&1 | head -1 || true)
"$PREFIX/bin/nvim" --headless -u NONE -c 'qa' >"$LOG/nvim.log" 2>&1
_nvrc=$?
check run-neovim "$([ "$_nvrc" -eq 0 ] && echo 1 || echo 0)" "rc=$_nvrc ver=$_nv"

brew_install_bottle python
_pyo=$("$PREFIX/bin/python3" -c 'import ssl, json; print(json.dumps({"ok": True}))' 2>"$LOG/py.err" || true)
check run-python "$([ "$_pyo" = '{"ok": true}' ] && echo 1 || echo 0)" "out=$_pyo err=$(head -1 "$LOG/py.err")"

brew_install_bottle node
_ndo=$("$PREFIX/bin/node" -e 'console.log(21*2)' 2>"$LOG/node.err" || true)
check run-node "$([ "$_ndo" = "42" ] && echo 1 || echo 0)" "out=$_ndo err=$(head -1 "$LOG/node.err")"

_all_warns=$(grep -hE '^Warning:' "$LOG"/install-*.log 2>/dev/null || true)
_pi_warns=$(grep -hE 'Warning:.*post-install|post-install.*did not complete|ca-certificates.*Warning|verify-cert.*fail' "$LOG"/install-*.log 2>/dev/null || true)
_wcnt=$(printf '%s' "$_pi_warns" | grep -c . || true)
if [ -n "$_all_warns" ]; then
	printf '%s\n' "$_all_warns" | sed 's/^/BREW-WARN /'
fi
check post-install-0warn "$([ "$_wcnt" -eq 0 ] && echo 1 || echo 0)" "warns=$_wcnt"

say "SUMMARY fails=$FAILS"
if [ "$FAILS" -eq 0 ]; then
	echo "BREW-GATE-PASS"
	exit 0
else
	echo "BREW-GATE-FAIL fails=$FAILS"
	exit 1
fi
