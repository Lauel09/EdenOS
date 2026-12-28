#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host test for issues #211/#212: airportd WPA3 key and nonce handling.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../../.." && pwd -P)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/airportd-handshake.XXXXXX")
trap 'rm -rf "$OUT"' EXIT INT TERM

clang -std=gnu11 -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT" -I"$ROOT/CoreServices/airportd" \
    -I"$ROOT/Kernel/Extensions/IO80211Family" \
    "$HERE/airportd_handshake_test.c" \
    "$ROOT/CoreServices/airportd/wpa_crypto.c" \
    -lSystem -lpthread -o "$OUT/airportd_handshake_test"

"$OUT/airportd_handshake_test"
