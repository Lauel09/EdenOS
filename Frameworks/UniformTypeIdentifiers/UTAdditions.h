/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenOS UniformTypeIdentifiers - NSString and NSURL UTAdditions categories.
 */

#ifndef __UNIFORMTYPEIDENTIFIERS_UTADDITIONS__
#define __UNIFORMTYPEIDENTIFIERS_UTADDITIONS__

#import <Foundation/Foundation.h>

#import <UniformTypeIdentifiers/UTDefines.h>
#import <UniformTypeIdentifiers/UTType.h>

__BEGIN_DECLS
NS_ASSUME_NONNULL_BEGIN
UT_AVAILABLE_BEGIN

@interface NSString (UTAdditions)

- (NSString *)stringByAppendingPathComponent:(NSString *)partialName
                            conformingToType:(UTType *)contentType;
- (NSString *)stringByAppendingPathExtensionForType:(UTType *)contentType;

@end

@interface NSURL (UTAdditions)

- (NSURL *)URLByAppendingPathComponent:(NSString *)partialName
                      conformingToType:(UTType *)contentType;
- (NSURL *)URLByAppendingPathExtensionForType:(UTType *)contentType;

@end

UT_AVAILABLE_END
NS_ASSUME_NONNULL_END
__END_DECLS

#endif /* __UNIFORMTYPEIDENTIFIERS_UTADDITIONS__ */
