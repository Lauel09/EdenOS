/* SPDX-License-Identifier: MPL-2.0 */
/* AVMetadataItem & AVMutableMetadataItem clean-room implementation. */

#import <AVFoundation/AVMetadataItem.h>

AVMetadataKeySpace const AVMetadataKeySpaceCommon = @"comn";
AVMetadataKeySpace const AVMetadataKeySpaceQuickTimeMetadata = @"mdta";
AVMetadataKey const AVMetadataCommonKeyTitle = @"title";
AVMetadataKey const AVMetadataCommonKeyCreator = @"creator";
AVMetadataKey const AVMetadataCommonKeyCreationDate = @"creationDate";
AVMetadataKey const AVMetadataCommonKeySoftware = @"software";

@interface AVMetadataItem () {
@protected
    id<NSObject, NSCopying> _key;
    AVMetadataKeySpace _keySpace;
    AVMetadataIdentifier _identifier;
    NSLocale *_locale;
    NSString *_extendedLanguageTag;
    CMTime _time;
    CMTime _duration;
    NSString *_dataType;
    id<NSObject, NSCopying> _value;
    NSDictionary *_extraAttributes;
}
@end

static id<NSObject, NSCopying> avm_copy_obj(id<NSObject, NSCopying> obj) {
    if (!obj) {
        return nil;
    }
    return [obj copyWithZone:NULL];
}

static AVMetadataKey avm_common_key_for(id key, AVMetadataKeySpace keySpace) {
    if (!key || !keySpace) {
        return nil;
    }
    if ([keySpace isEqualToString:AVMetadataKeySpaceCommon]) {
        if ([key isKindOfClass:[NSString class]]) {
            return (AVMetadataKey)key;
        }
        return nil;
    }
    if ([keySpace isEqualToString:AVMetadataKeySpaceQuickTimeMetadata] &&
        [key isKindOfClass:[NSString class]]) {
        NSString *s = (NSString *)key;
        if ([s isEqualToString:@"com.apple.quicktime.title"]) {
            return AVMetadataCommonKeyTitle;
        }
        if ([s isEqualToString:@"com.apple.quicktime.author"] ||
            [s isEqualToString:@"com.apple.quicktime.creator"]) {
            return AVMetadataCommonKeyCreator;
        }
        if ([s isEqualToString:@"com.apple.quicktime.creationdate"]) {
            return AVMetadataCommonKeyCreationDate;
        }
        if ([s isEqualToString:@"com.apple.quicktime.software"]) {
            return AVMetadataCommonKeySoftware;
        }
    }
    return nil;
}

@implementation AVMetadataItem

- (instancetype)init {
    self = [super init];
    if (self) {
        _time = kCMTimeInvalid;
        _duration = kCMTimeInvalid;
    }
    return self;
}

- (void)_copyFieldsTo:(AVMetadataItem *)dst {
    dst->_key = avm_copy_obj(_key);
    dst->_keySpace = [_keySpace copy];
    dst->_identifier = [_identifier copy];
    dst->_locale = [_locale copy];
    dst->_extendedLanguageTag = [_extendedLanguageTag copy];
    dst->_time = _time;
    dst->_duration = _duration;
    dst->_dataType = [_dataType copy];
    dst->_value = avm_copy_obj(_value);
    dst->_extraAttributes = [_extraAttributes copy];
}

- (id)copyWithZone:(NSZone *)zone {
    if ([self class] == [AVMetadataItem class]) {
        return self;
    }
    AVMetadataItem *copy = [[AVMetadataItem allocWithZone:zone] init];
    [self _copyFieldsTo:copy];
    return copy;
}

- (id)mutableCopyWithZone:(NSZone *)zone {
    AVMutableMetadataItem *copy = [[AVMutableMetadataItem allocWithZone:zone] init];
    [self _copyFieldsTo:copy];
    return copy;
}

- (id<NSObject, NSCopying>)key {
    return _key;
}

- (AVMetadataKeySpace)keySpace {
    return _keySpace;
}

- (AVMetadataKey)commonKey {
    return avm_common_key_for(_key, _keySpace);
}

- (AVMetadataIdentifier)identifier {
    if (_identifier) {
        return _identifier;
    }
    if (_keySpace && [_key isKindOfClass:[NSString class]]) {
        NSString *prefix = [_keySpace isEqualToString:AVMetadataKeySpaceCommon] ? @"common" : _keySpace;
        return [NSString stringWithFormat:@"%@/%@", prefix, (NSString *)_key];
    }
    return nil;
}

- (NSLocale *)locale {
    return _locale;
}

- (NSString *)extendedLanguageTag {
    return _extendedLanguageTag;
}

- (CMTime)time {
    return _time;
}

- (CMTime)duration {
    return _duration;
}

- (NSString *)dataType {
    return _dataType;
}

- (id<NSObject, NSCopying>)value {
    return _value;
}

- (NSDictionary *)extraAttributes {
    return _extraAttributes;
}

- (NSString *)stringValue {
    if ([_value isKindOfClass:[NSString class]]) {
        return (NSString *)_value;
    }
    if ([_value isKindOfClass:[NSNumber class]]) {
        return [(NSNumber *)_value stringValue];
    }
    return nil;
}

- (NSNumber *)numberValue {
    if ([_value isKindOfClass:[NSNumber class]]) {
        return (NSNumber *)_value;
    }
    if ([_value isKindOfClass:[NSString class]]) {
        NSScanner *scanner = [NSScanner scannerWithString:(NSString *)_value];
        double parsed = 0.0;
        if ([scanner scanDouble:&parsed] && [scanner isAtEnd]) {
            return @(parsed);
        }
    }
    return nil;
}

- (NSDate *)dateValue {
    if ([_value isKindOfClass:[NSDate class]]) {
        return (NSDate *)_value;
    }
    return nil;
}

- (NSData *)dataValue {
    if ([_value isKindOfClass:[NSData class]]) {
        return (NSData *)_value;
    }
    return nil;
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[AVMetadataItem class]]) {
        return NO;
    }
    AVMetadataItem *other = (AVMetadataItem *)object;
    BOOL keyEq = (_key == other->_key) || [_key isEqual:other->_key];
    BOOL ksEq = (_keySpace == other->_keySpace) || [_keySpace isEqualToString:other->_keySpace];
    BOOL valEq = (_value == other->_value) || [_value isEqual:other->_value];
    BOOL locEq = (_locale == other->_locale) || [_locale isEqual:other->_locale];
    BOOL timeEq = (CMTIME_IS_INVALID(_time) && CMTIME_IS_INVALID(other->_time)) ||
                  (CMTimeCompare(_time, other->_time) == 0);
    BOOL durEq = (CMTIME_IS_INVALID(_duration) && CMTIME_IS_INVALID(other->_duration)) ||
                 (CMTimeCompare(_duration, other->_duration) == 0);
    return keyEq && ksEq && valEq && locEq && timeEq && durEq;
}

- (NSUInteger)hash {
    return [_key hash] ^ [_keySpace hash] ^ [_value hash];
}

+ (NSArray *)metadataItemsFromArray:(NSArray *)metadataItems
                                              withKey:(id)key
                                             keySpace:(AVMetadataKeySpace)keySpace {
    NSMutableArray *result = [[NSMutableArray alloc] init];
    for (AVMetadataItem *item in metadataItems) {
        BOOL keyOk = (!key) || [item.key isEqual:key];
        BOOL ksOk = (!keySpace) || [item.keySpace isEqualToString:keySpace];
        if (keyOk && ksOk) {
            [result addObject:item];
        }
    }
    return [result copy];
}

+ (NSArray *)metadataItemsFromArray:(NSArray *)metadataItems
                                           withLocale:(NSLocale *)locale {
    NSMutableArray *result = [[NSMutableArray alloc] init];
    for (AVMetadataItem *item in metadataItems) {
        if (!locale || [item.locale isEqual:locale] ||
            [item.locale.localeIdentifier isEqualToString:locale.localeIdentifier]) {
            [result addObject:item];
        }
    }
    return [result copy];
}

@end

@implementation AVMutableMetadataItem

@dynamic key;
@dynamic keySpace;
@dynamic identifier;
@dynamic locale;
@dynamic extendedLanguageTag;
@dynamic time;
@dynamic duration;
@dynamic dataType;
@dynamic value;
@dynamic extraAttributes;

+ (AVMutableMetadataItem *)metadataItem {
    return [[self alloc] init];
}

- (void)setKey:(id<NSObject, NSCopying>)key {
    _key = avm_copy_obj(key);
    _identifier = nil;
}

- (void)setKeySpace:(AVMetadataKeySpace)keySpace {
    _keySpace = [keySpace copy];
    _identifier = nil;
}

- (void)setIdentifier:(AVMetadataIdentifier)identifier {
    _identifier = [identifier copy];
    if (!identifier) {
        return;
    }
    NSRange slash = [identifier rangeOfString:@"/"];
    if (slash.location != NSNotFound && slash.location > 0 &&
        slash.location + 1 < identifier.length) {
        NSString *prefix = [identifier substringToIndex:slash.location];
        NSString *keyPart = [identifier substringFromIndex:slash.location + 1];
        if ([prefix isEqualToString:@"common"]) {
            _keySpace = AVMetadataKeySpaceCommon;
        } else {
            _keySpace = [prefix copy];
        }
        _key = [keyPart copy];
    }
}

- (void)setLocale:(NSLocale *)locale {
    _locale = [locale copy];
}

- (void)setExtendedLanguageTag:(NSString *)extendedLanguageTag {
    _extendedLanguageTag = [extendedLanguageTag copy];
}

- (void)setTime:(CMTime)time {
    _time = time;
}

- (void)setDuration:(CMTime)duration {
    _duration = duration;
}

- (void)setDataType:(NSString *)dataType {
    _dataType = [dataType copy];
}

- (void)setValue:(id<NSObject, NSCopying>)value {
    _value = avm_copy_obj(value);
}

- (void)setExtraAttributes:(NSDictionary *)extraAttributes {
    _extraAttributes = [extraAttributes copy];
}

@end
