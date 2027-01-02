#import <Onyx2D/O2Font_freetype.h>
#ifdef FREETYPE_PRESENT
#import <Onyx2D/O2Encoding.h>
#import <Onyx2D/O2MutablePath.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSCharacterSet.h>
#import <Foundation/NSNumber.h>
#import <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include FT_TRUETYPE_TABLES_H
#include FT_MULTIPLE_MASTERS_H
#include FT_SFNT_NAMES_H
#include FT_MODULE_H
#include FT_DRIVER_H
#include FT_FONT_FORMATS_H
#include FT_OUTLINE_H

@implementation O2Font_freetype

FT_Library freeTypeLibrary;
static uint64_t gNextO2FontID = 1;

+(void)initialize {
  if(self==[O2Font_freetype class]){
   int error = FT_Init_FreeType(&freeTypeLibrary);
  
   if ( error ) {
     NSLog(@"error initializing FreeType %d",error);
   } else {
     /* Stem darkening is calibrated in O2Context_builtin for all outlines,
        including CFF; disable the FreeType CFF engine darkening so CFF does
        not double-thicken relative to macOS. */
     FT_Bool noDarkening = 1;
     FT_Property_Set(freeTypeLibrary, "cff", "no-stem-darkening", &noDarkening);
   }
  }
}


-initWithDataProvider:(O2DataProviderRef)provider {
   if([super initWithDataProvider:provider]==nil)
    return nil;

   _platformType=O2FontPlatformTypeFreeType;
   _uniqueFontID=__atomic_fetch_add(&gNextO2FontID, 1, __ATOMIC_RELAXED);
   _variationHash=0;
   _isCFF=NO;
   pthread_mutex_init(&_faceLock, NULL);
   _faceLockInit=YES;
   
   const void *bytes=[provider bytes];
   size_t      length=[provider length];

   int error=FT_New_Memory_Face(freeTypeLibrary,bytes,length,0,&_face);
   
   if(error!=0){
    NSLog(@"FT_New_Memory_Face=%d",error);
    [self dealloc];
    return nil;
   }
   {
    const char *fmt=FT_Get_Font_Format(_face);
    if(fmt!=NULL && (strcmp(fmt,"CFF")==0 || strcmp(fmt,"Type 1")==0))
     _isCFF=YES;
   }

   if(_name==nil){
    const char *postScript=FT_Get_Postscript_Name(_face);

    if(postScript!=NULL)
     _name=(NSString *)CFStringCreateWithCString(NULL,postScript,kCFStringEncodingUTF8);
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
   else if(numberOfCharMaps>0 && _face->charmaps!=NULL && _face->charmaps[0]!=NULL){
    _ftEncoding=_face->charmaps[0]->encoding;
   }
   
   if(numberOfCharMaps>0 && FT_Select_Charmap(_face,_ftEncoding)!=0)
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
      the face charmap once at load, clamped to BMP (< 0x10000) because
      NSMutableCharacterSet uses a BMP bitmap; SMP glyphs are queried
      directly via glyphForCodePoint:. */
   {
    NSMutableCharacterSet *covered=[[NSMutableCharacterSet alloc] init];
    FT_UInt glyphIndex=0;
    FT_ULong codePoint=FT_Get_First_Char(_face,&glyphIndex);
    FT_ULong runStart=0;
    FT_ULong previous=0;
    while(codePoint!=0 && codePoint<0x10000){
     if(runStart==0){
      runStart=codePoint;
      previous=codePoint;
     } else if(codePoint==previous+1){
      previous=codePoint;
     } else {
      [covered addCharactersInRange:NSMakeRange((NSUInteger)runStart,(NSUInteger)(previous-runStart+1))];
      runStart=codePoint;
      previous=codePoint;
     }
     codePoint=FT_Get_Next_Char(_face,codePoint,&glyphIndex);
    }
    if(runStart!=0)
     [covered addCharactersInRange:NSMakeRange((NSUInteger)runStart,(NSUInteger)(previous-runStart+1))];
    _coveredCharSet=covered;
   }
   return self;
}

extern void O2GlyphCacheInvalidateFontID(uint64_t fontID);

-(void)dealloc {
   if(_uniqueFontID!=0)
    O2GlyphCacheInvalidateFontID(_uniqueFontID);
   if(_face!=NULL){
    FT_Done_Face(_face);
    _face=NULL;
   }
   if(_faceLockInit){
    pthread_mutex_destroy(&_faceLock);
    _faceLockInit=NO;
   }
   [_macRomanEncoding release];
   [_macExpertEncoding release];
   [_winAnsiEncoding release];
   [super dealloc];
}

FT_Face O2FontFreeTypeFace(O2Font_freetype *self) {
   return self->_face;
}

uint64_t O2FontFreeTypeUniqueID(O2Font_freetype *self) {
   return self!=nil ? self->_uniqueFontID : 0;
}

uint32_t O2FontFreeTypeVariationHash(O2Font_freetype *self) {
   return self!=nil ? self->_variationHash : 0;
}

pthread_mutex_t *O2FontFreeTypeFaceLock(O2Font_freetype *self) {
   return self!=nil ? &self->_faceLock : NULL;
}

BOOL O2FontFreeTypeIsCFF(O2Font_freetype *self) {
   return self!=nil ? self->_isCFF : NO;
}

/* SFNT table access for CGFontCopyTableForTag (name/OS/2/post/...);
   the O2Font base class raises O2InvalidAbstractInvocation here. */
-(NSData *)copyTableForTag:(uint32_t)tag {
   FT_ULong length=0;
   NSMutableData *data = nil;
   if (_face == NULL)
       return nil;
   pthread_mutex_lock(&_faceLock);
   if (FT_Load_Sfnt_Table(_face, (FT_Tag)tag, 0, NULL, &length) == 0 && length > 0) {
       data = [NSMutableData dataWithLength:length];
       if (FT_Load_Sfnt_Table(_face, (FT_Tag)tag, 0, [data mutableBytes], &length) != 0)
           data = nil;
   }
   pthread_mutex_unlock(&_faceLock);
   return [data retain];
}

static BOOL O2FontHasVariations(FT_Face face) {
   return face!=NULL && (face->face_flags&FT_FACE_FLAG_MULTIPLE_MASTERS)!=0;
}

/* Values that cross the CGFont boundary must be real CF objects: Foundation
   strings from formatting or dictionaries built with Foundation classes are
   not toll-free bridged (the guest traps in CFGetTypeID), while CF objects
   are NSCF subclasses and work as NSString/NSDictionary/NSArray too. */
static void O2CFDictionarySetDouble(CFMutableDictionaryRef dict,CFStringRef key,double value) {
   CFNumberRef number=CFNumberCreate(NULL,kCFNumberDoubleType,&value);

   CFDictionarySetValue(dict,key,number);
   CFRelease(number);
}

static NSString *O2FontSfntName(FT_Face face,FT_UInt nameID) {
   FT_UInt count=FT_Get_Sfnt_Name_Count(face),i;
   NSString *fallback=nil;

   for(i=0;i<count;i++){
    FT_SfntName name;

    if(FT_Get_Sfnt_Name(face,i,&name)!=0 || name.name_id!=nameID)
     continue;
    if(name.platform_id==3 && (name.encoding_id==1 || name.encoding_id==10) && name.language_id==0x409){
     NSUInteger units=name.string_len/2,k;
     unichar *chars=NSZoneMalloc(NULL,sizeof(unichar)*(units?units:1));
     CFStringRef result;

     for(k=0;k<units;k++)
      chars[k]=(unichar)((name.string[2*k]<<8)|name.string[2*k+1]);
     result=CFStringCreateWithCharacters(NULL,chars,units);
     NSZoneFree(NULL,chars);
     return (NSString *)result;
    }
    if(fallback==nil && name.platform_id==1)
     fallback=(NSString *)CFStringCreateWithBytes(NULL,name.string,name.string_len,kCFStringEncodingMacRoman,false);
   }
   return fallback;
}

/* FreeType synthesizes names for some registered axes ("OpticalSize")
   while the host uses the fvar axis name from the font's name table
   ("Optical size"), so prefer the font's own name. */
static CFStringRef O2FontAxisName(FT_Face face,FT_UInt index,FT_Var_Axis *axis) {
   CFStringRef name=nil;
   FT_ULong length=0;

   if(FT_Load_Sfnt_Table(face,FT_MAKE_TAG('f','v','a','r'),0,NULL,&length)==0 && length>=16){
    unsigned char *table=NSZoneMalloc(NULL,length);

    if(FT_Load_Sfnt_Table(face,FT_MAKE_TAG('f','v','a','r'),0,table,&length)==0){
     FT_UInt axesOffset=(table[4]<<8)|table[5],count=(table[8]<<8)|table[9],size=(table[10]<<8)|table[11];

     if(index<count && size>=20 && (axesOffset+(index+1)*size)<=length){
      FT_UInt nameID=(table[axesOffset+index*size+18]<<8)|table[axesOffset+index*size+19];

      name=(CFStringRef)O2FontSfntName(face,nameID);
     }
    }
    NSZoneFree(NULL,table);
   }
   if(name==nil)
    name=CFStringCreateWithCString(NULL,axis->name,kCFStringEncodingUTF8);
   return name;
}

static NSNumber *O2FontLookupAxisNumber(FT_Face face,FT_UInt index,FT_Var_Axis *axis,NSDictionary *variations) {
   if(variations==nil)
    return nil;
   CFStringRef name=O2FontAxisName(face,index,axis);
   NSNumber *value=[variations objectForKey:(NSString *)name];
   CFRelease(name);
   if(value!=nil && [value isKindOfClass:[NSNumber class]])
    return value;
   char tagStr[5];
   tagStr[0]=(char)(axis->tag>>24); tagStr[1]=(char)(axis->tag>>16);
   tagStr[2]=(char)(axis->tag>>8);  tagStr[3]=(char)axis->tag; tagStr[4]=0;
   NSString *tagKey=[NSString stringWithUTF8String:tagStr];
   value=[variations objectForKey:tagKey];
   if(value!=nil && [value isKindOfClass:[NSNumber class]])
    return value;
   NSNumber *tagNum=[NSNumber numberWithUnsignedInt:(unsigned int)axis->tag];
   value=[variations objectForKey:tagNum];
   if(value!=nil && [value isKindOfClass:[NSNumber class]])
    return value;
   return nil;
}

static long long O2FontAxisFixedValue(FT_Face face,FT_UInt index,FT_Var_Axis *axis,NSDictionary *variations) {
   NSNumber *value=O2FontLookupAxisNumber(face,index,axis,variations);
   return value!=nil ? llround([value doubleValue]*65536.0) : axis->def;
}

-(NSArray *)copyVariationAxes {
   FT_MM_Var *mm=NULL;
   CFMutableArrayRef result;

   pthread_mutex_lock(&_faceLock);
   if(!O2FontHasVariations(_face) || FT_Get_MM_Var(_face,&mm)!=0 || mm==NULL){
    pthread_mutex_unlock(&_faceLock);
    return nil;
   }
   result=CFArrayCreateMutable(NULL,mm->num_axis,&kCFTypeArrayCallBacks);
   {
    FT_UInt i;

    for(i=0;i<mm->num_axis;i++){
     FT_Var_Axis *axis=&mm->axis[i];
     CFMutableDictionaryRef entry=CFDictionaryCreateMutable(NULL,4,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
     CFStringRef name=O2FontAxisName(_face,i,axis);

     CFDictionarySetValue(entry,CFSTR("kCGFontVariationAxisName"),name);
     CFRelease(name);
     O2CFDictionarySetDouble(entry,CFSTR("kCGFontVariationAxisMinValue"),axis->minimum/65536.0);
     O2CFDictionarySetDouble(entry,CFSTR("kCGFontVariationAxisMaxValue"),axis->maximum/65536.0);
     O2CFDictionarySetDouble(entry,CFSTR("kCGFontVariationAxisDefaultValue"),axis->def/65536.0);
     CFArrayAppendValue(result,entry);
     CFRelease(entry);
    }
   }
   FT_Done_MM_Var(freeTypeLibrary,mm);
   pthread_mutex_unlock(&_faceLock);
   return (NSArray *)result;
}

-(NSDictionary *)copyVariations {
   FT_MM_Var *mm=NULL;
   CFMutableDictionaryRef result;

   pthread_mutex_lock(&_faceLock);
   if(!O2FontHasVariations(_face) || FT_Get_MM_Var(_face,&mm)!=0 || mm==NULL){
    pthread_mutex_unlock(&_faceLock);
    return nil;
   }
   result=CFDictionaryCreateMutable(NULL,mm->num_axis,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
   {
    FT_UInt i;

    for(i=0;i<mm->num_axis;i++){
     FT_Var_Axis *axis=&mm->axis[i];
     CFStringRef name=O2FontAxisName(_face,i,axis);
     NSNumber *value=O2FontLookupAxisNumber(_face,i,axis,_variations);

     O2CFDictionarySetDouble(result,name,value!=nil ? [value doubleValue] : axis->def/65536.0);
     CFRelease(name);
    }
   }
   FT_Done_MM_Var(freeTypeLibrary,mm);
   pthread_mutex_unlock(&_faceLock);
   return (NSDictionary *)result;
}

-(void)applyVariationCoordinates {
   FT_MM_Var *mm=NULL;
   FT_Fixed *coords;
   FT_UInt i;
   uint32_t hash=2166136261u;
   int *oldAdvances;

   pthread_mutex_lock(&_faceLock);
   if(!O2FontHasVariations(_face) || FT_Get_MM_Var(_face,&mm)!=0 || mm==NULL){
    pthread_mutex_unlock(&_faceLock);
    return;
   }
   coords=NSZoneMalloc(NULL,sizeof(FT_Fixed)*mm->num_axis);
   for(i=0;i<mm->num_axis;i++){
    FT_Var_Axis *axis=&mm->axis[i];
    NSNumber *value=O2FontLookupAxisNumber(_face,i,axis,_variations);

    coords[i]=value!=nil ? (FT_Fixed)llround([value doubleValue]*65536.0) : axis->def;
    if (coords[i] < axis->minimum)
        coords[i] = axis->minimum;
    if (coords[i] > axis->maximum)
        coords[i] = axis->maximum;
    uint32_t v=(uint32_t)coords[i];
    hash^=(v&0xffu); hash*=16777619u;
    hash^=((v>>8)&0xffu); hash*=16777619u;
    hash^=((v>>16)&0xffu); hash*=16777619u;
    hash^=((v>>24)&0xffu); hash*=16777619u;
   }
   FT_Set_Var_Design_Coordinates(_face,mm->num_axis,coords);
   _variationHash=hash;
   oldAdvances = __atomic_exchange_n(&_advances, NULL, __ATOMIC_ACQ_REL);
   if (oldAdvances != NULL)
       NSZoneFree(NULL, oldAdvances);
   NSZoneFree(NULL,coords);
   FT_Done_MM_Var(freeTypeLibrary,mm);
   pthread_mutex_unlock(&_faceLock);
}

- (void)applyNamedWeightIfVariable:(int)weightRank {
    FT_MM_Var *mm = NULL;
    CFStringRef wghtName = NULL;
    double clamped = (double)weightRank;

    pthread_mutex_lock(&_faceLock);
    if (O2FontHasVariations(_face) && FT_Get_MM_Var(_face, &mm) == 0 && mm != NULL) {
        FT_UInt i;
        for (i = 0; i < mm->num_axis; i++) {
            FT_Var_Axis *axis = &mm->axis[i];
            if (axis->tag == FT_MAKE_TAG('w', 'g', 'h', 't')) {
                double minVal = axis->minimum / 65536.0;
                double maxVal = axis->maximum / 65536.0;
                if (clamped < minVal)
                    clamped = minVal;
                if (clamped > maxVal)
                    clamped = maxVal;
                wghtName = O2FontAxisName(_face, i, axis);
                break;
            }
        }
        FT_Done_MM_Var(freeTypeLibrary, mm);
    }
    pthread_mutex_unlock(&_faceLock);

    if (wghtName != NULL) {
        NSDictionary *vars = [NSDictionary dictionaryWithObject:[NSNumber numberWithDouble:clamped]
                                                         forKey:(NSString *)wghtName];
        CFRelease(wghtName);
        [self setVariations:vars];
        [self applyVariationCoordinates];
    }
}

-(NSString *)copyPostScriptName {
   FT_MM_Var *mm=NULL;
   BOOL allDefault=YES;
   FT_UInt i;

   pthread_mutex_lock(&_faceLock);
   if (_variations == nil || !O2FontHasVariations(_face) || FT_Get_MM_Var(_face, &mm) != 0 ||
       mm == NULL) {
       pthread_mutex_unlock(&_faceLock);
       return [super copyPostScriptName];
   }

   for(i=0;i<mm->num_axis;i++){
    if(O2FontAxisFixedValue(_face,i,&mm->axis[i],_variations)!=mm->axis[i].def)
     allDefault=NO;
   }
   if(allDefault){
    FT_Done_MM_Var(freeTypeLibrary,mm);
    pthread_mutex_unlock(&_faceLock);
    return [_name copy];
   }
   for(i=0;i<mm->num_namedstyles;i++){
    FT_Var_Named_Style *style=&mm->namedstyle[i];
    BOOL matches=YES;
    FT_UInt j;

    for(j=0;j<mm->num_axis;j++){
     if(O2FontAxisFixedValue(_face,j,&mm->axis[j],_variations)!=style->coords[j]){
      matches=NO;
      break;
     }
    }
    if(matches){
     NSString *name=O2FontSfntName(_face,style->psid);
     if(name!=nil){
      FT_Done_MM_Var(freeTypeLibrary,mm);
      pthread_mutex_unlock(&_faceLock);
      return name;
     }
    }
   }
   {
    char buffer[1024];
    int used;
    const char *base=[_name UTF8String];

    used=snprintf(buffer,sizeof(buffer),"%s",base!=NULL ? base : "");
    for(i=0;i<mm->num_axis;i++){
     FT_Var_Axis *axis=&mm->axis[i];
     long long fixed=O2FontAxisFixedValue(_face,i,axis,_variations);
     char tag[5];

     tag[0]=(char)(axis->tag>>24); tag[1]=(char)(axis->tag>>16);
     tag[2]=(char)(axis->tag>>8); tag[3]=(char)axis->tag; tag[4]=0;
     if(used<0 || used>=(int)sizeof(buffer))
      break;
     used+=snprintf(buffer+used,sizeof(buffer)-used,"_%s",tag);
     if(fixed!=axis->def && used>=0 && used<(int)sizeof(buffer))
      used+=snprintf(buffer+used,sizeof(buffer)-used,"%llX",fixed);
    }
    FT_Done_MM_Var(freeTypeLibrary,mm);
    pthread_mutex_unlock(&_faceLock);
    return (NSString *)CFStringCreateWithCString(NULL,buffer,kCFStringEncodingUTF8);
   }
}

/* Host full name for variable fonts is the sfnt full name with the
   subfamily appended ("Inter Variable" + "Regular"); static fonts use the
   plain full name. */
-(NSString *)copyFullName {
    NSString *full;

    pthread_mutex_lock(&_faceLock);
    full = O2FontSfntName(_face, 4);
    if (full == nil) {
        pthread_mutex_unlock(&_faceLock);
        return [super copyFullName];
    }
   if(O2FontHasVariations(_face)){
    NSString *style=O2FontSfntName(_face,2);
    pthread_mutex_unlock(&_faceLock);

    if(style!=nil){
     const char *fullCString=[full UTF8String];
     const char *styleCString=[style UTF8String];
     char buffer[512];
     CFStringRef combined;

     snprintf(buffer,sizeof(buffer),"%s %s",fullCString!=NULL ? fullCString : "",styleCString!=NULL ? styleCString : "");
     combined=CFStringCreateWithCString(NULL,buffer,kCFStringEncodingUTF8);
     [full release];
     [style release];
     return (NSString *)combined;
    }
    return full;
   }
   pthread_mutex_unlock(&_faceLock);
   return full;
}

-(O2Font *)copyWithVariations:(NSDictionary *)variations {
   O2Font_freetype *copy;
   NSMutableDictionary *merged;

   if(!O2FontHasVariations(_face))
    return [self retain];
   copy=[[O2Font_freetype alloc] initWithDataProvider:_provider];
   merged=[NSMutableDictionary dictionary];
   if(_variations!=nil)
    [merged addEntriesFromDictionary:_variations];
   if(variations!=nil){
    NSEnumerator *keys=[variations keyEnumerator];
    id key;

    while((key=[keys nextObject])!=nil){
     if(![key isKindOfClass:[NSString class]] && ![key isKindOfClass:[NSNumber class]])
      continue;
     id val=[variations objectForKey:key];
     if(val!=nil && [val isKindOfClass:[NSNumber class]])
      [merged setObject:val forKey:key];
    }
   }
   {
    FT_MM_Var *mm=NULL;
    NSMutableDictionary *known=[NSMutableDictionary dictionary];

    pthread_mutex_lock(&_faceLock);
    if(FT_Get_MM_Var(_face,&mm)==0 && mm!=NULL){
     FT_UInt i;

     for(i=0;i<mm->num_axis;i++){
      CFStringRef name=O2FontAxisName(_face,i,&mm->axis[i]);
      NSNumber *value=O2FontLookupAxisNumber(_face,i,&mm->axis[i],merged);

      if(value!=nil)
       [known setObject:value forKey:(NSString *)name];
      CFRelease(name);
     }
     FT_Done_MM_Var(freeTypeLibrary,mm);
    }
    pthread_mutex_unlock(&_faceLock);
    [copy setVariations:known];
   }
   [copy applyVariationCoordinates];
   return copy;
}

-(NSArray *)copyTableTags {
   NSMutableArray *result=[NSMutableArray array];

   pthread_mutex_lock(&_faceLock);
   if (_face != NULL) {
       FT_ULong tag = 0, length = 0;
       FT_Int i = 0;

       while (FT_Sfnt_Table_Info(_face, i, &tag, &length) == 0) {
           [result addObject:[NSNumber numberWithUnsignedInt:(unsigned int)tag]];
           tag = 0;
           length = 0;
           i++;
       }
   }
   pthread_mutex_unlock(&_faceLock);
   return [result retain];
}

-(void)fetchAdvances {
   O2Glyph glyph;
   BOOL isColor;
   int *advances;

   pthread_mutex_lock(&_faceLock);
   if (__atomic_load_n(&_advances, __ATOMIC_ACQUIRE) != NULL || _face == NULL ||
       _numberOfGlyphs == 0) {
       pthread_mutex_unlock(&_faceLock);
       return;
   }
   isColor = FT_HAS_COLOR(_face) != 0;
   FT_Set_Char_Size(_face,0,(FT_F26Dot6)(_unitsPerEm*64),72,72);

   advances = NSZoneMalloc(NULL, sizeof(int) * _numberOfGlyphs);

   for(glyph=0;glyph<_numberOfGlyphs;glyph++){
    FT_Load_Glyph(_face, glyph, FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT);
    int adv=(int)llround(_face->glyph->advance.x/64.0);
    /* Color emoji fonts with hhea.numHMetrics==0 (e.g. EdenColorEmoji) report
       0 advance from FreeType despite 1.0em square glyphs; fall back to upem. */
    if(isColor && adv<=0 && _unitsPerEm>0)
     adv=(int)_unitsPerEm;
    advances[glyph] = adv;
   }
   __atomic_store_n(&_advances, advances, __ATOMIC_RELEASE);
   pthread_mutex_unlock(&_faceLock);
}

-(NSString *)copyGlyphNameForGlyph:(O2Glyph)glyph {
   char buffer[256];
   if (_face == NULL)
       return nil;
   pthread_mutex_lock(&_faceLock);
   int err=FT_Get_Glyph_Name(_face,glyph,buffer,sizeof(buffer));
   pthread_mutex_unlock(&_faceLock);
   if(err!=0)
    return nil;
   return (NSString *)CFStringCreateWithCString(NULL,buffer,kCFStringEncodingUTF8);
}

-(O2Glyph)glyphWithGlyphName:(NSString *)name {
    const char *utf8;
    O2Glyph g = 0;

    if (name == nil || _face == NULL)
        return 0;
    utf8 = [name UTF8String];
    if (utf8 == NULL)
        return 0;
    pthread_mutex_lock(&_faceLock);
    g = (O2Glyph)FT_Get_Name_Index(_face, (FT_String *)utf8);
    if (g == 0 && strcmp(utf8, ".notdef") != 0) {
        uint16_t code = O2FontUnicodeForGlyphName((CFStringRef)name);
        if (code != 0)
            g = (O2Glyph)FT_Get_Char_Index(_face, code);
    }
   pthread_mutex_unlock(&_faceLock);
   return g;
}

-(O2Glyph)glyphForUnicode:(uint16_t)code {
   pthread_mutex_lock(&_faceLock);
   O2Glyph g=FT_Get_Char_Index(_face,code);
   pthread_mutex_unlock(&_faceLock);
   return g;
}

-(O2Glyph)glyphForCodePoint:(uint32_t)code {
   pthread_mutex_lock(&_faceLock);
   O2Glyph g=FT_Get_Char_Index(_face,code);
   pthread_mutex_unlock(&_faceLock);
   return g;
}

-(CGRect)inkBoundsForGlyph:(O2Glyph)glyph {
   FT_Glyph_Metrics metrics;

   pthread_mutex_lock(&_faceLock);
   if(FT_Load_Glyph(_face,glyph,FT_LOAD_NO_SCALE)!=0){
    pthread_mutex_unlock(&_faceLock);
    return CGRectMake(0,0,0,0);
   }
   metrics=_face->glyph->metrics;
   pthread_mutex_unlock(&_faceLock);
   return CGRectMake(metrics.horiBearingX,metrics.horiBearingY-metrics.height,
     metrics.width,metrics.height);
}

typedef struct {
   O2MutablePathRef path;
   const O2AffineTransform *xform;
   BOOL hasContour;
} O2FontPathOutlineCtx;

static int O2FontOutlineMoveTo(const FT_Vector *to, void *user) {
   O2FontPathOutlineCtx *ctx = (O2FontPathOutlineCtx *)user;
   if (ctx->hasContour)
    O2PathCloseSubpath(ctx->path);
   O2PathMoveToPoint(ctx->path, ctx->xform, (O2Float)to->x, (O2Float)to->y);
   ctx->hasContour = YES;
   return 0;
}

static int O2FontOutlineLineTo(const FT_Vector *to, void *user) {
   O2FontPathOutlineCtx *ctx = (O2FontPathOutlineCtx *)user;
   O2PathAddLineToPoint(ctx->path, ctx->xform, (O2Float)to->x, (O2Float)to->y);
   return 0;
}

static int O2FontOutlineConicTo(const FT_Vector *control, const FT_Vector *to, void *user) {
   O2FontPathOutlineCtx *ctx = (O2FontPathOutlineCtx *)user;
   O2PathAddQuadCurveToPoint(ctx->path, ctx->xform,
     (O2Float)control->x, (O2Float)control->y,
     (O2Float)to->x, (O2Float)to->y);
   return 0;
}

static int O2FontOutlineCubicTo(const FT_Vector *control1, const FT_Vector *control2,
  const FT_Vector *to, void *user) {
   O2FontPathOutlineCtx *ctx = (O2FontPathOutlineCtx *)user;
   O2PathAddCurveToPoint(ctx->path, ctx->xform,
     (O2Float)control1->x, (O2Float)control1->y,
     (O2Float)control2->x, (O2Float)control2->y,
     (O2Float)to->x, (O2Float)to->y);
   return 0;
}

static const FT_Outline_Funcs O2FontPathOutlineFuncs = {
   O2FontOutlineMoveTo,
   O2FontOutlineLineTo,
   O2FontOutlineConicTo,
   O2FontOutlineCubicTo,
   0, 0
};

-(O2PathRef)createPathForGlyph:(O2Glyph)glyph transform:(const O2AffineTransform *)xform {
   if (_face == NULL)
    return NULL;

   pthread_mutex_lock(&_faceLock);
   if ((FT_Long)glyph >= _face->num_glyphs) {
    pthread_mutex_unlock(&_faceLock);
    return NULL;
   }
   if (FT_Load_Glyph(_face, glyph, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) != 0) {
    pthread_mutex_unlock(&_faceLock);
    return NULL;
   }
   if (_face->glyph->format != FT_GLYPH_FORMAT_OUTLINE ||
       _face->glyph->outline.n_contours <= 0 ||
       _face->glyph->outline.n_points <= 0) {
    pthread_mutex_unlock(&_faceLock);
    return NULL;
   }

   O2FontPathOutlineCtx ctx;
   ctx.path = O2PathCreateMutable();
   ctx.xform = xform;
   ctx.hasContour = NO;
   if (ctx.path == NULL) {
    pthread_mutex_unlock(&_faceLock);
    return NULL;
   }

   FT_Error err = FT_Outline_Decompose(&_face->glyph->outline, &O2FontPathOutlineFuncs, &ctx);
   pthread_mutex_unlock(&_faceLock);

   if (err != 0 || !ctx.hasContour) {
    O2PathRelease(ctx.path);
    return NULL;
   }
   O2PathCloseSubpath(ctx.path);
   O2PathRef result = O2PathCreateCopy(ctx.path);
   O2PathRelease(ctx.path);
   return result;
}

-(void)getGlyphsForCodePoints:(uint16_t *)codes:(O2Glyph *)glyphs:(int)length {
   int i;

   pthread_mutex_lock(&_faceLock);
   for(i=0;i<length;i++)
    glyphs[i]=FT_Get_Char_Index(_face,codes[i]);
   pthread_mutex_unlock(&_faceLock);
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
    static pthread_mutex_t sPathsLock = PTHREAD_MUTEX_INITIALIZER;
    static NSArray *paths = nil;

    pthread_mutex_lock(&sPathsLock);
    if (paths == nil) {
        NSMutableArray *result = [NSMutableArray array];
        const char *directories[] = {"/System/Library/Fonts", "/System/Library/Fonts/TTF",
                                     "/Library/Fonts", NULL};
        int d;

        for (d = 0; directories[d] != NULL; d++) {
            DIR *dir = opendir(directories[d]);
            struct dirent *entry;

            if (dir == NULL)
                continue;

            while ((entry = readdir(dir)) != NULL) {
                const char *extension = strrchr(entry->d_name, '.');

                if (extension == NULL)
                    continue;
                if (strcasecmp(extension, ".ttf") != 0 && strcasecmp(extension, ".otf") != 0 &&
                    strcasecmp(extension, ".ttc") != 0)
                    continue;
                [result
                    addObject:[NSString stringWithFormat:@"%s/%s", directories[d], entry->d_name]];
            }
            closedir(dir);
        }
        [result sortUsingSelector:@selector(compare:)];
        paths = [result copy];
    }
    pthread_mutex_unlock(&sPathsLock);
    return paths;
}

static NSString *O2FontNormalizedName(NSString *name) {
    if (name == nil)
        return @"";
    name = [name lowercaseString];
    name = [name stringByReplacingOccurrencesOfString:@" " withString:@""];
    name = [name stringByReplacingOccurrencesOfString:@"-" withString:@""];
    name = [name stringByReplacingOccurrencesOfString:@"_" withString:@""];
    return name;
}

static NSString *O2FontFamilyAlias(NSString *normalized) {
   if([normalized hasPrefix:@"helvetica"] || [normalized hasPrefix:@"arial"] ||
      [normalized hasPrefix:@"roboto"] || [normalized hasPrefix:@"googlesans"] ||
      [normalized hasPrefix:@"nimbussans"] || [normalized hasPrefix:@"liberationsans"])
    return @"liberationsans";
   if([normalized hasPrefix:@"newyork"] || [normalized hasPrefix:@"uiserif"] ||
      [normalized hasPrefix:@"sourceserif"])
    return @"sourceserif4";
   if([normalized hasPrefix:@"times"] || [normalized hasPrefix:@"georgia"] ||
      [normalized hasPrefix:@"nimbusroman"] || [normalized hasPrefix:@"liberationserif"] ||
      [normalized isEqualToString:@"serif"])
    return @"liberationserif";
   if([normalized hasPrefix:@"courier"] || [normalized hasPrefix:@"nimbusmono"] ||
      [normalized hasPrefix:@"liberationmono"])
    return @"liberationmono";
   if([normalized hasPrefix:@"menlo"] || [normalized hasPrefix:@"monaco"])
    return @"dejavusansmono";
   if([normalized hasPrefix:@".applesystemuifontmonospaced"] ||
      [normalized hasPrefix:@"sfmono"] || [normalized hasPrefix:@"andalemono"] ||
      [normalized hasPrefix:@"uimonospace"] || [normalized isEqualToString:@"monospace"] ||
      [normalized hasPrefix:@"jetbrainsmono"])
    return @"jetbrainsmono";
   if([normalized hasPrefix:@"applecoloremoji"] || [normalized hasPrefix:@"edencoloremoji"] ||
      [normalized hasPrefix:@"notocoloremoji"] || [normalized hasPrefix:@"notocolrv1"] ||
      [normalized isEqualToString:@"emoji"])
    return @"notocolrv1";
   if([normalized hasPrefix:@"dejavusansmono"])
    return @"dejavusansmono";
   if([normalized hasPrefix:@"dejavusans"])
    return @"dejavusans";
   if([normalized hasPrefix:@"notosanssymbols"])
    return @"notosanssymbols2";
   if([normalized hasPrefix:@"kohinoordevanagari"] || [normalized hasPrefix:@"devanagarisangammn"] ||
      [normalized hasPrefix:@"devanagarimt"])
    return @"notosansdevanagari";
   if([normalized hasPrefix:@"kohinoorbangla"] || [normalized hasPrefix:@"banglasangammn"] ||
      [normalized hasPrefix:@"banglamn"])
    return @"notosansbengali";
   if([normalized hasPrefix:@"kohinoortelugu"] || [normalized hasPrefix:@"telugusangammn"] ||
      [normalized hasPrefix:@"telugumn"])
    return @"notosanstelugu";
   if([normalized hasPrefix:@"tamilsangammn"] || [normalized hasPrefix:@"tamilmn"] ||
      [normalized hasPrefix:@"inaimathi"])
    return @"notosanstamil";
   if([normalized hasPrefix:@"kohinoorgujarati"] || [normalized hasPrefix:@"gujaratisangammn"] ||
      [normalized hasPrefix:@"gujaratimt"])
    return @"notosansgujarati";
   if([normalized hasPrefix:@"kannadasangammn"] || [normalized hasPrefix:@"kannadamn"])
    return @"notosanskannada";
   if([normalized hasPrefix:@"malayalamsangammn"] || [normalized hasPrefix:@"malayalammn"])
    return @"notosansmalayalam";
   if([normalized hasPrefix:@"gurmukhisangammn"] || [normalized hasPrefix:@"gurmukhimn"] ||
      [normalized hasPrefix:@"gurmukhimt"])
    return @"notosansgurmukhi";
   if ([normalized hasPrefix:@".applesystemuifont"] || [normalized hasPrefix:@".sfns"] ||
       [normalized hasPrefix:@".sfui"] || [normalized hasPrefix:@"sfpro"] ||
       [normalized hasPrefix:@"sfcompact"] || [normalized hasPrefix:@"sanfrancisco"] ||
       [normalized hasPrefix:@"lucidagrande"] || [normalized hasPrefix:@"geneva"] ||
       [normalized hasPrefix:@"systemui"] || [normalized hasPrefix:@"systemfont"] ||
       [normalized isEqualToString:@"system"] || [normalized hasPrefix:@"uisansserif"] ||
       [normalized isEqualToString:@"sansserif"] || [normalized hasPrefix:@"inter"])
       return @"inter";
   return normalized;
}

static int O2FontWeightRank(NSString *normalized) {
    if ([normalized rangeOfString:@"thin"].location != NSNotFound ||
        [normalized rangeOfString:@"hairline"].location != NSNotFound)
        return 100;
    if ([normalized rangeOfString:@"extralight"].location != NSNotFound ||
        [normalized rangeOfString:@"ultralight"].location != NSNotFound)
        return 200;
    if ([normalized rangeOfString:@"light"].location != NSNotFound)
        return 300;
    if ([normalized rangeOfString:@"medium"].location != NSNotFound)
        return 500;
    if ([normalized rangeOfString:@"semibold"].location != NSNotFound ||
        [normalized rangeOfString:@"demibold"].location != NSNotFound)
        return 600;
    if ([normalized rangeOfString:@"extrabold"].location != NSNotFound ||
        [normalized rangeOfString:@"ultrabold"].location != NSNotFound)
        return 800;
    if ([normalized rangeOfString:@"black"].location != NSNotFound ||
        [normalized rangeOfString:@"heavy"].location != NSNotFound)
        return 900;
    if ([normalized rangeOfString:@"bold"].location != NSNotFound)
        return 700;
    return 400;
}

static BOOL O2FontBaseIsVariable(NSString *base) {
    return [base rangeOfString:@"variable"].location != NSNotFound ||
           [base rangeOfString:@"[wght]"].location != NSNotFound ||
           [base rangeOfString:@"wght]"].location != NSNotFound;
}

static NSString *O2FontPathForName(NSString *name) {
   NSArray *candidates=O2FontCandidatePaths();
   NSString *wanted=O2FontNormalizedName(name);
   NSString *alias=O2FontFamilyAlias(wanted);
   int wantedWeight=O2FontWeightRank(wanted);
   BOOL wantedItalic=[wanted rangeOfString:@"italic"].location!=NSNotFound || [wanted rangeOfString:@"oblique"].location!=NSNotFound;
   BOOL wantedDisplay=[wanted rangeOfString:@"display"].location!=NSNotFound;
   NSString *best=nil;
   int bestScore=-1;
   NSUInteger i,count=[candidates count];

   for(i=0;i<count;i++){
    NSString *path=[candidates objectAtIndex:i];
    NSString *base=O2FontNormalizedName([[path lastPathComponent] stringByDeletingPathExtension]);
    int baseWeight=O2FontWeightRank(base);
    BOOL isVariable = O2FontBaseIsVariable(base);
    BOOL italic=[base rangeOfString:@"italic"].location!=NSNotFound || [base rangeOfString:@"oblique"].location!=NSNotFound;
    BOOL display=[base rangeOfString:@"display"].location!=NSNotFound;
    int score=-1;

    if([base isEqualToString:wanted])
     score=200;
    else if([base hasPrefix:alias])
     score=100;
    else if([alias hasPrefix:base] && [base length]>3)
     score=80;

    if(score>=0){
        if (isVariable) {
            /* Variable fonts satisfy any requested wght coordinate via FT_Set_Var_Design_Coordinates. */
            score += 30;
        } else {
            int diff = abs(baseWeight - wantedWeight);
            if (diff == 0)
                score += 30;
            else
                score += MAX(0, 20 - (diff / 50));
        }
     if(italic==wantedItalic)
         score += 40;
     if(display==wantedDisplay)
      score+=8;
     if(wantedWeight==400 && [base rangeOfString:@"regular"].location!=NSNotFound)
      score+=2;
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
     NSString *preferredAlias = O2FontFamilyAlias(preferredName);
     NSUInteger j;

     for(j=0;j<count;j++){
      NSString *path=[candidates objectAtIndex:j];
      NSString *base=O2FontNormalizedName([[path lastPathComponent] stringByDeletingPathExtension]);

      if ([base isEqualToString:preferredName] || [base hasPrefix:preferredAlias]) {
          best = path;
          break;
      }
     }
    }
   }
   if(best==nil && count>0){
    for(i=0;i<count;i++){
     NSString *path=[candidates objectAtIndex:i];
     NSString *base=O2FontNormalizedName([[path lastPathComponent] stringByDeletingPathExtension]);
     if([base isEqualToString:@"intervariable"] || [base isEqualToString:@"liberationsansregular"]){
      best=path;
      break;
     }
    }
    if(best==nil)
     best=[candidates objectAtIndex:0];
   }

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
   if (font != nil && name != nil) {
       NSString *wanted = O2FontNormalizedName(name);
       [font applyNamedWeightIfVariable:O2FontWeightRank(wanted)];
   }
   return font;
}

O2FontRef O2FontCreateWithDataProvider_platform(O2DataProviderRef provider) {
   return [[O2Font_freetype alloc] initWithDataProvider:provider];
}

#endif
