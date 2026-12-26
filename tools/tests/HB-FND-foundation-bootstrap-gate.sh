#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-FND-foundation-bootstrap-gate.sh -- Foundation's single .BEGIN recipe must
# bootstrap libcompression/libcurl into a fresh sysroot before the first compile,
# and skip bootstrap once both libraries are present.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/tests/lib/gate-common.sh"
gate_init "FND-foundation-bootstrap" "$@"

MF="$ROOT/Frameworks/Foundation/Makefile"
FAILS=0
check() { if [ "$2" = "$3" ]; then echo "CHECK $1: PASS"; else echo "CHECK $1: FAIL (want '$2', got '$3')"; FAILS=$((FAILS + 1)); fi; }
check begin_count 1 "$(grep -c '^\.BEGIN:' "$MF" || true)"
check compression_call_count 1 "$(grep -c 'tools/build-compression-deps\.sh' "$MF" || true)"
check curl_call_count 1 "$(grep -c 'tools/build-sysroot-pcre-curl\.sh' "$MF" || true)"

T=$(mktemp -d "${TMPDIR:-/tmp}/fnd-bootstrap.XXXXXX")
trap 'rm -rf "${T:?}"' EXIT
mkdir -p "$T/fake/tools" "$T/fake/Libraries/libcompression" "$T/sysroot/usr/lib" "$T/obj" "$T/sdk"
cat > "$T/fake/tools/build-compression-deps.sh" <<EOF
#!/bin/sh
echo "bootstrap-compression \$*" >> "$T/marker"
EOF
cat > "$T/fake/tools/build-sysroot-pcre-curl.sh" <<EOF
#!/bin/sh
echo "bootstrap-curl \$*" >> "$T/marker"
touch "$T/sysroot/usr/lib/libcurl.dylib"
EOF
cat > "$T/fake/Libraries/libcompression/Makefile" <<EOF
install:
	@echo "bootstrap-libcompression \$(ARCH) \$(EDEN_SDKROOT)" >> "$T/marker"
	@touch "$T/sysroot/usr/lib/libcompression.dylib"
EOF
cat > "$T/fakecc" <<EOF
#!/bin/sh
echo "fakecc \$*" >> "$T/marker"
case " \$* " in *" -c "*) echo "compile-attempt" >> "$T/marker"; exit 1;; esac
exit 0
EOF
chmod +x "$T/fake/tools/"*.sh "$T/fakecc"

run_bmake() { # ARCH CPU MACHINE
    rm -rf "$T/obj"; mkdir -p "$T/obj"
    set +e
    ( cd "$ROOT/Frameworks/Foundation" && \
      timeout 30 env MAKESYSPATH="$ROOT/BSD/share/mk" MAKEOBJDIR="$T/obj" COMPILER_TYPE=clang \
        bmake -f Makefile ROOT_SOURCE_DIR="$T/fake" ROOT_BINARY_DIR="$T/build" \
        SYSROOT_DIR="$T/sysroot" EDEN_SDKROOT="$T/sdk" \
        TARGET_ARCH="$1" CpuArch="$2" MACHINE="$3" MACOS_VERSION_MIN=10.15 \
        FMWK_VERSION=C FRAMEWORK=Foundation CC="$T/fakecc" LD=/usr/bin/true NM=/usr/bin/true \
        AR=/usr/bin/true RANLIB=/usr/bin/true all ) > "$T/bmake.log" 2>&1
    set -e
}
line_of() { grep -n "^$1" "$T/marker" | head -1 | cut -d: -f1; }

for spec in "arm64 aarch64 arm64" "amd64 x86_64 amd64"; do
    set -- $spec; arch=$1; cpu=$2; machine=$3
    rm -f "$T/sysroot/usr/lib/libcompression.dylib" "$T/sysroot/usr/lib/libcurl.dylib"
    : > "$T/marker"
    run_bmake "$arch" "$cpu" "$machine"
    c=$(line_of "bootstrap-compression --arch $arch")
    l=$(line_of "bootstrap-libcompression $arch $T/sdk")
    u=$(line_of "bootstrap-curl --arch $arch")
    x=$(line_of "compile-attempt")
    ok=0
    [ -n "$c" ] && [ -n "$l" ] && [ -n "$u" ] && [ -n "$x" ] && [ "$c" -lt "$l" ] && [ "$l" -lt "$u" ] && [ "$u" -lt "$x" ] && ok=1
    check "fresh_${arch}_bootstrap_before_compile" 1 "$ok"
    check "fresh_${arch}_creates_libs" yes "$( [ -f "$T/sysroot/usr/lib/libcompression.dylib" ] && [ -f "$T/sysroot/usr/lib/libcurl.dylib" ] && echo yes || echo no )"

    : > "$T/marker"
    run_bmake "$arch" "$cpu" "$machine"
    check "warm_${arch}_skips_bootstrap" 0 "$(grep -c '^bootstrap-' "$T/marker" || true)"
    check "warm_${arch}_still_compiles" 1 "$(grep -c '^compile-attempt$' "$T/marker" || true)"
done

echo "FAILS=$FAILS"
[ "$FAILS" -eq 0 ] || { echo "HB-FND-foundation-bootstrap: FAIL ($FAILS)"; exit 1; }
echo "HB-FND-foundation-bootstrap: PASS"
