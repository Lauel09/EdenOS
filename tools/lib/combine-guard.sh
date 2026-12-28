#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Guard against staging the temporary Combine link stub as the real framework.

eden_combine_is_stub() {
    _combine_path=$1
    [ -f "$_combine_path" ] || return 1
    nm -gU "$_combine_path" 2>/dev/null | awk '{print $NF}' | \
        grep -qx '__eden_combine_link_stub'
}

eden_assert_combine_not_stub() {
    _combine_path=$1
    _combine_ctx=${2:-Combine}
    if [ ! -f "$_combine_path" ]; then
        echo "FAIL: [$_combine_ctx] missing staged Combine binary: $_combine_path" >&2
        return 1
    fi
    if eden_combine_is_stub "$_combine_path"; then
        echo "FAIL: [$_combine_ctx] staged Combine binary is the temporary Foundation link stub (marker __eden_combine_link_stub): $_combine_path" >&2
        return 1
    fi
    return 0
}
