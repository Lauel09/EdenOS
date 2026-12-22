#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
typedef struct { const uint8_t *begin; const uint8_t *end; } range_t;
static const uint8_t seq3[]={0x30,0x03,0x02,0x01,0x05};
static const uint8_t int1[]={0x02,0x01,0x05};
static uint8_t long128[3+128];
static const uint8_t len81[]={0x81,0x80};
static const uint8_t len82[]={0x82,0x01,0x00};
static const uint8_t len80[]={0x80};
static const uint8_t trust[]={0x30,0x82,0x01,0x00,0x02,0x01,0x05};
extern size_t ccder_blob_decode_len();
extern size_t ccder_blob_decode_tag();
extern size_t ccder_blob_decode_tl();
extern size_t ccder_blob_decode_sequence_tl();
extern size_t ccder_blob_decode_range();
static void mk(const char *vec, range_t *rg){
    long128[0]=0x04; long128[1]=0x81; long128[2]=0x80;
    const uint8_t *b=seq3; size_t n=sizeof seq3;
    if(!strcmp(vec,"int")){ b=int1; n=sizeof int1; }
    else if(!strcmp(vec,"long")){ b=long128; n=sizeof long128; }
    else if(!strcmp(vec,"len81")){ b=len81; n=sizeof len81; }
    else if(!strcmp(vec,"len82")){ b=len82; n=sizeof len82; }
    else if(!strcmp(vec,"len80")){ b=len80; n=sizeof len80; }
    else if(!strcmp(vec,"trust")){ b=trust; n=sizeof trust; }
    rg->begin=b; rg->end=b+n;
}
int main(int argc,char**argv){
    if(argc<3) return 2;
    const char *m=argv[1]; range_t rg; mk(argv[2],&rg);
    size_t out=0xAAAAAAAAAAAAAAAAULL, out2=0xBBBBBBBBBBBBBBBBULL; size_t r=0;
    range_t rout={0,0};
    if(!strcmp(m,"len")){ r=((size_t(*)(range_t*,size_t*))(void*)ccder_blob_decode_len)(&rg,&out); printf("len %s r=%zu out=%zu\n",argv[2],r,out); }
    else if(!strcmp(m,"tag8")){ r=((size_t(*)(range_t*,size_t*))(void*)ccder_blob_decode_tag)(&rg,&out); printf("tag8 %s r=%zu out=0x%zx\n",argv[2],r,out); }
    else if(!strcmp(m,"tag1")){ uint8_t t=0xEE; r=((size_t(*)(range_t*,uint8_t*))(void*)ccder_blob_decode_tag)(&rg,&t); printf("tag1 %s r=%zu tag=0x%02x\n",argv[2],r,t); }
    else if(!strcmp(m,"tlTL")){ r=((size_t(*)(range_t*,size_t*,size_t*))(void*)ccder_blob_decode_tl)(&rg,&out,&out2); printf("tlTL %s r=%zu o1=0x%zx o2=%zu\n",argv[2],r,out,out2); }
    else if(!strcmp(m,"tlLT")){ r=((size_t(*)(range_t*,size_t*,size_t*))(void*)ccder_blob_decode_tl)(&rg,&out2,&out); printf("tlLT %s r=%zu tag=0x%zx len=%zu\n",argv[2],r,out,out2); }
    else if(!strcmp(m,"seqlen")){ r=((size_t(*)(range_t*,size_t*))(void*)ccder_blob_decode_sequence_tl)(&rg,&out); printf("seqlen %s r=%zu out=%zu\n",argv[2],r,out); }
    else if(!strcmp(m,"seqTL")){ r=((size_t(*)(range_t*,size_t*,size_t*))(void*)ccder_blob_decode_sequence_tl)(&rg,&out,&out2); printf("seqTL %s r=%zu o1=%zu o2=%zu\n",argv[2],r,out,out2); }
    else if(!strcmp(m,"rngRR")){ r=((size_t(*)(range_t*,range_t*))(void*)ccder_blob_decode_range)(&rg,&rout); printf("rngRR %s r=%zu begin_off=%ld end_off=%ld sz=%zu\n",argv[2],r,(long)(rout.begin-rg.begin),(long)(rout.end-rg.begin),(size_t)(rout.end-rout.begin)); }
    else if(!strcmp(m,"rngLL")){ r=((size_t(*)(range_t*,size_t*,size_t*))(void*)ccder_blob_decode_range)(&rg,&out,&out2); printf("rngLL %s r=%zu o1=%zu o2=%zu\n",argv[2],r,out,out2); }
    else if(!strcmp(m,"rngL")){ r=((size_t(*)(range_t*,size_t*))(void*)ccder_blob_decode_range)(&rg,&out); printf("rngL %s r=%zu out=%zu\n",argv[2],r,out); }
    else { printf("unknown\n"); return 2; }
    fflush(stdout);
    return 0;
}
