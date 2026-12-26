#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-swift-appkit-overlay.sh: Reproducible dual-arch (arm64 + amd64) standalone builder/stager
# for EdenOS /usr/lib/swift/libswiftAppKit.dylib (AppKit Swift overlay + AppKit.framework re-export).
#
# Usage:
#   sh tools/build-swift-appkit-overlay.sh [--arch arm64|amd64|both]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK="${SDK:-$(eden_find_sdk)}"
SWIFTC_BIN="${SWIFTC_BIN:-$(eden_find_swiftc)}"
HOST_CLANG=$(eden_find_host_clang)
SRC_DIR="$ROOT/Libraries/SwiftOverlays/AppKit"

[ -f "$SRC_DIR/AppKit.swift" ] || { echo "FAIL: missing $SRC_DIR/AppKit.swift" >&2; exit 1; }
[ -f "$SRC_DIR/AppKitAttributesAndResources.swift" ] || { echo "FAIL: missing $SRC_DIR/AppKitAttributesAndResources.swift" >&2; exit 1; }
[ -f "$SRC_DIR/appkit_force_load.c" ] || { echo "FAIL: missing $SRC_DIR/appkit_force_load.c" >&2; exit 1; }

acquire_lock() {
    _i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        _i=$((_i + 1))
        if [ "$_i" -gt 120 ]; then
            echo "FAIL: timeout waiting for buildlock $LOCK" >&2
            exit 1
        fi
        sleep 1
    done
}

release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
}

rewrite_swift_deps() {
    _dylib="$1"
    for _dep in \
        libswiftCore.dylib \
        libswiftDarwin.dylib \
        libswiftDispatch.dylib \
        libswiftObjectiveC.dylib \
        libswiftCoreGraphics.dylib \
        libswiftCoreFoundation.dylib \
        libswiftFoundation.dylib \
        libswiftAppKit.dylib \
        libswift_Concurrency.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftos.dylib
    do
        install_name_tool -change "@rpath/$_dep" "/usr/lib/swift/$_dep" "$_dylib" 2>/dev/null || true
    done
    codesign -f -s - "$_dylib" 2>/dev/null || true
}

verify_dylib() {
    _dylib="$1"
    _expected_arch="$2"
    _expected_id="$3"
    _verify_arch="$_expected_arch"
    if [ "$_verify_arch" = "x86_64" ]; then
        _verify_arch="amd64"
    fi

    _got_arch=$(lipo -archs "$_dylib")
    [ "$_got_arch" = "$_expected_arch" ] || { echo "FAIL: $_dylib arch=$_got_arch != $_expected_arch" >&2; exit 1; }
    _got_id=$(otool -D "$_dylib" | tail -n +2 | head -n 1)
    [ "$_got_id" = "$_expected_id" ] || { echo "FAIL: $_dylib id=$_got_id != $_expected_id" >&2; exit 1; }
    if otool -L "$_dylib" | grep -q '@rpath/'; then
        echo "FAIL: $_dylib has forbidden @rpath dependency:" >&2
        otool -L "$_dylib" >&2
        exit 1
    fi
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_verify_arch" "$_dylib"
}

verify_exports() {
    _arch="$1"
    _dylib="$2"
    _has_dts="${3:-1}"
    _audit_json="$BUILD/app-corpus/audit-${_arch}/coteditor.json"
    if [ ! -f "$_audit_json" ]; then
        _audit_json="$BUILD/app-corpus/audit-arm64/coteditor.json"
    fi

    if otool -l "$_dylib" | awk '/cmd LC_REEXPORT_DYLIB/{f=1; next} /cmd /{f=0} f && /name \/System\/Library\/Frameworks\/AppKit\.framework\/Versions\/C\/AppKit/{found=1; exit} END{exit !found}'; then
        echo "FAIL: [$_arch] libswiftAppKit.dylib must NOT LC_REEXPORT_DYLIB AppKit.framework (would create a dyld cycle with AppKit)" >&2
        exit 1
    fi
    if ! otool -l "$_dylib" | awk '/cmd LC_LOAD_DYLIB/{f=1; next} /cmd /{f=0} f && /name \/System\/Library\/Frameworks\/AppKit\.framework\/Versions\/C\/AppKit/{found=1; exit} END{exit !found}'; then
        echo "FAIL: [$_arch] libswiftAppKit.dylib missing LC_LOAD_DYLIB to AppKit.framework" >&2
        exit 1
    fi

    python3 - "$_arch" "$_dylib" "$_audit_json" "$_has_dts" <<'PY'
import json, os, subprocess, sys

arch, dylib, audit_json, has_dts = sys.argv[1:5]
out = subprocess.check_output(["nm", "-gU", dylib], text=True)
defined = set()
for line in out.splitlines():
    parts = line.split()
    if len(parts) >= 3 and parts[1] in ("T", "D", "S", "B", "R", "I"):
        defined.add(parts[2])

required_core = [
    "_$s6AppKit17NSApplicationMainys5Int32VAD_SpySpys4Int8VGSgGtF",
    "_$sSo7NSSoundC6AppKitE4beepyyFZ",
    "_$sSo10NSMenuItemC6AppKitE13sectionHeader5titleABSS_tFZ",
    "_$s6AppKit01_abB23NumericRawRepresentablePAAE1poiyxx_0D5ValueQztFZ",
    "_$sSo16NSLayoutPrioritya6AppKit01_cdD23NumericRawRepresentableACMc",
    "_$sSo7NSEventC6AppKitE10specialKeyAbCE07SpecialE0VSgvg",
    "_$sSo7NSEventC6AppKitE10SpecialKeyVMa",
    "_$sSo7NSEventC6AppKitE10SpecialKeyVMn",
    "_$sSo7NSEventC6AppKitE10SpecialKeyVSHACMc",
    "_$sSo7NSEventC6AppKitE10SpecialKeyVSQACMc",
    "_$sSo7NSEventC6AppKitE10SpecialKeyV8rawValueAESi_tcfC",
    "_$sSo7NSEventC6AppKitE10SpecialKeyV8rawValueSivg",
    "_$sSo7NSEventC6AppKitE10SpecialKeyV13unicodeScalars7UnicodeO0G0Vvg",
]

if has_dts == "1":
    required_core += [
        "_$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesVMn",
        "_$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015ForegroundColorB0OAA19AttributedStringKeyADMc",
        "_$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015BackgroundColorB0OAA19AttributedStringKeyADMc",
        "_$s10Foundation22AttributeDynamicLookupO6AppKitE13dynamicMemberxs7KeyPathCyAA0B6ScopesOADE0eF10AttributesVxG_tcAA016AttributedStringI0Rzluig",
        "_$sSo7NSColorC6AppKitE8resourceAB21DeveloperToolsSupport13ColorResourceV_tcfC",
        "_$sSo7NSImageC6AppKitE8resourceAB21DeveloperToolsSupport13ImageResourceV_tcfC",
    ]

if has_dts == "1" and os.path.isfile(audit_json):
    with open(audit_json) as f:
        d = json.load(f)
    audit_syms = [
        s for s in d.get("missing_by_library", {}).get("AppKit", [])
        if s.startswith("_$s")
    ]
else:
    audit_syms = []

target = sorted(set(required_core) | set(audit_syms))
missing = [s for s in target if s not in defined]
if missing:
    print(f"FAIL: [{arch}] libswiftAppKit.dylib missing {len(missing)}/{len(target)} symbols:", file=sys.stderr)
    for m in missing[:20]:
        print(f"  MISSING: {m}", file=sys.stderr)
    sys.exit(1)
print(f"EXPORT-CHECK-PASS [{arch}] {len(target)}/{len(target)} Swift AppKit symbols exported")
PY
}

build_arch() {
    _arch="$1"
    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        _sysroot="$EDEN_SYSROOT"
    else
        _sysroot="$BUILD/sysroot-$_arch"
    fi
    _objdir="$BUILD/obj-swift-appkit-$_arch"
    if [ "$_arch" = "arm64" ]; then
        _slice_arch="arm64"
        _target="arm64-apple-macos15.0"
        _cc_extra=""
        _swift_extra=""
    else
        _slice_arch="x86_64"
        _target="x86_64-apple-macos15.0"
        _cc_extra="-mno-avx -mno-avx2 -mno-fma"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    _swift_sys="$_sysroot/usr/lib/swift"
    _appkit_fw="$_sysroot/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    _eden_fdn_fw="$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _dts_fw="$_sysroot/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/DeveloperToolsSupport"

    [ -d "$_swift_sys" ] || { echo "FAIL: missing $_swift_sys" >&2; exit 1; }
    [ -f "$_appkit_fw" ] || { echo "FAIL: missing $_appkit_fw" >&2; exit 1; }
    [ -f "$_eden_fdn_fw" ] || { echo "FAIL: missing $_eden_fdn_fw" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCore.dylib" >&2; exit 1; }
    _has_dts=0
    if [ -f "$_dts_fw" ]; then
        _has_dts=1
    fi

    mkdir -p "$_objdir"
    echo "==> [build-swift-appkit-overlay][$_arch] Building libswiftAppKit.dylib ($_target, dts=$_has_dts)"

    # shellcheck disable=SC2086
    "$HOST_CLANG" -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $_cc_extra \
        -c "$SRC_DIR/appkit_force_load.c" -o "$_objdir/appkit_force_load.o"

    if [ "$_has_dts" -eq 1 ]; then
        # shellcheck disable=SC2086
        "$SWIFTC_BIN" -O -whole-module-optimization -parse-as-library -enable-library-evolution \
            -module-name AppKit -import-underlying-module \
            -target "$_target" -sdk "$SDK" $_swift_extra \
            -emit-object -o "$_objdir/AppKit.o" \
            "$SRC_DIR/AppKit.swift" \
            "$SRC_DIR/AppKitAttributesAndResources.swift"

        "$HOST_CLANG" -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
            -install_name /usr/lib/swift/libswiftAppKit.dylib \
            -current_version 2685.10.108 -compatibility_version 1.0.0 \
            -Wl,-adhoc_codesign \
            "$_appkit_fw" \
            "$_objdir/AppKit.o" "$_objdir/appkit_force_load.o" \
            "$_swift_sys/libswiftCore.dylib" \
            "$_swift_sys/libswiftObjectiveC.dylib" \
            "$_swift_sys/libswiftCoreFoundation.dylib" \
            "$_swift_sys/libswiftCoreGraphics.dylib" \
            "$_swift_sys/libswiftFoundation.dylib" \
            "$_eden_fdn_fw" \
            "$_dts_fw" \
            -lobjc -lSystem \
            -o "$_objdir/libswiftAppKit.dylib"
    else
        # shellcheck disable=SC2086
        "$SWIFTC_BIN" -O -parse-as-library -enable-library-evolution \
            -module-name AppKit -import-underlying-module \
            -target "$_target" -sdk "$SDK" $_swift_extra \
            -c "$SRC_DIR/AppKit.swift" -o "$_objdir/AppKit.o"

        "$HOST_CLANG" -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
            -install_name /usr/lib/swift/libswiftAppKit.dylib \
            -current_version 2685.10.108 -compatibility_version 1.0.0 \
            -Wl,-adhoc_codesign \
            "$_appkit_fw" \
            "$_objdir/AppKit.o" "$_objdir/appkit_force_load.o" \
            "$_swift_sys/libswiftCore.dylib" \
            "$_swift_sys/libswiftObjectiveC.dylib" \
            "$_swift_sys/libswiftCoreFoundation.dylib" \
            "$_swift_sys/libswiftCoreGraphics.dylib" \
            "$_swift_sys/libswiftFoundation.dylib" \
            "$_eden_fdn_fw" \
            -lobjc -lSystem \
            -o "$_objdir/libswiftAppKit.dylib"
    fi

    rewrite_swift_deps "$_objdir/libswiftAppKit.dylib"
    verify_dylib "$_objdir/libswiftAppKit.dylib" "$_slice_arch" "/usr/lib/swift/libswiftAppKit.dylib"
    verify_exports "$_arch" "$_objdir/libswiftAppKit.dylib" "$_has_dts"

    echo "==> [build-swift-appkit-overlay][$_arch] Staging into $_swift_sys"
    acquire_lock
    trap release_lock EXIT
    cp -f "$_objdir/libswiftAppKit.dylib" "$_swift_sys/libswiftAppKit.dylib"
    release_lock
    trap - EXIT

    echo "BUILD-SWIFT-APPKIT-OVERLAY-PASS [$_arch]"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-SWIFT-APPKIT-OVERLAY-ALL-PASS arches=arm64,amd64"
        ;;
esac
