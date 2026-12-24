#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-COREFOUNDATION-objc-class-reexports-gate.sh
# Ticket: P0-CF-REEXPORTS
#
# Verifies that CoreFoundation exports the toll-free bridged ObjC classes
# (_OBJC_CLASS_$_NSArray, _OBJC_CLASS_$_NSDictionary, _OBJC_CLASS_$_NSURL)
# matching the macOS host reference, and that tools/mkimage.sh fails loudly
# if a staged CoreFoundation lacks _OBJC_CLASS_$_NSArray.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_REQUIRE_TC=0
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "COREFOUNDATION-objc-class-reexports" "$@"

FAILS=0
MIN_EXPORTS="${CF_MIN_EXPORTS:-2400}"

check_emit() {
    _key="$1"
    _val="$2"
    printf 'CHECK %s: %s\n' "$_key" "$_val"
}

check_host_reference() {
    gate_info "Host macOS CoreFoundation reference"
    _host_cf="/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"
    _host_syms="$GATE_OUT/host-cf-exports.txt"

    if [ -f "$_host_cf" ] && nm -gU "$_host_cf" >"$_host_syms" 2>/dev/null; then
        check_emit "host_cf_inspect_method" "nm"
    elif command -v dyld_info >/dev/null 2>&1 &&
         dyld_info -exports "$_host_cf" >"$_host_syms" 2>/dev/null; then
        check_emit "host_cf_inspect_method" "dyld_info"
    else
        check_emit "host_cf_inspect_method" "unavailable"
        FAILS=$((FAILS + 1))
        return 1
    fi

    _host_ok=1
    for _cls in NSArray NSDictionary NSURL; do
        _k=$(printf '%s' "$_cls" | tr 'A-Z' 'a-z')
        if grep -Eq "(^|[[:space:]])_OBJC_CLASS_[$]_${_cls}([[:space:]]|\$)" "$_host_syms"; then
            check_emit "host_cf_${_k}" "1"
        else
            check_emit "host_cf_${_k}" "0"
            _host_ok=0
            FAILS=$((FAILS + 1))
        fi
    done
    check_emit "host_cf_reference_ok" "$_host_ok"
}

check_arch_cf() {
    _arch_req="$1"
    gate_arch_vars "$_arch_req"
    gate_info "Checking staged CoreFoundation for ${EDEN_ARCH}"

    _cf_bin="${EDEN_SYSROOT}/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    if [ ! -f "$_cf_bin" ]; then
        check_emit "cf_exists_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
        return 1
    fi
    check_emit "cf_exists_${EDEN_ARCH}" "1"

    _syms="$GATE_OUT/cf-${EDEN_ARCH}-exports.txt"
    if ! nm -gU "$_cf_bin" >"$_syms" 2>/dev/null; then
        check_emit "cf_nm_ok_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
        return 1
    fi
    check_emit "cf_nm_ok_${EDEN_ARCH}" "1"

    _count=$(wc -l <"$_syms" | tr -d ' ')
    check_emit "cf_export_count_${EDEN_ARCH}" "$_count"
    if [ "$_count" -ge "$MIN_EXPORTS" ]; then
        check_emit "cf_export_count_ok_${EDEN_ARCH}" "1"
    else
        check_emit "cf_export_count_ok_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
    fi

    _all_cls=1
    for _cls in NSArray NSDictionary NSURL; do
        _k=$(printf '%s' "$_cls" | tr 'A-Z' 'a-z')
        if grep -Eq "(^|[[:space:]])_OBJC_CLASS_[$]_${_cls}([[:space:]]|\$)" "$_syms"; then
            check_emit "cf_${_k}_${EDEN_ARCH}" "1"
        else
            check_emit "cf_${_k}_${EDEN_ARCH}" "0"
            _all_cls=0
            FAILS=$((FAILS + 1))
        fi
    done
    check_emit "cf_reexports_ok_${EDEN_ARCH}" "$_all_cls"

    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$EDEN_ARCH" "$_cf_bin" >"$GATE_OUT/verify-bin-${EDEN_ARCH}.log" 2>&1; then
        check_emit "cf_verify_bin_${EDEN_ARCH}" "1"
    else
        cat "$GATE_OUT/verify-bin-${EDEN_ARCH}.log" >&2
        check_emit "cf_verify_bin_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
    fi
}

check_mkimage_assertion() {
    _arch_req="$1"
    gate_arch_vars "$_arch_req"
    _mk_arch="arm64"
    [ "$EDEN_ARCH" = "amd64" ] && _mk_arch="x86_64"

    # Negative test: a staged root whose CoreFoundation lacks _OBJC_CLASS_$_NSArray
    # must cause tools/mkimage.sh to fail loudly.
    _dummy_src=""
    for _cand in \
        "${EDEN_SYSROOT}/usr/lib/liblzma.5.dylib" \
        "${EDEN_SYSROOT}/usr/lib/libz.1.dylib" \
        "${EDEN_SYSROOT}/usr/lib/libSystem.B.dylib"; do
        if [ -f "$_cand" ]; then
            _dummy_src="$_cand"
            break
        fi
    done
    if [ -z "$_dummy_src" ]; then
        check_emit "mkimage_reject_missing_nsarray_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
        return 1
    fi

    _bad_root="$GATE_OUT/mkimage-bad-root-${EDEN_ARCH}"
    rm -rf "$_bad_root"
    mkdir -p "$_bad_root/System/Library/Frameworks/CoreFoundation.framework/Versions/A"
    cp "$_dummy_src" "$_bad_root/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"

    _mk_log="$GATE_OUT/mkimage-neg-${EDEN_ARCH}.log"
    if sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mk_arch" --root "$_bad_root" --dry-run >"$_mk_log" 2>&1; then
        check_emit "mkimage_reject_missing_nsarray_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
    else
        if grep -q '_OBJC_CLASS_\$_NSArray' "$_mk_log"; then
            check_emit "mkimage_reject_missing_nsarray_${EDEN_ARCH}" "1"
        else
            cat "$_mk_log" >&2
            check_emit "mkimage_reject_missing_nsarray_${EDEN_ARCH}" "0"
            FAILS=$((FAILS + 1))
        fi
    fi
    rm -rf "$_bad_root"
}

check_host_reference

if [ "$GATE_HOST_ONLY" -eq 0 ]; then
    for _a in $GATE_ARCHES; do
        check_arch_cf "$_a"
        if [ "${CF_SKIP_MKIMAGE_NEG:-0}" != "1" ]; then
            check_mkimage_assertion "$_a"
        fi
    done
fi

check_emit "fails" "$FAILS"
if [ "$FAILS" -ne 0 ]; then
    gate_die "COREFOUNDATION-objc-class-reexports failed (FAILS=$FAILS)"
fi
echo "PASS: HB-COREFOUNDATION-objc-class-reexports-gate (FAILS=0)"
exit 0
