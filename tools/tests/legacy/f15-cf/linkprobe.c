#include <objc/runtime.h>
#include <dlfcn.h>
#include <stdio.h>

static void show(void *h, const char *tag, const char *sym) {
    void *p = h ? dlsym(h, sym) : NULL;
    printf("%s %s=%s\n", tag, sym, p ? class_getName((Class)p) : "<missing>");
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    void *h = dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation", RTLD_LAZY);
    show(h, "CLASS", "_OBJC_CLASS_$_NSCache");
    show(h, "CLASS", "_OBJC_CLASS_$_NSOrderedSet");
    show(h, "CLASS", "_OBJC_CLASS_$_NSMutableOrderedSet");
    show(h, "META", "_OBJC_METACLASS_$_NSCache");
    show(h, "META", "_OBJC_METACLASS_$_NSOrderedSet");
    show(h, "META", "_OBJC_METACLASS_$_NSMutableOrderedSet");
    return 0;
}
