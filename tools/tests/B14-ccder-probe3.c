#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
typedef struct { const uint8_t *bytes; size_t size; } blob_t;
static const uint8_t seq3[]={0x30,0x03,0x02,0x01,0x05};
static const uint8_t int1[]={0x02,0x01,0x05};
static uint8_t long128[3+128];
extern size_t ccder_blob_decode_len();
int main(int argc,char**argv){
    if(argc<3) return 2;
    long128[0]=0x04; long128[1]=0x81; long128[2]=0x80;
    const char *vec=argv[2];
    const uint8_t *blob=seq3; size_t blen=sizeof seq3; uint8_t type=0x30;
    if(!strcmp(vec,"int")){ blob=int1; blen=sizeof int1; type=0x02; }
    else if(!strcmp(vec,"long")){ blob=long128; blen=sizeof long128; type=0x04; }
    else if(!strcmp(vec,"seq_t4")){ type=0x04; }
    blob_t bs={blob,blen};
    const char *m=argv[1];
    size_t out=999; size_t r=0;
    void *f=(void*)ccder_blob_decode_len;
    if(!strcmp(m,"M")){ typedef size_t (*F)(blob_t*,uint8_t,size_t*); r=((F)f)(&bs,type,&out); }
    else if(!strcmp(m,"N")){ typedef size_t (*F)(uint8_t,blob_t*,size_t*); r=((F)f)(type,&bs,&out); }
    else if(!strcmp(m,"O")){ typedef size_t (*F)(blob_t*,size_t*); r=((F)f)(&bs,&out); }
    else if(!strcmp(m,"Q")){ typedef size_t (*F)(blob_t,uint8_t,size_t*); blob_t b2={blob,blen}; r=((F)f)(b2,type,&out); }
    else if(!strcmp(m,"R")){ typedef size_t (*F)(uint8_t,blob_t,size_t*); blob_t b2={blob,blen}; r=((F)f)(type,b2,&out); }
    else if(!strcmp(m,"S")){ typedef size_t (*F)(blob_t*,size_t*,uint8_t); r=((F)f)(&bs,&out,type); }
    else if(!strcmp(m,"T")){ typedef size_t (*F)(uint8_t,blob_t*); r=((F)f)(type,&bs); out=777; }
    else if(!strcmp(m,"U")){ typedef size_t (*F)(blob_t*); r=((F)f)(&bs); out=777; }
    else if(!strcmp(m,"V")){ typedef size_t (*F)(uint8_t,size_t*,blob_t*); r=((F)f)(type,&out,&bs); }
    else if(!strcmp(m,"W")){ typedef size_t (*F)(blob_t*,size_t*); blob_t bs2={blob,blen}; r=((F)f)(&bs2,&out); }
    else { printf("unknown\n"); return 2; }
    printf("%s %s r=%zu out=%zu\n",m,vec,r,out);
    fflush(stdout);
    return 0;
}
