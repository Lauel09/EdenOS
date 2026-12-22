/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: ok=%d\n", name, cond ? 1 : 0);
}

static int tec_roundtrip(const char *label, TextEncoding enc, const uint8_t *utf8In, size_t utf8Len,
                         const uint8_t *expectedEncoded, size_t expectedEncodedLen) {
    TextEncoding utf8 = CreateTextEncoding(kTextEncodingUnicodeDefault, kTextEncodingDefaultVariant,
                                           kUnicodeUTF8Format);
    TECObjectRef toEnc = NULL;
    TECObjectRef fromEnc = NULL;
    OSStatus st = TECCreateConverter(&toEnc, utf8, enc);
    if (st != noErr || toEnc == NULL) {
        printf("DETAIL %s toEnc create_err=%d\n", label, (int)st);
        return 0;
    }

    uint8_t mid[256];
    memset(mid, 0, sizeof(mid));
    ByteCount inUsed = 0;
    ByteCount midUsed = 0;
    st = TECConvertText(toEnc, utf8In, utf8Len, &inUsed, mid, sizeof(mid), &midUsed);
    ByteCount flushUsed = 0;
    OSStatus fst = TECFlushText(toEnc, mid + midUsed, sizeof(mid) - midUsed, &flushUsed);
    midUsed += flushUsed;
    OSStatus dst = TECDisposeConverter(toEnc);

    if (st != noErr || fst != noErr || dst != noErr || inUsed != utf8Len) {
        printf("DETAIL %s encode st=%d fst=%d dst=%d inUsed=%lu/%zu\n", label, (int)st, (int)fst,
               (int)dst, (unsigned long)inUsed, utf8Len);
        return 0;
    }
    if (expectedEncoded != NULL) {
        if (midUsed != expectedEncodedLen ||
            memcmp(mid, expectedEncoded, expectedEncodedLen) != 0) {
            printf("DETAIL %s encoded_mismatch len=%lu/%zu\n", label, (unsigned long)midUsed,
                   expectedEncodedLen);
            return 0;
        }
    }

    st = TECCreateConverter(&fromEnc, enc, utf8);
    if (st != noErr || fromEnc == NULL) {
        printf("DETAIL %s fromEnc create_err=%d\n", label, (int)st);
        return 0;
    }

    uint8_t out[256];
    memset(out, 0, sizeof(out));
    ByteCount midInUsed = 0;
    ByteCount outUsed = 0;
    st = TECConvertText(fromEnc, mid, midUsed, &midInUsed, out, sizeof(out), &outUsed);
    ByteCount flushOut = 0;
    fst = TECFlushText(fromEnc, out + outUsed, sizeof(out) - outUsed, &flushOut);
    outUsed += flushOut;
    dst = TECDisposeConverter(fromEnc);

    if (st != noErr || fst != noErr || dst != noErr || midInUsed != midUsed) {
        printf("DETAIL %s decode st=%d fst=%d dst=%d midIn=%lu/%lu\n", label, (int)st, (int)fst,
               (int)dst, (unsigned long)midInUsed, (unsigned long)midUsed);
        return 0;
    }
    if (outUsed != utf8Len || memcmp(out, utf8In, utf8Len) != 0) {
        printf("DETAIL %s roundtrip_mismatch outLen=%lu/%zu\n", label, (unsigned long)outUsed,
               utf8Len);
        return 0;
    }
    return 1;
}

int main(void) {
    /* 1. CreateTextEncoding bit packing */
    TextEncoding utf8 = CreateTextEncoding(kTextEncodingUnicodeDefault, kTextEncodingDefaultVariant,
                                           kUnicodeUTF8Format);
    TextEncoding utf16 = CreateTextEncoding(kTextEncodingUnicodeDefault,
                                            kTextEncodingDefaultVariant, kUnicode16BitFormat);
    TextEncoding macRoman = CreateTextEncoding(kTextEncodingMacRoman, kTextEncodingDefaultVariant,
                                               kTextEncodingDefaultFormat);
    TextEncoding isoLatin1 = CreateTextEncoding(kTextEncodingISOLatin1, kTextEncodingDefaultVariant,
                                                kTextEncodingDefaultFormat);
    TextEncoding ascii = CreateTextEncoding(kTextEncodingUS_ASCII, kTextEncodingDefaultVariant,
                                            kTextEncodingDefaultFormat);
    TextEncoding shiftJIS = CreateTextEncoding(kTextEncodingShiftJIS, kTextEncodingDefaultVariant,
                                               kTextEncodingDefaultFormat);
    TextEncoding eucJP = CreateTextEncoding(kTextEncodingEUC_JP, kTextEncodingDefaultVariant,
                                            kTextEncodingDefaultFormat);

    check("tec_create_encoding_utf8", utf8 == 0x08000100U);
    check("tec_create_encoding_utf16", utf16 == 0x00000100U);
    check("tec_create_encoding_macroman", macRoman == 0x00000000U);
    check("tec_create_encoding_bitpack", CreateTextEncoding(0x1234, 0x56, 0x78) == 0x20561234U);

    /* 2. TEC roundtrips */
    const uint8_t sAscii[] = "EdenOS-TEC-123";
    check("tec_roundtrip_ascii",
          tec_roundtrip("ascii", ascii, sAscii, sizeof(sAscii) - 1, sAscii, sizeof(sAscii) - 1));

    const uint8_t sUtf16In[] = "Hello, caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E";
    check("tec_roundtrip_utf16",
          tec_roundtrip("utf16", utf16, sUtf16In, sizeof(sUtf16In) - 1, NULL, 0));

    const uint8_t sLatinIn[] = "caf\xC3\xA9 \xC3\xBC\xC3\xB1";
    const uint8_t sMacRomanExp[] = {'c', 'a', 'f', 0x8E, ' ', 0x9F, 0x96};
    check("tec_roundtrip_macroman",
          tec_roundtrip("macroman", macRoman, sLatinIn, sizeof(sLatinIn) - 1, sMacRomanExp,
                        sizeof(sMacRomanExp)));

    const uint8_t sIso1Exp[] = {'c', 'a', 'f', 0xE9, ' ', 0xFC, 0xF1};
    check("tec_roundtrip_iso8859_1",
          tec_roundtrip("iso8859_1", isoLatin1, sLatinIn, sizeof(sLatinIn) - 1, sIso1Exp,
                        sizeof(sIso1Exp)));

    const uint8_t sJpIn[] = "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E";
    const uint8_t sSjisExp[] = {0x93, 0xFA, 0x96, 0x7B, 0x8C, 0xEA};
    check("tec_roundtrip_shiftjis", tec_roundtrip("shiftjis", shiftJIS, sJpIn, sizeof(sJpIn) - 1,
                                                  sSjisExp, sizeof(sSjisExp)));

    const uint8_t sEucExp[] = {0xC6, 0xFC, 0xCB, 0xDC, 0xB8, 0xEC};
    check("tec_roundtrip_eucjp",
          tec_roundtrip("eucjp", eucJP, sJpIn, sizeof(sJpIn) - 1, sEucExp, sizeof(sEucExp)));

    /* 3. Streaming / kTECOutputBufferFullStatus & TECFlushText */
    TECObjectRef streamConv = NULL;
    OSStatus st = TECCreateConverter(&streamConv, utf8, utf16);
    check("tec_stream_create", st == noErr && streamConv != NULL);
    const uint8_t hello[] = "Hello";
    uint8_t smallOut[4] = {0};
    ByteCount inUsed1 = 0;
    ByteCount outUsed1 = 0;
    st = TECConvertText(streamConv, hello, 5, &inUsed1, smallOut, sizeof(smallOut), &outUsed1);
    check("tec_stream_buf_full", st == kTECOutputBufferFullStatus && inUsed1 == 2 && outUsed1 == 4);

    uint8_t restOut[16] = {0};
    ByteCount inUsed2 = 0;
    ByteCount outUsed2 = 0;
    st = TECConvertText(streamConv, hello + inUsed1, 5 - inUsed1, &inUsed2, restOut,
                        sizeof(restOut), &outUsed2);
    check("tec_stream_rest", st == noErr && inUsed2 == 3 && outUsed2 == 6);

    ByteCount flushUsed = 99;
    st = TECFlushText(streamConv, restOut, sizeof(restOut), &flushUsed);
    check("tec_stream_flush", st == noErr && flushUsed == 0);
    check("tec_stream_dispose", TECDisposeConverter(streamConv) == noErr);

    /* 4. TEC error paths */
    TECObjectRef badConv = NULL;
    check("tec_err_unsupported",
          TECCreateConverter(&badConv, 0x00009999U, utf8) == kTextUnsupportedEncodingErr);
    check("tec_err_dispose_null", TECDisposeConverter(NULL) == kTECCorruptConverterErr);
    ByteCount dummyIn = 99;
    ByteCount dummyOut = 99;
    check("tec_err_convert_null", TECConvertText(NULL, hello, 5, &dummyIn, restOut, sizeof(restOut),
                                                 &dummyOut) == kTECCorruptConverterErr &&
                                      dummyIn == 0 && dummyOut == 0);

    /* 5. AppleEvent ABI & AEGetParamDesc / AESendMessage */
    check("ae_abi_sizes", sizeof(AEDesc) == 12 && offsetof(AEDesc, dataHandle) == 4 &&
                              sizeof(AppleEvent) == 12 && sizeof(AESendMode) == 4 &&
                              sizeof(AESendPriority) == 2);

    AppleEvent emptyNull = {typeNull, NULL};
    AppleEvent emptyAevt = {typeAppleEvent, NULL};
    AEDesc emptyRec = {typeAERecord, NULL};
    AEDesc outDesc = {typeChar, NULL};
    check("ae_get_param_null",
          AEGetParamDesc(&emptyNull, '----', typeWildCard, &outDesc) == errAENotAEDesc);
    check("ae_get_param_aevt_empty",
          AEGetParamDesc(&emptyAevt, '----', typeWildCard, &outDesc) == errAENotAEDesc);
    check("ae_get_param_reco_empty",
          AEGetParamDesc(&emptyRec, '----', typeWildCard, &outDesc) == errAENotAEDesc);

    OSStatus (*sendFn)(const AppleEvent *, AppleEvent *, AESendMode, long) = &AESendMessage;
    check("ae_send_message_symbol", sendFn != NULL);

    /* 6. Gestalt selectors */
    SInt32 vSysv = 0;
    SInt32 vMaj = 0;
    SInt32 vMin = 0;
    SInt32 vFix = 0;
    SInt32 vArch = 0;
    SInt32 vUnk = 0;
    check("gestalt_sysv", Gestalt(gestaltSystemVersion, &vSysv) == noErr && vSysv >= 0x1000);
    check("gestalt_sys1", Gestalt(gestaltSystemVersionMajor, &vMaj) == noErr && vMaj >= 10);
    check("gestalt_sys2", Gestalt(gestaltSystemVersionMinor, &vMin) == noErr && vMin >= 0);
    check("gestalt_sys3", Gestalt(gestaltSystemVersionBugFix, &vFix) == noErr && vFix >= 0);
    check("gestalt_sysa", Gestalt(gestaltSysArchitecture, &vArch) == noErr &&
                              (vArch == 20 || vArch == gestaltIntel));
    check("gestalt_unknown", Gestalt('zzzz', &vUnk) == gestaltUndefSelectorErr);
    check("gestalt_null_response", Gestalt(gestaltSystemVersion, NULL) == noErr);

    /* 7. kUTTypeText */
    check("uttype_text", kUTTypeText != NULL && CFEqual(kUTTypeText, CFSTR("public.text")));

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-MACVIM-CS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
