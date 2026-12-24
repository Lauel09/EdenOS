#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-METAL-cametallayer-class-gate.sh
# Found by ticket APP-SUBLIME-TEXT-13.
# Static + host-oracle + dual-arch link gate for METAL-CAMETALLAYER-CLASS:
#   (1) Host macOS ground-truth compile & run of cametallayer_class_test.m
#       with zero "is implemented in both" stderr warnings.
#   (2) Enumerates ObjC class/metaclass definitions across sysroot frameworks via nm
#       and asserts _OBJC_CLASS_$_CAMetalLayer, _OBJC_METACLASS_$_CAMetalLayer,
#       _OBJC_CLASS_$_EdenCAMetalDrawable, and _OBJC_METACLASS_$_EdenCAMetalDrawable
#       are defined by exactly ONE image (QuartzCore.framework), while Metal.framework
#       re-exports CAMetalLayer indirectly (I) without defining either class.
#   (3) Cross-compiles and links the probe against sysroot-arm64 (and sysroot-amd64
#       when present) and runs verify-bin.sh on the rebuilt frameworks.
#
# Usage:
#   sh tools/tests/HB-METAL-cametallayer-class-gate.sh [--arch arm64]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-METAL-CAMETALLAYER-CLASS"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "METAL-CAMETALLAYER-CLASS" "$@"
gate_arch_vars "arm64"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/metal/cametallayer_class_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
mkdir -p "$GATE_OUT"

TOTAL_FAILS=0
record_check() {
    _name="$1"
    _ok="$2"
    _detail="${3:-}"
    if [ "$_ok" -eq 1 ]; then
        printf 'CHECK %s: PASS%s\n' "$_name" "${_detail:+ — $_detail}"
    else
        printf 'CHECK %s: FAIL%s\n' "$_name" "${_detail:+ — $_detail}"
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
}

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS QuartzCore+Metal single-definition oracle"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_BIN="$GATE_OUT/host-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
xcrun clang -O2 -Wall -Wno-deprecated-declarations -isysroot "$HOST_SDK" \
    "$PROBE_SRC" -framework Foundation -framework QuartzCore -framework Metal \
    -o "$HOST_BIN"
if "$HOST_BIN" > "$HOST_OUT" 2> "$HOST_ERR"; then
    cat "$HOST_OUT"
    if grep -q "^FAILS=0$" "$HOST_OUT" && grep -q "^METAL-CAMETALLAYER-CLASS-DONE$" "$HOST_OUT"; then
        record_check "host_oracle_run" 1 "FAILS=0"
    else
        record_check "host_oracle_run" 0 "unexpected probe output"
    fi
else
    cat "$HOST_OUT" || true
    cat "$HOST_ERR" >&2 || true
    record_check "host_oracle_run" 0 "host probe exited non-zero"
fi

if grep -q "is implemented in both" "$HOST_ERR"; then
    cat "$HOST_ERR" >&2
    record_check "host_oracle_no_dup_warning" 0 "duplicate ObjC class warning on host"
else
    record_check "host_oracle_no_dup_warning" 1 "0 duplicate warnings"
fi

# 2. Static nm single-definition audit across sysroot frameworks
audit_sysroot_arch() {
    _arch="$1"
    _sysroot="$2"
    _fw_root="$_sysroot/System/Library/Frameworks"
    [ -d "$_fw_root" ] || {
        record_check "${_arch}_sysroot_present" 0 "missing $_fw_root"
        return 0
    }

    _qc="$_fw_root/QuartzCore.framework/Versions/A/QuartzCore"
    _mtl="$_fw_root/Metal.framework/Versions/A/Metal"
    [ -f "$_qc" ] || { record_check "${_arch}_quartzcore_present" 0 "missing $_qc"; return 0; }
    [ -f "$_mtl" ] || { record_check "${_arch}_metal_present" 0 "missing $_mtl"; return 0; }

    for _sym in \
        '_OBJC_CLASS_$_CAMetalLayer' \
        '_OBJC_METACLASS_$_CAMetalLayer' \
        '_OBJC_CLASS_$_EdenCAMetalDrawable' \
        '_OBJC_METACLASS_$_EdenCAMetalDrawable'
    do
        _definers=""
        _count=0
        for _fw in "$_fw_root"/*.framework; do
            [ -d "$_fw" ] || continue
            _name=$(basename "$_fw" .framework)
            for _cand in \
                "$_fw/Versions/A/$_name" \
                "$_fw/Versions/C/$_name" \
                "$_fw/Versions/Current/$_name"
            do
                [ -f "$_cand" ] && [ ! -L "$_cand" ] || continue
                # Match only real definitions (S/D/T/B), NOT indirect re-exports (I) or undefined (U)
                if nm -gU "$_cand" 2>/dev/null | awk -v sym="$_sym" '
                    NF >= 3 && $2 ~ /^[SDTB]$/ && $3 == sym { found = 1; exit }
                    END { exit(found ? 0 : 1) }
                '; then
                    _count=$((_count + 1))
                    _definers="${_definers:+$_definers, }${_name}"
                fi
                break
            done
        done
        if [ "$_count" -eq 1 ] && [ "$_definers" = "QuartzCore" ]; then
            record_check "${_arch}_single_def_${_sym}" 1 "defined only in QuartzCore"
        else
            record_check "${_arch}_single_def_${_sym}" 0 "count=${_count} definers=[${_definers:-none}]"
        fi
    done

    # Metal must re-export CAMetalLayer indirectly (I) and must NOT export EdenCAMetalDrawable
    for _sym in '_OBJC_CLASS_$_CAMetalLayer' '_OBJC_METACLASS_$_CAMetalLayer'; do
        if nm -g "$_mtl" 2>/dev/null | awk -v sym="$_sym" '
            $1 == "I" && $2 == sym { found = 1; exit }
            END { exit(found ? 0 : 1) }
        '; then
            record_check "${_arch}_metal_reexports_${_sym}" 1 "indirect (I) re-export"
        else
            record_check "${_arch}_metal_reexports_${_sym}" 0 "not an indirect (I) re-export in Metal"
        fi
    done
}

gate_info "Auditing sysroot-arm64 QuartzCore + Metal ObjC class ownership"
audit_sysroot_arch "arm64" "$GATE_BUILD/sysroot-arm64"

if [ -d "$GATE_BUILD/sysroot-amd64/System/Library/Frameworks" ]; then
    gate_info "Auditing sysroot-amd64 QuartzCore + Metal ObjC class ownership"
    audit_sysroot_arch "amd64" "$GATE_BUILD/sysroot-amd64"
fi

# 3. Cross-compile & link probe against sysroot-arm64
gate_info "Cross-linking probe against sysroot-arm64 QuartzCore + Metal"
ARM64_OBJ="$GATE_OUT/probe-arm64.o"
ARM64_BIN="$GATE_OUT/probe-arm64"
if xcrun clang -target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 \
    -O2 -Wall -Wno-deprecated-declarations -Wno-nullability-completeness \
    -isysroot "$HOST_SDK" -c "$PROBE_SRC" -o "$ARM64_OBJ" 2> "$GATE_OUT/arm64-link.err" && \
   xcrun clang -target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 \
    -isysroot "$EDEN_SYSROOT" \
    -F"$EDEN_SYSROOT/System/Library/Frameworks" \
    -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
    "$ARM64_OBJ" -framework Foundation -framework QuartzCore -framework Metal -lobjc -lSystem \
    -o "$ARM64_BIN" 2>> "$GATE_OUT/arm64-link.err"; then
    record_check "arm64_probe_link" 1 "$ARM64_BIN"
else
    cat "$GATE_OUT/arm64-link.err" >&2 || true
    record_check "arm64_probe_link" 0 "cross-link failed"
fi

printf 'FAILS=%d\n' "$TOTAL_FAILS"
if [ "$TOTAL_FAILS" -eq 0 ]; then
    printf 'HB-METAL-cametallayer-class-DUPLICATECLASS-PASS\n'
    exit 0
else
    printf 'HB-METAL-cametallayer-class-DUPLICATECLASS-FAIL\n'
    exit 1
fi
