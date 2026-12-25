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

# (a) Dry-run Foundation with an empty sysroot: both the cross-arch/stray-object
# guards and the compression/curl dependency bootstrap must be part of the single
# .BEGIN recipe, with the guards first.  bmake ignores any duplicate .BEGIN script,
# so fail on a "duplicate script" warning or on a missing bootstrap command.
gate_info "[1/4] Dry-run Foundation parse with empty sysroot (guards before dependency bootstrap)"

_empty_sysroot="$_tmp/empty-sysroot"
mkdir -p "$_empty_sysroot/usr/lib"
for _dry_arch in x86_64 arm64; do
    _dry_out="$_tmp/fdn-dry-$_dry_arch.out"
    _dry_err="$_tmp/fdn-dry-$_dry_arch.err"
    _dry_obj="$_tmp/fdn-dry-obj-$_dry_arch"
    mkdir -p "$_dry_obj"
    case "$_dry_arch" in
        x86_64) _dry_sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk" ;;
        arm64)  _dry_sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" ;;
    esac
    _dry_rc=0
    MAKESYSPATH="$GATE_ROOT/BSD/share/mk" bmake -C "$GATE_ROOT/Frameworks/Foundation" -n \
        TARGET_ARCH="$_dry_arch" ROOT_SOURCE_DIR="$GATE_ROOT" ROOT_BINARY_DIR="$GATE_BUILD" \
        SKIP_STAGE_DEPS=1 SYSROOT_DIR="$_empty_sysroot" EDEN_SDKROOT="$_dry_sdk" \
        MAKEOBJDIRPREFIX="$_dry_obj" all >"$_dry_out" 2>"$_dry_err" || _dry_rc=$?
    if [ "$_dry_rc" -ne 0 ]; then
        fail "Foundation bmake -n ($_dry_arch, empty sysroot) failed with exit $_dry_rc"
        tail -n 20 "$_dry_err" | sed 's/^/  /'
        continue
    fi
    if grep -qi 'duplicate script' "$_dry_err" "$_dry_out"; then
        fail "Foundation bmake -n ($_dry_arch, empty sysroot) emitted duplicate script warning (.BEGIN ignored)"
        grep -i 'duplicate script' "$_dry_err" "$_dry_out" | head -n 5 | sed 's/^/  /'
        continue
    fi
    _stray_line=$(grep -n 'stray in-tree' "$_dry_out" | head -n 1 | cut -d: -f1 || true)
    _stamp_line=$(grep -n '\.target_arch' "$_dry_out" | head -n 1 | cut -d: -f1 || true)
    _deps_line=$(grep -n 'build-compression-deps\.sh' "$_dry_out" | head -n 1 | cut -d: -f1 || true)
    _curl_line=$(grep -n 'build-sysroot-pcre-curl\.sh' "$_dry_out" | head -n 1 | cut -d: -f1 || true)
    if [ -z "$_stray_line" ] || [ -z "$_stamp_line" ] || [ -z "$_deps_line" ] || [ -z "$_curl_line" ]; then
        fail "Foundation bmake -n ($_dry_arch, empty sysroot) missing guard/bootstrap commands (stray=${_stray_line:-none}, stamp=${_stamp_line:-none}, compression=${_deps_line:-none}, curl=${_curl_line:-none})"
    elif [ "$_stray_line" -ge "$_deps_line" ] || [ "$_stamp_line" -ge "$_deps_line" ]; then
        fail "Foundation bmake -n ($_dry_arch, empty sysroot) runs dependency bootstrap before stray/cross-arch guards"
    elif ! sed -n "${_stray_line}p" "$_dry_out" | grep -q 'exit 1' || \
         ! sed -n "${_stamp_line}p" "$_dry_out" | grep -q 'find ' || \
         ! sed -n "${_stamp_line}p" "$_dry_out" | grep -q '\-delete' || \
         ! sed -n "${_stamp_line}p" "$_dry_out" | grep -q 'rm -rf'; then
        fail "Foundation bmake -n ($_dry_arch, empty sysroot) cross-arch/stray-object guard recipe is incomplete"
    else
        pass "Foundation bmake -n ($_dry_arch, empty sysroot): no duplicate script warning, guards run before compression/curl bootstrap"
    fi
done

# (b) Build amd64 Foundation framework and check for self-referential LC_LOAD_DYLIB.
gate_info "[2/4] Build amd64 Foundation.framework and verify load commands + exports"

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
gate_info "[3/4] Scan staged amd64 userland for non-weak unresolved load-time symbols"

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
gate_info "[4/4] Verify CFNetwork/Network/Combine amd64 binaries and verify-bin hygiene"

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

# CFNetwork headers must be complete in the SDK, its CoreServices subframework
# copy and the sysroot: CFNetwork.h includes CFProxySupport.h.
_cfn_headers="CFFTPStream.h CFHost.h CFHTTPAuthentication.h CFHTTPMessage.h CFHTTPStream.h CFNetDiagnostics.h CFNetServices.h CFNetwork.h CFNetworkDefs.h CFProxySupport.h CFSocketStream.h"
_cfn_sdk_hdr="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/System/Library/Frameworks/CFNetwork.framework/Versions/A/Headers"
_cfn_nested_hdr="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/CFNetwork.framework/Headers"
_cfn_sys_hdr="$SYSROOT_AMD64/System/Library/Frameworks/CFNetwork.framework/Versions/A/Headers"
_cfn_missing=""
for _h in $_cfn_headers; do
    [ -f "$_cfn_sdk_hdr/$_h" ] || _cfn_missing="$_cfn_missing sdk/$_h"
    [ -f "$_cfn_nested_hdr/$_h" ] || _cfn_missing="$_cfn_missing nested/$_h"
    [ -f "$_cfn_sys_hdr/$_h" ] || _cfn_missing="$_cfn_missing sysroot/$_h"
done
if [ -n "$_cfn_missing" ]; then
    fail "CFNetwork headers incomplete in amd64 SDK/sysroot:$_cfn_missing"
else
    pass "CFNetwork headers complete in EdenOS-amd64.sdk (standalone + CoreServices subframework) and sysroot"
fi

echo "SUMMARY: PASS=$PASS FAILS=$FAILS"
if [ "$FAILS" -ne 0 ]; then
    echo "GATE-FAIL [AMD64-BUILD-3-foundation-link]: $FAILS check(s) failed"
    exit 1
fi
echo "GATE-PASS [AMD64-BUILD-3-foundation-link]: all $PASS checks passed"
