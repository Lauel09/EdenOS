/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenOS UniformTypeIdentifiers - tag class constants.
 */

#ifndef __UNIFORMTYPEIDENTIFIERS_UTTAGCLASS__
#define __UNIFORMTYPEIDENTIFIERS_UTTAGCLASS__

#import <Foundation/Foundation.h>

#import <UniformTypeIdentifiers/UTDefines.h>

__BEGIN_DECLS
NS_ASSUME_NONNULL_BEGIN

/* Tag class for filename extensions such as "txt" (no leading period). */
UT_EXPORT NSString *const UTTagClassFilenameExtension;

/* Tag class for MIME types such as "text/plain". */
UT_EXPORT NSString *const UTTagClassMIMEType;

NS_ASSUME_NONNULL_END
__END_DECLS

#endif /* __UNIFORMTYPEIDENTIFIERS_UTTAGCLASS__ */
