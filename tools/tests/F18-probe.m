// SPDX-License-Identifier: MPL-2.0
// F18: runtime probe for umbrella re-export topology.  Opens one umbrella
// with RTLD_FIRST (lookup restricted to the image and its re-exports, not its
// ordinary dependencies) and resolves symbols that only re-exported
// libraries provide, plus a negative control that must not resolve.
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

struct probe {
    const char *name;
    const char *path;
    const char *s1;
    const char *s2;
    const char *neg;
};

static const struct probe probes[] = {
    {"cocoa", "/System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa",
     "NSStringFromClass", "CFGetTypeID", "CVPixelBufferCreate"},
    {"appkit", "/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit",
     "CFStringCreateWithCString", "CGColorSpaceCreateDeviceRGB",
     "CVPixelBufferCreate"},
    {"applicationservices",
     "/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices",
     "CFStringCreateWithCString", "CGColorSpaceCreateDeviceRGB",
     "CVPixelBufferCreate"},
    {"coreservices", "/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices",
     "CFStringCreateWithCString", "CFGetTypeID", "CVPixelBufferCreate"},
    {"quartzcore", "/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore",
     "objc_getClass", "class_getName", "MTLCreateSystemDefaultDevice"},
};

static void onalarm(int sig) { (void)sig; write(2, "TIMEOUT\n", 8); _exit(9); }

int main(int argc, char **argv) {
    const struct probe *p = NULL;
    int i;
    void *h;
    signal(SIGALRM, onalarm);
    alarm(30);
    if (argc != 2) {
        fprintf(stderr, "usage: %s <umbrella>\n", argv[0]);
        return 2;
    }
    for (i = 0; i < (int)(sizeof(probes) / sizeof(probes[0])); i++) {
        if (strcmp(probes[i].name, argv[1]) == 0)
            p = &probes[i];
    }
    if (p == NULL) {
        fprintf(stderr, "unknown umbrella %s\n", argv[1]);
        return 2;
    }
    h = dlopen(p->path, RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    printf("%s dlopen=%d\n", p->name, h != NULL);
    if (h == NULL) {
        printf("%s err=%s\n", p->name, dlerror());
        return 1;
    }
    printf("%s s1=%s:%d s2=%s:%d neg=%s:%d\n", p->name, p->s1,
           dlsym(h, p->s1) != NULL, p->s2, dlsym(h, p->s2) != NULL, p->neg,
           dlsym(h, p->neg) != NULL);
    return 0;
}
