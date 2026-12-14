#import <Onyx2D/O2Font_freetype.h>
#ifdef FREETYPE_PRESENT
#import <Onyx2D/O2Encoding.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSNumber.h>
#include <dirent.h>
#include <string.h>
#include FT_TRUETYPE_TABLES_H

@implementation O2Font_freetype

FT_Library freeTypeLibrary;

+(void)initialize {
  if(self==[O2Font_freetype class]){
   int error = FT_Init_FreeType(&freeTypeLibrary);
  
   if ( error ) {
     NSLog(@"error initializing FreeType %d",error);
   }
  }
}


-initWithDataProvider:(O2DataProviderRef)provider {
   if([super initWithDataProvider:provider]==nil)
    return nil;

   _platformType=O2FontPlatformTypeFreeType;
   
   const void *bytes=[provider bytes];
   size_t      length=[provider length];

   int error=FT_New_Memory_Face(freeTypeLibrary,bytes,length,0,&_face);
   
   if(error!=0){
    NSLog(@"FT_New_Memory_Face=%d",error);
    [self dealloc];
    return nil;
   }

   if(_name==nil){
    const char *postScript=FT_Get_Postscript_Name(_face);

    if(postScript!=NULL)
     _name=[[NSString alloc] initWithUTF8String:postScript];
   }
   
   int i,numberOfCharMaps=_face->num_charmaps;
   bool hasUnicode=FALSE;
   bool hasMacRoman=FALSE;
   
   for(i=0;i<numberOfCharMaps;i++){
    
    if(_face->charmaps[i]->encoding==FT_ENCODING_UNICODE)
     hasUnicode=TRUE;
    if(_face->charmaps[i]->encoding==FT_ENCODING_APPLE_ROMAN)
     hasMacRoman=TRUE;
   }
   
   if(hasUnicode){
    _ftEncoding=FT_ENCODING_UNICODE;
   }
   else if(hasMacRoman){
    _ftEncoding=FT_ENCODING_APPLE_ROMAN;
   }
   else {
    NSLog(@"encoding=%c %c %c %c",_face->charmaps[i]->encoding>>24,_face->charmaps[i]->encoding>>16,_face->charmaps[i]->encoding>>8,_face->charmaps[i]->encoding);
    _ftEncoding=_face->charmaps[0]->encoding;
   }
   
   if(FT_Select_Charmap(_face,_ftEncoding)!=0)
    NSLog(@"FT_Select_Charmap(%d) failed",_ftEncoding);
   
   if(!(_face->face_flags&FT_FACE_FLAG_SCALABLE))
    NSLog(@"FreeType font face is not scalable");
    
   _unitsPerEm=(float)_face->units_per_EM;
   _ascent=_face->ascender;
   _descent=_face->descender;
   _leading=0;
   _capHeight=_face->height;
   _xHeight=_face->height;
   {
    /* macOS reports the OS/2 sxHeight/sCapHeight (host probe: Georgia
       986/1419 units at upem 2048). */
    if(length>=12){
     unsigned numTables=((const unsigned char *)bytes)[4]<<8|((const unsigned char *)bytes)[5];
     unsigned ti;
     for(ti=0;ti<numTables;ti++){
      const unsigned char *entry=(const unsigned char *)bytes+12+ti*16;
      unsigned tableOff,tableLen;
      if((size_t)(entry-(const unsigned char *)bytes)+16>length)
       break;
      if(memcmp(entry,"OS/2",4)!=0)
       continue;
      tableOff=((unsigned)entry[8]<<24)|((unsigned)entry[9]<<16)|((unsigned)entry[10]<<8)|entry[11];
      tableLen=((unsigned)entry[12]<<24)|((unsigned)entry[13]<<16)|((unsigned)entry[14]<<8)|entry[15];
      if(tableOff+90<=length && tableLen>=90){
       const unsigned char *os2=(const unsigned char *)bytes+tableOff;
       unsigned version=(os2[0]<<8)|os2[1];
       if(version>=2){
        _xHeight=(int16_t)((os2[86]<<8)|os2[87]);
        _capHeight=(int16_t)((os2[88]<<8)|os2[89]);
       }
      }
      break;
     }
    }
   }
   _italicAngle=0;
   _stemV=0;
   _bbox.origin.x=_face->bbox.xMin;
   _bbox.origin.y=_face->bbox.yMin;
   _bbox.size.width=_face->bbox.xMax-_face->bbox.xMin;
   _bbox.size.height=_face->bbox.yMax-_face->bbox.yMin;
   _numberOfGlyphs=_face->num_glyphs;
   _advances=NULL;
   /* Covered character set (CTFontCopyCharacterSet reads this): walk
      the face charmap once at load. */
   {
    NSMutableCharacterSet *covered=[[NSMutableCharacterSet alloc] init];
    FT_UInt glyphIndex=0;
    FT_ULong codePoint=FT_Get_First_Char(_face,&glyphIndex);
    FT_ULong runStart=codePoint;
    FT_ULong previous=codePoint;
    while(codePoint!=0){
     FT_ULong next=FT_Get_Next_Char(_face,codePoint,&glyphIndex);
     if(next!=previous+1){
      [covered addCharactersInRange:NSMakeRange((NSUInteger)runStart,(NSUInteger)(previous-runStart+1))];
      runStart=next;
     }
     previous=codePoint;
     codePoint=next;
    }
    if(runStart!=0)
     [covered addCharactersInRange:NSMakeRange((NSUInteger)runStart,(NSUInteger)(previous-runStart+1))];
    _coveredCharSet=covered;
   }
   return self;
}

-(void)dealloc {
   FT_Done_Face(_face);
   [_macRomanEncoding release];
   [_macExpertEncoding release];
   [_winAnsiEncoding release];
   [super dealloc];
}

FT_Face O2FontFreeTypeFace(O2Font_freetype *self) {
   return self->_face;
}

/* SFNT table access for CGFontCopyTableForTag (name/OS/2/post/...);
   the O2Font base class raises O2InvalidAbstractInvocation here. */
-(NSData *)copyTableForTag:(uint32_t)tag {
   FT_ULong length=0;
   if(_face==nil)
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

   if(_face!=nil){
    FT_ULong tag=0,length=0;
    FT_Int   i=0;

    while(FT_Sfnt_Table_Info(_face,i,&tag,&length)==0){
     [result addObject:[NSNumber numberWithUnsignedInt:(unsigned int)tag]];
     tag=0;
     length=0;
     i++;
    }
   }
   return [result retain];
}

NSArray *O2FontCopyTableTags(O2FontRef self) {
   NSMutableArray *result=[NSMutableArray array];
   FT_Face face=O2FontFreeTypeFace((O2Font_freetype *)self);
   FT_ULong tag=0;
   FT_UInt index;
   for(index=0;FT_Sfnt_Table_Info(face,index,&tag,NULL)==0;index++)
    [result addObject:[NSNumber numberWithUnsignedInt:(uint32_t)tag]];
   return [result copy];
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

-(NSString *)copyGlyphNameForGlyph:(O2Glyph)glyph {
   char buffer[256];
   if(_face==nil)
    return nil;
   if(FT_Get_Glyph_Name(_face,glyph,buffer,sizeof(buffer))!=0)
    return nil;
   return [[NSString alloc] initWithCString:buffer encoding:NSUTF8StringEncoding];
}

-(O2Glyph)glyphWithGlyphName:(NSString *)name {
   return FT_Get_Name_Index(_face,(char *)[name cString]);
}

-(O2Glyph)glyphForUnicode:(uint16_t)code {
   return FT_Get_Char_Index(_face,code);
}

-(CGRect)inkBoundsForGlyph:(O2Glyph)glyph {
   FT_Glyph_Metrics *metrics;

   if(FT_Load_Glyph(_face,glyph,FT_LOAD_NO_SCALE)!=0)
    return CGRectMake(0,0,0,0);
   metrics=&_face->glyph->metrics;
   return CGRectMake(metrics->horiBearingX,metrics->horiBearingY-metrics->height,
     metrics->width,metrics->height);
}

-(void)getGlyphsForCodePoints:(uint16_t *)codes:(O2Glyph *)glyphs:(int)length {
   int i;
   
   for(i=0;i<length;i++)
    glyphs[i]=FT_Get_Char_Index(_face,codes[i]);
}

-(O2Encoding *)unicode_createEncodingForTextEncoding:(O2TextEncoding)encoding {
   unichar unicode[256];
   O2Glyph glyphs[256];
   
   switch(encoding){
    case kO2EncodingFontSpecific:
    case kO2EncodingMacRoman:
     if(_macRomanEncoding==nil){
      O2EncodingGetMacRomanUnicode(unicode);
      [self getGlyphsForCodePoints:unicode:glyphs:256];
      _macRomanEncoding=[[O2Encoding alloc] initWithGlyphs:glyphs unicode:unicode];
     }
     return [_macRomanEncoding retain];
     
    case kO2EncodingMacExpert:
     if(_macExpertEncoding==nil){
      O2EncodingGetMacExpertUnicode(unicode);
      [self getGlyphsForCodePoints:unicode:glyphs:256];
      _macExpertEncoding=[[O2Encoding alloc] initWithGlyphs:glyphs unicode:unicode];
     }
     return [_macExpertEncoding retain];

    case kO2EncodingWinAnsi:
     if(_winAnsiEncoding==nil){
      O2EncodingGetWinAnsiUnicode(unicode);
      [self getGlyphsForCodePoints:unicode:glyphs:256];
      _winAnsiEncoding=[[O2Encoding alloc] initWithGlyphs:glyphs unicode:unicode];
     }
     return [_winAnsiEncoding retain];
    
    default:
     return nil;
   }
   return nil;
}

-(O2Encoding *)MacRoman_createEncodingForTextEncoding:(O2TextEncoding)encoding {
   uint16_t codes[256];
   O2Glyph glyphs[256];
   unichar unicode[256];

   if(_macRomanEncoding==nil){
    int i;
   
    if(encoding!=kO2EncodingMacRoman && encoding!=kO2EncodingFontSpecific){
     NSLog(@"font encoding is MacRoman, requesting encoding %d failed",encoding);
    }
   
    for(i=0;i<256;i++)
     codes[i]=i;
    
    [self getGlyphsForCodePoints:codes:glyphs:256];
    
    O2EncodingGetMacExpertUnicode(unicode);

    _macRomanEncoding=[[O2Encoding alloc] initWithGlyphs:glyphs unicode:unicode];
   }
   
   return [_macRomanEncoding retain];
}

-(O2Encoding *)createEncodingForTextEncoding:(O2TextEncoding)encoding {
   if(_ftEncoding==FT_ENCODING_APPLE_ROMAN)
    return [self MacRoman_createEncodingForTextEncoding:encoding];
    
   return [self unicode_createEncodingForTextEncoding:encoding];
}

@end

/* Font files are resolved by name against the installed font directories.
   Families that macOS ships but this image does not (Helvetica, Times,
   Courier) map to their metric-compatible URW clones. */
static NSArray *O2FontCandidatePaths(void) {
   static NSArray *paths=nil;

   if(paths==nil){
    NSMutableArray *result=[NSMutableArray array];
    const char *directories[]={"/System/Library/Fonts","/System/Library/Fonts/TTF","/Library/Fonts",NULL};
    int d;

    for(d=0;directories[d]!=NULL;d++){
     DIR *dir=opendir(directories[d]);
     struct dirent *entry;

     if(dir==NULL)
      continue;

     while((entry=readdir(dir))!=NULL){
      const char *extension=strrchr(entry->d_name,'.');

      if(extension==NULL)
       continue;
      if(strcasecmp(extension,".ttf")!=0 && strcasecmp(extension,".otf")!=0 && strcasecmp(extension,".ttc")!=0)
       continue;
      [result addObject:[NSString stringWithFormat:@"%s/%s",directories[d],entry->d_name]];
     }
     closedir(dir);
    }
    [result sortUsingSelector:@selector(compare:)];
    paths=[result copy];
   }
   return paths;
}

static NSString *O2FontNormalizedName(NSString *name) {
   name=[name lowercaseString];
   name=[name stringByReplacingOccurrencesOfString:@" " withString:@""];
   name=[name stringByReplacingOccurrencesOfString:@"-" withString:@""];
   return name;
}

static NSString *O2FontFamilyAlias(NSString *normalized) {
   if([normalized hasPrefix:@"helvetica"] || [normalized hasPrefix:@"arial"])
    return @"nimbussans";
   if([normalized hasPrefix:@"times"])
    return @"nimbusroman";
   if([normalized hasPrefix:@"courier"])
    return @"nimbusmono";
   return normalized;
}

static NSString *O2FontPathForName(NSString *name) {
   NSArray *candidates=O2FontCandidatePaths();
   NSString *wanted=O2FontNormalizedName(name);
   NSString *alias=O2FontFamilyAlias(wanted);
   BOOL wantedBold=[wanted rangeOfString:@"bold"].location!=NSNotFound;
   BOOL wantedItalic=[wanted rangeOfString:@"italic"].location!=NSNotFound || [wanted rangeOfString:@"oblique"].location!=NSNotFound;
   NSString *best=nil;
   int bestScore=-1;
   NSUInteger i,count=[candidates count];

   for(i=0;i<count;i++){
    NSString *path=[candidates objectAtIndex:i];
    NSString *base=O2FontNormalizedName([[path lastPathComponent] stringByDeletingPathExtension]);
    BOOL bold=[base rangeOfString:@"bold"].location!=NSNotFound;
    BOOL italic=[base rangeOfString:@"italic"].location!=NSNotFound || [base rangeOfString:@"oblique"].location!=NSNotFound;
    int score=-1;

    if([base isEqualToString:wanted])
     score=100;
    else if([base hasPrefix:alias])
     score=50;
    else if([alias hasPrefix:base] && [base length]>3)
     score=40;

    if(score>=0){
     if(bold==wantedBold)
      score+=4;
     if(italic==wantedItalic)
      score+=2;
     if([base rangeOfString:@"regular"].location!=NSNotFound)
      score+=1;
    }
    if(score>bestScore){
     bestScore=score;
     best=path;
    }
   }

   if(best==nil){
    NSArray *preferred=[O2Font preferredFontNames];

    for(i=0;i<[preferred count] && best==nil;i++){
     NSString *preferredName=O2FontNormalizedName([preferred objectAtIndex:i]);
     NSUInteger j;

     for(j=0;j<count;j++){
      NSString *path=[candidates objectAtIndex:j];
      NSString *base=O2FontNormalizedName([[path lastPathComponent] stringByDeletingPathExtension]);

      if([base isEqualToString:preferredName]){
       best=path;
       break;
      }
     }
    }
   }
   if(best==nil && count>0)
    best=[candidates objectAtIndex:0];

   static int logged=0;
   if(best!=nil && !logged && ![O2FontNormalizedName([[best lastPathComponent] stringByDeletingPathExtension]) hasPrefix:alias]){
    logged=1;
    NSLog(@"O2Font: no exact match for %@, using %@",name,[best lastPathComponent]);
   }
   return best;
}

O2FontRef O2FontCreateWithFontName_platform(NSString *name) {
   NSString *path=O2FontPathForName(name);
   NSData *data;
   O2DataProviderRef provider;
   O2Font_freetype *font;

   if(path==nil)
    return nil;
   data=[NSData dataWithContentsOfFile:path];
   if(data==nil)
    return nil;
   provider=[[O2DataProvider alloc] initWithData:data];
   font=[[O2Font_freetype alloc] initWithDataProvider:provider];
   O2DataProviderRelease(provider);
   return font;
}

O2FontRef O2FontCreateWithDataProvider_platform(O2DataProviderRef provider) {
   return [[O2Font_freetype alloc] initWithDataProvider:provider];
}

#endif
