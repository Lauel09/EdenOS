// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2Encoder_GIF.h>
#import <Onyx2D/O2ColorSpace.h>
#import <string.h>
#import <stdlib.h>

O2GIFEncoderRef O2GIFEncoderCreate(O2DataConsumerRef consumer) {
    O2GIFEncoderRef self=NSZoneCalloc(NULL,1,sizeof(struct O2GIFEncoder));
    self->_consumer=(id)CFRetain(consumer);
    return self;
}

void O2GIFEncoderDealloc(O2GIFEncoderRef self) {
    if(self->_consumer!=NULL)
     CFRelease(self->_consumer);
    if(self->_buf!=NULL)
     NSZoneFree(NULL,self->_buf);
    NSZoneFree(NULL,self);
}

static uint8_t unpremultiply(uint8_t c,uint8_t a){
    if(a==0)
     return 0;
    unsigned v=((unsigned)c*255+(a/2))/a;
    return (uint8_t)(v>255?255:v);
}

static void putBytes(O2GIFEncoderRef self,const uint8_t *b,size_t n){
    if(self->_buffering){
        if(self->_buflen+n>self->_bufcap){
            size_t cap=self->_bufcap?self->_bufcap:8192;
            while(cap<self->_buflen+n)
             cap*=2;
            self->_buf=NSZoneRealloc(NULL,self->_buf,cap);
            self->_bufcap=cap;
        }
        memcpy(self->_buf+self->_buflen,b,n);
        self->_buflen+=n;
        return;
    }
    O2DataConsumerPutBytes(self->_consumer,b,n);
}

static void putByte(O2GIFEncoderRef self,uint8_t v){
    O2DataConsumerPutBytes(self->_consumer,&v,1);
}

typedef struct {
    int32_t sr,sg,sb;
    int32_t count;
    int16_t paletteIndex;
} O2GIFBin;

typedef struct {
    uint8_t r,g,b;
    uint8_t keyR,keyG,keyB;
} O2GIFEntry;

static int cmpEntry(const void *pa,const void *pb){
    const O2GIFEntry *a=pa,*b=pb;
    if(a->keyG!=b->keyG) return (int)a->keyG-(int)b->keyG;
    if(a->keyR!=b->keyR) return (int)a->keyR-(int)b->keyR;
    return (int)a->keyB-(int)b->keyB;
}

#define GIF_HASH_SIZE 8192
#define GIF_DICT_LIMIT 4094

typedef struct {
    int32_t prefix;
    int32_t code;
    uint16_t key;
    bool used;
} GIFDictEntry;

static void dictClear(GIFDictEntry *table){
    memset(table,0,GIF_HASH_SIZE*sizeof(GIFDictEntry));
}

static int32_t dictFind(GIFDictEntry *table,int32_t prefix,int32_t k){
    uint32_t h=((uint32_t)prefix*257u+(uint32_t)k*31u)&(GIF_HASH_SIZE-1);
    while(table[h].used){
        if(table[h].prefix==prefix && table[h].key==(uint16_t)k)
         return table[h].code;
        h=(h+1)&(GIF_HASH_SIZE-1);
    }
    return -1;
}

static void dictInsert(GIFDictEntry *table,int32_t prefix,int32_t k,int32_t code){
    uint32_t h=((uint32_t)prefix*257u+(uint32_t)k*31u)&(GIF_HASH_SIZE-1);
    while(table[h].used)
     h=(h+1)&(GIF_HASH_SIZE-1);
    table[h].used=true;
    table[h].prefix=prefix;
    table[h].key=(uint16_t)k;
    table[h].code=code;
}

/* Output mirrors the host ImageIO GIF encoder (measured on the reference Mac,
   out/F20/gifprobe*.c): GIF87a, a GCE always, disposal 1 (opaque) or 2 with a
   transparent index (image has alpha). RGB pixels are binned by 5 bits per
   channel (the black and white bins become forced palette entries 0 and last,
   other entries are the rounded bin averages, ordered by (g,r,b) bin), alpha
   below 64 is transparent, and LZW is the standard stream with the code-size
   growth after assigning code 2^bits-1. Images whose 5-bit bins exceed the
   palette fall back to a 3-3-2 binning (valid GIF, not host-identical). */
void O2GIFEncoderWriteImage(O2GIFEncoderRef self,O2ImageRef image,CFDictionaryRef properties) {
    size_t w=O2ImageGetWidth(image);
    size_t h=O2ImageGetHeight(image);
    O2ImageAlphaInfo alphaInfo=O2ImageGetAlphaInfo(image);
    bool hasAlpha=(alphaInfo==kO2ImageAlphaPremultipliedLast ||
                   alphaInfo==kO2ImageAlphaPremultipliedFirst ||
                   alphaInfo==kO2ImageAlphaLast ||
                   alphaInfo==kO2ImageAlphaFirst);
    O2ColorSpaceRef cs=O2ImageGetColorSpace(image);
    bool isGray=(cs!=NULL && O2ColorSpaceGetModel(cs)==kO2ColorSpaceModelMonochrome);
    size_t npix=w*h;
    O2argb8u *pixels=NULL;
    O2GIFEntry *entries=NULL;
    GIFDictEntry *dict=NULL;
    uint8_t *palette=NULL;
    size_t entryCount=0,paletteLen=0,paletteSize=2;
    int transIndex=-1;
    int whiteIndex=-1;
    uint32_t y;
    size_t i,j;

    if(self->_wroteImage || npix==0)
     return;
    self->_wroteImage=true;

    pixels=NSZoneMalloc(NULL,npix*sizeof(O2argb8u));
    for(y=0;y<h;y++){
        O2argb8u *dst=pixels+(size_t)y*w;
        O2argb8u *row=image->_read_argb8u(image,0,(int)y,dst,(int)w);
        if(row!=NULL && row!=dst)
         memcpy(dst,row,w*sizeof(O2argb8u));
    }

    palette=NSZoneMalloc(NULL,256*3);
    memset(palette,0,256*3);

    if(isGray){
        bool seen[256]={0};
        size_t vals[256];
        size_t nvals=0;
        for(i=0;i<npix;i++){
            if(hasAlpha && pixels[i].a<64)
             continue;
            seen[pixels[i].r]=true;
        }
        for(i=0;i<256;i++)
         if(seen[i])
          vals[nvals++]=(size_t)i;
        entryCount=nvals;
        for(i=0;i<nvals;i++){
            palette[i*3]=(uint8_t)vals[i];
            palette[i*3+1]=(uint8_t)vals[i];
            palette[i*3+2]=(uint8_t)vals[i];
        }
        paletteLen=nvals;
        if(hasAlpha && paletteLen<256){
            transIndex=(int)paletteLen;
            paletteLen++;
        }
        else if(hasAlpha){
            transIndex=255;
        }
        paletteSize=2;
        while(paletteSize<paletteLen||paletteSize<2)
         paletteSize*=2;
        if(paletteSize>256)
         paletteSize=256;
    }
    else{
        O2GIFBin *bins=NSZoneCalloc(NULL,32768,sizeof(O2GIFBin));
        bool coarse=false;
        size_t nbins=0;
        for(j=0;j<2;j++){
            memset(bins,0,32768*sizeof(O2GIFBin));
            nbins=0;
            for(i=0;i<npix;i++){
                uint8_t a=pixels[i].a;
                uint8_t r=hasAlpha?unpremultiply(pixels[i].r,a):pixels[i].r;
                uint8_t g=hasAlpha?unpremultiply(pixels[i].g,a):pixels[i].g;
                uint8_t b=hasAlpha?unpremultiply(pixels[i].b,a):pixels[i].b;
                uint32_t br,bg,bb;
                if(coarse){
                    br=r>>5; bg=g>>5; bb=b>>6;
                }
                else{
                    br=r>>3; bg=g>>3; bb=b>>3;
                }
                if(br==bg && bg==bb && (coarse?(br==0||br==7)&&(bg==7||bg==0):false))
                 continue;
                if(!coarse && br==0 && bg==0 && bb==0)
                 continue;
                if(!coarse && br==31 && bg==31 && bb==31)
                 continue;
                if(coarse && br==0 && bg==0 && bb==0)
                 continue;
                if(coarse && br==7 && bg==7 && bb==3)
                 continue;
                {
                    size_t binIdx=coarse?((br*8+bg)*4+bb):(((size_t)br*32+bg)*32+bb);
                    O2GIFBin *bin=&bins[binIdx];
                    if(bin->count==0)
                     nbins++;
                    bin->sr+=r; bin->sg+=g; bin->sb+=b; bin->count++;
                }
            }
            if(nbins+2+(hasAlpha?1:0)<=256)
             break;
            coarse=true;
        }
        entries=NSZoneMalloc(NULL,(nbins?nbins:1)*sizeof(O2GIFEntry));
        entryCount=0;
        for(i=0;i<32768;i++){
            if(bins[i].count==0)
             continue;
            entries[entryCount].r=(uint8_t)((2*bins[i].sr+bins[i].count)/(2*bins[i].count));
            entries[entryCount].g=(uint8_t)((2*bins[i].sg+bins[i].count)/(2*bins[i].count));
            entries[entryCount].b=(uint8_t)((2*bins[i].sb+bins[i].count)/(2*bins[i].count));
            if(coarse){
                entries[entryCount].keyR=(uint8_t)(i/32);
                entries[entryCount].keyG=(uint8_t)((i/4)%8);
                entries[entryCount].keyB=(uint8_t)(i%4);
                bins[i].paletteIndex=(int16_t)entryCount;
            }
            else{
                entries[entryCount].keyR=(uint8_t)(i/1024);
                entries[entryCount].keyG=(uint8_t)((i/32)%32);
                entries[entryCount].keyB=(uint8_t)(i%32);
            }
            entryCount++;
        }
        qsort(entries,entryCount,sizeof(O2GIFEntry),cmpEntry);
        (void)coarse;
        palette[0]=0; palette[1]=0; palette[2]=0;
        for(i=0;i<entryCount;i++){
            palette[(1+i)*3]=entries[i].r;
            palette[(1+i)*3+1]=entries[i].g;
            palette[(1+i)*3+2]=entries[i].b;
        }
        whiteIndex=(int)(1+entryCount);
        palette[whiteIndex*3]=255;
        palette[whiteIndex*3+1]=255;
        palette[whiteIndex*3+2]=255;
        paletteLen=(size_t)whiteIndex+1;
        if(hasAlpha){
            transIndex=(int)paletteLen;
            paletteLen++;
        }
        paletteSize=2;
        while(paletteSize<paletteLen)
         paletteSize*=2;
        /* map bins to palette indexes in sorted-entry order */
        if(!coarse){
            for(i=0;i<entryCount;i++){
                size_t binIdx=(((size_t)entries[i].keyR*32)+entries[i].keyG)*32+entries[i].keyB;
                bins[binIdx].paletteIndex=(int16_t)(1+i);
            }
        }
        else{
            /* coarse bin index was (br*8+bg)*4+bb; recover sorted index by key */
            for(i=0;i<entryCount;i++){
                size_t binIdx=((size_t)entries[i].keyR*8+entries[i].keyG)*4+entries[i].keyB;
                bins[binIdx].paletteIndex=(int16_t)(1+i);
            }
        }
        /* stash bins for index mapping below via a static-ish path: recompute per pixel */
        /* (bins freed after mapping loop uses it) */
        {
            uint8_t magic[6]={'G','I','F','8','7','a'};
            int lg=0;
            size_t ps=paletteSize;
            while(ps>1){ lg++; ps>>=1; }
            putBytes(self,magic,6);
            putByte(self,(uint8_t)w);
            putByte(self,(uint8_t)(w>>8));
            putByte(self,(uint8_t)h);
            putByte(self,(uint8_t)(h>>8));
            putByte(self,(uint8_t)(0x80|((lg-1)<<4)|(lg-1)));
            putByte(self,0);
            putByte(self,0);
            putBytes(self,palette,paletteSize*3);
            {
                uint8_t gce[8]={0x21,0xf9,4,(uint8_t)(hasAlpha?0x09:0x04),0,0,0,0};
                if(transIndex>=0)
                 gce[6]=(uint8_t)transIndex;
                putBytes(self,gce,8);
            }
            {
                uint8_t desc[10]={0x2c,0,0,0,0,(uint8_t)w,(uint8_t)(w>>8),(uint8_t)h,(uint8_t)(h>>8),0};
                putBytes(self,desc,10);
            }
            {
                int minCode=lg<2?2:lg;
                int32_t clearCode=1<<minCode;
                int32_t eoiCode=clearCode+1;
                int32_t nextCode=0,codeSize=0;
                uint32_t bitBuffer=0;
                int bitCount=0;
                uint8_t block[255];
                int blockLen=0;
                dict=NSZoneMalloc(NULL,GIF_HASH_SIZE*sizeof(GIFDictEntry));
                putByte(self,(uint8_t)minCode);
                dictClear(dict);
                nextCode=eoiCode+1;
                codeSize=minCode+1;
                /* clear code */
                {
                    int32_t code=clearCode;
                    bitBuffer|=(uint32_t)code<<bitCount;
                    bitCount+=codeSize;
                    while(bitCount>=8){
                        block[blockLen++]=(uint8_t)bitBuffer;
                        bitBuffer>>=8; bitCount-=8;
                        if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; }
                    }
                }
                {
                    int32_t wcode=-1;
                    for(i=0;i<npix;i++){
                        uint8_t a=pixels[i].a;
                        int32_t idx;
                        if(isGray){
                            idx=-1;
                        }
                        else if(hasAlpha && a<64){
                            idx=transIndex;
                        }
                        else{
                            uint8_t r=hasAlpha?unpremultiply(pixels[i].r,a):pixels[i].r;
                            uint8_t g=hasAlpha?unpremultiply(pixels[i].g,a):pixels[i].g;
                            uint8_t b=hasAlpha?unpremultiply(pixels[i].b,a):pixels[i].b;
                            size_t binIdx;
                            if(coarse){
                                uint32_t br=r>>5,bg=g>>5,bb=b>>6;
                                if(br==0&&bg==0&&bb==0) idx=0;
                                else if(br==7&&bg==7&&bb==3) idx=whiteIndex;
                                else { binIdx=((size_t)br*8+bg)*4+bb; idx=bins[binIdx].paletteIndex; }
                            }
                            else{
                                uint32_t br=r>>3,bg=g>>3,bb=b>>3;
                                if(br==0&&bg==0&&bb==0) idx=0;
                                else if(br==31&&bg==31&&bb==31) idx=whiteIndex;
                                else { binIdx=(((size_t)br*32)+bg)*32+bb; idx=bins[binIdx].paletteIndex; }
                            }
                        }
                        if(wcode<0){
                            wcode=idx;
                            continue;
                        }
                        {
                            int32_t found=dictFind(dict,wcode,idx);
                            if(found>=0){
                                wcode=found;
                                continue;
                            }
                        }
                        /* emit wcode */
                        bitBuffer|=(uint32_t)wcode<<bitCount;
                        bitCount+=codeSize;
                        while(bitCount>=8){
                            block[blockLen++]=(uint8_t)bitBuffer;
                            bitBuffer>>=8; bitCount-=8;
                            if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; }
                        }
                        dictInsert(dict,wcode,idx,nextCode);
                        nextCode++;
                        if(nextCode-1==(1<<codeSize) && codeSize<12)
                         codeSize++;
                        if(nextCode>GIF_DICT_LIMIT){
                            /* clear code at current code size */
                            bitBuffer|=(uint32_t)clearCode<<bitCount;
                            bitCount+=codeSize;
                            while(bitCount>=8){
                                block[blockLen++]=(uint8_t)bitBuffer;
                                bitBuffer>>=8; bitCount-=8;
                                if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; }
                            }
                            dictClear(dict);
                            nextCode=eoiCode+1;
                            codeSize=minCode+1;
                        }
                        wcode=idx;
                    }
                    /* final wcode */
                    if(wcode>=0){
                        bitBuffer|=(uint32_t)wcode<<bitCount;
                        bitCount+=codeSize;
                        while(bitCount>=8){
                            block[blockLen++]=(uint8_t)bitBuffer;
                            bitBuffer>>=8; bitCount-=8;
                            if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; }
                        }
                    }
                    /* eoi */
                    bitBuffer|=(uint32_t)eoiCode<<bitCount;
                    bitCount+=codeSize;
                    while(bitCount>=8){
                        block[blockLen++]=(uint8_t)bitBuffer;
                        bitBuffer>>=8; bitCount-=8;
                        if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; }
                    }
                    if(bitCount>0)
                     block[blockLen++]=(uint8_t)bitBuffer;
                }
                if(blockLen>0){ putByte(self,(uint8_t)blockLen); putBytes(self,block,blockLen); }
                putByte(self,0);
            }
            putByte(self,0x3b);
        }
        NSZoneFree(NULL,bins);
        NSZoneFree(NULL,entries);
        NSZoneFree(NULL,dict);
        NSZoneFree(NULL,pixels);
        NSZoneFree(NULL,palette);
        return;
    }

    /* grayscale path */
    {
        uint8_t magic[6]={'G','I','F','8','7','a'};
        int lg=0;
        size_t ps=paletteSize;
        int16_t grayIndex[256];
        int minCode;
        int32_t clearCode,eoiCode,nextCode,codeSize;
        uint32_t bitBuffer=0;
        int bitCount=0;
        uint8_t block[255];
        int blockLen=0;
        int32_t wcode=-1;
        while(ps>1){ lg++; ps>>=1; }
        for(i=0;i<256;i++) grayIndex[i]=(int16_t)i;
        putBytes(self,magic,6);
        putByte(self,(uint8_t)w);
        putByte(self,(uint8_t)(w>>8));
        putByte(self,(uint8_t)h);
        putByte(self,(uint8_t)(h>>8));
        putByte(self,(uint8_t)(0x80|((lg-1)<<4)|(lg-1)));
        putByte(self,0);
        putByte(self,0);
        putBytes(self,palette,paletteSize*3);
        {
            uint8_t gce[8]={0x21,0xf9,4,(uint8_t)(hasAlpha?0x09:0x04),0,0,0,0};
            if(transIndex>=0) gce[6]=(uint8_t)transIndex;
            putBytes(self,gce,8);
        }
        {
            uint8_t desc[10]={0x2c,0,0,0,0,(uint8_t)w,(uint8_t)(w>>8),(uint8_t)h,(uint8_t)(h>>8),0};
            putBytes(self,desc,10);
        }
        minCode=lg<2?2:lg;
        putByte(self,(uint8_t)minCode);
        clearCode=1<<minCode;
        eoiCode=clearCode+1;
        dict=NSZoneMalloc(NULL,GIF_HASH_SIZE*sizeof(GIFDictEntry));
        dictClear(dict);
        nextCode=eoiCode+1;
        codeSize=minCode+1;
        /* clear */
        bitBuffer|=(uint32_t)clearCode<<bitCount; bitCount+=codeSize;
        while(bitCount>=8){ block[blockLen++]=(uint8_t)bitBuffer; bitBuffer>>=8; bitCount-=8; if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; } }
        for(i=0;i<npix;i++){
            int32_t idx;
            if(hasAlpha && pixels[i].a<64){
                idx=transIndex;
            }
            else{
                size_t vi;
                idx=0;
                for(vi=0;vi<entryCount;vi++)
                 if(palette[vi*3]==pixels[i].r){ idx=(int32_t)vi; break; }
            }
            if(wcode<0){ wcode=idx; continue; }
            {
                int32_t found=dictFind(dict,wcode,idx);
                if(found>=0){ wcode=found; continue; }
            }
            bitBuffer|=(uint32_t)wcode<<bitCount; bitCount+=codeSize;
            while(bitCount>=8){ block[blockLen++]=(uint8_t)bitBuffer; bitBuffer>>=8; bitCount-=8; if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; } }
            dictInsert(dict,wcode,idx,nextCode);
            nextCode++;
            if(nextCode-1==(1<<codeSize) && codeSize<12) codeSize++;
            if(nextCode>GIF_DICT_LIMIT){
                bitBuffer|=(uint32_t)clearCode<<bitCount; bitCount+=codeSize;
                while(bitCount>=8){ block[blockLen++]=(uint8_t)bitBuffer; bitBuffer>>=8; bitCount-=8; if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; } }
                dictClear(dict);
                nextCode=eoiCode+1;
                codeSize=minCode+1;
            }
            wcode=idx;
        }
        if(wcode>=0){
            bitBuffer|=(uint32_t)wcode<<bitCount; bitCount+=codeSize;
            while(bitCount>=8){ block[blockLen++]=(uint8_t)bitBuffer; bitBuffer>>=8; bitCount-=8; if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; } }
        }
        bitBuffer|=(uint32_t)eoiCode<<bitCount; bitCount+=codeSize;
        while(bitCount>=8){ block[blockLen++]=(uint8_t)bitBuffer; bitBuffer>>=8; bitCount-=8; if(blockLen==255){ putByte(self,255); putBytes(self,block,255); blockLen=0; } }
        if(bitCount>0) block[blockLen++]=(uint8_t)bitBuffer;
        if(blockLen>0){ putByte(self,(uint8_t)blockLen); putBytes(self,block,blockLen); }
        putByte(self,0);
        putByte(self,0x3b);
    }
    NSZoneFree(NULL,pixels);
    NSZoneFree(NULL,palette);
    NSZoneFree(NULL,dict);
}
