#!/bin/sh
# D5 md5 probe -- guest side.  Runs the Apple-faithful md5(1) command over the
# exact input set from D5 backlog item 1 and prints one line per check:
#
#   D5:<name>:<rc>:<output>        (embedded newlines collapsed to '|')
#   D5DONE
#
# Fixtures are staged by tools/tests/D5-md5-gate.sh into $D5_FXDIR/d5fx/
# (default /usr/local/bin/d5fx in the guest).  The host reference is produced
# by running this SAME script on the host with D5_FXDIR pointing at the host
# fixture parent, so every check is compared byte-for-byte against Apple md5.
# Markers are literal 'D5:' and 'D5DONE'; the typed command line that invokes
# this script never contains them (COMMON.md section 4).
D5_FXDIR=${D5_FXDIR:-/usr/local/bin}
cd "$D5_FXDIR" || { echo 'D5:ERR cd'; echo D5DONE; exit 1; }

check() {
	name=$1; shift
	o=$("$@" 2>&1); rc=$?
	o=$(printf '%s' "$o" | tr '\n' '|')
	printf 'D5:%s:%d:%s\n' "$name" "$rc" "$o"
}

check def_file  md5 d5fx/txt
check q_file    md5 -q d5fx/txt
check s_abc     md5 -s abc
check r_file    md5 -r d5fx/txt
check stdin_q   sh -c 'md5 -q < d5fx/txt'
check q_empty   md5 -q d5fx/empty
check onebyte   md5 -q d5fx/one
check q_1m      md5 -q d5fx/1m
check q_55      md5 -q d5fx/s55
check q_56      md5 -q d5fx/s56
check q_57      md5 -q d5fx/s57
check q_63      md5 -q d5fx/s63
check q_64      md5 -q d5fx/s64
check q_65      md5 -q d5fx/s65
printf 'D5DONE\n'
