/* Copyright (c) 2008 Johannes Fortmann
   Copyright (c) 2009 Christopher J. W. Lloyd - <cjwl@objc.net>

 Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "O2Font_FT.h"
#import <Onyx2D/O2Font_freetype.h>
#import <Onyx2D/O2Encoding.h>
#import <Foundation/NSData.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSNumber.h>
#import <CoreFoundation/CoreFoundation.h>
#include <unistd.h>
#include FT_TRUETYPE_TABLES_H

O2FontRef O2FontCreateWithFontName_platform(NSString *name) {
    return [[O2Font_FT alloc] initWithFontName:name];
}

O2FontRef O2FontCreateWithDataProvider_platform(O2DataProviderRef provider) {
#ifdef FREETYPE_PRESENT
    return [[O2Font_freetype alloc] initWithDataProvider:provider];
#else
    return nil;
#endif

}

@implementation O2Font(FreeType)

+allocWithZone:(NSZone *)zone {
   if(self==[O2Font class])
    return NSAllocateObject([O2Font_FT class],0,NULL);
   return NSAllocateObject(self,0,zone);
}

@end

@implementation O2Font_FT

FT_Library O2FontSharedFreeTypeLibrary(){
   static FT_Library library=NULL;

   if(library==NULL){
    if(FT_Init_FreeType(&library)!=0)
     NSLog(@"FT_Init_FreeType failed");
   }

   return library;
}

FcConfig *O2FontSharedFontConfig() {
   static FcConfig *fontConfig=NULL;

   if(fontConfig==NULL){
    fontConfig=FcInitLoadConfigAndFonts();
    if(fontConfig==NULL)
     fontConfig=FcConfigCreate();
    if(fontConfig!=NULL){
     const char *fontDirs[] = {
      "/System/Library/Fonts",
      "/Library/Fonts",
      "/usr/local/share/f78",
      "/usr/local/share/f122/fonts",
      "/usr/local/share/f75",
      NULL
     };
     for(int i=0; fontDirs[i]!=NULL; i++){
      if(access(fontDirs[i], R_OK)==0)
       FcConfigAppFontAddDir(fontConfig, (const FcChar8 *)fontDirs[i]);
     }
    }
   }

   return fontConfig;
}

+(NSString*)filenameForPattern:(NSString *)pattern {
   int i;
   pattern = [self nativeFontNameForPostscriptName:pattern];
   FcPattern *pat=FcNameParse((unsigned char*)[pattern UTF8String]);

   FcObjectSet *props=FcObjectSetBuild(FC_FILE, NULL);

   FcFontSet *set = FcFontList (O2FontSharedFontConfig(), pat, props);
   NSString* ret=NULL;
   for(i = 0; i < set->nfont && !ret; i++) {
      FcChar8 *filename;

      if (FcPatternGetString (set->fonts[i], FC_FILE, 0, &filename) == FcResultMatch) {
         ret=[NSString stringWithUTF8String:(char*)filename];
      }
   }

   FcPatternDestroy(pat);
   FcObjectSetDestroy(props);
   FcFontSetDestroy(set);
   return ret;
}

-initWithFontName:(NSString *)name {
   self = [super initWithFontName:name];

   NSString *filename=[[self class] filenameForPattern:name];
   if(filename==nil || access([filename fileSystemRepresentation], R_OK)!=0) {
    filename=[[self class] filenameForPattern:@""];
   }
   if(filename==nil || access([filename fileSystemRepresentation], R_OK)!=0) {
    const char *fallbacks[] = {
     "/System/Library/Fonts/NimbusSans-Regular.ttf",
     "/usr/local/share/f78/Inter-Regular.ttf",
     "/usr/local/share/f122/fonts/Inter-Regular.ttf",
     "/usr/local/share/f78/Inter-Medium.ttf",
     "/usr/local/share/f75/Inter-Medium.ttf",
     "/System/Library/Fonts/SFHebrew.ttf",
     NULL
    };
    for(int i=0; fallbacks[i]!=NULL; i++) {
     if(access(fallbacks[i], R_OK)==0) {
      filename=[NSString stringWithUTF8String:fallbacks[i]];
      break;
     }
    }
   }

   FT_Error ret=FT_New_Face(O2FontSharedFreeTypeLibrary(),[filename fileSystemRepresentation],0,&_face);

   if(ret!=0){
    /* No usable face: Apple's CTFont path never returns a font with a NULL
     * face, so fail the init instead of dereferencing NULL below. */
    NSLog(@"FT_New_Face returned %d for %@ (%@)",ret,name,filename);
    [self dealloc];
    return nil;
   }

   FT_Select_Charmap(_face, FT_ENCODING_UNICODE);
 //  FT_Set_Char_Size(_face,0,2048*64,72,72);

   if(!(_face->face_flags&FT_FACE_FLAG_SCALABLE))
    NSLog(@"FreeType font face is not scalable: %@", name);

   _platformType=O2FontPlatformTypeFreeType;
   _unitsPerEm=(float)_face->units_per_EM;
   _ascent=_face->ascender;
   _descent=_face->descender;
   _leading=0;
   _capHeight=_face->height;
   _xHeight=_face->height;
   _italicAngle=0;
   _stemV=0;
   _bbox.origin.x=_face->bbox.xMin;
   _bbox.origin.y=_face->bbox.yMin;
   _bbox.size.width=_face->bbox.xMax-_face->bbox.xMin;
   _bbox.size.height=_face->bbox.yMax-_face->bbox.yMin;
   _numberOfGlyphs=_face->num_glyphs;
   _advances=NULL;

   return self;
}

-(void)dealloc {
   if(_face)
    FT_Done_Face(_face);
   [super dealloc];
}

-(FT_Face)face {
   return _face;
}

-(NSData *)copyTableForTag:(uint32_t)tag {
   FT_ULong length=0;
   if(_face==NULL)
    return nil;
   if(FT_Load_Sfnt_Table(_face,(FT_Tag)tag,0,NULL,&length)!=0 || length==0)
    return nil;
   NSMutableData *data=[NSMutableData dataWithLength:length];
   if(FT_Load_Sfnt_Table(_face,(FT_Tag)tag,0,[data mutableBytes],&length)!=0)
    return nil;
   return [data retain];
}

-(NSArray *)copyTableTags {
   NSMutableArray *result=[NSMutableArray array];
   if(_face!=NULL){
    FT_ULong tag=0,length=0;
    FT_Int i=0;
    while(FT_Sfnt_Table_Info(_face,i,&tag,&length)==0){
     [result addObject:[NSNumber numberWithUnsignedInt:(unsigned int)tag]];
     tag=0;
     length=0;
     i++;
    }
   }
   return [result retain];
}

-(NSString *)copyGlyphNameForGlyph:(O2Glyph)glyph {
   char buffer[256];
   if(_face==NULL)
    return nil;
   if(FT_Get_Glyph_Name(_face,glyph,buffer,sizeof(buffer))!=0)
    return nil;
   return (NSString *)CFStringCreateWithCString(NULL,buffer,kCFStringEncodingUTF8);
}

-(O2Glyph)glyphWithGlyphName:(NSString *)name {
   if(_face==NULL || name==nil)
    return 0;
   return FT_Get_Name_Index(_face,(char *)[name UTF8String]);
}

-(O2Glyph)glyphForUnicode:(uint16_t)code {
   if(_face==NULL)
    return 0;
   return FT_Get_Char_Index(_face,code);
}

-(void)getGlyphsForCodePoints:(uint16_t *)codes:(O2Glyph *)glyphs:(int)length {
   int i;
   for(i=0;i<length;i++)
    glyphs[i]=_face ? FT_Get_Char_Index(_face,codes[i]) : 0;
}

-(CGRect)inkBoundsForGlyph:(O2Glyph)glyph {
   FT_Glyph_Metrics *metrics;
   if(_face==NULL || FT_Load_Glyph(_face,glyph,FT_LOAD_NO_SCALE)!=0)
    return CGRectMake(0,0,0,0);
   metrics=&_face->glyph->metrics;
   return CGRectMake(metrics->horiBearingX,metrics->horiBearingY-metrics->height,
     metrics->width,metrics->height);
}

-(void)fetchAdvances {
   O2Glyph glyph;

   FT_Set_Char_Size(_face,0,_unitsPerEm*64,72,72);

   _advances=NSZoneMalloc(NULL,sizeof(int)*_numberOfGlyphs);

   for(glyph=0;glyph<_numberOfGlyphs;glyph++){
    FT_Load_Glyph(_face, glyph, FT_LOAD_DEFAULT);

    _advances[glyph]=_face->glyph->advance.x/(float)(2<<5);
   }
}

-(NSCharacterSet *)coveredCharacterSet {
    if(_coveredCharSet == nil) {
        NSMutableCharacterSet *set = [[NSMutableCharacterSet alloc] init];
        uint32_t code, first, last, index;

        code = first = FT_Get_First_Char(_face, &index);
        while(index != 0) {
            last = code;
            code = FT_Get_Next_Char(_face, code, &index);
            if(code > (last+1)) {
                [set addCharactersInRange:NSMakeRange(first, last - first)];
                first = code;
            }
        }
        [set addCharactersInRange: NSMakeRange(first, last - first)];
        _coveredCharSet = set;
    }
    return _coveredCharSet;
}

@end

@implementation O2Font(FT)

+ (NSString *)nativeFontNameForPostscriptName:(NSString *)name
{
    if([name rangeOfString:@"-"].length == NSNotFound)
        return [NSString stringWithFormat:@"%@:style=Regular", name];
    return [name stringByReplacingOccurrencesOfString:@"-" withString:@":style="];
}

+ (NSString *)postscriptNameForNativeName:(NSString *)name
{
   return [[name stringByReplacingOccurrencesOfString:@":style="
        withString:@"-"] stringByReplacingOccurrencesOfString:@"-Regular"
        withString:@""];
}

+ (NSString *)postscriptNameForDisplayName:(NSString *)name
{
   return name;
}

+ (NSString *)displayNameForPostscriptName:(NSString *)name
{
   return name;
}

+ (NSString *)postscriptNameForFontName:(NSString *)name
{
   return name;
}

@end
