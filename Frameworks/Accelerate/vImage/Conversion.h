/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VIMAGE_CONVERSION_H__
#define __VIMAGE_CONVERSION_H__

#include <vImage/vImage_Types.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const vImage_YpCbCrToARGBMatrix * const kvImage_YpCbCrToARGBMatrix_ITU_R_601_4;
extern const vImage_YpCbCrToARGBMatrix * const kvImage_YpCbCrToARGBMatrix_ITU_R_709_2;
extern const vImage_ARGBToYpCbCrMatrix * const kvImage_ARGBToYpCbCrMatrix_ITU_R_601_4;
extern const vImage_ARGBToYpCbCrMatrix * const kvImage_ARGBToYpCbCrMatrix_ITU_R_709_2;

vImage_Error vImageConvert_YpCbCrToARGB_GenerateConversion(
    const vImage_YpCbCrToARGBMatrix *matrix,
    const vImage_YpCbCrPixelRange *pixelRange,
    vImage_YpCbCrToARGB *outInfo,
    vImageYpCbCrType inYpCbCrType,
    vImageARGBType outARGBType,
    vImage_Flags flags);

vImage_Error vImageConvert_ARGBToYpCbCr_GenerateConversion(
    const vImage_ARGBToYpCbCrMatrix *matrix,
    const vImage_YpCbCrPixelRange *pixelRange,
    vImage_ARGBToYpCbCr *outInfo,
    vImageARGBType inARGBType,
    vImageYpCbCrType outYpCbCrType,
    vImage_Flags flags);

vImage_Error vImageConvert_420Yp8_CbCr8ToARGB8888(
    const vImage_Buffer *srcYp,
    const vImage_Buffer *srcCbCr,
    const vImage_Buffer *dest,
    const vImage_YpCbCrToARGB *info,
    const uint8_t permuteMap[4],
    const uint8_t alpha,
    vImage_Flags flags);

vImage_Error vImageConvert_420Yp8_Cb8_Cr8ToARGB8888(
    const vImage_Buffer *srcYp,
    const vImage_Buffer *srcCb,
    const vImage_Buffer *srcCr,
    const vImage_Buffer *dest,
    const vImage_YpCbCrToARGB *info,
    const uint8_t permuteMap[4],
    const uint8_t alpha,
    vImage_Flags flags);

vImage_Error vImageConvert_ARGB8888To420Yp8_CbCr8(
    const vImage_Buffer *src,
    const vImage_Buffer *destYp,
    const vImage_Buffer *destCbCr,
    const vImage_ARGBToYpCbCr *info,
    const uint8_t permuteMap[4],
    vImage_Flags flags);

vImage_Error vImageConvert_ARGB8888To420Yp8_Cb8_Cr8(
    const vImage_Buffer *src,
    const vImage_Buffer *destYp,
    const vImage_Buffer *destCb,
    const vImage_Buffer *destCr,
    const vImage_ARGBToYpCbCr *info,
    const uint8_t permuteMap[4],
    vImage_Flags flags);

vImage_Error vImagePermuteChannels_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const uint8_t permuteMap[4],
    vImage_Flags flags);

vImage_Error vImageConvert_RGB888toARGB8888(
    const vImage_Buffer *rgbSrc,
    const vImage_Buffer *aSrc,
    Pixel_8 alpha,
    const vImage_Buffer *argbDest,
    bool premultiply,
    vImage_Flags flags);

vImage_Error vImageConvert_ARGB8888toRGB888(
    const vImage_Buffer *argbSrc,
    const vImage_Buffer *rgbDest,
    vImage_Flags flags);

vImage_Error vImageConvert_Planar8toARGB8888(
    const vImage_Buffer *srcA,
    const vImage_Buffer *srcR,
    const vImage_Buffer *srcG,
    const vImage_Buffer *srcB,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImageConvert_ARGB8888toPlanar8(
    const vImage_Buffer *srcARGB,
    const vImage_Buffer *destA,
    const vImage_Buffer *destR,
    const vImage_Buffer *destG,
    const vImage_Buffer *destB,
    vImage_Flags flags);

#define vImageConvert_RGBA8888toPlanar8(_src, _red, _green, _blue, _alpha, _flags) \
    vImageConvert_ARGB8888toPlanar8((_src), (_red), (_green), (_blue), (_alpha), (_flags))
#define vImageConvert_BGRA8888toPlanar8(_src, _blue, _green, _red, _alpha, _flags) \
    vImageConvert_ARGB8888toPlanar8((_src), (_blue), (_green), (_red), (_alpha), (_flags))

vImage_Error vImageConvert_Planar8toPlanarF(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    Pixel_F maxFloat,
    Pixel_F minFloat,
    vImage_Flags flags);

vImage_Error vImageConvert_PlanarFtoPlanar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    Pixel_F maxFloat,
    Pixel_F minFloat,
    vImage_Flags flags);

vImage_Error vImageConvert_PlanarFtoARGB8888(
    const vImage_Buffer *srcA,
    const vImage_Buffer *srcR,
    const vImage_Buffer *srcG,
    const vImage_Buffer *srcB,
    const vImage_Buffer *dest,
    const Pixel_FFFF maxFloat,
    const Pixel_FFFF minFloat,
    vImage_Flags flags);

vImage_Error vImageConvert_ARGB8888toPlanarF(
    const vImage_Buffer *src,
    const vImage_Buffer *alpha,
    const vImage_Buffer *red,
    const vImage_Buffer *green,
    const vImage_Buffer *blue,
    const Pixel_FFFF maxFloat,
    const Pixel_FFFF minFloat,
    vImage_Flags flags);

vImage_Error vImageConvert_16Uto8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImageConvert_8to16U(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImageConvert_Planar16UtoPlanar8(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImageConvert_Planar8toPlanar16U(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    vImage_Flags flags);

vImage_Error vImageTableLookUp_ARGB8888(
    const vImage_Buffer *src,
    const vImage_Buffer *dest,
    const Pixel_8 alphaTable[256],
    const Pixel_8 redTable[256],
    const Pixel_8 greenTable[256],
    const Pixel_8 blueTable[256],
    vImage_Flags flags);

#ifdef __cplusplus
}
#endif

#endif /* __VIMAGE_CONVERSION_H__ */
