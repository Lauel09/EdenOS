#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
typedef size_t (*fn_t)(void);
static const uint8_t seq3[]={0x30,0x03,0x02,0x01,0x05};
static const uint8_t int1[]={0x02,0x01,0x05};
static uint8_t long128[3+128];
int main(int argc,char**argv){
    if(argc<3) return 2;
    long128[0]=0x04; long128[1]=0x81; long128[2]=0x80;
    const char *vec=argv[2];
    const uint8_t *blob=seq3; size_t blen=sizeof seq3; uint8_t type=0x30;
    if(!strcmp(vec,"int")){ blob=int1; blen=sizeof int1; type=0x02; }
    else if(!strcmp(vec,"long")){ blob=long128; blen=sizeof long128; type=0x04; }
    else if(!strcmp(vec,"seq_t4")){ type=0x04; }
    void *sym=NULL;
    /* resolve via dlsym-less direct externs per variant below */
    const char *m=argv[1];
    size_t out=999; size_t r=0;
    extern size_t ccder_blob_decode_len();
    fn_t f=(fn_t)ccder_blob_decode_len;
    (void)sym;
    if(!strcmp(m,"A")){ typedef size_t (*F)(uint8_t,size_t,const uint8_t*,size_t*); r=((F)f)(type,blen,blob,&out); }
    else if(!strcmp(m,"B")){ typedef size_t (*F)(uint8_t,const uint8_t*,size_t,size_t*); r=((F)f)(type,blob,blen,&out); }
    else if(!strcmp(m,"C")){ typedef size_t (*F)(uint8_t,size_t*,const uint8_t*,size_t); r=((F)f)(type,&out,blob,blen); }
    else if(!strcmp(m,"D")){ typedef size_t (*F)(uint8_t,const uint8_t*,const uint8_t*,size_t*); r=((F)f)(type,blob,blob+blen,&out); }
    else if(!strcmp(m,"E")){ typedef size_t (*F)(const uint8_t*,size_t,uint8_t,size_t*); r=((F)f)(blob,blen,type,&out); }
    else if(!strcmp(m,"G")){ typedef size_t (*F)(uint8_t,size_t,const uint8_t*); r=((F)f)(type,blen,blob); out=777; }
    else if(!strcmp(m,"H")){ typedef size_t (*F)(uint8_t,const uint8_t*,size_t); r=((F)f)(type,blob,blen); out=777; }
    else if(!strcmp(m,"I")){ typedef size_t (*F)(uint8_t,size_t*,const uint8_t*); r=((F)f)(type,&out,blob); }
    else if(!strcmp(m,"J")){ typedef size_t (*F)(const uint8_t*,size_t,size_t*,uint8_t); r=((F)f)(blob,blen,&out,type); }
    else if(!strcmp(m,"K")){ typedef size_t (*F)(size_t,const uint8_t*,uint8_t,size_t*); r=((F)f)(blen,blob,type,&out); }
    else if(!strcmp(m,"L")){ typedef size_t (*F)(uint8_t,const uint8_t*,size_t*,size_t); r=((F)f)(type,blob,&out,blen); }
    else { printf("unknown\n"); return 2; }
    printf("%s %s r=%zu out=%zu\n",m,vec,r,out);
    fflush(stdout);
    return 0;
}
