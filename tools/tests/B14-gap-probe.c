#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
extern size_t ccder_blob_decode_len(uint8_t type, size_t blen, const uint8_t *blob, size_t *out_len);
extern size_t ccder_blob_decode_tag(uint8_t type, size_t blen, const uint8_t *blob, uint8_t *out_tag);
extern size_t ccder_blob_decode_tl(uint8_t type, size_t blen, const uint8_t *blob, uint8_t *out_tag, size_t *out_len);
extern size_t ccder_blob_decode_sequence_tl(uint8_t type, size_t blen, const uint8_t *blob, size_t *out_len);
extern ssize_t au_sflagstostr(uint64_t flags, size_t maxsize, char *buf);
extern int responsibility_get_responsible_for_pid(pid_t pid);
static const uint8_t seq3[]={0x30,0x03,0x02,0x01,0x05};
static const uint8_t int1[]={0x02,0x01,0x05};
static const uint8_t trunc1[]={0x30};
static const uint8_t long128[3+128] = {0x04,0x81,0x80};
static const uint8_t badlen[]={0x30,0x05,0x02,0x01,0x05};
int main(int argc,char**argv){
    if(argc<2) return 2;
    const char *m=argv[1];
    size_t ol=999; uint8_t ot=0xEE; size_t r;
    if(!strcmp(m,"len_seq")){ r=ccder_blob_decode_len(0x30,sizeof seq3,seq3,&ol); printf("len_seq r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"len_seq_t4")){ r=ccder_blob_decode_len(0x04,sizeof seq3,seq3,&ol); printf("len_seq_t4 r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"len_int")){ r=ccder_blob_decode_len(0x02,sizeof int1,int1,&ol); printf("len_int r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"len_trunc")){ r=ccder_blob_decode_len(0x30,sizeof trunc1,trunc1,&ol); printf("len_trunc r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"len_bad")){ r=ccder_blob_decode_len(0x30,sizeof badlen,badlen,&ol); printf("len_bad r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"len_long")){ r=ccder_blob_decode_len(0x04,sizeof long128,long128,&ol); printf("len_long r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"tag_seq")){ r=ccder_blob_decode_tag(0x30,sizeof seq3,seq3,&ot); printf("tag_seq r=%zu out=0x%02x\n",r,ot); }
    else if(!strcmp(m,"tag_seq_t4")){ r=ccder_blob_decode_tag(0x04,sizeof seq3,seq3,&ot); printf("tag_seq_t4 r=%zu out=0x%02x\n",r,ot); }
    else if(!strcmp(m,"tag_int")){ r=ccder_blob_decode_tag(0x02,sizeof int1,int1,&ot); printf("tag_int r=%zu out=0x%02x\n",r,ot); }
    else if(!strcmp(m,"tl_seq")){ r=ccder_blob_decode_tl(0x30,sizeof seq3,seq3,&ot,&ol); printf("tl_seq r=%zu tag=0x%02x len=%zu\n",r,ot,ol); }
    else if(!strcmp(m,"tl_int")){ r=ccder_blob_decode_tl(0x02,sizeof int1,int1,&ot,&ol); printf("tl_int r=%zu tag=0x%02x len=%zu\n",r,ot,ol); }
    else if(!strcmp(m,"tl_long")){ r=ccder_blob_decode_tl(0x04,sizeof long128,long128,&ot,&ol); printf("tl_long r=%zu tag=0x%02x len=%zu\n",r,ot,ol); }
    else if(!strcmp(m,"seql_seq")){ r=ccder_blob_decode_sequence_tl(0x30,sizeof seq3,seq3,&ol); printf("seql_seq r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"seql_int")){ r=ccder_blob_decode_sequence_tl(0x02,sizeof int1,int1,&ol); printf("seql_int r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"seql_t0")){ r=ccder_blob_decode_sequence_tl(0,sizeof seq3,seq3,&ol); printf("seql_t0 r=%zu out=%zu\n",r,ol); }
    else if(!strcmp(m,"au0")){ char b[256]={0}; ssize_t n=au_sflagstostr(0,sizeof b,b); printf("au0 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au1")){ char b[256]={0}; ssize_t n=au_sflagstostr(1,sizeof b,b); printf("au1 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au2")){ char b[256]={0}; ssize_t n=au_sflagstostr(2,sizeof b,b); printf("au2 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au3")){ char b[256]={0}; ssize_t n=au_sflagstostr(3,sizeof b,b); printf("au3 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au4")){ char b[256]={0}; ssize_t n=au_sflagstostr(4,sizeof b,b); printf("au4 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au8")){ char b[256]={0}; ssize_t n=au_sflagstostr(8,sizeof b,b); printf("au8 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au16")){ char b[256]={0}; ssize_t n=au_sflagstostr(16,sizeof b,b); printf("au16 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au32")){ char b[256]={0}; ssize_t n=au_sflagstostr(32,sizeof b,b); printf("au32 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au64")){ char b[256]={0}; ssize_t n=au_sflagstostr(64,sizeof b,b); printf("au64 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au128")){ char b[256]={0}; ssize_t n=au_sflagstostr(128,sizeof b,b); printf("au128 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au256")){ char b[256]={0}; ssize_t n=au_sflagstostr(256,sizeof b,b); printf("au256 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au512")){ char b[256]={0}; ssize_t n=au_sflagstostr(512,sizeof b,b); printf("au512 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au1024")){ char b[256]={0}; ssize_t n=au_sflagstostr(1024,sizeof b,b); printf("au1024 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"au2048")){ char b[256]={0}; ssize_t n=au_sflagstostr(2048,sizeof b,b); printf("au2048 n=%zd [%s]\n",n,b); }
    else if(!strcmp(m,"resp_self")){ printf("resp_self pid=%d resp=%d\n",(int)getpid(),responsibility_get_responsible_for_pid(getpid())); }
    else if(!strcmp(m,"resp_1")){ printf("resp_1 resp=%d\n",responsibility_get_responsible_for_pid(1)); }
    else if(!strcmp(m,"resp_bad")){ printf("resp_bad resp=%d\n",responsibility_get_responsible_for_pid(999999)); }
    else { printf("unknown mode\n"); return 2; }
    fflush(stdout);
    return 0;
}
