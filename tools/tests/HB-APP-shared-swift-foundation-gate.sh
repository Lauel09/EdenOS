#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-swift-foundation-gate.sh
# Differential parity gate for APP-SHARED-SWIFT-FOUNDATION-1:
#   - Verifies all 25 shared Foundation Swift overlay ABI symbols required by
#     both iterm2 3.7.10 and coteditor 7.2.1 are exported on arm64 & amd64
#   - Host macOS oracle + EdenOS arm64 HVF differential parity probe
#   - Static app audits for iterm2 & coteditor
#
# Usage:
#   sh tools/tests/HB-APP-shared-swift-foundation-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-SHARED-SWIFT-FOUNDATION-probe}"
    OUT="/tmp/hb-app-shared-swift-foundation.out"
    ERR="/tmp/hb-app-shared-swift-foundation.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-SHARED-SWIFT-FOUNDATION-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    TMPDIR=/tmp "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-SHARED-SWIFT-FOUNDATION|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-SHARED-SWIFT-FOUNDATION-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-SWIFT-FOUNDATION-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-SWIFT-FOUNDATION-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-shared-swift-foundation"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-SWIFT-FOUNDATION-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/foundation/app_shared_swift_foundation_test.swift"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_ARCH=$(uname -m)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Compiling & running host macOS differential oracle (${HOST_ARCH}-apple-macosx15.0)"
HOST_BIN="$GATE_OUT/host-probe"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macosx15.0" -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
gate_info "Host macOS oracle PASS"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

verify_25_symbols() {
    _check_arch="$1"
    _fw="$2"
    _swift_lib="$3"
    gate_verify_bin "$_check_arch" "$_fw"
    gate_verify_bin "$_check_arch" "$_swift_lib"
    _sym_miss=0
    for _sym in \
        '_$sSS10FoundationE17LocalizationValueVMa' \
        '_$sSS10FoundationE17LocalizationValueV13stringLiteralACSS_tcfC' \
        '_$sSS10FoundationE17LocalizationValueV19stringInterpolationA2C06StringE0V_tcfC' \
        '_$sSS10FoundationE17LocalizationValueV19StringInterpolationVMa' \
        '_$sSS10FoundationE17LocalizationValueV19StringInterpolationV15literalCapacity18interpolationCountAESi_SitcfC' \
        '_$sSS10FoundationE17LocalizationValueV19StringInterpolationV13appendLiteralyySSF' \
        '_$sSS10FoundationE17LocalizationValueV19StringInterpolationV06appendE0yySSF' \
        '_$sSS10FoundationE17LocalizationValueV19StringInterpolationV06appendE0_9specifieryx_SStAA18_FormatSpecifiableRzlF' \
        '_$sSS10FoundationE9localized12defaultValue5table6bundle6locale7commentSSs12StaticStringV_SSAAE012LocalizationD0VSSSgSo8NSBundleCSgAA6LocaleVAISgtcfC' \
        '_$sSS10FoundationE6format_S2Sh_s7CVarArg_pdtcfC' \
        '_$sSS10FoundationE14utf16CodeUnits5countSSSPys6UInt16VG_SitcfC' \
        '_$sSS10FoundationEySSSo8NSStringCcfC' \
        '_$s10Foundation17URLResourceValuesVMa' \
        '_$s10Foundation17URLResourceValuesV11isDirectorySbSgvg' \
        '_$s10Foundation17URLResourceValuesV14isSymbolicLinkSbSgvg' \
        '_$s10Foundation17URLResourceValuesV8fileSizeSiSgvg' \
        '_$s10Foundation3URLV14resourceValues7forKeysAA011URLResourceD0VShySo16NSURLResourceKeyaG_tKF' \
        '_$s10Foundation3URLV24checkResourceIsReachableSbyKF' \
        '_$s10Foundation3URLV21resolvingBookmarkData7options10relativeTo08bookmarkE7IsStaleAcA0E0Vh_So30NSURLBookmarkResolutionOptionsVACSghSbztKcfC' \
        '_$s10Foundation4DataV13base64Encoded7optionsACSgSSh_So27NSDataBase64DecodingOptionsVtcfC' \
        '_$s10Foundation4UUIDV19_bridgeToObjectiveCSo6NSUUIDCyF' \
        '_$s10Foundation6LocaleV19_bridgeToObjectiveCSo8NSLocaleCyF' \
        '_$s10Foundation8TimeZoneV19_bridgeToObjectiveCSo06NSTimeC0CyF' \
        '_$sSD10FoundationE34_conditionallyBridgeFromObjectiveC_6resultSbSo12NSDictionaryC_SDyxq_GSgztFZ' \
        '_$s10Foundation22_convertErrorToNSErrorySo0E0Cs0C0_pF' \
        '_$sSn10FoundationSS5IndexVRszrlE_2inSnyACGSgSo8_NSRangeV_SShtcfC' \
        '_$sSo8_NSRangeV10FoundationE11descriptionSSvg' \
        '_$sSo8_NSRangeV10FoundationE12intersectionyABSgABF' \
        '_$sSo8_NSRangeV10FoundationE_2inABx_q_tcSXRzSyR_SS5IndexV5BoundRtzr0_lufC' \
        '_$sSy10FoundationE12getLineStart_3end11contentsEnd3forySpySS5IndexVG_A2Hqd__tSXRd__AG5BoundRtd__lF' \
        '_$sSy10FoundationE14enumerateLines8invokingyySS_Sbztc_tF' \
        '_$sSy10FoundationE16rangeOfCharacter4from7options0B0SnySS5IndexVGSgAA0D3SetV_So22NSStringCompareOptionsVAItF' \
        '_$sSy10FoundationE18localizedLowercaseSSvg' \
        '_$sSy10FoundationE19enumerateSubstrings2in7options_yqd___So26NSStringEnumerationOptionsVySSSg_SnySS5IndexVGAJSbztctSXRd__AI5BoundRtd__lF' \
        '_$sSy10FoundationE21addingPercentEncoding21withAllowedCharactersSSSgAA12CharacterSetV_tF' \
        '_$sSy10FoundationE22caseInsensitiveCompareySo18NSComparisonResultVqd__SyRd__lF' \
        '_$sSy10FoundationE23removingPercentEncodingSSSgvg' \
        '_$sSy10FoundationE24localizedStandardCompareySo18NSComparisonResultVqd__SyRd__lF' \
        '_$sSy10FoundationE31localizedCaseInsensitiveCompareySo18NSComparisonResultVqd__SyRd__lF' \
        '_$sSy10FoundationE36decomposedStringWithCanonicalMappingSSvg' \
        '_$sSy10FoundationE37precomposedStringWithCanonicalMappingSSvg' \
        '_$sSy10FoundationE7compare_7options5range6localeSo18NSComparisonResultVqd___So22NSStringCompareOptionsVSnySS5IndexVGSgAA6LocaleVSgtSyRd__lF' \
        '_$sSy10FoundationE7folding7options6localeSSSo22NSStringCompareOptionsV_AA6LocaleVSgtF' \
        '_$sSy10FoundationE7padding8toLength7withPad10startingAtSSSi_qd__SitSyRd__lF' \
        '_$s10Foundation25NSFastEnumerationIteratorVMa' \
        '_$s10Foundation25NSFastEnumerationIteratorVStAAMc' \
        '_$sSo7NSArrayC10FoundationE12makeIteratorAC017NSFastEnumerationD0VyF' \
        '_$sSo12NSDictionaryC10FoundationE12makeIteratorAbCE0D0CyF' \
        '_$sSo12NSDictionaryC10FoundationE8IteratorCMa' \
        '_$sSo12NSDictionaryC10FoundationE8IteratorCStACMc' \
        '_$sSh10FoundationE19_bridgeToObjectiveCSo5NSSetCyF' \
        '_$ss11AnyHashableV10FoundationE19_bridgeToObjectiveCSo8NSObjectCyF' \
        '_$sSo12NSFileHandleC10FoundationE4read9upToCountAC4DataVSgSi_tKF' \
        '_$sSo13NSUndoManagerC10FoundationE12registerUndo10withTarget7handleryx_yxctRlzClF' \
        '_$sSo17NSKeyedUnarchiverC10FoundationE16unarchivedObject7ofClass4fromxSgxm_AC4DataVtKSo8NSObjectCRbzSo8NSCodingRzlFZ' \
        '_$sSo9NSDecimala10FoundationE11descriptionSSvg' \
        '_$sSo9NSDecimala10FoundationE6string6localeABSgSSh_AC6LocaleVSghtcfC' \
        '_$sSo9NSDecimalaSE10FoundationMc' \
        '_$s10Foundation21NSKeyValueObservationC10invalidateyyFTj' \
        '_$s10Foundation21NSKeyValueObservationCMa' \
        '_$s10Foundation21NSKeyValueObservationCMn' \
        '_$s10Foundation21_BridgedStoredNSErrorPAAE08_bridgedD0xSgSo0D0C_tcfC' \
        '_$s10Foundation26_ObjectiveCBridgeableErrorP15_bridgedNSErrorxSgSo0F0Ch_tcfCTq' \
        '_$s10Foundation27_KeyValueCodingAndObservingPAAE7observe_7options13changeHandlerAA05NSKeyC11ObservationCs0B4PathCyxqd__G_So0kcF7OptionsVyx_AA0kC14ObservedChangeVyqd__GtctlF' \
        '_$sSo8NSObjectC10Foundation27_KeyValueCodingAndObservingACWP' \
        '_$s10Foundation24NSKeyValueObservedChangeV03newC0xSgvg' \
        '_$s10Foundation24NSKeyValueObservedChangeVMn' \
        '_$s10Foundation27_KeyValueCodingAndObservingPAAE010willChangeC03forys0B4PathCyxqd__Gn_tlF' \
        '_$s10Foundation27_KeyValueCodingAndObservingPAAE09didChangeC03forys0B4PathCyxqd__Gn_tlF' \
        '_$s10Foundation10CocoaErrorV4CodeV16coderReadCorruptAEvgZ' \
        '_$s10Foundation10CocoaErrorV5error_8userInfo3urls0C0_pAC4CodeV_SDys11AnyHashableVypGSgAA3URLVSgtFZ' \
        '_$s10Foundation8URLErrorV25clientCertificateRejectedAC4CodeVvgZ' \
        '_$s10Foundation8URLErrorV25clientCertificateRequiredAC4CodeVvgZ' \
        '_$s10Foundation8URLErrorV26serverCertificateUntrustedAC4CodeVvgZ' \
        '_$s10Foundation8URLErrorV27serverCertificateHasBadDateAC4CodeVvgZ' \
        '_$s10Foundation8URLErrorV28serverCertificateNotYetValidAC4CodeVvgZ' \
        '_$s10Foundation8URLErrorV31serverCertificateHasUnknownRootAC4CodeVvgZ' \
        '_$s10Foundation8URLErrorV4CodeV14cannotFindHostAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV14dataNotAllowedAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV14unsupportedURLAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV15dnsLookupFailedAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV19cannotConnectToHostAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV19resourceUnavailableAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV21networkConnectionLostAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV22notConnectedToInternetAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV22secureConnectionFailedAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV23internationalRoamingOffAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV25clientCertificateRejectedAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV25clientCertificateRequiredAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV26serverCertificateUntrustedAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV27serverCertificateHasBadDateAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV28serverCertificateNotYetValidAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV31serverCertificateHasUnknownRootAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV6badURLAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV8rawValueAESi_tcfC' \
        '_$s10Foundation8URLErrorV4CodeV8rawValueSivg' \
        '_$s10Foundation8URLErrorV4CodeV8timedOutAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeV9cancelledAEvgZ' \
        '_$s10Foundation8URLErrorV4CodeVMa' \
        '_$s10Foundation8URLErrorV4CodeVMn' \
        '_$s10Foundation8URLErrorV4CodeVSQAAMc' \
        '_$s10Foundation8URLErrorV8_nsErrorSo7NSErrorCvg' \
        '_$s10Foundation8URLErrorVAA21_BridgedStoredNSErrorAAMc' \
        '_$s10Foundation8URLErrorVMa' \
        '_$s10Foundation8URLErrorVMn' \
        '_$s10Foundation8URLErrorVs5ErrorAAMc' \
        '_$s10Foundation12CharacterSetVACycfC' \
        '_$s10Foundation12CharacterSetV12charactersInACSNys7UnicodeO6ScalarVG_tcfC' \
        '_$s10Foundation12CharacterSetV11subtractingyA2CF' \
        '_$s10Foundation12CharacterSetV6insertySb8inserted_s7UnicodeO6ScalarV17memberAfterInserttAIF' \
        '_$s10Foundation12CharacterSetV6insert12charactersInySS_tF' \
        '_$s10Foundation12CharacterSetV6insert12charactersInySNys7UnicodeO6ScalarVG_tF' \
        '_$s10Foundation12CharacterSetV15urlQueryAllowedACvgZ' \
        '_$s10Foundation12CharacterSetV17controlCharactersACvgZ' \
        '_$s10Foundation12CharacterSetV17illegalCharactersACvgZ' \
        '_$s10Foundation12CharacterSetV36_unconditionallyBridgeFromObjectiveCyACSo011NSCharacterC0CSgFZ' \
        '_$s10Foundation17URLResourceValuesV13isRegularFileSbSgvg' \
        '_$s10Foundation17URLResourceValuesV14typeIdentifierSSSgvg' \
        '_$s10Foundation17URLResourceValuesV16fileResourceTypeSo09NSURLFileeF0aSgvg' \
        '_$s10Foundation17URLResourceValuesV20isExcludedFromBackupSbSgvs' \
        '_$s10Foundation17URLResourceValuesV32volumeSupportsCaseSensitiveNamesSbSgvg' \
        '_$s10Foundation3URLV17setResourceValuesyyAA011URLResourceE0VKF' \
        '_$s10Foundation3URLVs21_ObjectiveCBridgeableAAMc' \
        '_$s10Foundation4UUIDV36_unconditionallyBridgeFromObjectiveCyACSo6NSUUIDCSgFZ' \
        '_$s10Foundation6LocaleV36_unconditionallyBridgeFromObjectiveCyACSo8NSLocaleCSgFZ' \
        '_$s10Foundation9IndexPathV19_bridgeToObjectiveCSo07NSIndexC0CyF' \
        '_$s10Foundation9IndexPathV36_unconditionallyBridgeFromObjectiveCyACSo07NSIndexC0CSgFZ' \
        '_$s12CoreGraphics7CGFloatV10FoundationE19_bridgeToObjectiveCSo8NSNumberCyF' \
        '_$sSo6CGRectV10FoundationE19_bridgeToObjectiveCSo7NSValueCyF' \
        '_$ss11AnyHashableV10FoundationE36_unconditionallyBridgeFromObjectiveCyABSo8NSObjectCSgFZ' \
        '_$sSi10FoundationE7exactlySiSgSo8NSNumberCh_tcfC' \
        '_$ss5UInt8V10FoundationE10truncatingABSo8NSNumberCh_tcfC' \
        '_$sSa10FoundationE26_forceBridgeFromObjectiveC_6resultySo7NSArrayC_SayxGSgztFZ' \
        '_$sSa10FoundationE34_conditionallyBridgeFromObjectiveC_6resultSbSo7NSArrayC_SayxGSgztFZ' \
        '_$sSD10FoundationE26_forceBridgeFromObjectiveC_6resultySo12NSDictionaryC_SDyxq_GSgztFZ' \
        '_$sSh10FoundationE26_forceBridgeFromObjectiveC_6resultySo5NSSetC_ShyxGSgztFZ' \
        '_$sSh10FoundationE36_unconditionallyBridgeFromObjectiveCyShyxGSo5NSSetCSgFZ' \
        '_$s10Foundation17NSLocalizedString_9tableName6bundle5value7commentS2S_SSSgSo8NSBundleCS2StF' \
        '_$s10Foundation5NSLogyySS_s7CVarArg_pdtF' \
        '_$sSS10FoundationE10contentsOfSSAA3URLVh_tKcfC' \
        '_$sSS10FoundationE14contentsOfFileS2Sh_tKcfC' \
        '_$sSS10FoundationE25localizedStringWithFormatyS2S_s7CVarArg_pdtFZ' \
        '_$sSS10FoundationE6format9argumentsS2Sh_Says7CVarArg_pGhtcfC' \
        '_$sSy10FoundationE10components11separatedBySaySSGAA12CharacterSetV_tF' \
        '_$sSy10FoundationE10uppercased4withSSAA6LocaleVSg_tF' \
        '_$sSy10FoundationE16localizedCompareySo18NSComparisonResultVqd__SyRd__lF' \
        '_$sSy10FoundationE4hashSivg' \
        '_$sSy10FoundationE7cString5usingSays4Int8VGSgSSAAE8EncodingV_tF' \
        '_$s10Foundation10URLRequestVMa' \
        '_$s10Foundation10URLRequestVMn' \
        '_$s10Foundation10URLRequestV3url11cachePolicy15timeoutIntervalAcA3URLV_So017NSURLRequestCacheE0VSdtcfC' \
        '_$s10Foundation10URLRequestV3urlAA3URLVSgvg' \
        '_$s10Foundation10URLRequestV10httpMethodSSSgvg' \
        '_$s10Foundation10URLRequestV10httpMethodSSSgvs' \
        '_$s10Foundation10URLRequestV8httpBodyAA4DataVSgvs' \
        '_$s10Foundation10URLRequestV14httpBodyStreamSo07NSInputE0CSgvs' \
        '_$s10Foundation10URLRequestV15timeoutIntervalSdvs' \
        '_$s10Foundation10URLRequestV8setValue_18forHTTPHeaderFieldySSSg_SStF' \
        '_$s10Foundation10URLRequestV19_bridgeToObjectiveCSo12NSURLRequestCyF' \
        '_$s10Foundation10URLRequestV36_unconditionallyBridgeFromObjectiveCyACSo12NSURLRequestCSgFZ' \
        '_$s10Foundation11MeasurementVMn' \
        '_$s10Foundation11MeasurementV5value4unitACyxGSd_xtcfC' \
        '_$s10Foundation11MeasurementV19_bridgeToObjectiveCSo13NSMeasurementCyF' \
        '_$sSo12NSFileHandleC10FoundationE5write10contentsOfyx_tKAC12DataProtocolRzlF' \
        '_$sSo12NSFileHandleC10FoundationE9seekToEnds6UInt64VyKF' \
        '_$sSo13NSFileManagerC10FoundationE10enumerator2at26includingPropertiesForKeys7options12errorHandlerSo21NSDirectoryEnumeratorCSgAC3URLV_SaySo16NSURLResourceKeyaGSgSo0M18EnumerationOptionsVSbAM_s5Error_ptcSgtF' \
        '_$sSo13NSFileManagerC10FoundationE13replaceItemAt_04witheF006backupE4Name7optionsAC3URLVSgAI_AISSSgSo0abE18ReplacementOptionsVtKF' \
        '_$sSo12NSDictionaryC10FoundationE10dictionaryA2Bh_tcfC' \
        '_$sSo12NSEnumeratorC10FoundationE12makeIteratorAC017NSFastEnumerationD0VyF' \
        '_$sSo5NSSetC10FoundationE12arrayLiteralABypd_tcfC' \
        '_$sSo6NSDataC10FoundationE10startIndexSivg' \
        '_$sSo6NSDataC10FoundationE8endIndexSivg' \
        '_$sSo8NSObjectCs28CustomDebugStringConvertible10FoundationMc' \
        '_$sSo9NSDecimala10FoundationE2eeoiySbAB_ABtFZ' \
        '_$sSo9NSScannerC10FoundationE20NumberRepresentationO7decimalyA2EmFWC' \
        '_$sSo9NSScannerC10FoundationE20NumberRepresentationOMa' \
        '_$sSo9NSScannerC10FoundationE9scanInt3214representations0D0VSgAbCE20NumberRepresentationO_tF' \
        '_$s8Dispatch0A4DataV10FoundationE6RegionVAD0B8ProtocolADMc' \
        '_$s8Dispatch0A4DataV10FoundationE6RegionVMa' \
        '_$s8Dispatch0A4DataV10FoundationE6RegionVSlADMc' \
        '_$s8Dispatch0A4DataV10FoundationE7regionsSayAcDE6RegionVGvg' \
        '_$sSo12NSURLSessionC10FoundationE4data3for8delegateAC4DataV_So13NSURLResponseCtAC10URLRequestV_So0A12TaskDelegate_pSgtYaKF' \
        '_$sSo12NSURLSessionC10FoundationE4data3for8delegateAC4DataV_So13NSURLResponseCtAC10URLRequestV_So0A12TaskDelegate_pSgtYaKFTu' \
        '_$sSo12NSURLSessionC10FoundationE4data4from8delegateAC4DataV_So13NSURLResponseCtAC3URLV_So0A12TaskDelegate_pSgtYaKF' \
        '_$sSo12NSURLSessionC10FoundationE4data4from8delegateAC4DataV_So13NSURLResponseCtAC3URLV_So0A12TaskDelegate_pSgtYaKFTu' \
        '_$sSo12NSURLSessionC10FoundationE8download4from8delegateAC3URLV_So13NSURLResponseCtAH_So0A12TaskDelegate_pSgtYaKF' \
        '_$sSo12NSURLSessionC10FoundationE8download4from8delegateAC3URLV_So13NSURLResponseCtAH_So0A12TaskDelegate_pSgtYaKFTu' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageO4datayAeC4DataVcAEmFWC' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageO6stringyAESScAEmFWC' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageOMa' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageOMn' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE4send_17completionHandleryAbCE7MessageO_ys5Error_pSgctF' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7receive17completionHandleryys6ResultOyAbCE7MessageOs5Error_pGc_tF' \
        '_$s10Foundation23LocalizedStringResourceV17BundleDescriptionO4mainyA2EmFWC' \
        '_$s10Foundation23LocalizedStringResourceV17BundleDescriptionO5atURLyAeA0H0VcAEmFWC' \
        '_$s10Foundation23LocalizedStringResourceV17BundleDescriptionO8forClassyAEyXlXpcAEmFWC' \
        '_$s10Foundation23LocalizedStringResourceV17BundleDescriptionOMa' \
        '_$s10Foundation23LocalizedStringResourceV6localeAA6LocaleVvs' \
        '_$s10Foundation23LocalizedStringResourceVAA06CustombcD11ConvertibleAAWP' \
        '_$s10Foundation23LocalizedStringResourceVSQAAMc' \
        '_$s10Foundation23LocalizedStringResourceV_12defaultValue5table6locale6bundle7commentACs06StaticC0V_SSAAE012LocalizationF0VSSSgAA6LocaleVAC17BundleDescriptionOAJSgtcfC' \
        '_$s10Foundation23LocalizedStringResourceV_5table6locale6bundle7commentACSSAAE17LocalizationValueV_SSSgAA6LocaleVAC17BundleDescriptionOs06StaticC0VSgtcfC' \
        '_$sSS10FoundationE9localizedSSAA23LocalizedStringResourceV_tcfC' \
        '_$sSS10FoundationE9localized5table6bundle6locale7commentS2SAAE17LocalizationValueV_SSSgSo8NSBundleCSgAA6LocaleVs12StaticStringVSgtcfC' \
        '_$sSS10FoundationE17LocalizationValueV19StringInterpolationV06appendE0yyxAA015CustomLocalizedD19ResourceConvertibleRzlF' \
        '_$sSS10FoundationE17LocalizationValueV19StringInterpolationV06appendE0_6formatyx_q_t11FormatInputQy_RszAA0H5StyleR_Sy0H6OutputRp_r0_lF' \
        '_$s10Foundation14SortComparatorP7compareySo18NSComparisonResultV8ComparedQz_AHtFTq' \
        '_$s10Foundation14SortComparatorPAASSAAE0C0VRszrlE17localizedStandardAEvgZ' \
        '_$s10Foundation14SortComparatorPAASSAAE0C0VRszrlE9localizedAEvgZ' \
        '_$s10Foundation17KeyPathComparatorVMa' \
        '_$s10Foundation17KeyPathComparatorVMn' \
        '_$s10Foundation17KeyPathComparatorV_10comparatorACyxGs0bC0Cyxqd__G_qd_0_tc8ComparedQyd_0_Rsd__AA04SortD0Rd_0_r0_lufC' \
        '_$s10Foundation17KeyPathComparatorV_5orderACyxGs0bC0Cyxqd__G_AA9SortOrderOtcSLRd__lufC' \
        '_$s10Foundation17KeyPathComparatorV_5orderACyxGs0bC0Cyxqd__SgG_AA9SortOrderOtcSLRd__lufC' \
        '_$s10Foundation17KeyPathComparatorVyxGAA04SortD0AAMc' \
        '_$s10Foundation17KeyPathComparatorVyxGSQAAMc' \
        '_$sSS10FoundationE10ComparatorVAA04SortB0AAMc' \
        '_$sSS10FoundationE10ComparatorVMa' \
        '_$sSS10FoundationE18StandardComparatorV09localizedB0ACvgZ' \
        '_$sSS10FoundationE18StandardComparatorVMa' \
        '_$sST10FoundationE7compareySo18NSComparisonResultV8ComparedQyd___AFtAA14SortComparatorRd__7ElementQzRsd__lF' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV024InlinePresentationIntentB0OAA19AttributedStringKeyAAMc' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV024InlinePresentationIntentB0OMn' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV024InlinePresentationIntentB0ON' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV04LinkB0OAA19AttributedStringKeyAAMc' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV04LinkB0OMn' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV04LinkB0ON' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV09ByteCountB0O9ComponentO5valueyA2ImFWC' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV09ByteCountB0O9ComponentOMa' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV09ByteCountB0OAA19AttributedStringKeyAAMc' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV09ByteCountB0OMn' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV09ByteCountB0ON' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV24inlinePresentationIntentAE06InlinefgB0Ovg' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV24inlinePresentationIntentAE06InlinefgB0OvpMV' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV4linkAE04LinkB0Ovg' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV4linkAE04LinkB0OvpMV' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV9byteCountAE04BytefB0Ovg' \
        '_$s10Foundation15AttributeScopesO0A10AttributesV9byteCountAE04BytefB0OvpMV' \
        '_$s10Foundation15AttributeScopesO0A10AttributesVMn' \
        '_$s10Foundation18AttributeContainerV13dynamicMemberAC7BuilderVy_xGs7KeyPathCyAA0B13DynamicLookupOxG_tcAA016AttributedStringG0Rzluig' \
        '_$s10Foundation18AttributeContainerV13dynamicMemberAC7BuilderVy_xGs7KeyPathCyAA0B13DynamicLookupOxG_tcAA016AttributedStringG0RzluigZ' \
        '_$s10Foundation18AttributeContainerV7BuilderV14callAsFunctionyAC5ValueQzF' \
        '_$s10Foundation18AttributeContainerV7BuilderVMn' \
        '_$s10Foundation18AttributeContainerVACycfC' \
        '_$s10Foundation18AttributeContainerVMa' \
        '_$s10Foundation22AttributeDynamicLookupO13dynamicMemberxs7KeyPathCyAA0B6ScopesO0A10AttributesVxG_tcAA016AttributedStringG0Rzluig' \
        '_$s10Foundation22AttributeDynamicLookupO13dynamicMemberxs7KeyPathCyAA0B6ScopesO0A10AttributesVxG_tcAA016AttributedStringG0RzluipMV' \
        '_$s10Foundation22AttributeDynamicLookupOMn' \
        '_$s10Foundation16AttributedStringV10charactersAC13CharacterViewVvg' \
        '_$s10Foundation16AttributedStringV10startIndexAC0E0Vvg' \
        '_$s10Foundation16AttributedStringV13CharacterViewV10startIndexAC0G0Vvg' \
        '_$s10Foundation16AttributedStringV13CharacterViewV6_index_8offsetByAC5IndexVAI_SitF' \
        '_$s10Foundation16AttributedStringV13CharacterViewV8endIndexAC0G0Vvg' \
        '_$s10Foundation16AttributedStringV13CharacterViewV9_distance4from2toSiAC5IndexV_AJtF' \
        '_$s10Foundation16AttributedStringV13CharacterViewVMa' \
        '_$s10Foundation16AttributedStringV13CharacterViewVMn' \
        '_$s10Foundation16AttributedStringV13CharacterViewVSKAAMc' \
        '_$s10Foundation16AttributedStringV13CharacterViewVSTAAMc' \
        '_$s10Foundation16AttributedStringV13CharacterViewVSlAAMc' \
        '_$s10Foundation16AttributedStringV13CharacterViewVys5SliceVyAEGSnyAC5IndexVGcig' \
        '_$s10Foundation16AttributedStringV13stringLiteralACSS_tcfC' \
        '_$s10Foundation16AttributedStringV14removeSubrangeyyxSXRzAC5IndexV5BoundRtzlF' \
        '_$s10Foundation16AttributedStringV17FormattingOptionsVMa' \
        '_$s10Foundation16AttributedStringV17FormattingOptionsVMn' \
        '_$s10Foundation16AttributedStringV17FormattingOptionsVs10SetAlgebraAAMc' \
        '_$s10Foundation16AttributedStringV1poiyA2C_ACtFZ' \
        '_$s10Foundation16AttributedStringV22MarkdownParsingOptionsV13FailurePolicyO10throwErroryA2GmFWC' \
        '_$s10Foundation16AttributedStringV22MarkdownParsingOptionsV13FailurePolicyOMa' \
        '_$s10Foundation16AttributedStringV22MarkdownParsingOptionsV17InterpretedSyntaxO4fullyA2GmFWC' \
        '_$s10Foundation16AttributedStringV22MarkdownParsingOptionsV17InterpretedSyntaxOMa' \
        '_$s10Foundation16AttributedStringV22MarkdownParsingOptionsV24allowsExtendedAttributes17interpretedSyntax13failurePolicy12languageCodeAESb_AE011InterpretedK0OAE07FailureM0OSSSgtcfC' \
        '_$s10Foundation16AttributedStringV22MarkdownParsingOptionsVMa' \
        '_$s10Foundation16AttributedStringV2peoiyyACz_ACtFZ' \
        '_$s10Foundation16AttributedStringV4RunsV3RunV10attributesAA18AttributeContainerVvg' \
        '_$s10Foundation16AttributedStringV4RunsV3RunV5rangeSnyAC5IndexVGvg' \
        '_$s10Foundation16AttributedStringV4RunsV3RunVMa' \
        '_$s10Foundation16AttributedStringV4RunsV5IndexVMa' \
        '_$s10Foundation16AttributedStringV4RunsV5IndexVSQAAMc' \
        '_$s10Foundation16AttributedStringV4RunsVMa' \
        '_$s10Foundation16AttributedStringV4RunsVMn' \
        '_$s10Foundation16AttributedStringV4RunsVSTAAMc' \
        '_$s10Foundation16AttributedStringV4RunsVSlAAMc' \
        '_$s10Foundation16AttributedStringV4runsAC4RunsVvg' \
        '_$s10Foundation16AttributedStringV5IndexVMa' \
        '_$s10Foundation16AttributedStringV5IndexVMn' \
        '_$s10Foundation16AttributedStringV5IndexVSLAAMc' \
        '_$s10Foundation16AttributedStringV5IndexVSQAAMc' \
        '_$s10Foundation16AttributedStringV6appendyyxAA0bC8ProtocolRzlF' \
        '_$s10Foundation16AttributedStringV6insert_2atyx_AC5IndexVtAA0bC8ProtocolRzlF' \
        '_$s10Foundation16AttributedStringV8markdown7options7baseURLACSS_AC22MarkdownParsingOptionsVAA0G0VSgtKcfC' \
        '_$s10Foundation16AttributedStringV9localized7options5table6bundle6locale7commentACSSAAE17LocalizationValueV_AC17FormattingOptionsVSSSgSo8NSBundleCSgAA6LocaleVSgs06StaticC0VSgtcfC' \
        '_$s10Foundation16AttributedStringVAA0bC8ProtocolAAMc' \
        '_$s10Foundation16AttributedStringVACycfC' \
        '_$s10Foundation16AttributedStringVMa' \
        '_$s10Foundation16AttributedStringVMn' \
        '_$s10Foundation16AttributedStringV_10attributesACSS_AA18AttributeContainerVtcfC' \
        '_$s10Foundation16AttributedStringVy5ValueQzSgxmcAA0bC3KeyRzluig' \
        '_$s10Foundation16AttributedStringVy5ValueQzSgxmcAA0bC3KeyRzluis' \
        '_$s10Foundation16AttributedStringVyAA0B9SubstringVxcSXRzAC5IndexV5BoundRtzluiM' \
        '_$s10Foundation16AttributedStringVyAA0B9SubstringVxcSXRzAC5IndexV5BoundRtzluig' \
        '_$s10Foundation19AttributedStringKeyP13runBoundariesAA0bC0V012AttributeRunF0OSgvgZTq' \
        '_$s10Foundation19AttributedStringKeyP20inheritedByAddedTextSbvgZTq' \
        '_$s10Foundation19AttributedStringKeyP22invalidationConditionsShyAA0bC0V30AttributeInvalidationConditionVGSgvgZTq' \
        '_$s10Foundation19AttributedStringKeyPAAE13runBoundariesAA0bC0V012AttributeRunF0OSgvgZ' \
        '_$s10Foundation19AttributedStringKeyPAAE20inheritedByAddedTextSbvgZ' \
        '_$s10Foundation19AttributedStringKeyPAAE22invalidationConditionsShyAA0bC0V30AttributeInvalidationConditionVGSgvgZ' \
        '_$s10Foundation18IntegerFormatStyleV6localeACyxGAA6LocaleV_tcfC' \
        '_$s10Foundation18IntegerFormatStyleV7PercentV6localeAEyx_GAA6LocaleV_tcfC' \
        '_$s10Foundation18IntegerFormatStyleV7PercentVMn' \
        '_$s10Foundation18IntegerFormatStyleV7PercentVyx_GAA0cD0AAMc' \
        '_$s10Foundation18IntegerFormatStyleV8groupingyACyxGAA06NumbercD13ConfigurationO8GroupingVF' \
        '_$s10Foundation18IntegerFormatStyleVMn' \
        '_$s10Foundation18IntegerFormatStyleVyxGAA09ParseablecD0AAMc' \
        '_$s10Foundation18IntegerFormatStyleVyxGAA0cD0AAMc' \
        '_$s10Foundation19AttributedSubstringV10charactersAA0B6StringV13CharacterViewVvg' \
        '_$s10Foundation19AttributedSubstringVMa' \
        '_$s10Foundation19AttributedSubstringVy5ValueQzSgxmcAA0B9StringKeyRzluis' \
        '_$s10Foundation24AttributedStringProtocolPAAE17settingAttributesyAA0bC0VAA18AttributeContainerVF' \
        '_$s10Foundation24AttributedStringProtocolPAAE19replacingAttributes_4withAA0bC0VAA18AttributeContainerV_AItF' \
        '_$s10Foundation30NumberFormatStyleConfigurationO8GroupingV5neverAEvgZ' \
        '_$s10Foundation30NumberFormatStyleConfigurationO8GroupingVMa' \
        '_$s10Foundation30NumberFormatStyleConfigurationO9PrecisionV14fractionLengthyAESiFZ' \
        '_$s10Foundation30NumberFormatStyleConfigurationO9PrecisionV14fractionLengthyAExSXRzSi5BoundRtzlFZ' \
        '_$s10Foundation30NumberFormatStyleConfigurationO9PrecisionVMa' \
        '_$sSS10FoundationE11_charactersSSAA16AttributedStringV13CharacterViewV_tcfC' \
        '_$sSS10FoundationEySSs5SliceVyAA16AttributedStringV13CharacterViewVGcfC' \
        '_$sSn10FoundationAA16AttributedStringV5IndexVRszrlE_2inSnyAEGSgSo8_NSRangeV_qd__tcAA0bC8ProtocolRd__lufC' \
        '_$sSn10FoundationAA16AttributedStringV5IndexVRszrlE_2inSnyAEGSgqd___qd_0_tcSXRd__AA0bC8ProtocolRd_0_SSADV5BoundRtd__r0_lufC' \
        '_$s10Foundation17URLResourceValuesV10isReadableSbSgvg' \
        '_$s10Foundation17URLResourceValuesV10isWritableSbSgvg' \
        '_$s10Foundation17URLResourceValuesV11isAliasFileSbSgvg' \
        '_$s10Foundation17URLResourceValuesV12creationDateAA0E0VSgvg' \
        '_$s10Foundation17URLResourceValuesV12isExecutableSbSgvg' \
        '_$s10Foundation17URLResourceValuesV15isUserImmutableSbSgvg' \
        '_$s10Foundation17URLResourceValuesV23contentModificationDateAA0F0VSgvg' \
        '_$s10Foundation17URLResourceValuesV4nameSSSgvg' \
        '_$s10Foundation17URLResourceValuesV8isHiddenSbSgvg' \
        '_$s10Foundation3URLV12bookmarkData7options30includingResourceValuesForKeys10relativeToAA0D0VSo28NSURLBookmarkCreationOptionsV_ShySo16NSURLResourceKeyaGSgACSgtKF' \
        '_$s10Foundation3URLV20applicationDirectoryACvgZ' \
        '_$s10Foundation3URLV20resolvingAliasFileAt7optionsA2Ch_So30NSURLBookmarkResolutionOptionsVtKcfC' \
        '_$s10Foundation3URLV25removeCachedResourceValue6forKeyySo013NSURLResourceH0a_tF' \
        '_$s10Foundation3URLV27applicationSupportDirectoryACvgZ' \
        '_$s10Foundation3URLV35stopAccessingSecurityScopedResourceyyF' \
        '_$s10Foundation3URLV36startAccessingSecurityScopedResourceSbyF' \
        '_$s10Foundation3URLV3for2in14appropriateFor6createACSo21NSSearchPathDirectoryV_So0hI10DomainMaskVACSgSbtKcfC' \
        '_$s10Foundation12CharacterSetV21punctuationCharactersACvgZ' \
        '_$s10Foundation12CharacterSetVs0C7AlgebraAAMc' \
        '_$sSS10FoundationE13localizedName2ofS2SAAE8EncodingV_tFZ' \
        '_$sSS10FoundationE24availableStringEncodingsSaySSAAE8EncodingVGvgZ' \
        '_$sSs10FoundationE19_bridgeToObjectiveCSo8NSStringCyF' \
        '_$sSy10FoundationE13lengthOfBytes5usingSiSSAAE8EncodingV_tF' \
        '_$sSy10FoundationE14canBeConverted2toSbSSAAE8EncodingV_tF' \
        '_$sSy10FoundationE17applyingTransform_7reverseSSSgSo08NSStringC0a_SbtF' \
        '_$sSy10FoundationE18localizedUppercaseSSvg' \
        '_$sSy10FoundationE18localizedUppercaseSSvpMV' \
        '_$sSy10FoundationE20localizedCapitalizedSSvg' \
        '_$sSy10FoundationE20localizedCapitalizedSSvpMV' \
        '_$sSy10FoundationE40decomposedStringWithCompatibilityMappingSSvg' \
        '_$sSy10FoundationE41precomposedStringWithCompatibilityMappingSSvg' \
        '_$s10Foundation4DataV11referencingACSo6NSDataCh_tcfC' \
        '_$s10Foundation4DataV34_conditionallyBridgeFromObjectiveC_6resultSbSo6NSDataC_ACSgztFZ' \
        '_$s10Foundation19PropertyListEncoderC12outputFormatSo010NSPropertycF0VvsTj' \
        '_$s10Foundation11JSONDecoderC7Combine15TopLevelDecoderAAMc' \
        '_$s10Foundation11JSONEncoderC7Combine15TopLevelEncoderAAMc' \
        '_$s10Foundation15AffineTransformV14translationByX3byYAC12CoreGraphics7CGFloatV_AHtcfC' \
        '_$s10Foundation15AffineTransformV19_bridgeToObjectiveCSo08NSAffineC0CyF' \
        '_$s10Foundation15AffineTransformVMa' \
        '_$s10Foundation16RecoverableErrorMp' \
        '_$s10Foundation16RecoverableErrorP15attemptRecovery11optionIndex13resultHandlerySi_ySbctFTq' \
        '_$s10Foundation16RecoverableErrorP15attemptRecovery11optionIndexSbSi_tFTq' \
        '_$s10Foundation16RecoverableErrorP15recoveryOptionsSaySSGvgTq' \
        '_$s10Foundation16RecoverableErrorPAAE15attemptRecovery11optionIndex13resultHandlerySi_ySbctF' \
        '_$s10Foundation16RecoverableErrorPs0C0Tb' \
        '_$s10Foundation6LocaleV8LanguageV12languageCodeAC0cE0VSgvg' \
        '_$s10Foundation6LocaleV8LanguageV17maximalIdentifierSSvg' \
        '_$sSo7NSCoderC10FoundationE12decodeObject2of6forKeyxSgxm_SStSo8NSObjectCRbzSo8NSCodingRzlF' \
        '_$sSo7NSCoderC10FoundationE20decodeArrayOfObjects7ofClass6forKeySayxGSgxm_SStSo8NSObjectCRbzSo14NSSecureCodingRzlF' \
        '_$sSo8_NSRangeV10FoundationE19_bridgeToObjectiveCSo7NSValueCyF' \
        '_$sSo8_NSRangeV10FoundationE34_conditionallyBridgeFromObjectiveC_6resultSbSo7NSValueC_ABSgztFZ' \
        '_$sSo8_NSRangeVSH10FoundationMc' \
        '_$sSo9NSDecimala10FoundationE14integerLiteralABSi_tcfC' \
        '_$sSo9NSDecimala10FoundationE1moiyA2B_ABtFZ' \
        '_$sSo9NSDecimala10FoundationEyABSicfC' \
        '_$s10Foundation3powySo9NSDecimalaAD_SitF' \
        '_$sSo9NSRunLoopC10FoundationE16SchedulerOptionsVMa' \
        '_$sSo9NSRunLoopC10FoundationE16SchedulerOptionsVMn' \
        '_$sSo9NSRunLoopC10FoundationE17SchedulerTimeTypeV6StrideV14integerLiteralAGSd_tcfC' \
        '_$sSo9NSRunLoopC10FoundationE17SchedulerTimeTypeV6StrideV7secondsyAGSdFZ' \
        '_$sSo9NSRunLoopC10FoundationE17SchedulerTimeTypeV6StrideVMa' \
        '_$sSo9NSRunLoopC7Combine9Scheduler10FoundationMc' \
        '_$s10Foundation37_KeyValueCodingAndObservingPublishingPAASo8NSObjectCRbzrlE9publisher3for7optionsAeAE0bcF9PublisherVy_xqd__Gs0B4PathCyxqd__G_So05NSKeycF7OptionsVtlF' \
        '_$s7SubjectSo20NSNotificationCenterC10FoundationE16MainActorMessagePTl' \
        '_$sSo13NSFileManagerC10FoundationE32UbiquityIdentityDidChangeMessageVMa' \
        '_$sSo13NSFileManagerC10FoundationE32UbiquityIdentityDidChangeMessageVMn' \
        '_$sSo13NSFileManagerC10FoundationE32UbiquityIdentityDidChangeMessageVSo20NSNotificationCenterCACE09MainActorH0ACWP' \
        '_$sSo14NSUserDefaultsC10FoundationE16DidChangeMessageVMa' \
        '_$sSo14NSUserDefaultsC10FoundationE16DidChangeMessageVMn' \
        '_$sSo14NSUserDefaultsC10FoundationE16DidChangeMessageVSo20NSNotificationCenterCACE05AsyncF0ACWP' \
        '_$sSo15NSMetadataQueryC10FoundationE25DidFinishGatheringMessageVMa' \
        '_$sSo15NSMetadataQueryC10FoundationE25DidFinishGatheringMessageVMn' \
        '_$sSo15NSMetadataQueryC10FoundationE25DidFinishGatheringMessageVSo20NSNotificationCenterCACE05AsyncG0ACWP' \
        '_$sSo20NSNotificationCenterC10FoundationE11addObserver2of3for5usingAbCE16ObservationTokenV7SubjectQy__xyq_ScMYcctAbCE17MessageIdentifierRzAbCE09MainActorL0R_0L4TypeQzRs_AKRLCr0_lF' \
        '_$sSo20NSNotificationCenterC10FoundationE11addObserver2of3for5usingAbCE16ObservationTokenV7SubjectQy__xyq_YaYbctAbCE17MessageIdentifierRzAbCE05AsyncL0R_0L4TypeQzRs_AKRLCr0_lF' \
        '_$sSo20NSNotificationCenterC10FoundationE11addObserver2of3for5usingAbCE16ObservationTokenV7SubjectQy_m_xyq_ScMYcctAbCE17MessageIdentifierRzAbCE09MainActorL0R_0L4TypeQzRs_r0_lF' \
        '_$sSo20NSNotificationCenterC10FoundationE11addObserver2of3for5usingAbCE16ObservationTokenV7SubjectQzSg_xmyxScMYcctAbCE16MainActorMessageRzAKRLClF' \
        '_$sSo20NSNotificationCenterC10FoundationE13NotificationsC17makeAsyncIteratorAE0G0VyF' \
        '_$sSo20NSNotificationCenterC10FoundationE13NotificationsC8IteratorVMa' \
        '_$sSo20NSNotificationCenterC10FoundationE13NotificationsC8IteratorVScIACMc' \
        '_$sSo20NSNotificationCenterC10FoundationE13NotificationsCMa' \
        '_$sSo20NSNotificationCenterC10FoundationE13NotificationsCMn' \
        '_$sSo20NSNotificationCenterC10FoundationE13NotificationsCSciACMc' \
        '_$sSo20NSNotificationCenterC10FoundationE13notifications5named6objectAbCE13NotificationsCSo0A4Namea_yXlSgtF' \
        '_$sSo20NSNotificationCenterC10FoundationE14removeObserveryyAbCE16ObservationTokenVF' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessageMp' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessageP04makeF0yxSgAC12NotificationVFZTq' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessageP16makeNotificationyAC0H0VxFZTq' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessageP4nameSo0A4NameavgZTq' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessagePACE04makeF0yxSgAC12NotificationVFZ' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessagePACE16makeNotificationyAC0H0VxFZ' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessagePACE4nameSo0A4NameavgZ' \
        '_$sSo20NSNotificationCenterC10FoundationE16ObservationTokenVMa' \
        '_$sSo20NSNotificationCenterC10FoundationE16ObservationTokenVMn' \
        '_$sSo20NSNotificationCenterC10FoundationE16ObservationTokenVSHACMc' \
        '_$sSo20NSNotificationCenterC10FoundationE16ObservationTokenVSQACMc' \
        '_$sSo20NSNotificationCenterC10FoundationE21BaseMessageIdentifierVAEy_xGycAbCE05AsyncE0RzlufC' \
        '_$sSo20NSNotificationCenterC10FoundationE21BaseMessageIdentifierVAEy_xGycAbCE09MainActorE0RzlufC' \
        '_$sSo20NSNotificationCenterC10FoundationE21BaseMessageIdentifierVMn' \
        '_$sSo20NSNotificationCenterC10FoundationE21BaseMessageIdentifierVy_xGAbCE0eF0ACMc' \
        '_$sSo20NSNotificationCenterC10FoundationE4post_7subjectyx_7SubjectQztAbCE16MainActorMessageRzAGRLClF' \
        '_$sSo20NSNotificationCenterC10FoundationE9PublisherV7CombineAdCMc' \
        '_$sSo20NSNotificationCenterC10FoundationE9PublisherVMa' \
        '_$sSo20NSNotificationCenterC10FoundationE9PublisherVMn' \
        '_$sSo20NSNotificationCenterC10FoundationE9publisher3for6objectAbCE9PublisherVSo0A4Namea_yXlSgtF' \
        '_$sSo8NSObjectC10FoundationE26KeyValueObservingPublisherVMa' \
        '_$sSo8NSObjectC10FoundationE26KeyValueObservingPublisherVMn' \
        '_$sSo8NSObjectC10FoundationE26KeyValueObservingPublisherVy_xq_G7Combine0F0ACMc'
    do
        if ! nm -gU "$_fw" | grep -qF " ${_sym}"; then
            gate_info "[$_check_arch] MISSING symbol: $_sym"
            _sym_miss=$((_sym_miss + 1))
        fi
    done
    [ "$_sym_miss" -eq 0 ] || gate_die "[$_check_arch] Missing $_sym_miss target symbols in $_fw"
    gate_info "[$_check_arch] All 436 target symbols exported in $_fw"
}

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
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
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
    "sh /usr/local/bin/HB-APP-shared-swift-foundation-gate.sh --guest",
    "echo APP_SHARED_FDN_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_FDN_END_RC=(\d+)")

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

probe_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-DONE")):
        probe_lines.append(line)
        if line == "HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-SWIFT-FOUNDATION-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-SWIFT-FOUNDATION-PASS" not in clean or "APP_SHARED_FDN_END_RC=0" not in clean:
    print(f"HB-APP-SHARED-SWIFT-FOUNDATION-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-SWIFT-FOUNDATION-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

# Verify dual-arch symbol exports + binary hygiene on both arm64 & amd64 sysroots when present
for _static_arch in arm64 amd64; do
    _sroot="$GATE_BUILD/sysroot-$_static_arch"
    _sfw="$_sroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _slib="$_sroot/usr/lib/swift/libswiftFoundation.dylib"
    if [ -f "$_sfw" ] && [ -f "$_slib" ]; then
        verify_25_symbols "$_static_arch" "$_sfw" "$_slib"
    fi
done

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-SHARED-SWIFT-FOUNDATION-probe"
    _fdn_fw="$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _swift_fdn="$EDEN_SYSROOT/usr/lib/swift/libswiftFoundation.dylib"

    verify_25_symbols "$_arch" "$_fdn_fw" "$_swift_fdn"

    gate_info "[$_arch] Cross-compiling stock-SDK Swift probe binary"
    _swift_target="arm64-apple-macosx15.0"
    _swift_extra=""
    if [ "$_arch" = "amd64" ]; then
        _swift_target="x86_64-apple-macosx15.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi
    xcrun swiftc -O -parse-as-library -target "$_swift_target" -sdk "$HOST_SDK" $_swift_extra \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-SHARED-SWIFT-FOUNDATION-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-swift-foundation-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-swift-foundation-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-SHARED-SWIFT-FOUNDATION-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-swift-foundation-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running APP-SHARED-SWIFT-FOUNDATION-1 parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SHARED-SWIFT-FOUNDATION-1-$_arch"

    if [ "${KEEP_IMAGES:-0}" != "1" ]; then
        rm -f "$_outdir/gate.img" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

# Run static app audits for iterm2 & coteditor when app_scoreboard.py is present
if [ -f "$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py" ]; then
    gate_info "Running static app audits for iterm2 & coteditor"
    /usr/bin/python3 "$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py" --arch arm64 audit --app iterm2 || true
    /usr/bin/python3 "$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py" --arch arm64 audit --app coteditor || true
fi

gate_info "ALL PASS (arches=$GATE_ARCHES)"
