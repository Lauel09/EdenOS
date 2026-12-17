/* SPDX-License-Identifier: MPL-2.0 */
/* ICC profile parsing: header, tag table, curve/matrix/LUT tags.  The field
   layout follows the ICC.1 specification (v2 and v4) and the tag types the
   system profiles use. */
#include "ColorSyncInternal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

bool CSReadU32(const uint8_t *p, uint32_t *out) {
    *out = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
    return true;
}

bool CSReadU16(const uint8_t *p, uint16_t *out) {
    *out = (uint16_t)((uint16_t)p[0] << 8 | (uint16_t)p[1]);
    return true;
}

double CSReadS15Fixed16(const uint8_t *p) {
    int32_t v = (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]);
    return (double)v / 65536.0;
}

uint32_t CSICCComponentCount(uint32_t dataSpace) {
    switch (dataSpace) {
    case CS_SPACE_RGB:
        return 3;
    case CS_SPACE_CMYK:
        return 4;
    case CS_SPACE_GRAY:
        return 1;
    case CS_SPACE_LAB:
    case CS_SPACE_XYZ:
        return 3;
    default:
        return 0;
    }
}

bool CSICCParseBytes(const uint8_t *bytes, size_t length, CSICCProfile *icc) {
    if (bytes == NULL || length < 132)
        return false;
    memset(icc, 0, sizeof *icc);
    icc->bytes = bytes;
    icc->length = length;
    icc->declaredSize = (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | (uint32_t)bytes[3];
    if (icc->declaredSize < 132 || icc->declaredSize > length)
        return false;
    if (memcmp(bytes + 36, "acsp", 4) != 0)
        return false;
    icc->version = (uint32_t)bytes[8] << 24 | (uint32_t)bytes[9] << 16 | (uint32_t)bytes[10] << 8 | (uint32_t)bytes[11];
    icc->deviceClass = (uint32_t)bytes[12] << 24 | (uint32_t)bytes[13] << 16 | (uint32_t)bytes[14] << 8 | (uint32_t)bytes[15];
    icc->dataSpace = (uint32_t)bytes[16] << 24 | (uint32_t)bytes[17] << 16 | (uint32_t)bytes[18] << 8 | (uint32_t)bytes[19];
    icc->pcs = (uint32_t)bytes[20] << 24 | (uint32_t)bytes[21] << 16 | (uint32_t)bytes[22] << 8 | (uint32_t)bytes[23];
    for (int i = 0; i < 3; i++)
        icc->illuminant[i] = CSReadS15Fixed16(bytes + 68 + 4 * i);
    icc->tagCount = (int)((uint32_t)bytes[128] << 24 | (uint32_t)bytes[129] << 16 | (uint32_t)bytes[130] << 8 | (uint32_t)bytes[131]);
    if (icc->tagCount < 0 || icc->tagCount > CS_MAX_TAGS)
        return false;
    if (132 + (size_t)icc->tagCount * 12 > icc->declaredSize)
        return false;
    for (int i = 0; i < icc->tagCount; i++) {
        const uint8_t *p = bytes + 132 + 12 * i;
        icc->tags[i].signature = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
        icc->tags[i].offset = (uint32_t)p[4] << 24 | (uint32_t)p[5] << 16 | (uint32_t)p[6] << 8 | (uint32_t)p[7];
        icc->tags[i].size = (uint32_t)p[8] << 24 | (uint32_t)p[9] << 16 | (uint32_t)p[10] << 8 | (uint32_t)p[11];
        if ((size_t)icc->tags[i].offset + icc->tags[i].size > icc->declaredSize)
            return false;
        if (icc->tags[i].size < 8)
            return false;
    }
    return true;
}

bool CSICCParse(CFDataRef data, CSICCProfile *icc) {
    if (data == NULL)
        return false;
    if (!CSICCParseBytes((const uint8_t *)CFDataGetBytePtr(data), (size_t)CFDataGetLength(data), icc))
        return false;
    icc->data = (CFDataRef)CFRetain(data);
    return true;
}

void CSICCRelease(CSICCProfile *icc) {
    if (icc->data != NULL)
        CFRelease(icc->data);
    memset(icc, 0, sizeof *icc);
}

const CSTag *CSICCFindTag(const CSICCProfile *icc, uint32_t signature) {
    for (int i = 0; i < icc->tagCount; i++)
        if (icc->tags[i].signature == signature)
            return &icc->tags[i];
    return NULL;
}

size_t CSCurvePayloadSize(const uint8_t *payload) {
    uint32_t type = (uint32_t)payload[0] << 24 | (uint32_t)payload[1] << 16 | (uint32_t)payload[2] << 8 | (uint32_t)payload[3];
    if (type == CSSIG('c', 'u', 'r', 'v')) {
        uint32_t count = (uint32_t)payload[8] << 24 | (uint32_t)payload[9] << 16 | (uint32_t)payload[10] << 8 | (uint32_t)payload[11];
        return 12 + (size_t)count * 2;
    }
    if (type == CSSIG('p', 'a', 'r', 'a')) {
        uint16_t func = (uint16_t)((uint16_t)payload[8] << 8 | payload[9]);
        static const int params[5] = {1, 3, 4, 5, 7};
        return 12 + (size_t)(func < 5 ? params[func] : 1) * 4;
    }
    return 8;
}

bool CSCurveFromPayload(const uint8_t *payload, uint32_t size, CSCurve *curve) {
    memset(curve, 0, sizeof *curve);
    curve->kind = CSCurveIdentity;
    if (size < 12)
        return false;
    uint32_t type = (uint32_t)payload[0] << 24 | (uint32_t)payload[1] << 16 | (uint32_t)payload[2] << 8 | (uint32_t)payload[3];
    if (type == CSSIG('c', 'u', 'r', 'v')) {
        uint32_t count = (uint32_t)payload[8] << 24 | (uint32_t)payload[9] << 16 | (uint32_t)payload[10] << 8 | (uint32_t)payload[11];
        if (count == 0)
            return true;
        if (count == 1) {
            if (size < 14)
                return false;
            curve->kind = CSCurveGamma;
            curve->gamma = (double)((uint16_t)payload[12] << 8 | payload[13]) / 256.0;
            return true;
        }
        if (size < 12 + count * 2)
            return false;
        curve->kind = CSCurveTable;
        curve->table = payload + 12;
        curve->count = count;
        return true;
    }
    if (type == CSSIG('p', 'a', 'r', 'a')) {
        uint16_t func = (uint16_t)((uint16_t)payload[8] << 8 | payload[9]);
        static const int params[5] = {1, 3, 4, 5, 7};
        if (func > 4 || size < 12 + (uint32_t)params[func] * 4)
            return false;
        curve->kind = CSCurveParametric;
        curve->func = func;
        for (int i = 0; i < params[func]; i++)
            curve->p[i] = CSReadS15Fixed16(payload + 12 + 4 * i);
        return true;
    }
    return false;
}

bool CSCurveFromICC(const CSICCProfile *icc, uint32_t signature, CSCurve *curve) {
    const CSTag *tag = CSICCFindTag(icc, signature);
    if (tag == NULL)
        return false;
    return CSCurveFromPayload(icc->bytes + tag->offset, tag->size, curve);
}

static double curveTableValue(const CSCurve *curve, uint32_t index) {
    const uint8_t *p = curve->table + index * 2;
    return (double)((uint16_t)p[0] << 8 | p[1]) / 65535.0;
}

double CSCurveEvaluate(const CSCurve *curve, double x) {
    switch (curve->kind) {
    case CSCurveIdentity:
        return x;
    case CSCurveGamma:
        if (x <= 0)
            return 0;
        return pow(x, curve->gamma);
    case CSCurveTable: {
        if (curve->count == 0)
            return x;
        if (x <= 0)
            return curveTableValue(curve, 0);
        if (x >= 1)
            return curveTableValue(curve, curve->count - 1);
        double u = x * (double)(curve->count - 1);
        uint32_t i = (uint32_t)u;
        double f = u - (double)i;
        if (i >= curve->count - 1)
            return curveTableValue(curve, curve->count - 1);
        double a = curveTableValue(curve, i);
        double b = curveTableValue(curve, i + 1);
        return a + (b - a) * f;
    }
    case CSCurveParametric: {
        double g = curve->p[0], a = curve->p[1], b = curve->p[2], c = curve->p[3];
        double d = curve->p[4], e = curve->p[5], f = curve->p[6];
        switch (curve->func) {
        case 0:
            return x <= 0 ? 0 : pow(x, g);
        case 1:
            if (x < -b / a)
                return 0;
            return pow(a * x + b, g);
        case 2:
            if (x < -b / a)
                return c;
            return pow(a * x + b, g) + c;
        case 3:
            if (x < d)
                return c * x;
            return pow(a * x + b, g);
        case 4:
            if (x < d)
                return c * x + f;
            return pow(a * x + b, g) + e;
        default:
            return x;
        }
    }
    }
    return x;
}

double CSCurveInvert(const CSCurve *curve, double y) {
    switch (curve->kind) {
    case CSCurveIdentity:
        return y;
    case CSCurveGamma:
        if (y <= 0)
            return 0;
        return pow(y, 1.0 / curve->gamma);
    case CSCurveTable: {
        if (curve->count < 2)
            return y;
        double lo = curveTableValue(curve, 0);
        double hi = curveTableValue(curve, curve->count - 1);
        if (y <= lo)
            return 0;
        if (y >= hi)
            return 1;
        uint32_t a = 0, b = curve->count - 1;
        while (b - a > 1) {
            uint32_t mid = (a + b) / 2;
            if (curveTableValue(curve, mid) <= y)
                a = mid;
            else
                b = mid;
        }
        double va = curveTableValue(curve, a);
        double vb = curveTableValue(curve, b);
        double frac = vb > va ? (y - va) / (vb - va) : 0;
        return ((double)a + frac) / (double)(curve->count - 1);
    }
    case CSCurveParametric: {
        double lo = 0, hi = 1;
        if (y <= CSCurveEvaluate(curve, 0))
            return 0;
        if (y >= CSCurveEvaluate(curve, 1))
            return 1;
        for (int i = 0; i < 60; i++) {
            double mid = (lo + hi) * 0.5;
            if (CSCurveEvaluate(curve, mid) < y)
                lo = mid;
            else
                hi = mid;
        }
        return (lo + hi) * 0.5;
    }
    }
    return y;
}

static bool readXYZTag(const CSICCProfile *icc, uint32_t signature, double out[3]) {
    const CSTag *tag = CSICCFindTag(icc, signature);
    if (tag == NULL || tag->size < 20)
        return false;
    const uint8_t *p = icc->bytes + tag->offset;
    for (int i = 0; i < 3; i++)
        out[i] = CSReadS15Fixed16(p + 8 + 4 * i);
    return true;
}

static double det3(const double m[3][3]) {
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
           m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

static bool invert3(const double m[3][3], double out[3][3]) {
    double d = det3(m);
    if (fabs(d) < 1e-12)
        return false;
    out[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / d;
    out[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / d;
    out[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / d;
    out[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) / d;
    out[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / d;
    out[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / d;
    out[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / d;
    out[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / d;
    out[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / d;
    return true;
}

bool CSMatrixProfileFromICC(const CSICCProfile *icc, CSMatrixProfile *mp) {
    memset(mp, 0, sizeof *mp);
    mp->white[0] = 0.9642;
    mp->white[1] = 1.0;
    mp->white[2] = 0.8249;
    readXYZTag(icc, CS_TAG_WTPT, mp->white);
    if (icc->dataSpace == CS_SPACE_GRAY) {
        mp->gray = true;
        if (!CSCurveFromICC(icc, CS_TAG_KTRC, &mp->curves[0]))
            return false;
        mp->valid = true;
        return true;
    }
    if (icc->dataSpace != CS_SPACE_RGB)
        return false;
    double r[3], g[3], b[3];
    if (!readXYZTag(icc, CS_TAG_RXYZ, r) || !readXYZTag(icc, CS_TAG_GXYZ, g) || !readXYZTag(icc, CS_TAG_BXYZ, b))
        return false;
    for (int i = 0; i < 3; i++) {
        mp->matrix[i][0] = r[i];
        mp->matrix[i][1] = g[i];
        mp->matrix[i][2] = b[i];
    }
    if (!CSCurveFromICC(icc, CS_TAG_RTRC, &mp->curves[0]))
        return false;
    if (!CSCurveFromICC(icc, CS_TAG_GTRC, &mp->curves[1]))
        return false;
    if (!CSCurveFromICC(icc, CS_TAG_BTRC, &mp->curves[2]))
        return false;
    if (!invert3(mp->matrix, mp->inverse))
        return false;
    mp->valid = true;
    return true;
}

bool CSLUTFromICC(const CSICCProfile *icc, uint32_t signature, CSLUT *lut) {
    memset(lut, 0, sizeof *lut);
    const CSTag *tag = CSICCFindTag(icc, signature);
    if (tag == NULL)
        return false;
    const uint8_t *p = icc->bytes + tag->offset;
    uint32_t size = tag->size;
    if (size < 12)
        return false;
    uint32_t type = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
    if (type == CSSIG('m', 'f', 't', '1')) {
        int in = p[8], out = p[9], grid = p[10];
        if (in < 1 || in > 4 || out < 1 || out > 4 || grid < 2)
            return false;
        size_t inSize = (size_t)in * 256;
        size_t clutSize = 1;
        for (int i = 0; i < in; i++)
            clutSize *= (size_t)grid;
        clutSize *= (size_t)out;
        size_t outSize = (size_t)out * 256;
        if (48 + inSize + clutSize + outSize > size)
            return false;
        lut->kind = CSLUTMft1;
        lut->inChan = in;
        lut->outChan = out;
        lut->grid = grid;
        lut->entryBytes = 1;
        lut->inputTables = p + 48;
        lut->clut = lut->inputTables + inSize;
        lut->outputTables = lut->clut + clutSize;
        return true;
    }
    if (type == CSSIG('m', 'f', 't', '2')) {
        int in = p[8], out = p[9], grid = p[10];
        if (in < 1 || in > 4 || out < 1 || out > 4 || grid < 2)
            return false;
        size_t inSize = (size_t)in * 256 * 2;
        size_t clutSize = 1;
        for (int i = 0; i < in; i++)
            clutSize *= (size_t)grid;
        clutSize *= (size_t)out * 2;
        size_t outSize = (size_t)out * 256 * 2;
        if (52 + inSize + clutSize + outSize > size)
            return false;
        lut->kind = CSLUTMft2;
        lut->inChan = in;
        lut->outChan = out;
        lut->grid = grid;
        lut->entryBytes = 2;
        lut->inputTables = p + 52;
        lut->clut = lut->inputTables + inSize;
        lut->outputTables = lut->clut + clutSize;
        return true;
    }
    if (type == CSSIG('m', 'A', 'B', ' ') || type == CSSIG('m', 'B', 'A', ' ')) {
        int in = p[8], out = p[9];
        if (in < 1 || in > 4 || out < 1 || out > 4)
            return false;
        uint32_t offB = (uint32_t)p[12] << 24 | (uint32_t)p[13] << 16 | (uint32_t)p[14] << 8 | (uint32_t)p[15];
        uint32_t offMatrix = (uint32_t)p[16] << 24 | (uint32_t)p[17] << 16 | (uint32_t)p[18] << 8 | (uint32_t)p[19];
        uint32_t offM = (uint32_t)p[20] << 24 | (uint32_t)p[21] << 16 | (uint32_t)p[22] << 8 | (uint32_t)p[23];
        uint32_t offClut = (uint32_t)p[24] << 24 | (uint32_t)p[25] << 16 | (uint32_t)p[26] << 8 | (uint32_t)p[27];
        uint32_t offA = (uint32_t)p[28] << 24 | (uint32_t)p[29] << 16 | (uint32_t)p[30] << 8 | (uint32_t)p[31];
        if (offB >= size || offClut >= size || offA >= size)
            return false;
        lut->kind = type == CSSIG('m', 'A', 'B', ' ') ? CSLUTMAB : CSLUTMBA;
        lut->inChan = in;
        lut->outChan = out;
        lut->entryBytes = 1;
        lut->bCurves = p + offB;
        lut->mCurves = offM ? p + offM : NULL;
        lut->aCurves = p + offA;
        lut->clut = p + offClut;
        lut->grid = lut->clut[0];
        if (lut->grid < 2)
            return false;
        if (offMatrix) {
            lut->hasMatrix = true;
            const uint8_t *m = p + offMatrix;
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++)
                    lut->matrix[i][j] = CSReadS15Fixed16(m + 4 * (i * 3 + j));
                lut->matrixOffset[i] = CSReadS15Fixed16(m + 36 + 4 * i);
            }
        }
        return true;
    }
    return false;
}
