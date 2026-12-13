#include <CoreFoundation/CoreFoundation.h>
#include <xpc/xpc.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>
static void tryimg(const char *path){
    void *h = dlopen(path, RTLD_NOW|RTLD_GLOBAL);
    printf("dlopen %s -> %p err=%s\n",path,h,h?"":dlerror()); fflush(stdout);
    if(h){
        void *s = dlsym(h,"__CFXPCCreateCFObjectFromXPCObject");
        printf("  sym=%p\n",s); fflush(stdout);
        if(s){
            typedef CFTypeRef (*F)(xpc_object_t);
            xpc_object_t o=xpc_string_create("hello");
            CFTypeRef cf=((F)s)(o);
            printf("  cf=%p\n",(void*)cf);
            if(cf){ CFStringRef d=CFCopyDescription(cf); char b[256]={0}; if(d&&CFStringGetCString(d,b,sizeof b,kCFStringEncodingUTF8)) printf("  desc=%s\n",b); }
            fflush(stdout);
        }
    }
}
int main(void){
    tryimg("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation");
    tryimg("/usr/lib/libSystem.B.dylib");
    tryimg("/System/Library/Frameworks/Foundation.framework/Foundation");
    return 0;
}
