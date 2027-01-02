#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
# Run the kernel's pure x86 decoding (topology, AMD P-states, graphics stolen
# memory, memory clipping, TSC offsets) on the build host under UBSan. Set
# X86_DECODE_SANITIZE=address,undefined where AddressSanitizer runs.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
WORK=$(mktemp -d "${TMPDIR:-/tmp}/eden-x86-decode.XXXXXX")
trap 'rm -rf "$WORK"' EXIT

cc -std=c11 -Wall -Wextra -Werror -g -fsanitize="${X86_DECODE_SANITIZE:-undefined}" \
    -fno-sanitize-recover=all -iquote "$ROOT/Kernel/xnu/osfmk/i386" \
    "$SCRIPT_DIR/x86-decode-host-test.c" -o "$WORK/test"
"$WORK/test"
