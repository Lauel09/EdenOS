/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <AppKit/NSFont.h>

typedef NS_ENUM(NSUInteger, NSCharacterCollection) {
    NSIdentityMappingCharacterCollection = 0,
    NSAdobeCNS1CharacterCollection = 1,
    NSAdobeGB1CharacterCollection = 2,
    NSAdobeJapan1CharacterCollection = 3,
    NSAdobeJapan2CharacterCollection = 4,
    NSAdobeKorea1CharacterCollection = 5,
};

@interface NSGlyphInfo : NSObject <NSCopying> {
    NSUInteger _identifier;
    NSCharacterCollection _collection;
    NSString *_glyphName;
    NSString *_baseString;
}

+ (nullable NSGlyphInfo *)glyphInfoWithCharacterIdentifier:(NSUInteger)identifier
                                                 collection:(NSCharacterCollection)collection
                                                 baseString:(nullable NSString *)baseString;
+ (nullable NSGlyphInfo *)glyphInfoWithGlyph:(NSGlyph)glyph
                                     forFont:(nullable NSFont *)font
                                  baseString:(nullable NSString *)baseString;
+ (nullable NSGlyphInfo *)glyphInfoWithGlyphName:(nullable NSString *)glyphName
                                         forFont:(nullable NSFont *)font
                                      baseString:(nullable NSString *)baseString;

@property (readonly) CGGlyph glyphID;
@property (readonly, copy, nullable) NSString *baseString;
@property (readonly, copy, nullable) NSString *glyphName;
@property (readonly) NSUInteger characterIdentifier;
@property (readonly) NSCharacterCollection characterCollection;

@end
