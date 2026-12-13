#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
typedef struct { const uint8_t *begin; const uint8_t *end; } range_t;
static const uint8_t seq3[]={0x30,0x03,0x02,0x01,0x05};
static const uint8_t int1[]={0x02,0x01,0x05};
static const uint8_t multit[]={0x1F,0x81,0x00,0x01,0x05};
static uint8_t buf128[2+128];
extern size_t ccder_blob_decode_len();
extern size_t ccder_blob_decode_tag();
extern size_t ccder_blob_decode_tl();
extern size_t ccder_blob_decode_sequence_tl();
extern size_t ccder_blob_decode_range();
int main(int argc,char**argv){
    if(argc<3) return 2;
    buf128[0]=0x81; buf128[1]=0x80;
    const char *vec=argv[2];
    const uint8_t *b=seq3; size_t n=sizeof seq3; size_t packed=0x2000000000000010ULL; uint8_t rawtag=0x30;
    if(!strcmp(vec,"int")){ b=int1; n=sizeof int1; packed=0x02; rawtag=0x02; }
    else if(!strcmp(vec,"len128")){ b=buf128; n=sizeof buf128; packed=0x04; rawtag=0x04; }
    else if(!strcmp(vec,"multitag")){ b=multit; n=sizeof multit; packed=0; rawtag=0x1F; }
    range_t rg={b,b+n}; const uint8_t *B0=b;
    const char *m=argv[1];
    size_t o1=0xAAAAAAAAAAAAAAAAULL,o2=0xBBBBBBBBBBBBBBBBULL; size_t r=0;
    range_t rout={0,0};
    void *ftl=(void*)ccder_blob_decode_tl,*frg=(void*)ccder_blob_decode_range,*fsq=(void*)ccder_blob_decode_sequence_tl,*flen=(void*)ccder_blob_decode_len,*ftag=(void*)ccder_blob_decode_tag;
    if(!strcmp(m,"sq")){ r=((size_t(*)(range_t*,range_t*))fsq)(&rg,&rout); printf("sq %s r=%zu rg=[%ld,%ld) rout=[%ld,%ld)\n",vec,r,(long)(rg.begin-B0),(long)(rg.end-B0),(long)(rout.begin-B0),(long)(rout.end-B0)); }
    else if(!strcmp(m,"tlpacked")){ r=((size_t(*)(range_t*,size_t,size_t*))ftl)(&rg,packed,&o1); printf("tlpacked %s r=%zu len=%zu rg=[%ld,%ld)\n",vec,r,o1,(long)(rg.begin-B0),(long)(rg.end-B0)); }
    else if(!strcmp(m,"tlraw")){ r=((size_t(*)(range_t*,uint8_t,size_t*))ftl)(&rg,rawtag,&o1); printf("tlraw %s r=%zu len=%zu rg=[%ld,%ld)\n",vec,r,o1,(long)(rg.begin-B0),(long)(rg.end-B0)); }
    else if(!strcmp(m,"tagx")){ r=((size_t(*)(range_t*,size_t*))ftag)(&rg,&o1); printf("tagx %s r=%zu tag=0x%zx rg=[%ld,%ld)\n",vec,r,o1,(long)(rg.begin-B0),(long)(rg.end-B0)); }
    else if(!strcmp(m,"lenx")){ r=((size_t(*)(range_t*,size_t*))flen)(&rg,&o1); printf("lenx %s r=%zu len=%zu rg=[%ld,%ld)\n",vec,r,o1,(long)(rg.begin-B0),(long)(rg.end-B0)); }
    else if(!strcmp(m,"rngRA")){ r=((size_t(*)(range_t*,size_t,range_t*))frg)(&rg,packed,&rout); printf("rngRA %s r=%zu rg=[%ld,%ld) rout=[%ld,%ld)\n",vec,r,(long)(rg.begin-B0),(long)(rg.end-B0),(long)(rout.begin-B0),(long)(rout.end-B0)); }
    else if(!strcmp(m,"rngRB")){ r=((size_t(*)(size_t,range_t*,range_t*))frg)(packed,&rg,&rout); printf("rngRB %s r=%zu rg=[%ld,%ld) rout=[%ld,%ld)\n",vec,r,(long)(rg.begin-B0),(long)(rg.end-B0),(long)(rout.begin-B0),(long)(rout.end-B0)); }
    else if(!strcmp(m,"rngRC")){ r=((size_t(*)(range_t*,size_t,size_t*,size_t*))frg)(&rg,packed,&o1,&o2); printf("rngRC %s r=%zu o1=%zu o2=%zu rg=[%ld,%ld)\n",vec,r,o1,o2,(long)(rg.begin-B0),(long)(rg.end-B0)); }
    else if(!strcmp(m,"rngRD")){ r=((size_t(*)(range_t*,range_t*))frg)(&rg,&rout); printf("rngRD %s r=%zu rg=[%ld,%ld) rout=[%ld,%ld)\n",vec,r,(long)(rg.begin-B0),(long)(rg.end-B0),(long)(rout.begin-B0),(long)(rout.end-B0)); }
    else { printf("unknown\n"); return 2; }
    fflush(stdout);
    return 0;
}
