/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CGImageSourceICNS.h -- Apple .icns icon container support for ImageIO.
 *
 * Enumerates PNG-backed (icp4..icp6, ic07..ic14, ic04/ic05 PNG) and classic
 * PackBits RLE (is32+s8mk, il32+l8mk, ih32+h8mk, it32+t8mk, ic04/ic05 ARGB)
 * icon representations and decodes them into premultiplied RGBA8 CGImageRefs.
 */

#ifndef _EDEN_CGIMAGESOURCE_ICNS_H_
#define _EDEN_CGIMAGESOURCE_ICNS_H_

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGImage.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool _eden_icns_sniff(const unsigned char *p, CFIndex len);
unsigned _eden_icns_count(const unsigned char *p, CFIndex len);
CFDictionaryRef _eden_icns_copy_properties(const unsigned char *p, CFIndex len, unsigned index);
CGImageRef _eden_icns_create_image(const unsigned char *p, CFIndex len, unsigned index);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_CGIMAGESOURCE_ICNS_H_ */
