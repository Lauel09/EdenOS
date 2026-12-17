/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenOS UniformTypeIdentifiers - UTType class.
 */

#ifndef __UNIFORMTYPEIDENTIFIERS_UTTYPE__
#define __UNIFORMTYPEIDENTIFIERS_UTTYPE__

#import <Foundation/Foundation.h>

#import <UniformTypeIdentifiers/UTDefines.h>
#import <UniformTypeIdentifiers/UTTagClass.h>

__BEGIN_DECLS
NS_ASSUME_NONNULL_BEGIN
UT_AVAILABLE_BEGIN

/* A type in the uniform type hierarchy, identified by its UTI. */
UT_EXPORT_CLASS UT_SUBCLASSING_RESTRICTED
@interface UTType : NSObject <NSCopying, NSSecureCoding>

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

/* A type for the identifier, or nil when the identifier is unknown. */
+ (nullable instancetype)typeWithIdentifier:(NSString *)identifier;

/* Equivalent to typeWithTag:tagClass:UTTagClassFilenameExtension conforming to
 * UTTypeData. A dynamic type is returned when the extension is unknown. */
+ (nullable instancetype)typeWithFilenameExtension:(NSString *)filenameExtension;
+ (nullable instancetype)typeWithFilenameExtension:(NSString *)filenameExtension
                                  conformingToType:(nullable UTType *)supertype;

/* Equivalent to typeWithTag:tagClass:UTTagClassMIMEType conforming to
 * UTTypeData. A dynamic type is returned when the MIME type is unknown. */
+ (nullable instancetype)typeWithMIMEType:(NSString *)mimeType;
+ (nullable instancetype)typeWithMIMEType:(NSString *)mimeType
                        conformingToType:(nullable UTType *)supertype;

@property (readonly) NSString *identifier;
@property (readonly, nullable) NSString *preferredFilenameExtension;
@property (readonly, nullable) NSString *preferredMIMEType;
@property (readonly, nullable) NSString *localizedDescription;
@property (readonly, nullable) NSNumber *version;
@property (readonly, nullable) NSURL *referenceURL;
@property (readonly, getter=isDynamic) BOOL dynamic;
@property (readonly, getter=isDeclared) BOOL declared;
@property (readonly, getter=isPublicType) BOOL publicType;

@end

@interface UTType (Conformance)

- (BOOL)conformsToType:(UTType *)type;
- (BOOL)isSupertypeOfType:(UTType *)type;
- (BOOL)isSubtypeOfType:(UTType *)type;
@property (readonly) NSSet *supertypes;

@end

@interface UTType (UTTagSpecification)

+ (nullable instancetype)typeWithTag:(NSString *)tag
                           tagClass:(NSString *)tagClass
                   conformingToType:(nullable UTType *)supertype;
+ (NSArray *)typesWithTag:(NSString *)tag
                          tagClass:(NSString *)tagClass
                  conformingToType:(nullable UTType *)supertype;

@property (readonly) NSDictionary *tags;

@end

@interface UTType (LocalConstants)

+ (UTType *)exportedTypeWithIdentifier:(NSString *)identifier;
+ (UTType *)exportedTypeWithIdentifier:(NSString *)identifier
                     conformingToType:(UTType *)parentType;
+ (UTType *)importedTypeWithIdentifier:(NSString *)identifier;
+ (UTType *)importedTypeWithIdentifier:(NSString *)identifier
                     conformingToType:(UTType *)parentType;

@end

UT_AVAILABLE_END
NS_ASSUME_NONNULL_END
__END_DECLS

#endif /* __UNIFORMTYPEIDENTIFIERS_UTTYPE__ */
