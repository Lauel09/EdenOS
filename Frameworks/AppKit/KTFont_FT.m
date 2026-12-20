/* Copyright (c) 2008 Johannes Fortmann

 Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSFont.h>
#import "KTFont_FT.h"
#import <AppKit/KTFont.h>
#import <AppKit/NSRaise.h>
#import "O2Font_FT.h"
#import <Onyx2D/O2Font_freetype.h>
#import <AppKit/NSFontTypeface.h>
//#import <AppKit/NSGraphicsContext.h>

/* Force the FreeType-backed platform factory in this image.  Onyx2D's
 * O2FontCreateWithFontName() dispatches to a nil-returning stub, which made
 * every UI font have a NULL face and crash on first glyph lookup. */
extern O2FontRef O2FontCreateWithFontName_platform(NSString *name);

@implementation KTFont(KTFont_FT)
+(id)allocWithZone:(NSZone*)zone
{
   return NSAllocateObject([KTFont_FT class], 0, NULL);
}
@end

@implementation KTFont_FT


-initWithUIFontType:(CTFontUIFontType)uiFontType size:(CGFloat)size language:(NSString *)language {
   O2Font *font=nil;

   switch(uiFontType){

    case kCTFontMenuTitleFontType:
     if(size==0)
      size=14.0;
     font=O2FontCreateWithFontName_platform(@"Inter-Regular");
     break;
    case kCTFontMenuItemFontType:
    case kCTFontSystemFontType:
     if(size==0)
      size=12.0;
     font=O2FontCreateWithFontName_platform(@"Inter-Regular");
     break;

    default:
     return nil;
   }

   self=[self initWithFont:font size:size];

   [font release];

   return self;
}

static FT_Face _ktFontFace(O2Font *font) {
   if ([font isKindOfClass:[O2Font_freetype class]])
      return O2FontFreeTypeFace((O2Font_freetype *)font);
   if ([font respondsToSelector:@selector(face)])
      return [(O2Font_FT *)font face];
   return NULL;
}

-(void)getGlyphs:(CGGlyph *)glyphs forCharacters:(const unichar *)characters length:(unsigned)length {
   FT_Face face = _ktFontFace(_font);
   if (face == NULL) {
      [super getGlyphs:glyphs forCharacters:characters length:length];
      return;
   }

   for (unsigned i = 0; i < length; i++) {
      glyphs[i] = FT_Get_Char_Index(face, characters[i]);
   }
}

-(void)getAdvancements:(CGSize *)advancements forGlyphs:(const CGGlyph *)glyphs count:(unsigned)count {
   FT_Face face = _ktFontFace(_font);
   if (face == NULL) {
      [super getAdvancements:advancements forGlyphs:glyphs count:count];
      return;
   }

   FT_Set_Char_Size(face, 0, (FT_F26Dot6)(_size * 64.0f), 72, 72);

   for (unsigned i = 0; i < count; i++) {
      if (glyphs[i] == 0xFFFF || (face->num_glyphs > 0 && glyphs[i] >= (unsigned)face->num_glyphs)) {
         advancements[i] = CGSizeZero;
         continue;
      }
      if (FT_Load_Glyph(face, glyphs[i], FT_LOAD_DEFAULT) == 0) {
         advancements[i] = CGSizeMake(face->glyph->advance.x / 64.0f,
                                      face->glyph->advance.y / 64.0f);
      } else {
         advancements[i] = CGSizeZero;
      }
   }
}

-(NSSize)advancementForGlyph:(NSGlyph)glyph {
   CGSize adv[1];
   [self getAdvancements:&adv forGlyphs:(CGGlyph *)&glyph count:1];
   return adv[0];
}

-(CGPoint)positionOfGlyph:(CGGlyph)current precededByGlyph:(CGGlyph)previous isNominal:(BOOL *)isNominalp {
   FT_Face face = _ktFontFace(_font);

   *isNominalp = YES;

   if (!current || face == NULL)
      return NSZeroPoint;

   FT_Set_Char_Size(face, 0, (FT_F26Dot6)(_size * 64.0f), 72, 72);

   if (FT_Load_Glyph(face, current, FT_LOAD_DEFAULT) != 0)
      return NSZeroPoint;
   return NSMakePoint(face->glyph->advance.x / 64.0f, face->glyph->advance.y / 64.0f);
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@ %@ %f>",[self class],_font,_size];
}

// FIXME: I feel like all of this below should be inherited from NSFont but these are
// all unrecognized selectors unless implemented here. WHY?

-(NSCharacterSet *)coveredCharacterSet {
   return [_font coveredCharacterSet];
}

-(CGFloat)defaultLineHeightForFont {
   return round(O2FontGetAscent(_font) + O2FontGetDescent(_font) + O2FontGetLeading(_font));
}

#if 0
-(void)setInContext:(NSGraphicsContext *)context {
   CGContextRef cgContext=[context graphicsPort];

   CGContextSetFont(cgContext,_font);
   CGContextSetFontSize(cgContext,_size);

   CGAffineTransform textMatrix;

// FIX, should check the focusView in the context instead of NSView's
   if([[NSGraphicsContext currentContext] isFlipped])
    textMatrix=(CGAffineTransform){1,0,0,-1,0,0};
   else
    textMatrix=CGAffineTransformIdentity;

   CGContextSetTextMatrix(cgContext,textMatrix);
}
#endif
@end
