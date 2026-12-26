/* SPDX-License-Identifier: MPL-2.0 */
/* NSGlyphInfo implementation. */
#import "NSGlyphInfo.h"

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
    (void)glyph;
    if (font == nil)
        return nil;
    return [[[self alloc] initWithIdentifier:0
                                 collection:NSIdentityMappingCharacterCollection
                                  glyphName:nil
                                 baseString:baseString] autorelease];
}

+ (NSGlyphInfo *)glyphInfoWithGlyphName:(NSString *)glyphName
                                forFont:(NSFont *)font
                             baseString:(NSString *)baseString {
    if (font == nil || glyphName == nil || [glyphName length] == 0)
        return nil;
    return [[[self alloc] initWithIdentifier:0
                                 collection:NSIdentityMappingCharacterCollection
                                  glyphName:glyphName
                                 baseString:baseString] autorelease];
}

- (CGGlyph)glyphID {
    return 0;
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
