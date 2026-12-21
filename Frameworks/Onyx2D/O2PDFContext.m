/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2PDFContext.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFPage.h>
#import <Onyx2D/O2PDFContext.h>
#import <Onyx2D/O2PDFxref.h>
#import <Onyx2D/O2PDFxrefEntry.h>
#import <Onyx2D/O2PDFObject_R.h>
#import <Onyx2D/O2PDFObject_Name.h>
#import <Onyx2D/O2PDFStream.h>
#import <Onyx2D/O2PDFString.h>
#import <Onyx2D/O2Shading+PDF.h>
#import <Onyx2D/O2Image+PDF.h>
#import <Onyx2D/O2Font+PDF.h>
#import <Onyx2D/O2MutablePath.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2ColorSpace+PDF.h>
#import <Onyx2D/O2GraphicsState.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSPathUtilities.h>
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2ClipState.h>
#import <Onyx2D/O2ClipPhase.h>
#import <Onyx2D/O2DataConsumer.h>
#import <CommonCrypto/CommonDigest.h>
#import <CommonCrypto/CommonCryptor.h>
#include <stdlib.h>

const NSString *kO2PDFContextTitle=@"kO2PDFContextTitle";

static const unsigned char O2PDFPasswordPadding[32]={
 0x28,0xBF,0x4E,0x5E,0x4E,0x75,0x8A,0x41,0x64,0x00,0x4E,0x56,0xFF,0xFA,0x01,0x08,
 0x2E,0x2E,0x00,0xB6,0xD0,0x68,0x3E,0x80,0x2F,0x0C,0xA9,0xFE,0x64,0x53,0x69,0x7A};

static void O2PDFMD5(const void *bytes,unsigned length,unsigned char digest[16]) {
   CC_MD5(bytes,(CC_LONG)length,digest);
}

static void O2PDFRC4(const unsigned char *key,unsigned keyLength,const unsigned char *input,unsigned char *output,unsigned length) {
   unsigned char state[256];
   unsigned i,j=0;

   for(i=0;i<256;i++)
    state[i]=(unsigned char)i;
   for(i=0;i<256;i++){
    unsigned char t;

    j=(j+state[i]+key[i%keyLength])&0xFF;
    t=state[i]; state[i]=state[j]; state[j]=t;
   }
   i=0; j=0;
   for(unsigned k=0;k<length;k++){
    unsigned char t;

    i=(i+1)&0xFF;
    j=(j+state[i])&0xFF;
    t=state[i]; state[i]=state[j]; state[j]=t;
    output[k]=input[k]^state[(state[i]+state[j])&0xFF];
   }
}

static NSData *O2PDFPadPassword(NSString *password) {
   const char *utf8=password?[password UTF8String]:"";
   unsigned length=(unsigned)strlen(utf8);
   unsigned char buffer[32];

   if(length>32)
    length=32;
   memcpy(buffer,utf8,length);
   memcpy(buffer+length,O2PDFPasswordPadding,32-length);
   return [NSData dataWithBytes:buffer length:32];
}

static NSData *O2PDFComputeOwnerValue(NSData *owner,NSData *user,unsigned keyLength) {
   unsigned char digest[16];
   unsigned char key[16];
   unsigned char value[32];

   O2PDFMD5([owner bytes],[owner length],digest);
   for(int i=0;i<50;i++)
    O2PDFMD5(digest,keyLength,digest);
   memcpy(key,digest,keyLength);
   O2PDFRC4(key,keyLength,[user bytes],value,32);
   for(int i=1;i<=19;i++){
    unsigned char round[16];

    for(unsigned k=0;k<keyLength;k++)
     round[k]=key[k]^i;
    O2PDFRC4(round,keyLength,value,value,32);
   }
   return [NSData dataWithBytes:value length:32];
}

static NSData *O2PDFComputeKey(NSData *user,NSData *ownerValue,int permission,NSData *id,unsigned keyLength) {
   NSMutableData *material=[NSMutableData data];
   unsigned char digest[16];
   unsigned char p[4];

   p[0]=(unsigned char)(permission&0xFF);
   p[1]=(unsigned char)((permission>>8)&0xFF);
   p[2]=(unsigned char)((permission>>16)&0xFF);
   p[3]=(unsigned char)((permission>>24)&0xFF);

   [material appendData:user];
   [material appendData:ownerValue];
   [material appendBytes:p length:4];
   [material appendData:id];
   O2PDFMD5([material bytes],[material length],digest);
   for(int i=0;i<50;i++)
    O2PDFMD5(digest,keyLength,digest);
   return [NSData dataWithBytes:digest length:keyLength];
}

static NSData *O2PDFComputeUserValue(NSData *key,NSData *id) {
   unsigned char digest[16];
   unsigned char value[32];
   unsigned char material[32+16];

   memcpy(material,O2PDFPasswordPadding,32);
   memcpy(material+32,[id bytes],[id length]);
   O2PDFMD5(material,32+(unsigned)[id length],digest);
   O2PDFRC4([key bytes],[key length],digest,value,16);
   for(int i=1;i<=19;i++){
    unsigned char round[16];

    for(unsigned k=0;k<[key length];k++)
     round[k]=((const unsigned char *)[key bytes])[k]^i;
    O2PDFRC4(round,[key length],value,value,16);
   }
   memset(value+16,0,16);
   return [NSData dataWithBytes:value length:32];
}

static NSData *O2PDFObjectKey(NSData *key,unsigned number,unsigned generation,BOOL aes) {
   unsigned char material[16+5+4];
   unsigned char digest[16];
   unsigned length=(unsigned)[key length];
   unsigned objectKeyLength=length+5;

   memcpy(material,[key bytes],length);
   material[length+0]=(unsigned char)(number&0xFF);
   material[length+1]=(unsigned char)((number>>8)&0xFF);
   material[length+2]=(unsigned char)((number>>16)&0xFF);
   material[length+3]=(unsigned char)(generation&0xFF);
   material[length+4]=(unsigned char)((generation>>8)&0xFF);
   if(aes){
    memcpy(material+length+5,"sAlT",4);
    length+=4;
   }
   O2PDFMD5(material,length+5,digest);
   if(objectKeyLength>16)
    objectKeyLength=16;
   return [NSData dataWithBytes:digest length:objectKeyLength];
}

@interface O2PDFContext ()
-(NSData *)encryptedData:(NSData *)data;
-(void)appendHexStringWithBytes:(const void *)bytes length:(unsigned)length;
@end

@implementation O2PDFContext

-(void)clipToState:(O2ClipState *)clipState
{
}

-initWithConsumer:(O2DataConsumer *)consumer mediaBox:(const O2Rect *)mediaBox auxiliaryInfo:(NSDictionary *)auxiliaryInfo {
   [super init];

   _dataConsumer=[consumer retain];
   _fontCache=[NSMutableDictionary new];
   _objectToRef=NSCreateMapTable(NSObjectMapKeyCallBacks,NSObjectMapValueCallBacks,0);
   _indirectObjects=[NSMutableArray new];
   _indirectEntries=[NSMutableArray new];
   _nextNumber=1;
   _xref=[[O2PDFxref alloc] initWithData:nil];
   [_xref setTrailer:[O2PDFDictionary pdfDictionary]];

   [self appendCString:"%PDF-1.7\n%\xE2\xE3\xCF\xD3\n"];

   _info=[[O2PDFDictionary pdfDictionary] retain];
   [_info setObjectForKey:"Author" value:[O2PDFString pdfObjectWithString:NSFullUserName()]];
   [_info setObjectForKey:"Creator" value:[O2PDFString pdfObjectWithString:[[NSProcessInfo processInfo] processName]]];
   [_info setObjectForKey:"Producer" value:[O2PDFString pdfObjectWithCString:"THE COCOTRON http://www.cocotron.org O2PDFContext"]];
   [[_xref trailer] setObjectForKey:"Info" value:_info];

   _catalog=[[O2PDFDictionary pdfDictionary] retain];
   [[_xref trailer] setObjectForKey:"Root" value:_catalog];

   _pages=[[O2PDFDictionary pdfDictionary] retain];
   [_catalog setNameForKey:"Type" value:"Catalog"];
   [_catalog setObjectForKey:"Pages" value:_pages];
   [_pages setIntegerForKey:"Count" value:0];

   _kids=[[O2PDFArray pdfArray] retain];
   [_pages setNameForKey:"Type" value:"Pages"];
   [_pages setObjectForKey:"Kids" value:_kids];

   _page=nil;
   _categoryToNext=[NSMutableDictionary new];
   _contentStreamStack=[NSMutableArray new];
   _metadata=nil;
   _pageRef=nil;
   _tagStack=nil;
   _tagMCIDs=nil;
   _tagPageRefs=nil;
   _parentTree=nil;
   _idTree=nil;
   _dests=nil;
   _encryptDictionary=nil;
   _encryptKey=nil;
   _encryptAES=NO;
   _currentObjectNumber=0;
   _currentGeneration=0;
   _nextMCID=1;
   if(mediaBox!=NULL)
    _mediaBox=*mediaBox;
   else
    _mediaBox=O2RectMake(0,0,612,792);

   NSString *title=[auxiliaryInfo objectForKey:kO2PDFContextTitle];

   if(title==nil)
    title=@"Untitled";

   [_info setObjectForKey:"Title" value:[O2PDFString pdfObjectWithString:title]];

   [self referenceForObject:_catalog];
   [self referenceForObject:_info];

   return self;
}

-(void)dealloc {
   [_dataConsumer release];
   [_fontCache release];
   NSFreeMapTable(_objectToRef);
   [_indirectObjects release];
   [_indirectEntries release];
   [_xref release];
   [_info release];
   [_catalog release];
   [_pages release];
   [_kids release];
   [_page release];
   [_categoryToNext release];
   [_textStateStack release];
   [_contentStreamStack release];
   [_metadata release];
   [_structureTreeRoot release];
   [_pageRef release];
   [_tagStack release];
   [_tagMCIDs release];
   [_tagPageRefs release];
   [_parentTree release];
   [_idTree release];
   [_dests release];
   [_encryptDictionary release];
   [_encryptKey release];
   [super dealloc];
}

-(unsigned)length {
    return _length;
}

-(O2Rect)mediaBox {
   return _mediaBox;
}

-(void)setInfoString:(NSString *)value forKey:(const char *)key {
   if(value==nil)
    return;
   [_info setObjectForKey:key value:[O2PDFString pdfObjectWithString:value]];
}

-(void)setCatalogObject:(O2PDFObject *)object forKey:(const char *)key {
   if(object==nil)
    return;
   [_catalog setObjectForKey:key value:object];
}

-(void)setPageObject:(O2PDFObject *)object forKey:(const char *)key {
   if(_page==nil || object==nil)
    return;
   [_page setObjectForKey:key value:object];
}

-(void)setStructureTreeObject:(O2PDFObject *)object forKey:(const char *)key {
   if(object==nil)
    return;
   if(_structureTreeRoot==nil){
    _structureTreeRoot=[[O2PDFDictionary pdfDictionary] retain];
    [_structureTreeRoot setNameForKey:"Type" value:"StructTreeRoot"];
    [_catalog setObjectForKey:"StructTreeRoot" value:[self referenceForObject:_structureTreeRoot]];
   }
   [_structureTreeRoot setObjectForKey:key value:object];
}

-(void)setPageTagStructureTree:(NSDictionary *)tree {
   // kept for pages authored from a prebuilt tree; the tagged-content path
   // (beginTag) builds the same structure incrementally
   if(tree==nil)
    return;
   if(_structureTreeRoot==nil){
    _structureTreeRoot=[[O2PDFDictionary pdfDictionary] retain];
    [_structureTreeRoot setNameForKey:"Type" value:"StructTreeRoot"];
    [_catalog setObjectForKey:"StructTreeRoot" value:[self referenceForObject:_structureTreeRoot]];
   }
}

-(void)beginTagWithName:(const char *)name properties:(NSDictionary *)properties {
   if(_structureTreeRoot==nil){
    O2PDFDictionary *markInfo=[O2PDFDictionary pdfDictionary];

    [markInfo setBooleanForKey:"Marked" value:YES];
    [_catalog setObjectForKey:"MarkInfo" value:markInfo];

    _structureTreeRoot=[[O2PDFDictionary pdfDictionary] retain];
    [_structureTreeRoot setNameForKey:"Type" value:"StructTreeRoot"];
    [_catalog setObjectForKey:"StructTreeRoot" value:[self referenceForObject:_structureTreeRoot]];

    O2PDFDictionary *rootElement=[O2PDFDictionary pdfDictionary];

    [rootElement setNameForKey:"Type" value:"StructElem"];
    [rootElement setNameForKey:"S" value:"Document"];
    [rootElement setObjectForKey:"P" value:[self referenceForObject:_structureTreeRoot]];
    [_structureTreeRoot setObjectForKey:"K" value:[self referenceForObject:rootElement]];

    _tagStack=[[NSMutableArray alloc] init];
    _tagMCIDs=[[NSMutableArray alloc] init];
    _tagPageRefs=[[NSMutableArray alloc] init];
    [_tagStack addObject:rootElement];
   }

   unsigned mcid=_nextMCID++;

   [self contentWithFormat:@"/P << /MCID %u >> BDC ",mcid];

   O2PDFDictionary *element=[O2PDFDictionary pdfDictionary];
   O2PDFDictionary *parent=[_tagStack lastObject];

   [element setNameForKey:"Type" value:"StructElem"];
   [element setNameForKey:"S" value:name];
   [element setObjectForKey:"P" value:[self referenceForObject:parent]];

   for(NSString *key in properties){
    NSString *value=[properties objectForKey:key];

    [element setObjectForKey:[key UTF8String] value:[O2PDFString pdfObjectWithString:value]];
   }

   O2PDFObject *elementRef=[self referenceForObject:element];
   O2PDFObject *existing=NULL;

   if([parent getObjectForKey:"K" value:&existing]){
    if([existing isKindOfClass:[O2PDFArray class]])
     [(O2PDFArray *)existing addObject:elementRef];
    else {
     O2PDFArray *children=[O2PDFArray pdfArray];

     [children addObject:elementRef];
     [parent setObjectForKey:"K" value:children];
    }
   }
   else {
    O2PDFArray *children=[O2PDFArray pdfArray];

    [children addObject:elementRef];
    [parent setObjectForKey:"K" value:children];
   }

   [_tagStack addObject:element];
   [_tagMCIDs addObject:[NSNumber numberWithUnsignedInt:mcid]];
   [_tagPageRefs addObject:(_pageRef!=nil)?(id)_pageRef:(id)[NSNull null]];
}

-(void)endTag {
   if([_tagStack count]<=1)
    return;

   O2PDFDictionary *element=[_tagStack lastObject];
   NSNumber *mcid=[_tagMCIDs lastObject];
   id pageRef=[_tagPageRefs lastObject];

   O2PDFObject *existing=NULL;

   if(![element getObjectForKey:"K" value:&existing]){
    [element setIntegerForKey:"K" value:[mcid unsignedIntValue]];
    if(pageRef!=[NSNull null])
     [element setObjectForKey:"Pg" value:pageRef];
   }

   [_tagStack removeLastObject];
   [_tagMCIDs removeLastObject];
   [_tagPageRefs removeLastObject];

   [self contentWithString:@"EMC "];
}

static O2PDFArray *rectArrayForAnnotation(O2Rect rect) {
   O2PDFInteger values[4]={(O2PDFInteger)rect.origin.x,(O2PDFInteger)rect.origin.y,
    (O2PDFInteger)(rect.origin.x+rect.size.width),(O2PDFInteger)(rect.origin.y+rect.size.height)};

   return [O2PDFArray pdfArrayWithIntegers:values count:4];
}

-(void)addAnnotation:(O2PDFDictionary *)annotation {
   O2PDFArray *annots=nil;

   if(_page==nil)
    return;
   if(![_page getArrayForKey:"Annots" value:&annots]){
    annots=[O2PDFArray pdfArray];
    [_page setObjectForKey:"Annots" value:annots];
   }
   [annots addObject:[self referenceForObject:annotation]];
}

-(void)setURLForRect:(O2Rect)rect URLString:(NSString *)string {
   O2PDFDictionary *action=[O2PDFDictionary pdfDictionary];
   O2PDFDictionary *annotation=[O2PDFDictionary pdfDictionary];

   [action setNameForKey:"Type" value:"Action"];
   [action setNameForKey:"S" value:"URI"];
   [action setObjectForKey:"URI" value:[O2PDFString pdfObjectWithString:string]];

   [annotation setObjectForKey:"A" value:[self referenceForObject:action]];
   [annotation setObjectForKey:"Border" value:[O2PDFArray pdfArrayWithIntegers:(O2PDFInteger[]){0,0,0} count:3]];
   [annotation setNameForKey:"Type" value:"Annot"];
   [annotation setNameForKey:"Subtype" value:"Link"];
   [annotation setObjectForKey:"Rect" value:rectArrayForAnnotation(rect)];
   [self addAnnotation:annotation];
}

-(O2PDFArray *)destinationArrayAtPoint:(O2Point)point {
   O2PDFArray *array=[O2PDFArray pdfArray];

   if(_pageRef==nil)
    return nil;
   [array addObject:_pageRef];
   [array addObject:[O2PDFObject_Name pdfObjectWithCString:"XYZ"]];
   [array addInteger:(O2PDFInteger)point.x];
   [array addInteger:(O2PDFInteger)point.y];
   [array addInteger:0];

   return array;
}

-(void)addNamedDestination:(O2PDFArray *)destination forName:(NSString *)name {
   if(_dests==nil){
    _dests=[[O2PDFDictionary pdfDictionary] retain];
    [_catalog setObjectForKey:"Dests" value:[self referenceForObject:_dests]];
   }
   [_dests setObjectForKey:[name UTF8String] value:destination];
}

-(void)setDestinationForRect:(O2Rect)rect forName:(NSString *)name {
   O2PDFArray *destination=[self destinationArrayAtPoint:rect.origin];
   O2PDFDictionary *annotation=[O2PDFDictionary pdfDictionary];

   if(destination==nil)
    return;
   [self addNamedDestination:destination forName:name];
   [annotation setObjectForKey:"Dest" value:destination];
   [annotation setObjectForKey:"Border" value:[O2PDFArray pdfArrayWithIntegers:(O2PDFInteger[]){0,0,0} count:3]];
   [annotation setNameForKey:"Type" value:"Annot"];
   [annotation setNameForKey:"Subtype" value:"Link"];
   [annotation setObjectForKey:"Rect" value:rectArrayForAnnotation(rect)];
   [self addAnnotation:annotation];
}

-(void)addDestinationAtPoint:(O2Point)point forName:(NSString *)name {
   O2PDFArray *destination=[self destinationArrayAtPoint:point];

   if(destination!=nil)
    [self addNamedDestination:destination forName:name];
}

-(void)setDocumentMetadata:(NSData *)data {
   [data retain];
   [_metadata release];
   _metadata=data;
}

-(BOOL)isBitmapContext
{
    return NO;
}

-(void)appendBytes:(const void *)ptr length:(unsigned)length {
    _length += length;
    O2DataConsumerPutBytes(_dataConsumer, ptr, length);
}

-(void)appendData:(NSData *)data {
    [self appendBytes:[data bytes] length:[data length]];
}

-(void)appendCString:(const char *)cString {
    [self appendBytes:cString length:strlen(cString)];
}

-(void)appendString:(NSString *)string {
   NSData *data=[string dataUsingEncoding:NSASCIIStringEncoding];
   [self appendData:data];
}

-(void)appendFormat:(NSString *)format,... {
   NSString *string;
   va_list   arguments;

   va_start(arguments,format);

   string=[[NSString alloc] initWithFormat:format arguments:arguments];
   [self appendString:string];
   [string release];

   va_end(arguments);
}

-(void)appendPDFStringWithBytes:(const void *)bytesV length:(unsigned)length toObject:(id)data {
   const unsigned char *bytes=bytesV;
   BOOL hex=NO;
   int  i;

   for(i=0;i<length;i++)
    if(bytes[i]<' ' || bytes[i]>=127 || bytes[i]=='(' || bytes[i]==')'){
     hex=YES;
     break;
    }

   if(hex){
    const char *hex="0123456789abcdef";
    int         i,bufCount,bufSize=256;
    char        buf[bufSize];

    [data appendBytes:"<" length:1];
    bufCount=0;
    for(i=0;i<length;i++){
     buf[bufCount++]=hex[bytes[i]>>4];
     buf[bufCount++]=hex[bytes[i]&0xF];

     if(bufCount==bufSize){
      [data appendBytes:buf length:bufCount];
      bufCount=0;
     }
    }
    [data appendBytes:buf length:bufCount];
    [data appendBytes:"> " length:2];
   }
   else {
    [data appendBytes:"(" length:1];
    [data appendBytes:bytes length:length];
    [data appendBytes:") " length:2];
   }
}

-(void)appendPDFStringWithBytes:(const void *)bytes length:(unsigned)length {
   if(_encryptKey!=nil){
    NSData *plain=[NSData dataWithBytes:bytes length:length];
    NSData *cipher=[self encryptedData:plain];
    [self appendHexStringWithBytes:[cipher bytes] length:(unsigned)[cipher length]];
    return;
   }
   [self appendPDFStringWithBytes:bytes length:length toObject:self];
}

-(void)appendPlainPDFStringWithBytes:(const void *)bytes length:(unsigned)length {
   [self appendPDFStringWithBytes:bytes length:length toObject:self];
}

-(void)appendHexStringWithBytes:(const void *)bytesV length:(unsigned)length {
   const unsigned char *bytes=bytesV;
   const char *hex="0123456789abcdef";

   [self appendBytes:"<" length:1];
   for(unsigned i=0;i<length;i++){
    char pair[2]={ hex[bytes[i]>>4], hex[bytes[i]&0xF] };

    [self appendBytes:pair length:2];
   }
   [self appendBytes:"> " length:2];
}

-(void)setCurrentObjectNumber:(unsigned)number generation:(unsigned)generation {
   _currentObjectNumber=number;
   _currentGeneration=generation;
}

-(NSData *)encryptedData:(NSData *)data {
   NSData *objectKey=O2PDFObjectKey(_encryptKey,_currentObjectNumber,_currentGeneration,_encryptAES);

   if(!_encryptAES){
    NSMutableData *result=[NSMutableData dataWithLength:[data length]];

    O2PDFRC4([objectKey bytes],[objectKey length],[data bytes],[result mutableBytes],(unsigned)[data length]);
    return result;
   }
   unsigned char iv[16];
   size_t bufferLength=[data length]+kCCBlockSizeAES128;
   unsigned char *buffer=malloc(bufferLength);
   size_t written=0;

   arc4random_buf(iv,sizeof(iv));
   CCCrypt(kCCEncrypt,kCCAlgorithmAES128,kCCOptionPKCS7Padding,
    [objectKey bytes],[objectKey length],iv,
    [data bytes],[data length],buffer,bufferLength,&written);
   NSMutableData *result=[NSMutableData dataWithBytes:iv length:sizeof(iv)];

   [result appendBytes:buffer length:written];
   free(buffer);
   return result;
}

-(void)appendStreamData:(NSData *)data {
   if(_encryptKey!=nil){
    NSData *cipher=[self encryptedData:data];

    [self appendData:cipher];
    return;
   }
   [self appendData:data];
}

-(BOOL)setEncryptionWithOwnerPassword:(NSString *)ownerPassword
                          userPassword:(NSString *)userPassword
                             keyLength:(int)keyLength
                       allowsPrinting:(BOOL)allowsPrinting
                        allowsCopying:(BOOL)allowsCopying
                         permissions:(int64_t)permissions {
   if(ownerPassword==nil)
    return YES;
   if(keyLength==0)
    keyLength=128;
   if(keyLength<40 || keyLength>128 || (keyLength%8)!=0)
    return NO;

   unsigned keyBytes=(unsigned)keyLength/8;
   uint32_t p=0xFFFFFFFC;

   if(permissions!=-1){
    BOOL canPrintHigh=(permissions&(1<<1))!=0;
    BOOL canPrintLow=(permissions&(1<<0))!=0 || canPrintHigh;
    BOOL canChange=(permissions&(1<<2))!=0;
    BOOL canAssemble=(permissions&(1<<3))!=0;
    BOOL canCopy=(permissions&(1<<4))!=0;
    BOOL canAccess=(permissions&(1<<5))!=0;
    BOOL canComment=(permissions&(1<<6))!=0;
    BOOL canForm=(permissions&(1<<7))!=0;

    if(!canPrintLow) p&=~(1<<2);
    if(!canPrintHigh) p&=~(1<<11);
    if(!canChange) p&=~(1<<3);
    if(!(canChange || canComment)) p&=~(1<<5);
    if(!(canChange || canComment || canForm)) p&=~(1<<8);
    if(!canAssemble) p&=~(1<<10);
    if(!canCopy) p&=~(1<<4);
    if(!(canCopy || canAccess)) p&=~(1<<9);
   }
   else {
    if(!allowsPrinting) p&=~((1<<2)|(1<<11));
    if(!allowsCopying) p&=~((1<<4)|(1<<9));
   }

   NSData *owner=O2PDFPadPassword(ownerPassword);
   NSData *user=O2PDFPadPassword(userPassword);
   unsigned char idBytes[16];

   arc4random_buf(idBytes,sizeof(idBytes));
   NSData *id=[NSData dataWithBytes:idBytes length:sizeof(idBytes)];
   NSData *ownerValue=O2PDFComputeOwnerValue(owner,user,keyBytes);
   NSData *key=O2PDFComputeKey(user,ownerValue,(int)p,id,keyBytes);
   NSData *userValue=O2PDFComputeUserValue(key,id);

   _encryptKey=[key retain];
   _encryptAES=(keyLength==128);
   _encryptDictionary=[[O2PDFDictionary pdfDictionary] retain];
   [_encryptDictionary setNameForKey:"Filter" value:"Standard"];
   [_encryptDictionary setIntegerForKey:"V" value:_encryptAES?4:2];
   [_encryptDictionary setIntegerForKey:"R" value:_encryptAES?4:3];
   [_encryptDictionary setIntegerForKey:"Length" value:keyLength];
   if(_encryptAES){
    O2PDFDictionary *cryptFilter=[O2PDFDictionary pdfDictionary];
    O2PDFDictionary *standardFilter=[O2PDFDictionary pdfDictionary];

    [standardFilter setNameForKey:"AuthEvent" value:"DocOpen"];
    [standardFilter setNameForKey:"CFM" value:"AESV2"];
    [standardFilter setIntegerForKey:"Length" value:16];
    [cryptFilter setObjectForKey:"StdCF" value:standardFilter];
    [_encryptDictionary setObjectForKey:"CF" value:cryptFilter];
    [_encryptDictionary setNameForKey:"StmF" value:"StdCF"];
    [_encryptDictionary setNameForKey:"StrF" value:"StdCF"];
    [_encryptDictionary setBooleanForKey:"EncryptMetadata" value:YES];
   }
   [_encryptDictionary setObjectForKey:"O" value:[O2PDFString pdfObjectWithBytes:[ownerValue bytes] length:32 encrypted:NO]];
   [_encryptDictionary setObjectForKey:"U" value:[O2PDFString pdfObjectWithBytes:[userValue bytes] length:32 encrypted:NO]];
   [_encryptDictionary setIntegerForKey:"P" value:(O2PDFInteger)(int32_t)p];

   [[_xref trailer] setObjectForKey:"Encrypt" value:[self referenceForObject:_encryptDictionary]];

   O2PDFArray *ids=[O2PDFArray pdfArray];

   [ids addObject:[O2PDFString pdfObjectWithBytes:[id bytes] length:[id length] encrypted:NO]];
   [ids addObject:[O2PDFString pdfObjectWithBytes:[id bytes] length:[id length] encrypted:NO]];
   [[_xref trailer] setObjectForKey:"ID" value:ids];
   return YES;
}


-(BOOL)hasReferenceForObject:(O2PDFObject *)object {
   O2PDFObject *result=NSMapGet(_objectToRef,object);

   return (result==nil)?NO:YES;
}

-(O2PDFObject *)referenceForObject:(O2PDFObject *)object {
   O2PDFObject *result=NSMapGet(_objectToRef,object);

   if(result==nil){
    O2PDFxrefEntry *entry=[O2PDFxrefEntry xrefEntryWithPosition:0 number:_nextNumber generation:0];

    result=[O2PDFObject_R pdfObjectWithNumber:_nextNumber generation:0 xref:_xref];
    NSMapInsert(_objectToRef,object,result);

    [_xref addEntry:entry object:object];
    [_indirectObjects addObject:object];
    [_indirectEntries addObject:entry];

    _nextNumber++;
   }

   return result;
}

-(void)encodePDFObject:(O2PDFObject *)object {
   if(![object isByReference] && ![self hasReferenceForObject:object])
    [object encodeWithPDFContext:self];
   else {
    O2PDFObject *ref=[self referenceForObject:object];

    [ref encodeWithPDFContext:self];
   }
}

-(O2PDFObject *)encodeIndirectPDFObject:(O2PDFObject *)object {
   O2PDFObject *result=[self referenceForObject:object];

   return result;
}

-(void)contentWithString:(NSString *)string {
   NSData *data=[string dataUsingEncoding:NSASCIIStringEncoding];

   [[[_contentStreamStack lastObject] mutableData] appendData:data];
}

-(void)contentWithFormat:(NSString *)format,... {
   NSString *string;
   va_list   arguments;

   va_start(arguments,format);

   string=[[NSString alloc] initWithFormat:format arguments:arguments];
   [self contentWithString:string];
   [string release];

   va_end(arguments);
}

-(void)contentPDFStringWithBytes:(const void *)bytes length:(unsigned)length {
   [self appendPDFStringWithBytes:bytes length:length toObject:[[_contentStreamStack lastObject] mutableData]];
}

-(O2PDFObject *)referenceForFontWithName:(NSString *)name size:(float)size {
   return [(NSDictionary *)[_fontCache objectForKey:name] objectForKey:[NSNumber numberWithFloat:size]];
}

-(void)setReference:(O2PDFObject *)reference forFontWithName:(NSString *)name size:(float)size {
   NSMutableDictionary *sizes=[_fontCache objectForKey:name];

   if(sizes==nil){
    sizes=[NSMutableDictionary dictionary];
    [_fontCache setObject:sizes forKey:name];
   }

   [sizes setObject:reference forKey:[NSNumber numberWithFloat:size]];
}

-(O2PDFObject *)nameForResource:(O2PDFObject *)pdfObject inCategory:(const char *)categoryName {
   O2PDFDictionary *resources;
   O2PDFDictionary *category;

   if(![_page getDictionaryForKey:"Resources" value:&resources]){
    resources=[O2PDFDictionary pdfDictionary];
    [_page setObjectForKey:"Resources" value:resources];
   }

   if(![resources getDictionaryForKey:categoryName value:&category]){
    category=[O2PDFDictionary pdfDictionary];
    [resources setObjectForKey:categoryName value:category];
   }

   NSString *key=[NSString stringWithCString:categoryName encoding:NSISOLatin1StringEncoding];
   NSNumber *next=[_categoryToNext objectForKey:key];

   next=[NSNumber numberWithInt:(next==nil)?0:[next intValue]+1];
   [_categoryToNext setObject:next forKey:key];

   const char *objectName=[[NSString stringWithFormat:@"%s%d",categoryName,[next intValue]] UTF8String];
   [category setObjectForKey:objectName value:pdfObject];

    return [O2PDFObject_Name pdfObjectWithCString:objectName];
}

-(void)emitPath:(O2PathRef)path {
   int                  i,numberOfElements=O2PathNumberOfElements(path);
   const unsigned char *elements=O2PathElements(path);
   const O2Point       *points=O2PathPoints(path);
   int                  pi=0;
   O2AffineTransform    invertUserSpaceTransform=O2AffineTransformInvert(O2GStateUserSpaceTransform(O2ContextCurrentGState(self)));

   for(i=0;i<numberOfElements;i++){
    switch(elements[i]){

     case kO2PathElementMoveToPoint:{
       O2Point point=O2PointApplyAffineTransform(points[pi++],invertUserSpaceTransform);

       [self contentWithFormat:@"%g %g m ",point.x,point.y];
      }
      break;

     case kO2PathElementAddLineToPoint:{
       O2Point point=O2PointApplyAffineTransform(points[pi++],invertUserSpaceTransform);

       [self contentWithFormat:@"%g %g l ",point.x,point.y];
      }
      break;

     case kO2PathElementAddQuadCurveToPoint:{
       O2Point c1=O2PointApplyAffineTransform(points[pi++],invertUserSpaceTransform);
       O2Point end=O2PointApplyAffineTransform(points[pi++],invertUserSpaceTransform);

       [self contentWithFormat:@"%g %g %g %g v ",c1.x,c1.y,end.x,end.y];
      }
      break;

     case kO2PathElementAddCurveToPoint:{
       O2Point c1=O2PointApplyAffineTransform(points[pi++],invertUserSpaceTransform);
       O2Point c2=O2PointApplyAffineTransform(points[pi++],invertUserSpaceTransform);
       O2Point end=O2PointApplyAffineTransform(points[pi++],invertUserSpaceTransform);

       [self contentWithFormat:@"%g %g %g %g %g %g c ",c1.x,c1.y,c2.x,c2.y,end.x,end.y];
      }
      break;

     case kO2PathElementCloseSubpath:
      [self contentWithString:@"h "];
      break;

    }
   }
}

- (void)translateCTM:(float)x:(float)y
{
    [self contentWithFormat:@"1 0 0 1 %f %f cm ", x, y];
}
- (void)scaleCTM:(float)x:(float)y
{
    [self contentWithFormat:@"%f 0 0 %f 0 0 cm ", x, y];
}

-(void)emitSaveGState {
   [self contentWithString:@"q "];
}

-(void)emitRestoreGState {
   [self contentWithString:@"Q "];
}

-(void)emitCurrentGState {
  O2GState *gState=O2ContextCurrentGState(self);

  {
  const float *components=O2ColorGetComponents(gState->_strokeColor);

   switch([O2ColorGetColorSpace(gState->_strokeColor) type]){

    case kO2ColorSpaceModelMonochrome:
     [self contentWithFormat:@"%f G ",components[0]];
     break;

    case kO2ColorSpaceModelRGB:
     [self contentWithFormat:@"%f %f %f RG ",components[0],components[1],components[2]];
     break;

    case kO2ColorSpaceModelCMYK:
     [self contentWithFormat:@"%f %f %f %f K ",components[0],components[1],components[2],components[3]];
     break;

    default:
     O2UnimplementedMethod();
     break;
   }
  }

  {
   const float *components=O2ColorGetComponents(gState->_fillColor);

   switch([O2ColorGetColorSpace(gState->_fillColor) type]){

    case kO2ColorSpaceModelMonochrome:
     [self contentWithFormat:@"%f g ",components[0]];
     break;

    case kO2ColorSpaceModelRGB:
     [self contentWithFormat:@"%f %f %f rg ",components[0],components[1],components[2]];
     break;

    case kO2ColorSpaceModelCMYK:
     [self contentWithFormat:@"%f %f %f %f k ",components[0],components[1],components[2],components[3]];
     break;

    default:
     O2UnimplementedMethod();
     break;
   }
  }

   [self contentWithFormat:@"%g Tc ",gState->_characterSpacing];
   [self contentWithFormat:@"%g w ",gState->_lineWidth];
   [self contentWithFormat:@"%d J ",gState->_lineCap];
   [self contentWithFormat:@"%d j ",gState->_lineJoin];
   [self contentWithFormat:@"%g M ",gState->_miterLimit];
   O2PDFArray *array=[O2PDFArray pdfArray];
   int         i,count=gState->_dashLengthsCount;

   for(i=0;i<count;i++)
    [array addNumber:gState->_dashLengths[i]];

   [self contentWithFormat:@"%@ %g d ",array,gState->_dashPhase];

   const char *name;

   switch(gState->_renderingIntent){

    case kO2RenderingIntentAbsoluteColorimetric:
     name="AbsoluteColorimetric";
     break;

    default:
    case kO2RenderingIntentRelativeColorimetric:
     name="RelativeColorimetric";
     break;

    case kO2RenderingIntentSaturation:
     name="Saturation";
     break;

    case kO2RenderingIntentPerceptual:
     name="Perceptual";
     break;
   }
   [self contentWithFormat:@"/%s ri ",name];

   [self contentWithFormat:@"%g i ",gState->_flatness];

   O2AffineTransform matrix=gState->_userSpaceTransform;
    [self contentWithFormat:@"%g %g %g %g %g %g cm ",matrix.a,matrix.b,matrix.c,matrix.d,matrix.tx,matrix.ty];

   NSArray *clipPhases=[O2GStateClipState(gState) clipPhases];

   for(O2ClipPhase *phase in clipPhases){
    switch(O2ClipPhasePhaseType(phase)){

     case O2ClipPhaseNonZeroPath:{
       O2Path *path=O2ClipPhaseObject(phase);
       [self emitPath:path];
       [self contentWithString:@"W "];
      }
      break;

     case O2ClipPhaseEOPath:{
       O2Path *path=O2ClipPhaseObject(phase);
       [self emitPath:path];
       [self contentWithString:@"W* "];
      }
      break;

        case O2ClipPhaseMask: {
#if 0
      O2PDFObject *pdfObject=[image encodeReferenceWithContext:self];
      O2PDFObject *name=[self nameForResource:pdfObject inCategory:"XObject"];

     [self contentWithString:@"q "];
     [self translateCTM:rect.origin.x:rect.origin.y];
     [self scaleCTM:rect.size.width:rect.size.height];
     [self contentWithFormat:@"%@ Do ",name];
     [self contentWithString:@"Q "];
#endif
        }
      break;
    }
   }
}


-(void)drawPath:(O2PathDrawingMode)pathMode {
   [self emitSaveGState];
   [self emitCurrentGState]; // spool the graphic state before the actual path, because some old Adobe Software,
   [self emitPath:_path];    // e.g. AR 7 and AI CS2, complain about "Invalid operation inside a path" otherwise.

   switch(pathMode){

    case kO2PathFill:
     [self contentWithString:@"f "];
     break;

    case kO2PathEOFill:
     [self contentWithString:@"f* "];
     break;

    case kO2PathStroke:
     [self contentWithString:@"S "];
     break;

    case kO2PathFillStroke:
     [self contentWithString:@"B "];
     break;

    case kO2PathEOFillStroke:
     [self contentWithString:@"B* "];
     break;

   }
   O2PathReset(_path);
   [self emitRestoreGState];
}

-(void)showGlyphs:(const O2Glyph *)glyphs advances:(const O2Size *)advances count:(unsigned)count {
// FIXME: use advances if not null

   [self emitSaveGState];
   [self emitCurrentGState];
   [self contentWithString:@"BT "];

   O2GState *state=O2ContextCurrentGState(self);
   O2Font *font=O2GStateFont(state);
   O2PDFObject *pdfObject=[font encodeReferenceWithContext:self size:O2GStatePointSize(state)];
   O2PDFObject *name=[self nameForResource:pdfObject inCategory:"Font"];

   [self contentWithFormat:@"%@ %g Tf ",name,O2GStatePointSize(state)];

   O2AffineTransform matrix=O2ContextGetTextMatrix(self);
   [self contentWithFormat:@"%g %g %g %g %g %g Tm ",matrix.a,matrix.b,matrix.c,matrix.d,matrix.tx,matrix.ty];

   if ([font pdfIsType0Font]) {
      NSMutableString *hex=[NSMutableString stringWithCapacity:(count*4)+2];
      [hex appendString:@"<"];
      for (unsigned i=0; i<count; i++) {
         [hex appendFormat:@"%04X", (unsigned)glyphs[i]];
      }
      [hex appendString:@"> Tj "];
      [self contentWithString:hex];
   } else {
      unsigned char text[count];
      [font getMacRomanBytes:text forGlyphs:glyphs length:count];
      [self contentPDFStringWithBytes:text length:count];
      [self contentWithString:@" Tj "];
   }

   [self contentWithString:@"ET "];
   [self emitRestoreGState];
}

-(void)drawShading:(O2Shading *)shading {
    [self emitSaveGState];
    [self emitCurrentGState];
    O2PDFObject *pdfObject=[shading encodeReferenceWithContext:self];
    O2PDFObject *name=[self nameForResource:pdfObject inCategory:"Shading"];

    [self contentWithFormat:@"%@ sh ",name];
    [self emitRestoreGState];
}

-(void)drawImage:(O2Image *)image inRect:(O2Rect)rect {
    [self emitSaveGState];

    O2PDFObject *pdfObject=[image encodeReferenceWithContext:self];
    O2PDFObject *name=[self nameForResource:pdfObject inCategory:"XObject"];
    [self emitCurrentGState];

    [self emitSaveGState];
    [self translateCTM:rect.origin.x:rect.origin.y];
    [self scaleCTM:rect.size.width:rect.size.height];
    [self contentWithFormat:@"%@ Do ",name];
    [self emitRestoreGState];

    [self emitRestoreGState];
}

-(void)drawLayer:(O2LayerRef)layer inRect:(O2Rect)rect {
}

-(void)beginPage:(const O2Rect *)mediaBox {
    O2PDFObject *stream;

    _page=[[O2PDFDictionary pdfDictionary] retain];

    [_page setNameForKey:"Type" value:"Page"];
    [_page setObjectForKey:"MediaBox" value:[O2PDFArray pdfArrayWithRect:*mediaBox]];

    stream=[O2PDFStream pdfStream];
    [_page setObjectForKey:"Contents" value:stream];
    [_contentStreamStack addObject:stream];

    [_page setObjectForKey:"Parent" value:[self referenceForObject:_pages]];

    _pageRef=[[self referenceForObject:_page] retain];
    [self referenceForObject:_page];
}

-(void)internIndirectObjects {
    int i;

    for(i=0;i<[_indirectObjects count];i++){ // do not cache 'count', can grow during encoding
        O2PDFObject    *object=[_indirectObjects objectAtIndex:i];
        O2PDFxrefEntry *entry=[_indirectEntries objectAtIndex:i];
        if (![object isKindOfClass:[NSNull class]]) {
            unsigned        position=[self length];
            [entry setPosition:position];

            [self setCurrentObjectNumber:[entry number] generation:[entry generation]];
            [self appendFormat:@"%d %d obj\n",[entry number],[entry generation]];
            [object encodeWithPDFContext:self];
            [self appendFormat:@"endobj\n"];
        }
    }
    [_indirectObjects removeAllObjects];
    [_indirectEntries removeAllObjects];
}

-(void)internIndirectObjectsExcluding:(NSArray *)array {
    int i;

    for(i=0;i<[_indirectObjects count];i++){ // do not cache 'count', can grow during encoding
        O2PDFObject    *object=[[[_indirectObjects objectAtIndex:i] retain] autorelease];
        if (![array containsObject:object]) {
            O2PDFxrefEntry *entry=[_indirectEntries objectAtIndex:i];
            [_indirectObjects replaceObjectAtIndex:i withObject:[NSNull null]];
            if (![object isKindOfClass:[NSNull class]]) {
                unsigned        position=[self length];
                [entry setPosition:position];

                [self setCurrentObjectNumber:[entry number] generation:[entry generation]];
                [self appendFormat:@"%d %d obj\n",[entry number],[entry generation]];
                [object encodeWithPDFContext:self];
                [self appendFormat:@"endobj\n"];
            }
        }
    }
}

-(void)endPage {
   O2PDFInteger pageCount=0;

   [_contentStreamStack removeLastObject];

   [_kids addObject:_page];

   [_pages getIntegerForKey:"Count" value:&pageCount];
   pageCount++;
   [_pages setIntegerForKey:"Count" value:pageCount];

   [_page release];
   _page=nil;
   [_pageRef release];
   _pageRef=nil;

   // Encode any indirect object now, so they can be released - don't encode the catalog, kids or pages now
   // else subsequent pages are not saved, because the 'Kids' array has already been encoded and we get
   // some invalid PDF
   // FIXME: The following (i.e. per page spooling) does not work as supposed. If uncommented, the generated PDF
   //        would contain the Kids object more than once, and its structure would be spoiled.
   //        Leaving this commented, deactivates per page spooling, however the final PDF will be perfectly valid.
   // [self internIndirectObjectsExcluding:[NSArray arrayWithObjects:_kids, _pages, _catalog, nil]];
}

-(void)close {
    if(_metadata!=nil){
     O2PDFStream *stream=[O2PDFStream pdfStreamWithData:_metadata];
     [[stream dictionary] setNameForKey:"Type" value:"Metadata"];
     [[stream dictionary] setNameForKey:"Subtype" value:"XML"];
     [_catalog setObjectForKey:"Metadata" value:[self referenceForObject:stream]];
    }
    // The host references an empty ParentTree and IDTree from StructTreeRoot
    // but never writes the objects; keep the references dangling the same way.
    if(_structureTreeRoot!=nil && _parentTree==nil){
     _parentTree=[[O2PDFDictionary pdfDictionary] retain];
     [_structureTreeRoot setObjectForKey:"ParentTree" value:[self referenceForObject:_parentTree]];
     _idTree=[[O2PDFDictionary pdfDictionary] retain];
     [_structureTreeRoot setObjectForKey:"IDTree" value:[self referenceForObject:_idTree]];
     [self internIndirectObjectsExcluding:[NSArray arrayWithObjects:_parentTree,_idTree,nil]];
    }
    // Encode the remaining references
    [self internIndirectObjects];
    [self encodePDFObject:(id)_xref];
    [_dataConsumer release];
    _dataConsumer=nil;
}

@end
