/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_IIO_EXIF_PARSER_H
#define EDEN_IIO_EXIF_PARSER_H

#import <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Extract the raw TIFF-header EXIF payload from a JPEG buffer (APP1 "Exif\0\0"). */
BOOL _iio_extract_jpeg_exif(const uint8_t *data, size_t len,
                            const uint8_t **outTiff, size_t *outLen);

/* Parse a TIFF/EXIF block (starting at "II*\0" or "MM\0*") into
 * {TIFF}, {Exif}, and {GPS} mutable dictionaries. Any out-pointer may be NULL.
 * Returns YES if at least one IFD tag was parsed. */
BOOL _iio_parse_exif_tiff_block(const uint8_t *tiff, size_t len,
                                CFMutableDictionaryRef *outTiff,
                                CFMutableDictionaryRef *outExif,
                                CFMutableDictionaryRef *outGPS);

/* Merge parsed EXIF dictionaries ({TIFF}, {Exif}, {GPS}, top-level Orientation)
 * into a CGImageSource properties dictionary. */
void _iio_merge_exif_into_properties(const uint8_t *tiff, size_t len,
                                     CFMutableDictionaryRef props);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_IIO_EXIF_PARSER_H */
