#!/bin/sh
# D5 item 3 stretch probe -- guest side.  Same fixture set as D5-md5-probe,
# but for shasum(1), the only other digest tool the guest ships.  Prints
# D5:<name>:<rc>:<output> lines, then D5DONE.  Host reference is produced by
# this same script with D5_FXDIR pointed at the host fixture parent.
D5_FXDIR=${D5_FXDIR:-/usr/local/bin}
cd "$D5_FXDIR" || { echo 'D5:ERR cd'; echo D5DONE; exit 1; }

check() {
	name=$1; shift
	o=$("$@" 2>&1); rc=$?
	o=$(printf '%s' "$o" | tr '\n' '|')
	printf 'D5:%s:%d:%s\n' "$name" "$rc" "$o"
}

check sha1_txt    shasum d5fx/txt
check sha256_txt  shasum -a 256 d5fx/txt
check sha512_txt  shasum -a 512 d5fx/txt
check sha1_bin    shasum -b d5fx/txt
check sha1_empty  shasum d5fx/empty
check sha256_1m   shasum -a 256 d5fx/1m
check sha1_stdin  sh -c 'shasum < d5fx/txt'
printf 'D5DONE\n'
