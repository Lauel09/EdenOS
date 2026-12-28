#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host test for issue #192: QUIC server certificate verification and verify block.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../../.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$ROOT/../build}"
OUT=$(mktemp -d "${TMPDIR:-/tmp}/quic-peer-trust.XXXXXX")
trap 'rm -rf "$OUT"' EXIT INT TERM

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ] && command -v brew >/dev/null 2>&1; then
    BREW_PREFIX=$(brew --prefix)
fi
if [ -n "$BREW_PREFIX" ]; then
    PKG_CONFIG_PATH="$BREW_PREFIX/lib/pkgconfig:$BREW_PREFIX/opt/openssl@4/lib/pkgconfig:$BREW_PREFIX/opt/openssl@3/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    export PKG_CONFIG_PATH
    OPENSSL_BIN="$BREW_PREFIX/opt/openssl@4/bin/openssl"
    [ -x "$OPENSSL_BIN" ] || OPENSSL_BIN="$BREW_PREFIX/opt/openssl@3/bin/openssl"
else
    OPENSSL_BIN=openssl
fi
[ -x "$OPENSSL_BIN" ] || OPENSSL_BIN=openssl

"$OPENSSL_BIN" req -x509 -newkey rsa:2048 -sha256 -nodes \
    -keyout "$OUT/server.key" -out "$OUT/server.crt" -days 2 \
    -subj "/CN=localhost" -addext "subjectAltName=DNS:localhost" >/dev/null 2>&1

# shellcheck disable=SC2046
clang -std=gnu11 -fblocks -Wall -Wextra -Wno-unused-parameter \
    -DNW_TLS_VERIFY_TIMEOUT_NS=300000000LL \
    -I"$ROOT" -I"$ROOT/Libraries/Libsystem/libsystem_network" \
    $(pkg-config --cflags libngtcp2_crypto_ossl openssl) \
    "$HERE/quic_peer_trust_test.c" \
    "$ROOT/Libraries/Libsystem/libsystem_network/nw_quic.c" \
    "$ROOT/Libraries/Libsystem/libsystem_network/nw_tls_bridge.c" \
    $(pkg-config --libs libngtcp2_crypto_ossl openssl) -lngtcp2 \
    -lSystem -lpthread -o "$OUT/quic_peer_trust_test"

"$OUT/quic_peer_trust_test" "$OUT/server.crt" "$OUT/server.key"
