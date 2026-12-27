/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * EdenXHCIHIDParser.h - Pure C/C++ USB HID Report Descriptor parser & report
 * bitfield decoder shared between EdenXHCIHID.cpp (kernel) and host unit tests.
 *
 * Fixes:
 *  - Per-Report-ID bit offset tracking (each Report ID starts at bit 0).
 *  - Global item Push/Pop stack support.
 *  - Combo interfaces carrying both Keyboard (0x01/0x06) and Mouse/Pointer
 *    (0x01/0x02, 0x01/0x01) collections on distinct Report IDs.
 *  - Descriptors larger than 256 bytes (up to 4096 bytes).
 */

#ifndef _EDEN_XHCI_HID_PARSER_H
#define _EDEN_XHCI_HID_PARSER_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RAVYN_HID_MAX_KEYS 16

typedef struct RavynHIDPointerLayout {
    bool     valid;
    bool     hasReportId;
    uint8_t  reportId;
    bool     isAbsolute;
    uint16_t btnBitOff;
    uint16_t btnBitCount;
    uint16_t xBitOff;
    uint16_t xBitSize;
    int32_t  xLogMin;
    int32_t  xLogMax;
    uint16_t yBitOff;
    uint16_t yBitSize;
    int32_t  yLogMin;
    int32_t  yLogMax;
    bool     hasWheel;
    uint16_t wheelBitOff;
    uint16_t wheelBitSize;
} RavynHIDPointerLayout;

typedef struct RavynHIDKeyboardLayout {
    bool     valid;
    bool     hasReportId;
    uint8_t  reportId;
    bool     hasMod;
    uint16_t modBitOff;
    bool     hasKeys;
    uint16_t keyBitOff;
    uint16_t keyCount;
} RavynHIDKeyboardLayout;

typedef struct RavynHIDParsedDescriptor {
    bool                   isKeyboard;
    bool                   isPointer;
    RavynHIDKeyboardLayout kbd;
    RavynHIDPointerLayout  ptr;
} RavynHIDParsedDescriptor;

static inline uint32_t
ravyn_hid_extract_unsigned_bits(const uint8_t *buf, uint32_t bufLen,
                                uint32_t bitOff, uint32_t bitCount)
{
    if (bitCount == 0 || bitCount > 32)
        return 0;
    uint32_t val = 0;
    for (uint32_t i = 0; i < bitCount; i++) {
        uint32_t b = bitOff + i;
        uint32_t byteIdx = b >> 3;
        if (byteIdx >= bufLen)
            break;
        if (buf[byteIdx] & (1U << (b & 7U)))
            val |= (1U << i);
    }
    return val;
}

static inline int32_t
ravyn_hid_extract_signed_bits(const uint8_t *buf, uint32_t bufLen,
                              uint32_t bitOff, uint32_t bitCount)
{
    uint32_t raw = ravyn_hid_extract_unsigned_bits(buf, bufLen, bitOff, bitCount);
    if (bitCount > 0 && bitCount < 32 && (raw & (1U << (bitCount - 1)))) {
        raw |= (~0U << bitCount);
    }
    return (int32_t)raw;
}

static inline void
ravyn_hid_parse_report_descriptor(const uint8_t *desc, uint32_t len,
                                  RavynHIDParsedDescriptor *out)
{
    if (!desc || !out)
        return;

    struct {
        uint32_t usagePage;
        int32_t  logMin;
        int32_t  logMax;
        uint32_t reportSize;
        uint32_t reportCount;
        uint8_t  reportId;
        bool     hasReportId;
    } g, gStack[8];
    memset(&g, 0, sizeof(g));
    uint32_t gDepth = 0;

    /* Per-Report-ID input bit offsets: each Report ID starts at bit 0. */
    uint32_t reportBitOff[256];
    memset(reportBitOff, 0, sizeof(reportBitOff));

    /* Track enclosing Application collection to avoid cross-collection clobber. */
    uint32_t collDepth = 0;
    uint32_t appUsagePage = 0;
    uint32_t appUsage = 0;

    uint32_t localUsages[32];
    uint32_t localUsageCount = 0;
    uint32_t localUsageMin = 0;
    uint32_t localUsageMax = 0;
    bool     hasUsageRange = false;

    uint32_t i = 0;
    while (i < len) {
        uint8_t hdr = desc[i++];
        if (hdr == 0xFE) {
            /* Long item */
            if (i + 2 > len)
                break;
            uint8_t dataSz = desc[i];
            i += 2 + dataSz;
            continue;
        }
        uint8_t szCode = hdr & 0x03;
        uint8_t dataLen = (szCode == 3) ? 4 : szCode;
        uint8_t itemType = (hdr >> 2) & 0x03; /* 0=Main, 1=Global, 2=Local */
        uint8_t itemTag  = (hdr >> 4) & 0x0F;
        if (i + dataLen > len)
            break;

        uint32_t uval = 0;
        for (uint8_t b = 0; b < dataLen; b++)
            uval |= ((uint32_t)desc[i + b] << (b * 8));
        int32_t sval = (int32_t)uval;
        if (dataLen == 1 && (uval & 0x80))
            sval = (int32_t)(uval | 0xFFFFFF00U);
        else if (dataLen == 2 && (uval & 0x8000))
            sval = (int32_t)(uval | 0xFFFF0000U);
        i += dataLen;

        if (itemType == 1) {
            /* Global items */
            switch (itemTag) {
                case 0x0: g.usagePage = uval; break;
                case 0x1: g.logMin = sval; break;
                case 0x2: g.logMax = sval; break;
                case 0x7: g.reportSize = uval; break;
                case 0x8:
                    g.reportId = (uint8_t)uval;
                    g.hasReportId = true;
                    break;
                case 0x9: g.reportCount = uval; break;
                case 0xA: /* Push */
                    if (gDepth < 8)
                        gStack[gDepth++] = g;
                    break;
                case 0xB: /* Pop */
                    if (gDepth > 0)
                        g = gStack[--gDepth];
                    break;
                default: break;
            }
        } else if (itemType == 2) {
            /* Local items */
            switch (itemTag) {
                case 0x0:
                    if (localUsageCount < 32)
                        localUsages[localUsageCount++] = uval;
                    break;
                case 0x1: localUsageMin = uval; hasUsageRange = true; break;
                case 0x2: localUsageMax = uval; hasUsageRange = true; break;
                default: break;
            }
        } else if (itemType == 0) {
            /* Main items */
            if (itemTag == 0xA /* Collection */) {
                if (collDepth == 0 && uval == 0x01 /* Application */) {
                    appUsagePage = g.usagePage;
                    appUsage = (localUsageCount > 0) ? localUsages[0] : 0;
                    if (appUsagePage == 0x01) {
                        if (appUsage == 0x06 /* Keyboard */)
                            out->isKeyboard = true;
                        else if (appUsage == 0x02 /* Mouse */ || appUsage == 0x01 /* Pointer */)
                            out->isPointer = true;
                    }
                } else if (g.usagePage == 0x01 && localUsageCount > 0) {
                    if (localUsages[0] == 0x06)
                        out->isKeyboard = true;
                    else if (localUsages[0] == 0x02 || localUsages[0] == 0x01)
                        out->isPointer = true;
                }
                collDepth++;
            } else if (itemTag == 0xC /* End Collection */) {
                if (collDepth > 0)
                    collDepth--;
                if (collDepth == 0) {
                    appUsagePage = 0;
                    appUsage = 0;
                }
            } else if (itemTag == 0x8 /* Input */) {
                bool isConst = (uval & 0x01) != 0;
                bool isVar   = (uval & 0x02) != 0;
                bool isRel   = (uval & 0x04) != 0;
                uint32_t totalBits = g.reportSize * g.reportCount;
                uint32_t bitOff = reportBitOff[g.reportId];

                bool inPointerApp = (appUsagePage == 0 ||
                                     (appUsagePage == 0x01 &&
                                      (appUsage == 0x02 || appUsage == 0x01)));
                bool inKeyboardApp = (appUsagePage == 0 ||
                                      (appUsagePage == 0x01 && appUsage == 0x06));

                if (!isConst) {
                    if (g.usagePage == 0x09 /* Button */ && inPointerApp) {
                        bool sameReport = !out->ptr.valid ||
                                          (out->ptr.hasReportId == g.hasReportId &&
                                           out->ptr.reportId == g.reportId);
                        if (sameReport && !out->ptr.btnBitCount) {
                            out->ptr.btnBitOff = (uint16_t)bitOff;
                            out->ptr.btnBitCount = (uint16_t)g.reportCount;
                            out->ptr.valid = true;
                            if (g.hasReportId) {
                                out->ptr.hasReportId = true;
                                out->ptr.reportId = g.reportId;
                            }
                        }
                    } else if (g.usagePage == 0x01 /* Generic Desktop */ && inPointerApp) {
                        bool sameReport = !out->ptr.valid ||
                                          (out->ptr.hasReportId == g.hasReportId &&
                                           out->ptr.reportId == g.reportId);
                        if (sameReport) {
                            for (uint32_t f = 0; f < g.reportCount; f++) {
                                uint32_t u = (f < localUsageCount) ? localUsages[f]
                                           : (hasUsageRange && (localUsageMin + f) <= localUsageMax
                                              ? (localUsageMin + f) : 0);
                                uint32_t fieldOff = bitOff + f * g.reportSize;
                                if (u == 0x30 /* X */ && !out->ptr.xBitSize) {
                                    out->ptr.xBitOff = (uint16_t)fieldOff;
                                    out->ptr.xBitSize = (uint16_t)g.reportSize;
                                    out->ptr.xLogMin = g.logMin;
                                    out->ptr.xLogMax = g.logMax;
                                    out->ptr.isAbsolute = !isRel;
                                    out->ptr.valid = true;
                                    out->isPointer = true;
                                    if (g.hasReportId) {
                                        out->ptr.hasReportId = true;
                                        out->ptr.reportId = g.reportId;
                                    }
                                } else if (u == 0x31 /* Y */ && !out->ptr.yBitSize) {
                                    out->ptr.yBitOff = (uint16_t)fieldOff;
                                    out->ptr.yBitSize = (uint16_t)g.reportSize;
                                    out->ptr.yLogMin = g.logMin;
                                    out->ptr.yLogMax = g.logMax;
                                    out->ptr.isAbsolute = !isRel;
                                    out->ptr.valid = true;
                                    out->isPointer = true;
                                    if (g.hasReportId) {
                                        out->ptr.hasReportId = true;
                                        out->ptr.reportId = g.reportId;
                                    }
                                } else if (u == 0x38 /* Wheel */ && !out->ptr.hasWheel) {
                                    out->ptr.hasWheel = true;
                                    out->ptr.wheelBitOff = (uint16_t)fieldOff;
                                    out->ptr.wheelBitSize = (uint16_t)g.reportSize;
                                }
                            }
                        }
                    } else if (g.usagePage == 0x07 /* Keyboard/Keypad */ && inKeyboardApp) {
                        bool sameReport = !out->kbd.valid ||
                                          (out->kbd.hasReportId == g.hasReportId &&
                                           out->kbd.reportId == g.reportId);
                        if (sameReport) {
                            if (isVar && g.reportSize == 1 && g.reportCount == 8 && !out->kbd.hasMod) {
                                out->kbd.hasMod = true;
                                out->kbd.modBitOff = (uint16_t)bitOff;
                                out->kbd.valid = true;
                                out->isKeyboard = true;
                                if (g.hasReportId) {
                                    out->kbd.hasReportId = true;
                                    out->kbd.reportId = g.reportId;
                                }
                            } else if (!isVar && g.reportSize == 8 && g.reportCount >= 1 && !out->kbd.hasKeys) {
                                out->kbd.hasKeys = true;
                                out->kbd.keyBitOff = (uint16_t)bitOff;
                                out->kbd.keyCount = (uint16_t)((g.reportCount > RAVYN_HID_MAX_KEYS)
                                                               ? RAVYN_HID_MAX_KEYS : g.reportCount);
                                out->kbd.valid = true;
                                out->isKeyboard = true;
                                if (g.hasReportId) {
                                    out->kbd.hasReportId = true;
                                    out->kbd.reportId = g.reportId;
                                }
                            } else {
                                out->isKeyboard = true;
                            }
                        }
                    }
                }
                reportBitOff[g.reportId] = bitOff + totalBits;
            }
            /* Main item clears all local state per HID 1.11 §6.2.2.8. */
            localUsageCount = 0;
            hasUsageRange = false;
        }
    }
}

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_XHCI_HID_PARSER_H */
