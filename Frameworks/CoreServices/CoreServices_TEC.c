/* SPDX-License-Identifier: MPL-2.0 */
#include "CoreServices.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(TextEncoding) == 4, "TextEncoding must be 4 bytes");
_Static_assert(sizeof(TextEncodingBase) == 4, "TextEncodingBase must be 4 bytes");
_Static_assert(sizeof(TextEncodingVariant) == 4, "TextEncodingVariant must be 4 bytes");
_Static_assert(sizeof(TextEncodingFormat) == 4, "TextEncodingFormat must be 4 bytes");
_Static_assert(sizeof(TECObjectRef) == sizeof(void *), "TECObjectRef must be pointer-sized");
_Static_assert(sizeof(ByteCount) == sizeof(unsigned long), "ByteCount must be unsigned long");

/* Upstream ICU (libicucore.A.dylib) UConverter C ABI. */
typedef struct UConverter UConverter;
typedef int32_t UErrorCode;
typedef uint16_t UChar;
typedef int8_t UBool;

enum {
    EDEN_U_ZERO_ERROR            = 0,
    EDEN_U_INVALID_CHAR_FOUND    = 10,
    EDEN_U_TRUNCATED_CHAR_FOUND  = 11,
    EDEN_U_ILLEGAL_CHAR_FOUND    = 12,
    EDEN_U_BUFFER_OVERFLOW_ERROR = 15
};

extern UConverter *ucnv_open(const char *converterName, UErrorCode *err);
extern void ucnv_close(UConverter *converter);
extern void ucnv_reset(UConverter *converter);
extern void ucnv_toUnicode(UConverter *converter,
                           UChar **target,
                           const UChar *targetLimit,
                           const char **source,
                           const char *sourceLimit,
                           int32_t *offsets,
                           UBool flush,
                           UErrorCode *err);
extern void ucnv_fromUnicode(UConverter *converter,
                             char **target,
                             const char *targetLimit,
                             const UChar **source,
                             const UChar *sourceLimit,
                             int32_t *offsets,
                             UBool flush,
                             UErrorCode *err);

#define EDEN_TEC_MAGIC 0x54454331U /* 'TEC1' */

struct OpaqueTECObjectRef {
    uint32_t magic;
    TextEncoding inputEncoding;
    TextEncoding outputEncoding;
    UConverter *srcCnv;
    UConverter *dstCnv;
    UChar pivot[4];
    const UChar *pivotSource;
    UChar *pivotTarget;
};

TextEncoding CreateTextEncoding(TextEncodingBase encodingBase,
                                TextEncodingVariant encodingVariant,
                                TextEncodingFormat encodingFormat)
{
    return ((TextEncoding)(encodingFormat & 0xFU) << 26) |
           ((TextEncoding)(encodingVariant & 0x3FFU) << 16) |
           ((TextEncoding)(encodingBase & 0xFFFFU));
}

TextEncodingBase GetTextEncodingBase(TextEncoding encoding)
{
    return (TextEncodingBase)(encoding & 0xFFFFU);
}

TextEncodingVariant GetTextEncodingVariant(TextEncoding encoding)
{
    return (TextEncodingVariant)((encoding >> 16) & 0x3FFU);
}

TextEncodingFormat GetTextEncodingFormat(TextEncoding encoding)
{
    return (TextEncodingFormat)((encoding >> 26) & 0xFU);
}

OSStatus UpgradeScriptInfoToTextEncoding(ScriptCode iTextScriptID,
                                         LangCode iTextLanguageID,
                                         RegionCode iRegionID,
                                         ConstStr255Param iTextFontname,
                                         TextEncoding *oEncoding)
{
    (void)iRegionID;
    (void)iTextFontname;
    if (oEncoding == NULL) {
        return paramErr;
    }
    *oEncoding = 0;

    ScriptCode script = iTextScriptID;
    LangCode lang = iTextLanguageID;
    if (script == smSystemScript || script == smCurrentScript) {
        script = smRoman;
    }
    if (script == smAllScripts) {
        return paramErr;
    }

    TextEncodingBase base = 0;
    TextEncodingVariant variant = 0;

    switch (script) {
    case smRoman:
        switch (lang) {
        case langEnglish: case langFrench: case langGerman: case langItalian:
        case langDutch: case langSwedish: case langSpanish: case langDanish:
        case langPortuguese: case langNorwegian: case langFinnish:
        case langMaltese: case langFlemish: case langIrishGaelic:
        case langAlbanian: case langSlovenian: case langSami: case langFaroese:
            base = 0;
            variant = 2; /* MacRoman EuroSignVariant (Mac OS 8.5+) */
            break;
        case langGreek:
            base = 6; /* kTextEncodingMacGreek */
            variant = 2;
            break;
        case langIcelandic:
            base = 37; /* kTextEncodingMacIcelandic */
            variant = 4;
            break;
        case langTurkish:
            base = 35; /* kTextEncodingMacTurkish */
            variant = 2;
            break;
        case langCroatian:
            base = 36; /* kTextEncodingMacCroatian */
            variant = 2;
            break;
        case langRomanian:
            base = 38; /* kTextEncodingMacRomanian */
            variant = 2;
            break;
        default:
            return paramErr;
        }
        break;
    case smJapanese:
        if (lang != langJapanese) {
            return paramErr;
        }
        base = 1; /* kTextEncodingMacJapanese */
        variant = 0;
        break;
    case smTradChinese:
        if (lang != langTradChinese) {
            return paramErr;
        }
        base = 2; /* kTextEncodingMacChineseTrad */
        variant = 0;
        break;
    case smKorean:
        if (lang != langKorean) {
            return paramErr;
        }
        base = 3; /* kTextEncodingMacKorean */
        variant = 0;
        break;
    case smArabic:
        if (lang == langFarsi) {
            base = 0x8C; /* kTextEncodingMacFarsi */
            variant = 0;
        } else if (lang == langArabic || lang == langUrdu) {
            base = 4; /* kTextEncodingMacArabic */
            variant = 0;
        } else {
            return paramErr;
        }
        break;
    case smHebrew:
        if (lang != langHebrew && lang != langYiddish) {
            return paramErr;
        }
        base = 5; /* kTextEncodingMacHebrew */
        variant = 0;
        break;
    case smGreek:
        if (lang != langGreek) {
            return paramErr;
        }
        base = 6;
        variant = 2;
        break;
    case smCyrillic:
        switch (lang) {
        case langRussian: case langSerbian: case langMacedonian:
        case langBulgarian: case langByelorussian:
            base = 7;
            variant = 3; /* EuroSignVariant */
            break;
        case langUkrainian:
            base = 7;
            variant = 2; /* Ukrainian currency/euro variant */
            break;
        default:
            return paramErr;
        }
        break;
    case smCentralEuroRoman:
        switch (lang) {
        case langLithuanian: case langPolish: case langHungarian:
        case langEstonian: case langLatvian: case langCzech: case langSlovak:
            base = 29; /* kTextEncodingMacCentralEurRoman */
            variant = 2;
            break;
        default:
            return paramErr;
        }
        break;
    case smThai:
        if (lang != langThai) {
            return paramErr;
        }
        base = 21; /* kTextEncodingMacThai */
        variant = 0;
        break;
    case smSimpChinese:
        if (lang != langSimpChinese) {
            return paramErr;
        }
        base = 25; /* kTextEncodingMacChineseSimp */
        variant = 0;
        break;
    case smVietnamese:
        if (lang != langVietnamese) {
            return paramErr;
        }
        base = 30; /* kTextEncodingMacVietnamese */
        variant = 0;
        break;
    case smExtArabic:
        if (lang != langArabic && lang != langFarsi && lang != langUrdu) {
            return paramErr;
        }
        base = 31; /* kTextEncodingMacExtArabic */
        variant = 0;
        break;
    default:
        return paramErr;
    }

    *oEncoding = CreateTextEncoding(base, variant, 0);
    return noErr;
}

static const char *tec_encoding_to_icu_name(TextEncoding encoding, char *buf, size_t bufLen)
{
    TextEncodingBase base = encoding & 0xFFFFU;
    TextEncodingFormat fmt = (encoding >> 26) & 0xFU;

    if (base == kTextEncodingUnicodeDefault) {
        switch (fmt) {
        case kUnicode16BitFormat:
#if defined(__BIG_ENDIAN__)
            return "UTF-16BE";
#else
            return "UTF-16LE";
#endif
        case kUnicodeUTF8Format:
            return "UTF-8";
        case kUnicodeUTF16BEFormat:
            return "UTF-16BE";
        case kUnicodeUTF16LEFormat:
            return "UTF-16LE";
        case kUnicodeUTF32Format:
#if defined(__BIG_ENDIAN__)
            return "UTF-32BE";
#else
            return "UTF-32LE";
#endif
        case kUnicodeUTF32BEFormat:
            return "UTF-32BE";
        case kUnicodeUTF32LEFormat:
            return "UTF-32LE";
        default:
            return NULL;
        }
    }

    switch (base) {
    case kTextEncodingMacRoman:
        return "macintosh";
    case kTextEncodingMacJapanese:
    case kTextEncodingShiftJIS:
        return "Shift_JIS";
    case kTextEncodingDOSJapanese:
        return "windows-932";
    case kTextEncodingISOLatin1:
        return "ISO-8859-1";
    case kTextEncodingWindowsLatin1:
        return "windows-1252";
    case kTextEncodingUS_ASCII:
        return "US-ASCII";
    case kTextEncodingEUC_JP:
        return "EUC-JP";
    default:
        break;
    }

    CFStringRef iana = CFStringConvertEncodingToIANACharSetName((CFStringEncoding)encoding);
    if (iana != NULL && CFStringGetCString(iana, buf, (CFIndex)bufLen, kCFStringEncodingASCII) && buf[0] != '\0') {
        return buf;
    }
    return NULL;
}

static OSStatus icu_error_to_tec_status(UErrorCode err)
{
    if (err <= EDEN_U_ZERO_ERROR) {
        return noErr;
    }
    switch (err) {
    case EDEN_U_BUFFER_OVERFLOW_ERROR:
        return kTECOutputBufferFullStatus;
    case EDEN_U_TRUNCATED_CHAR_FOUND:
        return kTECPartialCharErr;
    case EDEN_U_INVALID_CHAR_FOUND:
    case EDEN_U_ILLEGAL_CHAR_FOUND:
        return kTextMalformedInputErr;
    default:
        return kTextMalformedInputErr;
    }
}

OSStatus TECCreateConverter(TECObjectRef *newEncodingConverter,
                            TextEncoding inputEncoding,
                            TextEncoding outputEncoding)
{
    if (newEncodingConverter == NULL) {
        return paramErr;
    }
    *newEncodingConverter = NULL;

    char srcNameBuf[64];
    char dstNameBuf[64];
    const char *srcName = tec_encoding_to_icu_name(inputEncoding, srcNameBuf, sizeof(srcNameBuf));
    const char *dstName = tec_encoding_to_icu_name(outputEncoding, dstNameBuf, sizeof(dstNameBuf));
    if (srcName == NULL || dstName == NULL) {
        return kTextUnsupportedEncodingErr;
    }

    UErrorCode err = EDEN_U_ZERO_ERROR;
    UConverter *srcCnv = ucnv_open(srcName, &err);
    if (srcCnv == NULL || err > EDEN_U_ZERO_ERROR) {
        if (srcCnv != NULL) {
            ucnv_close(srcCnv);
        }
        return kTextUnsupportedEncodingErr;
    }

    err = EDEN_U_ZERO_ERROR;
    UConverter *dstCnv = ucnv_open(dstName, &err);
    if (dstCnv == NULL || err > EDEN_U_ZERO_ERROR) {
        ucnv_close(srcCnv);
        if (dstCnv != NULL) {
            ucnv_close(dstCnv);
        }
        return kTextUnsupportedEncodingErr;
    }

    struct OpaqueTECObjectRef *obj = (struct OpaqueTECObjectRef *)calloc(1, sizeof(*obj));
    if (obj == NULL) {
        ucnv_close(srcCnv);
        ucnv_close(dstCnv);
        return -108; /* memFullErr */
    }
    obj->magic = EDEN_TEC_MAGIC;
    obj->inputEncoding = inputEncoding;
    obj->outputEncoding = outputEncoding;
    obj->srcCnv = srcCnv;
    obj->dstCnv = dstCnv;
    obj->pivotSource = obj->pivot;
    obj->pivotTarget = obj->pivot;

    *newEncodingConverter = obj;
    return noErr;
}

static OSStatus tec_drain_pivot(struct OpaqueTECObjectRef *obj,
                                char **target,
                                const char *targetLimit,
                                UBool flush)
{
    if (obj->pivotSource < obj->pivotTarget) {
        UErrorCode err = EDEN_U_ZERO_ERROR;
        const UChar *ps = obj->pivotSource;
        ucnv_fromUnicode(obj->dstCnv, target, targetLimit, &ps, obj->pivotTarget, NULL, flush, &err);
        obj->pivotSource = ps;
        if (obj->pivotSource >= obj->pivotTarget) {
            obj->pivotSource = obj->pivot;
            obj->pivotTarget = obj->pivot;
        }
        if (err > EDEN_U_ZERO_ERROR) {
            return icu_error_to_tec_status(err);
        }
    }
    return noErr;
}

OSStatus TECConvertText(TECObjectRef encodingConverter,
                        ConstTextPtr inputBuffer,
                        ByteCount inputBufferLength,
                        ByteCount *actualInputLength,
                        TextPtr outputBuffer,
                        ByteCount outputBufferLength,
                        ByteCount *actualOutputLength)
{
    if (actualInputLength != NULL) {
        *actualInputLength = 0;
    }
    if (actualOutputLength != NULL) {
        *actualOutputLength = 0;
    }
    if (encodingConverter == NULL || encodingConverter->magic != EDEN_TEC_MAGIC) {
        return kTECCorruptConverterErr;
    }
    if ((inputBufferLength > 0 && inputBuffer == NULL) ||
        (outputBufferLength > 0 && outputBuffer == NULL)) {
        return paramErr;
    }

    const char *src = (const char *)inputBuffer;
    const char *srcLimit = src + inputBufferLength;
    char *dst = (char *)outputBuffer;
    const char *dstLimit = dst + outputBufferLength;

    OSStatus status = noErr;

    for (;;) {
        /* 1. Drain any pending pivot code units first. */
        status = tec_drain_pivot(encodingConverter, &dst, dstLimit, 0);
        if (status != noErr) {
            break;
        }
        if (src >= srcLimit) {
            break;
        }
        if (dst >= dstLimit) {
            status = kTECOutputBufferFullStatus;
            break;
        }

        /* 2. Decode 1 UTF-16 code unit from src into pivot so output buffer
         *    boundaries leave unconsumed input bytes in the caller's buffer. */
        UChar *pt = encodingConverter->pivot;
        UErrorCode err = EDEN_U_ZERO_ERROR;
        ucnv_toUnicode(encodingConverter->srcCnv,
                       &pt,
                       encodingConverter->pivot + 1,
                       &src,
                       srcLimit,
                       NULL,
                       0,
                       &err);
        encodingConverter->pivotSource = encodingConverter->pivot;
        encodingConverter->pivotTarget = pt;

        /* U_BUFFER_OVERFLOW_ERROR from ucnv_toUnicode is expected when 1 UChar
         * fills our 1-UChar pivot slice and more input remains. */
        if (err > EDEN_U_ZERO_ERROR && err != EDEN_U_BUFFER_OVERFLOW_ERROR) {
            status = icu_error_to_tec_status(err);
            break;
        }

        if (encodingConverter->pivotSource == encodingConverter->pivotTarget) {
            /* Input bytes were a partial multibyte sequence held in srcCnv. */
            if (src >= srcLimit) {
                break;
            }
            continue;
        }
    }

    if (actualInputLength != NULL) {
        *actualInputLength = (ByteCount)(src - (const char *)inputBuffer);
    }
    if (actualOutputLength != NULL) {
        *actualOutputLength = (ByteCount)(dst - (char *)outputBuffer);
    }
    return status;
}

OSStatus TECFlushText(TECObjectRef encodingConverter,
                      TextPtr outputBuffer,
                      ByteCount outputBufferLength,
                      ByteCount *actualOutputLength)
{
    if (actualOutputLength != NULL) {
        *actualOutputLength = 0;
    }
    if (encodingConverter == NULL || encodingConverter->magic != EDEN_TEC_MAGIC) {
        return kTECCorruptConverterErr;
    }
    if (outputBufferLength > 0 && outputBuffer == NULL) {
        return paramErr;
    }

    char *dst = (char *)outputBuffer;
    const char *dstLimit = dst + outputBufferLength;

    OSStatus status = tec_drain_pivot(encodingConverter, &dst, dstLimit, 0);
    if (status != noErr) {
        if (actualOutputLength != NULL) {
            *actualOutputLength = (ByteCount)(dst - (char *)outputBuffer);
        }
        return status;
    }

    const char *emptySrc = "";
    UChar *pt = encodingConverter->pivot;
    UErrorCode err = EDEN_U_ZERO_ERROR;
    ucnv_toUnicode(encodingConverter->srcCnv,
                   &pt,
                   encodingConverter->pivot + 4,
                   &emptySrc,
                   emptySrc,
                   NULL,
                   1,
                   &err);
    encodingConverter->pivotSource = encodingConverter->pivot;
    encodingConverter->pivotTarget = pt;

    if (err > EDEN_U_ZERO_ERROR && err != EDEN_U_BUFFER_OVERFLOW_ERROR) {
        status = icu_error_to_tec_status(err);
    } else {
        const UChar *ps = encodingConverter->pivotSource;
        err = EDEN_U_ZERO_ERROR;
        ucnv_fromUnicode(encodingConverter->dstCnv,
                         &dst,
                         dstLimit,
                         &ps,
                         encodingConverter->pivotTarget,
                         NULL,
                         1,
                         &err);
        encodingConverter->pivotSource = ps;
        if (encodingConverter->pivotSource >= encodingConverter->pivotTarget) {
            encodingConverter->pivotSource = encodingConverter->pivot;
            encodingConverter->pivotTarget = encodingConverter->pivot;
        }
        status = icu_error_to_tec_status(err);
    }

    if (status == noErr) {
        ucnv_reset(encodingConverter->srcCnv);
        ucnv_reset(encodingConverter->dstCnv);
    }
    if (actualOutputLength != NULL) {
        *actualOutputLength = (ByteCount)(dst - (char *)outputBuffer);
    }
    return status;
}

OSStatus TECDisposeConverter(TECObjectRef newEncodingConverter)
{
    if (newEncodingConverter == NULL || newEncodingConverter->magic != EDEN_TEC_MAGIC) {
        return kTECCorruptConverterErr;
    }
    newEncodingConverter->magic = 0;
    if (newEncodingConverter->srcCnv != NULL) {
        ucnv_close(newEncodingConverter->srcCnv);
        newEncodingConverter->srcCnv = NULL;
    }
    if (newEncodingConverter->dstCnv != NULL) {
        ucnv_close(newEncodingConverter->dstCnv);
        newEncodingConverter->dstCnv = NULL;
    }
    free(newEncodingConverter);
    return noErr;
}
