/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSUserInterfaceCompressionOptions — immutable set of compression options
 * with set algebra over standard and custom identifiers. */
#ifndef EDEN_NS_USER_INTERFACE_COMPRESSION_OPTIONS_H
#define EDEN_NS_USER_INTERFACE_COMPRESSION_OPTIONS_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSUserInterfaceCompressionOptions : NSObject <NSCopying> {
    NSSet *_identifiers;
}

- (instancetype)init;
- (instancetype)initWithIdentifier:(NSString *)identifier;
- (instancetype)initWithIdentifiers:(NSArray<NSString *> *)identifiers;

@property (class, readonly, copy) NSUserInterfaceCompressionOptions *standardOptions;
@property (class, readonly, copy) NSUserInterfaceCompressionOptions *breakEqualWidthsOption;
@property (class, readonly, copy) NSUserInterfaceCompressionOptions *hideImagesOption;
@property (class, readonly, copy) NSUserInterfaceCompressionOptions *hideTextOption;
@property (class, readonly, copy) NSUserInterfaceCompressionOptions *reduceMetricsOption;

@property (readonly, getter=isEmpty) BOOL empty;

- (BOOL)containsOptions:(NSUserInterfaceCompressionOptions *)options;
- (BOOL)intersectsOptions:(NSUserInterfaceCompressionOptions *)options;
- (NSUserInterfaceCompressionOptions *)optionsByAddingOptions:(NSUserInterfaceCompressionOptions *)options;
- (NSUserInterfaceCompressionOptions *)optionsByRemovingOptions:(NSUserInterfaceCompressionOptions *)options;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_USER_INTERFACE_COMPRESSION_OPTIONS_H */
