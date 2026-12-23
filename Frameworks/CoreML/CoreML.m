/* SPDX-License-Identifier: MPL-2.0 */
#import "CoreML.h"
#include <dispatch/dispatch.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Exported Error Domain (verified against macOS CoreML runtime)
 * ------------------------------------------------------------------------- */

NSString *const MLModelErrorDomain = @"com.apple.CoreML";

static NSError *ml_make_error(MLModelError code, NSString *description) {
    NSDictionary *userInfo = nil;
    if (description != nil) {
        userInfo = [NSDictionary dictionaryWithObject:description forKey:NSLocalizedDescriptionKey];
    }
    return [NSError errorWithDomain:MLModelErrorDomain code:code userInfo:userInfo];
}

/* -------------------------------------------------------------------------
 * IEEE 754 binary16 (Float16) <-> float32 software conversion
 * Portable pure C (zero F16C/AVX instructions on amd64 Penryn).
 * ------------------------------------------------------------------------- */

static uint16_t ml_float_to_f16(float value) {
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));

    uint32_t sign = (bits >> 16) & 0x8000U;
    int32_t exp = (int32_t)((bits >> 23) & 0xFFU) - 127 + 15;
    uint32_t frac = bits & 0x007FFFFFU;

    if (((bits >> 23) & 0xFFU) == 0xFFU) {
        /* Inf or NaN */
        if (frac == 0) {
            return (uint16_t)(sign | 0x7C00U);
        }
        uint16_t nan_frac = (uint16_t)(frac >> 13);
        if (nan_frac == 0) {
            nan_frac = 1;
        }
        return (uint16_t)(sign | 0x7C00U | nan_frac);
    }

    if (exp <= 0) {
        if (exp < -10) {
            return (uint16_t)sign;
        }
        uint32_t mant = frac | 0x00800000U;
        uint32_t shift = (uint32_t)(14 - exp);
        uint32_t half_lsb = 1U << (shift - 1U);
        uint32_t round_mask = (1U << shift) - 1U;
        uint32_t rem = mant & round_mask;
        uint32_t res = mant >> shift;
        if (rem > half_lsb || (rem == half_lsb && (res & 1U) != 0U)) {
            res++;
        }
        return (uint16_t)(sign | res);
    }

    if (exp >= 31) {
        return (uint16_t)(sign | 0x7C00U);
    }

    uint32_t rem = frac & 0x1FFFU;
    uint32_t res = frac >> 13;
    if (rem > 0x1000U || (rem == 0x1000U && (res & 1U) != 0U)) {
        res++;
        if (res == 0x0400U) {
            res = 0;
            exp++;
            if (exp >= 31) {
                return (uint16_t)(sign | 0x7C00U);
            }
        }
    }
    return (uint16_t)(sign | ((uint32_t)exp << 10) | res);
}

static float ml_f16_to_float(uint16_t h) {
    uint32_t sign = ((uint32_t)(h & 0x8000U)) << 16;
    uint32_t exp = (uint32_t)((h >> 10) & 0x1FU);
    uint32_t frac = (uint32_t)(h & 0x03FFU);
    uint32_t bits = 0;

    if (exp == 0U) {
        if (frac == 0U) {
            bits = sign;
        } else {
            exp = 1U;
            while ((frac & 0x0400U) == 0U) {
                frac <<= 1;
                exp--;
            }
            frac &= 0x03FFU;
            bits = sign | ((exp + 127U - 15U) << 23) | (frac << 13);
        }
    } else if (exp == 31U) {
        bits = sign | 0x7F800000U | (frac << 13);
    } else {
        bits = sign | ((exp + 127U - 15U) << 23) | (frac << 13);
    }

    float out = 0.0f;
    memcpy(&out, &bits, sizeof(out));
    return out;
}

static size_t ml_element_size(MLMultiArrayDataType dataType) {
    switch (dataType) {
        case MLMultiArrayDataTypeDouble:
            return sizeof(double);
        case MLMultiArrayDataTypeFloat32:
            return sizeof(float);
        case MLMultiArrayDataTypeFloat16:
            return sizeof(uint16_t);
        case MLMultiArrayDataTypeInt32:
            return sizeof(int32_t);
        case MLMultiArrayDataTypeInt8:
            return sizeof(int8_t);
        default:
            return 0;
    }
}

/* -------------------------------------------------------------------------
 * MLMultiArray
 * ------------------------------------------------------------------------- */

@implementation MLMultiArray {
    void *_dataPointer;
    MLMultiArrayDataType _dataType;
    NSArray *_shape;
    NSArray *_strides;
    NSInteger _count;
    NSInteger _byteSize;
    BOOL _ownsBuffer;
    void (^_deallocator)(void *bytes);
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (nullable instancetype)initWithShape:(NSArray *)shape
                              dataType:(MLMultiArrayDataType)dataType
                                 error:(NSError **)error {
    if (shape == nil) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric, @"Shape cannot be nil");
        }
        [self release];
        return nil;
    }

    size_t elemSize = ml_element_size(dataType);
    if (elemSize == 0) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric, @"Unsupported MLMultiArrayDataType");
        }
        [self release];
        return nil;
    }

    NSUInteger rank = [shape count];
    NSInteger *dims = NULL;
    NSInteger *strideVals = NULL;
    if (rank > 0) {
        dims = (NSInteger *)calloc(rank, sizeof(NSInteger));
        strideVals = (NSInteger *)calloc(rank, sizeof(NSInteger));
        if (dims == NULL || strideVals == NULL) {
            free(dims);
            free(strideVals);
            if (error != NULL) {
                *error = ml_make_error(MLModelErrorGeneric, @"Failed to allocate shape metadata");
            }
            [self release];
            return nil;
        }
    }

    for (NSUInteger i = 0; i < rank; i++) {
        NSInteger d = [[shape objectAtIndex:i] integerValue];
        if (d < 0) {
            free(dims);
            free(strideVals);
            if (error != NULL) {
                *error = ml_make_error(MLModelErrorGeneric, @"Shape dimensions must be non-negative");
            }
            [self release];
            return nil;
        }
        dims[i] = d;
    }

    NSInteger running = 1;
    for (NSUInteger idx = rank; idx > 0; idx--) {
        NSUInteger i = idx - 1;
        strideVals[i] = running;
        if (dims[i] == 0) {
            running = 0;
        } else if (running > 0 && dims[i] > NSIntegerMax / running) {
            free(dims);
            free(strideVals);
            if (error != NULL) {
                *error = ml_make_error(MLModelErrorGeneric, @"MLMultiArray shape overflow");
            }
            [self release];
            return nil;
        } else {
            running *= dims[i];
        }
    }

    NSInteger totalCount = running;
    if (totalCount > 0 && (size_t)totalCount > SIZE_MAX / elemSize) {
        free(dims);
        free(strideVals);
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric, @"MLMultiArray byte size overflow");
        }
        [self release];
        return nil;
    }

    size_t allocCount = totalCount > 0 ? (size_t)totalCount : 1;
    void *buf = calloc(allocCount, elemSize);
    if (buf == NULL) {
        free(dims);
        free(strideVals);
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric, @"Failed to allocate MLMultiArray storage");
        }
        [self release];
        return nil;
    }

    NSMutableArray *stridesArr = [[NSMutableArray alloc] initWithCapacity:rank];
    for (NSUInteger i = 0; i < rank; i++) {
        [stridesArr addObject:[NSNumber numberWithInteger:strideVals[i]]];
    }
    free(dims);
    free(strideVals);

    self = [super init];
    if (self == nil) {
        free(buf);
        [stridesArr release];
        return nil;
    }

    _dataPointer = buf;
    _dataType = dataType;
    _shape = [shape copy];
    _strides = [stridesArr copy];
    [stridesArr release];
    _count = totalCount;
    _byteSize = (NSInteger)((size_t)totalCount * elemSize);
    _ownsBuffer = YES;
    _deallocator = nil;
    return self;
}

- (nullable instancetype)initWithDataPointer:(void *)dataPointer
                                       shape:(NSArray *)shape
                                    dataType:(MLMultiArrayDataType)dataType
                                     strides:(NSArray *)strides
                                 deallocator:(void (^_Nullable)(void *bytes))deallocator
                                       error:(NSError **)error {
    if (shape == nil || strides == nil || [shape count] != [strides count]) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric,
                                   @"Shape and strides must be non-nil and have equal length");
        }
        [self release];
        return nil;
    }

    size_t elemSize = ml_element_size(dataType);
    if (elemSize == 0) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric, @"Unsupported MLMultiArrayDataType");
        }
        [self release];
        return nil;
    }

    NSUInteger rank = [shape count];
    NSInteger totalCount = 1;
    NSInteger maxOffset = 0;
    for (NSUInteger i = 0; i < rank; i++) {
        NSInteger d = [[shape objectAtIndex:i] integerValue];
        NSInteger s = [[strides objectAtIndex:i] integerValue];
        if (d < 0 || s < 0) {
            if (error != NULL) {
                *error = ml_make_error(MLModelErrorGeneric,
                                       @"Shape and stride values must be non-negative");
            }
            [self release];
            return nil;
        }
        if (d == 0) {
            totalCount = 0;
        } else {
            if (totalCount > 0 && d > NSIntegerMax / totalCount) {
                if (error != NULL) {
                    *error = ml_make_error(MLModelErrorGeneric, @"MLMultiArray shape overflow");
                }
                [self release];
                return nil;
            }
            totalCount *= d;
            if (d > 1 && s > 0) {
                if ((d - 1) > (NSIntegerMax - maxOffset) / s) {
                    if (error != NULL) {
                        *error = ml_make_error(MLModelErrorGeneric, @"MLMultiArray stride overflow");
                    }
                    [self release];
                    return nil;
                }
                maxOffset += (d - 1) * s;
            }
        }
    }

    if (dataPointer == NULL && totalCount > 0) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric, @"dataPointer cannot be NULL");
        }
        [self release];
        return nil;
    }

    self = [super init];
    if (self == nil) {
        return nil;
    }

    _dataPointer = dataPointer;
    _dataType = dataType;
    _shape = [shape copy];
    _strides = [strides copy];
    _count = totalCount;
    _byteSize = totalCount > 0 ? (NSInteger)((size_t)(maxOffset + 1) * elemSize) : 0;
    _ownsBuffer = NO;
    _deallocator = deallocator != nil ? [deallocator copy] : nil;
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    MLMultiArrayDataType dt = (MLMultiArrayDataType)[coder decodeIntegerForKey:@"dataType"];
    NSSet *arrayClasses = [NSSet setWithObjects:[NSArray class], [NSNumber class], nil];
    NSArray *shape = [coder decodeObjectOfClasses:arrayClasses forKey:@"shape"];
    NSData *data = [coder decodeObjectOfClass:[NSData class] forKey:@"data"];
    NSError *err = nil;
    self = [self initWithShape:shape dataType:dt error:&err];
    if (self != nil && data != nil && _dataPointer != NULL && _byteSize > 0) {
        NSUInteger copyLen = [data length];
        if (copyLen > (NSUInteger)_byteSize) {
            copyLen = (NSUInteger)_byteSize;
        }
        memcpy(_dataPointer, [data bytes], copyLen);
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:(NSInteger)_dataType forKey:@"dataType"];
    [coder encodeObject:_shape forKey:@"shape"];
    [coder encodeObject:_strides forKey:@"strides"];
    if (_dataPointer != NULL && _byteSize > 0) {
        NSData *data = [NSData dataWithBytes:_dataPointer length:(NSUInteger)_byteSize];
        [coder encodeObject:data forKey:@"data"];
    }
}

- (void)dealloc {
    if (_ownsBuffer) {
        free(_dataPointer);
        _dataPointer = NULL;
    } else if (_deallocator != nil) {
        _deallocator(_dataPointer);
        [_deallocator release];
        _deallocator = nil;
    }
    [_shape release];
    [_strides release];
    [super dealloc];
}

- (void *)dataPointer {
    return _dataPointer;
}

- (MLMultiArrayDataType)dataType {
    return _dataType;
}

- (NSArray *)shape {
    return _shape;
}

- (NSArray *)strides {
    return _strides;
}

- (NSInteger)count {
    return _count;
}

- (NSInteger)_offsetForLinearIndex:(NSInteger)idx {
    if (idx < 0 || idx >= _count) {
        [NSException raise:NSRangeException
                    format:@"Index %ld out of bounds for MLMultiArray of count %ld", (long)idx,
                           (long)_count];
    }
    NSUInteger rank = [_shape count];
    if (rank == 0) {
        return 0;
    }
    NSInteger rem = idx;
    NSInteger offset = 0;
    for (NSUInteger r = rank; r > 0; r--) {
        NSUInteger i = r - 1;
        NSInteger dim = [[_shape objectAtIndex:i] integerValue];
        NSInteger stride = [[_strides objectAtIndex:i] integerValue];
        NSInteger coord = rem % dim;
        rem /= dim;
        offset += coord * stride;
    }
    return offset;
}

- (NSInteger)_offsetForKey:(NSArray *)key {
    NSUInteger rank = [_shape count];
    if (key == nil || [key count] != rank) {
        [NSException raise:NSInvalidArgumentException
                    format:@"Key rank %lu does not match MLMultiArray rank %lu",
                           (unsigned long)[key count], (unsigned long)rank];
    }
    NSInteger offset = 0;
    for (NSUInteger i = 0; i < rank; i++) {
        NSInteger coord = [[key objectAtIndex:i] integerValue];
        NSInteger dim = [[_shape objectAtIndex:i] integerValue];
        if (coord < 0 || coord >= dim) {
            [NSException raise:NSRangeException
                        format:@"Index %ld out of bounds for dimension %lu (size %ld)", (long)coord,
                               (unsigned long)i, (long)dim];
        }
        NSInteger stride = [[_strides objectAtIndex:i] integerValue];
        offset += coord * stride;
    }
    return offset;
}

- (NSNumber *)_readNumberAtOffset:(NSInteger)offset {
    switch (_dataType) {
        case MLMultiArrayDataTypeDouble: {
            const double *p = (const double *)_dataPointer;
            return [NSNumber numberWithDouble:p[offset]];
        }
        case MLMultiArrayDataTypeFloat32: {
            const float *p = (const float *)_dataPointer;
            return [NSNumber numberWithFloat:p[offset]];
        }
        case MLMultiArrayDataTypeFloat16: {
            const uint16_t *p = (const uint16_t *)_dataPointer;
            return [NSNumber numberWithFloat:ml_f16_to_float(p[offset])];
        }
        case MLMultiArrayDataTypeInt32: {
            const int32_t *p = (const int32_t *)_dataPointer;
            return [NSNumber numberWithInt:p[offset]];
        }
        case MLMultiArrayDataTypeInt8: {
            const int8_t *p = (const int8_t *)_dataPointer;
            return [NSNumber numberWithChar:p[offset]];
        }
        default:
            return [NSNumber numberWithInt:0];
    }
}

- (void)_writeNumber:(NSNumber *)obj atOffset:(NSInteger)offset {
    switch (_dataType) {
        case MLMultiArrayDataTypeDouble: {
            double *p = (double *)_dataPointer;
            p[offset] = [obj doubleValue];
            break;
        }
        case MLMultiArrayDataTypeFloat32: {
            float *p = (float *)_dataPointer;
            p[offset] = [obj floatValue];
            break;
        }
        case MLMultiArrayDataTypeFloat16: {
            uint16_t *p = (uint16_t *)_dataPointer;
            p[offset] = ml_float_to_f16([obj floatValue]);
            break;
        }
        case MLMultiArrayDataTypeInt32: {
            int32_t *p = (int32_t *)_dataPointer;
            p[offset] = (int32_t)[obj intValue];
            break;
        }
        case MLMultiArrayDataTypeInt8: {
            int8_t *p = (int8_t *)_dataPointer;
            p[offset] = (int8_t)[obj charValue];
            break;
        }
        default:
            break;
    }
}

- (NSNumber *)objectAtIndexedSubscript:(NSInteger)idx {
    NSInteger offset = [self _offsetForLinearIndex:idx];
    return [self _readNumberAtOffset:offset];
}

- (void)setObject:(NSNumber *)obj atIndexedSubscript:(NSInteger)idx {
    NSInteger offset = [self _offsetForLinearIndex:idx];
    [self _writeNumber:obj atOffset:offset];
}

- (NSNumber *)objectForKeyedSubscript:(NSArray *)key {
    NSInteger offset = [self _offsetForKey:key];
    return [self _readNumberAtOffset:offset];
}

- (void)setObject:(NSNumber *)obj forKeyedSubscript:(NSArray *)key {
    NSInteger offset = [self _offsetForKey:key];
    [self _writeNumber:obj atOffset:offset];
}

- (void)getBytesWithHandler:(void (^)(const void *bytes, NSInteger size))handler {
    if (handler != nil) {
        handler(_dataPointer, _byteSize);
    }
}

- (void)getMutableBytesWithHandler:(void (^)(void *mutableBytes, NSInteger size,
                                             NSArray *strides))handler {
    if (handler != nil) {
        handler(_dataPointer, _byteSize, _strides);
    }
}

- (BOOL)isEqualToMultiArray:(MLMultiArray *)other {
    if (self == other) {
        return YES;
    }
    if (other == nil || _dataType != other->_dataType || _count != other->_count) {
        return NO;
    }
    if (![_shape isEqualToArray:other->_shape]) {
        return NO;
    }
    for (NSInteger i = 0; i < _count; i++) {
        NSNumber *a = [self objectAtIndexedSubscript:i];
        NSNumber *b = [other objectAtIndexedSubscript:i];
        if (![a isEqualToNumber:b]) {
            return NO;
        }
    }
    return YES;
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[MLMultiArray class]]) {
        return NO;
    }
    return [self isEqualToMultiArray:(MLMultiArray *)object];
}

@end

/* -------------------------------------------------------------------------
 * MLFeatureValue
 * ------------------------------------------------------------------------- */

@implementation MLFeatureValue {
    MLFeatureType _type;
    BOOL _undefined;
    int64_t _int64Value;
    double _doubleValue;
    NSString *_stringValue;
    MLMultiArray *_multiArrayValue;
    NSDictionary *_dictionaryValue;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initWithType:(MLFeatureType)type undefined:(BOOL)undefined {
    self = [super init];
    if (self != nil) {
        _type = type;
        _undefined = undefined;
    }
    return self;
}

+ (instancetype)featureValueWithInt64:(int64_t)value {
    MLFeatureValue *fv = [[MLFeatureValue alloc] _initWithType:MLFeatureTypeInt64 undefined:NO];
    if (fv != nil) {
        fv->_int64Value = value;
    }
    return [fv autorelease];
}

+ (instancetype)featureValueWithDouble:(double)value {
    MLFeatureValue *fv = [[MLFeatureValue alloc] _initWithType:MLFeatureTypeDouble undefined:NO];
    if (fv != nil) {
        fv->_doubleValue = value;
    }
    return [fv autorelease];
}

+ (instancetype)featureValueWithString:(NSString *)value {
    MLFeatureValue *fv = [[MLFeatureValue alloc] _initWithType:MLFeatureTypeString undefined:NO];
    if (fv != nil) {
        fv->_stringValue = [value copy];
    }
    return [fv autorelease];
}

+ (instancetype)featureValueWithMultiArray:(MLMultiArray *)value {
    MLFeatureValue *fv = [[MLFeatureValue alloc] _initWithType:MLFeatureTypeMultiArray
                                                     undefined:NO];
    if (fv != nil) {
        fv->_multiArrayValue = [value retain];
    }
    return [fv autorelease];
}

+ (instancetype)undefinedFeatureValueWithType:(MLFeatureType)type {
    return [[[MLFeatureValue alloc] _initWithType:type undefined:YES] autorelease];
}

+ (nullable instancetype)featureValueWithDictionary:(NSDictionary *)value
                                              error:(NSError **)error {
    if (value == nil) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorFeatureType, @"Dictionary value cannot be nil");
        }
        return nil;
    }
    for (id key in value) {
        if (![key isKindOfClass:[NSString class]] && ![key isKindOfClass:[NSNumber class]]) {
            if (error != NULL) {
                *error = ml_make_error(MLModelErrorFeatureType,
                                       @"Dictionary keys must be NSString or NSNumber");
            }
            return nil;
        }
    }
    MLFeatureValue *fv = [[MLFeatureValue alloc] _initWithType:MLFeatureTypeDictionary
                                                     undefined:NO];
    if (fv != nil) {
        fv->_dictionaryValue = [value copy];
    }
    return [fv autorelease];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    MLFeatureType type = (MLFeatureType)[coder decodeIntegerForKey:@"type"];
    BOOL undef = [coder decodeBoolForKey:@"undefined"];
    self = [self _initWithType:type undefined:undef];
    if (self == nil || undef) {
        return self;
    }
    switch (type) {
        case MLFeatureTypeInt64:
            _int64Value = [coder decodeInt64ForKey:@"int64Value"];
            break;
        case MLFeatureTypeDouble:
            _doubleValue = [coder decodeDoubleForKey:@"doubleValue"];
            break;
        case MLFeatureTypeString:
            _stringValue = [[coder decodeObjectOfClass:[NSString class] forKey:@"stringValue"] copy];
            break;
        case MLFeatureTypeMultiArray:
            _multiArrayValue = [[coder decodeObjectOfClass:[MLMultiArray class]
                                                    forKey:@"multiArrayValue"] retain];
            break;
        case MLFeatureTypeDictionary: {
            NSSet *dictClasses = [NSSet setWithObjects:[NSDictionary class], [NSString class],
                                                       [NSNumber class], nil];
            _dictionaryValue = [[coder decodeObjectOfClasses:dictClasses
                                                      forKey:@"dictionaryValue"] copy];
            break;
        }
        default:
            break;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:(NSInteger)_type forKey:@"type"];
    [coder encodeBool:_undefined forKey:@"undefined"];
    if (_undefined) {
        return;
    }
    switch (_type) {
        case MLFeatureTypeInt64:
            [coder encodeInt64:_int64Value forKey:@"int64Value"];
            break;
        case MLFeatureTypeDouble:
            [coder encodeDouble:_doubleValue forKey:@"doubleValue"];
            break;
        case MLFeatureTypeString:
            [coder encodeObject:_stringValue forKey:@"stringValue"];
            break;
        case MLFeatureTypeMultiArray:
            [coder encodeObject:_multiArrayValue forKey:@"multiArrayValue"];
            break;
        case MLFeatureTypeDictionary:
            [coder encodeObject:_dictionaryValue forKey:@"dictionaryValue"];
            break;
        default:
            break;
    }
}

- (void)dealloc {
    [_stringValue release];
    [_multiArrayValue release];
    [_dictionaryValue release];
    [super dealloc];
}

- (MLFeatureType)type {
    return _type;
}

- (BOOL)isUndefined {
    return _undefined;
}

- (int64_t)int64Value {
    return (!_undefined && _type == MLFeatureTypeInt64) ? _int64Value : 0;
}

- (double)doubleValue {
    return (!_undefined && _type == MLFeatureTypeDouble) ? _doubleValue : 0.0;
}

- (NSString *)stringValue {
    return (!_undefined && _type == MLFeatureTypeString) ? _stringValue : nil;
}

- (MLMultiArray *)multiArrayValue {
    return (!_undefined && _type == MLFeatureTypeMultiArray) ? _multiArrayValue : nil;
}

- (NSDictionary *)dictionaryValue {
    return (!_undefined && _type == MLFeatureTypeDictionary) ? _dictionaryValue : nil;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (BOOL)isEqualToFeatureValue:(MLFeatureValue *)value {
    if (self == value) {
        return YES;
    }
    if (value == nil) {
        return NO;
    }
    if (_undefined && value->_undefined) {
        return YES;
    }
    if (_undefined || value->_undefined) {
        return NO;
    }
    if ((_type == MLFeatureTypeInt64 && value->_type == MLFeatureTypeDouble) ||
        (_type == MLFeatureTypeDouble && value->_type == MLFeatureTypeInt64)) {
        NSNumber *lhs = _type == MLFeatureTypeInt64 ? [NSNumber numberWithLongLong:_int64Value]
                                                    : [NSNumber numberWithDouble:_doubleValue];
        NSNumber *rhs = value->_type == MLFeatureTypeInt64
                            ? [NSNumber numberWithLongLong:value->_int64Value]
                            : [NSNumber numberWithDouble:value->_doubleValue];
        return [lhs isEqualToNumber:rhs];
    }
    if (_type != value->_type) {
        return NO;
    }
    switch (_type) {
        case MLFeatureTypeInt64:
            return _int64Value == value->_int64Value;
        case MLFeatureTypeDouble:
            return [[NSNumber numberWithDouble:_doubleValue]
                isEqualToNumber:[NSNumber numberWithDouble:value->_doubleValue]];
        case MLFeatureTypeString:
            return (_stringValue == value->_stringValue) ||
                   [_stringValue isEqualToString:value->_stringValue];
        case MLFeatureTypeMultiArray:
            return (_multiArrayValue == value->_multiArrayValue) ||
                   [_multiArrayValue isEqualToMultiArray:value->_multiArrayValue];
        case MLFeatureTypeDictionary:
            return (_dictionaryValue == value->_dictionaryValue) ||
                   [_dictionaryValue isEqualToDictionary:value->_dictionaryValue];
        default:
            return NO;
    }
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[MLFeatureValue class]]) {
        return NO;
    }
    return [self isEqualToFeatureValue:(MLFeatureValue *)object];
}

@end

/* -------------------------------------------------------------------------
 * MLModelConfiguration
 * ------------------------------------------------------------------------- */

@implementation MLModelConfiguration {
    NSString *_modelDisplayName;
    MLComputeUnits _computeUnits;
    BOOL _allowLowPrecisionAccumulationOnGPU;
    NSDictionary *_parameters;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _computeUnits = MLComputeUnitsAll;
        _allowLowPrecisionAccumulationOnGPU = NO;
        _modelDisplayName = nil;
        _parameters = nil;
    }
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self != nil) {
        _computeUnits = (MLComputeUnits)[coder decodeIntegerForKey:@"computeUnits"];
        _allowLowPrecisionAccumulationOnGPU =
            [coder decodeBoolForKey:@"allowLowPrecisionAccumulationOnGPU"];
        _modelDisplayName = [[coder decodeObjectOfClass:[NSString class]
                                                 forKey:@"modelDisplayName"] copy];
        NSSet *paramClasses = [NSSet setWithObjects:[NSDictionary class], [NSString class],
                                                    [NSNumber class], nil];
        _parameters = [[coder decodeObjectOfClasses:paramClasses forKey:@"parameters"] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:(NSInteger)_computeUnits forKey:@"computeUnits"];
    [coder encodeBool:_allowLowPrecisionAccumulationOnGPU
               forKey:@"allowLowPrecisionAccumulationOnGPU"];
    if (_modelDisplayName != nil) {
        [coder encodeObject:_modelDisplayName forKey:@"modelDisplayName"];
    }
    if (_parameters != nil) {
        [coder encodeObject:_parameters forKey:@"parameters"];
    }
}

- (void)dealloc {
    [_modelDisplayName release];
    [_parameters release];
    [super dealloc];
}

- (NSString *)modelDisplayName {
    return _modelDisplayName;
}

- (void)setModelDisplayName:(NSString *)modelDisplayName {
    if (_modelDisplayName != modelDisplayName) {
        [_modelDisplayName release];
        _modelDisplayName = [modelDisplayName copy];
    }
}

- (MLComputeUnits)computeUnits {
    return _computeUnits;
}

- (void)setComputeUnits:(MLComputeUnits)computeUnits {
    _computeUnits = computeUnits;
}

- (BOOL)allowLowPrecisionAccumulationOnGPU {
    return _allowLowPrecisionAccumulationOnGPU;
}

- (void)setAllowLowPrecisionAccumulationOnGPU:(BOOL)allowLowPrecisionAccumulationOnGPU {
    _allowLowPrecisionAccumulationOnGPU = allowLowPrecisionAccumulationOnGPU;
}

- (NSDictionary *)parameters {
    return _parameters;
}

- (void)setParameters:(NSDictionary *)parameters {
    if (_parameters != parameters) {
        [_parameters release];
        _parameters = [parameters copy];
    }
}

- (id)copyWithZone:(NSZone *)zone {
    MLModelConfiguration *copy = [[[self class] allocWithZone:zone] init];
    if (copy != nil) {
        copy->_computeUnits = _computeUnits;
        copy->_allowLowPrecisionAccumulationOnGPU = _allowLowPrecisionAccumulationOnGPU;
        copy->_modelDisplayName = [_modelDisplayName copy];
        copy->_parameters = [_parameters copy];
    }
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[MLModelConfiguration class]]) {
        return NO;
    }
    MLModelConfiguration *other = (MLModelConfiguration *)object;
    if (_computeUnits != other->_computeUnits ||
        _allowLowPrecisionAccumulationOnGPU != other->_allowLowPrecisionAccumulationOnGPU) {
        return NO;
    }
    BOOL nameEq = (_modelDisplayName == other->_modelDisplayName) ||
                  [_modelDisplayName isEqualToString:other->_modelDisplayName];
    BOOL paramsEq = (_parameters == other->_parameters) ||
                    [_parameters isEqualToDictionary:other->_parameters];
    return nameEq && paramsEq;
}

@end

/* -------------------------------------------------------------------------
 * MLPredictionOptions
 * ------------------------------------------------------------------------- */

@implementation MLPredictionOptions {
    BOOL _usesCPUOnly;
    NSDictionary *_outputBackings;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _usesCPUOnly = NO;
        _outputBackings = [[NSDictionary alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_outputBackings release];
    [super dealloc];
}

- (BOOL)usesCPUOnly {
    return _usesCPUOnly;
}

- (void)setUsesCPUOnly:(BOOL)usesCPUOnly {
    _usesCPUOnly = usesCPUOnly;
}

- (NSDictionary *)outputBackings {
    return _outputBackings;
}

- (void)setOutputBackings:(NSDictionary *)outputBackings {
    if (_outputBackings != outputBackings) {
        [_outputBackings release];
        _outputBackings = outputBackings != nil ? [outputBackings copy] : [[NSDictionary alloc] init];
    }
}

@end

/* -------------------------------------------------------------------------
 * MLModel
 * ------------------------------------------------------------------------- */

@implementation MLModel {
    MLModelConfiguration *_configuration;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _configuration = [[MLModelConfiguration alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_configuration release];
    [super dealloc];
}

- (MLModelConfiguration *)configuration {
    return _configuration;
}

+ (nullable instancetype)modelWithContentsOfURL:(NSURL *)url error:(NSError **)error {
    MLModelConfiguration *config = [[[MLModelConfiguration alloc] init] autorelease];
    return [self modelWithContentsOfURL:url configuration:config error:error];
}

+ (nullable instancetype)modelWithContentsOfURL:(NSURL *)url
                                  configuration:(MLModelConfiguration *)configuration
                                          error:(NSError **)error {
    (void)configuration;
    if (url == nil || ![url isFileURL] || [url path] == nil) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorGeneric, @"Invalid model URL");
        }
        return nil;
    }

    NSString *path = [url path];
    BOOL isDir = NO;
    BOOL exists = [[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir];
    if (!exists) {
        if (error != NULL) {
            NSString *msg = [NSString stringWithFormat:@"Model file does not exist at %@", path];
            *error = ml_make_error(MLModelErrorGeneric, msg);
        }
        return nil;
    }

    if (error != NULL) {
        NSString *msg =
            [NSString stringWithFormat:@"Unsupported or invalid compiled model at %@", path];
        *error = ml_make_error(MLModelErrorGeneric, msg);
    }
    return nil;
}

+ (void)loadContentsOfURL:(NSURL *)url
            configuration:(MLModelConfiguration *)configuration
        completionHandler:(void (^)(MLModel * _Nullable model, NSError * _Nullable error))handler {
    if (handler == nil) {
        return;
    }
    NSURL *retainedURL = [url copy];
    MLModelConfiguration *retainedConfig = [configuration copy];
    void (^copiedHandler)(MLModel *, NSError *) = [handler copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSError *err = nil;
        MLModel *model = [self modelWithContentsOfURL:retainedURL
                                        configuration:retainedConfig
                                                error:&err];
        copiedHandler(model, err);
        [copiedHandler release];
        [retainedConfig release];
        [retainedURL release];
    });
}

+ (nullable NSURL *)compileModelAtURL:(NSURL *)modelURL error:(NSError **)error {
    if (modelURL == nil || ![modelURL isFileURL] || [modelURL path] == nil) {
        if (error != NULL) {
            *error = ml_make_error(MLModelErrorIO, @"Invalid model URL for compilation");
        }
        return nil;
    }

    NSString *path = [modelURL path];
    BOOL exists = [[NSFileManager defaultManager] fileExistsAtPath:path];
    if (!exists) {
        if (error != NULL) {
            NSString *msg = [NSString stringWithFormat:@"Model file does not exist at %@", path];
            *error = ml_make_error(MLModelErrorIO, msg);
        }
        return nil;
    }

    if (error != NULL) {
        NSString *msg = [NSString stringWithFormat:@"Cannot compile CoreML model at %@", path];
        *error = ml_make_error(MLModelErrorIO, msg);
    }
    return nil;
}

+ (void)compileModelAtURL:(NSURL *)modelURL
        completionHandler:(void (^)(NSURL * _Nullable compiledModelURL,
                                    NSError * _Nullable error))handler {
    if (handler == nil) {
        return;
    }
    NSURL *retainedURL = [modelURL copy];
    void (^copiedHandler)(NSURL *, NSError *) = [handler copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSError *err = nil;
        NSURL *compiled = [self compileModelAtURL:retainedURL error:&err];
        copiedHandler(compiled, err);
        [copiedHandler release];
        [retainedURL release];
    });
}

- (nullable id<MLFeatureProvider>)predictionFromFeatures:(id<MLFeatureProvider>)input
                                                   error:(NSError **)error {
    MLPredictionOptions *opts = [[[MLPredictionOptions alloc] init] autorelease];
    return [self predictionFromFeatures:input options:opts error:error];
}

- (nullable id<MLFeatureProvider>)predictionFromFeatures:(id<MLFeatureProvider>)input
                                                 options:(MLPredictionOptions *)options
                                                   error:(NSError **)error {
    (void)input;
    (void)options;
    if (error != NULL) {
        *error = ml_make_error(MLModelErrorGeneric, @"No compiled model loaded");
    }
    return nil;
}

@end
