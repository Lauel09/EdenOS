// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2Encoder_PBM.h>
#import <Onyx2D/O2ColorSpace.h>
#import <stdio.h>
#import <string.h>

O2PBMEncoderRef O2PBMEncoderCreate(O2DataConsumerRef consumer) {
    O2PBMEncoderRef self=NSZoneCalloc(NULL,1,sizeof(struct O2PBMEncoder));
    self->_consumer=(id)CFRetain(consumer);
    return self;
}

void O2PBMEncoderDealloc(O2PBMEncoderRef self) {
    if(self->_consumer!=NULL)
     CFRelease(self->_consumer);
    NSZoneFree(NULL,self);
}

static void putStr(O2PBMEncoderRef self,const char *s){
    O2DataConsumerPutBytes(self->_consumer,(const uint8_t *)s,strlen(s));
}

/* PBM output mirrors the host ImageIO encoder (measured on the reference
   Mac, out/F20/fmtprobe.c): ASCII P3 (RGB) or P2 (grayscale) with an
   "# 8-bit ppm - RGB" / "# 8-bit pgm - grayscale" comment, maxval 255,
   samples formatted %3d separated by single spaces, newline at each row
   end and after 22 samples (RGB) or 24 samples (gray). Alpha is composited
   over white: min(255, premultiplied + 255 - alpha), which equals
   unpremultiply-then-composite for valid premultiplied pixels. */
void O2PBMEncoderWriteImage(O2PBMEncoderRef self,O2ImageRef image,CFDictionaryRef properties) {
    size_t imageWidth=O2ImageGetWidth(image);
    size_t imageHeight=O2ImageGetHeight(image);
    O2ColorSpaceRef imageColorSpace=O2ImageGetColorSpace(image);
    bool imageIsGray=(imageColorSpace!=NULL && O2ColorSpaceGetModel(imageColorSpace)==kO2ColorSpaceModelMonochrome);
    size_t samplesPerLine=imageIsGray?24:22;
    char buf[64];
    uint32_t y;
    O2argb8u *rowBuffer=NSZoneMalloc(NULL,(imageWidth?imageWidth:1)*sizeof(O2argb8u));

    if(self->_wroteImage){
     NSZoneFree(NULL,rowBuffer);
     return;
    }
    self->_wroteImage=true;

    putStr(self,imageIsGray?"P2\n# 8-bit pgm - grayscale\n":"P3\n# 8-bit ppm - RGB\n");
    snprintf(buf,sizeof(buf),"%zu %zu\n255\n",imageWidth,imageHeight);
    putStr(self,buf);

    for(y=0;y<imageHeight;y++){
     O2argb8u *row=image->_read_argb8u(image,0,(int)y,rowBuffer,(int)imageWidth);
     size_t x,inLine=0;
     if(row==NULL)
      row=rowBuffer;
     for(x=0;x<imageWidth;x++){
      O2argb8u pixel=row[x];
      uint8_t samples[3];
      size_t nSamples,s;
      if(imageIsGray){
       unsigned v=(unsigned)pixel.r+(255-(unsigned)pixel.a);
       samples[0]=(uint8_t)(v>255?255:v);
       nSamples=1;
      }
      else{
       unsigned vr=(unsigned)pixel.r+(255-(unsigned)pixel.a);
       unsigned vg=(unsigned)pixel.g+(255-(unsigned)pixel.a);
       unsigned vb=(unsigned)pixel.b+(255-(unsigned)pixel.a);
       samples[0]=(uint8_t)(vr>255?255:vr);
       samples[1]=(uint8_t)(vg>255?255:vg);
       samples[2]=(uint8_t)(vb>255?255:vb);
       nSamples=3;
      }
      for(s=0;s<nSamples;s++){
       if(inLine==0)
        snprintf(buf,sizeof(buf),"%3d",(int)samples[s]);
       else if(inLine>=samplesPerLine){
        snprintf(buf,sizeof(buf),"\n%3d",(int)samples[s]);
        inLine=0;
       }
       else
        snprintf(buf,sizeof(buf)," %3d",(int)samples[s]);
       putStr(self,buf);
       inLine++;
      }
     }
     putStr(self,"\n");
    }

    NSZoneFree(NULL,rowBuffer);
}
