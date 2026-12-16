#include <sys/param.h>
#import <Onyx2D/O2Encoder_TIFF.h>
#import <Onyx2D/O2Decoder_TIFF.h>

O2TIFFEncoderRef O2TIFFEncoderCreate(O2DataConsumerRef consumer) {
   O2TIFFEncoderRef self=NSZoneCalloc(NULL,1,sizeof(struct O2TIFFEncoder));
   self->_bigEndian=YES;
   self->_consumerOffset=0;
   self->_consumerPosition=0;
   self->_bufferCapacity=0;
   self->_bufferCount=0;
   self->_mutableBytes=NULL;
   self->_consumer=(id)CFRetain(consumer);
   return self;
}

void O2TIFFEncoderDealloc(O2TIFFEncoderRef self) {
   if(self->_mutableBytes!=NULL)
    NSZoneFree(NULL,self->_mutableBytes);
   if(self->_consumer!=NULL)
    CFRelease(self->_consumer);
   NSZoneFree(NULL,self);
}

static void beginBuffering(O2TIFFEncoderRef self){
   self->_bufferCapacity=256;
   self->_bufferCount=0;
   self->_mutableBytes=NSZoneMalloc(NULL,self->_bufferCapacity);
}

static void endBuffering(O2TIFFEncoderRef self){
   O2DataConsumerPutBytes(self->_consumer,self->_mutableBytes,self->_bufferCount);
   
   NSZoneFree(NULL,self->_mutableBytes);
   self->_mutableBytes=NULL;
   self->_consumerOffset+=self->_bufferCount;
}

static uint32_t currentPosition(O2TIFFEncoderRef self){
   return self->_consumerPosition;
}

static uint32_t setPosition(O2TIFFEncoderRef self,uint32_t value){
   uint32_t result=self->_consumerPosition;
   
   self->_consumerPosition=value;
   self->_bufferCount=value-self->_consumerOffset;
   
   return result;
}

static void ensureByteCount(O2TIFFEncoderRef self,size_t count){   
   if(self->_bufferCount+count>self->_bufferCapacity){
    while(self->_bufferCount+count>self->_bufferCapacity)
     self->_bufferCapacity*=2;
    
    self->_mutableBytes=NSZoneRealloc(NULL,self->_mutableBytes,self->_bufferCapacity);
   }
}

static void putBytes(O2TIFFEncoderRef self,uint8_t *values,uint32_t count){
   uint32_t i;
   
   ensureByteCount(self,count);

   for(i=0;i<count;i++,self->_bufferCount++,self->_consumerPosition++)
    self->_mutableBytes[self->_bufferCount]=values[i];

}

static void putUnsigned8(O2TIFFEncoderRef self,uint8_t value){
   putBytes(self,&value,1);
}

static void putUnsigned16(O2TIFFEncoderRef self,uint16_t value){
   uint8_t bytes[2];
   
   if(self->_bigEndian){
    bytes[0]=value>>8;
    bytes[1]=value&0xFF;
   }
   else {
    bytes[1]=value>>8;
    bytes[0]=value&0xFF;
   }
   
   putBytes(self,bytes,2);
}

static void putUnsigned32(O2TIFFEncoderRef self,uint32_t value){
   uint8_t bytes[4];
   
   if(self->_bigEndian){
    bytes[0]=value>>24;
    bytes[1]=value>>16;
    bytes[2]=value>>8;
    bytes[3]=value&0xFF;
   }
   else {
    bytes[3]=(value>>24)&0xFF;
    bytes[2]=(value>>16)&0xFF;
    bytes[1]=(value>>8);
    bytes[0]=value&0xFF;
   }
   
   putBytes(self,bytes,4);
}

static void putUnsigned32AtPosition(O2TIFFEncoderRef self,uint32_t value,uint32_t position){
   uint32_t save=setPosition(self,position);
   putUnsigned32(self,value);
   setPosition(self,save);
}


static void encodeUnsigned16(O2TIFFEncoderRef self,uint16_t value){
   putUnsigned16(self,NSTIFFTypeSHORT);
   putUnsigned32(self,1);
   putUnsigned16(self,value);
   putUnsigned16(self,0); // pad 
}

static void encodeUnsigned32(O2TIFFEncoderRef self,uint32_t value){
   putUnsigned16(self,NSTIFFTypeLONG);
   putUnsigned32(self,1);
   putUnsigned32(self,value);
}

static uint32_t reserveRational(O2TIFFEncoderRef self){
   uint32_t result=currentPosition(self);
   putUnsigned16(self,NSTIFFTypeRATIONAL);
   putUnsigned32(self,1);
   putUnsigned32(self,0);
   return result;
}

static void encodeRationalAtPosition(O2TIFFEncoderRef self,double value,uint32_t position){
   uint32_t save=setPosition(self,position);

   putUnsigned16(self,NSTIFFTypeRATIONAL);
   putUnsigned32(self,1);
   putUnsigned32(self,save);
   setPosition(self,save);

   uint32_t denominator=1000000;
   
   value*=denominator;
   putUnsigned32(self,value);
   putUnsigned32(self,denominator);
}

static void encodeUnsigned16OrUnsigned32(O2TIFFEncoderRef self,uint32_t value){
   if(value<=0xFFFF)
    encodeUnsigned16(self,value);
   else
    encodeUnsigned32(self,value);
}

#if 0
static void encodeUnsigned32AtPosition(O2TIFFEncoderRef self,uint32_t value,uint32_t position){
   uint32_t save=setPosition(self,position);
   
   putUnsigned16(self,NSTIFFTypeLONG);
   putUnsigned32(self,value);
   
   setPosition(self,save);
}


static void encodeArrayOfUnsigned8(O2TIFFEncoderRef self,uint8_t *values,uint32_t count){
   putUnsigned32(self,count);
   if(count==1)
    putUnsigned8(self,values[0]);
   else if(count==2){
    putUnsigned8(self,values[0]);
    putUnsigned8(self,values[1]);
   }
   else {
    uint32_t offset=self->_consumerPosition+4;
    
    putUnsigned32(self,offset);
    
    uint32_t i;
    for(i=0;i<count;i++)
     putUnsigned32(self,values[i]);
   }
}
#endif

static uint32_t reserveArrayOfUnsigned16(O2TIFFEncoderRef self){
   uint32_t result=currentPosition(self);
   
   putUnsigned16(self,NSTIFFTypeSHORT);
   putUnsigned32(self,0);
   putUnsigned32(self,0);
   
   return result;
}

static void encodeArrayOfUnsigned16AtPosition(O2TIFFEncoderRef self,uint16_t *values,size_t count,uint32_t position){
   uint32_t save=setPosition(self,position);
   
   putUnsigned16(self,NSTIFFTypeSHORT);
   putUnsigned32(self,count);
   
   if(count==1){
    putUnsigned16(self,values[0]);
    setPosition(self,save);
   }
   else if(count==2){
    putUnsigned16(self,values[0]);
    putUnsigned16(self,values[1]);
    setPosition(self,save);
   }
   else {
    int i;
    
    putUnsigned32(self,save);
    setPosition(self,save);

    for(i=0;i<count;i++)
     putUnsigned16(self,values[i]);
   }
}

static size_t reserveArrayOfUnsigned32(O2TIFFEncoderRef self){
   size_t result=currentPosition(self);
   
   putUnsigned16(self,NSTIFFTypeLONG);
   putUnsigned32(self,0);
   putUnsigned32(self,0);
   
   return result;
}

static void encodeArrayOfUnsigned32AtPosition(O2TIFFEncoderRef self,uint32_t *values,size_t count,uint32_t position){
   uint32_t save=setPosition(self,position);
   
   putUnsigned16(self,NSTIFFTypeLONG);
   putUnsigned32(self,count);
   if(count==1){
    putUnsigned32(self,values[0]);
    setPosition(self,save);
   }
   else {
    int i;
    
    putUnsigned32(self,save);
    setPosition(self,save);

    for(i=0;i<count;i++)
     putUnsigned32(self,values[i]);
   }

}

void O2TIFFEncoderBegin(O2TIFFEncoderRef self) {
  beginBuffering(self);
   if(self->_bigEndian){
    putUnsigned8(self,'M');
    putUnsigned8(self,'M');
   }
   else {
    putUnsigned8(self,'I');
    putUnsigned8(self,'I');
   }
   putUnsigned16(self,42);
   endBuffering(self);
}

void pack_argb8u_as_rgb8u(O2argb8u *imageRow,size_t width,uint8_t *tiffRow){
   int i,byteIndex=0;
   
   for(i=0;i<width;i++){
    O2argb8u pixel=imageRow[i];
    tiffRow[byteIndex++]=pixel.r;
    tiffRow[byteIndex++]=pixel.g;
    tiffRow[byteIndex++]=pixel.b;
   }
}

void pack_argb8u_as_rgba8u(O2argb8u *imageRow,size_t width,uint8_t *tiffRow){
   int i,byteIndex=0;
   
   for(i=0;i<width;i++){
    O2argb8u pixel=imageRow[i];
    tiffRow[byteIndex++]=pixel.r;
    tiffRow[byteIndex++]=pixel.g;
    tiffRow[byteIndex++]=pixel.b;
    tiffRow[byteIndex++]=pixel.a;
   }
}

static void pack_argb8u_as_gray8u(O2argb8u *imageRow,size_t width,uint8_t *tiffRow){
   size_t i;
   for(i=0;i<width;i++)
    tiffRow[i]=imageRow[i].r;
}

static void pack_argb8u_as_graya8u(O2argb8u *imageRow,size_t width,uint8_t *tiffRow){
   size_t i;
   for(i=0;i<width;i++){
    tiffRow[i*2]=imageRow[i].r;
    tiffRow[i*2+1]=imageRow[i].a;
   }
}

/* Raw 16-bit sample access for the TIFF encoder. The O2 32f readers round
   through 8 bits, so 16-bit sources are copied from the provider instead. */
typedef struct { uint16_t r,g,b,a; } tiff_rgba16;

static uint16_t rawSample16(const uint8_t *p,int little){
   return little?(uint16_t)(p[0]|(p[1]<<8)):(uint16_t)((p[0]<<8)|p[1]);
}

static tiff_rgba16 readPixel16(const uint8_t *p,size_t srcSamples,int little){
   tiff_rgba16 out={0,0,0,0xFFFF};
   uint16_t c[4]={0,0,0,0};
   size_t s;
   for(s=0;s<srcSamples;s++) c[s]=rawSample16(p+s*2,little);
   if(srcSamples<=2){
    out.r=out.g=out.b=c[0];
    out.a=(srcSamples==2)?c[1]:0xFFFF;
   } else {
    out.r=c[0]; out.g=c[1]; out.b=c[2];
    out.a=(srcSamples==4)?c[3]:0xFFFF;
   }
   return out;
}


/* Straight 8-bit samples from the provider: the O2 span readers premultiply
   unassociated alpha, while TIFF keeps the samples as they are stored. */
static BOOL readStraightRow8(O2ImageRef image,int y,uint8_t *rgba,size_t width){
   CFDataRef data=O2DataProviderCopyData(O2ImageGetDataProvider(image));
   if(data==NULL)
    return NO;
   const uint8_t *row=CFDataGetBytePtr(data)+(size_t)y*O2ImageGetBytesPerRow(image);
   O2BitmapInfo bi=O2ImageGetBitmapInfo(image);
   O2ImageAlphaInfo alpha=(O2ImageAlphaInfo)(bi&kO2BitmapAlphaInfoMask);
   BOOL little=(bi&kO2BitmapByteOrderMask)==kO2BitmapByteOrder32Little;
   size_t i;

   for(i=0;i<width;i++){
    const uint8_t *p=row+i*4;

    if(alpha==kO2ImageAlphaLast||alpha==kO2ImageAlphaNoneSkipLast){
     if(little){ rgba[i*4+0]=p[3]; rgba[i*4+1]=p[2]; rgba[i*4+2]=p[1]; rgba[i*4+3]=p[0]; }
     else { rgba[i*4+0]=p[0]; rgba[i*4+1]=p[1]; rgba[i*4+2]=p[2]; rgba[i*4+3]=p[3]; }
    }
    else {
     if(little){ rgba[i*4+0]=p[2]; rgba[i*4+1]=p[1]; rgba[i*4+2]=p[0]; rgba[i*4+3]=p[3]; }
     else { rgba[i*4+0]=p[1]; rgba[i*4+1]=p[2]; rgba[i*4+2]=p[3]; rgba[i*4+3]=p[0]; }
    }
   }
   CFRelease(data);
   return YES;
}

/* Straight gray+alpha samples (2 bytes per pixel) from the provider. */
static BOOL readStraightGrayAlphaRow8(O2ImageRef image,int y,uint8_t *ga,size_t width){
   CFDataRef data=O2DataProviderCopyData(O2ImageGetDataProvider(image));
   if(data==NULL)
    return NO;
   const uint8_t *row=CFDataGetBytePtr(data)+(size_t)y*O2ImageGetBytesPerRow(image);
   O2BitmapInfo bi=O2ImageGetBitmapInfo(image);
   O2ImageAlphaInfo alpha=(O2ImageAlphaInfo)(bi&kO2BitmapAlphaInfoMask);
   size_t i;

   for(i=0;i<width;i++){
    if(alpha==kO2ImageAlphaFirst){ ga[i*2]=row[i*2+1]; ga[i*2+1]=row[i*2]; }
    else { ga[i*2]=row[i*2]; ga[i*2+1]=row[i*2+1]; }
   }
   CFRelease(data);
   return YES;
}

void O2TIFFEncoderWriteImage(O2TIFFEncoderRef self,O2ImageRef image,CFDictionaryRef properties,bool lastImage) {
  size_t          imageWidth=O2ImageGetWidth(image);
  size_t          imageHeight=O2ImageGetHeight(image);
  O2ImageAlphaInfo imageAlphaInfo=O2ImageGetAlphaInfo(image);
  bool            imageHasAlpha=(imageAlphaInfo==kO2ImageAlphaPremultipliedLast ||
                                 imageAlphaInfo==kO2ImageAlphaPremultipliedFirst ||
                                 imageAlphaInfo==kO2ImageAlphaLast ||
                                 imageAlphaInfo==kO2ImageAlphaFirst);
  bool            associatedAlpha=(imageAlphaInfo==kO2ImageAlphaPremultipliedLast ||
                                   imageAlphaInfo==kO2ImageAlphaPremultipliedFirst);
  O2ColorSpaceRef imageColorSpace=O2ImageGetColorSpace(image);
  bool            imageIsGray=(imageColorSpace!=NULL && O2ColorSpaceGetModel(imageColorSpace)==kO2ColorSpaceModelMonochrome);
  bool            imageIsCMYK=(imageColorSpace!=NULL && O2ColorSpaceGetModel(imageColorSpace)==kO2ColorSpaceModelCMYK);
  O2BitmapInfo   imageBitmapInfo=O2ImageGetBitmapInfo(image);
  O2BitmapInfo   imageByteOrder=(O2BitmapInfo)(imageBitmapInfo&kO2BitmapByteOrderMask);
  int             sourceSamples=(int)(O2ImageGetBitsPerPixel(image)/(O2ImageGetBitsPerComponent(image)?O2ImageGetBitsPerComponent(image):8));
  int             littleSamples=(imageByteOrder==kO2BitmapByteOrder16Little || imageByteOrder==kO2BitmapByteOrder32Little);
  int tiffBitsPerComponent=8;
  CFDataRef rawProvider=NULL;
  if((O2ImageGetBitsPerComponent(image)==16 || imageIsCMYK) && sourceSamples>=1 && sourceSamples<=4 &&
     (sourceSamples<4 || imageIsCMYK || imageAlphaInfo==kO2ImageAlphaLast || imageAlphaInfo==kO2ImageAlphaPremultipliedLast || imageAlphaInfo==kO2ImageAlphaNoneSkipLast)){
   rawProvider=O2DataProviderCopyData(O2ImageGetDataProvider(image));
   if(rawProvider!=NULL && O2ImageGetBitsPerComponent(image)==16)
    tiffBitsPerComponent=16;
  }

  int tiffSamplesPerPixel=(imageIsGray?1:(imageIsCMYK?4:3))+(imageHasAlpha?1:0);
  int tiffBitsPerPixel=tiffBitsPerComponent*tiffSamplesPerPixel;
  int tiffBytesPerRow=(tiffBitsPerPixel*imageWidth)/8;
  
  size_t tiffPixelByteCount=imageHeight*tiffBytesPerRow;

  /* Host layout (F151 probe): strips first (RowsPerStrip =
     floor(131072/rowBytes), capped at the height, at least 1), then
     the IFD with ascending tags; external BitsPerSample,
     StripByteCounts, StripOffsets, SampleFormat arrays and any ICC
     profile (tag 8773) follow the IFD in that order. */
  CFDataRef iccData=properties!=NULL?(CFDataRef)CFDictionaryGetValue(properties,CFSTR("EdenTIFFICCData")):NULL;
  uint32_t iccLen=iccData!=NULL?(uint32_t)CFDataGetLength(iccData):0;
  if(iccLen==0) iccData=NULL;
  uint32_t tagCount=14+(imageHasAlpha?1:0)+(iccLen>0?1:0);
  uint32_t stripSize=(uint32_t)tiffPixelByteCount;
  uint32_t rowsPerStrip=(uint32_t)imageHeight;
  if(tiffBytesPerRow>0 && imageHeight>0){
   uint32_t bySize=131072u/(uint32_t)tiffBytesPerRow;
   if(bySize==0) bySize=1;
   if(bySize<rowsPerStrip) rowsPerStrip=bySize;
  }
  uint32_t stripCount=rowsPerStrip>0?(uint32_t)((imageHeight+rowsPerStrip-1)/rowsPerStrip):1;
  if(stripCount==0) stripCount=1;
  uint32_t *stripOffsets=NULL,*stripByteCounts=NULL;
  if(stripCount>1){
   stripOffsets=NSZoneMalloc(NULL,stripCount*sizeof(uint32_t));
   stripByteCounts=NSZoneMalloc(NULL,stripCount*sizeof(uint32_t));
  }
  O2argb8u imageRowBuffer[imageWidth];
  O2argb8u *imageRow;
  uint8_t tiffRowBuffer[tiffBytesPerRow];

  int y=0;

  if(self->_mutableBytes==NULL)
   beginBuffering(self);

  uint32_t imageStart=currentPosition(self);
  bool firstImage=!self->_wroteImage;
  uint32_t stripStart=imageStart+(firstImage?4:0);
  /* Host: the IFD starts on a word boundary, so an odd-sized strip area
     gets one pad byte. */
  uint32_t ifdOffset=stripStart+stripSize+(stripSize&1);
  uint32_t extOffset=ifdOffset+2+tagCount*12+4;
  uint32_t bpsOffset=0,sampleFormatOffset=0,iccOffset=0;
  uint32_t byteCountsOffset=0,stripOffsetsOffset=0;
  if(tiffSamplesPerPixel>2){bpsOffset=extOffset;extOffset+=(uint32_t)tiffSamplesPerPixel*2;}
  if(stripCount>1){
   uint32_t s;
   byteCountsOffset=extOffset;extOffset+=stripCount*4;
   stripOffsetsOffset=extOffset;extOffset+=stripCount*4;
   for(s=0;s<stripCount;s++){
    uint32_t rowsLeft=(uint32_t)imageHeight-s*rowsPerStrip;
    uint32_t rowsHere=rowsLeft<rowsPerStrip?rowsLeft:rowsPerStrip;
    stripByteCounts[s]=rowsHere*(uint32_t)tiffBytesPerRow;
    stripOffsets[s]=stripStart+s*rowsPerStrip*(uint32_t)tiffBytesPerRow;
   }
  }
  if(tiffSamplesPerPixel>2){sampleFormatOffset=extOffset;extOffset+=(uint32_t)tiffSamplesPerPixel*2;}
  if(iccLen>0){iccOffset=extOffset;extOffset+=iccLen;}

  if(self->_hasPendingNext){
   putUnsigned32AtPosition(self,ifdOffset,(uint32_t)self->_pendingNextPos);
   self->_hasPendingNext=false;
  }
  if(firstImage)
   putUnsigned32(self,ifdOffset);

   {
   int row;

   for(row=0;row<(int)imageHeight;row++,y++){
   
    if(tiffBitsPerComponent==16){
     const uint8_t *rowBytes=CFDataGetBytePtr(rawProvider)+(size_t)y*O2ImageGetBytesPerRow(image);
     size_t x;

     for(x=0;x<imageWidth;x++){
      tiff_rgba16 pixel=readPixel16(rowBytes+x*sourceSamples*2,sourceSamples,littleSamples);

      if(imageIsGray){
       putUnsigned16(self,pixel.r);
       if(imageHasAlpha) putUnsigned16(self,pixel.a);
      }
      else if(imageIsCMYK){
       putUnsigned16(self,pixel.r);
       putUnsigned16(self,pixel.g);
       putUnsigned16(self,pixel.b);
       putUnsigned16(self,pixel.a);
       if(imageHasAlpha){
        const uint8_t *ap=rowBytes+x*sourceSamples*2+8;
        putUnsigned16(self,rawSample16(ap,littleSamples));
       }
      }
      else {
       putUnsigned16(self,pixel.r);
       putUnsigned16(self,pixel.g);
       putUnsigned16(self,pixel.b);
       if(imageHasAlpha) putUnsigned16(self,pixel.a);
      }
     }
    }
    else if(imageIsCMYK && rawProvider!=NULL && CFDataGetLength(rawProvider)>=(CFIndex)((y+1)*O2ImageGetBytesPerRow(image))){
     const uint8_t *rowBytes=CFDataGetBytePtr(rawProvider)+(size_t)y*O2ImageGetBytesPerRow(image);
     if(sourceSamples>=4)
      putBytes(self,(uint8_t *)rowBytes,(uint32_t)(imageWidth*(imageHasAlpha?5:4)));
     else
      for(size_t x=0;x<imageWidth;x++){
       putBytes(self,(uint8_t *)rowBytes+x*sourceSamples,sourceSamples);
       if(imageHasAlpha) putUnsigned8(self,255);
      }
    }
    else {
     uint8_t straight[imageWidth*4];
     BOOL haveStraight=((imageAlphaInfo==kO2ImageAlphaLast||imageAlphaInfo==kO2ImageAlphaFirst) &&
                        O2ImageGetBitsPerPixel(image)==32 &&
                        readStraightRow8(image,y,straight,(size_t)imageWidth));
     BOOL haveGrayAlpha=((imageAlphaInfo==kO2ImageAlphaLast||imageAlphaInfo==kO2ImageAlphaFirst) &&
                         imageIsGray && imageHasAlpha &&
                         O2ImageGetBitsPerComponent(image)==8 &&
                         O2ImageGetBitsPerPixel(image)==16);

     if(haveStraight){
      size_t x;

      for(x=0;x<(size_t)imageWidth;x++){
       if(imageIsGray){
        tiffRowBuffer[x*2]=straight[x*4];
        if(imageHasAlpha) tiffRowBuffer[x*2+1]=straight[x*4+3];
       }
       else {
        tiffRowBuffer[x*4]=straight[x*4];
        tiffRowBuffer[x*4+1]=straight[x*4+1];
        tiffRowBuffer[x*4+2]=straight[x*4+2];
        if(imageHasAlpha) tiffRowBuffer[x*4+3]=straight[x*4+3];
       }
      }
     }
     else if(haveGrayAlpha && readStraightGrayAlphaRow8(image,y,tiffRowBuffer,(size_t)imageWidth)){
     }
     else {
      imageRow=image->_read_argb8u(image,0,y,imageRowBuffer,imageWidth);
      if(imageRow==NULL)
       imageRow=imageRowBuffer;

      if(imageIsGray){
       if(imageHasAlpha) pack_argb8u_as_graya8u(imageRow,imageWidth,tiffRowBuffer);
       else pack_argb8u_as_gray8u(imageRow,imageWidth,tiffRowBuffer);
      }
      else if(imageHasAlpha)
       pack_argb8u_as_rgba8u(imageRow,imageWidth,tiffRowBuffer);
      else
       pack_argb8u_as_rgb8u(imageRow,imageWidth,tiffRowBuffer);
     }

     putBytes(self,tiffRowBuffer,tiffBytesPerRow);
    }
   }
  }

  if(stripSize&1)
   putUnsigned8(self,0);

  putUnsigned16(self,tagCount);
  putUnsigned16(self,NSTIFFTagImageWidth);
  encodeUnsigned16OrUnsigned32(self,imageWidth);
  putUnsigned16(self,NSTIFFTagImageLength);
  encodeUnsigned16OrUnsigned32(self,imageHeight);
  putUnsigned16(self,NSTIFFTagBitsPerSample);
  putUnsigned16(self,NSTIFFTypeSHORT);
  putUnsigned32(self,tiffSamplesPerPixel);
  if(tiffSamplesPerPixel==1){putUnsigned16(self,(uint16_t)tiffBitsPerComponent);putUnsigned16(self,0);}
  else if(tiffSamplesPerPixel==2){putUnsigned16(self,(uint16_t)tiffBitsPerComponent);putUnsigned16(self,(uint16_t)tiffBitsPerComponent);}
  else putUnsigned32(self,bpsOffset);
  putUnsigned16(self,NSTIFFTagCompression);
  encodeUnsigned16(self,NSTIFFCompression_none);
  putUnsigned16(self,NSTIFFTagPhotometricInterpretation);
  encodeUnsigned16(self,imageIsGray?NSTIFFPhotometricInterpretationBlackIsZero:(imageIsCMYK?5:NSTIFFPhotometricInterpretationRGB));
  putUnsigned16(self,0x010a); /* FillOrder = 1 */
  encodeUnsigned16(self,1);
  putUnsigned16(self,NSTIFFTagStripOffsets);
  if(stripCount>1){putUnsigned16(self,NSTIFFTypeLONG);putUnsigned32(self,stripCount);putUnsigned32(self,stripOffsetsOffset);}
  else encodeUnsigned32(self,stripStart);
  putUnsigned16(self,NSTIFFTagOrientation);
  encodeUnsigned16(self,1);
  putUnsigned16(self,NSTIFFTagSamplesPerPixel);
  encodeUnsigned16(self,tiffSamplesPerPixel);
  putUnsigned16(self,NSTIFFTagRowsPerStrip);
  encodeUnsigned16OrUnsigned32(self,rowsPerStrip);
  putUnsigned16(self,NSTIFFTagStripByteCounts);
  if(stripCount>1){putUnsigned16(self,NSTIFFTypeLONG);putUnsigned32(self,stripCount);putUnsigned32(self,byteCountsOffset);}
  else encodeUnsigned32(self,stripSize);
  putUnsigned16(self,0x011c); /* PlanarConfiguration = 1 */
  encodeUnsigned16(self,1);
  putUnsigned16(self,NSTIFFTagResolutionUnit);
  encodeUnsigned16(self,NSTIFFResolutionUnit_inch);
  if(imageHasAlpha){
   putUnsigned16(self,NSTIFFTagExtraSamples);
   encodeUnsigned16(self,associatedAlpha?NSTIFFExtraSamples_associatedAlpha:NSTIFFExtraSamples_unassociatedAlpha);
  }
  putUnsigned16(self,NSTIFFTagSampleFormat);
  putUnsigned16(self,NSTIFFTypeSHORT);
  putUnsigned32(self,tiffSamplesPerPixel);
  if(tiffSamplesPerPixel==1){putUnsigned16(self,1);putUnsigned16(self,0);}
  else if(tiffSamplesPerPixel==2){putUnsigned16(self,1);putUnsigned16(self,1);}
  else putUnsigned32(self,sampleFormatOffset);
  if(iccLen>0){
   putUnsigned16(self,0x8773); /* InterColorProfile */
   putUnsigned16(self,7); /* NSTIFFTypeUNDEFINED */
   putUnsigned32(self,iccLen);
   putUnsigned32(self,iccOffset);
  }

  uint32_t nextEntryOffsetPosition=currentPosition(self);
  putUnsigned32(self,0);
  if(!lastImage){
   self->_pendingNextPos=nextEntryOffsetPosition;
   self->_hasPendingNext=true;
  }

  {
   int si;
   if(bpsOffset!=0)
    for(si=0;si<tiffSamplesPerPixel;si++) putUnsigned16(self,(uint16_t)tiffBitsPerComponent);
   if(stripCount>1){
    uint32_t s;
    for(s=0;s<stripCount;s++) putUnsigned32(self,stripByteCounts[s]);
    for(s=0;s<stripCount;s++) putUnsigned32(self,stripOffsets[s]);
   }
   if(sampleFormatOffset!=0)
    for(si=0;si<tiffSamplesPerPixel;si++) putUnsigned16(self,1);
   if(iccLen>0)
    putBytes(self,(uint8_t *)CFDataGetBytePtr(iccData),iccLen);
  }

  if(rawProvider!=NULL)
   CFRelease(rawProvider);
  if(stripOffsets!=NULL) NSZoneFree(NULL,stripOffsets);
  if(stripByteCounts!=NULL) NSZoneFree(NULL,stripByteCounts);

  self->_wroteImage=true;
  if(lastImage)
   endBuffering(self);
}

void O2TIFFEncoderEnd(O2TIFFEncoderRef self) {
 if(self->_mutableBytes!=NULL)
  endBuffering(self);
}
