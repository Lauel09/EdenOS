#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host test for issue #222: cfprefsd AnyUser write authorization.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../../.." && pwd -P)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/cfp-auth.XXXXXX")
trap 'rm -rf "$OUT"' EXIT INT TERM

clang -std=gnu11 -Wall -Wextra -Werror \
    -I"$ROOT/CoreServices/cfprefsd" \
    "$HERE/cfp_auth_test.c" \
    "$ROOT/CoreServices/cfprefsd/cfp_auth.c" \
    -lSystem -o "$OUT/cfp_auth_test"

"$OUT/cfp_auth_test"
