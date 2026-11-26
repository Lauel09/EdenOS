#!/bin/sh
# Host differential fuzz: ravyn's clean-room CC_MD5/SHA1/SHA2 (X4CommonDigest.c)
# against the host's Apple CommonCrypto, 3000 random messages per algorithm,
# half hashed in one call and half in random 1..130-byte chunks.  Catches the
# buffering/padding cases (leftover 56..63 bytes, partial-block flush) that
# single-call test vectors miss (s9 merge: xar "Sumcheck error").
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
clang -O1 -dynamiclib -o "$T/x4.dylib" "$ROOT/Libraries/Libsystem/CommonCrypto/X4CommonDigest.c" -Wno-everything
clang -O1 -o "$T/fuzz" "$HERE/X4-digest-fuzz.c" -Wno-deprecated-declarations
if "$T/fuzz" "$T/x4.dylib"; then echo "X4-DIGEST-FUZZ: PASS"; else echo "X4-DIGEST-FUZZ: FAIL"; exit 1; fi
