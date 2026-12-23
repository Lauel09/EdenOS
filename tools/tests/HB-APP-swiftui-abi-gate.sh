#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-swiftui-abi-gate.sh
# Differential parity & ABI gate for APP-ITERM2-COTEDITOR-SWIFTUI-ABI-1:
#   - Compiles app_swiftui_abi_test.swift against host macOS SwiftUI first
#   - Cross-compiles against EdenOS SwiftUI/SwiftUICore and runs arm64 HVF diff-oracle (FAILS=0)
#   - Verifies nm -gU exports _$s7SwiftUI... ABI symbols from SwiftUICore.framework
#   - Verifies reduced missing_by_library["SwiftUI"] counts for iterm2 & coteditor
#
# Usage:
#   sh tools/tests/HB-APP-swiftui-abi-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-SWIFTUI-ABI-probe}"
    OUT="/tmp/hb-app-swiftui-abi.out"
    ERR="/tmp/hb-app-swiftui-abi.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-SWIFTUI-ABI-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
        exit 1
    fi

    RC=0
    DYLD_SHARED_REGION=avoid "$PARITY_PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-SWIFTUI-ABI|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-SWIFTUI-ABI-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-SWIFTUI-ABI-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SWIFTUI-ABI-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SWIFTUI-ABI-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SWIFTUI-ABI"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SWIFTUI-ABI" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swiftui/app_swiftui_abi_test.swift"
HOST_BIN="$GATE_OUT/host-app-swiftui-abi-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
OAG_SRC="$GATE_ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
OC_INC="$GATE_ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
SUICORE_INC="$GATE_ROOT/Frameworks/SwiftUICore/EdenSwiftUICore/include"

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle (compile against real Apple SwiftUI first)
gate_info "Compiling & running host macOS SwiftUI differential oracle"
xcrun swiftc -O -parse-as-library -swift-version 5 -sdk "$HOST_SDK" \
    -framework SwiftUI -framework AppKit -framework Foundation -framework CoreGraphics -framework UniformTypeIdentifiers -framework CoreTransferable -framework DeveloperToolsSupport \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-SWIFTUI-ABI-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
gate_info "Host macOS SwiftUI oracle PASS ($(grep '^CHECKS=' "$HOST_OUT"))"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

check_abi_exports() {
    _arch="$1"
    _disp_bin="$EDEN_SYSROOT/usr/lib/swift/libswiftDispatch.dylib"
    _core_bin="$EDEN_SYSROOT/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"
    _ui_bin="$EDEN_SYSROOT/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"

    gate_verify_bin "$_arch" "$_disp_bin"
    gate_verify_bin "$_arch" "$_core_bin"
    gate_verify_bin "$_arch" "$_ui_bin"

    if ! nm -gU "$_disp_bin" | grep -qF ' _$s8Dispatch0A4TimeV8distance2toAA0aB8IntervalOAC_tF'; then
        echo "ABI-FAIL [$_arch]: libswiftDispatch missing DispatchTime.distance(to:)" >&2
        gate_die "[$_arch] libswiftDispatch ABI symbol export check failed"
    fi

    _missing=0
    for _sym in \
        '_$s4Body7SwiftUI4ViewPTl' \
        '_$s7SwiftUI4ViewMp' \
        '_$s7SwiftUI10EdgeInsetsVMn' \
        '_$s7SwiftUI10EdgeInsetsV4_allAC12CoreGraphics7CGFloatV_tcfC' \
        '_$s7SwiftUI17EnvironmentValuesVMn' \
        '_$s7SwiftUI17EnvironmentValuesV4fontAA4FontVSgvg' \
        '_$s7SwiftUI16RoundedRectangleVMa' \
        '_$s7SwiftUI17VerticalAlignmentV6centerACvgZ' \
        '_$s7SwiftUI18RoundedCornerStyleO10continuousyA2CmFWC' \
        '_$s7SwiftUI5ColorVAA10ShapeStyleAAMc' \
        '_$sxSg7SwiftUI4ViewA2bCRzlMc' \
        '_$s7SwiftUI11StrokeStyleVN' \
        '_$s7SwiftUI10_ShapeViewVMn' \
        '_$s7SwiftUI13_StrokedShapeVMn' \
        '_$s7SwiftUI13GeometryProxyV4sizeSo6CGSizeVvg' \
        '_$s7SwiftUI14GeometryReaderVyxGAA4ViewAAMc' \
        '_$s7SwiftUI19_ConditionalContentVyxq_GAA4ViewA2aERzAaER_rlMc' \
        '_$s7SwiftUI18LocalizedStringKeyV19stringInterpolationA2C0dG0V_tcfC' \
        '_$sSd7SwiftUI18_FormatSpecifiableAAWP' \
        '_$s7SwiftUI4TextV_9tableName6bundle7commentAcA18LocalizedStringKeyV_SSSgSo8NSBundleCSgs06StaticI0VSgtcfC' \
        '_$sSm7SwiftUISMRzrlE6remove9atOffsetsy10Foundation8IndexSetV_tF' \
        '_$s7SwiftUI17EnvironmentValuesV10imageScaleAA5ImageV0F0Ovg' \
        '_$s7SwiftUI17EnvironmentValuesV14truncationModeAA4TextV010TruncationF0Ovg' \
        '_$s7SwiftUI17EnvironmentValuesV22multilineTextAlignmentAA0fG0Ovg' \
        '_$s7SwiftUI17EnvironmentValuesV6locale10Foundation6LocaleVvg' \
        '_$s7SwiftUI4FontV6WeightV8semiboldAEvgZ' \
        '_$s7SwiftUI4FontV6custom_4sizeACSS_12CoreGraphics7CGFloatVtFZ' \
        '_$s7SwiftUI4FontV6system4size6weight6designAC12CoreGraphics7CGFloatV_AC6WeightVSgAC6DesignOSgtFZ' \
        '_$s7SwiftUI4FontVyACSo9CTFontRefacfC' \
        '_$s7SwiftUI4TextV15foregroundStyleyACxAA05ShapeE0RzlF' \
        '_$s7SwiftUI4TextV10fontWeightyAcA4FontV0E0VSgF' \
        '_$s7SwiftUI4TextV9textScale_9isEnabledA2C0E0V_SbtF' \
        '_$s7SwiftUI4ViewPAAE10fontWeightyQrAA4FontV0E0VSgF' \
        '_$s7SwiftUI4ViewPAAE9textScale_9isEnabledQrAA4TextV0E0V_SbtF' \
        '_$s7SwiftUI7BindingV11transactionyACyxGAA11TransactionVF' \
        '_$s7SwiftUI7BindingV13dynamicMemberACyqd__Gs15WritableKeyPathCyxqd__G_tcluig' \
        '_$s7SwiftUI7BindingV3get3setACyxGxyc_yx_AA11TransactionVtctcfC' \
        '_$s7SwiftUI7BindingV9animationyACyxGAA9AnimationVSgF' \
        '_$s7SwiftUI7BindingVAASMRzlEyACy7ElementQzG5IndexQzcig' \
        '_$s7SwiftUI7BindingVAAs12IdentifiableRzlE2id2IDQzvg' \
        '_$s7SwiftUI7BindingVyxGSkAASMRzSkRzlMc' \
        '_$s7SwiftUI7BindingVyxGs12IdentifiableAAsAERzlMc' \
        '_$s7SwiftUI5ColorV13RGBColorSpaceO10sRGBLinearyA2EmFWC' \
        '_$s7SwiftUI5ColorV13RGBColorSpaceO4sRGByA2EmFWC' \
        '_$s7SwiftUI5ColorV13RGBColorSpaceOMa' \
        '_$s7SwiftUI5ColorV3hue10saturation10brightness7opacityACSd_S3dtcfC' \
        '_$s7SwiftUI5ColorV_3red5green4blue7opacityA2C13RGBColorSpaceO_S4dtcfC' \
        '_$s7SwiftUI5ColorV_5white7opacityA2C13RGBColorSpaceO_S2dtcfC' \
        '_$s14AnimatableData7SwiftUI0A0PTl' \
        '_$s7SwiftUI10AnimatableMp' \
        '_$s7SwiftUI10AnimatableP05_makeC05value6inputsyAA11_GraphValueVyxGz_AA01_G6InputsVtFZTq' \
        '_$s7SwiftUI10AnimatableP0C4DataAC_AA16VectorArithmeticTn' \
        '_$s7SwiftUI10AnimatableP14animatableData0cE0QzvMTq' \
        '_$s7SwiftUI10AnimatableP14animatableData0cE0QzvgTq' \
        '_$s7SwiftUI10AnimatableP14animatableData0cE0QzvsTq' \
        '_$s7SwiftUI10AnimatablePA2A05EmptyC4DataV0cE0RtzrlE010animatableE0AEvM' \
        '_$s7SwiftUI10AnimatablePA2A05EmptyC4DataV0cE0RtzrlE05_makeC05value6inputsyAA11_GraphValueVyxGz_AA01_I6InputsVtFZ' \
        '_$s7SwiftUI19EmptyAnimatableDataVAA16VectorArithmeticAAMc' \
        '_$s7SwiftUI19EmptyAnimatableDataVMn' \
        '_$s7SwiftUI19EmptyAnimatableDataVN' \
        '_$s7SwiftUI5ShapeP12sizeThatFitsySo6CGSizeVAA16ProposedViewSizeVFTq' \
        '_$s7SwiftUI5ShapeP23layoutDirectionBehaviorAA06LayouteF0OvgTq' \
        '_$s7SwiftUI5ShapeP4path2inAA4PathVSo6CGRectV_tFTq' \
        '_$s7SwiftUI5ShapeP4roleAA0C4RoleOvgZTq' \
        '_$s7SwiftUI5ShapePAA10AnimatableTb' \
        '_$s7SwiftUI5ShapePAAE12sizeThatFitsySo6CGSizeVAA16ProposedViewSizeVF' \
        '_$s7SwiftUI5ShapePAAE13_makeViewList4view6inputsAA01_eF7OutputsVAA11_GraphValueVyxG_AA01_eF6InputsVtFZ' \
        '_$s7SwiftUI5ShapePAAE23layoutDirectionBehaviorAA06LayouteF0Ovg' \
        '_$s7SwiftUI5ShapePAAE4bodyAA01_C4ViewVyxAA15ForegroundStyleVGvg' \
        '_$s7SwiftUI5ShapePAAE4roleAA0C4RoleOvgZ' \
        '_$s7SwiftUI5ShapePAAE9_makeView4view6inputsAA01_E7OutputsVAA11_GraphValueVyxG_AA01_E6InputsVtFZ' \
        '_$s7SwiftUI22HierarchicalShapeStyleV7primaryACvgZ' \
        '_$s7SwiftUI22HierarchicalShapeStyleV8tertiaryACvgZ' \
        '_$s7SwiftUI22HierarchicalShapeStyleV9secondaryACvgZ' \
        '_$s7SwiftUI22HierarchicalShapeStyleVAA0dE0AAMc' \
        '_$s7SwiftUI22HierarchicalShapeStyleVMn' \
        '_$s7SwiftUI22HierarchicalShapeStyleVN' \
        '_$s5Cache7SwiftUI6LayoutPTl' \
        '_$s7SwiftUI11ViewSpacingV8distance2to5along12CoreGraphics7CGFloatVAC_AA4AxisOtF' \
        '_$s7SwiftUI11ViewSpacingVMa' \
        '_$s7SwiftUI11_LayoutRootVMa' \
        '_$s7SwiftUI11_LayoutRootVMn' \
        '_$s7SwiftUI11_LayoutRootVyACyxGxcfC' \
        '_$s7SwiftUI11_LayoutRootVyxGAA014_VariadicView_D0AAMc' \
        '_$s7SwiftUI11_LayoutRootVyxGAA014_VariadicView_fD0AAMc' \
        '_$s7SwiftUI13LayoutSubviewV12sizeThatFitsySo6CGSizeVAA16ProposedViewSizeVF' \
        '_$s7SwiftUI13LayoutSubviewV5place2at6anchor8proposalySo7CGPointV_AA9UnitPointVAA16ProposedViewSizeVtF' \
        '_$s7SwiftUI13LayoutSubviewV7spacingAA11ViewSpacingVvg' \
        '_$s7SwiftUI13LayoutSubviewVMa' \
        '_$s7SwiftUI13LayoutSubviewVMn' \
        '_$s7SwiftUI13_VariadicViewO4TreeVy_xq_GAA0D0A2A01_cd1_D4RootRzAaGR_rlMc' \
        '_$s7SwiftUI14LayoutSubviewsVMa' \
        '_$s7SwiftUI14LayoutSubviewsVMn' \
        '_$s7SwiftUI14LayoutSubviewsVSTAAMc' \
        '_$s7SwiftUI14LayoutSubviewsVSlAAMc' \
        '_$s7SwiftUI14LayoutSubviewsVyAA0C7SubviewVSicig' \
        '_$s7SwiftUI6LayoutP05_makeC4View4root6inputs4bodyAA01_E7OutputsVAA11_GraphValueVyxG_AA01_E6InputsVAA01_e4ListI0VAA01_J0V_ANtXEtFZTq' \
        '_$s7SwiftUI6LayoutP11updateCache_8subviewsy0E0Qzz_AA0C8SubviewsVtFTq' \
        '_$s7SwiftUI6LayoutP12sizeThatFits8proposal8subviews5cacheSo6CGSizeVAA16ProposedViewSizeV_AA0C8SubviewsV5CacheQzztFTq' \
        '_$s7SwiftUI6LayoutP13placeSubviews2in8proposal8subviews5cacheySo6CGRectV_AA16ProposedViewSizeVAA0cE0V5CacheQzztFTq' \
        '_$s7SwiftUI6LayoutP16layoutPropertiesAA0cE0VvgZTq' \
        '_$s7SwiftUI6LayoutP17explicitAlignment2of2in8proposal8subviews5cache12CoreGraphics7CGFloatVSgAA010HorizontalE0V_So6CGRectVAA16ProposedViewSizeVAA0C8SubviewsV5CacheQzztFTq' \
        '_$s7SwiftUI6LayoutP17explicitAlignment2of2in8proposal8subviews5cache12CoreGraphics7CGFloatVSgAA08VerticalE0V_So6CGRectVAA16ProposedViewSizeVAA0C8SubviewsV5CacheQzztFTq' \
        '_$s7SwiftUI6LayoutP7spacing8subviews5cacheAA11ViewSpacingVAA0C8SubviewsV_5CacheQzztFTq' \
        '_$s7SwiftUI6LayoutP9makeCache8subviews0E0QzAA0C8SubviewsV_tFTq' \
        '_$s7SwiftUI6LayoutPAA10AnimatableTb' \
        '_$s7SwiftUI6LayoutPAAE05_makeC4View4root6inputs4bodyAA01_E7OutputsVAA11_GraphValueVyxG_AA01_E6InputsVAA01_e4ListI0VAA01_J0V_ANtXEtFZ' \
        '_$s7SwiftUI6LayoutPAAE11updateCache_8subviewsy0E0Qzz_AA0C8SubviewsVtF' \
        '_$s7SwiftUI6LayoutPAAE16layoutPropertiesAA0cE0VvgZ' \
        '_$s7SwiftUI6LayoutPAAE17explicitAlignment2of2in8proposal8subviews5cache12CoreGraphics7CGFloatVSgAA010HorizontalE0V_So6CGRectVAA16ProposedViewSizeVAA0C8SubviewsV5CacheQzztF' \
        '_$s7SwiftUI6LayoutPAAE17explicitAlignment2of2in8proposal8subviews5cache12CoreGraphics7CGFloatVSgAA08VerticalE0V_So6CGRectVAA16ProposedViewSizeVAA0C8SubviewsV5CacheQzztF' \
        '_$s7SwiftUI6LayoutPAAE7spacing8subviews5cacheAA11ViewSpacingVAA0C8SubviewsV_5CacheQzztF' \
        '_$s7SwiftUI6LayoutPAAyt5CacheRtzrlE04makeD08subviewsyAA0C8SubviewsV_tF' \
        '_$s7SwiftUI11ControlSizeO10extraLargeyA2CmFWC' \
        '_$s7SwiftUI8MaterialV7regularACvgZ' \
        '_$s7SwiftUI8MaterialVAA10ShapeStyleAAMc' \
        '_$s7SwiftUI9AnimationV6linearACvgZ' \
        '_$s7SwiftUI9AnimationV6spring8response15dampingFraction13blendDurationACSd_S2dtFZ' \
        '_$s7SwiftUI9AnimationV5delayyACSdF' \
        '_$s7SwiftUI27AnimationCompletionCriteriaV17logicallyCompleteACvgZ' \
        '_$s7SwiftUI13withAnimation_18completionCriteria_0E0xAA0D0VSg_AA0d10CompletionF0VxyKXEyyctKlF' \
        '_$s7SwiftUI5ImageV12ResizingModeO7stretchyA2EmFWC' \
        '_$s7SwiftUI5ImageV9resizable9capInsets12resizingModeAcA04EdgeF0V_AC08ResizingH0OtF' \
        '_$s7SwiftUI5ImageV19symbolRenderingModeyAcA06SymboleF0VSgF' \
        '_$s7SwiftUI13_ZStackLayoutVMn' \
        '_$s7SwiftUI4ViewPAAE7paddingyQrAA4EdgeO3SetV_12CoreGraphics7CGFloatVSgtF' \
        '_$s7SwiftUI4ViewPAAE5frame5width6height9alignmentQr12CoreGraphics7CGFloatVSg_AkA9AlignmentVtF' \
        '_$s7SwiftUI4ViewPAAE7overlay9alignment7contentQrAA9AlignmentV_qd__yXEtAaBRd__lF' \
        '_$s7SwiftUI4ViewPAAE7overlay_9alignmentQrqd___AA9AlignmentVtAaBRd__lF' \
        '_$s7SwiftUI4ViewPAAE9clipShape_5styleQrqd___AA9FillStyleVtAA0E0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE8disabledyQrSbF' \
        '_$sSM7SwiftUIE4move11fromOffsets8toOffsety10Foundation8IndexSetV_SitF'
    do
        if ! nm -gU "$_core_bin" | grep -qF " $_sym"; then
            echo "ABI-FAIL [$_arch]: SwiftUICore missing exported symbol $_sym" >&2
            _missing=1
        fi
    done

    for _sym in \
        '_$s7SwiftUI15ModifiedContentVyxq_GAA4ViewA2aERzAA0E8ModifierR_rlMc' \
        '_$s7SwiftUI12_FrameLayoutVMn' \
        '_$s7SwiftUI14_PaddingLayoutVAA12ViewModifierAAWP' \
        '_$s7SwiftUI11_ClipEffectVMn' \
        '_$s7SwiftUI16_OverlayModifierVMn' \
        '_$s7SwiftUI19_BackgroundModifierVMn' \
        '_$s7SwiftUI24_BackgroundStyleModifierVMn' \
        '_$s7SwiftUI30_EnvironmentKeyWritingModifierVMn' \
        '_$s7SwiftUI10AppStorageV12wrappedValue_5storeACySSGSS_SSSo14NSUserDefaultsCSgtcSSRszlufC' \
        '_$s7SwiftUI10AppStorageV12wrappedValue_5storeACySbGSb_SSSo14NSUserDefaultsCSgtcSbRszlufC' \
        '_$s7SwiftUI10AppStorageV12wrappedValue_5storeACySdGSd_SSSo14NSUserDefaultsCSgtcSdRszlufC' \
        '_$s7SwiftUI10AppStorageV12wrappedValue_5storeACySiGSi_SSSo14NSUserDefaultsCSgtcSiRszlufC' \
        '_$s7SwiftUI10AppStorageV12wrappedValue_5storeACyxGx_SSSo14NSUserDefaultsCSgtcSYRzSS03RawF0RtzlufC' \
        '_$s7SwiftUI10AppStorageV12wrappedValue_5storeACyxGx_SSSo14NSUserDefaultsCSgtcSYRzSi03RawF0RtzlufC' \
        '_$s7SwiftUI10AppStorageV12wrappedValuexvg' \
        '_$s7SwiftUI10AppStorageV12wrappedValuexvs' \
        '_$s7SwiftUI10AppStorageV14projectedValueAA7BindingVyxGvg' \
        '_$s7SwiftUI10AppStorageVAAs23ExpressibleByNilLiteralRzlE_5storeACy10Foundation4DataVSgGSS_So14NSUserDefaultsCSgtcAIRszrlufC' \
        '_$s7SwiftUI10AppStorageVAAs23ExpressibleByNilLiteralRzlE_5storeACySSSgGSS_So14NSUserDefaultsCSgtcAFRszrlufC' \
        '_$s7SwiftUI10AppStorageVAAs23ExpressibleByNilLiteralRzlE_5storeACySdSgGSS_So14NSUserDefaultsCSgtcAFRszrlufC' \
        '_$s7SwiftUI10AppStorageVMn' \
        '_$s7SwiftUI10FocusStateV12wrappedValuexvg' \
        '_$s7SwiftUI10FocusStateV12wrappedValuexvs' \
        '_$s7SwiftUI10FocusStateV14projectedValueAC7BindingVyx_Gvg' \
        '_$s7SwiftUI10FocusStateV7BindingVMn' \
        '_$s7SwiftUI10FocusStateVACySbGycSbRszrlufC' \
        '_$s7SwiftUI10FocusStateVACyqd__SgGycADRszSHRd__lufC' \
        '_$s7SwiftUI10FocusStateVMa' \
        '_$s7SwiftUI10FocusStateVMn' \
        '_$s7SwiftUI19NSViewRepresentableP12sizeThatFits_6nsView7contextSo6CGSizeVSgAA08ProposedI4SizeV_0C4TypeQzAA0cD7ContextVyxGtFTq' \
        '_$s7SwiftUI19NSViewRepresentableP14_layoutOptionsyAA013_PlatformViewd6LayoutF0V0C4TypeQzFZTq' \
        '_$s7SwiftUI19NSViewRepresentableP19_identifiedViewTree2inAA011_IdentifiedfG0O0C4TypeQz_tFTq' \
        '_$s7SwiftUI19NSViewRepresentableP21_overrideLayoutTraits_3foryAA01_fG0Vz_0C4TypeQztFTq' \
        '_$s7SwiftUI19NSViewRepresentableP21_overrideSizeThatFits_2in6nsViewySo6CGSizeVz_AA09_ProposedF0V0C4TypeQztFTq' \
        '_$s7SwiftUI19NSViewRepresentableP24_modifyBridgedViewInputsyyAA01_gH0VzFZTq' \
        '_$s7SwiftUI19NSViewRepresentableP35_invalidatesSizeOnConstraintChangesSbvgZTq' \
        '_$s7SwiftUI19NSViewRepresentablePAAE12sizeThatFits_6nsView7contextSo6CGSizeVSgAA08ProposedI4SizeV_0C4TypeQzAA0cD7ContextVyxGtF' \
        '_$s7SwiftUI19NSViewRepresentablePAAE13_makeViewList4view6inputsAA01_fG7OutputsVAA11_GraphValueVyxG_AA01_fG6InputsVtFZ' \
        '_$s7SwiftUI19NSViewRepresentablePAAE14_layoutOptionsyAA013_PlatformViewd6LayoutF0V0C4TypeQzFZ' \
        '_$s7SwiftUI19NSViewRepresentablePAAE19_identifiedViewTree2inAA011_IdentifiedfG0O0C4TypeQz_tF' \
        '_$s7SwiftUI19NSViewRepresentablePAAE21_overrideLayoutTraits_3foryAA01_fG0Vz_0C4TypeQztF' \
        '_$s7SwiftUI19NSViewRepresentablePAAE21_overrideSizeThatFits_2in6nsViewySo6CGSizeVz_AA09_ProposedF0V0C4TypeQztF' \
        '_$s7SwiftUI19NSViewRepresentablePAAE24_modifyBridgedViewInputsyyAA01_gH0VzFZ' \
        '_$s7SwiftUI19NSViewRepresentablePAAE35_invalidatesSizeOnConstraintChangesSbvgZ' \
        '_$s7SwiftUI19NSViewRepresentablePAAE9_makeView4view6inputsAA01_F7OutputsVAA11_GraphValueVyxG_AA01_F6InputsVtFZ' \
        '_$s11Coordinator7SwiftUI29NSViewControllerRepresentablePTl' \
        '_$s7SwiftUI29NSViewControllerRepresentableMp' \
        '_$s7SwiftUI29NSViewControllerRepresentableP04makecD07context0cD4TypeQzAA0cdE7ContextVyxG_tFTq' \
        '_$s7SwiftUI29NSViewControllerRepresentableP06updatecD0_7contexty0cD4TypeQz_AA0cdE7ContextVyxGtFTq' \
        '_$s7SwiftUI29NSViewControllerRepresentableP09dismantlecD0_11coordinatory0cD4TypeQz_11CoordinatorQztFZTq' \
        '_$s7SwiftUI29NSViewControllerRepresentableP12sizeThatFits_06nsViewD07contextSo6CGSizeVSgAA08ProposedJ4SizeV_0cD4TypeQzAA0cdE7ContextVyxGtFTq' \
        '_$s7SwiftUI29NSViewControllerRepresentableP14_layoutOptionsyAA013_PlatformViewe6LayoutG0V0cD4TypeQzFZTq' \
        '_$s7SwiftUI29NSViewControllerRepresentableP15makeCoordinator0G0QzyFTq' \
        '_$s7SwiftUI29NSViewControllerRepresentableP19_identifiedViewTree2inAA011_IdentifiedgH0O0cD4TypeQz_tFTq' \
        '_$s7SwiftUI29NSViewControllerRepresentableP35_invalidatesSizeOnConstraintChangesSbvgZTq' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAA4ViewTb' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE09dismantlecD0_11coordinatory0cD4TypeQz_11CoordinatorQztFZ' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE12sizeThatFits_06nsViewD07contextSo6CGSizeVSgAA08ProposedJ4SizeV_0cD4TypeQzAA0cdE7ContextVyxGtF' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE13_makeViewList4view6inputsAA01_gH7OutputsVAA11_GraphValueVyxG_AA01_gH6InputsVtFZ' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE14_layoutOptionsyAA013_PlatformViewe6LayoutG0V0cD4TypeQzFZ' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE19_identifiedViewTree2inAA011_IdentifiedgH0O0cD4TypeQz_tF' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE35_invalidatesSizeOnConstraintChangesSbvgZ' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE4bodys5NeverOvg' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAE9_makeView4view6inputsAA01_G7OutputsVAA11_GraphValueVyxG_AA01_G6InputsVtFZ' \
        '_$s7SwiftUI29NSViewControllerRepresentablePAAyt11CoordinatorRtzrlE04makeF0yyF' \
        '_$s7SwiftUI12ViewModifierP05_makeC08modifier6inputs4bodyAA01_C7OutputsVAA11_GraphValueVyxG_AA01_C6InputsVAiA01_J0V_ANtctFZTq' \
        '_$s7SwiftUI12ViewModifierP05_makeC4List8modifier6inputs4bodyAA01_cF7OutputsVAA11_GraphValueVyxG_AA01_cF6InputsVAiA01_K0V_ANtctFZTq' \
        '_$s7SwiftUI12ViewModifierP14_viewListCount6inputs4bodySiSgAA01_cfG6InputsV_AgIXEtFZTq' \
        '_$s7SwiftUI12ViewModifierPAAE05_makeC08modifier6inputs4bodyAA01_C7OutputsVAA11_GraphValueVyxG_AA01_C6InputsVAiA01_J0V_ANtctFZ' \
        '_$s7SwiftUI12ViewModifierPAAE05_makeC4List8modifier6inputs4bodyAA01_cF7OutputsVAA11_GraphValueVyxG_AA01_cF6InputsVAiA01_K0V_ANtctFZ' \
        '_$s7SwiftUI12ViewModifierPAAE14_viewListCount6inputs4bodySiSgAA01_cfG6InputsV_AgIXEtFZ' \
        '_$s7SwiftUI12_ScaleEffectVAA12ViewModifierAAMc' \
        '_$s7SwiftUI14_OpacityEffectVAA12ViewModifierAAMc' \
        '_$s7SwiftUI15_RotationEffectVAA12ViewModifierAAMc' \
        '_$s7SwiftUI16_FixedSizeLayoutVAA12ViewModifierAAMc' \
        '_$s7SwiftUI16_FlexFrameLayoutVAA12ViewModifierAAMc' \
        '_$s7SwiftUI17_SaturationEffectVAA12ViewModifierAAMc' \
        '_$s7SwiftUI18_AspectRatioLayoutVAA12ViewModifierAAMc' \
        '_$s7SwiftUI32_EnvironmentKeyTransformModifierVyxGAA04ViewF0AAMc' \
        '_$s4Body7SwiftUI19LabeledContentStylePTl' \
        '_$s4Body7SwiftUI20DisclosureGroupStylePTl' \
        '_$s7SwiftUI14LabeledContentVA2A4ViewRzAaDR_rlE7content5labelACyxq_Gq_yXE_xyXEtcfC' \
        '_$s7SwiftUI14LabeledContentVMn' \
        '_$s7SwiftUI14LabeledContentVyxq_GAA4ViewA2aERzAaER_rlMc' \
        '_$s7SwiftUI15DisclosureGroupV10isExpanded7content5labelACyxq_GAA7BindingVySbG_q_ycxyXEtcfC' \
        '_$s7SwiftUI15DisclosureGroupV7content5labelACyxq_Gq_yc_xyXEtcfC' \
        '_$s7SwiftUI15DisclosureGroupVA2A4TextVRszrlE_7contentACyAEq_Gqd___q_yctcSyRd__lufC' \
        '_$s7SwiftUI15DisclosureGroupVMn' \
        '_$s7SwiftUI15DisclosureGroupVyxq_GAA4ViewAAMc' \
        '_$s7SwiftUI19LabeledContentStyleMp' \
        '_$s7SwiftUI19LabeledContentStyleP4BodyAC_AA4ViewTn' \
        '_$s7SwiftUI19LabeledContentStyleP8makeBody13configuration0G0QzAA0cdE13ConfigurationV_tFTq' \
        '_$s7SwiftUI20DisclosureGroupStyleMp' \
        '_$s7SwiftUI20DisclosureGroupStyleP4BodyAC_AA4ViewTn' \
        '_$s7SwiftUI20DisclosureGroupStyleP8makeBody13configuration0G0QzAA0cdE13ConfigurationV_tFTq' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV0D0VAA4ViewAAMc' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV0D0VMa' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV0D0VMn' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV5LabelVAA4ViewAAMc' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV5LabelVMa' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV5LabelVMn' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV5labelAC5LabelVvg' \
        '_$s7SwiftUI32LabeledContentStyleConfigurationV7contentAC0D0Vvg' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV11$isExpandedAA7BindingVySbGvg' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV5LabelVAA4ViewAAMc' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV5LabelVMa' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV5LabelVMn' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV5labelAC5LabelVvg' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV7ContentVAA4ViewAAMc' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV7ContentVMa' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV7ContentVMn' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationV7contentAC7ContentVvg' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationVMa' \
        '_$s7SwiftUI33DisclosureGroupStyleConfigurationVMn' \
        '_$s7SwiftUI4ViewPAAE19labeledContentStyleyQrqd__AA07LabeledeF0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE19labeledContentStyleyQrqd__AA07LabeledeF0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE20disclosureGroupStyleyQrqd__AA010DisclosureeF0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE20disclosureGroupStyleyQrqd__AA010DisclosureeF0Rd__lFQOMQ' \
        '_$s4Body7SwiftUI20PrimitiveButtonStylePTl' \
        '_$s7SwiftUI10TapGestureV5countACSi_tcfC' \
        '_$s7SwiftUI10TapGestureVAA0D0AAMc' \
        '_$s7SwiftUI10TapGestureVMa' \
        '_$s7SwiftUI10TapGestureVMn' \
        '_$s7SwiftUI11DragGestureV15minimumDistance15coordinateSpaceAC12CoreGraphics7CGFloatV_xtcAA010CoordinateH8ProtocolRzlufC' \
        '_$s7SwiftUI11DragGestureV5ValueV11translationSo6CGSizeVvg' \
        '_$s7SwiftUI11DragGestureV5ValueVMa' \
        '_$s7SwiftUI11DragGestureV5ValueVSQAAMc' \
        '_$s7SwiftUI11DragGestureVAA0D0AAMc' \
        '_$s7SwiftUI11DragGestureVMa' \
        '_$s7SwiftUI11DragGestureVMn' \
        '_$s7SwiftUI11GestureMaskV3allACvgZ' \
        '_$s7SwiftUI13_EndedGestureVMn' \
        '_$s7SwiftUI13_EndedGestureVyxGAA0D0AAMc' \
        '_$s7SwiftUI15LinkButtonStyleVAA09PrimitivedE0AAMc' \
        '_$s7SwiftUI15LinkButtonStyleVACycfC' \
        '_$s7SwiftUI15LinkButtonStyleVMa' \
        '_$s7SwiftUI15LinkButtonStyleVMn' \
        '_$s7SwiftUI15_ChangedGestureVMn' \
        '_$s7SwiftUI15_ChangedGestureVyxGAA0D0AAMc' \
        '_$s7SwiftUI16PlainButtonStyleVAA09PrimitivedE0AAMc' \
        '_$s7SwiftUI19BorderedButtonStyleVAA09PrimitivedE0AAMc' \
        '_$s7SwiftUI20LocalCoordinateSpaceVAA0dE8ProtocolAAWP' \
        '_$s7SwiftUI20LocalCoordinateSpaceVMa' \
        '_$s7SwiftUI20PrimitiveButtonStyleMp' \
        '_$s7SwiftUI20PrimitiveButtonStyleP4BodyAC_AA4ViewTn' \
        '_$s7SwiftUI20PrimitiveButtonStyleP8makeBody13configuration0G0QzAA0cdE13ConfigurationV_tFTq' \
        '_$s7SwiftUI21BorderlessButtonStyleVAA09PrimitivedE0AAMc' \
        '_$s7SwiftUI23CoordinateSpaceProtocolPA2A05LocalcD0VRszrlE5localAEvgZ' \
        '_$s7SwiftUI33PrimitiveButtonStyleConfigurationV5LabelVAA4ViewAAMc' \
        '_$s7SwiftUI33PrimitiveButtonStyleConfigurationV5LabelVMa' \
        '_$s7SwiftUI33PrimitiveButtonStyleConfigurationV5LabelVMn' \
        '_$s7SwiftUI33PrimitiveButtonStyleConfigurationV5labelAC5LabelVvg' \
        '_$s7SwiftUI33PrimitiveButtonStyleConfigurationV7triggeryyF' \
        '_$s7SwiftUI33PrimitiveButtonStyleConfigurationVMa' \
        '_$s7SwiftUI33PrimitiveButtonStyleConfigurationVMn' \
        '_$s7SwiftUI4ViewPAAE11buttonStyleyQrqd__AA015PrimitiveButtonE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE11buttonStyleyQrqd__AA015PrimitiveButtonE0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE12onTapGesture5count7performQrSi_yyctF' \
        '_$s7SwiftUI4ViewPAAE12onTapGesture5count7performQrSi_yyctFQOMQ' \
        '_$s7SwiftUI4ViewPAAE19simultaneousGesture_9includingQrqd___AA0E4MaskVtAA0E0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE19simultaneousGesture_9includingQrqd___AA0E4MaskVtAA0E0Rd__lFQOMQ' \
        '_$s7SwiftUI7GesturePAAE7onEndedyAA01_eC0VyxGy5ValueQzcF' \
        '_$s7SwiftUI7GesturePAASQ5ValueRpzrlE9onChangedyAA01_fC0VyxGyAEcF' \
        '_$s7SwiftUI11TableColumnV5width3min5ideal3maxACyxq_q0_q1_G12CoreGraphics7CGFloatVSg_A2LtF' \
        '_$s7SwiftUI11TableColumnV5widthyACyxq_q0_q1_G12CoreGraphics7CGFloatVSgF' \
        '_$s7SwiftUI11TableColumnVMn' \
        '_$s7SwiftUI11TableColumnVyxq_q0_q1_GAA0cD7ContentAAMc' \
        '_$s7SwiftUI14PlainListStyleVAA0dE0AAWP' \
        '_$s7SwiftUI14PlainListStyleVACycfC' \
        '_$s7SwiftUI14PlainListStyleVMa' \
        '_$s7SwiftUI14PlainListStyleVMn' \
        '_$s7SwiftUI17BorderedListStyleV24alternatesRowBackgroundsACSb_tcfC' \
        '_$s7SwiftUI17BorderedListStyleVAA0dE0AAWP' \
        '_$s7SwiftUI18BorderedTableStyleVAA0dE0AAMc' \
        '_$s7SwiftUI18BorderedTableStyleVACycfC' \
        '_$s7SwiftUI18TableColumnContentPAAE9alignmentyQrAA0cD9AlignmentVF' \
        '_$s7SwiftUI18TableColumnContentPAAE9alignmentyQrAA0cD9AlignmentVFQOMQ' \
        '_$s7SwiftUI19PlainTextFieldStyleVAA0deF0AAMc' \
        '_$s7SwiftUI19PlainTextFieldStyleVACycfC' \
        '_$s7SwiftUI19TableForEachContentVMn' \
        '_$s7SwiftUI20EmptyTableRowContentVyxGAA0deF0AAMc' \
        '_$s7SwiftUI20TableColumnAlignmentV6centerACvgZ' \
        '_$s7SwiftUI20TableColumnAlignmentV8trailingACvgZ' \
        '_$s7SwiftUI21TableHeaderRowContentVyxq_GAA0ceF0AAMc' \
        '_$s7SwiftUI23TupleTableColumnContentVyxq_q0_GAA0deF0AAMc' \
        '_$s7SwiftUI4ListV9selection7contentACyxq_GAA7BindingVyShyxGGSg_q_yXEtcfC' \
        '_$s7SwiftUI4ListV9selection7contentACyxq_GAA7BindingVyxG_q_yXEtcfC' \
        '_$s7SwiftUI4ListV9selection7contentACyxq_GAA7BindingVyxSgGSg_q_yXEtcfC' \
        '_$s7SwiftUI4ListVMn' \
        '_$s7SwiftUI4ListVyxq_GAA4ViewAAMc' \
        '_$s7SwiftUI4ViewPAAE10tableStyleyQrqd__AA05TableE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE10tableStyleyQrqd__AA05TableE0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE14textFieldStyleyQrqd__AA04TexteF0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE14textFieldStyleyQrqd__AA04TexteF0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE9listStyleyQrqd__AA04ListE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE9listStyleyQrqd__AA04ListE0Rd__lFQOMQ' \
        '_$s7SwiftUI5TableVMn' \
        '_$s7SwiftUI5TableVyxq_q0_GAA4ViewAAMc' \
        '_$s7SwiftUI7ForEachVAA7Element_2IDQZRs_s12IdentifiableADRpzrlE6create_7contentACyxq_q0_Gx_q0_AHctFZ' \
        '_$s7SwiftUI7ForEachVyxq_q0_GAA15TableRowContentA2aER0_rlMc' \
        '_$s7SwiftUI7ForEachVyxq_q0_GAA22DynamicTableRowContentA2A0fgH0R0_rlMc' \
        '_$s7SwiftUI7SectionV6create10isExpanded7content6header6footerACyxq_q0_GAA7BindingVySbGSg_q_xq0_tFZ' \
        '_$s7SwiftUI7SectionVMa' \
        '_$s7SwiftUI7SectionVMn' \
        '_$s7SwiftUI7SectionVyxq_q0_GAA15TableRowContentA2aERzAaER_AaER0_rlMc' \
        '_$s7SwiftUI7SectionVyxq_q0_GAA4ViewA2aERzAaER_AaER0_rlMc' \
        '_$s7SwiftUI8TableRowVyACyxGxcfC' \
        '_$s7SwiftUI8TableRowVyxGAA0cD7ContentAAMc' \
        '_$s7SwiftUI9TextFieldV4text6prompt4axis5labelACyxGAA7BindingVySSG_AA0C0VSgAA4AxisOxyXEtcfC' \
        '_$s7SwiftUI9TextFieldV4text6prompt5labelACyxGAA7BindingVySSG_AA0C0VSgxyXEtcfC' \
        '_$s7SwiftUI9TextFieldVMn' \
        '_$s7SwiftUI9TextFieldVyxGAA4ViewAAMc' \
        '_$s7SwiftUI6PickerV9selection5label7contentACyxq_q0_GAA7BindingVyq_G_xq0_yXEtcfC' \
        '_$s7SwiftUI6PickerV9selection7content5label17currentValueLabelACyxq_q0_GAA7BindingVyq_G_q0_yXExyXEqd__yXEtcAA4ViewRd__lufC' \
        '_$s7SwiftUI6PickerVMn' \
        '_$s7SwiftUI6PickerVyxq_q0_GAA4ViewAAMc' \
        '_$s7SwiftUI15MenuPickerStyleVAA0dE0AAWP' \
        '_$s7SwiftUI15MenuPickerStyleVACycfC' \
        '_$s7SwiftUI17InlinePickerStyleVAA0dE0AAWP' \
        '_$s7SwiftUI17InlinePickerStyleVACycfC' \
        '_$s7SwiftUI20SegmentedPickerStyleVAA0dE0AAWP' \
        '_$s7SwiftUI20SegmentedPickerStyleVACycfC' \
        '_$s7SwiftUI21RadioGroupPickerStyleVAA0eF0AAWP' \
        '_$s7SwiftUI21RadioGroupPickerStyleVACycfC' \
        '_$s7SwiftUI4ViewPAAE11pickerStyleyQrqd__AA06PickerE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE11pickerStyleyQrqd__AA06PickerE0Rd__lFQOMQ' \
        '_$s7SwiftUI6ToggleV4isOn5labelACyxGAA7BindingVySbG_xyXEtcfC' \
        '_$s7SwiftUI6ToggleVA2A4TextVRszrlE_4isOnACyAEGqd___AA7BindingVySbGtcSyRd__lufC' \
        '_$s7SwiftUI6ToggleVMn' \
        '_$s7SwiftUI6ToggleVyxGAA4ViewAAMc' \
        '_$s7SwiftUI17ButtonToggleStyleVAA0dE0AAMc' \
        '_$s7SwiftUI17ButtonToggleStyleVACycfC' \
        '_$s7SwiftUI4ViewPAAE11toggleStyleyQrqd__AA06ToggleE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE11toggleStyleyQrqd__AA06ToggleE0Rd__lFQOMQ' \
        '_$s7SwiftUI5LabelV5title4iconACyxq_GxyXE_q_yXEtcfC' \
        '_$s7SwiftUI5LabelVA2A4TextVRszAA5ImageVRs_rlE_06systemE0ACyAeGGqd___SStcSyRd__lufC' \
        '_$s7SwiftUI5LabelVMn' \
        '_$s7SwiftUI5LabelVyxq_GAA4ViewAAMc' \
        '_$s7SwiftUI18IconOnlyLabelStyleVAA0eF0AAMc' \
        '_$s7SwiftUI18IconOnlyLabelStyleVACycfC' \
        '_$s7SwiftUI22TitleAndIconLabelStyleVAA0fG0AAMc' \
        '_$s7SwiftUI22TitleAndIconLabelStyleVACycfC' \
        '_$s7SwiftUI4ViewPAAE10labelStyleyQrqd__AA05LabelE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE10labelStyleyQrqd__AA05LabelE0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE12labelsHiddenQryF' \
        '_$s7SwiftUI4ViewPAAE12labelsHiddenQryFQOMQ' \
        '_$s7SwiftUI4ViewPAAE16labelsVisibilityyQrAA0E0OF' \
        '_$s7SwiftUI4ViewPAAE16labelsVisibilityyQrAA0E0OFQOMQ' \
        '_$s7SwiftUI4ViewPAAE22labelReservedIconWidthyQr12CoreGraphics7CGFloatVF' \
        '_$s7SwiftUI4ViewPAAE22labelReservedIconWidthyQr12CoreGraphics7CGFloatVFQOMQ' \
        '_$s7SwiftUI4ViewPAAE23labelIconToTitleSpacingyQr12CoreGraphics7CGFloatVF' \
        '_$s7SwiftUI4ViewPAAE23labelIconToTitleSpacingyQr12CoreGraphics7CGFloatVFQOMQ' \
        '_$s7SwiftUI4MenuV7content5labelACyxq_Gq_yXE_xyXEtcfC' \
        '_$s7SwiftUI4MenuV7content5label13primaryActionACyxq_Gq_yXE_xyXEyyctcfC' \
        '_$s7SwiftUI4MenuVMa' \
        '_$s7SwiftUI4MenuVMn' \
        '_$s7SwiftUI4MenuVyxq_GAA4ViewAAMc' \
        '_$s7SwiftUI15ButtonMenuStyleVAA0dE0AAMc' \
        '_$s7SwiftUI15ButtonMenuStyleVACycfC' \
        '_$s7SwiftUI9MenuOrderV5fixedACvgZ' \
        '_$s7SwiftUI9MenuOrderVMa' \
        '_$s7SwiftUI4ViewPAAE9menuStyleyQrqd__AA04MenuE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE9menuStyleyQrqd__AA04MenuE0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE9menuOrderyQrAA04MenuE0VF' \
        '_$s7SwiftUI4ViewPAAE9menuOrderyQrAA04MenuE0VFQOMQ' \
        '_$s7SwiftUI4ViewPAAE11contextMenu9menuItemsQrqd__yXE_tAaBRd__lF' \
        '_$s7SwiftUI4ViewPAAE11contextMenu9menuItemsQrqd__yXE_tAaBRd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE11contextMenu16forSelectionType4menu13primaryActionQrqd__m_qd_0_Shyqd__GcyAHcSgtSHRd__AaBRd_0_r0_lF' \
        '_$s7SwiftUI4ViewPAAE11contextMenu16forSelectionType4menu13primaryActionQrqd__m_qd_0_Shyqd__GcyAHcSgtSHRd__AaBRd_0_r0_lFQOMQ' \
        '_$s7SwiftUI7StepperV5value2in4step16onEditingChanged5labelACyxGAA7BindingVyqd__G_SNyqd__G6StrideQyd__ySbcxyXEtcSxRd__lufC' \
        '_$s7SwiftUI7StepperV5value2in4step6format5label16onEditingChangedACyxGAA7BindingVy11FormatInputQyd__G_SNyANGAM_6StrideQYd__qd__xyXEySbctc10Foundation09ParseableM5StyleRd__SBANRQSS0M6OutputRtd__lufC' \
        '_$s7SwiftUI7StepperVMn' \
        '_$s7SwiftUI7StepperVyxGAA4ViewAAMc' \
        '_$s7SwiftUI4LinkV11destination5labelACyxG10Foundation3URLV_xyXEtcfC' \
        '_$s7SwiftUI4LinkVA2A4TextVRszrlE_11destinationACyAEGqd___10Foundation3URLVtcSyRd__lufC' \
        '_$s7SwiftUI4LinkVMn' \
        '_$s7SwiftUI4LinkVyxGAA4ViewAAMc' \
        '_$s7SwiftUI8HelpLinkV6actionACyyc_tcfC' \
        '_$s7SwiftUI8HelpLinkV6anchorACSS_tcfC' \
        '_$s7SwiftUI8HelpLinkVAA4ViewAAMc' \
        '_$s7SwiftUI8HelpLinkVMa' \
        '_$s7SwiftUI8HelpLinkVMn' \
        '_$s7SwiftUI12ProgressViewV5value5total5label17currentValueLabelACyxq_Gqd__Sg_qd__xyXEq_yXEtcSBRd__lufC' \
        '_$s7SwiftUI12ProgressViewVA2A05EmptyD0VRs_rlE5labelACyxAEGxyXE_tcfC' \
        '_$s7SwiftUI12ProgressViewVA2A05EmptyD0VRs_rlEACyA2EGycAERszrlufC' \
        '_$s7SwiftUI12ProgressViewVMn' \
        '_$s7SwiftUI12ProgressViewVyxq_GAA0D0AAMc' \
        '_$s7SwiftUI11ColorPickerV9selection15supportsOpacity5labelACyxGAA7BindingVyAA0C0VG_SbxyXEtcfC' \
        '_$s7SwiftUI11ColorPickerVA2A4TextVRszrlE_9selection15supportsOpacityACyAEGAA18LocalizedStringKeyV_AA7BindingVyAA0C0VGSbtcfC' \
        '_$s7SwiftUI11ColorPickerVMn' \
        '_$s7SwiftUI13NSHostingViewC13sizingOptionsAA0c6SizingF0VvsTj' \
        '_$s7SwiftUI13NSHostingViewC15safeAreaRegionsAA04SafefG0VvsTj' \
        '_$s7SwiftUI13NSHostingViewC5coder04rootD0ACyxGSgSo7NSCoderC_xtcfCTq' \
        '_$s7SwiftUI19NSHostingControllerC13sizingOptionsAA0c6SizingF0VvsTj' \
        '_$s7SwiftUI19NSHostingControllerC15safeAreaRegionsAA04SafefG0VvsTj' \
        '_$s7SwiftUI19NSHostingControllerC5coder8rootViewACyxGSgSo7NSCoderC_xtcfCTq' \
        '_$s7SwiftUI22NSHostingSizingOptionsV20intrinsicContentSizeACvgZ' \
        '_$s7SwiftUI22NSHostingSizingOptionsV20preferredContentSizeACvgZ' \
        '_$s7SwiftUI22NSHostingSizingOptionsVs10SetAlgebraAAMc' \
        '_$s7SwiftUI18PresentationSizingMp' \
        '_$s7SwiftUI24FittedPresentationSizingVAA0dE0AAWP' \
        '_$s7SwiftUI4ViewPAAE18presentationSizingyQrqd__AA012PresentationE0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE5sheet11isPresented9onDismiss7contentQrAA7BindingVySbG_yycSgqd__yctAaBRd__lF' \
        '_$s7SwiftUI4ViewPAAE5sheet4item9onDismiss7contentQrAA7BindingVyqd__SgG_yycSgqd_0_qd__cts12IdentifiableRd__AaBRd_0_r0_lF' \
        '_$s7SwiftUI4ViewPAAE5alert11isPresented5error7actions7messageQrAA7BindingVySbG_qd__Sgqd_0_qd__XEqd_1_qd__XEt10Foundation14LocalizedErrorRd__AaBRd_0_AaBRd_1_r1_lF' \
        '_$s7SwiftUI4ViewPAAE18confirmationDialog_11isPresented15titleVisibility7actions7messageQrAA4TextV_AA7BindingVySbGAA0I0Oqd__yXEqd_0_yXEtAaBRd__AaBRd_0_r0_lF' \
        '_$s7SwiftUI4ViewPAAE4helpyQrAA4TextVF' \
        '_$s7SwiftUI4ViewPAAE4helpyQrqd__SyRd__lF' \
        '_$s7SwiftUI9LazyStateVMn' \
        '_$s7SwiftUI9LazyStateV12wrappedValueACyxGxyXA_tcfC' \
        '_$s7SwiftUI8BindableVMn' \
        '_$s7SwiftUI8BindableVAARlzC11Observation10ObservableRzlE12wrappedValueACyxGx_tcfC' \
        '_$s7SwiftUI8BindableVAARlzClE13dynamicMemberAA7BindingVyqd__Gs24ReferenceWritableKeyPathCyxqd__G_tcluig' \
        '_$s7SwiftUI24EnabledTextSelectabilityVAA0dE0AAWP' \
        '_$s7SwiftUI25DisabledTextSelectabilityVAA0dE0AAWP' \
        '_$s7SwiftUI4ViewPAAE13textSelectionyQrqd__AA17TextSelectabilityRd__lF' \
        '_$s7SwiftUI4ViewPAAE8onChange2of7initial_Qrqd___Sbyqd___qd__tctSQRd__lF' \
        '_$s7SwiftUI4ViewPAAE7focusedyQrAA10FocusStateV7BindingVySb_GF' \
        '_$s7SwiftUI4ViewPAAE7focused_6equalsQrAA10FocusStateV7BindingVyqd___G_qd__tSHRd__lF' \
        '_$s7SwiftUI4ViewPAAE10focusScopeyQrAA9NamespaceV2IDVF' \
        '_$s7SwiftUI14ScrollPositionVMn' \
        '_$s7SwiftUI21ScrollEdgeEffectStyleVMn' \
        '_$s7SwiftUI4ViewPAAE14scrollPosition_6anchorQrAA7BindingVyAA06ScrollE0VG_AA9UnitPointVSgtF' \
        '_$s7SwiftUI4ViewPAAE14contentMargins_3forQr12CoreGraphics7CGFloatV_AA22ContentMarginPlacementVtF' \
        '_$s7SwiftUI010TabBarOnlyC9ViewStyleVAA0cfG0AAWP' \
        '_$s7SwiftUI10LazyVStackVMn' \
        '_$s7SwiftUI10LazyVStackVyxGAA4ViewAAMc' \
        '_$s7SwiftUI4ViewPAAE12scenePaddingyQrAA4EdgeO3SetVF' \
        '_$s7SwiftUI14SymbolVariantsV4fillACvgZ' \
        '_$s7SwiftUI4ViewPAAE13symbolVariantyQrAA14SymbolVariantsVF' \
        '_$s7SwiftUI14TintShapeStyleVAA0dE0AAMc' \
        '_$s7SwiftUI17OpacityTransitionVAA0D0AAMc' \
        '_$s7SwiftUI16TagValueTraitKeyVyxGAA05_VieweF0AAMc' \
        '_$s7SwiftUI19AccessibilityTraitsV8isButtonACvgZ' \
        '_$s7SwiftUI23AccessibilityFocusStateVMn' \
        '_$s7SwiftUI4ViewPAAE9lineLimit_13reservesSpaceQrSi_SbtF' \
        '_$s7SwiftUI4ViewPAAE15monospacedDigitQryF' \
        '_$s7SwiftUI4ViewPAAE16listRowSeparator_5edgesQrAA10VisibilityO_AA12VerticalEdgeO3SetVtF' \
        '_$s7SwiftUI4ViewPAAE16keyboardShortcutyQrAA08KeyboardE0VF' \
        '_$s7SwiftUI4ViewPAAE15onDeleteCommand7performQryycSg_tF' \
        '_$s7SwiftUI4ViewPAAE13onExitCommand7performQryycSg_tF' \
        '_$s7SwiftUI10ScrollViewVMn' \
        '_$s7SwiftUI10VSplitViewVMn' \
        '_$s7SwiftUI10HSplitViewVMn' \
        '_$s7SwiftUI4GridVMn' \
        '_$s7SwiftUI7GridRowVMn' \
        '_$s7SwiftUI12ControlGroupVMn' \
        '_$s7SwiftUI12OutlineGroupVMn' \
        '_$s7SwiftUI12TimelineViewVMn' \
        '_$s7SwiftUI10ButtonRoleV5closeACvgZ' \
        '_$s7SwiftUI12ButtonSizingVMn' \
        '_$s7SwiftUI10SliderTickVMn' \
        '_$s7SwiftUI4FormVMn' \
        '_$s7SwiftUI8GroupBoxVMn' \
        '_$s7SwiftUI11ShadowStyleV4drop5color6radius1x1yAcA5ColorV_12CoreGraphics7CGFloatVA2MtFZ' \
        '_$s7SwiftUI13FillShapeViewVMn' \
        '_$s7SwiftUI14FillShapeStyleVMn' \
        '_$s7SwiftUI15StrokeShapeViewVMn' \
        '_$s7SwiftUI14ViewDimensionsVMn' \
        '_$s7SwiftUI11DragSessionVMn' \
        '_$s7SwiftUI11DropSessionVMn' \
        '_$s7SwiftUI12FileDocumentMp' \
        '_$s7SwiftUI29FileDocumentReadConfigurationVMn' \
        '_$s7SwiftUI30FileDocumentWriteConfigurationVMn' \
        '_$s7SwiftUI13KeyEquivalentV7upArrowACvgZ' \
        '_$s7SwiftUI13KeyEquivalentV9downArrowACvgZ' \
        '_$s7SwiftUI14EventModifiersV5shiftACvgZ' \
        '_$s7SwiftUI14EventModifiersV6optionACvgZ' \
        '_$s7SwiftUI14SubmitTriggersV4textACvgZ' \
        '_$s7SwiftUI8KeyPressV6ResultO7handledyA2EmFWC' \
        '_$s7SwiftUI31AccessibilityAttachmentModifierVAA04ViewE0AAMc' \
        '_$s7SwiftUI23AccessibilityActionKindV7defaultACvgZ' \
        '_$s7SwiftUI26AccessibilityChildBehaviorV7combineACvgZ' \
        '_$s7SwiftUI24OnInsertTableRowModifierVAA01_ef7ContentG0AAMc' \
        '_$s7SwiftUI15ModifiedContentVyxq_GAA08TableRowD0A2aERzAA01_efD8ModifierR_rlMc' \
        '_$s7SwiftUI11AnyLocationCMn' \
        '_$s7SwiftUI13_OffsetEffectVMn' \
        '_$s7SwiftUI13_TaskModifierVAA04ViewD0AAMc' \
        '_$s7SwiftUI18_TaskValueModifierVyxGAA04ViewE0AAMc' \
        '_$s7SwiftUI18_AnimationModifierVyxGAA04ViewD0AAMc' \
        '_$s7SwiftUI21_ContentShapeModifierVyxGAA04ViewE0AAMc' \
        '_$s7SwiftUI21_TraitWritingModifierVyxGAA04ViewE0AAMc' \
        '_$s7SwiftUI24_TagTraitWritingModifierVyxGAA04ViewF0AAMc' \
        '_$s7SwiftUI24_ForegroundStyleModifierVyxGAA04ViewE0AAMc' \
        '_$s7SwiftUI22_MatchedGeometryEffectVMn' \
        '_$s7SwiftUI23PopoverAttachmentAnchorO4rectyAcA0E0V6SourceVySo6CGRectV_GcACmFWC' \
        '_$s7SwiftUI21DefaultShareLinkLabelVMn' \
        '_$s7SwiftUI9ShareLinkVMn' \
        '_$s7SwiftUI3LogO013runtimeIssuesC0So9OS_os_logCvgZ' \
        '_$sSo8NSWindowC7SwiftUIE10beginSheet7content17completionHandlerAbCE07HostingE14RepresentationCy_xGxyXE_yycSgtAC4ViewRzlF' \
        '_$s7SwiftUI15TableRowContentPAAE9draggableyQrqd__yXA16CoreTransferable0H0Rd__lF' \
        '_$s7SwiftUI15TableRowContentPAAE9draggableyQrqd__yXA16CoreTransferable0H0Rd__lFQOMQ' \
        '_$s7SwiftUI22DynamicTableRowContentPAAE15dropDestination3for6actionAA08ModifiedF0VyxAA08OnInsertdE8ModifierVGqd__m_ySi_Sayqd__Gtct16CoreTransferable0P0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE12fileExporter11isPresented4item12contentTypes15defaultFilename12onCompletion0M12CancellationQrAA7BindingVySbG_qd__SgSay22UniformTypeIdentifiers6UTTypeVGSSSgys6ResultOy10Foundation3URLVs5Error_pGcyyct16CoreTransferable0Z0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE12fileExporter11isPresented4item12contentTypes15defaultFilename12onCompletion0M12CancellationQrAA7BindingVySbG_qd__SgSay22UniformTypeIdentifiers6UTTypeVGSSSgys6ResultOy10Foundation3URLVs5Error_pGcyyct16CoreTransferable0Z0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE13dragContainer3for2in_Qrqd__m_AA9NamespaceV2IDVSgqd_0_SayAIs12IdentifiablePQyd__Gct16CoreTransferable0L0Rd__sALRd__7ElementQyd_0_Rsd__SlRd_0_s8SendableANRQr0_lF' \
        '_$s7SwiftUI4ViewPAAE13dragContainer3for2in_Qrqd__m_AA9NamespaceV2IDVSgqd_0_SayAIs12IdentifiablePQyd__Gct16CoreTransferable0L0Rd__sALRd__7ElementQyd_0_Rsd__SlRd_0_s8SendableANRQr0_lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE15dropDestination3for9isEnabled6actionQrqd__m_SbySayqd__G_AA11DropSessionVtct16CoreTransferable0M0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE15dropDestination3for9isEnabled6actionQrqd__m_SbySayqd__G_AA11DropSessionVtct16CoreTransferable0M0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE8copyableyQrSayqd__GyXA16CoreTransferable0F0Rd__lF' \
        '_$s7SwiftUI4ViewPAAE8copyableyQrSayqd__GyXA16CoreTransferable0F0Rd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE9draggable_18containerNamespace_Qrqd__m_AA0F0V2IDVSgqd__Sgyct16CoreTransferable0I0Rd__s12IdentifiableRd__s8SendableAHsANPRpd__lF' \
        '_$s7SwiftUI4ViewPAAE9draggable_18containerNamespace_Qrqd__m_AA0F0V2IDVSgqd__Sgyct16CoreTransferable0I0Rd__s12IdentifiableRd__s8SendableAHsANPRpd__lFQOMQ' \
        '_$s7SwiftUI4ViewPAAE9draggable_4item18containerNamespaceQrqd__m_qd__SgyXAAA0G0V2IDVSgt16CoreTransferable0J0Rd__s12IdentifiableRd__s8SendableAJsAOPRpd__lF' \
        '_$s7SwiftUI4ViewPAAE9draggable_4item18containerNamespaceQrqd__m_qd__SgyXAAA0G0V2IDVSgt16CoreTransferable0J0Rd__s12IdentifiableRd__s8SendableAJsAOPRpd__lFQOMQ' \
        '_$s7SwiftUI5ImageVyAC21DeveloperToolsSupport0C8ResourceVcfC' \
        '_$s7SwiftUI7ForEachVAAE6create_2id7contentACyxq_q0_Gx_s7KeyPathCy7ElementQzq_Gq0_AKctFZ'
    do
        if ! nm -gU "$_ui_bin" | grep -qF " $_sym"; then
            echo "ABI-FAIL [$_arch]: SwiftUI missing exported symbol $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || gate_die "[$_arch] SwiftUI ABI symbol export check failed"
    gate_info "[$_arch] nm -gU _\$s7SwiftUI ABI symbol export check PASS"
}

run_qemu_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
        "-bios", bios,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-swiftui-abi-gate.sh --guest",
    "echo APP_SWIFTUI_ABI_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SWIFTUI_ABI_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.8)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

parity_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-SWIFTUI-ABI-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-SWIFTUI-ABI-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SWIFTUI-ABI-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SWIFTUI-ABI-PASS" not in clean or "APP_SWIFTUI_ABI_END_RC=0" not in clean:
    print(f"HB-APP-SWIFTUI-ABI-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SWIFTUI-ABI-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _audit_dir="$GATE_ROOT/../build/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
    if [ ! -f "$_scoreboard" ] || [ ! -d "$_audit_dir" ]; then
        gate_info "[$_arch] Skipping static app audit (scoreboard or audit dir unavailable)"
        return 0
    fi
    gate_info "[$_arch] Running iterm2 & coteditor static audits"
    /usr/bin/python3 "$_scoreboard" audit --app iterm2 || true
    /usr/bin/python3 "$_scoreboard" audit --app coteditor || true
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
with open(os.path.join(audit_dir, "iterm2.json")) as f:
    it = json.load(f)
with open(os.path.join(audit_dir, "coteditor.json")) as f:
    ce = json.load(f)

it_syms = it.get("missing_by_library", {}).get("SwiftUI", [])
ce_syms = ce.get("missing_by_library", {}).get("SwiftUI", [])
it_n = len(it_syms)
ce_n = len(ce_syms)
if it_n != 0:
    print(f"AUDIT-FAIL iterm2: SwiftUI missing={it_n} (expected 0)", file=sys.stderr)
    sys.exit(1)
if ce_n > 31:
    print(f"AUDIT-FAIL coteditor: SwiftUI missing={ce_n} (expected <= 31)", file=sys.stderr)
    sys.exit(1)
for prefix in ("_$s7SwiftUI10AppStorage", "_$s7SwiftUI7Binding", "_$s7SwiftUI10FocusState", "_$s7SwiftUI5Color", "_$s7SwiftUI10Animatable", "_$s7SwiftUI19EmptyAnimatableData", "_$s14AnimatableData7SwiftUI", "_$s7SwiftUI5ShapeP", "_$s7SwiftUI22HierarchicalShapeStyleV", "_$s7SwiftUI11ViewSpacing", "_$s7SwiftUI13LayoutSubview", "_$s7SwiftUI14LayoutSubviews", "_$s7SwiftUI11_LayoutRoot", "_$s7SwiftUI6LayoutP", "_$s5Cache7SwiftUI6Layout", "_$s7SwiftUI15DisclosureGroup", "_$s7SwiftUI20DisclosureGroupStyle", "_$s7SwiftUI33DisclosureGroupStyleConfiguration", "_$s7SwiftUI19LabeledContentStyle", "_$s7SwiftUI32LabeledContentStyleConfiguration", "_$s4Body7SwiftUI19LabeledContentStyle", "_$s4Body7SwiftUI20DisclosureGroupStyle", "_$s7SwiftUI20PrimitiveButtonStyle", "_$s7SwiftUI33PrimitiveButtonStyleConfiguration", "_$s4Body7SwiftUI20PrimitiveButtonStyle", "_$s7SwiftUI15LinkButtonStyle", "_$s7SwiftUI10TapGesture", "_$s7SwiftUI11DragGesture", "_$s7SwiftUI13_EndedGesture", "_$s7SwiftUI15_ChangedGesture", "_$s7SwiftUI11GestureMask", "_$s7SwiftUI20LocalCoordinateSpace", "_$s7SwiftUI23CoordinateSpaceProtocol", "_$s7SwiftUI5TableV", "_$s7SwiftUI18TableColumnContent", "_$s7SwiftUI20TableColumnAlignment", "_$s7SwiftUI23TupleTableColumnContent", "_$s7SwiftUI18BorderedTableStyle", "_$s7SwiftUI19TableForEachContent", "_$s7SwiftUI20EmptyTableRowContent", "_$s7SwiftUI21TableHeaderRowContent", "_$s7SwiftUI8TableRowV", "_$s7SwiftUI7SectionV", "_$s7SwiftUI4ListV", "_$s7SwiftUI14PlainListStyle", "_$s7SwiftUI17BorderedListStyle", "_$s7SwiftUI19PlainTextFieldStyle", "_$s7SwiftUI6PickerV", "_$s7SwiftUI15MenuPickerStyle", "_$s7SwiftUI17InlinePickerStyle", "_$s7SwiftUI20SegmentedPickerStyle", "_$s7SwiftUI21RadioGroupPickerStyle", "_$s7SwiftUI6ToggleV", "_$s7SwiftUI17ButtonToggleStyle", "_$s7SwiftUI5LabelV", "_$s7SwiftUI18IconOnlyLabelStyle", "_$s7SwiftUI22TitleAndIconLabelStyle", "_$s7SwiftUI4MenuV", "_$s7SwiftUI15ButtonMenuStyle", "_$s7SwiftUI9MenuOrder", "_$s7SwiftUI7StepperV", "_$s7SwiftUI4LinkV", "_$s7SwiftUI8HelpLinkV", "_$s7SwiftUI12ProgressViewV", "_$s7SwiftUI11ColorPickerV", "_$s7SwiftUI13NSHostingView", "_$s7SwiftUI19NSHostingController", "_$s7SwiftUI22NSHostingSizingOptions", "_$s7SwiftUI18PresentationSizing", "_$s7SwiftUI24FittedPresentationSizing", "_$s7SwiftUI9LazyState", "_$s7SwiftUI8Bindable", "_$s7SwiftUI24EnabledTextSelectability", "_$s7SwiftUI25DisabledTextSelectability", "_$s7SwiftUI14ScrollPosition", "_$s7SwiftUI21ScrollEdgeEffectStyle", "_$s7SwiftUI010TabBarOnlyC9ViewStyle", "_$s7SwiftUI10LazyVStack", "_$s7SwiftUI14SymbolVariants", "_$s7SwiftUI14TintShapeStyle", "_$s7SwiftUI17OpacityTransition", "_$s7SwiftUI16TagValueTraitKey", "_$s7SwiftUI19AccessibilityTraits", "_$s7SwiftUI23AccessibilityFocusState", "_$s7SwiftUI16KeyboardShortcut", "_$s7SwiftUI10ScrollViewV", "_$s7SwiftUI10VSplitViewV", "_$s7SwiftUI10HSplitViewV", "_$s7SwiftUI4GridV", "_$s7SwiftUI7GridRowV", "_$s7SwiftUI12ControlGroupV", "_$s7SwiftUI12OutlineGroupV", "_$s7SwiftUI12TimelineViewV", "_$s7SwiftUI10ButtonRoleV5close", "_$s7SwiftUI12ButtonSizingV", "_$s7SwiftUI11ControlSizeO10extraLarge", "_$s7SwiftUI10SliderTickV", "_$s7SwiftUI4FormV", "_$s7SwiftUI8GroupBoxV", "_$s7SwiftUI11ShadowStyleV", "_$s7SwiftUI13FillShapeViewV", "_$s7SwiftUI14FillShapeStyleV", "_$s7SwiftUI15StrokeShapeViewV", "_$s7SwiftUI14ViewDimensionsV", "_$s7SwiftUI11DragSessionV", "_$s7SwiftUI11DropSessionV", "_$s7SwiftUI12FileDocument", "_$s7SwiftUI29FileDocumentReadConfiguration", "_$s7SwiftUI30FileDocumentWriteConfiguration"):
    rem = [s for s in ce_syms if s.startswith(prefix)]
    if rem:
        print(f"AUDIT-FAIL coteditor: {len(rem)} missing symbols for {prefix}: {rem}", file=sys.stderr)
        sys.exit(1)
for token in ("NSViewRepresentable", "NSViewControllerRepresentable", "ViewModifier", "Environment", "LayoutSubview", "LayoutSubviews", "ViewSpacing", "_LayoutRoot", "DisclosureGroup", "disclosureGroupStyle", "labeledContentStyle", "PrimitiveButtonStyle", "TapGesture", "DragGesture", "_EndedGesture", "_ChangedGesture", "GestureMask", "LocalCoordinateSpace", "onTapGesture", "simultaneousGesture", "BorderedTableStyle", "tableStyle", "PlainListStyle", "BorderedListStyle", "listStyle", "textFieldStyle", "pickerStyle", "toggleStyle", "labelStyle", "labelsHidden", "labelsVisibility", "labelReservedIconWidth", "labelIconToTitleSpacing", "menuStyle", "menuOrder", "contextMenu", "MenuPickerStyle", "InlinePickerStyle", "SegmentedPickerStyle", "RadioGroupPickerStyle", "ButtonToggleStyle", "IconOnlyLabelStyle", "TitleAndIconLabelStyle", "ButtonMenuStyle", "HelpLink", "ProgressView", "ColorPicker", "NSHostingView", "NSHostingController", "NSHostingSizingOptions", "PresentationSizing", "LazyState", "Bindable", "TextSelectability", "textSelection", "focusScope", "ScrollPosition", "ScrollEdgeEffectStyle", "contentMargins", "LazyVStack", "scenePadding", "SymbolVariants", "symbolVariant", "TintShapeStyle", "OpacityTransition", "TagValueTraitKey", "AccessibilityTraits", "AccessibilityFocusState", "monospacedDigit", "listRowSeparator", "keyboardShortcut", "onDeleteCommand", "onExitCommand", "VSplitView", "HSplitView", "GridRow", "ControlGroup", "OutlineGroup", "TimelineView", "ButtonSizing", "SliderTick", "GroupBox", "ShadowStyle", "FillShapeView", "FillShapeStyle", "StrokeShapeView", "ViewDimensions", "DragSession", "FileDocumentReadConfiguration", "FileDocumentWriteConfiguration"):
    rem = [s for s in ce_syms if token in s]
    if rem:
        print(f"AUDIT-FAIL coteditor: {len(rem)} missing symbols for {token}: {rem}", file=sys.stderr)
        sys.exit(1)
rem_ds = [s for s in ce_syms if "DropSession" in s and "CoreTransferable" not in s]
if rem_ds:
    print(f"AUDIT-FAIL coteditor: {len(rem_ds)} non-CoreTransferable DropSession symbols: {rem_ds}", file=sys.stderr)
    sys.exit(1)
rem_lc = [s for s in ce_syms if "LabeledContent" in s and "LocalizedStringResource" not in s]
if rem_lc:
    print(f"AUDIT-FAIL coteditor: {len(rem_lc)} non-LocalizedStringResource LabeledContent symbols: {rem_lc}", file=sys.stderr)
    sys.exit(1)
rem_tf = [s for s in ce_syms if "TextField" in s and "LocalizedStringResource" not in s]
if rem_tf:
    print(f"AUDIT-FAIL coteditor: {len(rem_tf)} non-LocalizedStringResource TextField symbols: {rem_tf}", file=sys.stderr)
    sys.exit(1)
rem_tc = [s for s in ce_syms if "TableColumn" in s and "KeyPathComparator" not in s]
if rem_tc:
    print(f"AUDIT-FAIL coteditor: {len(rem_tc)} non-KeyPathComparator TableColumn symbols: {rem_tc}", file=sys.stderr)
    sys.exit(1)

for token in ("KeyEquivalent", "EventModifiers", "SubmitTriggers", "KeyPress", "AccessibilityAttachmentModifier", "AccessibilityActionKind", "AccessibilityChildBehavior", "OnInsertTableRowModifier", "AnyLocation", "_OffsetEffect", "_TaskModifier", "_TaskValueModifier", "_AnimationModifier", "_ZStackLayout", "_ContentShapeModifier", "_TraitWritingModifier", "_TagTraitWritingModifier", "_ForegroundStyleModifier", "_MatchedGeometryEffect", "PopoverAttachmentAnchor", "DefaultShareLinkLabel", "runtimeIssuesLog", "CoreTransferable", "DeveloperToolsSupport", "ForEach"):
    rem = [s for s in ce_syms if token in s]
    if rem:
        print(f"AUDIT-FAIL coteditor: {len(rem)} missing Cluster15/16 symbols for {token}: {rem}", file=sys.stderr)
        sys.exit(1)

print(f"AUDIT-PASS iterm2_SwiftUI={it_n} (was 28) coteditor_SwiftUI={ce_n} (was 1113; 0 Cluster16 CoreTransferable/ImageResource/ForEach.create)")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-SWIFTUI-ABI-probe"
    _sdk_stage="$GATE_BUILD/sdk-edenos-$_arch"
    _obj="$GATE_BUILD/obj-swiftui-$_arch"

    check_abi_exports "$_arch"

    gate_info "[$_arch] Cross-compiling SwiftUI ABI parity probe against EdenOS SwiftUI"
    if [ "$_arch" = "arm64" ]; then
        _target="arm64-apple-macos14.0"
        _swift_extra=""
    else
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
    fi

    xcrun swiftc -O -parse-as-library \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -target "$_target" -sdk "$HOST_SDK" $_swift_extra \
        -F "$_sdk_stage/System/Library/PrivateFrameworks" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/CoreTransferable.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/Modules" \
        -I "$_sdk_stage/usr/lib/swift" \
        -I "$OC_INC" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -I "$SUICORE_INC" \
        -I "$_obj/spi_inc" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        "$PROBE_SRC" \
        "$EDEN_SYSROOT/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI" \
        "$EDEN_SYSROOT/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore" \
        "$EDEN_SYSROOT/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CoreTransferable.framework/Versions/A/CoreTransferable" \
        "$EDEN_SYSROOT/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/DeveloperToolsSupport" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftObservation.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftUniformTypeIdentifiers.dylib" \
        -framework AppKit -framework QuartzCore -framework CoreGraphics -framework CoreText -framework Foundation -framework UniformTypeIdentifiers \
        -o "$_probe_bin"

    for dep in libswiftCore.dylib libswiftDarwin.dylib libswiftDispatch.dylib libswiftObjectiveC.dylib \
               libswiftCoreFoundation.dylib libswiftCoreGraphics.dylib libswiftFoundation.dylib \
               libswiftObservation.dylib libswiftQuartzCore.dylib libswiftAppKit.dylib \
               libswiftUniformTypeIdentifiers.dylib \
               libswift_Concurrency.dylib libswift_StringProcessing.dylib libswift_errno.dylib; do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$_probe_bin" 2>/dev/null || true
    done
    codesign -f -s - "$_probe_bin" 2>/dev/null || true
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-SWIFTUI-ABI-probe"
    cp -f "$SCRIPT_DIR/HB-APP-swiftui-abi-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-swiftui-abi-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-SWIFTUI-ABI-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-swiftui-abi-gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=180
    [ "$_arch" = "amd64" ] && _timeout=360

    gate_info "[$_arch] Building cold boot image"
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running SwiftUI ABI parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SWIFTUI-ABI-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
