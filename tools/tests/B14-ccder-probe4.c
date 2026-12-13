#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
typedef struct { const uint8_t *begin; const uint8_t *end; } range_t;
typedef struct { size_t size; const uint8_t *bytes; } lenfirst_t;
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
    range_t rg={blob,blob+blen};
    lenfirst_t lf={blen,blob};
    const char *m=argv[1];
    size_t out=0xAAAAAAAAAAAAAAAAULL; size_t r=0;
    void *f=(void*)ccder_blob_decode_len;
    if(!strncmp(m,"P1",2)){ typedef size_t (*F)(range_t*,size_t*); r=((F)f)(&rg,&out); }
    else if(!strncmp(m,"P2",2)){ typedef size_t (*F)(range_t); r=((F)f)(rg); out=0xBBBB; }
    else if(!strncmp(m,"P3",2)){ typedef size_t (*F)(range_t,size_t*); range_t r2={blob,blob+blen}; r=((F)f)(r2,&out); }
    else if(!strncmp(m,"P4",2)){ typedef size_t (*F)(lenfirst_t*,size_t*); r=((F)f)(&lf,&out); }
    else if(!strncmp(m,"P5",2)){ typedef size_t (*F)(range_t*,uint8_t*,size_t*); uint8_t ot=0xEE; r=((F)f)(&rg,&ot,&out); printf("%s %s r=%zu out=%zu tag=0x%02x\n",m,vec,r,out,ot); return 0; }
    else if(!strncmp(m,"P6",2)){ typedef size_t (*F)(range_t*,size_t*,uint8_t); r=((F)f)(&rg,&out,type); }
    else if(!strncmp(m,"P7",2)){ typedef size_t (*F)(uint8_t,range_t*,size_t*); r=((F)f)(type,&rg,&out); }
    else if(!strncmp(m,"P8",2)){ typedef size_t (*F)(range_t*,size_t*); range_t r2={blob,blob+blen}; /*2nd arg also range*/ size_t dummy=((F)f)(&r2,(size_t*)&rg); (void)dummy; out=0xCCCC; }
    else { printf("unknown\n"); return 2; }
    printf("%s %s r=%zu out=%zu\n",m,vec,r,out);
    fflush(stdout);
    return 0;
}
