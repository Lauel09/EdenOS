/* SPDX-License-Identifier: MPL-2.0 */
/* NSGlyphInfo implementation. */
#import "NSGlyphInfo.h"
#import <objc/runtime.h>
static char kEdenGlyphInfoGlyphKey;

@interface NSGlyphInfo (EdenPrivate)
- (instancetype)initWithIdentifier:(NSUInteger)identifier
                        collection:(NSCharacterCollection)collection
                         glyphName:(nullable NSString *)glyphName
                        baseString:(nullable NSString *)baseString;
- (instancetype)initWithCharacterIdentifier:(NSUInteger)identifier
                                 collection:(NSCharacterCollection)collection
                                  glyphName:(nullable NSString *)glyphName;
@end

@implementation NSGlyphInfo

- (instancetype)initWithIdentifier:(NSUInteger)identifier
                        collection:(NSCharacterCollection)collection
                         glyphName:(NSString *)glyphName
                        baseString:(NSString *)baseString {
    self = [super init];
    if (self != nil) {
        _identifier = identifier;
        _collection = collection;
        _glyphName = [glyphName copy];
        _baseString = [baseString copy];
    }
    return self;
}

- (instancetype)initWithCharacterIdentifier:(NSUInteger)identifier
                                 collection:(NSCharacterCollection)collection
                                  glyphName:(NSString *)glyphName {
    return [self initWithIdentifier:identifier
                         collection:collection
                          glyphName:glyphName
                         baseString:nil];
}

- (void)dealloc {
    [_glyphName release];
    [_baseString release];
    [super dealloc];
}

+ (NSGlyphInfo *)glyphInfoWithCharacterIdentifier:(NSUInteger)identifier
                                       collection:(NSCharacterCollection)collection
                                       baseString:(NSString *)baseString {
    return [[[self alloc] initWithIdentifier:identifier
                                 collection:collection
                                  glyphName:nil
                                 baseString:baseString] autorelease];
}

+ (NSGlyphInfo *)glyphInfoWithGlyph:(NSGlyph)glyph
                            forFont:(NSFont *)font
                         baseString:(NSString *)baseString {
    (void)font;
    NSGlyphInfo *info = [[[self alloc] initWithIdentifier:0
                                               collection:NSIdentityMappingCharacterCollection
                                                glyphName:nil
                                               baseString:baseString] autorelease];
    objc_setAssociatedObject(info, &kEdenGlyphInfoGlyphKey,
                             [NSNumber numberWithUnsignedInt:(unsigned int)glyph],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    return info;
}

+ (NSGlyphInfo *)glyphInfoWithGlyphName:(NSString *)glyphName
                                forFont:(NSFont *)font
                             baseString:(NSString *)baseString {
    if (glyphName == nil || [glyphName length] == 0)
        return nil;
    NSGlyphInfo *info = [[[self alloc] initWithIdentifier:0
                                               collection:NSIdentityMappingCharacterCollection
                                                glyphName:glyphName
                                               baseString:baseString] autorelease];
    NSGlyph glyph = 0;
    if (font != nil && [font respondsToSelector:@selector(glyphWithName:)])
        glyph = [font glyphWithName:glyphName];
    objc_setAssociatedObject(info, &kEdenGlyphInfoGlyphKey,
                             [NSNumber numberWithUnsignedInt:(unsigned int)glyph],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    return info;
}

- (CGGlyph)glyphID {
    NSNumber *glyph = objc_getAssociatedObject(self, &kEdenGlyphInfoGlyphKey);
    if (glyph != nil)
        return (CGGlyph)[glyph unsignedIntValue];
    return (CGGlyph)0;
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

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

@end
