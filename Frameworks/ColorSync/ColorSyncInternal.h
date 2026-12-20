/* SPDX-License-Identifier: MPL-2.0 */
/* Shared internals for ColorSync.framework backed by upstream LittleCMS 2 (MIT). */
#ifndef __COLORSYNC_INTERNAL_H__
#define __COLORSYNC_INTERNAL_H__

#include "ColorSync.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFRuntime.h>
#include <lcms2.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CSSIG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

#define CS_TAG_A2B0 CSSIG('A', '2', 'B', '0')
#define CS_TAG_A2B1 CSSIG('A', '2', 'B', '1')
#define CS_TAG_A2B2 CSSIG('A', '2', 'B', '2')
#define CS_TAG_B2A0 CSSIG('B', '2', 'A', '0')
#define CS_TAG_B2A1 CSSIG('B', '2', 'A', '1')
#define CS_TAG_B2A2 CSSIG('B', '2', 'A', '2')
#define CS_TAG_WTPT CSSIG('w', 't', 'p', 't')
#define CS_TAG_RXYZ CSSIG('r', 'X', 'Y', 'Z')
#define CS_TAG_GXYZ CSSIG('g', 'X', 'Y', 'Z')
#define CS_TAG_BXYZ CSSIG('b', 'X', 'Y', 'Z')
#define CS_TAG_RTRC CSSIG('r', 'T', 'R', 'C')
#define CS_TAG_GTRC CSSIG('g', 'T', 'R', 'C')
#define CS_TAG_BTRC CSSIG('b', 'T', 'R', 'C')
#define CS_TAG_KTRC CSSIG('k', 'T', 'R', 'C')
#define CS_TAG_DESC CSSIG('d', 'e', 's', 'c')
#define CS_TAG_MLUC CSSIG('m', 'l', 'u', 'c')
#define CS_TAG_CHAD CSSIG('c', 'h', 'a', 'd')

#define CS_SPACE_RGB  CSSIG('R', 'G', 'B', ' ')
#define CS_SPACE_CMYK CSSIG('C', 'M', 'Y', 'K')
#define CS_SPACE_GRAY CSSIG('G', 'R', 'A', 'Y')
#define CS_SPACE_LAB  CSSIG('L', 'a', 'b', ' ')
#define CS_SPACE_XYZ  CSSIG('X', 'Y', 'Z', ' ')
#define CS_CLASS_LINK CSSIG('l', 'i', 'n', 'k')
#define CS_CLASS_ABSTRACT CSSIG('a', 'b', 's', 't')

#define CS_MAX_TAGS 128

typedef struct {
    uint32_t signature;
    uint32_t offset;
    uint32_t size;
} CSTag;

typedef struct {
    CFDataRef data;
    const uint8_t *bytes;
    size_t length;
    uint32_t declaredSize;
    uint32_t version;
    uint32_t deviceClass;
    uint32_t dataSpace;
    uint32_t pcs;
    uint32_t headerIntent;
    double illuminant[3];
    int tagCount;
    CSTag tags[CS_MAX_TAGS];
} CSICCProfile;

bool CSICCParse(CFDataRef data, CSICCProfile *icc);
bool CSICCParseBytes(const uint8_t *bytes, size_t length, CSICCProfile *icc);
void CSICCRelease(CSICCProfile *icc);
const CSTag *CSICCFindTag(const CSICCProfile *icc, uint32_t signature);
uint32_t CSICCComponentCount(uint32_t dataSpace);

/* LittleCMS 2 thread-safe context & profile helpers */
cmsContext CSCreateLCMSContext(void);
bool CSValidateLcmsProfile(cmsHPROFILE h);
cmsHPROFILE CSProfileOpenLCMS(cmsContext ctx, ColorSyncProfileRef prof);
CFDataRef CSProfileGetData(ColorSyncProfileRef prof);

/* IEEE 754 binary16 (FP16) conversion helpers */
float CSHalfToFloat(uint16_t h);
uint16_t CSFloatToHalf(float f);

bool CSReadU32(const uint8_t *p, uint32_t *out);
bool CSReadU16(const uint8_t *p, uint16_t *out);
double CSReadS15Fixed16(const uint8_t *p);

#endif
