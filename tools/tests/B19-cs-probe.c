/* SPDX-License-Identifier: MPL-2.0 */
/*
 * B19: CoreServices umbrella differential probe.
 *
 * Links only -framework CoreServices and uses CoreFoundation through the
 * umbrella re-export, then lists every loaded CoreServices/CFNetwork image
 * with its LC_ID_DYLIB version.  The host and guest outputs are compared
 * line by line by B19-cs-reexport.sh.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <CoreFoundation/CoreFoundation.h>

#define CS_UMBRELLA "/System/Library/Frameworks/CoreServices.framework/CoreServices"

static int wanted(const char *name)
{
    return strstr(name, "/CoreServices.framework/") != NULL ||
           strstr(name, "/CFNetwork.framework/") != NULL ||
           strstr(name, "/CoreFoundation.framework/") != NULL;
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

static void print_str(const char *tag, const char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r'))
        n--;
    printf("%s=%.*s\n", tag, (int)n, s);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    CFStringRef cf = CFStringCreateWithCString(NULL, "B19-umbrella", kCFStringEncodingUTF8);
    char buf[64] = "";
    int ok = cf && CFStringGetCString(cf, buf, sizeof buf, kCFStringEncodingUTF8);
    printf("cf.len=%ld\n", cf ? (long)CFStringGetLength(cf) : -1L);
    printf("cf.str=%s\n", ok ? buf : "(null)");

    void *h = dlopen(CS_UMBRELLA, RTLD_LAZY);
    printf("dlopen=%s\n", h ? "ok" : dlerror());
    double *num = h ? dlsym(h, "CoreServicesVersionNumber") : NULL;
    char *str = h ? dlsym(h, "CoreServicesVersionString") : NULL;
    printf("cs.num=%g\n", num ? *num : -1.0);
    if (str)
        print_str("cs.str", str);
    else
        printf("cs.str=(null)\n");

    uint32_t n = _dyld_image_count();
    for (uint32_t i = 0; i < n; i++) {
        const char *name = _dyld_get_image_name(i);
        if (name && wanted(name))
            print_id((const struct mach_header_64 *)_dyld_get_image_header(i));
    }
    return 0;
}
