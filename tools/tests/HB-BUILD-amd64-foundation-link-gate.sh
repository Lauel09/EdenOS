#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Ticket: AMD64-BUILD-3 — Verify that amd64 Foundation.framework builds and links
# without a self-referential LC_LOAD_DYLIB, embeds the Swift Foundation payload,
# and leaves 0 non-weak unresolved load-time symbols across the staged amd64
# userland (Foundation / Combine / Network / CFNetwork).
# Host-only gate: never boots any VM of any arch.

set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "AMD64-BUILD-3-foundation-link" "$@"

PASS=0
FAILS=0

pass() {
    PASS=$((PASS + 1))
    echo "CHECK PASS: $1"
}

fail() {
    FAILS=$((FAILS + 1))
    echo "CHECK FAIL: $1"
}

BUILD_DIR_X64="$GATE_BUILD/ninja-x86_64"
SYSROOT_AMD64="$GATE_BUILD/sysroot-amd64"
FDN_AMD64="$SYSROOT_AMD64/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
CFN_AMD64="$SYSROOT_AMD64/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork"
NET_AMD64="$SYSROOT_AMD64/System/Library/Frameworks/Network.framework/Versions/A/Network"
CMB_AMD64="$SYSROOT_AMD64/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
FDN_STAMP="$BUILD_DIR_X64/stamps/fw-Foundation.stamp"

_tmp=$(mktemp -d "${TMPDIR:-/tmp}/hb-amd64-fdn-link-XXXXXX")
trap 'rm -rf "$_tmp"' EXIT

gate_info "AMD64-BUILD-3 Foundation link & userland symbol gate (host-only, build=$GATE_BUILD)"

# (a) Build amd64 Foundation framework and check for self-referential LC_LOAD_DYLIB.
gate_info "[1/3] Build amd64 Foundation.framework and verify load commands + exports"

if [ ! -f "$BUILD_DIR_X64/build.ninja" ]; then
    echo "INFO: configuring x86_64 CMake preset in $BUILD_DIR_X64"
    (cd "$GATE_ROOT" && cmake --preset x86_64)
fi

rm -f "$FDN_STAMP"
_build_log="$_tmp/foundation-x86_64-build.log"
if cmake --build "$BUILD_DIR_X64" --target Foundation >"$_build_log" 2>&1; then
    pass "cmake --build $BUILD_DIR_X64 --target Foundation succeeded"
else
    _rc=$?
    if grep -Fq "self-referential LC_LOAD_DYLIB" "$_build_log"; then
        fail "amd64 Foundation build aborted with self-referential LC_LOAD_DYLIB"
    else
        fail "cmake --build $BUILD_DIR_X64 --target Foundation failed (exit=$_rc)"
    fi
    tail -n 30 "$_build_log" | sed 's/^/  /'
fi

if [ ! -f "$FDN_AMD64" ]; then
    fail "staged amd64 Foundation binary missing at $FDN_AMD64"
else
    _otool_out="$_tmp/fdn-otool.txt"
    otool -L "$FDN_AMD64" >"$_otool_out" 2>&1 || true

    if sed '1,2d' "$_otool_out" | grep -Fq '/Foundation.framework/Versions/C/Foundation '; then
        fail "amd64 Foundation has self-referential LC_LOAD_DYLIB in otool -L"
        cat "$_otool_out" | sed 's/^/  /'
    else
        pass "amd64 Foundation has no self-referential LC_LOAD_DYLIB"
    fi

    if sed '1,2d' "$_otool_out" | grep -Fq 'libswiftFoundation.dylib'; then
        fail "amd64 Foundation has circular LC_LOAD_DYLIB on libswiftFoundation.dylib"
        cat "$_otool_out" | sed 's/^/  /'
    else
        pass "amd64 Foundation has no circular dependency on libswiftFoundation.dylib"
    fi

    _nm_out="$_tmp/fdn-nm.txt"
    nm -gU "$FDN_AMD64" >"$_nm_out" 2>/dev/null || true

    _missing_req=""
    for _sym in \
        ___NSPushExceptionFrame \
        ___NSPopExceptionFrame \
        '_OBJC_CLASS_$_NSException' \
        '_OBJC_CLASS_$_NSString' \
        '_OBJC_CLASS_$_NSArray' \
        '_$s10Foundation4DateVMa' \
        '_$s10Foundation3URLVMa' \
        '_$s10Foundation4DataVMn' \
        '_$s10Foundation12NotificationVMa'
    do
        if ! awk -v s="$_sym" '$3 == s {found=1; exit} END {exit !found}' "$_nm_out"; then
            _missing_req="${_missing_req} ${_sym}"
        fi
    done

    if [ -n "$_missing_req" ]; then
        fail "amd64 Foundation missing required ObjC/Swift exported symbol(s):$_missing_req"
    else
        pass "amd64 Foundation exports required ObjC exception + Swift Foundation symbols"
    fi

    _cls_cnt=$(awk 'index($3, "_OBJC_CLASS_$_") == 1 {c++} END {print c+0}' "$_nm_out")
    if [ "$_cls_cnt" -lt 100 ]; then
        fail "amd64 Foundation exported only $_cls_cnt ObjC classes (expected >= 100)"
    else
        pass "amd64 Foundation exported $_cls_cnt ObjC classes (>= 100)"
    fi

    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$FDN_AMD64" >"$_tmp/vbin-fdn.log" 2>&1; then
        pass "verify-bin.sh amd64 passed on Foundation (0 leaks, 0 AVX)"
    else
        fail "verify-bin.sh amd64 failed on Foundation"
        cat "$_tmp/vbin-fdn.log" | sed 's/^/  /'
    fi
fi

# (b) Unresolved-symbol scan over the staged amd64 userland (Combine/Network/CFNetwork/Foundation).
gate_info "[2/3] Scan staged amd64 userland for non-weak unresolved load-time symbols"

_audit_roots=$(python3 - "$SYSROOT_AMD64" <<'PY'
import fnmatch, os, sys
root = sys.argv[1]
magics = (b'\xcf\xfa\xed\xfe', b'\xce\xfa\xed\xfe', b'\xfe\xed\xfa\xce',
          b'\xfe\xed\xfa\xcf', b'\xca\xfe\xba\xbe', b'\xca\xfe\xba\xbf')
prune_local = (
    'HB-*', 'hb-*', 'P8-*', 'p8-*', 'p8_*', 'p1_*', 'p0-*', 'obs_*', 'test_*',
    'crashp2dyld',
)
seen = set()
explicit = [
    '/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation',
    '/System/Library/Frameworks/Combine.framework/Versions/A/Combine',
    '/System/Library/Frameworks/Network.framework/Versions/A/Network',
    '/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork',
]
for rel in explicit:
    p = root + rel
    if os.path.isfile(p):
        seen.add(rel)
        print(rel)
for rel in ('bin', 'usr/bin', 'usr/libexec', 'sbin', 'usr/sbin', 'usr/local/bin'):
    d = os.path.join(root, rel)
    if not os.path.isdir(d):
        continue
    for name in sorted(os.listdir(d)):
        if name == 'crashp2dyld':
            continue
        if rel == 'usr/local/bin' and any(fnmatch.fnmatch(name, pat) for pat in prune_local):
            continue
        p = os.path.join(d, name)
        if not os.path.isfile(p):
            continue
        try:
            with open(p, 'rb') as f:
                magic = f.read(4)
        except OSError:
            continue
        if magic in magics:
            item = '/%s/%s' % (rel, name)
            if item not in seen:
                seen.add(item)
                print(item)
PY
)

_audit_out="$_tmp/symaudit-amd64.txt"
# shellcheck disable=SC2086
TARGET_ARCH=x86_64 python3 -I "$GATE_ROOT/tools/symaudit.py" "$SYSROOT_AMD64" $_audit_roots >"$_audit_out" 2>&1 || true

_load_unres=$(awk '/^LOAD-TIME UNRESOLVED \(non-weak\):/{print $NF; exit}' "$_audit_out")
if [ "${_load_unres:-999}" -eq 0 ]; then
    pass "symaudit on staged amd64 userland: 0 non-weak unresolved load-time symbols"
else
    fail "symaudit on staged amd64 userland: ${_load_unres:-unknown} non-weak unresolved load-time symbol(s)"
    awk '/^LOAD-TIME UNRESOLVED/{f=1;print;next}/^LAZY UNRESOLVED/{f=0}f' "$_audit_out" | sed 's/^/  /'
fi

# (c) Verify CFNetwork, Network, Combine binaries on amd64.
gate_info "[3/3] Verify CFNetwork/Network/Combine amd64 binaries and verify-bin hygiene"

if [ -f "$CFN_AMD64" ] && nm -gU "$CFN_AMD64" 2>/dev/null | grep -q ' _kCFProxyTypeKey$'; then
    pass "amd64 CFNetwork exports _kCFProxy* constants (real EdenOS CFNetwork)"
else
    fail "amd64 CFNetwork is missing _kCFProxyTypeKey (placeholder stub or incomplete link)"
fi

for _fw in "$CFN_AMD64" "$NET_AMD64" "$CMB_AMD64"; do
    _name=$(basename "$_fw")
    if [ ! -f "$_fw" ]; then
        fail "missing staged amd64 framework binary: $_fw"
    elif sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$_fw" >"$_tmp/vbin-${_name}.log" 2>&1; then
        pass "verify-bin.sh amd64 passed on $_name (0 leaks, 0 AVX)"
    else
        fail "verify-bin.sh amd64 failed on $_name"
        cat "$_tmp/vbin-${_name}.log" | sed 's/^/  /'
    fi
done

echo "SUMMARY: PASS=$PASS FAILS=$FAILS"
if [ "$FAILS" -ne 0 ]; then
    echo "GATE-FAIL [AMD64-BUILD-3-foundation-link]: $FAILS check(s) failed"
    exit 1
fi
echo "GATE-PASS [AMD64-BUILD-3-foundation-link]: all $PASS checks passed"
