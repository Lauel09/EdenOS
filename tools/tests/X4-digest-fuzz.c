#include <CommonCrypto/CommonDigest.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int (*ifn)(void*); typedef int (*ufn)(void*,const void*,CC_LONG); typedef int (*ffn)(unsigned char*,void*);
struct alg { const char *n; size_t ctx, out; ifn ai; ufn au; ffn af; };
int main(int argc,char**argv){
  void *h=dlopen(argv[1],RTLD_LOCAL|RTLD_NOW); if(!h){puts(dlerror());return 2;}
  struct alg A[]={
   {"MD5",sizeof(CC_MD5_CTX),16,(ifn)CC_MD5_Init,(ufn)CC_MD5_Update,(ffn)CC_MD5_Final},
   {"SHA1",sizeof(CC_SHA1_CTX),20,(ifn)CC_SHA1_Init,(ufn)CC_SHA1_Update,(ffn)CC_SHA1_Final},
   {"SHA224",sizeof(CC_SHA256_CTX),28,(ifn)CC_SHA224_Init,(ufn)CC_SHA224_Update,(ffn)CC_SHA224_Final},
   {"SHA256",sizeof(CC_SHA256_CTX),32,(ifn)CC_SHA256_Init,(ufn)CC_SHA256_Update,(ffn)CC_SHA256_Final},
   {"SHA384",sizeof(CC_SHA512_CTX),48,(ifn)CC_SHA384_Init,(ufn)CC_SHA384_Update,(ffn)CC_SHA384_Final},
   {"SHA512",sizeof(CC_SHA512_CTX),64,(ifn)CC_SHA512_Init,(ufn)CC_SHA512_Update,(ffn)CC_SHA512_Final}};
  const char *nm[][3]={{"CC_MD5_Init","CC_MD5_Update","CC_MD5_Final"},{"CC_SHA1_Init","CC_SHA1_Update","CC_SHA1_Final"},
   {"CC_SHA224_Init","CC_SHA224_Update","CC_SHA224_Final"},{"CC_SHA256_Init","CC_SHA256_Update","CC_SHA256_Final"},
   {"CC_SHA384_Init","CC_SHA384_Update","CC_SHA384_Final"},{"CC_SHA512_Init","CC_SHA512_Update","CC_SHA512_Final"}};
  srand(7); static unsigned char buf[5000]; for(int i=0;i<5000;i++)buf[i]=rand();
  int bad=0;
  for(int a=0;a<6;a++){ ifn ri=dlsym(h,nm[a][0]); ufn ru=dlsym(h,nm[a][1]); ffn rf=dlsym(h,nm[a][2]);
    int fails=0, single=0;
    for(int t=0;t<3000;t++){ size_t len=rand()%600; int chunked=t%2;
      unsigned char c1[512],c2[512],o1[64],o2[64];
      A[a].ai(c1); ri(c2); size_t off=0;
      while(off<len){ size_t n=chunked? 1+rand()%130 : len; if(off+n>len)n=len-off; A[a].au(c1,buf+off,n); ru(c2,buf+off,n); off+=n; }
      A[a].af(o1,c1); rf(o2,c2);
      if(memcmp(o1,o2,A[a].out)){ fails++; if(!chunked)single++; } }
    printf("%-6s fails %d/3000 (single-call %d)\n",A[a].n,fails,single); bad+=fails; }
  return bad?1:0; }
