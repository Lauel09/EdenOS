#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host test for issue #219: diskarbitrationd caller authorization policy.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../../.." && pwd -P)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/da-auth.XXXXXX")
trap 'rm -rf "$OUT"' EXIT INT TERM

clang -std=gnu11 -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT/Frameworks" -I"$ROOT/CoreServices/diskarbitrationd" \
    "$HERE/da_auth_test.c" \
    "$ROOT/CoreServices/diskarbitrationd/da_auth.c" \
    -framework CoreFoundation -framework IOKit -lSystem -lpthread \
    -o "$OUT/da_auth_test"

"$OUT/da_auth_test"
