#include <dlfcn.h>
#include <stdio.h>
int main(void) {
    static const char *names[] = {"CoreGraphics", "CoreText", "ImageIO",
        "AppKit", "ApplicationServices", "Cocoa", NULL};
    for (int i = 0; names[i]; i++) {
        char path[256];
        snprintf(path, sizeof path,
            "/System/Library/Frameworks/%s.framework/%s", names[i], names[i]);
        void *h = dlopen(path, RTLD_NOW);
        printf("LOAD %s %s\n", names[i], h ? "OPEN" : "FAIL");
        if (!h) printf("LOADERR %s %s\n", names[i], dlerror());
        if (h && names[i][0] == 'C' && names[i][1] == 'o' && names[i][4] == 'G')
            printf("SYM CoreGraphics CGLBindBuffer %s\n",
                   dlsym(h, "CGLBindBuffer") ? "EXISTS" : "MISSING");
    }
    printf("LOADPROBE-END\n");
    return 0;
}
