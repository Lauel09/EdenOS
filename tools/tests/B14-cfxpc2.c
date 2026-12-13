#include <CoreFoundation/CoreFoundation.h>
#include <xpc/xpc.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>
int main(int argc,char**argv){
    int mode = argc>1 ? atoi(argv[1]) : 0;
    void *sym = dlsym(RTLD_DEFAULT,"__CFXPCCreateCFObjectFromXPCObject");
    printf("mode=%d sym=%p\n",mode,sym); fflush(stdout);
    xpc_object_t o = xpc_string_create("hello");
    CFTypeRef cf=NULL;
    if(mode==0){ typedef CFTypeRef (*F)(xpc_object_t); cf=((F)sym)(o); }
    else if(mode==1){ typedef CFTypeRef (*F)(xpc_object_t,void*); cf=((F)sym)(o,NULL); }
    else if(mode==2){ typedef int (*F)(xpc_object_t,CFTypeRef*); int r=((F)sym)(o,&cf); printf("r=%d\n",r); }
    else if(mode==3){ typedef CFTypeRef (*F)(xpc_object_t,CFTypeRef*); CFTypeRef out=NULL; cf=((F)sym)(o,&out); printf("out=%p\n",(void*)out); }
    printf("cf=%p\n",(void*)cf); fflush(stdout);
    if(cf){
        CFStringRef d=CFCopyDescription(cf); char b[256]={0};
        if(d && CFStringGetCString(d,b,sizeof b,kCFStringEncodingUTF8)) printf("desc=%s\n",b);
        if(d) CFRelease(d);
        CFRelease(cf);
    }
    return 0;
}
