#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# /usr/bin developer-tool proxy: run the tool the active CLT provides.
# Installed as /usr/bin/{clang,ld,ar,ranlib,nm,strip,dsymutil}.
t=${0##*/}
p=$(/usr/bin/xcrun --find "$t") || exit $?
exec "$p" "$@"
