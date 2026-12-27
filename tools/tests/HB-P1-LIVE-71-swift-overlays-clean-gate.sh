#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-71-swift-overlays-clean-gate.sh: Tier-0 host clean-build verification gate
# for P1-LIVE-71 Slice 1 (Swift overlays & FoundationEssentials clean-clone buildability).
#
# Proves:
#   1. sh -n + macbuild-audit.py --host-portability pass on both overlay scripts & this gate.
#   2. Zero reads from untracked swift-src/{overlay-src,build-overlays-*,build-foundation-*}.
#   3. Imported handmade Foundation bridge sources exist in Libraries/SwiftOverlays/Foundation/
#      with verified SPDX-License-Identifier headers.
#   4. A clean isolated EDEN_BUILD_DIR (empty overlay output dir, no overlay-src/, no
#      pre-generated fe_files.rsp, no prebuilt FoundationEssentials.o) builds the base
#      Swift overlays + Foundation.framework + libswiftFoundation.dylib in one-way order,
#      and standalone build-swift-foundation-overlay.sh also succeeds cleanly.
#   5. Dual-arch verify-bin.sh passes on arm64 and amd64 sysroots (0 leaks, 0 AVX).

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
REAL_BUILD="${EDEN_BUILD_DIR:-${BUILD_ROOT:-$PARENT/build}}"
. "$ROOT/tools/lib/combine-guard.sh"

FAILS=0
PASSES=0

ok() {
    PASSES=$((PASSES + 1))
    echo "  PASS: $1"
}

fail() {
    FAILS=$((FAILS + 1))
    echo "  FAIL: $1" >&2
}

echo "=== HB-P1-LIVE-71 Swift Overlays Clean-Build Gate ==="

# 1. Syntax & host-portability audit
for _sc in \
    tools/build-swift-foundation-overlay.sh \
    tools/build-swift-overlays.sh \
    tools/tests/HB-P1-LIVE-71-swift-overlays-clean-gate.sh
do
    if sh -n "$ROOT/$_sc"; then
        ok "sh -n $_sc"
    else
        fail "sh -n $_sc"
    fi
    if python3 "$ROOT/tools/macbuild-audit.py" --host-portability --path "$ROOT/$_sc" >/dev/null 2>&1; then
        ok "macbuild-audit --host-portability $_sc"
    else
        python3 "$ROOT/tools/macbuild-audit.py" --host-portability --path "$ROOT/$_sc" >&2 || true
        fail "macbuild-audit --host-portability $_sc"
    fi
done

# 2. Static check: zero untracked swift-src/{overlay-src,build-overlays-*,build-foundation-*} dependencies
for _sc in tools/build-swift-foundation-overlay.sh tools/build-swift-overlays.sh; do
    if grep -nE 'overlay-src|build-overlays-|build-foundation-' "$ROOT/$_sc" >/dev/null 2>&1; then
        grep -nE 'overlay-src|build-overlays-|build-foundation-' "$ROOT/$_sc" >&2 || true
        fail "$_sc still references untracked swift-src overlay/build dirs"
    else
        ok "$_sc has zero untracked swift-src overlay/build refs"
    fi
done

# 3. Verify imported Foundation bridge sources exist in-tree with SPDX headers
for _src in \
    Libraries/SwiftOverlays/Foundation/EdenFoundationBridge.swift \
    Libraries/SwiftOverlays/Foundation/EdenFoundationBridgeExtra.swift \
    Libraries/SwiftOverlays/Foundation/FoundationBridgeObjC.m \
    Libraries/SwiftOverlays/Foundation/overlay_markers.c
do
    if [ -f "$ROOT/$_src" ] && head -n 3 "$ROOT/$_src" | grep -q 'SPDX-License-Identifier: MPL-2.0'; then
        ok "in-tree SPDX MPL-2.0: $_src"
    else
        fail "missing or untagged SPDX header: $_src"
    fi
done

# 4. Isolated clean-dir build test (empty overlay output dir, zero prebuilt .o / fe_files.rsp / overlay-src)
TMP_BUILD=$(mktemp -d "${TMPDIR:-/tmp}/eden-p1-live71-clean.XXXXXX")
cleanup() {
    rm -rf "$TMP_BUILD"
}
trap cleanup EXIT INT TERM

REAL_SF="$REAL_BUILD/swift-src/swift-foundation"
if [ ! -d "$REAL_SF/Sources/FoundationEssentials" ] && \
   [ -n "${EDEN_SWIFT_FOUNDATION_SRC:-}" ] && \
   [ -d "${EDEN_SWIFT_FOUNDATION_SRC}/Sources/FoundationEssentials" ]; then
    REAL_SF="$EDEN_SWIFT_FOUNDATION_SRC"
fi
REAL_SYS_ARM64="$REAL_BUILD/sysroot-arm64"
REAL_DEV="$REAL_BUILD/Developer"

if [ ! -d "$REAL_SF/Sources/FoundationEssentials" ]; then
    fail "missing $REAL_SF/Sources/FoundationEssentials"
elif [ ! -d "$REAL_SYS_ARM64/usr/lib/swift" ]; then
    fail "missing $REAL_SYS_ARM64/usr/lib/swift"
else
    mkdir -p "$TMP_BUILD/swift-src" \
        "$TMP_BUILD/sysroot-arm64/usr/lib/swift" \
        "$TMP_BUILD/sysroot-arm64/System/Library/Frameworks" \
        "$TMP_BUILD/sysroot-arm64/System/Library/PrivateFrameworks"

    # Provide ONLY upstream swift-foundation (no overlay-src, no build-overlays-*, no build-foundation-*)
    ln -sfn "$REAL_SF" "$TMP_BUILD/swift-src/swift-foundation"
    if [ -d "$REAL_DEV" ]; then
        ln -sfn "$REAL_DEV" "$TMP_BUILD/Developer"
    fi

    # Symlink usr/ entries except usr/lib; inside usr/lib symlink everything except swift/
    for _u in "$REAL_SYS_ARM64/usr/"*; do
        [ -e "$_u" ] || continue
        _b=$(basename "$_u")
        [ "$_b" = "lib" ] && continue
        ln -sfn "$_u" "$TMP_BUILD/sysroot-arm64/usr/$_b"
    done
    for _l in "$REAL_SYS_ARM64/usr/lib/"*; do
        [ -e "$_l" ] || continue
        _b=$(basename "$_l")
        [ "$_b" = "swift" ] && continue
        ln -sfn "$_l" "$TMP_BUILD/sysroot-arm64/usr/lib/$_b"
    done

    # Seed ONLY the 4 pre-overlay Swift stdlib/core dylibs (empty overlay output dir)
    for _core in \
        libswiftCore.dylib \
        libswift_errno.dylib \
        libswift_StringProcessing.dylib \
        libswift_Concurrency.dylib
    do
        if [ -f "$REAL_SYS_ARM64/usr/lib/swift/$_core" ]; then
            cp -f "$REAL_SYS_ARM64/usr/lib/swift/$_core" "$TMP_BUILD/sysroot-arm64/usr/lib/swift/$_core"
        fi
    done

    # Symlink PrivateFrameworks and Frameworks except Foundation.framework (copied writable)
    for _pfw in "$REAL_SYS_ARM64/System/Library/PrivateFrameworks/"*; do
        [ -e "$_pfw" ] || continue
        ln -sfn "$_pfw" "$TMP_BUILD/sysroot-arm64/System/Library/PrivateFrameworks/$(basename "$_pfw")"
    done
    for _fw in "$REAL_SYS_ARM64/System/Library/Frameworks/"*; do
        [ -e "$_fw" ] || continue
        _b=$(basename "$_fw")
        if [ "$_b" = "Foundation.framework" ]; then
            cp -R "$_fw" "$TMP_BUILD/sysroot-arm64/System/Library/Frameworks/Foundation.framework"
        else
            ln -sfn "$_fw" "$TMP_BUILD/sysroot-arm64/System/Library/Frameworks/$_b"
        fi
    done

    # Create an isolated EDEN_SDKROOT wrapper so relinking never touches $REAL_BUILD
    BASE_SDK=""
    for _cand in \
        "$REAL_DEV/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
        "$REAL_BUILD/sdk-edenos-arm64"
    do
        if [ -d "$_cand/usr/include" ]; then
            BASE_SDK="$_cand"
            break
        fi
    done
    CLEAN_SDK="$TMP_BUILD/eden-sdk-arm64"
    mkdir -p "$CLEAN_SDK/System/Library/Frameworks" "$CLEAN_SDK/usr"
    if [ -n "$BASE_SDK" ]; then
        ln -sfn "$BASE_SDK/usr/include" "$CLEAN_SDK/usr/include"
        [ -e "$BASE_SDK/usr/local" ] && ln -sfn "$BASE_SDK/usr/local" "$CLEAN_SDK/usr/local"
        ln -sfn "$TMP_BUILD/sysroot-arm64/usr/lib" "$CLEAN_SDK/usr/lib"
        for _fw in "$TMP_BUILD/sysroot-arm64/System/Library/Frameworks/"*.framework; do
            [ -e "$_fw" ] || continue
            ln -sfn "$_fw" "$CLEAN_SDK/System/Library/Frameworks/$(basename "$_fw")"
        done
        if [ -d "$BASE_SDK/System/Library/Frameworks/System.framework" ] && [ ! -e "$CLEAN_SDK/System/Library/Frameworks/System.framework" ]; then
            ln -sfn "$BASE_SDK/System/Library/Frameworks/System.framework" "$CLEAN_SDK/System/Library/Frameworks/System.framework"
        fi
    fi

    echo "==> Running clean-dir build-swift-overlays.sh --base-only --arch arm64 in $TMP_BUILD"
    if EDEN_BUILD_DIR="$TMP_BUILD" \
       BUILD_ROOT="$TMP_BUILD" \
       EDEN_SDKROOT="$CLEAN_SDK" \
       EDEN_BUILDLOCK="$TMP_BUILD/buildlock" \
       EDEN_OFFLINE=1 \
       sh "$ROOT/tools/build-swift-overlays.sh" --base-only --arch arm64; then
        ok "clean-dir build-swift-overlays.sh --base-only --arch arm64"
    else
        fail "clean-dir build-swift-overlays.sh --base-only --arch arm64"
    fi

    # Verify standalone build-swift-foundation-overlay.sh also succeeds cleanly one-way
    echo "==> Running clean-dir standalone build-swift-foundation-overlay.sh --arch arm64"
    if EDEN_BUILD_DIR="$TMP_BUILD" \
       BUILD_ROOT="$TMP_BUILD" \
       EDEN_SDKROOT="$CLEAN_SDK" \
       EDEN_BUILDLOCK="$TMP_BUILD/buildlock" \
       EDEN_OFFLINE=1 \
       sh "$ROOT/tools/build-swift-foundation-overlay.sh" --arch arm64; then
        ok "clean-dir standalone build-swift-foundation-overlay.sh --arch arm64"
    else
        fail "clean-dir standalone build-swift-foundation-overlay.sh --arch arm64"
    fi

    # Verify dynamically generated fe_files.rsp and compiled objects in obj-arm64/swift-foundation/
    _obj="$TMP_BUILD/obj-arm64/swift-foundation"
    for _art in fe_files.rsp Codable_nocombine.swift FoundationEssentials.o FoundationBridgeObjC.o overlay_markers.o EdenFoundationBridgeExtra.o; do
        if [ -f "$_obj/$_art" ]; then
            ok "clean-dir generated $_art"
        else
            fail "clean-dir missing $_obj/$_art"
        fi
    done
    if grep -qE 'overlay-src|build-overlays-|build-foundation-' "$_obj/fe_files.rsp" 2>/dev/null; then
        fail "generated fe_files.rsp contains stale untracked paths"
    else
        ok "generated fe_files.rsp clean of untracked paths"
    fi

    # Verify clean-dir outputs with verify-bin.sh (base clean-graph scope; desktop
    # Layer C overlays need a full desktop sysroot and are built by eden-swift-overlays)
    if sh "$ROOT/tools/fleet/verify-bin.sh" arm64 \
        "$TMP_BUILD/sysroot-arm64/usr/lib/swift/libswiftFoundation.dylib" \
        "$TMP_BUILD/sysroot-arm64/usr/lib/swift/libswiftCoreFoundation.dylib"; then
        ok "clean-dir arm64 verify-bin.sh (libswiftFoundation + libswiftCoreFoundation)"
    else
        fail "clean-dir arm64 verify-bin.sh"
    fi
fi

# 5. Staged Combine must be the real framework, never the temporary Foundation link stub,
#    with negative tests for the guard and cold-build-gate.sh.
for _arch in arm64 amd64; do
    _combine="$REAL_BUILD/sysroot-$_arch/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
    if eden_assert_combine_not_stub "$_combine" "clean-gate $_arch"; then
        ok "staged Combine is real (not stub) [$_arch]"
    else
        fail "staged Combine is real (not stub) [$_arch]"
    fi
done
_neg_stub="$TMP_BUILD/fake-combine-stub.dylib"
cat > "$TMP_BUILD/fake-combine-stub.c" <<'EOF'
void _eden_combine_link_stub(void) {}
EOF
if clang -arch arm64 -dynamiclib -o "$_neg_stub" "$TMP_BUILD/fake-combine-stub.c" 2>/dev/null; then
    if eden_assert_combine_not_stub "$_neg_stub" "negative" >/dev/null 2>&1; then
        fail "negative test: Combine stub guard accepted a stub"
    else
        ok "negative test: Combine stub guard rejected a stub"
    fi
    if [ -d "$REAL_DEV" ]; then
        _neg_build="$TMP_BUILD/neg-build"
        mkdir -p "$_neg_build/sysroot-amd64/System/Library/Frameworks/Combine.framework/Versions/A"
        cp "$_neg_stub" "$_neg_build/sysroot-amd64/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
        ln -sfn "$REAL_DEV" "$_neg_build/Developer"
        _neg_out=$(EDEN_BUILD_DIR="$_neg_build" sh "$ROOT/tools/cold-build-gate.sh" --arch amd64 --check-only 2>&1 || true)
        case "$_neg_out" in
            *"temporary Foundation link stub"*) ok "negative test: cold-build-gate.sh rejected stub Combine" ;;
            *) fail "negative test: cold-build-gate.sh did not reject stub Combine: $_neg_out" ;;
        esac
    else
        fail "negative test: missing $REAL_DEV for cold-build-gate stub check"
    fi
else
    fail "negative test: could not build Combine stub fixture"
fi

# 6. Dual-arch verify-bin.sh on real sysroots (arm64 + amd64)
# The clean-graph sysroot stages the base Swift overlays; AppKit is a desktop
# Layer C overlay.  Verify AppKit when present, otherwise CoreFoundation.
for _arch in arm64 amd64; do
    _fdn="$REAL_BUILD/sysroot-$_arch/usr/lib/swift/libswiftFoundation.dylib"
    _extra="$REAL_BUILD/sysroot-$_arch/usr/lib/swift/libswiftAppKit.dylib"
    if [ ! -f "$_extra" ]; then
        _extra="$REAL_BUILD/sysroot-$_arch/usr/lib/swift/libswiftCoreFoundation.dylib"
    fi
    if [ -f "$_fdn" ] && [ -f "$_extra" ] && sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_fdn" "$_extra"; then
        ok "dual-arch verify-bin.sh [$_arch] ($(basename "$_extra"))"
    else
        fail "dual-arch verify-bin.sh [$_arch]"
    fi
done

echo "=== HB-P1-LIVE-71-CLEAN-GATE SUMMARY: PASSES=$PASSES FAILS=$FAILS ==="
[ "$FAILS" -eq 0 ] || exit 1
echo "HB-P1-LIVE-71-SWIFT-OVERLAYS-CLEAN-GATE-PASS"
