#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "LD64-export-trie" "$@"

LD_FIXED="$GATE_TC/usr/bin/ld64"
LD_OLD="$GATE_TC/usr/bin/ld64.pre-trie-fix"
HOST_CXX="${HOST_CXX:-clang++}"
MAX_RSS_BYTES=9437184
FAILS=0

[ -x "$LD_FIXED" ] || gate_die "fixed ld64 not found at $LD_FIXED"

pass_msg() {
    echo "PASS: $*"
}

fail_msg() {
    echo "FAIL: $*" >&2
    FAILS=$((FAILS + 1))
}

gate_info "Step (a): Host ASan/UBSan MachOTrie unit oracle"
UNIT_SRC="$GATE_ROOT/tools/tests/unittests/ld64/export_trie_test.cpp"
UNIT_BIN="$GATE_OUT/export_trie_test_asan"
[ -f "$UNIT_SRC" ] || gate_die "unit test source missing: $UNIT_SRC"

"$HOST_CXX" -std=gnu++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined \
    -I"$GATE_ROOT/Developer/Default.xctoolchain/cctools/ld64/src/abstraction" \
    "$UNIT_SRC" -o "$UNIT_BIN"

if "$UNIT_BIN" > "$GATE_OUT/unit-asan.log" 2>&1; then
    cat "$GATE_OUT/unit-asan.log"
    if grep -q "LD64-EXPORT-TRIE-UNIT FAILS=0" "$GATE_OUT/unit-asan.log"; then
        pass_msg "host ASan/UBSan MachOTrie unit oracle"
    else
        fail_msg "host ASan/UBSan unit oracle missing FAILS=0 marker"
    fi
else
    cat "$GATE_OUT/unit-asan.log" >&2
    fail_msg "host ASan/UBSan MachOTrie unit oracle exited non-zero"
fi

check_dyld_exports_valid() {
    _dylib="$1"
    _sym="$2"
    _out="$3"
    if ! dyld_info -exports "$_dylib" > "$_out" 2>&1; then
        return 1
    fi
    if grep -qi "malformed trie" "$_out"; then
        return 1
    fi
    if ! grep -q "$_sym" "$_out"; then
        return 1
    fi
    return 0
}

make_sym_name() {
    _prefix="$1"
    _len="$2"
    python3 - "$_prefix" "$_len" <<'PYEOF'
import sys
prefix, total = sys.argv[1], int(sys.argv[2])
fill = max(0, total - len(prefix))
sys.stdout.write(prefix + ("x" * fill))
PYEOF
}

run_alias_case() {
    _arch="$1"
    _ldarch="$2"
    _len="$3"
    _check_prefix="$4"
    _w="$GATE_OUT/alias_${_arch}_${_len}"
    rm -rf "$_w"
    mkdir -p "$_w"

    _sym=$(make_sym_name "sym${_len}_" "$_len")
    _alias="renamed_${_len}"

    printf 'int %s(void) { return 42; }\n' "$_sym" > "$_w/a.c"
    "$GATE_TC/usr/bin/clang" $EDEN_CFLAGS -c "$_w/a.c" -o "$_w/a.o"
    "$LD_FIXED" -arch "$_ldarch" -dylib -macosx_version_min 10.15 \
        -install_name "@rpath/liba_${_len}.dylib" \
        -syslibroot "$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib" \
        "$_w/a.o" -lSystem -o "$_w/liba_${_len}.dylib"

    : > "$_w/b.c"
    _i=1
    while [ "$_i" -le 40 ]; do
        printf 'int small_export_%d(void) { return %d; }\n' "$_i" "$_i" >> "$_w/b.c"
        _i=$((_i + 1))
    done
    "$GATE_TC/usr/bin/clang" $EDEN_CFLAGS -c "$_w/b.c" -o "$_w/b.o"
    printf '_%s _%s\n' "$_sym" "$_alias" > "$_w/aliases.txt"

    "$LD_FIXED" -arch "$_ldarch" -dylib -macosx_version_min 10.15 \
        -install_name "@rpath/libb_fixed_${_len}.dylib" \
        -alias_list "$_w/aliases.txt" \
        -syslibroot "$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib" \
        "$_w/b.o" "$_w/liba_${_len}.dylib" -lSystem \
        -o "$_w/libb_fixed_${_len}.dylib"

    if check_dyld_exports_valid "$_w/libb_fixed_${_len}.dylib" "_${_alias}" "$_w/dyld_fixed.out"; then
        pass_msg "live alias len=${_len} arch=${_ldarch} fixed ld64 dyld_info valid"
    else
        cat "$_w/dyld_fixed.out" >&2
        fail_msg "live alias len=${_len} arch=${_ldarch} fixed ld64 dyld_info failed"
    fi

    printf 'extern int %s(void); int use_alias(void) { return %s(); }\n' "$_alias" "$_alias" > "$_w/c.c"
    "$GATE_TC/usr/bin/clang" $EDEN_CFLAGS -c "$_w/c.c" -o "$_w/c.o"
    if "$LD_FIXED" -arch "$_ldarch" -dylib -macosx_version_min 10.15 \
        -install_name "@rpath/libc_${_len}.dylib" \
        -syslibroot "$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib" \
        "$_w/c.o" "$_w/libb_fixed_${_len}.dylib" -lSystem \
        -o "$_w/libc_${_len}.dylib" > "$_w/link_c.out" 2>&1; then
        pass_msg "live alias len=${_len} arch=${_ldarch} downstream link ok"
    else
        cat "$_w/link_c.out" >&2
        fail_msg "live alias len=${_len} arch=${_ldarch} downstream link failed"
    fi

    if [ "$_check_prefix" = "1" ] && [ -x "$LD_OLD" ]; then
        set +e
        "$LD_OLD" -arch "$_ldarch" -dylib -macosx_version_min 10.15 \
            -install_name "@rpath/libb_prefix_${_len}.dylib" \
            -alias_list "$_w/aliases.txt" \
            -syslibroot "$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib" \
            "$_w/b.o" "$_w/liba_${_len}.dylib" -lSystem \
            -o "$_w/libb_prefix_${_len}.dylib" > "$_w/link_prefix.out" 2>&1
        _old_rc=$?
        set -e
        if [ "$_old_rc" -ne 0 ]; then
            pass_msg "live alias len=${_len} arch=${_ldarch} pre-fix ld64 failed as expected (rc=${_old_rc})"
        else
            if check_dyld_exports_valid "$_w/libb_prefix_${_len}.dylib" "_${_alias}" "$_w/dyld_prefix.out"; then
                fail_msg "live alias len=${_len} arch=${_ldarch} pre-fix ld64 unexpectedly produced valid trie"
            else
                pass_msg "live alias len=${_len} arch=${_ldarch} pre-fix ld64 produced malformed trie as expected"
            fi
        fi
    fi
}

cat > "$GATE_OUT/fnd_prog.m" <<'EOF'
#import <Foundation/Foundation.h>
int main(void) {
    @autoreleasepool {
        NSString *s = [NSString stringWithFormat:@"eden-%d", 64];
        return (int)[s length];
    }
}
EOF

for arch in $GATE_ARCHES; do
    gate_arch_vars "$arch"
    if [ "$arch" = "arm64" ]; then
        LD_ARCH="arm64"
    else
        LD_ARCH="x86_64"
    fi

    gate_info "Step (b): Live alias repro on arch=${LD_ARCH}"
    run_alias_case "$arch" "$LD_ARCH" 100 0
    run_alias_case "$arch" "$LD_ARCH" 140 1
    run_alias_case "$arch" "$LD_ARCH" 3000 0

    gate_info "Step (c): Malformed Foundation rejection under 9 MiB RSS limit on arch=${LD_ARCH}"
    FND_ORIG="$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -f "$FND_ORIG" ] || gate_die "Foundation missing in $EDEN_SYSROOT"

    "$GATE_TC/usr/bin/clang" -target "$EDEN_TRIPLE" -arch "$LD_ARCH" \
        -mmacosx-version-min=10.15 -isysroot "$EDEN_SDK" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -c "$GATE_OUT/fnd_prog.m" -o "$GATE_OUT/fnd_prog_${arch}.o" \
        2> "$GATE_OUT/fnd_compile_${arch}.log"

    FND_BAD="$GATE_OUT/Foundation_corrupt_${arch}"
    cp "$FND_ORIG" "$FND_BAD"
    python3 - "$FND_BAD" <<'PYEOF'
import struct, sys
p = sys.argv[1]
data = bytearray(open(p, "rb").read())
_, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IIIIIIII", data, 0)
off = 32
exp_off = exp_sz = 0
for _ in range(ncmds):
    cmd, cmdsize = struct.unpack_from("<II", data, off)
    if cmd in (0x22, 0x80000022):
        _, _, _, _, _, _, _, _, exp_off, exp_sz = struct.unpack_from("<IIIIIIIIII", data, off + 8)
    elif cmd == 0x80000033:
        exp_off, exp_sz = struct.unpack_from("<II", data, off + 8)
    off += cmdsize
if exp_off == 0 or exp_sz < 16:
    sys.exit(2)
patch = bytes([0x00, 0x01, ord('_'), ord('a'), 0x00, 0x06, 0x00, 0x01, ord('b'), 0x00, 0x06])
data[exp_off:exp_off + len(patch)] = patch
open(p, "wb").write(data)
PYEOF

    set +e
    (
        ulimit -v 9216 2>/dev/null || true
        /usr/bin/time -l "$LD_FIXED" -arch "$LD_ARCH" -macosx_version_min 10.15 \
            -syslibroot "$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib" \
            "$GATE_OUT/fnd_prog_${arch}.o" "$FND_BAD" -lobjc -lSystem \
            -o "$GATE_OUT/fnd_bad_${arch}"
    ) > "$GATE_OUT/fnd_bad_${arch}.log" 2>&1
    BAD_RC=$?
    set -e

    PEAK_RSS=$(awk '/maximum resident set size/ { print $1; exit }' "$GATE_OUT/fnd_bad_${arch}.log" || echo 0)
    if [ "$BAD_RC" -ne 0 ] && grep -qi "malformed trie" "$GATE_OUT/fnd_bad_${arch}.log" && [ "${PEAK_RSS:-0}" -gt 0 ] && [ "$PEAK_RSS" -le "$MAX_RSS_BYTES" ]; then
        pass_msg "malformed Foundation rejected on ${LD_ARCH} (rc=${BAD_RC}, rss=${PEAK_RSS} <= ${MAX_RSS_BYTES})"
    else
        cat "$GATE_OUT/fnd_bad_${arch}.log" >&2
        fail_msg "malformed Foundation check failed on ${LD_ARCH} (rc=${BAD_RC}, rss=${PEAK_RSS})"
    fi

    gate_info "Step (d): Full Foundation parity on arch=${LD_ARCH}"
    mkdir -p "$GATE_OUT/parity_fixed_${arch}" "$GATE_OUT/parity_prefix_${arch}"
    "$LD_FIXED" -arch "$LD_ARCH" -macosx_version_min 10.15 \
        -syslibroot "$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        "$GATE_OUT/fnd_prog_${arch}.o" -framework Foundation -lobjc -lSystem \
        -o "$GATE_OUT/parity_fixed_${arch}/fnd_prog"

    gate_verify_bin "$arch" "$GATE_OUT/parity_fixed_${arch}/fnd_prog"

    if [ -x "$LD_OLD" ]; then
        "$LD_OLD" -arch "$LD_ARCH" -macosx_version_min 10.15 \
            -syslibroot "$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib" \
            -F"$EDEN_SYSROOT/System/Library/Frameworks" \
            "$GATE_OUT/fnd_prog_${arch}.o" -framework Foundation -lobjc -lSystem \
            -o "$GATE_OUT/parity_prefix_${arch}/fnd_prog"

        if cmp -s "$GATE_OUT/parity_fixed_${arch}/fnd_prog" "$GATE_OUT/parity_prefix_${arch}/fnd_prog"; then
            pass_msg "Foundation link parity on ${LD_ARCH}: byte-for-byte identical"
        else
            fail_msg "Foundation link parity on ${LD_ARCH}: outputs differ"
        fi
    else
        echo "SKIP: ld64.pre-trie-fix absent; skipping pre-fix parity comparison on ${LD_ARCH}"
    fi
done

if [ "$FAILS" -ne 0 ]; then
    gate_die "LD64-export-trie failed with FAILS=${FAILS}"
fi

echo "GATE-OK: LD64-export-trie arches=\"${GATE_ARCHES}\" FAILS=0"
