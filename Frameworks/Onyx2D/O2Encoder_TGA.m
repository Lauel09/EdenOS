// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2Encoder_TGA.h>
#import <Onyx2D/O2ColorSpace.h>
#import <string.h>

O2TGAEncoderRef O2TGAEncoderCreate(O2DataConsumerRef consumer) {
    O2TGAEncoderRef self=NSZoneCalloc(NULL,1,sizeof(struct O2TGAEncoder));
    self->_consumer=(id)CFRetain(consumer);
    return self;
}

void O2TGAEncoderDealloc(O2TGAEncoderRef self) {
    if(self->_consumer!=NULL)
     CFRelease(self->_consumer);
    NSZoneFree(NULL,self);
}

static uint8_t unpremultiply(uint8_t c,uint8_t a){
    if(a==0)
     return 0;
    unsigned v=((unsigned)c*255+(a/2))/a;
    return (uint8_t)(v>255?255:v);
}

static void putBytes(O2TGAEncoderRef self,const uint8_t *b,size_t n){
    O2DataConsumerPutBytes(self->_consumer,b,n);
}

static void flushRaw(O2TGAEncoderRef self,const uint8_t *row,size_t bytesPerPixel,size_t start,size_t count){
    if(count==0)
     return;
    uint8_t hdr=(uint8_t)(count-1);
    putBytes(self,&hdr,1);
    putBytes(self,row+start*bytesPerPixel,count*bytesPerPixel);
}

/* TGA output mirrors the host ImageIO encoder (measured on the reference
   Mac, out/F20/fmtprobe.c): RLE truecolor (type 10) or grayscale (type 11),
   top-left origin, packets never cross rows or exceed 128 pixels, runs of
   2+ become RLE packets. RGB alpha is stored straight (unpremultiplied);
   grayscale alpha is composited over white (c + 255 - a, clamped), which
   equals unpremultiply-then-composite for valid premultiplied pixels. */
void O2TGAEncoderWriteImage(O2TGAEncoderRef self,O2ImageRef image,CFDictionaryRef properties) {
    size_t imageWidth=O2ImageGetWidth(image);
    size_t imageHeight=O2ImageGetHeight(image);
    O2ImageAlphaInfo imageAlphaInfo=O2ImageGetAlphaInfo(image);
    bool imageHasAlpha=(imageAlphaInfo==kO2ImageAlphaPremultipliedLast ||
                        imageAlphaInfo==kO2ImageAlphaPremultipliedFirst ||
                        imageAlphaInfo==kO2ImageAlphaLast ||
                        imageAlphaInfo==kO2ImageAlphaFirst);
    O2ColorSpaceRef imageColorSpace=O2ImageGetColorSpace(image);
    bool imageIsGray=(imageColorSpace!=NULL && O2ColorSpaceGetModel(imageColorSpace)==kO2ColorSpaceModelMonochrome);
    size_t bytesPerPixel=imageIsGray?1:(imageHasAlpha?4:3);
    uint8_t header[18]={0,0,(uint8_t)(imageIsGray?11:10),0,0,0,0,0,0,0,0,0,
        (uint8_t)imageWidth,(uint8_t)(imageWidth>>8),
        (uint8_t)imageHeight,(uint8_t)(imageHeight>>8),
        (uint8_t)(bytesPerPixel*8),
        (uint8_t)(0x20|((imageHasAlpha&&!imageIsGray)?8:0))};
    uint32_t y;
    O2argb8u *rowBuffer=NSZoneMalloc(NULL,(imageWidth?imageWidth:1)*sizeof(O2argb8u));
    uint8_t *row=NSZoneMalloc(NULL,(imageWidth?imageWidth:1)*(bytesPerPixel?bytesPerPixel:1));

    if(self->_wroteImage){
     NSZoneFree(NULL,rowBuffer);
     NSZoneFree(NULL,row);
     return;
    }
    self->_wroteImage=true;

    putBytes(self,header,18);

    for(y=0;y<imageHeight;y++){
     O2argb8u *pixels=image->_read_argb8u(image,0,(int)y,rowBuffer,(int)imageWidth);
     size_t x,pendingStart=0,pendingCount=0;
     if(pixels==NULL)
      pixels=rowBuffer;
     for(x=0;x<imageWidth;x++){
      O2argb8u pixel=pixels[x];
      uint8_t *dst=row+x*bytesPerPixel;
      if(imageIsGray){
       unsigned v=(unsigned)pixel.r+(255-(unsigned)pixel.a);
       dst[0]=(uint8_t)(v>255?255:v);
      }
      else if(imageHasAlpha){
       dst[0]=unpremultiply(pixel.b,pixel.a);
       dst[1]=unpremultiply(pixel.g,pixel.a);
       dst[2]=unpremultiply(pixel.r,pixel.a);
       dst[3]=pixel.a;
      }
      else{
       dst[0]=pixel.b;
       dst[1]=pixel.g;
       dst[2]=pixel.r;
      }
     }
     x=0;
     while(x<imageWidth){
      size_t run=1;
      while(x+run<imageWidth && run<128 && memcmp(row+x*bytesPerPixel,row+(x+run)*bytesPerPixel,bytesPerPixel)==0)
       run++;
      if(run>=2){
       flushRaw(self,row,bytesPerPixel,pendingStart,pendingCount);
       pendingCount=0;
       {
        uint8_t hdr=(uint8_t)(0x80|(run-1));
        putBytes(self,&hdr,1);
        putBytes(self,row+x*bytesPerPixel,bytesPerPixel);
       }
       x+=run;
      }
      else{
       if(pendingCount==0)
        pendingStart=x;
       pendingCount++;
       if(pendingCount==128){
        flushRaw(self,row,bytesPerPixel,pendingStart,pendingCount);
        pendingCount=0;
       }
       x++;
      }
     }
     flushRaw(self,row,bytesPerPixel,pendingStart,pendingCount);
    }

    NSZoneFree(NULL,rowBuffer);
    NSZoneFree(NULL,row);
}
