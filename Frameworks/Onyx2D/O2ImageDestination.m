#import <Onyx2D/O2ImageDestination.h>
#import <Onyx2D/O2Image.h>
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2Encoder_TIFF.h>
#import <Onyx2D/O2Encoder_PNG.h>
#import <Onyx2D/O2Encoder_JPG.h>
#import <Onyx2D/O2Encoder_BMP.h>
#import <Onyx2D/O2Encoder_TGA.h>
#import <Onyx2D/O2Encoder_PBM.h>
#import <Onyx2D/O2Encoder_GIF.h>

// Using the same value as CoreGraphics - that's removing the needs for conversion
const CFStringRef kO2ImageDestinationLossyCompressionQuality = (const CFStringRef)@"kCGImageDestinationLossyCompressionQuality";
const CFStringRef kO2ImageDestinationBackgroundColor = (const CFStringRef)@"kCGImageDestinationBackgroundColor";
const CFStringRef kO2ImageDestinationDPI = (const CFStringRef)@"kCGImageDestinationDPI";

@interface _O2ImageDestination : O2ImageDestination
@end

@implementation O2ImageDestination

typedef enum {
 O2ImageFileUnknown,
 O2ImageFileTIFF,
 O2ImageFileBMP,
 O2ImageFileGIF,
 O2ImageFileJPEG,
 O2ImageFilePNG,
 O2ImageFileJPEG2000,
 O2ImageFileTGA,
 O2ImageFilePBM,
} O2ImageFileType;

static O2ImageFileType fileTypeForUTI(CFStringRef uti){

   if([(NSString *)uti isEqualToString:@"public.tiff"])
    return O2ImageFileTIFF;
     
   if([(NSString *)uti isEqualToString:@"com.microsoft.bmp"])
    return O2ImageFileBMP;
     
   if([(NSString *)uti isEqualToString:@"com.compuserve.gif"])
    return O2ImageFileGIF;
     
   if([(NSString *)uti isEqualToString:@"public.jpeg"])
    return O2ImageFileJPEG;
     
   if([(NSString *)uti isEqualToString:@"public.png"])
    return O2ImageFilePNG;
     
   if([(NSString *)uti isEqualToString:@"public.jpeg-2000"])
    return O2ImageFileJPEG2000;

   if([(NSString *)uti isEqualToString:@"com.truevision.tga-image"])
    return O2ImageFileTGA;

   if([(NSString *)uti isEqualToString:@"public.pbm"])
    return O2ImageFilePBM;

   return O2ImageFileUnknown;
}

CFTypeID O2ImageDestinationGetTypeID(void) {
   return 0;
}

CFArrayRef O2ImageDestinationCopyTypeIdentifiers(void) {
   CFMutableArrayRef result=CFArrayCreateMutable(NULL,0,&kCFTypeArrayCallBacks);

   if(result==NULL)
    return NULL;
#ifdef LIBJPEG_PRESENT
   CFArrayAppendValue(result,CFSTR("public.jpeg"));
#endif
   CFArrayAppendValue(result,CFSTR("public.png"));
   CFArrayAppendValue(result,CFSTR("public.tiff"));
   CFArrayAppendValue(result,CFSTR("com.microsoft.bmp"));
   CFArrayAppendValue(result,CFSTR("com.truevision.tga-image"));
   CFArrayAppendValue(result,CFSTR("public.pbm"));
   CFArrayAppendValue(result,CFSTR("com.compuserve.gif"));
   return result;
}


O2ImageDestinationRef O2ImageDestinationCreateWithData(CFMutableDataRef data,CFStringRef type,size_t imageCount,CFDictionaryRef options) {
   O2DataConsumerRef consumer=O2DataConsumerCreateWithCFData(data);
   O2ImageDestinationRef self=O2ImageDestinationCreateWithDataConsumer(consumer,type,imageCount,options);
   O2DataConsumerRelease(consumer);
   return self;
}

O2ImageDestinationRef O2ImageDestinationCreateWithDataConsumer(O2DataConsumerRef dataConsumer,CFStringRef type,size_t imageCount,CFDictionaryRef options) {
   // Host refuses multi-image BMP/TGA/PBM destinations at creation (measured).
   if((fileTypeForUTI(type)==O2ImageFileBMP || fileTypeForUTI(type)==O2ImageFileTGA || fileTypeForUTI(type)==O2ImageFilePBM) && imageCount>1)
    return NULL;
   O2ImageDestinationRef self=NSAllocateObject([O2ImageDestination class],0,NULL);

    if (self) {
        
       self->_consumer=O2DataConsumerRetain(dataConsumer);
       self->_type=fileTypeForUTI(type);
       self->_imageCount=imageCount;
       self->_options=(options==NULL)?NULL:CFRetain(options);
       
       switch(self->_type){
       
        case O2ImageFileUnknown:
         break;
         
        case O2ImageFileTIFF:
         self->_encoder=O2TIFFEncoderCreate(self->_consumer);
         O2TIFFEncoderBegin(self->_encoder);
         break;

        case O2ImageFileBMP:
         self->_encoder=O2BMPEncoderCreate(self->_consumer);
         break;

        case O2ImageFileGIF:
         self->_encoder=O2GIFEncoderCreate(self->_consumer);
         break;

        case O2ImageFileJPEG:
    #ifdef LIBJPEG_PRESENT
         self->_encoder=O2JPGEncoderCreate(self->_consumer);
    #endif
         break;

        case O2ImageFilePNG:
         self->_encoder=O2PNGEncoderCreate(self->_consumer);
         break;

        case O2ImageFileJPEG2000:
         break;

        case O2ImageFileTGA:
         self->_encoder=O2TGAEncoderCreate(self->_consumer);
         break;

        case O2ImageFilePBM:
         self->_encoder=O2PBMEncoderCreate(self->_consumer);
         break;
       }
    }
    
   return self;
}

O2ImageDestinationRef O2ImageDestinationCreateWithURL(CFURLRef url,CFStringRef type,size_t imageCount,CFDictionaryRef options) {
   O2DataConsumerRef consumer=O2DataConsumerCreateWithURL(url);
   O2ImageDestinationRef self=O2ImageDestinationCreateWithDataConsumer(consumer,type,imageCount,options);
   O2DataConsumerRelease(consumer);
   return self;
}

void O2ImageDestinationSetProperties(O2ImageDestinationRef self,CFDictionaryRef properties) {
}

void O2ImageDestinationAddImage(O2ImageDestinationRef self,O2ImageRef image,CFDictionaryRef properties) {
   self->_imageCount--;
   
   switch(self->_type){
   
    case O2ImageFileUnknown:
     break;
     
    case O2ImageFileTIFF:
     O2TIFFEncoderWriteImage(self->_encoder,image,properties,(self->_imageCount==0)?YES:NO);
     break;

    case O2ImageFileBMP:
     O2BMPEncoderWriteImage(self->_encoder,image,properties);
     break;

    case O2ImageFileGIF:
     O2GIFEncoderWriteImage(self->_encoder,image,properties);
     break;

    case O2ImageFileJPEG:
#ifdef LIBJPEG_PRESENT
	 O2JPGEncoderWriteImage(self->_encoder,image,properties);
#endif
     break;

    case O2ImageFilePNG:
     O2PNGEncoderWriteImage(self->_encoder,image,properties);
     break;

    case O2ImageFileJPEG2000:
     break;

    case O2ImageFileTGA:
     O2TGAEncoderWriteImage(self->_encoder,image,properties);
     break;

    case O2ImageFilePBM:
     O2PBMEncoderWriteImage(self->_encoder,image,properties);
     break;
   }

}

void O2ImageDestinationAddImageFromSource(O2ImageDestinationRef self,O2ImageSourceRef imageSource,size_t index,CFDictionaryRef properties) {
   O2ImageRef image=O2ImageSourceCreateImageAtIndex(imageSource,index,NULL);
   O2ImageDestinationAddImage(self,image,properties);
   O2ImageRelease(image);
}

bool O2ImageDestinationFinalize(O2ImageDestinationRef self) {
   switch(self->_type){
   
    case O2ImageFileUnknown:
     break;
     
    case O2ImageFileTIFF:
     O2TIFFEncoderEnd(self->_encoder);
     O2TIFFEncoderDealloc(self->_encoder);
     self->_encoder=NULL;
     break;

    case O2ImageFileBMP:
     O2BMPEncoderDealloc(self->_encoder);
     self->_encoder=NULL;
     break;

    case O2ImageFileGIF:
     O2GIFEncoderDealloc(self->_encoder);
     self->_encoder=NULL;
     break;

    case O2ImageFileJPEG:
#ifdef LIBJPEG_PRESENT
	 O2JPGEncoderDealloc(self->_encoder);
	 self->_encoder=NULL;
#endif
     break;

    case O2ImageFilePNG:
     O2PNGEncoderDealloc(self->_encoder);
     self->_encoder=NULL;
     break;

    case O2ImageFileJPEG2000:
     break;

    case O2ImageFileTGA:
     O2TGAEncoderDealloc(self->_encoder);
     self->_encoder=NULL;
     break;

    case O2ImageFilePBM:
     O2PBMEncoderDealloc(self->_encoder);
     self->_encoder=NULL;
     break;
   }
	[self->_consumer release]; // This is needed so the consumer can finalize its work before we exit this function
	self->_consumer = nil;
   if (self->_options)
	   CFRelease(self->_options);
	self->_options = NULL;
	
   return TRUE;
}

@end
