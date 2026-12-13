#import <Foundation/Foundation.h>
#import <dlfcn.h>

typedef struct { double top, left, bottom, right; } EdgeInsets;

static void show(const char *name) {
    void *p = dlsym(RTLD_DEFAULT, name);
    if (!p) {
        printf("%s nil\n", name);
        return;
    }
    Dl_info info;
    const char *img = "?";
    if (dladdr(p, &info) && info.dli_fname) {
        const char *slash = strrchr(info.dli_fname, '/');
        img = slash ? slash + 1 : info.dli_fname;
    }
    NSString *s = *(NSString **)p;
    printf("%s %s %s\n", name, img, s ? [s UTF8String] : "(nil)");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        const char *names[] = {
            "NSDebugDescriptionErrorKey", "NSURLErrorKey",
            "NSFileExtensionHidden", "NSKeyedArchiveRootObjectKey",
            "NSUserActivityTypeBrowsingWeb",
        };
        for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) show(names[i]);

        void *p = dlsym(RTLD_DEFAULT, "NSEdgeInsetsZero");
        if (p) {
            EdgeInsets e = *(EdgeInsets *)p;
            printf("NSEdgeInsetsZero %g %g %g %g\n", e.top, e.left, e.bottom, e.right);
        } else {
            printf("NSEdgeInsetsZero nil\n");
        }

        NSString *(*hfs)(unsigned) = (NSString *(*)(unsigned))dlsym(RTLD_DEFAULT, "NSFileTypeForHFSTypeCode");
        if (hfs) {
            unsigned codes[] = {0, 'TEXT', 'abcd', 0x3f3f3f3f, 'APPL', 'TXT '};
            for (unsigned i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
                NSString *s = hfs(codes[i]);
                printf("hfs %08x [%s]\n", codes[i], s ? [s UTF8String] : "(nil)");
            }
        } else {
            printf("hfs nil\n");
        }
    }
    return 0;
}
