/* SPDX-License-Identifier: MPL-2.0 */
/*
 * B20: ApplicationServices and Cocoa umbrella differential probe.
 *
 * Links only -framework ApplicationServices and -framework Cocoa, resolves
 * each umbrella's version symbols through that link, then lists every loaded
 * umbrella image (the umbrella and the frameworks it re-exports, nested ones
 * included) with its LC_ID_DYLIB version.  Framework helper dylibs that are
 * not framework main binaries are ignored: they are implementation details,
 * not re-export topology.  Host and guest output are diffed line by line by
 * B20-as-cocoa-reexport.sh.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>

#define AS_UMBRELLA "/System/Library/Frameworks/ApplicationServices.framework/ApplicationServices"
#define CK_UMBRELLA "/System/Library/Frameworks/Cocoa.framework/Cocoa"

/* A framework main binary: <Name>.framework/Versions/<v>/[Frameworks/...]<Name> */
static int framework_main(const char *path)
{
    const char *last = NULL;
    const char *p = path;
    while ((p = strstr(p, ".framework/")) != NULL) {
        last = p;
        p += 10;
    }
    if (last == NULL)
        return 0;
    const char *name_end = last;
    const char *name_start = name_end;
    while (name_start > path && name_start[-1] != '/')
        name_start--;
    const char *base = strrchr(path, '/');
    if (base == NULL || base[1] == '\0')
        return 0;
    size_t n = (size_t)(name_end - name_start);
    return strlen(base + 1) == n && strncmp(base + 1, name_start, n) == 0;
}

static int wanted(const char *name)
{
    return framework_main(name) &&
           (strstr(name, "/ApplicationServices.framework/") != NULL ||
            strstr(name, "/Cocoa.framework/") != NULL);
}

static void print_id(const struct mach_header_64 *mh)
{
    const struct load_command *lc = (const void *)(mh + 1);
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        if (lc->cmd == LC_ID_DYLIB) {
            const struct dylib_command *d = (const void *)lc;
            uint32_t c = d->dylib.current_version;
            uint32_t v = d->dylib.compatibility_version;
            printf("lib %s cur=%u.%u.%u compat=%u.%u.%u\n",
                   (const char *)lc + d->dylib.name.offset,
                   c >> 16, (c >> 8) & 0xff, c & 0xff,
                   v >> 16, (v >> 8) & 0xff, v & 0xff);
            return;
        }
        lc = (const void *)((const char *)lc + lc->cmdsize);
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    void *as = dlopen(AS_UMBRELLA, RTLD_LAZY);
    printf("as.dlopen=%s\n", as ? "ok" : dlerror());
    double *asnum = as ? dlsym(as, "ApplicationServicesVersionNumber") : NULL;
    printf("as.num=%g\n", asnum ? *asnum : -1.0);

    void *ck = dlopen(CK_UMBRELLA, RTLD_LAZY);
    printf("ck.dlopen=%s\n", ck ? "ok" : dlerror());
    double *cknum = ck ? dlsym(ck, "CocoaVersionNumber") : NULL;
    printf("ck.num=%g\n", cknum ? *cknum : -1.0);

    uint32_t n = _dyld_image_count();
    for (uint32_t i = 0; i < n; i++) {
        const char *name = _dyld_get_image_name(i);
        if (name && wanted(name))
            print_id((const struct mach_header_64 *)_dyld_get_image_header(i));
    }
    return 0;
}
