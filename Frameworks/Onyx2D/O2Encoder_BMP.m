// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2Encoder_BMP.h>

O2BMPEncoderRef O2BMPEncoderCreate(O2DataConsumerRef consumer) {
   O2BMPEncoderRef self=NSZoneCalloc(NULL,1,sizeof(struct O2BMPEncoder));
   self->_consumer=(id)CFRetain(consumer);
   return self;
}

void O2BMPEncoderDealloc(O2BMPEncoderRef self) {
   if(self->_consumer!=NULL)
    CFRelease(self->_consumer);
   NSZoneFree(NULL,self);
}

static void putU16(O2BMPEncoderRef self,uint16_t v){
   uint8_t b[2]={(uint8_t)v,(uint8_t)(v>>8)};
   O2DataConsumerPutBytes(self->_consumer,b,2);
}

static void putU32(O2BMPEncoderRef self,uint32_t v){
   uint8_t b[4]={(uint8_t)v,(uint8_t)(v>>8),(uint8_t)(v>>16),(uint8_t)(v>>24)};
   O2DataConsumerPutBytes(self->_consumer,b,4);
}

static void putZeros(O2BMPEncoderRef self,size_t count){
   static const uint8_t zeros[64]={0};
   while(count>0){
    size_t chunk=count>sizeof(zeros)?sizeof(zeros):count;
    O2DataConsumerPutBytes(self->_consumer,zeros,chunk);
    count-=chunk;
   }
}

static uint8_t unpremultiply(uint8_t c,uint8_t a){
   if(a==0)
    return 0;
   unsigned v=((unsigned)c*255+(a/2))/a;
   return (uint8_t)(v>255?255:v);
}

/* BMP output mirrors the host ImageIO encoder (measured on the reference
   Mac, out/F20/bmpprobe.c): no-alpha images are 24bpp BI_RGB with a
   40-byte BITMAPINFOHEADER, alpha images are 32bpp BI_BITFIELDS with a
   124-byte BITMAPV5HEADER; rows are top-down (negative height), 24bpp
   rows are zero-padded to 4 bytes, and biSizeImage excludes the padding.
   Pixels from _read_argb8u are premultiplied, so the 32bpp path
   unpremultiplies (round-to-nearest) like the host. */
void O2BMPEncoderWriteImage(O2BMPEncoderRef self,O2ImageRef image,CFDictionaryRef properties) {
   size_t imageWidth=O2ImageGetWidth(image);
   size_t imageHeight=O2ImageGetHeight(image);
   O2ImageAlphaInfo imageAlphaInfo=O2ImageGetAlphaInfo(image);
   bool imageHasAlpha=(imageAlphaInfo==kO2ImageAlphaPremultipliedLast ||
                       imageAlphaInfo==kO2ImageAlphaPremultipliedFirst ||
                       imageAlphaInfo==kO2ImageAlphaLast ||
                       imageAlphaInfo==kO2ImageAlphaFirst);
   uint32_t rowBytes=(uint32_t)((imageWidth*(imageHasAlpha?4:3)+3)&~3);
   uint32_t pixelBytes=rowBytes*(uint32_t)imageHeight;
   uint32_t headerSize=imageHasAlpha?124:40;
   uint32_t fileSize=(uint32_t)(14+headerSize)+pixelBytes;
   uint32_t y;
   O2argb8u *rowBuffer=NSZoneMalloc(NULL,(imageWidth?(imageWidth):1)*sizeof(O2argb8u));
   uint8_t *outRow=NSZoneMalloc(NULL,rowBytes?rowBytes:1);

   if(self->_wroteImage){
    // BMP destinations hold a single image; host refuses count>1 up front.
    NSZoneFree(NULL,rowBuffer);
    NSZoneFree(NULL,outRow);
    return;
   }
   self->_wroteImage=true;

   O2DataConsumerPutBytes(self->_consumer,"BM",2);
   putU32(self,fileSize);
   putU32(self,0);
   putU32(self,14+headerSize);

   putU32(self,headerSize);
   putU32(self,(uint32_t)imageWidth);
   putU32(self,(uint32_t)(-(int32_t)imageHeight));
   putU16(self,1);
   putU16(self,imageHasAlpha?32:24);
   putU32(self,imageHasAlpha?3:0);
   putU32(self,imageHasAlpha?pixelBytes:(uint32_t)(imageWidth*imageHeight*3));
   putU32(self,0);
   putU32(self,0);
   putU32(self,0);
   putU32(self,0);

   if(imageHasAlpha){
    putU32(self,0x00FF0000);
    putU32(self,0x0000FF00);
    putU32(self,0x000000FF);
    putU32(self,0xFF000000);
    putU32(self,0x73524742); // 'sRGB'
    putZeros(self,124-40-16-4);
   }

   for(y=0;y<imageHeight;y++){
    O2argb8u *row=image->_read_argb8u(image,0,(int)y,rowBuffer,(int)imageWidth);
    size_t x;
    if(row==NULL)
     row=rowBuffer;
    if(imageHasAlpha){
     for(x=0;x<imageWidth;x++){
      O2argb8u pixel=row[x];
      outRow[x*4+0]=unpremultiply(pixel.b,pixel.a);
      outRow[x*4+1]=unpremultiply(pixel.g,pixel.a);
      outRow[x*4+2]=unpremultiply(pixel.r,pixel.a);
      outRow[x*4+3]=pixel.a;
     }
    }
    else{
     for(x=0;x<imageWidth;x++){
      O2argb8u pixel=row[x];
      outRow[x*3+0]=pixel.b;
      outRow[x*3+1]=pixel.g;
      outRow[x*3+2]=pixel.r;
     }
     memset(outRow+imageWidth*3,0,rowBytes-imageWidth*3);
    }
    O2DataConsumerPutBytes(self->_consumer,outRow,rowBytes);
   }

   NSZoneFree(NULL,rowBuffer);
   NSZoneFree(NULL,outRow);
}
