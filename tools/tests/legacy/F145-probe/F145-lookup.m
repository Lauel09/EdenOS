#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <dlfcn.h>
int main(void) {
    @autoreleasepool {
        id s = @"abc";
        Class c = object_getClass(s);
        printf("class=%s\n", class_getName(c));
        Method m = class_getInstanceMethod(c, @selector(length));
        printf("method=%p imp=%p\n", m, m ? (void*)method_getImplementation(m) : 0);
        void **h = (void **)dlsym(RTLD_DEFAULT, "__objc_forward_handler");
        printf("handler_sym=%p val=%p\n", h, h ? *h : 0);
        printf("length=%lu\n", (unsigned long)[s length]);
    }
    return 0;
}
