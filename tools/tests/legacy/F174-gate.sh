#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
got=/tmp/F174-got.txt
/usr/local/bin/F174-uttype-probe > "$got" 2>&1
if diff -u /usr/local/share/F174-host.txt "$got"; then
	echo F174-GATE PASS
else
	echo F174-GATE FAIL
	exit 1
fi
