/* SPDX-License-Identifier: MPL-2.0 */
#import "NSTextSupport.h"
#include "NSTextAlignmentSupport.h"
#import <objc/message.h>

NSString *const NSTabColumnTerminatorsAttributeName = @"NSTabColumnTerminatorsAttributeName";
NSString *const NSTextAlternativesSelectedAlternativeStringNotification = @"NSTextAlternativesSelectedAlternativeStringNotification";

static NSString *const kEdenTextTabTypeKey = @"NSTextTabType";
static NSString *const kEdenTextTabLocationKey = @"NSTextTabLocation";
static NSString *const kEdenTextTabAlignmentKey = @"NSTextTabAlignment";
static NSString *const kEdenTextTabOptionsKey = @"NSTextTabOptions";

static NSString *const kEdenGlyphBaseStringKey = @"NSBaseString";
static NSString *const kEdenGlyphNameKey = @"NSGlyphName";
static NSString *const kEdenGlyphIDKey = @"NSGlyphID";
static NSString *const kEdenGlyphIdentifierKey = @"NSCharacterIdentifier";
static NSString *const kEdenGlyphCollectionKey = @"NSCharacterCollection";

static NSString *const kEdenAlternativesPrimaryKey = @"NSTextAlternativesPrimaryString";
static NSString *const kEdenAlternativesStringsKey = @"NSTextAlternativesAlternativeStrings";
static NSString *const kEdenAlternativesIdentifierKey = @"NSTextAlternativesIdentifier";
static NSString *const kEdenAlternativesLowConfidenceKey = @"NSTextAlternativesIsLowConfidence";

static NSString *const kEdenTextListFormatKey = @"NSTextListMarkerFormat";
static NSString *const kEdenTextListOptionsKey = @"NSTextListOptions";
static NSString *const kEdenTextListStartKey = @"NSTextListStartingItemNumber";

static NSString *const kEdenShadowOffsetKey = @"NSOffset";
static NSString *const kEdenShadowBlurKey = @"NSBlurRadius";
static NSString *const kEdenShadowColorKey = @"NSColor";

@interface NSGlyphInfo ()
- (instancetype)_initWithIdentifier:(NSUInteger)identifier
                         collection:(NSCharacterCollection)collection
                          glyphName:(nullable NSString *)glyphName
                         baseString:(nullable NSString *)baseString
                              glyph:(CGGlyph)glyph;
- (instancetype)initWithBaseString:(nullable NSString *)baseString;
@end

@implementation NSTextTab {
    NSTextAlignment _tabAlignment;
    NSTextTabType _tabType;
    CGFloat _tabLocation;
    NSDictionary *_tabOptions;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (NSCharacterSet *)columnTerminatorsForLocale:(NSLocale *)aLocale {
    NSLocale *locale = aLocale ?: [NSLocale currentLocale];
    NSString *separator = [locale objectForKey:NSLocaleDecimalSeparator];
    if ([separator length] == 0)
        separator = [locale objectForKey:NSLocaleGroupingSeparator];
    if ([separator length] == 0)
        separator = @".";
    unichar character = [separator characterAtIndex:0];
    return [NSCharacterSet characterSetWithRange:NSMakeRange(character, 1)];
}

+ (NSDictionary *)EdenDefaultDecimalTabOptions {
    static NSDictionary *options = nil;
    if (options == nil)
        options = [[NSDictionary alloc] initWithObjectsAndKeys:
            [self.class columnTerminatorsForLocale:nil], NSTabColumnTerminatorsAttributeName, nil];
    return options;
}

+ (NSDictionary *)EdenEmptyTabOptions {
    static NSDictionary *options = nil;
    if (options == nil)
        options = [[NSDictionary alloc] init];
    return options;
}

- (instancetype)initWithTextAlignment:(NSTextAlignment)alignment
                             location:(CGFloat)location
                              options:(NSDictionary *)options {
    self = [super init];
    if (self != nil) {
        _tabAlignment = alignment;
        _tabLocation = location;
        _tabOptions = [options copy];
        switch (alignment) {
            case NSTextAlignmentRight:
                _tabType = NSRightTabStopType;
                break;
            case NSTextAlignmentCenter:
                _tabType = NSCenterTabStopType;
                break;
            default:
                _tabType = NSLeftTabStopType;
                break;
        }
    }
    return self;
}

- (instancetype)initWithType:(NSTextTabType)type location:(CGFloat)location {
    NSTextAlignment alignment = NSTextAlignmentLeft;
    NSDictionary *options = nil;
    if (type == NSDecimalTabStopType) {
        alignment = NSTextAlignmentNatural;
        options = [NSTextTab EdenDefaultDecimalTabOptions];
    } else if (type == NSRightTabStopType) {
        alignment = NSTextAlignmentRight;
    } else if (type == NSCenterTabStopType) {
        alignment = NSTextAlignmentCenter;
    }
    return [self initWithTextAlignment:alignment location:location options:options];
}

- (instancetype)init {
    return [self initWithTextAlignment:NSTextAlignmentLeft
                              location:0.0
                               options:[NSTextTab EdenEmptyTabOptions]];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        CGFloat location = (CGFloat)[coder decodeDoubleForKey:@"NSLocation"];
        if ([coder containsValueForKey:@"NSTextAlignment"]) {
            NSInteger rawAlignment = [coder decodeIntegerForKey:@"NSTextAlignment"];
            NSTextAlignment alignment = NSTextAlignmentFromArchivedValue(rawAlignment);
            NSDictionary *options = [coder decodeObjectForKey:@"NSTabOptions"];
            return [self initWithTextAlignment:alignment location:location options:options];
        }
        NSTextTabType type = (NSTextTabType)([coder decodeIntegerForKey:@"NSType"] & 0x0f);
        return [self initWithType:type location:location];
    }
    unsigned char type = 0;
    float location = 0.0f;
    [coder decodeValuesOfObjCTypes:"Cf", &type, &location];
    return [self initWithType:(NSTextTabType)type location:(CGFloat)location];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        NSTextAlignment alignment = self.alignment;
        NSTextTabType type = self.tabStopType;
        if (alignment > (NSTextAlignment)1 || (_tabOptions != nil && type != NSDecimalTabStopType)) {
            NSInteger rawAlignment = NSTextAlignmentToArchivedValue(alignment) & 0x0f;
            if (rawAlignment != 0)
                [coder encodeInteger:rawAlignment forKey:@"NSTextAlignment"];
            if (_tabOptions != nil)
                [coder encodeObject:_tabOptions forKey:@"NSTabOptions"];
        }
        if (type != NSLeftTabStopType)
            [coder encodeInteger:(NSInteger)type forKey:@"NSType"];
        [coder encodeDouble:_tabLocation forKey:@"NSLocation"];
    } else {
        unsigned char type = (unsigned char)self.tabStopType;
        float location = (float)_tabLocation;
        [coder encodeValuesOfObjCTypes:"Cf", &type, &location];
    }
}

- (id)copyWithZone:(NSZone *)zone {
    return self;
}

- (NSTextAlignment)alignment {
    return _tabAlignment;
}

- (NSDictionary *)options {
    return _tabOptions != nil ? _tabOptions : [NSTextTab EdenEmptyTabOptions];
}

- (NSTextTabType)tabStopType {
    NSTextAlignment alignment = self.alignment;
    if (alignment == NSTextAlignmentLeft)
        return NSLeftTabStopType;
    if (alignment == NSTextAlignmentCenter)
        return NSCenterTabStopType;
    if (alignment == NSTextAlignmentRight)
        return NSRightTabStopType;
    if (alignment == NSTextAlignmentNatural) {
        if (_tabOptions != nil &&
            [_tabOptions isEqualToDictionary:[NSTextTab EdenDefaultDecimalTabOptions]])
            return NSDecimalTabStopType;
    }
    return [[NSParagraphStyle class] defaultWritingDirectionForLanguage:nil] == NSWritingDirectionRightToLeft
        ? NSRightTabStopType : NSLeftTabStopType;
}

- (CGFloat)location {
    return _tabLocation;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSTextTab class]])
        return NO;
    NSTextTab *other = (NSTextTab *)object;
    return self.alignment == other.alignment &&
           _tabLocation == other.location &&
           [self.options isEqualToDictionary:other.options];
}

- (NSUInteger)hash {
    NSInteger rawAlignment = NSTextAlignmentToArchivedValue(self.alignment) & 0x0f;
    NSUInteger optionsHash = _tabOptions != nil ? [_tabOptions hash] : 0;
    return (NSUInteger)(long)_tabLocation + (NSUInteger)(rawAlignment << 28) + optionsHash;
}

- (NSString *)description {
    unichar suffix = 'L';
    if ([self tabStopType] == NSRightTabStopType)
        suffix = 'R';
    else if ([self tabStopType] == NSCenterTabStopType)
        suffix = 'C';
    else if ([self tabStopType] == NSDecimalTabStopType)
        suffix = 'D';
    NSString *description = [NSString stringWithFormat:@"%g%c", (double)_tabLocation, suffix];
    NSDictionary *options = [self options];
    if ([options count] != 0)
        description = [description stringByAppendingFormat:@"%@", options];
    return description;
}

@end

@implementation NSGlyphInfo {
    NSUInteger _identifier;
    NSCharacterCollection _collection;
    NSString *_glyphName;
    NSString *_baseString;
    CGGlyph _glyph;
}

+ (nullable NSGlyphInfo *)glyphInfoWithGlyph: (NSGlyph)glyph
                                     forFont:(id)font
                                  baseString:(nullable NSString *)baseString {
    if (font == nil)
        return nil;
    SEL countSel = NSSelectorFromString(@"numberOfGlyphs");
    if ([font respondsToSelector:countSel]) {
        NSUInteger numberOfGlyphs = ((NSUInteger (*)(id, SEL))objc_msgSend)(font, countSel);
        if (numberOfGlyphs <= glyph)
            return nil;
    }
    return [[self alloc] _initWithIdentifier:0
                                  collection:NSIdentityMappingCharacterCollection
                                   glyphName:nil
                                  baseString:baseString
                                       glyph:glyph];
}

+ (nullable NSGlyphInfo *)glyphInfoWithCGGlyph:(CGGlyph)glyph
                                       forFont:(id)font
                                    baseString:(nullable NSString *)baseString {
    return [self glyphInfoWithGlyph:glyph forFont:font baseString:baseString];
}

+ (nullable NSGlyphInfo *)glyphInfoWithGlyphName:(nullable NSString *)glyphName
                                         forFont:(id)font
                                      baseString:(nullable NSString *)baseString {
    if (glyphName == nil || font == nil)
        return nil;
    SEL glyphSel = NSSelectorFromString(@"glyphWithName:");
    if (![font respondsToSelector:glyphSel])
        return nil;
    NSGlyph glyph = ((NSGlyph (*)(id, SEL, id))objc_msgSend)(font, glyphSel, glyphName);
    if (glyph == 0)
        return nil;
    return [[self alloc] _initWithIdentifier:0
                                  collection:NSIdentityMappingCharacterCollection
                                   glyphName:glyphName
                                  baseString:baseString
                                       glyph:glyph];
}

+ (nullable NSGlyphInfo *)glyphInfoWithCharacterIdentifier:(NSUInteger)identifier
                                                 collection:(NSCharacterCollection)collection
                                                 baseString:(nullable NSString *)baseString {
    if (identifier == 0 || (collection >= 6 && collection != 0xFF))
        return nil;
    return [[self alloc] _initWithIdentifier:identifier
                                  collection:collection
                                   glyphName:nil
                                  baseString:baseString
                                       glyph:0];
}

- (instancetype)_initWithIdentifier:(NSUInteger)identifier
                         collection:(NSCharacterCollection)collection
                          glyphName:(nullable NSString *)glyphName
                         baseString:(nullable NSString *)baseString
                              glyph:(CGGlyph)glyph {
    self = [super init];
    if (self != nil) {
        _identifier = identifier;
        _collection = collection;
        _glyphName = [glyphName copy];
        _baseString = [baseString copy];
        _glyph = glyph;
    }
    return self;
}

- (instancetype)initWithBaseString:(nullable NSString *)baseString {
    return [self _initWithIdentifier:0
                          collection:NSIdentityMappingCharacterCollection
                           glyphName:nil
                          baseString:baseString
                               glyph:0];
}

- (NSGlyph)_glyphForFont:(id)font baseString:(NSString *)baseString {
    (void)font;
    (void)baseString;
    return _glyph;
}

- (NSString *)baseString {
    return _baseString;
}

- (NSString *)glyphName {
    return _glyphName;
}

- (NSUInteger)characterIdentifier {
    return _identifier;
}

- (NSCharacterCollection)characterCollection {
    return _collection;
}

- (CGGlyph)glyphID {
    return _glyph;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        if (_baseString != nil)
            [coder encodeObject:_baseString forKey:kEdenGlyphBaseStringKey];
        if (_glyphName != nil)
            [coder encodeObject:_glyphName forKey:kEdenGlyphNameKey];
        if (_glyph != 0)
            [coder encodeInteger:(NSInteger)_glyph forKey:kEdenGlyphIDKey];
        if (_identifier != 0)
            [coder encodeInteger:(NSInteger)_identifier forKey:kEdenGlyphIdentifierKey];
        if (_collection != 0)
            [coder encodeInteger:(NSInteger)_collection forKey:kEdenGlyphCollectionKey];
    } else {
        [coder encodeObject:_baseString];
        [coder encodeObject:_glyphName];
        [coder encodeValueOfObjCType:@encode(CGGlyph) at:&_glyph];
        [coder encodeValueOfObjCType:@encode(NSUInteger) at:&_identifier];
        [coder encodeValueOfObjCType:@encode(NSCharacterCollection) at:&_collection];
    }
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    NSString *baseString = nil;
    NSString *glyphName = nil;
    CGGlyph glyph = 0;
    NSUInteger identifier = 0;
    NSCharacterCollection collection = NSIdentityMappingCharacterCollection;
    if ([coder allowsKeyedCoding]) {
        baseString = [coder decodeObjectForKey:kEdenGlyphBaseStringKey];
        glyphName = [coder decodeObjectForKey:kEdenGlyphNameKey];
        glyph = (CGGlyph)[coder decodeIntegerForKey:kEdenGlyphIDKey];
        identifier = (NSUInteger)[coder decodeIntegerForKey:kEdenGlyphIdentifierKey];
        collection = (NSCharacterCollection)[coder decodeIntegerForKey:kEdenGlyphCollectionKey];
    } else {
        baseString = [coder decodeObject];
        glyphName = [coder decodeObject];
        [coder decodeValueOfObjCType:@encode(CGGlyph) at:&glyph];
        [coder decodeValueOfObjCType:@encode(NSUInteger) at:&identifier];
        [coder decodeValueOfObjCType:@encode(NSCharacterCollection) at:&collection];
    }
    return [self _initWithIdentifier:identifier
                         collection:collection
                          glyphName:glyphName
                         baseString:baseString
                              glyph:glyph];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (id)copyWithZone:(NSZone *)zone {
    return self;
}

@end

@implementation NSTextAlternatives {
    NSString *_primaryString;
    NSArray<NSString *> *_alternativeStrings;
    NSString *_identifier;
    BOOL _isLowConfidence;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings
                           identifier:(nullable NSString *)identifier
                      isLowConfidence:(BOOL)isLowConfidence {
    if (primaryString == nil)
        [NSException raise:NSInvalidArgumentException format:@"primaryString cannot be nil"];
    if (alternativeStrings == nil || [alternativeStrings count] == 0)
        [NSException raise:NSInvalidArgumentException format:@"alternativeStrings cannot be empty"];
    self = [super init];
    if (self != nil) {
        _primaryString = [primaryString copy];
        _alternativeStrings = [alternativeStrings copy];
        _identifier = [identifier copy];
        _isLowConfidence = isLowConfidence;
    }
    return self;
}

- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings
                      isLowConfidence:(BOOL)isLowConfidence {
    return [self initWithPrimaryString:primaryString
                    alternativeStrings:alternativeStrings
                            identifier:nil
                       isLowConfidence:isLowConfidence];
}

- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings {
    return [self initWithPrimaryString:primaryString
                    alternativeStrings:alternativeStrings
                            identifier:nil
                       isLowConfidence:YES];
}

- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings
                           identifier:(nullable NSString *)identifier {
    return [self initWithPrimaryString:primaryString
                    alternativeStrings:alternativeStrings
                            identifier:identifier
                       isLowConfidence:YES];
}

- (instancetype)initWithOriginalText:(NSString *)originalText
                        alternatives:(NSArray<NSString *> *)alternatives {
    return [self initWithPrimaryString:originalText alternativeStrings:alternatives];
}

- (instancetype)initWithOriginalText:(NSString *)originalText
                        alternatives:(NSArray<NSString *> *)alternatives
                          identifier:(nullable NSString *)identifier {
    return [self initWithPrimaryString:originalText
                    alternativeStrings:alternatives
                            identifier:identifier];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    BOOL lowConfidence = YES;
    NSString *identifier = nil;
    NSString *primary = nil;
    NSArray *alternatives = nil;
    if ([coder allowsKeyedCoding]) {
        primary = [coder decodeObjectForKey:kEdenAlternativesPrimaryKey];
        NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSString class], nil];
        alternatives = [coder decodeObjectOfClasses:classes forKey:kEdenAlternativesStringsKey];
        identifier = [coder decodeObjectForKey:kEdenAlternativesIdentifierKey];
        if ([coder containsValueForKey:kEdenAlternativesLowConfidenceKey])
            lowConfidence = [coder decodeBoolForKey:kEdenAlternativesLowConfidenceKey];
    } else {
        primary = [coder decodeObject];
        alternatives = [coder decodeObject];
        identifier = [coder decodeObject];
    }
    if (primary == nil || alternatives == nil || [alternatives count] == 0)
        return nil;
    return [self initWithPrimaryString:primary
                    alternativeStrings:alternatives
                            identifier:identifier
                       isLowConfidence:lowConfidence];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeObject:_primaryString forKey:kEdenAlternativesPrimaryKey];
        [coder encodeObject:_alternativeStrings forKey:kEdenAlternativesStringsKey];
        [coder encodeObject:_identifier forKey:kEdenAlternativesIdentifierKey];
        [coder encodeBool:_isLowConfidence forKey:kEdenAlternativesLowConfidenceKey];
    } else {
        [coder encodeObject:_primaryString];
        [coder encodeObject:_alternativeStrings];
        [coder encodeObject:_identifier];
    }
}

- (NSString *)primaryString {
    return _primaryString;
}

- (NSArray<NSString *> *)alternativeStrings {
    return _alternativeStrings;
}

- (nullable NSString *)identifier {
    return _identifier;
}

- (BOOL)isLowConfidence {
    return _isLowConfidence;
}

- (void)setIsLowConfidence:(BOOL)isLowConfidence {
    _isLowConfidence = isLowConfidence;
}

- (NSString *)originalText {
    return _primaryString;
}

- (NSArray<NSString *> *)alternatives {
    return _alternativeStrings;
}

- (NSUInteger)numberOfAlternatives {
    return [_alternativeStrings count];
}

- (nullable NSString *)alternativeAtIndex:(NSUInteger)index {
    return [_alternativeStrings objectAtIndex:index];
}

- (void)noteSelectedAlternativeString:(NSString *)alternativeString {
    if (alternativeString == nil)
        return;
    NSDictionary *info = [NSDictionary dictionaryWithObject:alternativeString
                                                      forKey:NSTextAlternativesSelectedAlternativeStringNotification];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTextAlternativesSelectedAlternativeStringNotification
                                                        object:self
                                                      userInfo:info];
}

- (id)copyWithZone:(NSZone *)zone {
    return self;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@ %p primary=%@ alternatives=%@>",
            NSStringFromClass([self class]), self, _primaryString, _alternativeStrings];
}

@end

@implementation NSStringDrawingContext {
    CGFloat _minimumScaleFactor;
    CGFloat _actualScaleFactor;
    NSUInteger _maximumNumberOfLines;
    NSUInteger _numberOfLineFragments;
    BOOL _wantsNumberOfLineFragments;
    BOOL _wrapsForTruncationMode;
    BOOL _wantsBaselineOffset;
    BOOL _wantsScaledBaselineOffset;
    BOOL _wantsScaledLineHeight;
    BOOL _wantsMultilineDeviceMetrics;
    BOOL _drawsDebugBaselines;
    BOOL _cachesLayout;
    BOOL _usesSimpleTextEffects;
    CGFloat _baselineOffset;
    CGFloat _scaledBaselineOffset;
    CGFloat _scaledLineHeight;
    CGFloat _firstBaselineOffset;
    CGRect _totalBounds;
    CGRect _multilineDeviceMetricsRect;
    BOOL _hasTruncatedRanges;
    NSWritingDirection _fallbackBaseWritingDirection;
    NSInteger _applicationFrameworkContext;
    id _layout;
    id _cuiCatalog;
    id _cuiStyleEffects;
    id _activeRenderers;
    id _linkTextAttributesProvider;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _minimumScaleFactor = 0.0;
        _fallbackBaseWritingDirection = NSWritingDirectionNatural;
        _totalBounds = CGRectZero;
        _multilineDeviceMetricsRect = CGRectZero;
    }
    return self;
}

- (CGFloat)minimumScaleFactor { return _minimumScaleFactor; }
- (void)setMinimumScaleFactor:(CGFloat)value { _minimumScaleFactor = value; }
- (CGFloat)actualScaleFactor { return _actualScaleFactor; }
- (void)setActualScaleFactor:(CGFloat)value { _actualScaleFactor = value; }
- (NSUInteger)maximumNumberOfLines { return _maximumNumberOfLines; }
- (void)setMaximumNumberOfLines:(NSUInteger)value { _maximumNumberOfLines = value; }
- (NSUInteger)numberOfLineFragments { return _numberOfLineFragments; }
- (void)setNumberOfLineFragments:(NSUInteger)value { _numberOfLineFragments = value; }
- (BOOL)wantsNumberOfLineFragments { return _wantsNumberOfLineFragments; }
- (void)setWantsNumberOfLineFragments:(BOOL)value { _wantsNumberOfLineFragments = value; }
- (BOOL)wrapsForTruncationMode { return _wrapsForTruncationMode; }
- (void)setWrapsForTruncationMode:(BOOL)value { _wrapsForTruncationMode = value; }
- (BOOL)wantsBaselineOffset { return _wantsBaselineOffset; }
- (void)setWantsBaselineOffset:(BOOL)value { _wantsBaselineOffset = value; }
- (BOOL)wantsScaledBaselineOffset { return _wantsScaledBaselineOffset; }
- (void)setWantsScaledBaselineOffset:(BOOL)value { _wantsScaledBaselineOffset = value; }
- (BOOL)wantsScaledLineHeight { return _wantsScaledLineHeight; }
- (void)setWantsScaledLineHeight:(BOOL)value { _wantsScaledLineHeight = value; }
- (BOOL)wantsMultilineDeviceMetrics { return _wantsMultilineDeviceMetrics; }
- (void)setWantsMultilineDeviceMetrics:(BOOL)value { _wantsMultilineDeviceMetrics = value; }
- (BOOL)drawsDebugBaselines { return _drawsDebugBaselines; }
- (void)setDrawsDebugBaselines:(BOOL)value { _drawsDebugBaselines = value; }
- (BOOL)cachesLayout { return _cachesLayout; }
- (void)setCachesLayout:(BOOL)value { _cachesLayout = value; }
- (BOOL)usesSimpleTextEffects { return _usesSimpleTextEffects; }
- (void)setUsesSimpleTextEffects:(BOOL)value { _usesSimpleTextEffects = value; }
- (CGRect)totalBounds { return _totalBounds; }
- (void)setTotalBounds:(CGRect)value { _totalBounds = value; }
- (CGFloat)baselineOffset { return _baselineOffset; }
- (void)setBaselineOffset:(CGFloat)value { _baselineOffset = value; }
- (CGFloat)scaledBaselineOffset { return _scaledBaselineOffset; }
- (void)setScaledBaselineOffset:(CGFloat)value { _scaledBaselineOffset = value; }
- (CGFloat)scaledLineHeight { return _scaledLineHeight; }
- (void)setScaledLineHeight:(CGFloat)value { _scaledLineHeight = value; }
- (CGFloat)firstBaselineOffset { return _firstBaselineOffset; }
- (void)setFirstBaselineOffset:(CGFloat)value { _firstBaselineOffset = value; }
- (CGRect)multilineDeviceMetricsRect { return _multilineDeviceMetricsRect; }
- (void)setMultilineDeviceMetricsRect:(CGRect)value { _multilineDeviceMetricsRect = value; }
- (BOOL)hasTruncatedRanges { return _hasTruncatedRanges; }
- (void)setHasTruncatedRanges:(BOOL)value { _hasTruncatedRanges = value; }
- (NSWritingDirection)fallbackBaseWritingDirection { return _fallbackBaseWritingDirection; }
- (void)setFallbackBaseWritingDirection:(NSWritingDirection)value { _fallbackBaseWritingDirection = value; }
- (NSInteger)applicationFrameworkContext { return _applicationFrameworkContext; }
- (void)setApplicationFrameworkContext:(NSInteger)value { _applicationFrameworkContext = value; }
- (void)setLayout:(id)value { _layout = value; }
- (id)cuiCatalog { return _cuiCatalog; }
- (void)setCuiCatalog:(id)value { _cuiCatalog = value; }
- (id)cuiStyleEffects { return _cuiStyleEffects; }
- (void)setCuiStyleEffects:(id)value { _cuiStyleEffects = value; }
- (id)activeRenderers { return _activeRenderers; }
- (void)setActiveRenderers:(id)value { _activeRenderers = value; }
- (id)linkTextAttributesProvider { return _linkTextAttributesProvider; }
- (void)setLinkTextAttributesProvider:(id)value { _linkTextAttributesProvider = [value copy]; }

- (id)copyWithZone:(NSZone *)zone {
    NSStringDrawingContext *copy = [[NSStringDrawingContext allocWithZone:zone] init];
    copy.minimumScaleFactor = _minimumScaleFactor;
    copy.wantsNumberOfLineFragments = _wantsNumberOfLineFragments;
    copy.wrapsForTruncationMode = _wrapsForTruncationMode;
    copy.maximumNumberOfLines = _maximumNumberOfLines;
    copy.wantsBaselineOffset = _wantsBaselineOffset;
    copy.wantsScaledBaselineOffset = _wantsScaledBaselineOffset;
    copy.wantsScaledLineHeight = _wantsScaledLineHeight;
    copy.wantsMultilineDeviceMetrics = _wantsMultilineDeviceMetrics;
    copy.drawsDebugBaselines = _drawsDebugBaselines;
    copy.cachesLayout = _cachesLayout;
    copy.usesSimpleTextEffects = _usesSimpleTextEffects;
    copy.applicationFrameworkContext = _applicationFrameworkContext;
    copy.linkTextAttributesProvider = _linkTextAttributesProvider;
    copy.multilineDeviceMetricsRect = _multilineDeviceMetricsRect;
    copy.layout = _layout;
    copy.cuiCatalog = _cuiCatalog;
    copy.cuiStyleEffects = _cuiStyleEffects;
    return copy;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@ %p bounds=%@>",
            NSStringFromClass([self class]), self, NSStringFromRect(_totalBounds)];
}

@end

static NSString *EdenTextListDecimal(NSInteger number) {
    return [NSString stringWithFormat:@"%ld", (long)number];
}

static NSString *EdenTextListRoman(NSInteger number, BOOL uppercase) {
    if (number <= 0)
        return EdenTextListDecimal(number);
    static const int values[] = { 1000, 900, 500, 400, 100, 90,
                                  50,   40,  10,  9,   5,   4,
                                  1 };
    static const char *symbols[] = { "m", "cm", "d", "cd", "c", "xc",
                                     "l", "xl", "x", "ix", "v", "iv",
                                     "i" };
    NSMutableString *result = [NSMutableString string];
    NSUInteger i;
    for (i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        while (number >= values[i]) {
            NSString *part = [NSString stringWithUTF8String:symbols[i]];
            [result appendString:(uppercase ? [part uppercaseString] : part)];
            number -= values[i];
        }
    }
    return result;
}

static NSString *EdenTextListAlpha(NSInteger number, BOOL uppercase) {
    if (number <= 0)
        return EdenTextListDecimal(number);
    unichar base = uppercase ? 'A' : 'a';
    unichar character = (unichar)(base + ((number - 1) % 26));
    return [NSString stringWithCharacters:&character length:1];
}

static NSString *EdenTextListOctal(NSInteger number) {
    if (number == 0)
        return @"0";
    BOOL negative = number < 0;
    unsigned long long value = negative ? (unsigned long long)(-number)
                                        : (unsigned long long)number;
    char buffer[32];
    char *end = buffer + sizeof(buffer) - 1;
    *end = '\0';
    while (value > 0) {
        *--end = (char)('0' + (value % 8));
        value /= 8;
    }
    if (negative)
        *--end = '-';
    return [NSString stringWithUTF8String:end];
}

static NSRange EdenTextListSpecifierRange(NSString *format) {
    NSRange open = [format rangeOfString:@"{"];
    if (open.location == NSNotFound)
        return NSMakeRange(NSNotFound, 0);
    NSUInteger start = open.location + 1;
    NSUInteger i = start;
    while (i < [format length]) {
        unichar c = [format characterAtIndex:i];
        if (c == '\\') {
            i += 2;
            continue;
        }
        if (c == '}') {
            if (i > start)
                return NSMakeRange(start, i - start);
            break;
        }
        i++;
    }
    return NSMakeRange(NSNotFound, 0);
}

static BOOL EdenTextListSpecifierIsOrdered(NSString *specifier) {
    return [specifier isEqualToString:@"decimal"] ||
           [specifier isEqualToString:@"decimal-leading-zero"] ||
           [specifier isEqualToString:@"lower-alpha"] ||
           [specifier isEqualToString:@"upper-alpha"] ||
           [specifier isEqualToString:@"lower-latin"] ||
           [specifier isEqualToString:@"upper-latin"] ||
           [specifier isEqualToString:@"lower-roman"] ||
           [specifier isEqualToString:@"upper-roman"] ||
           [specifier isEqualToString:@"lower-hex"] ||
           [specifier isEqualToString:@"upper-hex"] ||
           [specifier isEqualToString:@"octal"];
}

static NSString *EdenTextListToken(NSString *specifier, NSInteger number) {
    if ([specifier isEqualToString:@"lower-roman"])
        return EdenTextListRoman(number, NO);
    if ([specifier isEqualToString:@"upper-roman"])
        return EdenTextListRoman(number, YES);
    if ([specifier isEqualToString:@"lower-alpha"] ||
        [specifier isEqualToString:@"lower-latin"])
        return EdenTextListAlpha(number, NO);
    if ([specifier isEqualToString:@"upper-alpha"] ||
        [specifier isEqualToString:@"upper-latin"])
        return EdenTextListAlpha(number, YES);
    if ([specifier isEqualToString:@"decimal-leading-zero"])
        return [NSString stringWithFormat:@"%02ld", (long)number];
    if ([specifier isEqualToString:@"octal"])
        return EdenTextListOctal(number);
    if ([specifier isEqualToString:@"disc"])
        return @"\u2022";
    if ([specifier isEqualToString:@"hyphen"])
        return @"\u2043";
    if ([specifier isEqualToString:@"box"])
        return @"\u25ab";
    if ([specifier isEqualToString:@"check"])
        return @"\u2713";
    if ([specifier isEqualToString:@"circle"])
        return @"\u25e6";
    if ([specifier isEqualToString:@"diamond"])
        return @"\u25c6";
    if ([specifier isEqualToString:@"square"])
        return @"\u25aa";
    return EdenTextListDecimal(number);
}

@implementation NSTextList {
    NSString *_markerFormat;
    NSTextListOptions _listOptions;
    NSInteger _startingItemNumber;
    id _markerTextAttachment;
}

+ (BOOL)includesTextListMarkers {
    return NO;
}

- (instancetype)initWithMarkerFormat:(NSString *)format
                             options:(NSTextListOptions)options
                  startingItemNumber:(NSInteger)startingItemNumber {
    if (format == nil)
        return nil;
    self = [super init];
    if (self != nil) {
        _markerFormat = [format copy];
        _listOptions = options & 0x0FFFFFFF;
        _startingItemNumber = startingItemNumber < 1 ? 0 : startingItemNumber - 1;
    }
    return self;
}

- (instancetype)initWithMarkerFormat:(NSString *)format
                             options:(NSTextListOptions)options {
    return [self initWithMarkerFormat:format options:options startingItemNumber:1];
}

- (instancetype)init {
    return [self initWithMarkerFormat:@"" options:0 startingItemNumber:0];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSString *format = nil;
    NSTextListOptions options = 0;
    NSInteger start = 1;
    id attachment = nil;
    if ([coder allowsKeyedCoding]) {
        format = [coder decodeObjectForKey:@"NSMarkerFormat"];
        if ([coder containsValueForKey:@"NSOptions"])
            options = (NSTextListOptions)[coder decodeIntegerForKey:@"NSOptions"];
        if ([coder containsValueForKey:@"NSStart"])
            start = [coder decodeIntegerForKey:@"NSStart"];
        attachment = [coder decodeObjectForKey:@"NSMarkerTextAttachment"];
    } else {
        format = [coder decodeObject];
        NSInteger decodedOptions = 0;
        NSInteger decodedStart = 1;
        [coder decodeValueOfObjCType:@encode(NSInteger) at:&decodedOptions];
        [coder decodeValueOfObjCType:@encode(NSInteger) at:&decodedStart];
        options = (NSTextListOptions)decodedOptions;
        start = decodedStart;
    }
    NSTextList *list = [self initWithMarkerFormat:format options:options startingItemNumber:start];
    list.markerTextAttachment = attachment;
    return list;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeObject:_markerTextAttachment forKey:@"NSMarkerTextAttachment"];
        [coder encodeObject:_markerFormat forKey:@"NSMarkerFormat"];
        if (_listOptions != 0)
            [coder encodeInteger:(NSInteger)_listOptions forKey:@"NSOptions"];
        if (self.startingItemNumber != 1)
            [coder encodeInteger:self.startingItemNumber forKey:@"NSStart"];
    } else {
        [coder encodeObject:_markerFormat];
        NSInteger encodedOptions = (NSInteger)_listOptions;
        NSInteger encodedStart = self.startingItemNumber;
        [coder encodeValueOfObjCType:@encode(NSInteger) at:&encodedOptions];
        [coder encodeValueOfObjCType:@encode(NSInteger) at:&encodedStart];
    }
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (id)copyWithZone:(NSZone *)zone {
    NSTextList *copy = [[NSTextList allocWithZone:zone] initWithMarkerFormat:_markerFormat
                                                                     options:_listOptions
                                                          startingItemNumber:self.startingItemNumber];
    copy.markerTextAttachment = _markerTextAttachment;
    return copy;
}

- (NSString *)markerFormat {
    return _markerFormat;
}

- (NSTextListOptions)options {
    return _listOptions;
}

- (NSTextListOptions)listOptions {
    return _listOptions;
}

- (NSInteger)startingItemNumber {
    return _startingItemNumber + 1;
}

- (void)setStartingItemNumber:(NSInteger)startingItemNumber {
    _startingItemNumber = startingItemNumber - 1;
}

- (id)markerTextAttachment {
    return _markerTextAttachment;
}

- (void)setMarkerTextAttachment:(id)markerTextAttachment {
    _markerTextAttachment = markerTextAttachment;
}

- (BOOL)isOrdered {
    NSRange specRange = EdenTextListSpecifierRange(_markerFormat ?: @"");
    if (specRange.location == NSNotFound)
        return NO;
    return EdenTextListSpecifierIsOrdered([_markerFormat substringWithRange:specRange]);
}

- (NSString *)markerForItemNumber:(NSInteger)itemNumber {
    NSString *format = _markerFormat ?: @"";
    NSRange specRange = EdenTextListSpecifierRange(format);
    if (specRange.location == NSNotFound)
        return format;
    NSString *token = EdenTextListToken([format substringWithRange:specRange], itemNumber);
    NSMutableString *result = [NSMutableString string];
    NSUInteger openLocation = specRange.location - 1;
    NSUInteger closeLocation = NSMaxRange(specRange);
    if (openLocation > 0)
        [result appendString:[format substringToIndex:openLocation]];
    [result appendString:token];
    if (closeLocation < [format length])
        [result appendString:[format substringFromIndex:closeLocation + 1]];
    return result;
}

- (NSString *)description {
    NSString *optionsPart = _listOptions != 0
        ? [NSString stringWithFormat:@" options 0x%lx", (unsigned long)_listOptions] : @"";
    NSString *startPart = self.startingItemNumber != 1
        ? [NSString stringWithFormat:@" start at %ld", (long)self.startingItemNumber] : @"";
    return [NSString stringWithFormat:@"NSTextList %p format <%@>%@%@",
            self, _markerFormat, optionsPart, startPart];
}

@end

@implementation NSShadow {
    NSSize _shadowOffset;
    CGFloat _shadowBlurRadius;
    BOOL _hasColor;
    id _shadowColor;
}

static id EdenDefaultShadowColorValue = nil;

+ (instancetype)shadow {
    return [[self alloc] init];
}

+ (nullable NSColor *)defaultShadowColor {
    if (EdenDefaultShadowColorValue == nil) {
        Class colorClass = NSClassFromString(@"NSColor");
        SEL selector = NSSelectorFromString(@"colorWithCalibratedRed:green:blue:alpha:");
        if (colorClass != Nil && [colorClass respondsToSelector:selector]) {
            EdenDefaultShadowColorValue = ((id (*)(id, SEL, CGFloat, CGFloat, CGFloat, CGFloat))objc_msgSend)(
                colorClass, selector, 0.0, 0.0, 0.0, 1.0);
        }
    }
    return EdenDefaultShadowColorValue;
}

- (instancetype)init {
    return [super init];
}

- (instancetype)initWithShadow:(nullable NSShadow *)shadow {
    self = [self init];
    if (self != nil && shadow != nil) {
        _shadowOffset = shadow.shadowOffset;
        _shadowBlurRadius = shadow.shadowBlurRadius;
        _hasColor = ((NSShadow *)shadow)->_hasColor;
        if (_hasColor)
            _shadowColor = [(id)((NSShadow *)shadow)->_shadowColor copy];
    }
    return self;
}

- (NSSize)shadowOffset { return _shadowOffset; }
- (void)setShadowOffset:(NSSize)offset { _shadowOffset = offset; }
- (CGFloat)shadowBlurRadius { return _shadowBlurRadius; }
- (void)setShadowBlurRadius:(CGFloat)radius { _shadowBlurRadius = radius; }

- (NSColor *)shadowColor {
    @synchronized(self) {
        if (_hasColor)
            return _shadowColor;
        return [NSShadow defaultShadowColor];
    }
}

- (void)setShadowColor:(NSColor *)color {
    @synchronized(self) {
        _hasColor = YES;
        if (_shadowColor != color)
            _shadowColor = [(id)color copy];
    }
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSShadow class]])
        return NO;
    NSShadow *other = (NSShadow *)object;
    if (_shadowOffset.width != other.shadowOffset.width ||
        _shadowOffset.height != other.shadowOffset.height ||
        _shadowBlurRadius != other.shadowBlurRadius)
        return NO;
    if (_shadowColor == other->_shadowColor)
        return YES;
    if (_shadowColor == nil || other->_shadowColor == nil)
        return NO;
    return [(id)_shadowColor isEqual:other->_shadowColor];
}

- (NSUInteger)hash {
    return (NSUInteger)(_shadowBlurRadius * 10.0) +
           (NSUInteger)(_shadowOffset.width * 10.0) * 0x10000UL +
           (NSUInteger)(_shadowOffset.height * 10.0);
}

- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone] initWithShadow:self];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self == nil)
        return nil;
    if ([coder allowsKeyedCoding]) {
        if ([coder containsValueForKey:kEdenShadowOffsetKey]) {
            _shadowOffset.width = [coder decodeDoubleForKey:kEdenShadowOffsetKey];
        }
        if ([coder containsValueForKey:@"NSShadowOffset"]) {
            _shadowOffset = [coder decodeSizeForKey:@"NSShadowOffset"];
        } else if ([coder containsValueForKey:kEdenShadowOffsetKey]) {
            _shadowOffset.width = [coder decodeDoubleForKey:kEdenShadowOffsetKey];
        }
        if ([coder containsValueForKey:@"NSShadowOffsetX"])
            _shadowOffset.width = [coder decodeDoubleForKey:@"NSShadowOffsetX"];
        if ([coder containsValueForKey:@"NSShadowOffsetY"])
            _shadowOffset.height = [coder decodeDoubleForKey:@"NSShadowOffsetY"];
        if ([coder containsValueForKey:kEdenShadowBlurKey])
            _shadowBlurRadius = [coder decodeDoubleForKey:kEdenShadowBlurKey];
        if ([coder containsValueForKey:kEdenShadowColorKey]) {
            id color = [coder decodeObjectForKey:kEdenShadowColorKey];
            if (color != nil) {
                _shadowColor = [color copy];
                _hasColor = YES;
            }
        }
    } else {
        NSSize offset = NSMakeSize(0.0, 0.0);
        float blur = 0.0f;
        id color = nil;
        [coder decodeValueOfObjCType:@encode(NSSize) at:&offset];
        [coder decodeValueOfObjCType:@encode(float) at:&blur];
        color = [coder decodeObject];
        _shadowOffset = offset;
        _shadowBlurRadius = blur;
        if (color != nil) {
            _shadowColor = [color copy];
            _hasColor = YES;
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        if (_shadowOffset.width != 0.0)
            [coder encodeDouble:_shadowOffset.width forKey:@"NSShadowOffsetX"];
        if (_shadowOffset.height != 0.0)
            [coder encodeDouble:_shadowOffset.height forKey:@"NSShadowOffsetY"];
        if (_shadowBlurRadius != 0.0)
            [coder encodeDouble:_shadowBlurRadius forKey:kEdenShadowBlurKey];
        if (_hasColor)
            [coder encodeObject:_shadowColor forKey:kEdenShadowColorKey];
    } else {
        NSSize offset = _shadowOffset;
        float blur = (float)_shadowBlurRadius;
        [coder encodeValueOfObjCType:@encode(NSSize) at:&offset];
        [coder encodeValueOfObjCType:@encode(float) at:&blur];
        if (_hasColor)
            [coder encodeObject:_shadowColor];
    }
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)applyToGraphicsContext:(id)graphicsContext {
    if (graphicsContext == nil)
        return;
    CGContextRef cgContext = NULL;
    SEL contextSel = NSSelectorFromString(@"CGContext");
    if ([graphicsContext respondsToSelector:contextSel]) {
        cgContext = ((CGContextRef (*)(id, SEL))objc_msgSend)(graphicsContext, contextSel);
    } else {
        SEL portSel = NSSelectorFromString(@"graphicsPort");
        if ([graphicsContext respondsToSelector:portSel])
            cgContext = ((CGContextRef (*)(id, SEL))objc_msgSend)(graphicsContext, portSel);
    }
    if (cgContext == NULL)
        return;
    if (_hasColor && _shadowColor != nil) {
        CGColorRef colorRef = NULL;
        SEL cgColorSel = NSSelectorFromString(@"CGColor");
        SEL cgColorRefSel = NSSelectorFromString(@"CGColorRef");
        if ([_shadowColor respondsToSelector:cgColorSel])
            colorRef = ((CGColorRef (*)(id, SEL))objc_msgSend)(_shadowColor, cgColorSel);
        else if ([_shadowColor respondsToSelector:cgColorRefSel])
            colorRef = ((CGColorRef (*)(id, SEL))objc_msgSend)(_shadowColor, cgColorRefSel);
        if (colorRef != NULL) {
            CGContextSetShadowWithColor(cgContext, _shadowOffset, _shadowBlurRadius, colorRef);
            return;
        }
    }
    CGContextSetShadow(cgContext, _shadowOffset, _shadowBlurRadius);
}

- (void)set {
    Class contextClass = NSClassFromString(@"NSGraphicsContext");
    if (contextClass == Nil)
        return;
    SEL currentSel = NSSelectorFromString(@"currentContext");
    if (![contextClass respondsToSelector:currentSel])
        return;
    id current = ((id (*)(id, SEL))objc_msgSend)(contextClass, currentSel);
    if (current != nil)
        [self applyToGraphicsContext:current];
}

- (NSString *)description {
    NSMutableString *result = [NSMutableString stringWithFormat:@"<NSShadow offset=%@",
                               NSStringFromSize(_shadowOffset)];
    if (_shadowBlurRadius != 0.0)
        [result appendFormat:@" blur=%g", _shadowBlurRadius];
    if (_hasColor)
        [result appendFormat:@" color=%@", _shadowColor];
    [result appendString:@">"];
    return result;
}

@end

/* ========================================================================= */
/* NSTextAttachment / NSTextAttachmentViewProvider / NSTextBlock / NSTextTable */
/* ========================================================================= */

#import <Foundation/NSFileWrapper.h>
#import <Foundation/NSPathUtilities.h>

static id _UIFUTTypeWithIdentifier(NSString *identifier) {
    if (!identifier) return nil;
    Class cls = NSClassFromString(@"UTType");
    if (cls && [cls respondsToSelector:sel_registerName("typeWithIdentifier:")])
        return ((id (*)(id, SEL, id))objc_msgSend)((id)cls, sel_registerName("typeWithIdentifier:"), identifier);
    return identifier;
}

static id _UIFUTTypeWithFilenameExtension(NSString *ext) {
    if (!ext || [ext length] == 0) return nil;
    Class cls = NSClassFromString(@"UTType");
    if (cls && [cls respondsToSelector:sel_registerName("typeWithFilenameExtension:")])
        return ((id (*)(id, SEL, id))objc_msgSend)((id)cls, sel_registerName("typeWithFilenameExtension:"), ext);
    return ext;
}

static NSString *_UIFUTTypeIdentifier(id type) {
    if (!type) return nil;
    if ([type isKindOfClass:[NSString class]]) return type;
    if ([type respondsToSelector:sel_registerName("identifier")])
        return ((id (*)(id, SEL))objc_msgSend)(type, sel_registerName("identifier"));
    return nil;
}

static NSString *_UIFUTTypeExtension(id type) {
    if (!type) return nil;
    if ([type isKindOfClass:[NSString class]]) {
        NSString *s = type;
        if ([s isEqualToString:@"public.plain-text"] || [s isEqualToString:@"public.utf8-plain-text"]) return @"txt";
        if ([s isEqualToString:@"public.png"]) return @"png";
        if ([s isEqualToString:@"public.jpeg"]) return @"jpg";
        if ([s isEqualToString:@"public.tiff"]) return @"tiff";
        if ([s isEqualToString:@"public.rtf"]) return @"rtf";
        if ([s isEqualToString:@"com.apple.rtfd"]) return @"rtfd";
        if ([s isEqualToString:@"public.html"]) return @"html";
        return nil;
    }
    if ([type respondsToSelector:sel_registerName("preferredFilenameExtension")])
        return ((id (*)(id, SEL))objc_msgSend)(type, sel_registerName("preferredFilenameExtension"));
    return nil;
}

static NSMutableDictionary *_UIFAttachmentClassMappings = nil;
static NSMutableDictionary *_UIFAttachmentViewProviderClassMappings = nil;
static Class _UIFDynamicAttachmentCellClass = nil;

static Class _UIFAttachmentCellClass(void) {
    Class cls = NSClassFromString(@"NSTextAttachmentCell");
    if (cls) return cls;
    if (!_UIFDynamicAttachmentCellClass) {
        cls = objc_allocateClassPair([NSObject class], "NSTextAttachmentCell", 0);
        if (cls) {
            class_addMethod(cls, sel_registerName("description"), (IMP)method_getImplementation(class_getInstanceMethod([NSObject class], @selector(description))), "@@:");
            objc_registerClassPair(cls);
            _UIFDynamicAttachmentCellClass = cls;
        }
    }
    return _UIFDynamicAttachmentCellClass;
}

@implementation NSTextAttachment {
    NSData *_contents;
    id _fileType;
    NSString *_cacheKey;
    NSRect _bounds;
    BOOL _allowsTextAttachmentView;
    NSInteger _embeddingType;
    NSInteger _standaloneAlignment;
    BOOL _allocatesTextContainer;
    BOOL _ignoresOrientation;
    BOOL _allowsEditingContents;
    CGFloat _lineLayoutPadding;
    NSFileWrapper *_fileWrapper;
    id _image;
    id _attachmentCell;
    id _contentView;
    id _adaptiveImageGlyph;
    id _accessibilityLabel;
}

+ (void)initialize {
    if (self == [NSTextAttachment class]) {
        _UIFAttachmentClassMappings = [[NSMutableDictionary alloc] init];
        _UIFAttachmentViewProviderClassMappings = [[NSMutableDictionary alloc] init];
    }
}

+ (BOOL)supportsSecureCoding { return YES; }

+ (id)imageCache {
    static NSMutableDictionary *cache = nil;
    if (!cache) cache = [[NSMutableDictionary alloc] init];
    return cache;
}

+ (nullable Class)textAttachmentClassForFileType:(NSString *)fileType {
    @synchronized (_UIFAttachmentClassMappings) {
        return [_UIFAttachmentClassMappings objectForKey:fileType];
    }
}

+ (nullable Class)textAttachmentViewProviderClassForFileType:(NSString *)fileType {
    @synchronized (_UIFAttachmentViewProviderClassMappings) {
        return [_UIFAttachmentViewProviderClassMappings objectForKey:fileType];
    }
}

+ (void)registerTextAttachmentClass:(Class)aClass forFileType:(NSString *)fileType {
    if (!fileType) return;
    @synchronized (_UIFAttachmentClassMappings) {
        if (aClass) [_UIFAttachmentClassMappings setObject:aClass forKey:fileType];
        else [_UIFAttachmentClassMappings removeObjectForKey:fileType];
    }
}

+ (void)registerTextAttachmentViewProviderClass:(Class)aClass forFileType:(NSString *)fileType {
    if (!fileType) return;
    @synchronized (_UIFAttachmentViewProviderClassMappings) {
        if (aClass) [_UIFAttachmentViewProviderClassMappings setObject:aClass forKey:fileType];
        else [_UIFAttachmentViewProviderClassMappings removeObjectForKey:fileType];
    }
}

- (instancetype)init {
    return [self initWithData:nil ofType:nil];
}

- (instancetype)initWithData:(nullable NSData *)contentData ofType:(nullable NSString *)uti {
    self = [super init];
    if (!self) return nil;
    _contents = [contentData copy];
    _fileType = _UIFUTTypeWithIdentifier(uti);
    _allowsTextAttachmentView = YES;
    _embeddingType = 0;
    _standaloneAlignment = 1;
    _allocatesTextContainer = YES;
    _allowsEditingContents = YES;
    _ignoresOrientation = NO;
    _lineLayoutPadding = 0.0;
    _bounds = NSZeroRect;
    return self;
}

- (instancetype)initWithFileWrapper:(nullable NSFileWrapper *)fileWrapper {
    self = [self initWithData:nil ofType:nil];
    if (!self) return nil;
    _fileWrapper = fileWrapper;
    NSString *name = nil;
    if ([fileWrapper respondsToSelector:@selector(preferredFilename)])
        name = ((id (*)(id, SEL))objc_msgSend)(fileWrapper, @selector(preferredFilename));
    NSString *ext = name ? [name pathExtension] : nil;
    _fileType = _UIFUTTypeWithFilenameExtension(ext);
    return self;
}

- (void)dealloc {
    _contents = nil;
    _fileType = nil;
    _cacheKey = nil;
    _fileWrapper = nil;
    _image = nil;
    _attachmentCell = nil;
    _contentView = nil;
    _adaptiveImageGlyph = nil;
    _accessibilityLabel = nil;
}

- (nullable NSData *)contents { return _contents; }

- (void)setContents:(nullable NSData *)contents {
    if (_contents == contents) return;
    _contents = [contents copy];
    _contentView = nil;
    [[[self class] imageCache] removeObjectForKey:[self _cacheKey]];
    _fileWrapper = nil;
}

- (nullable NSString *)fileType {
    return _UIFUTTypeIdentifier(_fileType);
}

- (void)setFileType:(nullable NSString *)fileType {
    NSString *cur = _UIFUTTypeIdentifier(_fileType);
    if (cur == fileType || [cur isEqualToString:fileType]) return;
    _fileType = _UIFUTTypeWithIdentifier(fileType);
    _contentView = nil;
    [[[self class] imageCache] removeObjectForKey:[self _cacheKey]];
    _fileWrapper = nil;
}

- (nullable NSFileWrapper *)fileWrapper {
    if (_fileWrapper) return _fileWrapper;
    if (_contents && _fileType) {
        Class wrapperClass = [NSFileWrapper class];
        id allocatedWrapper = ((id (*)(id, SEL))objc_msgSend)((id)wrapperClass, @selector(alloc));
        id wrapper = ((id (*)(id, SEL, id))objc_msgSend)(allocatedWrapper, sel_registerName("initRegularFileWithContents:"), _contents);
        if (wrapper) {
            NSString *ext = _UIFUTTypeExtension(_fileType);
            NSString *name = ext ? [@"Attachment" stringByAppendingPathExtension:ext] : @"Attachment";
            if ([wrapper respondsToSelector:@selector(setPreferredFilename:)])
                ((void (*)(id, SEL, id))objc_msgSend)(wrapper, @selector(setPreferredFilename:), name);
            _fileWrapper = wrapper;
        }
    }
    return _fileWrapper;
}

- (void)setFileWrapper:(nullable NSFileWrapper *)fileWrapper {
    if (_fileWrapper == fileWrapper || [_fileWrapper isEqual:fileWrapper]) return;
    _fileWrapper = fileWrapper;
    _image = nil;
    _contents = nil;
    NSString *name = nil;
    if ([fileWrapper respondsToSelector:@selector(preferredFilename)])
        name = ((id (*)(id, SEL))objc_msgSend)(fileWrapper, @selector(preferredFilename));
    NSString *ext = name ? [name pathExtension] : nil;
    _fileType = _UIFUTTypeWithFilenameExtension(ext);
    [[[self class] imageCache] removeObjectForKey:[self _cacheKey]];
    [self _invalidateWrapperView];
}

- (nullable id)_cacheKey {
    if (!_cacheKey) {
        _cacheKey = [NSString stringWithFormat:@"%p-%p-%p", _contents, _fileType, _image];
    }
    return _cacheKey;
}

- (nullable id)image { return _image; }

- (void)setImage:(nullable id)image {
    if (_image != image) {
        _image = image;
        _attachmentCell = nil;
        _contents = nil;
        _fileType = nil;
        [[[self class] imageCache] removeObjectForKey:[self _cacheKey]];
        _fileWrapper = nil;
        [self _invalidateWrapperView];
    }
}

- (nullable id)_image {
    if (_image) return _image;
    id cached = [[[self class] imageCache] objectForKey:[self _cacheKey]];
    if (cached) return cached;
    if (_contents && _fileType) {
        Class imgClass = NSClassFromString(@"NSImage");
        if (imgClass) {
            id allocated = ((id (*)(id, SEL))objc_msgSend)((id)imgClass, @selector(alloc));
            id img = ((id (*)(id, SEL, id))objc_msgSend)(allocated, sel_registerName("initWithData:"), _contents);
            if (img) {
                [[[self class] imageCache] setObject:img forKey:[self _cacheKey]];
                return img;
            }
        }
    }
    return nil;
}

- (NSRect)bounds { return _bounds; }
- (void)setBounds:(NSRect)bounds { _bounds = bounds; }
- (NSRect)drawingBounds { return _bounds; }
- (void)setDrawingBounds:(NSRect)bounds { _bounds = bounds; }
- (CGFloat)lineLayoutPadding { return _lineLayoutPadding; }
- (void)setLineLayoutPadding:(CGFloat)padding { _lineLayoutPadding = padding; }
- (NSInteger)embeddingType { return _embeddingType; }
- (void)setEmbeddingType:(NSInteger)type { _embeddingType = type; }
- (NSInteger)standaloneAlignment { return _standaloneAlignment; }
- (void)setStandaloneAlignment:(NSInteger)alignment { _standaloneAlignment = alignment; }
- (BOOL)allowsTextAttachmentView { return _allowsTextAttachmentView; }
- (void)setAllowsTextAttachmentView:(BOOL)flag { _allowsTextAttachmentView = flag; }
- (BOOL)allowsEditingContents { return _allowsEditingContents; }
- (void)setAllowsEditingContents:(BOOL)flag { _allowsEditingContents = flag; }
- (BOOL)ignoresOrientation { return _ignoresOrientation; }
- (void)setIgnoresOrientation:(BOOL)flag { _ignoresOrientation = flag; }
- (BOOL)_allocatesTextContainer { return _allocatesTextContainer; }
- (void)setAllocatesTextContainer:(BOOL)flag { _allocatesTextContainer = flag; }
- (nullable id)accessibilityLabel { return _accessibilityLabel; }
- (void)setAccessibilityLabel:(nullable id)label { _accessibilityLabel = label; }
- (nullable id)adaptiveImageGlyph { return _adaptiveImageGlyph; }
- (void)setAdaptiveImageGlyph:(nullable id)glyph { _adaptiveImageGlyph = glyph; }

- (BOOL)_hasTextAttachmentViewCell {
    return NO;
}

- (nullable Class)textAttachmentViewProviderClass {
    NSString *ft = [self fileType];
    if (![self allowsTextAttachmentView] || !ft) return nil;
    return [[self class] textAttachmentViewProviderClassForFileType:ft];
}

- (BOOL)usesTextAttachmentView {
    if ([self textAttachmentViewProviderClass]) return YES;
    if ([self _hasTextAttachmentViewCell]) return YES;
    return [self allowsTextAttachmentView];
}

- (nullable id)_textAttachmentCell {
    Class cls = _UIFAttachmentCellClass();
    if (!cls) return nil;
    id cell = [[cls alloc] init];
    _attachmentCell = cell;
    return cell;
}

- (nullable id)attachmentCell {
    if (_attachmentCell) return _attachmentCell;
    if (_image != nil) return nil;
    return [self _textAttachmentCell];
}

- (void)setAttachmentCell:(nullable id)cell {
    _attachmentCell = cell;
}

- (nullable id)contentView {
    return _contentView;
}

- (void)setContentView:(nullable id)view {
    if (_contentView == view) return;
    if ([_contentView respondsToSelector:@selector(removeFromSuperview)])
        ((void (*)(id, SEL))objc_msgSend)(_contentView, @selector(removeFromSuperview));
    _contentView = view;
}

- (void)_invalidateWrapperView {
    if ([_contentView respondsToSelector:@selector(removeFromSuperview)])
        ((void (*)(id, SEL))objc_msgSend)(_contentView, @selector(removeFromSuperview));
    _contentView = nil;
}

- (BOOL)_isEmojiImage {
    return NO;
}

- (nullable id)imageForBounds:(NSRect)imageBounds textContainer:(nullable NSTextContainer *)textContainer characterIndex:(NSUInteger)charIndex {
    (void)imageBounds; (void)textContainer; (void)charIndex;
    return [self _image];
}

- (NSRect)attachmentBoundsForTextContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(NSRect)lineFrag glyphPosition:(NSPoint)position characterIndex:(NSUInteger)charIndex {
    (void)textContainer; (void)lineFrag; (void)position; (void)charIndex;
    if (!NSIsEmptyRect(_bounds)) return _bounds;
    id img = [self _image];
    if (img && [img respondsToSelector:@selector(size)]) {
        NSSize s = ((NSSize (*)(id, SEL))objc_msgSend)(img, @selector(size));
        return NSMakeRect(0, 0, s.width, s.height);
    }
    if (!NSIsEmptyRect(_bounds)) return _bounds;
    return _bounds;
}

- (NSRect)attachmentBoundsForAttributes:(nullable NSDictionary *)attributes location:(nullable id)location textContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(NSRect)proposedLineFragment position:(NSPoint)position {
    (void)attributes;
    (void)location;
    BOOL usesView = [self usesTextAttachmentView];
    NSRect bounds = _bounds;
    id cell = [self attachmentCell];
    if (cell == nil) {
        if (usesView) {
            bounds = [self attachmentBoundsForTextContainer:textContainer
                                         proposedLineFragment:proposedLineFragment
                                              glyphPosition:position
                                               characterIndex:0];
        }
    } else {
        SEL frameSel = sel_registerName("cellFrameForTextContainer:proposedLineFragment:glyphPosition:characterIndex:");
        if ([cell respondsToSelector:frameSel]) {
            bounds = ((CGRect (*)(id, SEL, id, NSRect, NSPoint, NSUInteger))objc_msgSend)(
                cell, frameSel, textContainer, proposedLineFragment, position, (NSUInteger)0);
        } else if ([cell respondsToSelector:sel_registerName("cellSize")]) {
            NSSize sz = ((NSSize (*)(id, SEL))objc_msgSend)(cell, sel_registerName("cellSize"));
            bounds = NSMakeRect(0.0, 0.0, sz.width, sz.height);
        } else {
            bounds = NSMakeRect(0.0, 0.0, 1.0, 1.0);
        }
    }
    if (NSIsEmptyRect(bounds)) {
        id img = [self _image];
        if (img != nil && [img respondsToSelector:@selector(size)]) {
            NSSize sz = ((NSSize (*)(id, SEL))objc_msgSend)(img, @selector(size));
            bounds = NSMakeRect(0.0, 0.0, sz.width, sz.height);
        }
    }
    return bounds;
}

- (nullable NSTextAttachmentViewProvider *)viewProviderForParentView:(nullable id)parentView characterIndex:(NSUInteger)charIndex layoutManager:(nullable id)layoutManager {
    if ([self usesTextAttachmentView]) {
        Class providerClass = [self textAttachmentViewProviderClass];
        if (providerClass) {
            NSTextAttachmentViewProvider *vp = [[providerClass alloc] initWithTextAttachment:self parentView:parentView characterIndex:charIndex layoutManager:layoutManager];
            if (layoutManager && [layoutManager respondsToSelector:sel_registerName("setViewProvider:forTextAttachment:characterIndex:")])
                ((void (*)(id, SEL, id, id, NSUInteger))objc_msgSend)(layoutManager, sel_registerName("setViewProvider:forTextAttachment:characterIndex:"), vp, self, charIndex);
            return vp;
        }
    }
    return nil;
}

- (void)detachView:(id)view fromParentView:(id)parentView {
    (void)parentView;
    if ([view respondsToSelector:@selector(removeFromSuperview)])
        ((void (*)(id, SEL))objc_msgSend)(view, @selector(removeFromSuperview));
}

- (void)encodeWithCoder:(NSCoder *)coder {
    BOOL keyed = [coder allowsKeyedCoding];
    if (!keyed) {
        BOOL hasAdaptive = _adaptiveImageGlyph != nil;
        char flag = (char)hasAdaptive;
        [coder encodeValuesOfObjCTypes:"c@", &flag, &_adaptiveImageGlyph];
        if (hasAdaptive) [coder encodeObject:_adaptiveImageGlyph];
        return;
    }
    if (_contents && _fileType) {
        [coder encodeObject:_contents forKey:@"NS.contents"];
        [coder encodeObject:_UIFUTTypeIdentifier(_fileType) forKey:@"NS.fileType"];
    } else if (_image) {
        [coder encodeObject:_image forKey:@"NSImage"];
    }
    if (_embeddingType != 0)
        [coder encodeInt32:(int32_t)_embeddingType forKey:@"NS.embeddingType"];
    if (_standaloneAlignment != 1)
        [coder encodeInt32:(int32_t)_standaloneAlignment forKey:@"NS.standaloneAlignment"];
    if (!_allowsTextAttachmentView)
        [coder encodeBool:NO forKey:@"NS.allowsTextAttachmentView"];
    if (_lineLayoutPadding != 0.0)
        [coder encodeDouble:_lineLayoutPadding forKey:@"NS.lineLayoutPadding"];
    if (_accessibilityLabel)
        [coder encodeObject:_accessibilityLabel forKey:@"NS.accessibilityLabel"];
    [coder encodeObject:[self fileWrapper] forKey:@"NSFileWrapper"];
    if (_adaptiveImageGlyph) {
        [coder encodeObject:_adaptiveImageGlyph forKey:@"NSAdaptiveImageGlyph"];
    }
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        char flag = 0;
        id adaptive = nil;
        [coder decodeValuesOfObjCTypes:"c@", &flag, &adaptive];
        self = [self initWithFileWrapper:nil];
        return self;
    }
    NSData *contents = [coder decodeObjectOfClass:[NSData class] forKey:@"NS.contents"];
    NSString *fileType = [coder decodeObjectOfClass:[NSString class] forKey:@"NS.fileType"];
    if (contents && fileType) {
        self = [self initWithData:contents ofType:fileType];
    } else {
        id image = nil;
        if ([coder respondsToSelector:sel_registerName("decodeObjectOfClasses:forKey:")]) {
            NSMutableSet *classes = [NSMutableSet set];
            [classes addObject:[NSData class]];
            Class imgClass = NSClassFromString(@"NSImage");
            if (imgClass) [classes addObject:imgClass];
            image = ((id (*)(id, SEL, id, id))objc_msgSend)(coder, sel_registerName("decodeObjectOfClasses:forKey:"), classes, @"NSImage");
        }
        if (image) {
            self = [self initWithData:nil ofType:nil];
            if (self) _image = image;
        } else {
            NSFileWrapper *wrapper = [coder decodeObjectOfClass:[NSFileWrapper class] forKey:@"NSFileWrapper"];
            self = [self initWithFileWrapper:wrapper];
        }
    }
    if (!self) return nil;
    if ([coder containsValueForKey:@"NS.embeddingType"])
        _embeddingType = [coder decodeInt32ForKey:@"NS.embeddingType"];
    if ([coder containsValueForKey:@"NS.standaloneAlignment"])
        _standaloneAlignment = [coder decodeInt32ForKey:@"NS.standaloneAlignment"];
    if ([coder containsValueForKey:@"NS.allowsTextAttachmentView"])
        _allowsTextAttachmentView = [coder decodeBoolForKey:@"NS.allowsTextAttachmentView"];
    if ([coder containsValueForKey:@"NS.lineLayoutPadding"])
        _lineLayoutPadding = [coder decodeDoubleForKey:@"NS.lineLayoutPadding"];
    if ([coder containsValueForKey:@"NS.accessibilityLabel"])
        _accessibilityLabel = [coder decodeObjectForKey:@"NS.accessibilityLabel"];
    if ([coder containsValueForKey:@"NSAdaptiveImageGlyph"])
        _adaptiveImageGlyph = [coder decodeObjectForKey:@"NSAdaptiveImageGlyph"];
    return self;
}

@end

@implementation NSTextAttachmentViewProvider {
    BOOL _tracksTextAttachmentViewBounds;
    id _location;
    __weak NSTextAttachment *_textAttachment;
    __weak NSTextLayoutManager *_textLayoutManager;
    __weak id _layoutManager;
    NSUInteger _characterIndex;
    __weak id _view;
}

+ (BOOL)acceptsViewProviderForContext:(CGContextRef)context {
    if (!context) return NO;
    return NO;
}

- (instancetype)initWithTextAttachment:(nullable NSTextAttachment *)textAttachment parentView:(nullable id)parentView textLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager location:(nullable id)location {
    (void)parentView;
    self = [super init];
    if (!self) return nil;
    _textAttachment = textAttachment;
    _location = location;
    _tracksTextAttachmentViewBounds = NO;
    _textLayoutManager = textLayoutManager;
    return self;
}

- (instancetype)initWithTextAttachment:(nullable NSTextAttachment *)textAttachment parentView:(nullable id)parentView characterIndex:(NSUInteger)characterIndex layoutManager:(nullable id)layoutManager {
    self = [self initWithTextAttachment:textAttachment parentView:parentView textLayoutManager:nil location:nil];
    if (!self) return nil;
    _layoutManager = layoutManager;
    _characterIndex = characterIndex;
    return self;
}

- (void)dealloc {
    _location = nil;
    _view = nil;
}

- (void)loadView { }

- (nullable NSTextView *)view {
    if (!_view) [self loadView];
    return _view;
}

- (void)setView:(nullable NSTextView *)view {
    if (_view == view) return;
    _view = view;
}

- (void)removeView {
    id v = [self view];
    if (!v) return;
    NSTextAttachment *att = [self textAttachment];
    id superview = nil;
    if ([v respondsToSelector:@selector(superview)])
        superview = ((id (*)(id, SEL))objc_msgSend)(v, @selector(superview));
    if (att && [att respondsToSelector:@selector(detachView:fromParentView:)])
        [att detachView:v fromParentView:superview];
}

- (nullable NSTextAttachment *)textAttachment { return _textAttachment; }
- (void)setTextAttachment:(nullable NSTextAttachment *)att { _textAttachment = att; }
- (nullable NSTextLayoutManager *)textLayoutManager { return _textLayoutManager; }
- (void)setTextLayoutManager:(nullable NSTextLayoutManager *)tlm { _textLayoutManager = tlm; }
- (nullable id)layoutManager { return _layoutManager; }
- (void)setLayoutManager:(nullable id)lm { _layoutManager = lm; }
- (nullable id)location { return _location; }
- (void)setLocation:(nullable id)location { _location = location; }
- (BOOL)tracksTextAttachmentViewBounds { return _tracksTextAttachmentViewBounds; }
- (void)setTracksTextAttachmentViewBounds:(BOOL)flag { _tracksTextAttachmentViewBounds = flag; }
- (NSUInteger)characterIndex { return _characterIndex; }
- (void)setCharacterIndex:(NSUInteger)index { _characterIndex = index; }

- (NSRect)_viewIntrinsicBounds {
    id v = [self view];
    if (v && [v respondsToSelector:sel_registerName("intrinsicContentSize")]) {
        NSSize s = ((NSSize (*)(id, SEL))objc_msgSend)(v, sel_registerName("intrinsicContentSize"));
        return NSMakeRect(0, 0, s.width, s.height);
    }
    return NSZeroRect;
}

- (NSRect)attachmentBoundsForAttributes:(nullable NSDictionary *)attributes location:(nullable id)location textContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(NSRect)proposedLineFragment position:(NSPoint)position {
    (void)attributes; (void)location; (void)textContainer; (void)proposedLineFragment; (void)position;
    return [self _viewIntrinsicBounds];
}

- (nullable id)previewImageForBounds:(NSRect)bounds attributes:(nullable NSDictionary *)attributes location:(nullable id)location textContainer:(nullable NSTextContainer *)textContainer {
    (void)bounds; (void)attributes; (void)location; (void)textContainer;
    return nil;
}

- (NSRect)attachmentBoundsForTextContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(NSRect)lineFragment glyphPosition:(NSPoint)position characterIndex:(NSUInteger)characterIndex {
    (void)textContainer; (void)lineFragment; (void)position; (void)characterIndex;
    return [self _viewIntrinsicBounds];
}

@end

@implementation NSTextBlock {
    double *_floatStorage;
    NSUInteger _typeMask;
    NSUInteger _extraField;
    id _backgroundColor;
    NSMutableArray *_borderColors;
}

+ (void)initialize { }
+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)init {
    self = [super init];
    if (self) {
        _floatStorage = NULL;
        _typeMask = 0;
        _extraField = 0;
        _backgroundColor = nil;
        _borderColors = nil;
    }
    return self;
}

- (void)dealloc {
    if (_floatStorage) {
        free(_floatStorage);
        _floatStorage = NULL;
    }
    _backgroundColor = nil;
    _borderColors = nil;
}

- (void)_createFloatStorage {
    if (!_floatStorage) {
        _floatStorage = (double *)calloc(20, sizeof(double));
    } else {
        memset(_floatStorage, 0, 20 * sizeof(double));
    }
}

- (void)_destroyFloatStorage {
    if (_floatStorage) {
        free(_floatStorage);
        _floatStorage = NULL;
    }
}

- (void)_setValue:(CGFloat)value type:(NSTextBlockValueType)type forParameter:(NSInteger)parameter {
    if (parameter >= 0 && parameter < 20) {
        if (value == 0.0) {
            if (_floatStorage) _floatStorage[parameter] = 0.0;
        } else {
            if (!_floatStorage) [self _createFloatStorage];
            _floatStorage[parameter] = value;
        }
    }
    if (parameter >= 0 && parameter < 20) {
        NSUInteger bit = (NSUInteger)1UL << (NSUInteger)parameter;
        if (type == NSTextBlockPercentageValueType)
            _typeMask |= bit;
        else
            _typeMask &= ~bit;
    }
}

- (CGFloat)_valueForParameter:(NSInteger)parameter {
    if (parameter < 0 || parameter >= 20 || !_floatStorage) return 0.0;
    return _floatStorage[parameter];
}

- (BOOL)_valueTypeForParameter:(NSInteger)parameter {
    if (parameter < 0 || parameter >= 20) return 0;
    return (_typeMask & ((NSUInteger)1UL << (NSUInteger)parameter)) != 0;
}

- (void)_takeValuesFromTextBlock:(NSTextBlock *)block {
    if (!block) return;
    if (block->_floatStorage) {
        if (!_floatStorage) [self _createFloatStorage];
        memcpy(_floatStorage, block->_floatStorage, 20 * sizeof(double));
    } else if (_floatStorage) {
        memset(_floatStorage, 0, 20 * sizeof(double));
    }
    _typeMask = block->_typeMask;
    _extraField = block->_extraField;
    _backgroundColor = [block->_backgroundColor copy];
    _borderColors = block->_borderColors ? [block->_borderColors mutableCopy] : nil;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    NSTextBlock *copy = [[[self class] allocWithZone:zone] init];
    [copy _takeValuesFromTextBlock:self];
    return copy;
}

- (CGFloat)valueForDimension:(NSTextBlockDimension)dimension {
    return [self _valueForParameter:(NSInteger)dimension];
}

- (NSTextBlockValueType)valueTypeForDimension:(NSTextBlockDimension)dimension {
    return [self _valueTypeForParameter:(NSInteger)dimension] ? NSTextBlockPercentageValueType : NSTextBlockAbsoluteValueType;
}

- (void)setValue:(CGFloat)value type:(NSTextBlockValueType)type forDimension:(NSTextBlockDimension)dimension {
    [self _setValue:value type:type forParameter:(NSInteger)dimension];
}

- (CGFloat)contentWidth { return [self _valueForParameter:0]; }
- (NSTextBlockValueType)contentWidthValueType { return [self _valueTypeForParameter:0] ? NSTextBlockPercentageValueType : NSTextBlockAbsoluteValueType; }
- (void)setContentWidth:(CGFloat)width type:(NSTextBlockValueType)type { [self _setValue:width type:type forParameter:0]; }

- (NSInteger)_parameterForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge {
    return (NSInteger)edge + (NSInteger)layer * 4 + 12;
}

- (CGFloat)widthForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge {
    return [self _valueForParameter:[self _parameterForLayer:layer edge:edge]];
}

- (NSTextBlockValueType)widthValueTypeForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge {
    return [self _valueTypeForParameter:[self _parameterForLayer:layer edge:edge]] ? NSTextBlockPercentageValueType : NSTextBlockAbsoluteValueType;
}

- (void)setWidth:(CGFloat)value type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge {
    [self _setValue:value type:type forParameter:[self _parameterForLayer:layer edge:edge]];
}

- (void)setWidth:(CGFloat)value type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer {
    for (NSInteger edge = 0; edge < 4; edge++)
        [self setWidth:value type:type forLayer:layer edge:(NSRectEdge)edge];
}

- (NSTextBlockVerticalAlignment)verticalAlignment {
    return (NSTextBlockVerticalAlignment)((_typeMask >> 30) & 3);
}

- (void)setVerticalAlignment:(NSTextBlockVerticalAlignment)alignment {
    _typeMask = (_typeMask & 0x3fffffffUL) | (((NSUInteger)alignment & 3) << 30);
}

- (nullable id)backgroundColor { return _backgroundColor; }

- (void)setBackgroundColor:(nullable id)color {
    if (_backgroundColor != color)
        _backgroundColor = [color copy];
}

- (nullable id)borderColorForEdge:(NSRectEdge)edge {
    if (!_borderColors) return nil;
    id obj = [_borderColors objectAtIndex:(NSUInteger)edge];
    if (!obj || [obj isKindOfClass:[NSNull class]]) return nil;
    Class colorClass = NSClassFromString(@"NSColor");
    if (colorClass) {
        if (![obj isKindOfClass:colorClass]) return nil;
    } else {
        NSString *cn = NSStringFromClass([obj class]);
        if (![cn rangeOfString:@"Color"].length) return nil;
    }
    return obj;
}

- (void)setBorderColor:(nullable id)color forEdge:(NSRectEdge)edge {
    if (!_borderColors) {
        _borderColors = [[NSMutableArray alloc] initWithCapacity:4];
        for (int i = 0; i < 4; i++) [_borderColors addObject:[NSNull null]];
    }
    id value = color ?: [NSNull null];
    [_borderColors replaceObjectAtIndex:(NSUInteger)edge withObject:value];
}

- (void)setBorderColor:(nullable id)color {
    for (NSInteger edge = 0; edge < 4; edge++)
        [self setBorderColor:color forEdge:(NSRectEdge)edge];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        int mask = (int)_typeMask;
        int extra = (int)_extraField;
        int count = 0;
        float vals[20];
        if (_floatStorage) {
            for (int i = 0; i < 20; i++) {
                if (_floatStorage[i] != 0.0) vals[count++] = (float)_floatStorage[i];
            }
        }
        [coder encodeValuesOfObjCTypes:"III", mask, extra, count];
        if (count > 0) [coder encodeArrayOfObjCType:"f" count:count at:vals];
        if (_backgroundColor) [coder encodeValuesOfObjCTypes:"@", &_backgroundColor];
        if (_borderColors) [coder encodeValuesOfObjCTypes:"@", &_borderColors];
        return;
    }
    if (_typeMask) [coder encodeInteger:(NSInteger)_typeMask forKey:@"NSValueTypes"];
    if (_extraField) [coder encodeInteger:(NSInteger)_extraField forKey:@"NSExtraValue"];
    if (_floatStorage) {
        for (int i = 0; i < 20; i++) {
            if (_floatStorage[i] != 0.0) {
                NSString *key = [NSString stringWithFormat:@"NSParam%d", i];
                [coder encodeDouble:_floatStorage[i] forKey:key];
            }
        }
    }
    if (_backgroundColor)
        [coder encodeObject:_backgroundColor forKey:@"NSBackgroundColor"];
    if (_borderColors)
        [coder encodeObject:_borderColors forKey:@"NSBorderColors"];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (!self) return nil;
    if (![coder allowsKeyedCoding]) {
        int version = [coder versionForClassName:@"NSTextBlock"];
        if (version != 1) return nil;
        int mask = 0, extra = 0, count = 0;
        [coder decodeValuesOfObjCTypes:"III", &mask, &extra, &count];
        _typeMask = (NSUInteger)mask;
        _extraField = (NSUInteger)extra;
        if (count > 0) {
            float vals[20];
            [coder decodeArrayOfObjCType:"f" count:count at:vals];
            [self _createFloatStorage];
            for (int i = 0; i < count && i < 20; i++) _floatStorage[i] = vals[i];
        }
        if (count > 0 || _floatStorage) {
        }
        return self;
    }
    if ([coder containsValueForKey:@"NSValueTypes"])
        _typeMask = (NSUInteger)[coder decodeInt64ForKey:@"NSValueTypes"];
    if ([coder containsValueForKey:@"NSExtraValue"])
        _extraField = (NSUInteger)[coder decodeIntegerForKey:@"NSExtraValue"];
    for (int i = 0; i < 20; i++) {
        NSString *key = [NSString stringWithFormat:@"NSParam%d", i];
        if ([coder containsValueForKey:key]) {
            double v = [coder decodeDoubleForKey:key];
            [self _setValue:v type:[self _valueTypeForParameter:i] ? NSTextBlockPercentageValueType : NSTextBlockAbsoluteValueType forParameter:i];
        }
    }
    if ([coder containsValueForKey:@"NSBackgroundColor"])
        _backgroundColor = [[coder decodeObjectForKey:@"NSBackgroundColor"] copy];
    if ([coder containsValueForKey:@"NSBorderColors"])
        _borderColors = [[coder decodeObjectForKey:@"NSBorderColors"] mutableCopy];
    return self;
}

- (NSRect)rectForLayoutAtPoint:(NSPoint)point inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range {
    (void)point; (void)rect; (void)textContainer; (void)range;
    return NSZeroRect;
}

- (NSRect)boundsRectForContentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range {
    (void)contentRect; (void)rect; (void)textContainer; (void)range;
    return NSZeroRect;
}

- (void)drawBackgroundWithFrame:(NSRect)frame inView:(nullable id)view characterRange:(NSRange)range layoutManager:(nullable id)layoutManager {
    (void)frame; (void)view; (void)range; (void)layoutManager;
}

- (nullable NSString *)_attributeDescription {
    return nil;
}

@end

@implementation NSTextTable {
    NSUInteger _numCols;
    NSInteger _tableFlags;
}

+ (void)initialize { }
+ (BOOL)supportsSecureCoding { return YES; }

- (void)_takeValuesFromTextBlock:(NSTextBlock *)block {
    [super _takeValuesFromTextBlock:block];
    if ([block isKindOfClass:[NSTextTable class]]) {
        NSTextTable *t = (NSTextTable *)block;
        _numCols = t->_numCols;
        _tableFlags = t->_tableFlags;
    }
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if (![coder allowsKeyedCoding]) {
        int cols = (int)_numCols;
        int flags = (int)_tableFlags;
        [coder encodeValuesOfObjCTypes:"II", cols, flags];
    } else {
        [coder encodeInteger:(NSInteger)_numCols forKey:@"NSNumCols"];
        [coder encodeInteger:_tableFlags forKey:@"NSTableFlags"];
    }
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (!self) return nil;
    if (![coder allowsKeyedCoding]) {
        int version = [coder versionForClassName:@"NSTextTable"];
        if (version != 1) return nil;
        int cols = 0, flags = 0;
        [coder decodeValuesOfObjCTypes:"II", &cols, &flags];
        _numCols = (NSUInteger)cols;
        _tableFlags = flags;
    } else {
        _numCols = (NSUInteger)[coder decodeIntegerForKey:@"NSNumCols"];
        _tableFlags = [coder decodeIntegerForKey:@"NSTableFlags"];
    }
    return self;
}

- (NSUInteger)numberOfColumns { return _numCols; }
- (void)setNumberOfColumns:(NSUInteger)columns { _numCols = columns; }
- (BOOL)collapsesBorders { return (_tableFlags & 1) != 0; }
- (void)setCollapsesBorders:(BOOL)flag { _tableFlags = (_tableFlags & ~1L) | (flag ? 1 : 0); }
- (BOOL)hidesEmptyCells { return (_tableFlags & 2) != 0; }
- (void)setHidesEmptyCells:(BOOL)flag { _tableFlags = (_tableFlags & ~2L) | (flag ? 2 : 0); }
- (NSTextTableLayoutAlgorithm)layoutAlgorithm { return (NSTextTableLayoutAlgorithm)((_tableFlags >> 2) & 1); }
- (void)setLayoutAlgorithm:(NSTextTableLayoutAlgorithm)algorithm {
    _tableFlags = (_tableFlags & ~4L) | ((algorithm == NSTextTableFixedLayoutAlgorithm) ? 4 : 0);
}
- (NSInteger)_tableFlags { return _tableFlags; }
- (void)_setTableFlags:(NSInteger)flags { _tableFlags = flags; }

- (NSRect)rectForBlock:(id)block layoutAtPoint:(NSPoint)point inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range {
    (void)block; (void)point; (void)rect; (void)textContainer; (void)range;
    return NSZeroRect;
}

- (NSRect)boundsRectForBlock:(id)block contentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range {
    (void)block; (void)contentRect; (void)rect; (void)textContainer; (void)range;
    return NSZeroRect;
}

- (void)drawBackgroundForBlock:(id)block withFrame:(NSRect)frame inView:(nullable id)view characterRange:(NSRange)range layoutManager:(nullable id)layoutManager {
    (void)block; (void)frame; (void)view; (void)range; (void)layoutManager;
}

@end

@implementation NSTextTableBlock {
    __strong NSTextTable *_table;
    NSInteger _rowNum;
    NSInteger _colNum;
    NSInteger _rowSpan;
    NSInteger _colSpan;
}

+ (void)initialize { }
+ (BOOL)supportsSecureCoding { return YES; }

- (instancetype)init {
    [NSException raise:NSInternalInconsistencyException format:@"Non-designated initializer called for NSTextTableBlock"];
    return [self initWithTable:[[NSTextTable alloc] init] startingRow:0 rowSpan:9 startingColumn:9 columnSpan:0];
}

- (instancetype)initWithTable:(nullable NSTextTable *)table startingRow:(NSInteger)startingRow rowSpan:(NSInteger)rowSpan startingColumn:(NSInteger)startingColumn columnSpan:(NSInteger)columnSpan {
    self = [super init];
    if (!self) return nil;
    if (!table) return nil;
    _table = table;
    _rowNum = startingRow;
    _colNum = startingColumn;
    _rowSpan = rowSpan;
    _colSpan = columnSpan;
    return self;
}

- (nullable NSTextTable *)table { return _table; }
- (NSInteger)startingRow { return _rowNum; }
- (NSInteger)rowSpan { return _rowSpan; }
- (NSInteger)startingColumn { return _colNum; }
- (NSInteger)columnSpan { return _colSpan; }
- (void)_setRowSpan:(NSInteger)span { _rowSpan = span; }
- (void)_setColumnSpan:(NSInteger)span { _colSpan = span; }

- (id)copyWithZone:(nullable NSZone *)zone {
    NSTextTableBlock *copy = [[[self class] allocWithZone:zone] initWithTable:_table startingRow:_rowNum rowSpan:_rowSpan startingColumn:_colNum columnSpan:_colSpan];
    [copy _takeValuesFromTextBlock:self];
    return copy;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if (![coder allowsKeyedCoding]) {
        int row = (int)_rowNum, col = (int)_colNum, rs = (int)_rowSpan, cs = (int)_colSpan;
        [coder encodeValuesOfObjCTypes:"@IIII", &_table, row, col, rs, cs];
    } else {
        [coder encodeObject:_table forKey:@"NSTable"];
        [coder encodeInteger:_rowNum forKey:@"NSRowNum"];
        [coder encodeInteger:_colNum forKey:@"NSColNum"];
        [coder encodeInteger:_rowSpan forKey:@"NSRowSpan"];
        [coder encodeInteger:_colSpan forKey:@"NSColSpan"];
    }
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (!self) return nil;
    if (![coder allowsKeyedCoding]) {
        int version = [coder versionForClassName:@"NSTextTableBlock"];
        if (version != 1) return nil;
        id table = nil;
        int row = 0, col = 0, rs = 0, cs = 0;
        [coder decodeValuesOfObjCTypes:"@IIII", &table, &row, &col, &rs, &cs];
        _table = table;
        _rowNum = row; _colNum = col; _rowSpan = rs; _colSpan = cs;
    } else {
        _table = [coder decodeObjectOfClass:[NSTextTable class] forKey:@"NSTable"];
        _rowNum = [coder decodeIntegerForKey:@"NSRowNum"];
        _colNum = [coder decodeIntegerForKey:@"NSColNum"];
        _rowSpan = [coder decodeIntegerForKey:@"NSRowSpan"];
        _colSpan = [coder decodeIntegerForKey:@"NSColSpan"];
    }
    return self;
}

- (NSRect)rectForLayoutAtPoint:(NSPoint)point inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range {
    return [_table rectForBlock:self layoutAtPoint:point inRect:rect textContainer:textContainer characterRange:range];
}

- (NSRect)boundsRectForContentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(nullable NSTextContainer *)textContainer characterRange:(NSRange)range {
    return [_table boundsRectForBlock:self contentRect:contentRect inRect:rect textContainer:textContainer characterRange:range];
}

- (void)drawBackgroundWithFrame:(NSRect)frame inView:(nullable id)view characterRange:(NSRange)range layoutManager:(nullable id)layoutManager {
    [_table drawBackgroundForBlock:self withFrame:frame inView:view characterRange:range layoutManager:layoutManager];
}

@end
