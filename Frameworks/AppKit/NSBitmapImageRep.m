/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#include <string.h>
#include <stdint.h>
#import <AppKit/NSBitmapImageRep-Private.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <AppKit/NSView.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSColorSpace.h>
#import <objc/runtime.h>

NSString* NSImageCompressionFactor = @"NSImageCompressionFactor";

static char kBitmapIncrementalDataKey;
static char kBitmapCompressionKey;
static char kBitmapCompressionFactorKey;

static void NSBitmapFreeInterleavedData(void *info,const void *data,size_t size) {
   (void)info;
   (void)size;
   free((void *)(uintptr_t)data);
}

@implementation NSBitmapImageRep

+(NSArray *)imageUnfilteredFileTypes {
    return [NSArray arrayWithObjects:
            // Try to order them so the most used ones are at the top of the list
            @"png",
            @"tiff",
            @"tif",
            @"jpg",
            @"jpeg",
            @"icns",
            @"gif",
            @"bmp",
            @"PNG",
            @"TIFF",
            @"TIF",
            @"JPG",
            @"JPEG",
            @"ICNS",
            @"jpe",
            @"JPE",
            @"GIF",
            @"BMP",
            nil];
}

+(NSArray *)imageRepsWithContentsOfFile:(NSString *)path {
   NSData *data=[NSData dataWithContentsOfFile:path];

   if(data==nil)
    return nil;

   if([self canInitWithData:data])
    return [self imageRepsWithData:data];

   return nil;
}

+ (void)getTIFFCompressionTypes:(const NSTIFFCompression **)types count:(NSInteger *)count {
   static const NSTIFFCompression supported[]={
      NSTIFFCompressionNone,NSTIFFCompressionLZW,NSTIFFCompressionPackBits,NSTIFFCompressionJPEG
   };
   if(types!=NULL)
      *types=supported;
   if(count!=NULL)
      *count=(NSInteger)(sizeof(supported)/sizeof(supported[0]));
}

+ (NSString *)localizedNameForTIFFCompressionType:(NSTIFFCompression)type {
   switch(type){
    case NSTIFFCompressionNone:
     return @"None";
    case NSTIFFCompressionCCITTFAX3:
     return @"CCITT Fax 3";
    case NSTIFFCompressionCCITTFAX4:
     return @"CCITT Fax 4";
    case NSTIFFCompressionLZW:
     return @"LZW";
    case NSTIFFCompressionJPEG:
     return @"JPEG";
    case NSTIFFCompressionNEXT:
     return @"NeXT";
    case NSTIFFCompressionPackBits:
     return @"PackBits";
    case NSTIFFCompressionOldJPEG:
     return @"Old JPEG";
    default:
     return @"";
   }
}

+(NSData *)TIFFRepresentationOfImageRepsInArray:(NSArray *)array {
   return [self TIFFRepresentationOfImageRepsInArray:array usingCompression:NSTIFFCompressionNone factor:0.0];
}

+(NSData *)TIFFRepresentationOfImageRepsInArray:(NSArray *)array usingCompression:(NSTIFFCompression)compression factor:(float)factor {
   NSMutableData        *result=[NSMutableData data];
   CGImageDestinationRef dest=CGImageDestinationCreateWithData((CFMutableDataRef)result,(CFStringRef)@"public.tiff",[array count],NULL);
   if(dest==NULL)
    return nil;

   for(NSBitmapImageRep *bitmap in array){
    CGImageDestinationAddImage(dest,[bitmap CGImage],NULL);
   }

   CGImageDestinationFinalize(dest);
   CFRelease(dest);

   return result;
}

+ (NSData *)representationOfImageRepsInArray:(NSArray *)array usingType:(NSBitmapImageFileType)type properties:(NSDictionary *)properties {
   if([array count]==0)
      return nil;
   CFStringRef uti;
   switch(type){
    case NSTIFFFileType:
     uti=(CFStringRef)@"public.tiff";
     break;
    case NSBMPFileType:
     uti=(CFStringRef)@"com.microsoft.bmp";
     break;
    case NSGIFFileType:
     uti=(CFStringRef)@"com.compuserve.gif";
     break;
    case NSJPEGFileType:
     uti=(CFStringRef)@"public.jpeg";
     break;
    case NSPNGFileType:
     uti=(CFStringRef)@"public.png";
     break;
    case NSJPEG2000FileType:
     uti=(CFStringRef)@"public.jpeg-2000";
     break;
    default:
     return nil;
   }
   NSMutableData *result=[NSMutableData data];
   CGImageDestinationRef destination=CGImageDestinationCreateWithData((CFMutableDataRef)result,uti,[array count],(CFDictionaryRef)properties);
   if(destination==NULL)
      return nil;
   for(NSBitmapImageRep *rep in array)
      CGImageDestinationAddImage(destination,[rep CGImage],(CFDictionaryRef)properties);
   BOOL success=CGImageDestinationFinalize(destination);
   CFRelease(destination);
   return success ? result : nil;
}

+(NSArray *)imageUnfilteredPasteboardTypes {
    return [NSArray arrayWithObjects:
            NSTIFFPboardType,
            nil];
}

+(BOOL)canInitWithData:(NSData *)data {
   if(data==nil || [data length]==0)
    return NO;
   CGImageSourceRef imageSource=CGImageSourceCreateWithData((CFDataRef)data,nil);
   if(imageSource==NULL)
    return NO;
   CFRelease(imageSource);
   return YES;
}

+(NSArray *)imageRepsWithData:(NSData *)data {
   if(data==nil || [data length]==0)
    return nil;
   NSMutableArray *result=[NSMutableArray array];
   CGImageSourceRef imageSource=CGImageSourceCreateWithData((CFDataRef)data,nil);

   if(imageSource==NULL)
    return nil;

   size_t i,count=CGImageSourceGetCount(imageSource);

   for(i=0;i<count;i++){
    CGImageRef cgImage=CGImageSourceCreateImageAtIndex(imageSource,i,nil);

    if(cgImage==nil)
     break;

    CFDictionaryRef properties=CGImageSourceCopyPropertiesAtIndex(imageSource,i,nil);
    NSNumber        *xres=nil, *yres=nil;
    if(properties != NULL){
     xres=[[(id)CFDictionaryGetValue(properties,kCGImagePropertyDPIWidth) copy] autorelease];
     yres=[[(id)CFDictionaryGetValue(properties,kCGImagePropertyDPIHeight) copy] autorelease];
     CFRelease(properties);
    }

    NSBitmapImageRep *imageRep=[[self alloc] initWithCGImage:cgImage];
    NSSize size={ CGImageGetWidth(cgImage),CGImageGetHeight(cgImage) };

    CGImageRelease(cgImage);

    if(xres!=nil && [xres doubleValue]>0)
     size.width*=72.0/[xres doubleValue];

    if(yres!=nil && [yres doubleValue]>0)
     size.height*=72.0/[yres doubleValue];

    [imageRep setSize:size];

    if(imageRep!=nil)
     [result addObject:imageRep];

       [imageRep release];
}

   CFRelease(imageSource);

   return result;
}

+(id)imageRepWithData:(NSData *)data {
   return [[[self alloc] initWithData:data] autorelease];
}

-(id)initWithBitmapDataPlanes:(unsigned char **)planes pixelsWide:(NSInteger)width pixelsHigh:(NSInteger)height bitsPerSample:(NSInteger)bitsPerSample samplesPerPixel:(NSInteger)samplesPerPixel hasAlpha:(BOOL)hasAlpha isPlanar:(BOOL)isPlanar colorSpaceName:(NSString *)colorSpaceName bitmapFormat:(NSBitmapFormat)bitmapFormat bytesPerRow:(NSInteger)bytesPerRow bitsPerPixel:(NSInteger)bitsPerPixel {
   NSInteger i,numberOfPlanes=isPlanar?samplesPerPixel:1;

   _size=NSMakeSize(width,height);
   _colorSpaceName=[colorSpaceName copy];
   _bitsPerSample=bitsPerSample;
   _pixelsWide=width;
   _pixelsHigh=height;
   _hasAlpha=hasAlpha;

   _samplesPerPixel=samplesPerPixel;
   _isPlanar=isPlanar;
   _bitmapFormat=bitmapFormat;

   if(bitsPerPixel!=0)
    _bitsPerPixel=bitsPerPixel;
   else
    _bitsPerPixel=_bitsPerSample*_samplesPerPixel;

   if(bytesPerRow!=0)
    _bytesPerRow=bytesPerRow;
   else
    _bytesPerRow=(_bitsPerPixel*_pixelsWide+7)/8;
   _bytesPerPlane=_bytesPerRow*_pixelsHigh;

   _freeWhenDone=NO;
   if(planes==NULL)
    _freeWhenDone=YES;
   else {

    for(i=0;i<numberOfPlanes;i++)
     if(planes[i]!=NULL)
      break;

    if(i==numberOfPlanes)
     _freeWhenDone=YES;
   }

   _bitmapPlanes=NSZoneCalloc(NULL,numberOfPlanes,sizeof(unsigned char *));
   for(i=0;i<numberOfPlanes;i++){
    if(!_freeWhenDone)
     _bitmapPlanes[i]=planes[i];
    else
     _bitmapPlanes[i]=NSZoneCalloc(NULL,_bytesPerRow*_pixelsHigh,1);
   }

   return self;
}

-(id)initWithBitmapDataPlanes:(unsigned char **)planes pixelsWide:(NSInteger)width pixelsHigh:(NSInteger)height bitsPerSample:(NSInteger)bitsPerSample samplesPerPixel:(NSInteger)samplesPerPixel hasAlpha:(BOOL)hasAlpha isPlanar:(BOOL)isPlanar colorSpaceName:(NSString *)colorSpaceName bytesPerRow:(NSInteger)bytesPerRow bitsPerPixel:(NSInteger)bitsPerPixel {
   return [self initWithBitmapDataPlanes:planes pixelsWide:width pixelsHigh:height bitsPerSample:bitsPerSample samplesPerPixel:samplesPerPixel hasAlpha:hasAlpha isPlanar:isPlanar colorSpaceName:colorSpaceName bitmapFormat:0 bytesPerRow:bytesPerRow bitsPerPixel:bitsPerPixel];
}

-(id)initForIncrementalLoad {
   self=[super init];
   if(self!=nil){
      _size=NSZeroSize;
      _colorSpaceName=[NSDeviceRGBColorSpace copy];
      _samplesPerPixel=4;
      _bitsPerSample=8;
      _bitsPerPixel=32;
      _hasAlpha=YES;
      _isPlanar=NO;
      _pixelsWide=0;
      _pixelsHigh=0;
      _bytesPerRow=0;
      _bytesPerPlane=0;
      _bitmapPlanes=NULL;
      _cgImage=NULL;
      _freeWhenDone=NO;
      objc_setAssociatedObject(self,&kBitmapIncrementalDataKey,[NSMutableData data],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   return self;
}

-(id)initWithFocusedViewRect:(NSRect)rect {
   CGContextRef graphicsPort=NSCurrentGraphicsPort();

   if(graphicsPort==NULL){
    [self dealloc];
    return nil;
   }

   [self initWithData:(NSData *)CGContextCaptureBitmap(graphicsPort,rect)];

   return self;
}


-(id)initWithData:(NSData *)data {
   if(data==nil || [data length]==0){
    [self dealloc];
    return nil;
   }
   CGImageSourceRef imageSource=CGImageSourceCreateWithData((CFDataRef)data,nil);

   if(imageSource==NULL){
    [self dealloc];
    return nil;
   }

   CGImageRef       cgImage=CGImageSourceCreateImageAtIndex(imageSource,0,nil);

   if(cgImage==nil){
    CFRelease(imageSource);
    [self dealloc];
    return nil;
   }

   CFDictionaryRef properties=CGImageSourceCopyPropertiesAtIndex(imageSource,0,nil);
   NSNumber        *xres=nil, *yres=nil;
   if(properties != NULL){
    xres=[[(id)CFDictionaryGetValue(properties,kCGImagePropertyDPIWidth) copy] autorelease];
    yres=[[(id)CFDictionaryGetValue(properties,kCGImagePropertyDPIHeight) copy] autorelease];
    CFRelease(properties);
   }
   CFRelease(imageSource);

   if(cgImage==nil){
    [self dealloc];
    return nil;
   }

   if((self=[self initWithCGImage:cgImage])==nil)
    return nil;

   CGImageRelease(cgImage);

   if(xres!=nil && [xres doubleValue]>0)
    _size.width*=72.0/[xres doubleValue];

   if(yres!=nil && [yres doubleValue]>0)
    _size.height*=72.0/[yres doubleValue];

   return self;
}

-(id)initWithContentsOfFile:(NSString *)path {
   NSData *data=[NSData dataWithContentsOfFile:path];

   if(data==nil){
    [self dealloc];
    return nil;
   }

   return [self initWithData:data];
}

-(void)createBitmapIfNeeded {
   if(_bitmapPlanes==NULL){
    _freeWhenDone=YES;
    _bitmapPlanes=NSZoneCalloc(NULL,1,sizeof(unsigned char *));
    _bitmapPlanes[0]=NSZoneCalloc(NULL,_bytesPerRow*_pixelsHigh,1);

    if(_cgImage!=NULL){
     CGBitmapInfo         bitmapInfo=CGImageGetBitmapInfo(_cgImage);
     CGDataProviderRef    provider=CGImageGetDataProvider(_cgImage);
// FIXME: inefficient but there is no API to get mutable bytes out of an image or image source
     CFDataRef            bitmapData=CGDataProviderCopyData(provider);
     const unsigned char *bytes=CFDataGetBytePtr(bitmapData);
     int                  i,length=_bytesPerRow*_pixelsHigh;

     if(bitmapInfo==(kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big)){
     for(i=0;i<length;i++)
      _bitmapPlanes[0][i]=bytes[i];
     }
     else {
      for(i=0;i<length;i+=4){
       unsigned char b=bytes[i+0];
       unsigned char g=bytes[i+1];
       unsigned char r=bytes[i+2];
       unsigned char a=bytes[i+3];

       _bitmapPlanes[0][i+0]=r;
       _bitmapPlanes[0][i+1]=g;
       _bitmapPlanes[0][i+2]=b;
       _bitmapPlanes[0][i+3]=a;
      }
     }
     CFRelease(bitmapData);
    }
   }
}

-(id)initWithCGImage:(CGImageRef)cgImage {
   _cgImage=CGImageRetain(cgImage);
   _size.width=CGImageGetWidth(_cgImage);
   _size.height=CGImageGetHeight(_cgImage);

   CGColorSpaceRef colorSpace=CGImageGetColorSpace(_cgImage);

   // FIXME:
   _colorSpaceName=NSDeviceRGBColorSpace;
   _bitsPerSample=CGImageGetBitsPerComponent(_cgImage);
   _pixelsWide=CGImageGetWidth(_cgImage);
   _pixelsHigh=CGImageGetHeight(_cgImage);

   switch(CGImageGetAlphaInfo(_cgImage)){
    case kCGImageAlphaPremultipliedLast:
    case kCGImageAlphaPremultipliedFirst:
    case kCGImageAlphaLast:
    case kCGImageAlphaFirst:
     _hasAlpha=YES;
     break;
    default:
     _hasAlpha=NO;
     break;
   }

   _samplesPerPixel=CGColorSpaceGetNumberOfComponents(colorSpace);
   if(_hasAlpha)
    _samplesPerPixel++;
   _isPlanar=NO;
   _bitmapFormat=0;
   if(CGImageGetBitmapInfo(_cgImage)&kCGBitmapFloatComponents){
    _bitmapFormat|=NSFloatingPointSamplesBitmapFormat;
   }
   switch(CGImageGetAlphaInfo(_cgImage)){
    case kCGImageAlphaNone:
     break;
    case kCGImageAlphaPremultipliedLast:
     break;
    case kCGImageAlphaPremultipliedFirst:
     _bitmapFormat|=NSAlphaFirstBitmapFormat;
     break;
    case kCGImageAlphaLast:
     _bitmapFormat|=NSAlphaNonpremultipliedBitmapFormat;
     break;
    case kCGImageAlphaFirst:
     _bitmapFormat|=NSAlphaFirstBitmapFormat;
     _bitmapFormat|=NSAlphaNonpremultipliedBitmapFormat;
     break;
    case kCGImageAlphaNoneSkipLast:
    case kCGImageAlphaNoneSkipFirst:
     break;
    case kCGImageAlphaOnly:
     break;
   }

   _bitsPerPixel=CGImageGetBitsPerPixel(_cgImage);
   _bytesPerRow=CGImageGetBytesPerRow(_cgImage);
   _bytesPerPlane=_bytesPerRow*_pixelsHigh;
   _freeWhenDone=NO;

//   [self createBitmapIfNeeded];

   return self;
}


-(void)dealloc {
   if(_freeWhenDone){
    if(_bitmapPlanes!=NULL){
     int i,numberOfPlanes=[self numberOfPlanes];

     for(i=0;i<numberOfPlanes;i++)
      if(_bitmapPlanes[i]!=NULL)
       NSZoneFree(NULL,_bitmapPlanes[i]);

}
   }
    if(_bitmapPlanes!=NULL){
    NSZoneFree(NULL,_bitmapPlanes);
    }
   CGImageRelease(_cgImage);
   [super dealloc];
}


-(NSInteger)incrementalLoadFromData:(NSData *)data complete:(BOOL)complete {
   (void)complete;
   if(data==nil || [data length]==0)
      return 0;
   NSMutableData *accumulated=objc_getAssociatedObject(self,&kBitmapIncrementalDataKey);
   if(accumulated==nil){
      accumulated=[NSMutableData data];
      objc_setAssociatedObject(self,&kBitmapIncrementalDataKey,accumulated,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   [accumulated appendData:data];
   CGImageSourceRef source=CGImageSourceCreateWithData((CFDataRef)accumulated,NULL);
   if(source==NULL)
      return 0;
   NSInteger consumed=0;
   if(CGImageSourceGetCount(source)>0 && CGImageSourceGetStatusAtIndex(source,0)==kCGImageStatusComplete){
      CGImageRef image=CGImageSourceCreateImageAtIndex(source,0,NULL);
      if(image!=NULL){
         if(_cgImage!=NULL)
            CGImageRelease(_cgImage);
         _cgImage=image;
         _pixelsWide=CGImageGetWidth(image);
         _pixelsHigh=CGImageGetHeight(image);
         _size=NSMakeSize(_pixelsWide,_pixelsHigh);
         _bitsPerPixel=CGImageGetBitsPerPixel(image);
         _bitsPerSample=CGImageGetBitsPerComponent(image);
         _bytesPerRow=CGImageGetBytesPerRow(image);
         _bytesPerPlane=_bytesPerRow*_pixelsHigh;
         consumed=(NSInteger)[accumulated length];
      }
   }
   CFRelease(source);
   return consumed;
}


-(NSInteger)bitsPerPixel {
   return _bitsPerPixel;
}

-(NSInteger)samplesPerPixel {
   return _samplesPerPixel;
}

-(NSInteger)bytesPerRow {
   return _bytesPerRow;
}

-(BOOL)isPlanar {
   return _isPlanar;
}

-(NSInteger)numberOfPlanes {
   return _isPlanar?_samplesPerPixel:1;
}

-(NSInteger)bytesPerPlane {
   return _bytesPerPlane;
}

-(NSBitmapFormat)bitmapFormat {
   return _bitmapFormat;
}

-(unsigned char *)bitmapData {
   [self createBitmapIfNeeded];

   return _bitmapPlanes[0];
}

-(void)getBitmapDataPlanes:(unsigned char **)planes {
   [self createBitmapIfNeeded];

   int i,numberOfPlanes=[self numberOfPlanes];

   for(i=0;i<numberOfPlanes;i++)
    planes[i]=_bitmapPlanes[i];

   for(;i<5;i++)
    planes[i]=NULL;
}

-(void)getPixel:(NSUInteger[])pixel atX:(NSInteger)x y:(NSInteger)y
{
   NSAssert(x>=0 && x<_pixelsWide,@"x out of bounds");
   NSAssert(y>=0 && y<_pixelsHigh,@"y out of bounds");
   [self createBitmapIfNeeded];
   if(_isPlanar){
      NSInteger sampleBytes=_bitsPerSample/8;
      for(NSInteger i=0;i<_samplesPerPixel;i++){
         unsigned char *plane=_bitmapPlanes[i];
         if(sampleBytes==1)
            pixel[i]=plane[(y*_bytesPerRow)+x];
         else if(sampleBytes==2){
            unsigned char *p=plane+(y*_bytesPerRow)+x*2;
            pixel[i]=((NSUInteger)p[0]<<8)|p[1];
         } else if(sampleBytes==4){
            unsigned char *p=plane+(y*_bytesPerRow)+x*4;
            pixel[i]=((NSUInteger)p[0]<<24)|((NSUInteger)p[1]<<16)|((NSUInteger)p[2]<<8)|p[3];
         } else
            pixel[i]=0;
      }
      return;
   }
   NSInteger sampleBytes=_bitsPerPixel/(_samplesPerPixel>0?_samplesPerPixel:1);
   unsigned char *bits=_bitmapPlanes[0]+_bytesPerRow*y;
   if(sampleBytes==8){
      unsigned char *p=bits+x*_samplesPerPixel;
      for(NSInteger i=0;i<_samplesPerPixel;i++)
         pixel[i]=p[i];
   } else if(sampleBytes==16){
      unsigned char *p=bits+x*_samplesPerPixel*2;
      for(NSInteger i=0;i<_samplesPerPixel;i++)
         pixel[i]=((NSUInteger)p[i*2]<<8)|p[i*2+1];
   } else if(sampleBytes==32){
      unsigned char *p=bits+x*_samplesPerPixel*4;
      for(NSInteger i=0;i<_samplesPerPixel;i++) {
         float value;
         memcpy(&value,p+i*4,sizeof(float));
         pixel[i]=(NSUInteger)(MAX(0.0f,MIN(1.0f,value))*65535.0f);
      }
   } else {
      for(NSInteger i=0;i<_samplesPerPixel;i++)
         pixel[i]=0;
   }
}

-(void)setPixel:(NSUInteger[])pixel atX:(NSInteger)x y:(NSInteger)y
{
   NSAssert(x>=0 && x<[self pixelsWide],@"x out of bounds");
   NSAssert(y>=0 && y<[self pixelsHigh],@"y out of bounds");

   [self createBitmapIfNeeded];

    if(_isPlanar) {
        NSInteger sampleBytes=_bitsPerSample/8;
        for(NSInteger i=0;i<_samplesPerPixel;i++){
            unsigned char *plane=_bitmapPlanes[i];
            if(sampleBytes==1)
                plane[(y*_bytesPerRow)+x]=(unsigned char)pixel[i];
            else if(sampleBytes==2){
                unsigned char *p=plane+(y*_bytesPerRow)+x*2;
                p[0]=(unsigned char)((pixel[i]>>8)&0xFF);
                p[1]=(unsigned char)(pixel[i]&0xFF);
            } else if(sampleBytes==4){
                unsigned char *p=plane+(y*_bytesPerRow)+x*4;
                p[0]=(unsigned char)((pixel[i]>>24)&0xFF);
                p[1]=(unsigned char)((pixel[i]>>16)&0xFF);
                p[2]=(unsigned char)((pixel[i]>>8)&0xFF);
                p[3]=(unsigned char)(pixel[i]&0xFF);
            }
        }
    } else {
        NSInteger sampleBytes=_bitsPerPixel/(_samplesPerPixel>0?_samplesPerPixel:1);
        unsigned char *bits=_bitmapPlanes[0]+_bytesPerRow*y;
        if(sampleBytes==8){
            unsigned char *p=bits+x*_samplesPerPixel;
            for(NSInteger i=0;i<_samplesPerPixel;i++)
                p[i]=(unsigned char)pixel[i];
        } else if(sampleBytes==16){
            unsigned char *p=bits+x*_samplesPerPixel*2;
            for(NSInteger i=0;i<_samplesPerPixel;i++){
                p[i*2]=(unsigned char)((pixel[i]>>8)&0xFF);
                p[i*2+1]=(unsigned char)(pixel[i]&0xFF);
            }
        } else if(sampleBytes==32){
            unsigned char *p=bits+x*_samplesPerPixel*4;
            for(NSInteger i=0;i<_samplesPerPixel;i++){
                float value=(float)((CGFloat)pixel[i]/65535.0);
                memcpy(p+i*4,&value,sizeof(float));
            }
        }
    }
}

-(NSColor *)colorAtX:(NSInteger)x y:(NSInteger)y {
   NSUInteger samples[8];
   for(int i=0;i<8;i++)
      samples[i]=0;
   [self getPixel:samples atX:x y:y];
   NSInteger count=_samplesPerPixel;
   if(count<1)
      return nil;
   if(count>8)
      count=8;
   CGFloat components[8];
   NSInteger sampleBytes;
   if(_bitmapFormat & NSFloatingPointSamplesBitmapFormat){
      sampleBytes=4;
      for(NSInteger i=0;i<count;i++)
         components[i]=(CGFloat)samples[i]/65535.0;
   } else {
      sampleBytes=_bitsPerSample;
      CGFloat maxValue=sampleBytes>=16 ? 65535.0 : (CGFloat)((1<<sampleBytes)-1);
      if(maxValue<=0.0)
         maxValue=255.0;
      for(NSInteger i=0;i<count;i++)
         components[i]=(CGFloat)samples[i]/maxValue;
   }
   BOOL alphaFirst=(_bitmapFormat & NSAlphaFirstBitmapFormat)!=0;
   if(alphaFirst && count>1){
      CGFloat alpha=components[0];
      for(NSInteger i=1;i<count;i++)
         components[i-1]=components[i];
      components[count-1]=alpha;
   }
   if(count==1)
      return [NSColor colorWithDeviceWhite:components[0] alpha:1.0];
   if(count==2)
      return [NSColor colorWithDeviceWhite:components[0] alpha:components[1]];
   if(count==3)
      return [NSColor colorWithDeviceRed:components[0] green:components[1] blue:components[2] alpha:1.0];
   return [NSColor colorWithDeviceRed:components[0] green:components[1] blue:components[2] alpha:components[3]];
}

-(void)setColor:(NSColor *)color atX:(NSInteger)x y:(NSInteger)y
{
    // Convert the color to a compatible format
   color=[color colorUsingColorSpaceName:[self colorSpaceName]];

   NSInteger i,numberOfComponents=[color numberOfComponents];
   CGFloat   components[numberOfComponents];
   NSUInteger pixels[numberOfComponents];

    // Extract the RGBA components
   [color getComponents:components];

    if(!_hasAlpha) {
        // No alpha - then drop the component count
        numberOfComponents--;
    } else {
        // Deal with the alpha component
        if((_bitmapFormat & NSAlphaNonpremultipliedBitmapFormat) == NO) { // premultiplied
            CGFloat alpha=components[numberOfComponents-1];

            // Multiply through the alpha
            for(i=0;i<numberOfComponents-1;i++) {
                components[i]*=alpha;
            }
        }

        if(_bitmapFormat&NSAlphaFirstBitmapFormat) {
            // Swap the location of the alpha component
            CGFloat alpha=components[numberOfComponents-1];

            for(i=numberOfComponents;--i>=1;) {
                components[i]=components[i-1];
            }
            components[0]=alpha;
        }
    }

    if(_bitmapFormat&NSFloatingPointSamplesBitmapFormat){
        for(i=0;i<numberOfComponents;i++) {
            ((float *)pixels)[i]=MAX(0.0f,MIN(1.0f,components[i])); // clamp just in case
        }
    } else {
        int maxValue=(1<<[self bitsPerSample])-1;

        for(i=0;i<numberOfComponents;i++){
#ifdef __LITTLE_ENDIAN__
            pixels[i]=MAX(0,MIN(maxValue,(int)(components[(numberOfComponents - 1) - i]*maxValue))); // clamp just in case
#else
            pixels[i]=MAX(0,MIN(maxValue,(int)(components[i]*maxValue))); // clamp just in case
#endif
        }
   }

   [self setPixel:pixels atX:x y:y];
}

-(id)valueForProperty:(NSString *)property {
   return [_properties objectForKey:property];
}

-(void)setProperty:(NSString *)property withValue:value {
   [_properties setObject:value forKey:property];
}

-(void)colorizeByMappingGray:(CGFloat)gray toColor:(NSColor *)color blackMapping:(NSColor *)blackMapping whiteMapping:(NSColor *)whiteMapping {
   if(color==nil)
      return;
   NSColor *target=[color colorUsingColorSpaceName:NSDeviceRGBColorSpace];
   NSColor *black=blackMapping!=nil ? [blackMapping colorUsingColorSpaceName:NSDeviceRGBColorSpace] : [NSColor blackColor];
   NSColor *white=whiteMapping!=nil ? [whiteMapping colorUsingColorSpaceName:NSDeviceRGBColorSpace] : [NSColor whiteColor];
   if(target==nil || black==nil || white==nil)
      return;
   CGFloat tc[4]={1,1,1,1},bc[4]={0,0,0,1},wc[4]={1,1,1,1};
   [target getComponents:tc];
   [black getComponents:bc];
   [white getComponents:wc];
   for(NSInteger y=0;y<_pixelsHigh;y++){
      for(NSInteger x=0;x<_pixelsWide;x++){
         NSColor *source=[self colorAtX:x y:y];
         if(source==nil)
            continue;
         NSColor *rgb=[source colorUsingColorSpaceName:NSDeviceRGBColorSpace];
         if(rgb==nil)
            continue;
         CGFloat sc[4]={0,0,0,1};
         [rgb getComponents:sc];
         CGFloat level=0.299*sc[0]+0.587*sc[1]+0.114*sc[2];
         if(gray!=0.0)
            level=level*(1.0-gray)+gray*level;
         CGFloat out[4];
         for(NSInteger i=0;i<3;i++)
            out[i]=(bc[i]+(wc[i]-bc[i])*level)*tc[i];
         out[3]=sc[3];
         NSColor *mapped=[NSColor colorWithDeviceRed:out[0] green:out[1] blue:out[2] alpha:out[3]];
         [self setColor:mapped atX:x y:y];
      }
   }
}

-(void)getCompression:(NSTIFFCompression *)compression factor:(float *)factor {
   if(compression!=NULL){
      NSNumber *value=objc_getAssociatedObject(self,&kBitmapCompressionKey);
      *compression=value!=nil ? (NSTIFFCompression)[value integerValue] : NSTIFFCompressionNone;
   }
   if(factor!=NULL){
      NSNumber *value=objc_getAssociatedObject(self,&kBitmapCompressionFactorKey);
      *factor=value!=nil ? [value floatValue] : 1.0f;
   }
}

-(void)setCompression:(NSTIFFCompression)compression factor:(float)factor {
   objc_setAssociatedObject(self,&kBitmapCompressionKey,[NSNumber numberWithInteger:(NSInteger)compression],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   objc_setAssociatedObject(self,&kBitmapCompressionFactorKey,[NSNumber numberWithFloat:factor],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)canBeCompressedUsing:(NSTIFFCompression)compression {
   switch(compression){
    case NSTIFFCompressionNone:
    case NSTIFFCompressionLZW:
    case NSTIFFCompressionJPEG:
    case NSTIFFCompressionPackBits:
    case NSTIFFCompressionNEXT:
     return YES;
    default:
     return NO;
   }
}

-(NSData *)representationUsingType:(NSBitmapImageFileType)type properties:(NSDictionary *)properties {
   CFStringRef uti;

   switch(type){

    case NSTIFFFileType:
     uti=(CFStringRef)@"public.tiff";
     break;

    case NSBMPFileType:
     uti=(CFStringRef)@"com.microsoft.bmp";
     break;

    case NSGIFFileType:
     uti=(CFStringRef)@"com.compuserve.gif";
     break;

    case NSJPEGFileType:
     uti=(CFStringRef)@"public.jpeg";
     break;

    case NSPNGFileType:
     uti=(CFStringRef)@"public.png";
     break;

    case NSJPEG2000FileType:
     uti=(CFStringRef)@"public.jpeg-2000";
     break;

    default:
     return nil;
   }

    int dpi = 72;
    if (_size.width > 0) {
        dpi = ceilf(72 * _pixelsWide / _size.width);
    }
   NSMutableData        *result=[NSMutableData data];
    // Convert the NS options to CG options - just NSImageCompressionFactor for now
    NSDictionary *CGProperties = [NSMutableDictionary dictionary];

    [CGProperties setValue: [NSNumber numberWithInt: dpi] forKey: (id)kCGImageDestinationDPI];

    if ([properties count]) {
        id compressionFactor = [properties valueForKey:NSImageCompressionFactor];
        if (compressionFactor) {
            [CGProperties setValue:compressionFactor forKey:(id)kCGImageDestinationLossyCompressionQuality];
        }
    }
   CGImageDestinationRef dest=CGImageDestinationCreateWithData((CFMutableDataRef)result,uti,1,(CFDictionaryRef)CGProperties);
   if(dest==NULL)
    return nil;

   CGImageDestinationAddImage(dest,[self CGImage],(CFDictionaryRef)CGProperties);

   CGImageDestinationFinalize(dest);
   CFRelease(dest);

   return result;
}

-(NSData *)TIFFRepresentation {
   return [self TIFFRepresentationUsingCompression:NSTIFFCompressionNone factor:0.0];
}

-(NSData *)TIFFRepresentationUsingCompression:(NSTIFFCompression)compression factor:(float)factor {
   return [[self class] TIFFRepresentationOfImageRepsInArray:[NSArray arrayWithObject:self]
                                            usingCompression:compression
                                                      factor:factor];
}

-(CGImageRef)createCGImageIfNeeded {
   if(_cgImage!=NULL)
    return CGImageRetain(_cgImage);

   if(_isPlanar){
      [self createBitmapIfNeeded];
      NSInteger sampleBytes=_bitsPerSample/8;
      NSInteger outRow=_samplesPerPixel*sampleBytes*_pixelsWide;
      unsigned char *interleaved=(unsigned char *)malloc(outRow*_pixelsHigh);
      if(interleaved==NULL)
         return NULL;
      for(NSInteger y=0;y<_pixelsHigh;y++){
         for(NSInteger x=0;x<_pixelsWide;x++){
            for(NSInteger s=0;s<_samplesPerPixel;s++){
               unsigned char *dst=interleaved+(y*outRow)+x*_samplesPerPixel*sampleBytes;
               unsigned char *src=_bitmapPlanes[s]+(y*_bytesPerRow)+x*sampleBytes;
               memcpy(dst,src,sampleBytes);
            }
         }
      }
      CGDataProviderRef provider=CGDataProviderCreateWithData(NULL,interleaved,outRow*_pixelsHigh,NSBitmapFreeInterleavedData);
      CGImageRef image=CGImageCreate(_pixelsWide,_pixelsHigh,_bitsPerSample,_bitsPerPixel,outRow,[self CGColorSpace],
         [self CGBitmapInfo],provider,NULL,NO,kCGRenderingIntentDefault);
      CGDataProviderRelease(provider);
      return image;
   }

  CGDataProviderRef provider=CGDataProviderCreateWithData(NULL,_bitmapPlanes[0],_bytesPerRow*_pixelsHigh,NULL);

  CGImageRef image=CGImageCreate(_pixelsWide,_pixelsHigh,_bitsPerPixel/_samplesPerPixel,_bitsPerPixel,_bytesPerRow,[self CGColorSpace],
     [self CGBitmapInfo],provider,NULL,NO,kCGRenderingIntentDefault);

   CGDataProviderRelease(provider);

  return image;
}

-(CGImageRef)CGImage {
   if(_cgImage!=NULL)
    return _cgImage;

   return (CGImageRef)[(id)[self createCGImageIfNeeded] autorelease];
}

-(BOOL)draw {
   CGContextRef context=NSCurrentGraphicsPort();
   NSSize size=[self size];
   CGImageRef image=[self createCGImageIfNeeded];

   CGContextDrawImage(context,NSMakeRect(0,0,size.width,size.height),image);

   CGImageRelease(image);

   return YES;
}

-(CGColorSpaceRef)CGColorSpace {
   if([_colorSpaceName isEqualToString:NSDeviceRGBColorSpace])
    return (CGColorSpaceRef)[(id)CGColorSpaceCreateDeviceRGB() autorelease];
   if([_colorSpaceName isEqualToString:NSCalibratedRGBColorSpace])
    return (CGColorSpaceRef)[(id)CGColorSpaceCreateDeviceRGB() autorelease];

   return NULL;
}

-(CGBitmapInfo)CGBitmapInfo {
   CGBitmapInfo result=kCGBitmapByteOrderDefault;

   if(![self hasAlpha])
    result|=kCGImageAlphaNone;
   else {
    if(_bitmapFormat&NSAlphaFirstBitmapFormat){
     if(_bitmapFormat&NSAlphaNonpremultipliedBitmapFormat)
      result|=kCGImageAlphaFirst;
     else
      result|=kCGImageAlphaPremultipliedFirst;
    }
    else {
     if(_bitmapFormat&NSAlphaNonpremultipliedBitmapFormat)
      result|=kCGImageAlphaLast;
     else
      result|=kCGImageAlphaPremultipliedLast;
    }
   }
   if(_bitmapFormat&NSFloatingPointSamplesBitmapFormat)
    result|=kCGBitmapFloatComponents;

   return result;
}

@end
