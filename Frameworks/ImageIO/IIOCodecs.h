/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_IIO_CODECS_H
#define EDEN_IIO_CODECS_H

#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Format sniffers */
BOOL _iio_is_webp(const uint8_t *p, size_t len);
BOOL _iio_is_avif(const uint8_t *p, size_t len);
BOOL _iio_is_exr(const uint8_t *p, size_t len);
BOOL _iio_tiff_uses_webp(const uint8_t *p, size_t len);

/* WebP (libwebp 1.6.0: static + animated decode & encode, EXIF/ICC/XMP) */
size_t _iio_webp_count(const uint8_t *data, size_t len);
CFDictionaryRef _iio_webp_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel);
CFDataRef _iio_webp_copy_xmp(const uint8_t *data, size_t len);
CGImageRef _iio_webp_create_image(const uint8_t *data, size_t len, size_t index);
CFDataRef _iio_webp_encode_frames(CGImageRef const *images, const double *delaysSec, size_t count,
                                  float quality, BOOL lossless, int loopCount,
                                  CFDataRef iccData, CFDataRef exifData, CFDataRef xmpData);

/* AVIF (libavif 1.4.2 -> dav1d: 8-bit & 10/12-bit HDR static + animated decode, cICP/ICC/EXIF/XMP) */
size_t _iio_avif_count(const uint8_t *data, size_t len);
CFDictionaryRef _iio_avif_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel);
CFDataRef _iio_avif_copy_xmp(const uint8_t *data, size_t len);
CGImageRef _iio_avif_create_image(const uint8_t *data, size_t len, size_t index);

/* OpenEXR (TinyEXR 1.0.13 -> Libraries/zlib: linear HDR float RGBA decode & encode) */
size_t _iio_exr_count(const uint8_t *data, size_t len);
CFDictionaryRef _iio_exr_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel);
CGImageRef _iio_exr_create_image(const uint8_t *data, size_t len, size_t index);
CFDataRef _iio_exr_encode_image(CGImageRef image);

/* libtiff with WebP compression (decode & encode) */
size_t _iio_tiff_count(const uint8_t *data, size_t len);
CFDictionaryRef _iio_tiff_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel);
CGImageRef _iio_tiff_create_image(const uint8_t *data, size_t len, size_t index);
CFDataRef _iio_tiff_encode_webp(CGImageRef image, float quality, CFDataRef iccData);

/* Fast libjpeg-turbo IDCT subsampled decode (1/2, 1/4, 1/8) for JPEG thumbnails */
CGImageRef _iio_jpeg_decode_idct_scaled(const uint8_t *data, size_t len, int maxpx,
                                        size_t *outOrigW, size_t *outOrigH);
CGImageRef _iio_jpeg_decode_idct_thumbnail(const uint8_t *data, size_t len, int maxpx,
                                           int orient);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_IIO_CODECS_H */
