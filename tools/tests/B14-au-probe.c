#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
extern ssize_t au_sflagstostr(uint64_t flags, size_t maxsize, char *buf);
int main(int argc,char**argv){
    uint64_t f = argc>1 ? strtoull(argv[1],NULL,0) : 0;
    size_t sz = argc>2 ? (size_t)atol(argv[2]) : 256;
    char buf[512];
    memset(buf,'X',sizeof buf);
    ssize_t n = au_sflagstostr(f,sz,buf);
    printf("flags=0x%llx sz=%zu n=%zd buf=[%s]\n",(unsigned long long)f,sz,n,sz?buf:"(null-buf-arg)");
    return 0;
}
