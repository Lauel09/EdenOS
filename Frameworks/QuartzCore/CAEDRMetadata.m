/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAEDRMetadata.h>

enum {
    kCAEDRMetadataKindHLG = 1,
    kCAEDRMetadataKindHDR10Data = 2,
    kCAEDRMetadataKindHDR10Luminance = 3,
};

@implementation CAEDRMetadata

+ (BOOL)isAvailable {
    return YES;
}

+ (CAEDRMetadata *)HLGMetadata {
    static CAEDRMetadata *sharedHLG = nil;
    if (sharedHLG == nil) {
        CAEDRMetadata *m = [[self alloc] init];
        m->_kind = kCAEDRMetadataKindHLG;
        m->_opticalOutputScale = 100.0f;
        sharedHLG = m;
    }
    return sharedHLG;
}

+ (CAEDRMetadata *)HLGMetadataWithAmbientViewingEnvironment:(NSData *)data {
    CAEDRMetadata *m = [[[self alloc] init] autorelease];
    if (m != nil) {
        m->_kind = kCAEDRMetadataKindHLG;
        m->_ambientViewingEnvironment = [data copy];
        m->_opticalOutputScale = 100.0f;
    }
    return m;
}

+ (CAEDRMetadata *)HDR10MetadataWithDisplayInfo:(NSData *)displayData
                                    contentInfo:(NSData *)contentData
                             opticalOutputScale:(float)scale {
    CAEDRMetadata *m = [[[self alloc] init] autorelease];
    if (m != nil) {
        m->_kind = kCAEDRMetadataKindHDR10Data;
        m->_displayInfo = [displayData copy];
        m->_contentInfo = [contentData copy];
        m->_opticalOutputScale = scale;
    }
    return m;
}

+ (CAEDRMetadata *)HDR10MetadataWithMinLuminance:(float)minNits
                                    maxLuminance:(float)maxNits
                              opticalOutputScale:(float)scale {
    CAEDRMetadata *m = [[[self alloc] init] autorelease];
    if (m != nil) {
        m->_kind = kCAEDRMetadataKindHDR10Luminance;
        m->_minLuminance = minNits;
        m->_maxLuminance = maxNits;
        m->_opticalOutputScale = scale;
    }
    return m;
}

- (void)dealloc {
    [_displayInfo release];
    [_contentInfo release];
    [_ambientViewingEnvironment release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    CAEDRMetadata *copy = [[[self class] allocWithZone:zone] init];
    if (copy != nil) {
        copy->_kind = _kind;
        copy->_displayInfo = [_displayInfo copy];
        copy->_contentInfo = [_contentInfo copy];
        copy->_ambientViewingEnvironment = [_ambientViewingEnvironment copy];
        copy->_minLuminance = _minLuminance;
        copy->_maxLuminance = _maxLuminance;
        copy->_opticalOutputScale = _opticalOutputScale;
    }
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[CAEDRMetadata class]]) {
        return NO;
    }
    CAEDRMetadata *other = (CAEDRMetadata *)object;
    if (_kind != other->_kind ||
        _minLuminance != other->_minLuminance ||
        _maxLuminance != other->_maxLuminance ||
        _opticalOutputScale != other->_opticalOutputScale) {
        return NO;
    }
    BOOL dEq = (_displayInfo == other->_displayInfo) ||
               (_displayInfo != nil && [_displayInfo isEqualToData:other->_displayInfo]);
    BOOL cEq = (_contentInfo == other->_contentInfo) ||
               (_contentInfo != nil && [_contentInfo isEqualToData:other->_contentInfo]);
    BOOL aEq = (_ambientViewingEnvironment == other->_ambientViewingEnvironment) ||
               (_ambientViewingEnvironment != nil &&
                [_ambientViewingEnvironment isEqualToData:other->_ambientViewingEnvironment]);
    return dEq && cEq && aEq;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_kind * 31u;
    h ^= [_displayInfo hash];
    h ^= [_contentInfo hash];
    h ^= [_ambientViewingEnvironment hash];
    h ^= (NSUInteger)(_opticalOutputScale * 100.0f);
    return h;
}

@end
