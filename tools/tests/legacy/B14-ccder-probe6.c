#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
typedef struct { const uint8_t *begin; const uint8_t *end; } range_t;
static const uint8_t seq3[]={0x30,0x03,0x02,0x01,0x05};
static const uint8_t int1[]={0x02,0x01,0x05};
static uint8_t buf300[4+300];
static uint8_t buf128[2+128];
extern size_t ccder_blob_decode_len();
extern size_t ccder_blob_decode_tag();
extern size_t ccder_blob_decode_tl();
extern size_t ccder_blob_decode_sequence_tl();
extern size_t ccder_blob_decode_range();
static void mk(const char *vec, range_t *rg, uint8_t *type){
    buf300[0]=0x04; buf300[1]=0x82; buf300[2]=0x01; buf300[3]=0x2C;
    buf128[0]=0x81; buf128[1]=0x80;
    const uint8_t *b=seq3; size_t n=sizeof seq3; *type=0x30;
    if(!strcmp(vec,"int")){ b=int1; n=sizeof int1; *type=0x02; }
    else if(!strcmp(vec,"buf300")){ b=buf300; n=sizeof buf300; *type=0x04; }
    else if(!strcmp(vec,"len128")){ b=buf128; n=sizeof buf128; *type=0x04; }
    rg->begin=b; rg->end=b+n;
}
int main(int argc,char**argv){
    if(argc<3) return 2;
    const char *m=argv[1]; range_t rg; uint8_t type; mk(argv[2],&rg,&type);
    size_t o1=0xAAAAAAAAAAAAAAAAULL,o2=0xBBBBBBBBBBBBBBBBULL,o3=0xCCCCCCCCCCCCCCCCULL; size_t r=0;
    range_t rout={0,0};
    void *ftl=(void*)ccder_blob_decode_tl, *frg=(void*)ccder_blob_decode_range, *fsq=(void*)ccder_blob_decode_sequence_tl;
    if(!strcmp(m,"len")){ r=((size_t(*)(range_t*,size_t*))(void*)ccder_blob_decode_len)(&rg,&o1); printf("len %s r=%zu out=%zu\n",argv[2],r,o1); }
    else if(!strcmp(m,"tlT1")){ r=((size_t(*)(uint8_t,range_t*,size_t*))ftl)(type,&rg,&o1); printf("tlT1 %s r=%zu len=%zu\n",argv[2],r,o1); }
    else if(!strcmp(m,"tlT2")){ r=((size_t(*)(uint8_t,range_t*,size_t*,size_t*))ftl)(type,&rg,&o1,&o2); printf("tlT2 %s r=%zu o1=0x%zx o2=%zu\n",argv[2],r,o1,o2); }
    else if(!strcmp(m,"tlT3")){ r=((size_t(*)(range_t*,uint8_t,size_t*,size_t*))ftl)(&rg,type,&o1,&o2); printf("tlT3 %s r=%zu o1=0x%zx o2=%zu\n",argv[2],r,o1,o2); }
    else if(!strcmp(m,"tlT4")){ r=((size_t(*)(uint8_t,range_t*,range_t*))ftl)(type,&rg,&rout); printf("tlT4 %s r=%zu coff=%ld csz=%zu\n",argv[2],r,(long)(rout.begin-rg.begin),(size_t)(rout.end-rout.begin)); }
    else if(!strcmp(m,"tlT5")){ r=((size_t(*)(range_t*,range_t*))ftl)(&rg,&rout); printf("tlT5 %s r=%zu coff=%ld csz=%zu\n",argv[2],r,(long)(rout.begin-rg.begin),(size_t)(rout.end-rout.begin)); }
    else if(!strcmp(m,"sqRR")){ r=((size_t(*)(range_t*,range_t*))fsq)(&rg,&rout); printf("sqRR %s r=%zu coff=%ld csz=%zu\n",argv[2],r,(long)(rout.begin-rg.begin),(size_t)(rout.end-rout.begin)); }
    else if(!strcmp(m,"sqT")){ r=((size_t(*)(uint8_t,range_t*,range_t*))fsq)(type,&rg,&rout); printf("sqT %s r=%zu coff=%ld csz=%zu\n",argv[2],r,(long)(rout.begin-rg.begin),(size_t)(rout.end-rout.begin)); }
    else if(!strcmp(m,"rngT1")){ r=((size_t(*)(uint8_t,range_t*,size_t*,size_t*))frg)(type,&rg,&o1,&o2); printf("rngT1 %s r=%zu o1=%zu o2=%zu\n",argv[2],r,o1,o2); }
    else if(!strcmp(m,"rngT2")){ r=((size_t(*)(uint8_t,range_t*,range_t*))frg)(type,&rg,&rout); printf("rngT2 %s r=%zu coff=%ld csz=%zu\n",argv[2],r,(long)(rout.begin-rg.begin),(size_t)(rout.end-rout.begin)); }
    else if(!strcmp(m,"rngT3")){ r=((size_t(*)(range_t*,size_t*,size_t*))frg)(&rg,&o1,&o2); printf("rngT3 %s r=%zu o1=%zu o2=%zu\n",argv[2],r,o1,o2); }
    else if(!strcmp(m,"rngT4")){ r=((size_t(*)(range_t*,range_t*,size_t*))frg)(&rg,&rout,&o1); printf("rngT4 %s r=%zu coff=%ld csz=%zu o1=%zu\n",argv[2],r,(long)(rout.begin-rg.begin),(size_t)(rout.end-rout.begin),o1); }
    else { printf("unknown\n"); return 2; }
    fflush(stdout);
    return 0;
}
