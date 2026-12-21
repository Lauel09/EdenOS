/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_TYPES_H__
#define __VIMAGE_TYPES_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long vImagePixelCount;
typedef ssize_t vImage_Error;
typedef uint32_t vImage_Flags;

typedef uint8_t Pixel_8;
typedef uint16_t Pixel_16U;
typedef int16_t Pixel_16S;
typedef float Pixel_F;
typedef uint8_t Pixel_8888[4];
typedef float Pixel_FFFF[4];

typedef struct vImage_Buffer {
    void *data;
    vImagePixelCount height;
    vImagePixelCount width;
    size_t rowBytes;
} vImage_Buffer;

typedef struct vImage_AffineTransform {
    float a, b, c, d;
    float tx, ty;
} vImage_AffineTransform;

typedef struct vImage_YpCbCrToARGBMatrix {
    float Yp;
    float Cr_R;
    float Cr_G;
    float Cb_G;
    float Cb_B;
} vImage_YpCbCrToARGBMatrix;

typedef struct vImage_ARGBToYpCbCrMatrix {
    float R_Yp;
    float G_Yp;
    float B_Yp;
    float R_Cb;
    float G_Cb;
    float B_Cb_R_Cr;
    float G_Cr;
    float B_Cr;
} vImage_ARGBToYpCbCrMatrix;

typedef struct vImage_YpCbCrPixelRange {
    int32_t Yp_bias;
    int32_t CbCr_bias;
    int32_t YpRangeMax;
    int32_t CbCrRangeMax;
    int32_t YpMax;
    int32_t YpMin;
    int32_t CbCrMax;
    int32_t CbCrMin;
} vImage_YpCbCrPixelRange;

typedef struct vImage_YpCbCrToARGB {
    uint8_t __attribute__((__aligned__(16))) opaque[128];
} vImage_YpCbCrToARGB;

typedef struct vImage_ARGBToYpCbCr {
    uint8_t __attribute__((__aligned__(16))) opaque[128];
} vImage_ARGBToYpCbCr;

typedef struct vImage_CGImageFormat {
    uint32_t bitsPerComponent;
    uint32_t bitsPerPixel;
    void *colorSpace;
    uint32_t bitmapInfo;
    uint32_t version;
    const double *decode;
    int renderingIntent;
} vImage_CGImageFormat;

typedef void *ResamplingFilter;

/* Error codes (exact Apple macOS ABI values) */
enum {
    kvImageNoError                      = 0,
    kvImageRoiLargerThanInputBuffer     = -21766,
    kvImageInvalidKernelSize            = -21767,
    kvImageInvalidEdgeStyle             = -21768,
    kvImageInvalidOffset_X              = -21769,
    kvImageInvalidOffset_Y              = -21770,
    kvImageMemoryAllocationError        = -21771,
    kvImageNullPointerArgument          = -21772,
    kvImageInvalidParameter             = -21773,
    kvImageBufferSizeMismatch           = -21774,
    kvImageUnknownFlagsBit              = -21775,
    kvImageInternalError                = -21776,
    kvImageInvalidRowBytes              = -21777,
    kvImageInvalidImageFormat           = -21778,
    kvImageColorSyncIsAbsent            = -21779,
    kvImageOutOfPlaceOperationRequired  = -21780,
    kvImageInvalidImageObject           = -21781,
    kvImageInvalidCVImageFormat         = -21782,
    kvImageUnsupportedConversion        = -21783,
    kvImageCoreVideoIsAbsent            = -21784
};

/* Flags (exact Apple macOS ABI values) */
enum {
    kvImageNoFlags                      = 0,
    kvImageLeaveAlphaUnchanged          = 1,
    kvImageCopyInPlace                  = 2,
    kvImageBackgroundColorFill          = 4,
    kvImageEdgeExtend                   = 8,
    kvImageDoNotTile                    = 16,
    kvImageHighQualityResampling        = 32,
    kvImageTruncateKernel               = 64,
    kvImageGetTempBufferSize            = 128,
    kvImagePrintDiagnosticsToConsole    = 256,
    kvImageNoAllocate                   = 512,
    kvImageHDRContent                   = 1024,
    kvImageDoNotClamp                   = 2048
};

/* Rotation constants */
enum {
    kRotate0DegreesClockwise            = 0,
    kRotate90DegreesCounterClockwise    = 1,
    kRotate180DegreesClockwise          = 2,
    kRotate270DegreesCounterClockwise   = 3,
    kRotate90DegreesClockwise           = 3,
    kRotate270DegreesClockwise          = 1
};

/* YpCbCr pixel format types */
typedef uint32_t vImageYpCbCrType;
enum {
    kvImage422CbYpCrYp8                 = 0,
    kvImage422YpCbYpCr8                 = 1,
    kvImage422CbYpCrYp8_AA8             = 2,
    kvImage420Yp8_Cb8_Cr8               = 3,
    kvImage420Yp8_CbCr8                 = 4,
    kvImage444AYpCbCr8                  = 5,
    kvImage444CrYpCb8                   = 6
};

/* ARGB pixel format types */
typedef uint32_t vImageARGBType;
enum {
    kvImageARGB8888                     = 0,
    kvImageARGB16U                      = 1,
    kvImageARGB16Q12                    = 2
};

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_TYPES_H__ */
