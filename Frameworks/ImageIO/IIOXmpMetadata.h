/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_IIO_XMP_METADATA_H
#define EDEN_IIO_XMP_METADATA_H

#import <CoreFoundation/CoreFoundation.h>
#import "CGImageMetadata.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Parse an XMP packet (raw <x:xmpmeta>, <rdf:RDF>, or <?xpacket ...?> wrapped)
 * using Libraries/libxml2 with strict XXE protection (XML_PARSE_NONET | XML_PARSE_NOENT
 * plus null external entity loader and DOCTYPE/ENTITY rejection).
 * Returns a newly retained CGImageMetadataRef or NULL on error/unsafe XML. */
CGImageMetadataRef _iio_xmp_create_metadata_from_data(CFDataRef data);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_IIO_XMP_METADATA_H */
