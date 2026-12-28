#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host test for issue #215: ReportCrash symlink-safe report file handling.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../../.." && pwd -P)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/reportcrash-file.XXXXXX")
trap 'rm -rf "$OUT"' EXIT INT TERM

clang -std=c11 -Wall -Wextra \
    -I"$ROOT/CoreServices/ReportCrash" \
    "$HERE/reportcrash_file_test.c" \
    -lSystem -o "$OUT/reportcrash_file_test"

"$OUT/reportcrash_file_test"
