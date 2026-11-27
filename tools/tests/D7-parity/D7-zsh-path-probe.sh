#!/bin/sh
# D7 stretch probe: PATH after a clean login zsh.  Apple's /etc/zprofile
# evals /usr/libexec/path_helper -s; a clean login therefore has exactly
# the path_helper PATH, independent of user dotfiles.
#
# Run with D7_ZDOTDIR pointing at an EMPTY directory (no user dotfiles).
# Emits D7Z:<name>:<rc>:<path> and D7ZDONE.  The invoking command line
# never contains the marker (COMMON.md section 4).
ZD=${D7_ZDOTDIR:-/usr/local/bin/d7zdir}
o=$(env -i HOME="$ZD" ZDOTDIR="$ZD" PATH=/usr/bin:/bin \
        /bin/zsh -lic 'print -r -- $PATH' 2>/dev/null); rc=$?
printf 'D7Z:path:%d:%s\n' "$rc" "$o"
printf 'D7ZDONE\n'
