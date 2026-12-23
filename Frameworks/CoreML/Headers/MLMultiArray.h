/* SPDX-License-Identifier: MPL-2.0 */
#ifndef COREML_MLMULTIARRAY_H
#define COREML_MLMULTIARRAY_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MLMultiArrayDataType) {
    MLMultiArrayDataTypeDouble = 0x10000 | 64,
    MLMultiArrayDataTypeFloat64 = 0x10000 | 64,
    MLMultiArrayDataTypeFloat32 = 0x10000 | 32,
    MLMultiArrayDataTypeFloat16 = 0x10000 | 16,
    MLMultiArrayDataTypeFloat = 0x10000 | 32,
    MLMultiArrayDataTypeInt32 = 0x20000 | 32,
    MLMultiArrayDataTypeInt8 = 0x20000 | 8,
};

@interface MLMultiArray : NSObject <NSSecureCoding>

@property (readonly, nonatomic) void *dataPointer;
@property (readonly, nonatomic) MLMultiArrayDataType dataType;
@property (readonly, nonatomic) NSArray *shape;
@property (readonly, nonatomic) NSArray *strides;
@property (readonly, nonatomic) NSInteger count;

- (nullable instancetype)initWithShape:(NSArray *)shape
                              dataType:(MLMultiArrayDataType)dataType
                                 error:(NSError **)error;

- (nullable instancetype)initWithDataPointer:(void *)dataPointer
                                       shape:(NSArray *)shape
                                    dataType:(MLMultiArrayDataType)dataType
                                     strides:(NSArray *)strides
                                 deallocator:(void (^_Nullable)(void *bytes))deallocator
                                       error:(NSError **)error;

- (NSNumber *)objectAtIndexedSubscript:(NSInteger)idx;
- (NSNumber *)objectForKeyedSubscript:(NSArray *)key;
- (void)setObject:(NSNumber *)obj atIndexedSubscript:(NSInteger)idx;
- (void)setObject:(NSNumber *)obj forKeyedSubscript:(NSArray *)key;

- (void)getBytesWithHandler:(void (^)(const void *bytes, NSInteger size))handler;
- (void)getMutableBytesWithHandler:(void (^)(void *mutableBytes, NSInteger size,
                                             NSArray *strides))handler;

- (BOOL)isEqualToMultiArray:(MLMultiArray *)other;

@end

NS_ASSUME_NONNULL_END

#endif /* COREML_MLMULTIARRAY_H */
