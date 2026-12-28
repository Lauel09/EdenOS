#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host test for issue #193: QUIC random callback has no fixed fallback.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../../.." && pwd -P)
OUT=$(mktemp -d "${TMPDIR:-/tmp}/quic-rng.XXXXXX")
trap 'rm -rf "$OUT"' EXIT INT TERM

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ] && command -v brew >/dev/null 2>&1; then
    BREW_PREFIX=$(brew --prefix)
fi
if [ -n "$BREW_PREFIX" ]; then
    PKG_CONFIG_PATH="$BREW_PREFIX/lib/pkgconfig:$BREW_PREFIX/opt/openssl@4/lib/pkgconfig:$BREW_PREFIX/opt/openssl@3/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    export PKG_CONFIG_PATH
fi

# shellcheck disable=SC2046
clang -std=gnu11 -fblocks -Wall -Wextra -Wno-unused-parameter \
    -I"$ROOT" -I"$ROOT/Libraries/Libsystem/libsystem_network" \
    $(pkg-config --cflags libngtcp2_crypto_ossl openssl) \
    "$HERE/quic_rng_test.c" \
    "$ROOT/Libraries/Libsystem/libsystem_network/nw_tls_bridge.c" \
    $(pkg-config --libs libngtcp2_crypto_ossl openssl) -lngtcp2 \
    -lSystem -lpthread -o "$OUT/quic_rng_test"

"$OUT/quic_rng_test"
