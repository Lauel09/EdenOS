/*------------------------------------------------------------------------
 *
 * Derivative of the OpenVG 1.0.1 Reference Implementation
 * -------------------------------------
 *
 * Copyright (c) 2007 The Khronos Group Inc.
 * Copyright (c) 2008 Christopher J. W. Lloyd
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and /or associated documentation files
 * (the "Materials "), to deal in the Materials without restriction,
 * including without limitation the rights to use, copy, modify, merge,
 * publish, distribute, sublicense, and/or sell copies of the Materials,
 * and to permit persons to whom the Materials are furnished to do so,
 * subject to the following conditions: 
 *
 * The above copyright notice and this permission notice shall be included 
 * in all copies or substantial portions of the Materials. 
 *
 * THE MATERIALS ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 * DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 * OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE MATERIALS OR
 * THE USE OR OTHER DEALINGS IN THE MATERIALS.
 *
 *-------------------------------------------------------------------*/

#import <Onyx2D/O2Image.h>
#import <Onyx2D/O2ColorTransformCache.h>
#include <math.h>
#import <Onyx2D/O2ImageSource.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2DataProvider.h>
#import <Onyx2D/O2Exceptions.h>
#import <Foundation/NSData.h>

@implementation O2Image

ONYX2D_STATIC BOOL initFunctionsForMonochrome(O2Image *self,size_t bitsPerComponent,size_t bitsPerPixel,O2BitmapInfo bitmapInfo){
   switch(bitsPerComponent){
    case 8:
     switch(bitsPerPixel){
      case 8:
       if((bitmapInfo&kO2BitmapAlphaInfoMask)==kO2ImageAlphaOnly){
        self->_read_argb8u=O2ImageRead_A8_to_argb8u;
        return YES;
       }
       self->_read_a8u=O2ImageRead_G8_to_A8;
       self->_read_argb8u=O2ImageRead_G8_to_argb8u;
       return YES;
      case 16:
       self->_read_argb8u=O2ImageRead_GA88_to_argb8u;
       return YES;
     }
     break;

    case 16:
     switch(bitsPerPixel){
      case 16:
       switch(bitmapInfo&kO2BitmapByteOrderMask){
        case kO2BitmapByteOrder16Little:
         self->_read_argb32f=O2ImageRead_G16LE_to_argb32f;
         break;
        default:
         self->_read_argb32f=O2ImageRead_G16BE_to_argb32f;
         break;
       }
       self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
       return YES;
     }
     break;

    case 32:
     switch(bitsPerPixel){
      case 32:
       self->_read_argb32f=O2ImageRead_G32fBE_to_argb32f;
       self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
       return YES;
     }
     break;
   }
   return NO;
}


ONYX2D_STATIC BOOL initFunctionsForRGBColorSpace(O2Image *self,size_t bitsPerComponent,size_t bitsPerPixel,O2BitmapInfo bitmapInfo){   

   switch(bitsPerComponent){
   
    case 32:
     switch(bitsPerPixel){
      case 32:
       break;
      case 128:
       switch(bitmapInfo&kO2BitmapByteOrderMask){
        case kO2BitmapByteOrder16Little:
        case kO2BitmapByteOrder32Little:
         self->_read_argb32f=O2ImageRead_argb32fLittle_to_argb32f;
         self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
         return YES;
         
        case kO2BitmapByteOrder16Big:
        case kO2BitmapByteOrder32Big:
         self->_read_argb32f=O2ImageRead_argb32fBig_to_argb32f;
         self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
         return YES;
       }
     }
     break;

    case 16:
     switch(bitsPerPixel){
      case 48:
       switch(bitmapInfo&kO2BitmapAlphaInfoMask){
        case kO2ImageAlphaNone:
         switch(bitmapInfo&kO2BitmapByteOrderMask){
          case kO2BitmapByteOrder16Little:
          case kO2BitmapByteOrder32Little:
           self->_read_argb32f=O2ImageRead_RGB48LE_to_argb32f;
           break;
          default:
           self->_read_argb32f=O2ImageRead_RGB48BE_to_argb32f;
           break;
         }
         self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
         return YES;
       }
       break;
      case 64:
       switch(bitmapInfo&kO2BitmapAlphaInfoMask){
        case kO2ImageAlphaLast:
        case kO2ImageAlphaPremultipliedLast:
        case kO2ImageAlphaNoneSkipLast:
         switch(bitmapInfo&kO2BitmapByteOrderMask){
          case kO2BitmapByteOrder16Little:
          case kO2BitmapByteOrder32Little:
           self->_read_argb32f=O2ImageRead_RGBA64LE_to_argb32f;
           break;
          default:
           self->_read_argb32f=O2ImageRead_RGBA64BE_to_argb32f;
           break;
         }
         self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
         return YES;
       }
       break;
     }
     break;
        
    case  8:
     switch(bitsPerPixel){
     
      case 8:
       self->_read_a8u=O2ImageRead_G8_to_A8;
       self->_read_argb8u=O2ImageRead_G8_to_argb8u;
       return YES;
      
      case 16:
       self->_read_argb8u=O2ImageRead_GA88_to_argb8u;
       return YES;
       
      case 24:
       switch(bitmapInfo&kO2BitmapAlphaInfoMask){
        case kO2ImageAlphaNone:
			   switch(bitmapInfo&kO2BitmapByteOrderMask){
				   case kO2BitmapByteOrder16Little:
				   case kO2BitmapByteOrder32Little:
					   self->_read_argb8u=O2ImageRead_BGR888_to_argb8u;
					   return YES;
					   
				   case kO2BitmapByteOrder16Big:
				   case kO2BitmapByteOrder32Big:
				   case kO2BitmapByteOrderDefault:
					   self->_read_argb8u=O2ImageRead_RGB888_to_argb8u;
					   return YES;
			   }
			   return YES;
       }
       break;
       
      case 32:
        switch(bitmapInfo&kO2BitmapAlphaInfoMask){
         case kO2ImageAlphaNone:
          break;
          
         case kO2ImageAlphaLast:
         case kO2ImageAlphaPremultipliedLast:
          switch(bitmapInfo&kO2BitmapByteOrderMask){
           case kO2BitmapByteOrder16Little:
           case kO2BitmapByteOrder32Little:
            self->_read_argb8u=O2ImageRead_ABGR8888_to_argb8u;
            return YES;

           case kO2BitmapByteOrder16Big:
           case kO2BitmapByteOrder32Big:
           case kO2BitmapByteOrderDefault:
            self->_read_argb8u=O2ImageRead_RGBA8888_to_argb8u;
            return YES;
          }
          break;

         case kO2ImageAlphaPremultipliedFirst:
         case kO2ImageAlphaFirst:
          switch(bitmapInfo&kO2BitmapByteOrderMask){
           case kO2BitmapByteOrder16Little:
           case kO2BitmapByteOrder32Little:
            self->_read_argb8u=O2ImageRead_BGRA8888_to_argb8u;
            return YES;

           case kO2BitmapByteOrder16Big:
           case kO2BitmapByteOrder32Big:
           case kO2BitmapByteOrderDefault:
            self->_read_argb8u=O2ImageRead_ARGB8888_to_argb8u;
            return YES;
          }
          break;
          
         case kO2ImageAlphaNoneSkipLast:
          switch(bitmapInfo&kO2BitmapByteOrderMask){
           case kO2BitmapByteOrder16Little:
           case kO2BitmapByteOrder32Little:
            self->_read_argb8u=O2ImageRead_ABGR8888_to_argb8u;
            return YES;

           case kO2BitmapByteOrder16Big:
           case kO2BitmapByteOrder32Big:
           case kO2BitmapByteOrderDefault:
            self->_read_argb8u=O2ImageRead_RGBA8888_to_argb8u;
            return YES;
          }
          break;

         case kO2ImageAlphaNoneSkipFirst:
          switch(bitmapInfo&kO2BitmapByteOrderMask){
           
           case kO2BitmapByteOrder16Little:
           case kO2BitmapByteOrder32Little:
            self->_read_argb8u=O2ImageRead_BGRX8888_to_argb8u;
            return YES;

           case kO2BitmapByteOrder16Big:
           case kO2BitmapByteOrder32Big:
            self->_read_argb8u=O2ImageRead_XRGB8888_to_argb8u;
            return YES;
          }
          break;
        }
              
        break;
     }
     break;
    
    case 5:
     switch(bitsPerPixel){
     
      case 16:
       if(bitmapInfo==(kO2BitmapByteOrder16Little|kO2ImageAlphaNoneSkipFirst)){
        self->_read_argb8u=O2ImageRead_G3B5X1R5G2_to_argb8u;
        return YES;
       }
       break;
     }
     break;
     
    case  4:
     switch(bitsPerPixel){
      case 4:
       break;
      case 12:
       break;
      case 16:
       switch(bitmapInfo&kO2BitmapByteOrderMask){
        case kO2BitmapByteOrder16Little:
        case kO2BitmapByteOrder32Little:
         self->_read_argb8u=O2ImageRead_BARG4444_to_argb8u;
         return YES;
         
        case kO2BitmapByteOrder16Big:
        case kO2BitmapByteOrder32Big:
         self->_read_argb8u=O2ImageRead_RGBA4444_to_argb8u;
         return YES;
       }

       return YES;
     }
     break;
     
    case  2:
     switch(bitsPerPixel){
      case 2:
       break;
      case 6:
       break;
      case 8:
       self->_read_argb8u=O2ImageRead_RGBA2222_to_argb8u;
       return YES;
     }
     break;

    case  1:
     switch(bitsPerPixel){
      case 1:
    //   self->_read_argb32f=O2ImageReadPixelSpan_01;
     //  return YES;
       
      case 3:
       break;
     }
     break;
   }
   return NO;
      
}

ONYX2D_STATIC BOOL initFunctionsForCMYKColorSpace(O2Image *self,size_t bitsPerComponent,size_t bitsPerPixel,O2BitmapInfo bitmapInfo){   
   switch(bitsPerComponent){
        
    case  8:
     switch(bitsPerPixel){
     
      case 32:
        switch(bitmapInfo&kO2BitmapByteOrderMask){
         case kO2BitmapByteOrder16Big:
         case kO2BitmapByteOrder32Big:
          self->_read_argb8u=O2ImageRead_CMYK8888_to_argb8u;
          return YES;
        }
       break;
     }
     break;

    case 16:
     switch(bitsPerPixel){
      case 64:
       self->_read_argb32f=O2ImageRead_CMYK64BE_to_argb32f;
       self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
       return YES;
     }
     break;

    case 32:
     switch(bitsPerPixel){
      case 128:
       self->_read_argb32f=O2ImageRead_CMYK32fBE_to_argb32f;
       self->_read_argb8u=O2ImageRead_argb32f_to_argb8u;
       return YES;
     }
     break;
   }
   return NO;
}

ONYX2D_STATIC BOOL initFunctionsForIndexedColorSpace(O2Image *self,size_t bitsPerComponent,size_t bitsPerPixel,O2ColorSpaceRef colorSpace,O2BitmapInfo bitmapInfo){

   switch([[(O2ColorSpace_indexed *)colorSpace baseColorSpace] type]){

    case kO2ColorSpaceModelRGB:
     self->_read_argb8u=O2ImageRead_I8_to_argb8u;
     return YES;
    
    default:
     return NO;
   }
}

ONYX2D_STATIC BOOL initFunctionsForParameters(O2Image *self,size_t bitsPerComponent,size_t bitsPerPixel,O2ColorSpaceRef colorSpace,O2BitmapInfo bitmapInfo){

   self->_read_a8u=O2Image_read_a8u_src_argb8u;
   self->_read_a32f=O2ImageRead_ANY_to_A8_to_Af;
   self->_read_argb32f=O2ImageRead_ANY_to_argb8u_to_argb32f;

	if((bitmapInfo&kO2BitmapByteOrderMask)==kO2BitmapByteOrderDefault) {
		switch(bitmapInfo&kO2BitmapAlphaInfoMask){
		case kO2ImageAlphaLast:
		case kO2ImageAlphaPremultipliedLast:
		case kO2ImageAlphaFirst:
		case kO2ImageAlphaNoneSkipLast:
		case kO2ImageAlphaNoneSkipFirst:
		case kO2ImageAlphaNone:
			bitmapInfo|=kO2BitmapByteOrder32Big;
			break;

		default:
#ifdef __LITTLE_ENDIAN__
			bitmapInfo|=kO2BitmapByteOrder32Little;
#else
			bitmapInfo|=kO2BitmapByteOrder32Big;
#endif
		}
	}
	
   switch([colorSpace type]){
    case kO2ColorSpaceModelMonochrome:
     return initFunctionsForMonochrome(self,bitsPerComponent,bitsPerPixel,bitmapInfo);
    case kO2ColorSpaceModelRGB:
     return initFunctionsForRGBColorSpace(self,bitsPerComponent,bitsPerPixel,bitmapInfo);
    case kO2ColorSpaceModelCMYK:
     return initFunctionsForCMYKColorSpace(self,bitsPerComponent,bitsPerPixel,bitmapInfo);
    case kO2ColorSpaceModelIndexed:
     return initFunctionsForIndexedColorSpace(self,bitsPerComponent,bitsPerPixel,colorSpace,bitmapInfo);
    default:
     return NO;
   }
   
      
}

-initWithWidth:(size_t)width
        height:(size_t)height
bitsPerComponent:(size_t)bitsPerComponent
  bitsPerPixel:(size_t)bitsPerPixel
   bytesPerRow:(size_t)bytesPerRow
    colorSpace:(O2ColorSpaceRef)colorSpace
    bitmapInfo:(O2BitmapInfo)bitmapInfo
       decoder:(O2ImageDecoder *)decoder
      provider:(O2DataProvider *)provider
        decode:(const O2Float *)decode
   interpolate:(BOOL)interpolate 
renderingIntent:(O2ColorRenderingIntent)renderingIntent {
   _width=width;
   _height=height;
   _bitsPerComponent=bitsPerComponent;
   _bitsPerPixel=bitsPerPixel;
   _bytesPerRow=bytesPerRow;
   _colorSpace=[colorSpace retain];
   _bitmapInfo=bitmapInfo;
    _decoder=[decoder retain];
   _provider=[provider retain];
   /* Callers own their decode buffers, so keep a copy of the 16 slots every
      CG entry point converts into (CGDecodeToO2). */
   if(decode!=NULL){
    size_t i;
    O2Float *copy=NSZoneMalloc(NULL,sizeof(O2Float)*16);

    for(i=0;i<16;i++)
     copy[i]=decode[i];
    _decode=copy;
   } else
    _decode=NULL;
   _cgDecode=NULL;
   _interpolate=interpolate;
   _isMask=NO;
   _renderingIntent=renderingIntent;
   _mask=nil;
   
    _directBytes=NULL;
    _directLength=0;

   _clampExternalPixels=NO; // only do this if premultiplied format
   if(!initFunctionsForParameters(self,bitsPerComponent,bitsPerPixel,colorSpace,bitmapInfo)){
    NSLog(@"O2Image failed to init with bpc=%zu, bpp=%zu,colorSpace=%@,bitmapInfo=0x%0X",bitsPerComponent,bitsPerPixel,colorSpace,bitmapInfo);
    [self dealloc];
    return nil;
   }
       
   return self;
}

/* The PNG/JPEG codecs live in the image-source classes; a data-provider
   decode is the source's image at index 0.  Apple applies decode,
   interpolate and renderingIntent to the decoded image; the probe passes
   defaults, so only those are carried by the source's own image. */
static O2Image *O2ImageDecodedFromProvider(O2DataProvider *provider) {
   O2ImageSourceRef source=[O2ImageSource newImageSourceWithDataProvider:provider options:NULL];
   O2Image *result=nil;

   if(source!=nil){
    result=(O2Image *)O2ImageSourceCreateImageAtIndex(source,0,NULL);
    [source release];
   }
   return result;
}

-initWithJPEGDataProvider:(O2DataProvider *)jpegProvider decode:(const O2Float *)decode interpolate:(BOOL)interpolate renderingIntent:(O2ColorRenderingIntent)renderingIntent {
   O2Image *decoded=O2ImageDecodedFromProvider(jpegProvider);

   [self release];
   return decoded;
}

-initWithPNGDataProvider:(O2DataProvider *)pngProvider decode:(const O2Float *)decode interpolate:(BOOL)interpolate renderingIntent:(O2ColorRenderingIntent)renderingIntent {
   O2Image *decoded=O2ImageDecodedFromProvider(pngProvider);

   [self release];
   return decoded;
}

-initMaskWithWidth:(size_t)width height:(size_t)height bitsPerComponent:(size_t)bitsPerComponent bitsPerPixel:(size_t)bitsPerPixel bytesPerRow:(size_t)bytesPerRow provider:(O2DataProvider *)provider decode:(const float *)decode interpolate:(BOOL)interpolate {
   O2ColorSpaceRef gray=O2ColorSpaceCreateDeviceGray();
   
    if((self=[self initWithWidth:width height:height bitsPerComponent:bitsPerComponent bitsPerPixel:bitsPerPixel bytesPerRow:bytesPerRow colorSpace:gray bitmapInfo:kO2ImageAlphaNone decoder:NULL provider:provider decode:decode interpolate:interpolate renderingIntent:kO2RenderingIntentDefault])==nil){
    O2ColorSpaceRelease(gray);
    return nil;
   }
   
   O2ColorSpaceRelease(gray);
   _isMask=YES;
   return self;
}

-(void)dealloc {
   [_colorSpace release];
    [_decoder release];
   [_provider release];
   if(_decode!=NULL)
    NSZoneFree(NULL,_decode);
   if(_cgDecode!=NULL)
    NSZoneFree(NULL,_cgDecode);
   [_mask release];
   [_directData release];
   [super dealloc];
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-(O2Image *)copyWithColorSpace:(O2ColorSpaceRef)colorSpace {
   if(colorSpace==NULL)
    return nil;
   if(O2ColorSpaceGetModel(colorSpace)!=O2ColorSpaceGetModel(_colorSpace)){
    O2UnimplementedMethod();
    return nil;
   }
   return [[O2Image alloc] initWithWidth:_width height:_height bitsPerComponent:_bitsPerComponent bitsPerPixel:_bitsPerPixel bytesPerRow:_bytesPerRow colorSpace:colorSpace bitmapInfo:_bitmapInfo decoder:_decoder provider:_provider decode:_decode interpolate:_interpolate renderingIntent:_renderingIntent];
}

-(void)setMask:(O2Image *)image {
   [image retain];
   [_mask release];
   _mask=image;
}

-copyWithMask:(O2Image *)image {
   O2Image *result;
   if(image==nil || !O2ImageIsMask(image))
    return nil;
   result=[[O2Image alloc] initWithWidth:_width height:_height bitsPerComponent:_bitsPerComponent bitsPerPixel:_bitsPerPixel bytesPerRow:_bytesPerRow colorSpace:_colorSpace bitmapInfo:_bitmapInfo decoder:_decoder provider:_provider decode:_decode interpolate:_interpolate renderingIntent:_renderingIntent];
   [result setMask:image];
   return result;
}

-copyWithMaskingColors:(const O2Float *)components {
   if (components == NULL || _colorSpace == nil || _isMask || _width == 0 || _height == 0)
    return nil;

   O2ImageAlphaInfo alphaInfo = _bitmapInfo & kO2BitmapAlphaInfoMask;
   if (alphaInfo != kO2ImageAlphaNone &&
       alphaInfo != kO2ImageAlphaNoneSkipLast &&
       alphaInfo != kO2ImageAlphaNoneSkipFirst)
    return nil;

   size_t nComp = O2ColorSpaceGetNumberOfComponents(_colorSpace);
   if (nComp == 0 || nComp > 4)
    return nil;

   size_t maskLen = _width * _height;
   uint8_t *maskBytes = (uint8_t *)malloc(maskLen);
   if (maskBytes == NULL)
    return nil;

   O2ColorSpaceModel model = O2ColorSpaceGetModel(_colorSpace);
   BOOL isFloat = (_bitmapInfo & kO2BitmapFloatComponents) != 0;
   double maxVal = (_bitsPerComponent == 16) ? 65535.0
                 : ((_bitsPerComponent == 8) ? 255.0 : (double)((1u << _bitsPerComponent) - 1u));

   O2argb8u *span8 = NULL;
   O2argb32f *span32f = NULL;
   BOOL useCMYKDirect = (model == kO2ColorSpaceModelCMYK && _bitsPerComponent == 8 && _bitsPerPixel == 32);
   BOOL use8u = (!useCMYKDirect && !isFloat && _bitsPerComponent == 8);
   if (use8u) {
    span8 = (O2argb8u *)malloc(_width * sizeof(O2argb8u));
    if (span8 == NULL) {
     free(maskBytes);
     return nil;
    }
   } else if (!useCMYKDirect) {
    span32f = (O2argb32f *)malloc(_width * sizeof(O2argb32f));
    if (span32f == NULL) {
     free(maskBytes);
     return nil;
    }
   }

   for (size_t y = 0; y < _height; y++) {
    uint8_t *maskRow = maskBytes + y * _width;
    if (useCMYKDirect) {
     const uint8_t *scanline = (const uint8_t *)scanlineAtY(self, (int)y);
     for (size_t x = 0; x < _width; x++) {
      if (scanline == NULL) {
       maskRow[x] = 0xFF;
       continue;
      }
      BOOL masked = YES;
      for (size_t c = 0; c < 4; c++) {
       double v = (double)scanline[x * 4 + c];
       if (v < (double)components[2 * c] || v > (double)components[2 * c + 1]) {
        masked = NO;
        break;
       }
      }
      maskRow[x] = masked ? 0x00 : 0xFF;
     }
    } else if (use8u) {
     O2argb8u *row = self->_read_argb8u(self, 0, (int)y, span8, (int)_width);
     if (row == NULL)
      row = span8;
     for (size_t x = 0; x < _width; x++) {
      double vals[3] = { (double)row[x].r, (double)row[x].g, (double)row[x].b };
      BOOL masked = YES;
      for (size_t c = 0; c < nComp && c < 3; c++) {
       if (vals[c] < (double)components[2 * c] || vals[c] > (double)components[2 * c + 1]) {
        masked = NO;
        break;
       }
      }
      maskRow[x] = masked ? 0x00 : 0xFF;
     }
    } else {
     O2argb32f *row = self->_read_argb32f(self, 0, (int)y, span32f, (int)_width);
     if (row == NULL)
      row = span32f;
     for (size_t x = 0; x < _width; x++) {
      double vals[3] = { (double)row[x].r, (double)row[x].g, (double)row[x].b };
      BOOL masked = YES;
      for (size_t c = 0; c < nComp && c < 3; c++) {
       double v = isFloat ? vals[c] : floor(vals[c] * maxVal + 0.5);
       if (v < (double)components[2 * c] || v > (double)components[2 * c + 1]) {
        masked = NO;
        break;
       }
      }
      maskRow[x] = masked ? 0x00 : 0xFF;
     }
    }
   }

   free(span8);
   free(span32f);

   NSData *maskData = [NSData dataWithBytesNoCopy:maskBytes length:maskLen freeWhenDone:YES];
   O2DataProviderRef provider = O2DataProviderCreateWithCFData((CFDataRef)maskData);
   O2ImageRef mask = O2ImageMaskCreate(_width, _height, 8, 8, _width, provider, NULL, _interpolate);
   O2DataProviderRelease(provider);
   if (mask == nil)
    return nil;
   O2ImageRef result = [self copyWithMask:mask];
   O2ImageRelease(mask);
   return result;
}

ONYX2D_STATIC_INLINE const void *directBytes(O2Image *self){
   if(self->_directBytes==NULL){
    if([self->_provider isDirectAccess]){
     self->_directData=[[self->_provider data] retain];
     self->_directBytes=[self->_provider bytes];
     self->_directLength=[self->_provider length];
   }
    else {
     self->_directData=(NSData *)O2DataProviderCopyData(self->_provider);
     self->_directBytes=[self->_directData bytes];
     self->_directLength=[self->_directData length];
    }
   }
   return self->_directBytes;
}

ONYX2D_STATIC_INLINE const void *scanlineAtY(O2Image *self,int y){
   const void *bytes=directBytes(self);
   if(bytes==NULL || self->_bytesPerRow==0 || y<0 || (size_t)y>=self->_height)
    return NULL;
   size_t offset=(size_t)y*self->_bytesPerRow;
   if(offset>self->_directLength || self->_bytesPerRow>self->_directLength-offset)
    return NULL;
   return bytes+offset;
}

-(NSData *)directData {
   directBytes(self);
   return _directData;
}

-(const void *)directBytes {
   return directBytes(self);
}

-(void)releaseDirectDataIfPossible {
   if(![_provider isDirectAccess]){
    [_directData release];
    _directData=nil;
    _directBytes=NULL;
    _directLength=0;
   }
}

O2ImageRef O2ImageCreate(size_t width,size_t height,size_t bitsPerComponent,size_t bitsPerPixel,size_t bytesPerRow,O2ColorSpaceRef colorSpace,O2BitmapInfo bitmapInfo,O2DataProviderRef dataProvider,const O2Float *decode,BOOL shouldInterpolate,O2ColorRenderingIntent renderingIntent) {
    return [[O2Image alloc] initWithWidth:width height:height bitsPerComponent:bitsPerComponent bitsPerPixel:bitsPerPixel bytesPerRow:bytesPerRow colorSpace:colorSpace bitmapInfo:bitmapInfo decoder:NULL provider:dataProvider decode:decode interpolate:shouldInterpolate renderingIntent:renderingIntent];
}

O2ImageRef O2ImageCreateWithCGFloatDecode(size_t width,size_t height,size_t bitsPerComponent,size_t bitsPerPixel,size_t bytesPerRow,O2ColorSpaceRef colorSpace,O2BitmapInfo bitmapInfo,O2DataProviderRef dataProvider,const CGFloat *decode,size_t decodeCount,BOOL shouldInterpolate,O2ColorRenderingIntent renderingIntent) {
   O2Float *converted=NULL;
   O2ImageRef result;
   if(decode!=NULL){
    converted=NSZoneMalloc(NULL,sizeof(O2Float)*decodeCount);
    for(size_t i=0;i<decodeCount;i++)
     converted[i]=(O2Float)decode[i];
   }
   result=O2ImageCreate(width,height,bitsPerComponent,bitsPerPixel,bytesPerRow,colorSpace,bitmapInfo,dataProvider,converted,shouldInterpolate,renderingIntent);
   if(result!=NULL && decode!=NULL){
    result->_cgDecode=NSZoneMalloc(NULL,sizeof(CGFloat)*decodeCount);
    for(size_t i=0;i<decodeCount;i++)
     result->_cgDecode[i]=decode[i];
   }
   if(converted!=NULL)
    NSZoneFree(NULL,converted);
   return result;
}

O2ImageRef O2ImageMaskCreate(size_t width,size_t height,size_t bitsPerComponent,size_t bitsPerPixel,size_t bytesPerRow,O2DataProviderRef dataProvider,const O2Float *decode,BOOL shouldInterpolate) {
   return [[O2Image alloc] initMaskWithWidth:width height:height bitsPerComponent:bitsPerComponent bitsPerPixel:bitsPerPixel bytesPerRow:bytesPerRow provider:dataProvider decode:decode interpolate:shouldInterpolate];
}

O2ImageRef O2ImageCreateCopy(O2ImageRef self) {
   return [self copy];
}

O2ImageRef O2ImageCreateCopyWithColorSpace(O2ImageRef self,O2ColorSpaceRef colorSpace) {
   return [self copyWithColorSpace:colorSpace];
}

O2ImageRef O2ImageCreateWithJPEGDataProvider(O2DataProviderRef jpegProvider,const O2Float *decode,BOOL interpolate,O2ColorRenderingIntent renderingIntent) {
   return [[O2Image alloc] initWithJPEGDataProvider:jpegProvider decode:decode interpolate:interpolate renderingIntent:renderingIntent];
}

O2ImageRef O2ImageCreateWithPNGDataProvider(O2DataProviderRef pngProvider,const O2Float *decode,BOOL interpolate,O2ColorRenderingIntent renderingIntent) {
   return [[O2Image alloc] initWithPNGDataProvider:pngProvider decode:decode interpolate:interpolate renderingIntent:renderingIntent];
}

O2ImageRef O2ImageCreateWithImageInRect(O2ImageRef self,O2Rect rect) {
   if (self == NULL || self->_width == 0 || self->_height == 0)
    return NULL;
   if (rect.size.width <= 0 || rect.size.height <= 0)
    return NULL;

   rect = O2RectIntegral(rect);
   double x0 = rect.origin.x;
   double y0 = rect.origin.y;
   double x1 = x0 + rect.size.width;
   double y1 = y0 + rect.size.height;
   if (x0 < 0.0)
    x0 = 0.0;
   if (y0 < 0.0)
    y0 = 0.0;
   if (x1 > (double)self->_width)
    x1 = (double)self->_width;
   if (y1 > (double)self->_height)
    y1 = (double)self->_height;
   if (x1 <= x0 || y1 <= y0)
    return NULL;

   size_t         x = (size_t)x0;
   size_t         y = (size_t)y0;
   size_t         width = (size_t)(x1 - x0);
   size_t         height = (size_t)(y1 - y0);
   size_t         childBytesPerRow = (width * self->_bitsPerPixel + 7) / 8;
   const uint8_t *pixelBytes = directBytes(self);
   if (pixelBytes == NULL || childBytesPerRow == 0)
    return NULL;

   uint8_t       *childPixelBytes = (uint8_t *)calloc(height, childBytesPerRow);
   if (childPixelBytes == NULL)
    return NULL;
   size_t         childIndex = 0;
   size_t         rowOffsetBytes = (x * self->_bitsPerPixel) / 8;

   for (size_t row = 0; row < height; row++) {
    size_t srcRowBase = (y + row) * self->_bytesPerRow;
    size_t srcStart = srcRowBase + rowOffsetBytes;
    if (srcStart < self->_directLength) {
     size_t avail = self->_directLength - srcStart;
     size_t toCopy = (childBytesPerRow < avail) ? childBytesPerRow : avail;
     memcpy(childPixelBytes + childIndex, pixelBytes + srcStart, toCopy);
    }
    childIndex += childBytesPerRow;
   }

   NSData *data = [NSData dataWithBytesNoCopy:childPixelBytes length:childIndex freeWhenDone:YES];
   O2DataProviderRef provider = O2DataProviderCreateWithCFData((CFDataRef)data);

   O2ImageRef result = O2ImageCreate(width, height, self->_bitsPerComponent, self->_bitsPerPixel, childBytesPerRow, self->_colorSpace, self->_bitmapInfo, provider, self->_decode, self->_interpolate, self->_renderingIntent);

   O2DataProviderRelease(provider);

   return result;
}

O2ImageRef O2ImageCreateWithMask(O2ImageRef self,O2ImageRef mask) {
   return [self copyWithMask:mask];
}

O2ImageRef O2ImageCreateWithMaskingColors(O2ImageRef self,const O2Float *components) {
   return [self copyWithMaskingColors:components];
}

O2ImageRef O2ImageRetain(O2ImageRef self) {
   return (self!=NULL)?(O2ImageRef)CFRetain(self):NULL;
}

void O2ImageRelease(O2ImageRef self) {
   if(self!=NULL)
    CFRelease(self);
}

BOOL O2ImageIsMask(O2ImageRef self) {
   if(self==NULL)
    return NO;
    
   return self->_isMask;
}

size_t O2ImageGetWidth(O2Image *self) {
   if(self==NULL)
    return 0;

   return self->_width;
}

size_t O2ImageGetHeight(O2Image *self) {
   if(self==NULL)
    return 0;

   return self->_height;
}

size_t O2ImageGetBitsPerComponent(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_bitsPerComponent;
}

size_t O2ImageGetBitsPerPixel(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_bitsPerPixel;
}

size_t O2ImageGetBytesPerRow(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_bytesPerRow;
}

O2ColorSpaceRef O2ImageGetColorSpace(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_colorSpace;
}

O2ImageAlphaInfo O2ImageGetAlphaInfo(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_bitmapInfo&kO2BitmapAlphaInfoMask;
}

/* _read_argb8u consumers (paint pipeline, encoders) expect premultiplied
   samples: unassociated alpha must be premultiplied and a skipped alpha byte
   must not make an opaque image transparent. */
ONYX2D_STATIC void O2ImageNormalizeArgb8u(O2Image *self,O2argb8u *span,int length){
   O2ImageAlphaInfo alphaInfo=O2ImageGetAlphaInfo(self);
   int i;

   switch(alphaInfo){
    case kO2ImageAlphaNone:
    case kO2ImageAlphaNoneSkipLast:
    case kO2ImageAlphaNoneSkipFirst:
     for(i=0;i<length;i++)
      span[i].a=255;
     break;

    case kO2ImageAlphaLast:
    case kO2ImageAlphaFirst:
     for(i=0;i<length;i++){
      uint8_t a=span[i].a;
      span[i].r=O2Image_8u_mul_8u_div_255(span[i].r,a);
      span[i].g=O2Image_8u_mul_8u_div_255(span[i].g,a);
      span[i].b=O2Image_8u_mul_8u_div_255(span[i].b,a);
     }
     break;

    default:
     break;
   }
}

O2DataProviderRef O2ImageGetDataProvider(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_provider;
}

const O2Float *O2ImageGetDecode(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_decode;
}

const CGFloat *O2ImageGetCGFloatDecode(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_cgDecode;
}

BOOL O2ImageGetShouldInterpolate(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_interpolate;
}

O2ColorRenderingIntent O2ImageGetRenderingIntent(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_renderingIntent;
}

O2BitmapInfo O2ImageGetBitmapInfo(O2ImageRef self) {
   if(self==NULL)
    return 0;

   return self->_bitmapInfo;
}

O2ImageRef O2ImageGetMask(O2ImageRef self) {
   if(self==NULL)
    return 0;
   
   return self->_mask;
}

O2ImageDecoderRef O2ImageGetImageDecoder(O2ImageRef self) {
    if(self==NULL)
        return NULL;
    
    return self->_decoder;
}

O2argb32f *O2ImageRead_ANY_to_argb8u_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   O2argb8u *span8888=__builtin_alloca(length*sizeof(O2argb8u));
   O2argb8u *direct=self->_read_argb8u(self,x,y,span8888,length);
   
   if(direct!=NULL)
    span8888=direct;

   /* _read_argb8u already normalizes straight alpha (AlphaLast / AlphaFirst)
      and skipped alpha via O2ImageNormalizeArgb8u, so do not premultiply twice. */
   O2ImageAlphaInfo alphaInfo=O2ImageGetAlphaInfo(self);
   BOOL opaque=(alphaInfo==kO2ImageAlphaNone || alphaInfo==kO2ImageAlphaNoneSkipLast || alphaInfo==kO2ImageAlphaNoneSkipFirst);

   int i;
   for(i=0;i<length;i++){
    O2argb32f  result;
    
    result.r = O2Float32FromByte(span8888[i].r);
    result.g = O2Float32FromByte(span8888[i].g);
    result.b = O2Float32FromByte(span8888[i].b);
    result.a = opaque ? 1.0f : O2Float32FromByte(span8888[i].a);
    *span++=result;
   }
   return NULL;
}

float bytesLittleToFloat(const unsigned char *scanline){
   union {
    unsigned char bytes[4];
    float         f;
   } u;

#ifdef __LITTLE_ENDIAN__   
   u.bytes[0]=scanline[0];
   u.bytes[1]=scanline[1];
   u.bytes[2]=scanline[2];
   u.bytes[3]=scanline[3];
#else
   u.bytes[0]=scanline[3];
   u.bytes[1]=scanline[2];
   u.bytes[2]=scanline[1];
   u.bytes[3]=scanline[0];
#endif

   return u.f;
}

O2argb32f *O2ImageRead_argb32fLittle_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;
    
   scanline+=x*16;
   for(i=0;i<length;i++){
    O2argb32f result;
    
    result.r=bytesLittleToFloat(scanline);
    scanline+=4;
    result.g=bytesLittleToFloat(scanline);
    scanline+=4;
    result.b=bytesLittleToFloat(scanline);
    scanline+=4;
    result.a=bytesLittleToFloat(scanline);
    scanline+=4;
        
    *span++=result;
   }
   return NULL;
}

float bytesBigToFloat(const unsigned char *scanline){
   union {
    unsigned char bytes[4];
    float         f;
   } u;

#ifdef __BIG_ENDIAN__   
   u.bytes[0]=scanline[0];
   u.bytes[1]=scanline[1];
   u.bytes[2]=scanline[2];
   u.bytes[3]=scanline[3];
#else
   u.bytes[0]=scanline[3];
   u.bytes[1]=scanline[2];
   u.bytes[2]=scanline[1];
   u.bytes[3]=scanline[0];
#endif

   return u.f;
}

static O2Float shortBigToFloat(const uint8_t *p){
   return (O2Float)((p[0]<<8)|p[1])/(O2Float)0xFFFF;
}

static O2Float shortLittleToFloat(const uint8_t *p){
   return (O2Float)((p[1]<<8)|p[0])/(O2Float)0xFFFF;
}

O2argb32f *O2ImageRead_RGBA64BE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   O2ImageAlphaInfo alphaInfo = self->_bitmapInfo & kO2BitmapAlphaInfoMask;
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*8;
   for(i=0;i<length;i++){
    O2argb32f result;

    result.r=shortBigToFloat(scanline); scanline+=2;
    result.g=shortBigToFloat(scanline); scanline+=2;
    result.b=shortBigToFloat(scanline); scanline+=2;
    result.a=(alphaInfo==kO2ImageAlphaNoneSkipLast) ? 1.0f : shortBigToFloat(scanline); scanline+=2;
    if(alphaInfo==kO2ImageAlphaLast){
     result.r *= result.a;
     result.g *= result.a;
     result.b *= result.a;
    }
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_RGBA64LE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   O2ImageAlphaInfo alphaInfo = self->_bitmapInfo & kO2BitmapAlphaInfoMask;
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*8;
   for(i=0;i<length;i++){
    O2argb32f result;

    result.r=shortLittleToFloat(scanline); scanline+=2;
    result.g=shortLittleToFloat(scanline); scanline+=2;
    result.b=shortLittleToFloat(scanline); scanline+=2;
    result.a=(alphaInfo==kO2ImageAlphaNoneSkipLast) ? 1.0f : shortLittleToFloat(scanline); scanline+=2;
    if(alphaInfo==kO2ImageAlphaLast){
     result.r *= result.a;
     result.g *= result.a;
     result.b *= result.a;
    }
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_RGB48BE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*6;
   for(i=0;i<length;i++){
    O2argb32f result;

    result.r=shortBigToFloat(scanline); scanline+=2;
    result.g=shortBigToFloat(scanline); scanline+=2;
    result.b=shortBigToFloat(scanline); scanline+=2;
    result.a=1.0f;
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_RGB48LE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*6;
   for(i=0;i<length;i++){
    O2argb32f result;

    result.r=shortLittleToFloat(scanline); scanline+=2;
    result.g=shortLittleToFloat(scanline); scanline+=2;
    result.b=shortLittleToFloat(scanline); scanline+=2;
    result.a=1.0f;
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_G16BE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*2;
   for(i=0;i<length;i++){
    O2argb32f result;
    O2Float l=shortBigToFloat(scanline);

    result.r=l;
    result.g=l;
    result.b=l;
    result.a=1.0f;
    scanline+=2;
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_G16LE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*2;
   for(i=0;i<length;i++){
    O2argb32f result;
    O2Float l=shortLittleToFloat(scanline);

    result.r=l;
    result.g=l;
    result.b=l;
    result.a=1.0f;
    scanline+=2;
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_G32fBE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*4;
   for(i=0;i<length;i++){
    O2argb32f result;
    O2Float l=bytesBigToFloat(scanline);

    result.r=l;
    result.g=l;
    result.b=l;
    result.a=1.0f;
    scanline+=4;
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_CMYK64BE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*8;
   for(i=0;i<length;i++){
    O2argb32f result;
    O2Float c=shortBigToFloat(scanline); scanline+=2;
    O2Float m=shortBigToFloat(scanline); scanline+=2;
    O2Float yel=shortBigToFloat(scanline); scanline+=2;
    O2Float k=shortBigToFloat(scanline); scanline+=2;
    O2Float w=1.0f-k;

    result.r=c>w?0.0f:w-c;
    result.g=m>w?0.0f:w-m;
    result.b=yel>w?0.0f:w-yel;
    result.a=1.0f;
    *span++=result;
   }
   return NULL;
}

O2argb32f *O2ImageRead_CMYK32fBE_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*16;
   for(i=0;i<length;i++){
    O2argb32f result;
    O2Float c=bytesBigToFloat(scanline); scanline+=4;
    O2Float m=bytesBigToFloat(scanline); scanline+=4;
    O2Float yel=bytesBigToFloat(scanline); scanline+=4;
    O2Float k=bytesBigToFloat(scanline); scanline+=4;
    O2Float w=1.0f-k;

    result.r=c>w?0.0f:w-c;
    result.g=m>w?0.0f:w-m;
    result.b=yel>w?0.0f:w-yel;
    result.a=1.0f;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_argb32f_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   O2argb32f buffer[length];
   int i;

   self->_read_argb32f(self,x,y,buffer,length);
   for(i=0;i<length;i++)
    span[i]=O2argb8uFromO2argb32f(buffer[i]);
   return NULL;
}

O2argb32f *O2ImageRead_argb32fBig_to_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;
    
   scanline+=x*16;
   for(i=0;i<length;i++){
    O2argb32f result;
    
    result.r=bytesBigToFloat(scanline);
    scanline+=4;
    result.g=bytesBigToFloat(scanline);
    scanline+=4;
    result.b=bytesBigToFloat(scanline);
    scanline+=4;
    result.a=bytesBigToFloat(scanline);
    scanline+=4;
        
    *span++=result;
   }
   return NULL;
}

uint8_t *O2ImageRead_G8_to_A8(O2Image *self,int x,int y,uint8_t *alpha,int length) {
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;
    
   scanline+=x;
   for(i=0;i<length;i++){
    *alpha++=*scanline++;
   }
   return NULL;
}

uint8_t *O2Image_read_a8u_src_argb8u(O2Image *self,int x,int y,uint8_t *alpha,int length) {
   O2argb8u *span=__builtin_alloca(length*sizeof(O2argb8u));
   int i;
   
   O2argb8u *direct=self->_read_argb8u(self,x,y,span,length);
   if(direct!=NULL)
    span=direct;
    
   for(i=0;i<length;i++){
    *alpha++=span[i].a;
   }
   return NULL;
}

O2Float *O2ImageRead_ANY_to_A8_to_Af(O2Image *self,int x,int y,O2Float *alpha,int length) {
   uint8_t span[length];
   int     i;
   
   self->_read_a8u(self,x,y,span,length);
   for(i=0;i<length;i++)
    alpha[i]=O2Float32FromByte(span[i]);
    
   return NULL;
}

O2argb8u *O2ImageRead_G8_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;
    
   scanline+=x;
   for(i=0;i<length;i++){
    O2argb8u result;
    
    result.r=*scanline++;
    result.g=result.r;
    result.b=result.r;
    result.a=0xFF;
    
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_GA88_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;
    
   scanline+=x*2;
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.r = *scanline++;
    result.g=result.r;
    result.b=result.r;
	result.a = *scanline++;
    *span++=result;
   }
   span-=length;
   O2ImageNormalizeArgb8u(self,span,length);
   return NULL;
}

O2argb8u *O2ImageRead_RGBA8888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*4;
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.r = scanline[0];
    result.g = scanline[1];
    result.b = scanline[2];
	result.a = scanline[3];
    *span++=result;
    scanline+=4;
   }
   span-=length;
   O2ImageNormalizeArgb8u(self,span,length);
   return NULL;
}

O2argb8u *O2ImageRead_ARGB8888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*4;
   for(i=0;i<length;i++){
    O2argb8u  result;

    result.a = scanline[0];
    result.r = scanline[1];
    result.g = scanline[2];
    result.b = scanline[3];
    *span++=result;
    scanline+=4;
   }
   span-=length;
   O2ImageNormalizeArgb8u(self,span,length);
   return NULL;
}

O2argb8u *O2ImageRead_A8_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x;
   for(i=0;i<length;i++){
    O2argb8u  result;

    result.r = 0;
    result.g = 0;
    result.b = 0;
    result.a = *scanline++;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_BGR888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length) {
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*3;

   for(i=0;i<length;i++){
    O2argb8u  result;

    result.b = *scanline++;
    result.g = *scanline++;
    result.r = *scanline++;
    result.a = 255;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_ABGR8888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*4;
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.a = *scanline++;
    result.b = *scanline++;
    result.g = *scanline++;
	result.r = *scanline++;
    *span++=result;
   }
   span-=length;
   O2ImageNormalizeArgb8u(self,span,length);
   return NULL;
}

O2argb8u *O2ImageRead_BGRA8888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length) {
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*4;
#ifdef __LITTLE_ENDIAN__
   if (O2ImageGetAlphaInfo(self) == kO2ImageAlphaPremultipliedFirst)
    return (O2argb8u *)scanline;
#endif
   
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.b = *scanline++;
    result.g = *scanline++;
	result.r = *scanline++;
    result.a = *scanline++;
    *span++=result;
   }
   span-=length;
   O2ImageNormalizeArgb8u(self,span,length);
   return NULL;
}

O2argb8u *O2ImageRead_RGB888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length) {
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*3;
   
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.r = *scanline++;
    result.g = *scanline++;
	result.b = *scanline++;
    result.a = 255;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_BGRX8888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length) {
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*4;

   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.b = *scanline++;
    result.g = *scanline++;
	result.r = *scanline++;
    result.a = 255; scanline++;
    *span++=result;
   }
   span-=length;
   O2ImageNormalizeArgb8u(self,span,length);
   return NULL;
}

O2argb8u *O2ImageRead_XRGB8888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length) {
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*4;
   
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.a = *scanline++;
    result.r = *scanline++;
	result.g = *scanline++;
    result.b = *scanline++;
    *span++=result;
   }
   span-=length;
   O2ImageNormalizeArgb8u(self,span,length);
   return NULL;
}

// kO2BitmapByteOrder16Little|kO2ImageAlphaNoneSkipFirst
O2argb8u *O2ImageRead_G3B5X1R5G2_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*2;
   for(i=0;i<length;i++){
    unsigned short low=*scanline++;
    unsigned short high=*scanline;
    unsigned short value=low|(high<<8);
    O2argb8u  result;
    
    result.r = ((value>>10)&0x1F)<<3;
    result.g = ((value>>5)&0x1F)<<3;
    result.b = ((value&0x1F)<<3);
    result.a = 255;
    scanline++;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_RGBA4444_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*2;
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.r = *scanline&0xF0;
    result.g = (*scanline&0x0F)<<4;
    scanline++;
    result.b = *scanline&0xF0;
    result.a = (*scanline&0x0F)<<4;
    scanline++;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_BARG4444_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x*2;
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.b = *scanline&0xF0;
    result.a = (*scanline&0x0F)<<4;
    scanline++;
    result.r = *scanline&0xF0;
    result.g = (*scanline&0x0F)<<4;
    scanline++;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_RGBA2222_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;

   scanline+=x;
   for(i=0;i<length;i++){
    O2argb8u  result;
    
    result.r = *scanline&0xC0;
    result.g = (*scanline&0x03)<<2;
    result.b = (*scanline&0x0C)<<4;
	result.a = (*scanline&0x03)<<6;
    scanline++;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_CMYK8888_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   const uint8_t *scanline = scanlineAtY(self,y);
   int i;

   if(scanline==NULL)
    return NULL;

   scanline+=x*4;
   if (self->_colorSpace != nil) {
    size_t iccLen = 0;
    const void *iccBytes = O2ColorSpaceGetICCDataBytes(self->_colorSpace, &iccLen);
    if (iccBytes != NULL && iccLen > 0) {
     O2ColorTransformSpaceDesc srcDesc = {
      (int)O2ColorSpaceGetModel(self->_colorSpace),
      (int)O2ColorSpaceGetProfile(self->_colorSpace),
      iccBytes,
      iccLen
     };
     O2ColorTransformSpaceDesc dstDesc = {
      (int)kO2ColorSpaceModelRGB,
      (int)kO2ColorSpaceProfileSRGB,
      NULL,
      0
     };
     O2ColorTransformRef xform = O2ColorTransformCacheGet(&srcDesc, &dstDesc, (int)self->_renderingIntent);
     if (xform != NULL) {
      bool ok = O2ColorTransformApplyCMYK8ToARGB8uSpan(xform, scanline, span, length);
      O2ColorTransformRelease(xform);
      if (ok)
       return NULL;
     }
    }
   }
   for(i=0;i<length;i++){
    O2argb8u  result;
    unsigned int c = *scanline++;
    unsigned int m = *scanline++;
    unsigned int yComp = *scanline++;
    unsigned int k = *scanline++;
    unsigned int invK = 255u - k;

    result.r = (uint8_t)(((255u - c) * invK + 127u) / 255u);
    result.g = (uint8_t)(((255u - m) * invK + 127u) / 255u);
    result.b = (uint8_t)(((255u - yComp) * invK + 127u) / 255u);
    result.a = 255;
    *span++=result;
   }
   return NULL;
}

O2argb8u *O2ImageRead_I8_to_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length) {
   O2ColorSpace_indexed *indexed=(O2ColorSpace_indexed *)self->_colorSpace;
   unsigned hival=[indexed hival];
   const unsigned char *palette=[indexed paletteBytes];

   const uint8_t *scanline = scanlineAtY(self,y);
   int i;
   
   if(scanline==NULL)
    return NULL;
   
   scanline+=x;

   for(i=0;i<length;i++){
    unsigned index=*scanline++;
    O2argb8u argb;

    RI_INT_CLAMP(index,0,hival); // it is external data after all
    
    argb.r=palette[index*3+0];
    argb.g=palette[index*3+1];
    argb.b=palette[index*3+2];
    argb.a=255;
    *span++=argb;
   }
   
   return NULL;
}

/*-------------------------------------------------------------------*//*!
* \brief	Reads a texel (u,v) at the given mipmap level. Tiling modes and
*			color space conversion are applied. Outputs color in premultiplied
*			format.
* \param	
* \return	
* \note		
*//*-------------------------------------------------------------------*/

/* O2ImageReadTileSpanExtendEdge__ is used by the image resampling functions to read
   translated spans. When a coordinate is outside the image it uses the edge
   value. This works better than say, zero, with averaging algorithms (bilinear,bicubic, etc)
   as you get good values at the edges.
   
   Ideally the averaging algorithms would only use the available pixels on the edges */

/* CGImage decode arrays map each source sample range onto [0,1]; applied on the
   premultiplied span so every resampling path (point, bilinear, high, 32f) sees it. */
static void O2ImageApplyDecode_largb8u_PRE(O2Image *self,O2argb8u *span,int length){
   const O2Float *decode=self->_decode;
   size_t components;

   if(decode==NULL)
    return;
   components=O2ColorSpaceGetNumberOfComponents(self->_colorSpace);

   int i;
   for(i=0;i<length;i++){
    O2Float a=span[i].a/255.0f;
    O2Float c[3]={span[i].r/255.0f,span[i].g/255.0f,span[i].b/255.0f};

    if(components<=1){
     O2Float v=(a>0)?c[0]/a:0;
     v=decode[0]+v*(decode[1]-decode[0]);
     v=(v<0)?0:((v>1)?1:v);
     c[0]=c[1]=c[2]=v*a;
    } else {
     size_t k;
     for(k=0;k<components && k<3;k++){
      O2Float v=(a>0)?c[k]/a:0;
      v=decode[2*k]+v*(decode[2*k+1]-decode[2*k]);
      v=(v<0)?0:((v>1)?1:v);
      c[k]=v*a;
     }
    }
    span[i].r=(uint8_t)(c[0]*255.0f+0.5f);
    span[i].g=(uint8_t)(c[1]*255.0f+0.5f);
    span[i].b=(uint8_t)(c[2]*255.0f+0.5f);
   }
}

static void O2ImageApplyDecode_largb32f_PRE(O2Image *self,O2argb32f *span,int length){
   const O2Float *decode=self->_decode;
   size_t components;

   if(decode==NULL)
    return;
   components=O2ColorSpaceGetNumberOfComponents(self->_colorSpace);

   int i;
   for(i=0;i<length;i++){
    O2Float a=span[i].a;
    O2Float c[3]={span[i].r,span[i].g,span[i].b};

    if(components<=1){
     O2Float v=(a>0)?c[0]/a:0;
     v=decode[0]+v*(decode[1]-decode[0]);
     v=(v<0)?0:((v>1)?1:v);
     c[0]=c[1]=c[2]=v*a;
    } else {
     size_t k;
     for(k=0;k<components && k<3;k++){
      O2Float v=(a>0)?c[k]/a:0;
      v=decode[2*k]+v*(decode[2*k+1]-decode[2*k]);
      v=(v<0)?0:((v>1)?1:v);
      c[k]=v*a;
     }
    }
    span[i].r=c[0];
    span[i].g=c[1];
    span[i].b=c[2];
   }
}
   
ONYX2D_STATIC_INLINE void O2ImageReadTileSpanExtendEdge_largb8u_PRE(O2Image *self,int u, int v, O2argb8u *span,int length){
   int i;
   O2argb8u *direct;
   v = RI_INT_CLAMP(v,0,self->_height-1);
      
   for(i=0;u<0 && i<length;u++,i++){
    direct=self->_read_argb8u(self,0,v,span+i,1);

    if(direct!=NULL)
     span[i]=direct[0];
   }   

   int chunk=RI_MIN(length-i,self->_width-u);
   direct=self->_read_argb8u(self,u,v,span+i,chunk);
   if(direct!=NULL) {
    int k;
    
    for(k=0;k<chunk;k++)
     span[i+k]=direct[k];
   }
   
   i+=chunk;
   u+=chunk;

   for(;i<length;i++){
    direct=self->_read_argb8u(self,self->_width-1,v,span+i,1);
    
    if(direct!=NULL)
     span[i]=direct[0];
   }

   O2ImageApplyDecode_largb8u_PRE(self,span,length);
}

void O2ImageReadTileSpanExtendEdge__largb32f_PRE(O2Image *self,int u, int v, O2argb32f *span,int length){
   int i;
   O2argb32f *direct;
   
   v = RI_INT_CLAMP(v,0,self->_height-1);
   
   for(i=0;i<length && u<0;u++,i++){
    direct=O2Image_read_argb32f(self,0,v,span+i,1);
    if(direct!=NULL)
     span[i]=direct[0];
   }
   
   int chunk=RI_MIN(length-i,self->_width-u);
   direct=O2Image_read_argb32f(self,u,v,span+i,chunk);
   if(direct!=NULL) {
    int k;
    
    for(k=0;k<chunk;k++)
     span[i+k]=direct[k];
   }
   i+=chunk;
   u+=chunk;

   for(;i<length;i++){
    direct=O2Image_read_argb32f(self,self->_width-1,v,span+i,1);
    if(direct!=NULL)
     span[i]=direct[0];
   }

   O2ImageApplyDecode_largb32f_PRE(self,span,length);
}

ONYX2D_STATIC_INLINE int cubic_8(int v0,int v1,int v2,int v3,int fraction){
  int p = (v3 - v2) - (v0 - v1);
  int q = (v0 - v1) - p;

  return RI_INT_CLAMP((p * (fraction*fraction*fraction))/(256*256*256) + (q * fraction*fraction)/(256*256) + ((v2 - v0) * fraction)/256 + v1,0,255);
}

ONYX2D_STATIC_INLINE O2argb8u bicubic_largb8u_PRE(O2argb8u a,O2argb8u b,O2argb8u c,O2argb8u d,int fraction) {
  O2argb8u result;
  
  result.r=cubic_8(a.r, b.r, c.r, d.r, fraction);
  result.g=cubic_8(a.g, b.g, c.g, d.g, fraction);
  result.b=cubic_8(a.b, b.b, c.b, d.b, fraction);
  result.a=cubic_8(a.a, b.a, c.a, d.a, fraction);
  
  return result;
}

void O2ImageBicubic_largb8u_PRE(O2Image *self,int x, int y,O2argb8u *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    uv.x -= 0.5f;
    uv.y -= 0.5f;
    int u = RI_FLOOR_TO_INT(uv.x);
    int ufrac=coverageFromZeroToOne(uv.x-u);
        
    int v = RI_FLOOR_TO_INT(uv.y);
    int vfrac=coverageFromZeroToOne(uv.y-v);
        
    O2argb8u t0,t1,t2,t3;
    O2argb8u cspan[4];
     
    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u - 1,v - 1,cspan,4);
    t0 = bicubic_largb8u_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);
      
    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u - 1,v,cspan,4);
    t1 = bicubic_largb8u_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);
     
    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u - 1,v+1,cspan,4);     
    t2 = bicubic_largb8u_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);
     
    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u - 1,v+2,cspan,4);     
    t3 = bicubic_largb8u_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);

    span[i]=bicubic_largb8u_PRE(t0,t1,t2,t3, vfrac);

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

ONYX2D_STATIC_INLINE float cubic_f(float v0,float v1,float v2,float v3,float fraction){
  float p = (v3 - v2) - (v0 - v1);
  float q = (v0 - v1) - p;

  return RI_CLAMP((p * (fraction*fraction*fraction)) + (q * fraction*fraction) + ((v2 - v0) * fraction) + v1,0,1);
}

O2argb32f bicubic_largb32f_PRE(O2argb32f a,O2argb32f b,O2argb32f c,O2argb32f d,float fraction) {
  return O2argb32fInit(
   cubic_f(a.r, b.r, c.r, d.r, fraction),
   cubic_f(a.g, b.g, c.g, d.g, fraction),
   cubic_f(a.b, b.b, c.b, d.b, fraction),
   cubic_f(a.a, b.a, c.a, d.a, fraction));
}

void O2ImageBicubic_largb32f_PRE(O2Image *self,int x, int y,O2argb32f *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    uv.x -= 0.5f;
    uv.y -= 0.5f;
    int u = RI_FLOOR_TO_INT(uv.x);
    float ufrac=uv.x-u;
        
    int v = RI_FLOOR_TO_INT(uv.y);
    float vfrac=uv.y-v;
        
    O2argb32f t0,t1,t2,t3;
    O2argb32f cspan[4];
     
    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,u - 1,v - 1,cspan,4);
    t0 = bicubic_largb32f_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);
      
    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,u - 1,v,cspan,4);
    t1 = bicubic_largb32f_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);
     
    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,u - 1,v+1,cspan,4);     
    t2 = bicubic_largb32f_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);
     
    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,u - 1,v+2,cspan,4);     
    t3 = bicubic_largb32f_PRE(cspan[0],cspan[1],cspan[2],cspan[3],ufrac);

    span[i]=bicubic_largb32f_PRE(t0,t1,t2,t3, vfrac);

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

/* High-quality interpolation weights, measured from CoreGraphics on the
   reference Mac (F36 host probes, out/F36): the phase within a source pixel
   is quantized to eight bins whose right-tap weights are this table. */
ONYX2D_STATIC const uint8_t O2HighWeights[9]={0,1,2,4,8,12,14,15,16};

ONYX2D_STATIC_INLINE int O2HighWeightForFraction(int fraction){ // 8-bit fraction
   int m=(fraction*8+128)>>8;

   return O2HighWeights[m];
}

/* One High interpolation step, measured from the host: the tap with the
   larger weight rounds up, the smaller one truncates; at an exact half
   (equal weights) the left tap rounds up below 128 and the right tap at or
   above it. */
ONYX2D_STATIC_INLINE int O2HighMix(int a,int b,int fraction){
   int w=O2HighWeightForFraction(fraction),wl=16-w;

   if(wl>w || (wl==w && fraction<128))
    return ((a*wl+15)>>4)+(b*w>>4);
   return ((a*wl)>>4)+((b*w+15)>>4);
}

/* Source positions are kept in fixed point with 24 fractional bits: the
   host's long random row (512 px at s=11) excludes 16.16 and anything below
   20 fractional bits, and every gated sample is reproduced from 24 bits up,
   so the exact host width is not observable and 24 is used. The increment is
   truncated toward zero and the position accumulates from the surface
   origin, which reproduces CoreGraphics at every probed scale, in both
   directions, and across rows (out/F36). */
#define O2_HIGH_FRACTION_BITS 24
#define O2_HIGH_ONE (1<<O2_HIGH_FRACTION_BITS)

ONYX2D_STATIC_INLINE int O2HighFloor(int64_t fixed){
   return fixed>=0 ? (int)(fixed>>O2_HIGH_FRACTION_BITS) : -(int)((((-fixed))+O2_HIGH_ONE-1)>>O2_HIGH_FRACTION_BITS);
}

ONYX2D_STATIC_INLINE int O2HighFraction(int64_t fixed,int floor){
   return (int)((fixed-(int64_t)floor*O2_HIGH_ONE)>>(O2_HIGH_FRACTION_BITS-8));
}

ONYX2D_STATIC_INLINE int64_t O2HighFixedPosition(double position){
   return (int64_t)floor(position*(double)O2_HIGH_ONE);
}

ONYX2D_STATIC_INLINE int64_t O2HighFixedIncrement(double delta){
   return (int64_t)(delta*(double)O2_HIGH_ONE);
}

void O2ImageHighQuality_largb8u_PRE(O2Image *self,int x, int y,O2argb8u *span,int length, O2AffineTransform surfaceToImage){
   double du0=0.5*surfaceToImage.a+0.5*surfaceToImage.c+surfaceToImage.tx-0.5;
   double dv0=0.5*surfaceToImage.b+0.5*surfaceToImage.d+surfaceToImage.ty-0.5;
   int64_t incu=O2HighFixedIncrement(surfaceToImage.a);
   int64_t incv=O2HighFixedIncrement(surfaceToImage.b);
   int64_t posu=O2HighFixedPosition(du0)+x*incu+y*O2HighFixedIncrement(surfaceToImage.c);
   int64_t posv=O2HighFixedPosition(dv0)+x*incv+y*O2HighFixedIncrement(surfaceToImage.d);
   int i;

   for(i=0;i<length;i++,x++){
    int iu=O2HighFloor(posu),iv=O2HighFloor(posv);
    int fu=O2HighFraction(posu,iu),fv=O2HighFraction(posv,iv);
    O2argb8u line0[2],line1[2];

    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,iu,iv,line0,2);
    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,iu,iv+1,line1,2);

    /* Rows are interpolated first, then columns (host-verified order). */
    O2argb8u vertical0,vertical1,result;

    vertical0.r=O2HighMix(line0[0].r,line1[0].r,fv);
    vertical0.g=O2HighMix(line0[0].g,line1[0].g,fv);
    vertical0.b=O2HighMix(line0[0].b,line1[0].b,fv);
    vertical0.a=O2HighMix(line0[0].a,line1[0].a,fv);
    vertical1.r=O2HighMix(line0[1].r,line1[1].r,fv);
    vertical1.g=O2HighMix(line0[1].g,line1[1].g,fv);
    vertical1.b=O2HighMix(line0[1].b,line1[1].b,fv);
    vertical1.a=O2HighMix(line0[1].a,line1[1].a,fv);
    result.r=O2HighMix(vertical0.r,vertical1.r,fu);
    result.g=O2HighMix(vertical0.g,vertical1.g,fu);
    result.b=O2HighMix(vertical0.b,vertical1.b,fu);
    result.a=O2HighMix(vertical0.a,vertical1.a,fu);
    span[i]=result;

    posu+=incu;
    posv+=incv;
   }
}

void O2ImageHighQuality_largb32f_PRE(O2Image *self,int x, int y,O2argb32f *span,int length, O2AffineTransform surfaceToImage){
   double du0=0.5*surfaceToImage.a+0.5*surfaceToImage.c+surfaceToImage.tx-0.5;
   double dv0=0.5*surfaceToImage.b+0.5*surfaceToImage.d+surfaceToImage.ty-0.5;
   int64_t incu=O2HighFixedIncrement(surfaceToImage.a);
   int64_t incv=O2HighFixedIncrement(surfaceToImage.b);
   int64_t posu=O2HighFixedPosition(du0)+x*incu+y*O2HighFixedIncrement(surfaceToImage.c);
   int64_t posv=O2HighFixedPosition(dv0)+x*incv+y*O2HighFixedIncrement(surfaceToImage.d);
   int i;

   for(i=0;i<length;i++,x++){
    int iu=O2HighFloor(posu),iv=O2HighFloor(posv);
    int fu=O2HighFraction(posu,iu),fv=O2HighFraction(posv,iv);
    O2Float wu=O2HighWeightForFraction(fu)/16.0f;
    O2Float wv=O2HighWeightForFraction(fv)/16.0f;
    O2argb32f line0[2],line1[2];

    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,iu,iv,line0,2);
    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,iu,iv+1,line1,2);

    O2argb32f vertical0=O2argb32fAdd(O2argb32fMultiplyByFloat(line0[0],1.0f-wv),O2argb32fMultiplyByFloat(line1[0],wv));
    O2argb32f vertical1=O2argb32fAdd(O2argb32fMultiplyByFloat(line0[1],1.0f-wv),O2argb32fMultiplyByFloat(line1[1],wv));

    span[i]=O2argb32fAdd(O2argb32fMultiplyByFloat(vertical0,1.0f-wu),O2argb32fMultiplyByFloat(vertical1,wu));

    posu+=incu;
    posv+=incv;
   }
}

void O2ImageBilinear_largb8u_PRE(O2Image *self,int x, int y,O2argb8u *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5)*surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5)*surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   double a=surfaceToImage.a*COVERAGE_MULTIPLIER_FLOAT;
   double b=surfaceToImage.b*COVERAGE_MULTIPLIER_FLOAT;
   int i;
   
   du-=0.5;
   dv-=0.5;

// Coordinates are pre-scaled by 256 to avoid float multiplication and
// subtraction inside the loop for generating the coverage amount.

   du*=COVERAGE_MULTIPLIER_FLOAT;
   dv*=COVERAGE_MULTIPLIER_FLOAT;
   
   for(i=0;i<length;i++,x++){
    int uvx=du;
    int uvy=dv;
    
    int u=uvx>>8;
    int v=uvy>>8;
    
    uint32_t fu = uvx&0xFF;
    uint32_t oneMinusFu=inverseCoverage(fu);
    
	O2argb8u line0[2];
	O2argb8u line1[2];
    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u,v,line0,2);
    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u,v+1,line1,2);

    O2argb8u c0 = O2argb8uMultiplyByCoverageAdd(line0[0],oneMinusFu,line0[1],fu);
    O2argb8u c1 = O2argb8uMultiplyByCoverageAdd(line1[0],oneMinusFu,line1[1],fu);
    
    uint32_t fv = uvy&0xFF;
    uint32_t oneMinusFv=inverseCoverage(fv);

    span[i]=O2argb8uMultiplyByCoverageAdd(c0,oneMinusFv,c1,fv);
        
    du+=a;
    dv+=b;
   }
}


void O2ImageBilinear_largb32f_PRE(O2Image *self,int x, int y,O2argb32f *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;

   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    uv.x -= 0.5f;
	uv.y -= 0.5f;
	int u = RI_FLOOR_TO_INT(uv.x);
	int v = RI_FLOOR_TO_INT(uv.y);
	O2argb32f c00c01[2];
    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,u,v,c00c01,2);

    O2argb32f c01c11[2];
    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,u,v+1,c01c11,2);

    O2Float fu = uv.x - (O2Float)u;
    O2Float fv = uv.y - (O2Float)v;
    O2argb32f c0 = O2argb32fAdd(O2argb32fMultiplyByFloat(c00c01[0],(1.0f - fu)),O2argb32fMultiplyByFloat(c00c01[1],fu));
    O2argb32f c1 = O2argb32fAdd(O2argb32fMultiplyByFloat(c01c11[0],(1.0f - fu)),O2argb32fMultiplyByFloat(c01c11[1],fu));
    span[i]=O2argb32fAdd(O2argb32fMultiplyByFloat(c0,(1.0f - fv)),O2argb32fMultiplyByFloat(c1, fv));

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

void O2ImagePointSampling_largb8u_PRE(O2Image *self,int x, int y,O2argb8u *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,RI_FLOOR_TO_INT(uv.x), RI_FLOOR_TO_INT(uv.y),span+i,1);

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

void O2ImagePointSampling_largb32f_PRE(O2Image *self,int x, int y,O2argb32f *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    O2ImageReadTileSpanExtendEdge__largb32f_PRE(self,RI_FLOOR_TO_INT(uv.x), RI_FLOOR_TO_INT(uv.y),span+i,1);

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

// Float translate, or float translate with flip
void O2ImageBilinearFloatTranslate_largb8u_PRE(O2Image *self,int x, int y,O2argb8u *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   du-=0.5;
   dv-=0.5;
   
   O2Float uvx=du;
   O2Float uvy=dv;

   int u = RI_FLOOR_TO_INT(uvx);
   int v = RI_FLOOR_TO_INT(uvy);
   unsigned fu = coverageFromZeroToOne(uvx - (O2Float)u);
   unsigned oneMinusFu=inverseCoverage(fu);
   unsigned fv = coverageFromZeroToOne(uvy - (O2Float)v);
   unsigned oneMinusFv=inverseCoverage(fv);

   O2argb8u line0[length+1];
   O2argb8u line1[length+1];
   
   O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u,v+0,line0,length+1);
   O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,u,v+1,line1,length+1);

   for(i=0;i<length;i++){
    O2argb8u c0 = O2argb8uMultiplyByCoverageAdd(line0[i],oneMinusFu,line0[i+1],fu);
    O2argb8u c1 = O2argb8uMultiplyByCoverageAdd(line1[i],oneMinusFu,line1[i+1],fu);
    
    span[i]=O2argb8uMultiplyByCoverageAdd(c0,oneMinusFv,c1,fv);
   }
}

// Translate or translate with -1 flip
void O2ImageIntegerTranslate_largb8u_PRE(O2Image *self,int x, int y,O2argb8u *span,int length, O2AffineTransform surfaceToImage){
   int du=x+surfaceToImage.tx;
   int dv=((y+0.5)*surfaceToImage.d+surfaceToImage.ty)-0.5;
   
   O2ImageReadTileSpanExtendEdge_largb8u_PRE(self,du,dv,span,length);
}

//clamp premultiplied color to alpha to enforce consistency
ONYX2D_STATIC void clampSpan_largb32f_PRE(O2argb32f *span,int length){
   int i;
   
   for(i=0;i<length;i++){
    span[i].r = RI_MIN(span[i].r, span[i].a);
    span[i].g = RI_MIN(span[i].g, span[i].a);
    span[i].b = RI_MIN(span[i].b, span[i].a);
   }
}

ONYX2D_STATIC_INLINE void O2RGBPremultiplySpan(O2argb32f *span,int length){
   int i;
      
   for(i=0;i<length;i++){
    span[i].r*=span[i].a;
    span[i].g*=span[i].a;
    span[i].b*=span[i].a; 
   }
}

O2argb8u *O2Image_read_argb8u(O2Image *self,int x,int y,O2argb8u *span,int length){
   return self->_read_argb8u(self,x,y,span,length);
}
   
O2argb32f *O2Image_read_argb32f(O2Image *self,int x,int y,O2argb32f *span,int length) {   
   O2argb32f *direct=self->_read_argb32f(self,x,y,span,length);
   
   if(direct!=NULL)
    span=direct;
    
   if(self->_clampExternalPixels)
    clampSpan_largb32f_PRE(span,length); // We don't need to do this for internally generated images (context)

   return NULL;
}

uint8_t *O2Image_read_a8u(O2Image *self,int x,int y,uint8_t *coverage,int length){
   return self->_read_a8u(self,x,y,coverage,length);
}

O2Float *O2ImageReadSpan_Af_MASK(O2Image *self,int x,int y,O2Float *coverage,int length) {
   return self->_read_a32f(self,x,y,coverage,length);
}


void O2ImageReadTexelTileRepeat_largb8u_PRE(O2Image *self,int u,int v,O2argb8u *span,int length){
   int i;

   v = RI_INT_MOD(v, self->_height);
   
   for(i=0;i<length;i++,u++){
    u = RI_INT_MOD(u,self->_width);

    O2argb8u *direct=O2Image_read_argb8u(self,u,v,span+i,1);
    
    if(direct!=NULL)
     span[i]=direct[0];
   }
}

void O2ImageReadTexelTileRepeat_largb32f_PRE(O2Image *self,int u, int v, O2argb32f *span,int length){
   int i;

   v = RI_INT_MOD(v, self->_height);
   
   for(i=0;i<length;i++,u++){
    u = RI_INT_MOD(u, self->_width);

    O2argb32f *direct=O2Image_read_argb32f(self,u,v,span+i,1);
    if(direct!=NULL)
     span[i]=direct[0];
   }
}

void O2ImagePattern_Bilinear(O2Image *self,O2Float x, O2Float y,O2argb32f *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    uv.x -= 0.5f;
	uv.y -= 0.5f;
	int u = RI_FLOOR_TO_INT(uv.x);
	int v = RI_FLOOR_TO_INT(uv.y);
	O2argb32f c00c01[2];
    O2ImageReadTexelTileRepeat_largb32f_PRE(self,u,v,c00c01,2);

    O2argb32f c01c11[2];
    O2ImageReadTexelTileRepeat_largb32f_PRE(self,u,v+1,c01c11,2);

    O2Float fu = uv.x - (O2Float)u;
    O2Float fv = uv.y - (O2Float)v;
    O2argb32f c0 = O2argb32fAdd(O2argb32fMultiplyByFloat(c00c01[0],(1.0f - fu)),O2argb32fMultiplyByFloat(c00c01[1],fu));
    O2argb32f c1 = O2argb32fAdd(O2argb32fMultiplyByFloat(c01c11[0],(1.0f - fu)),O2argb32fMultiplyByFloat(c01c11[1],fu));
    span[i]=O2argb32fAdd(O2argb32fMultiplyByFloat(c0,(1.0f - fv)),O2argb32fMultiplyByFloat(c1, fv));

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

void O2ImagePattern_PointSampling_largb8u_PRE(O2Image *self,O2Float x,O2Float y,O2argb8u *span,int length,O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    O2ImageReadTexelTileRepeat_largb8u_PRE(self,RI_FLOOR_TO_INT(uv.x), RI_FLOOR_TO_INT(uv.y),span+i,1);

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

void O2ImagePattern_PointSampling_largb32f_PRE(O2Image *self,O2Float x, O2Float y,O2argb32f *span,int length, O2AffineTransform surfaceToImage){
   double du=(x+0.5) * surfaceToImage.a+(y+0.5)* surfaceToImage.c+surfaceToImage.tx;
   double dv=(x+0.5) * surfaceToImage.b+(y+0.5)* surfaceToImage.d+surfaceToImage.ty;
   int i;
   
   for(i=0;i<length;i++,x++){
    O2Point uv=O2PointMake(du,dv);

    O2ImageReadTexelTileRepeat_largb32f_PRE(self,RI_FLOOR_TO_INT(uv.x), RI_FLOOR_TO_INT(uv.y),span+i,1);

    du+=surfaceToImage.a;
    dv+=surfaceToImage.b;
   }
}

void O2ImageReadPatternSpan_largb8u_PRE(O2Image *self,O2Float x, O2Float y, O2argb8u *span,int length, O2AffineTransform surfaceToImage, O2PatternTiling distortion) {
    
   switch(distortion){
    case kO2PatternTilingNoDistortion:
    case kO2PatternTilingConstantSpacingMinimalDistortion:
    case kO2PatternTilingConstantSpacing:
      O2ImagePattern_PointSampling_largb8u_PRE(self,x,y,span,length,surfaceToImage);
      break;
   }
}

void O2ImageReadPatternSpan_largb32f_PRE(O2Image *self,O2Float x, O2Float y, O2argb32f *span,int length, O2AffineTransform surfaceToImage, O2PatternTiling distortion)	{
    
   switch(distortion){
    case kO2PatternTilingNoDistortion:
      O2ImagePattern_PointSampling_largb32f_PRE(self,x,y,span,length,surfaceToImage);
      break;

    case kO2PatternTilingConstantSpacingMinimalDistortion:
    case kO2PatternTilingConstantSpacing:
     default:
      O2ImagePattern_Bilinear(self,x,y,span,length,surfaceToImage);
      break;
   }
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@:%p> width=%d,height=%d,bpc=%d,bpp=%d,bpr=%d,bminfo=%x data length=%d",object_getClass(self),self,_width,_height,_bitsPerComponent,_bitsPerPixel,_bytesPerRow,_bitmapInfo,[_provider length]];
}

@end
