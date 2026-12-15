#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# xcode-select(1) for ravynOS: print or change the active developer directory.
# The developer directory is $DEVELOPER_DIR, else /var/db/xcode_select_link,
# else an installed Xcode, else the Command Line Tools, as on macOS.
# Host-pinned by tools/tests/B67-probe.sh.
CLT=/Library/Developer/CommandLineTools
LINK=/var/db/xcode_select_link
VERSION=1

usage() {
	cat >&2 <<'EOF'
Usage: xcode-select [options]

Print or change the path to the active developer directory. This directory
controls which tools are used for the Xcode command line tools (for example, 
xcodebuild) as well as the BSD development commands (such as cc and make).

Options:
  -h, --help                  print this help message and exit
  -p, --print-path            print the path of the active developer directory
  -s <path>, --switch <path>  set the path for the active developer directory
  --install                   open a dialog for installation of the command line developer tools
  -v, --version               print the xcode-select version
  -r, --reset                 reset to the default command line tools path
EOF
}

fail() {
	echo "xcode-select: error: $1" >&2
	usage
	exit 1
}

fail1() {
	echo "xcode-select: error: $1" >&2
	exit 1
}

trim_slash() {
	_p=$1
	while [ "${_p%/}" != "$_p" ] && [ "$_p" != / ]; do _p=${_p%/}; done
	echo "$_p"
}

print_path() {
	if [ -n "${DEVELOPER_DIR:-}" ]; then
		echo "$DEVELOPER_DIR"
		return 0
	fi
	_t=
	if [ -L "$LINK" ]; then _t=$(readlink "$LINK" 2>/dev/null)
	elif [ -e "$LINK" ]; then _t=$(cat "$LINK" 2>/dev/null)
	fi
	if [ -n "$_t" ]; then
		echo "$_t"
	elif [ -d /Applications/Xcode.app/Contents/Developer ]; then
		echo /Applications/Xcode.app/Contents/Developer
	else
		echo "$CLT"
	fi
}

switch_path() {
	_p=$(trim_slash "$1")
	if [ -d "$_p/Contents/Developer" ]; then
		_dev=$_p/Contents/Developer
	elif [ "$_p" = "$CLT" ]; then
		_dev=$_p
	else
		fail1 "invalid developer directory '$1'"
	fi
	[ "$(id -u)" = 0 ] ||
	    fail1 "--switch must be run as root (e.g. \`sudo xcode-select --switch <xcode_folder_path>\`)."
	mkdir -p "${LINK%/*}" 2>/dev/null
	rm -f "$LINK"
	ln -s "$_dev" "$LINK" || exit 1
}

reset_path() {
	[ "$(id -u)" = 0 ] ||
	    fail1 "--reset must be run as root (e.g. \`sudo xcode-select --reset\`)."
	rm -f "$LINK"
}

install_tools() {
	if [ -d "$CLT" ]; then
		echo 'xcode-select: note: Command line tools are already installed. Use "Software Update" in System Settings or the softwareupdate command line interface to install updates' >&2
		exit 1
	fi
	echo "xcode-select: error: no install dialog is available on this system; install the Command Line Tools package" >&2
	exit 1
}

action=
arg=
while [ $# -gt 0 ]; do
	case $1 in
	-h|--help) _a=help ;;
	-p|--print-path) _a=print ;;
	-v|--version) _a=version ;;
	-r|--reset) _a=reset ;;
	--install) _a=install ;;
	-s|--switch)
		_opt=$1
		shift
		[ $# -gt 0 ] || fail "missing argument to '$_opt'"
		_a=switch
		arg=$1
		;;
	*) fail "invalid argument '$1'" ;;
	esac
	[ -n "$action" ] && fail "cannot execute multiple actions"
	action=$_a
	shift
done

case $action in
'') fail "no command option given" ;;
help) usage ;;
print) print_path ;;
version) echo "xcode-select version $VERSION." ;;
switch) switch_path "$arg" ;;
reset) reset_path ;;
install) install_tools ;;
esac
exit 0
