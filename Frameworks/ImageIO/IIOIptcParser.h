/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_IIO_IPTC_PARSER_H
#define EDEN_IIO_IPTC_PARSER_H

#import <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Parse raw IPTC-IIM (0x1C 0x02 ...) records into a mutable {IPTC} dictionary. */
CFMutableDictionaryRef _iio_parse_iptc_iim(const uint8_t *iim, size_t len);

/* Extract and parse APP13 ("Photoshop 3.0\0" -> 8BIM 0x0404) IPTC dictionary from a JPEG. */
CFMutableDictionaryRef _iio_extract_jpeg_iptc_dict(const uint8_t *jpeg, size_t len);

/* Serialize an {IPTC} dictionary into raw IPTC-IIM record bytes. */
CFDataRef _iio_serialize_iptc_iim(CFDictionaryRef iptcDict);

/* Serialize an {IPTC} dictionary into a complete JPEG APP13 payload
 * ("Photoshop 3.0\0" + 8BIM 0x0404 header + IPTC-IIM records). */
CFDataRef _iio_serialize_iptc_app13(CFDictionaryRef iptcDict);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_IIO_IPTC_PARSER_H */
