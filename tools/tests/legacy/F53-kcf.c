/* SPDX-License-Identifier: MPL-2.0 */
/* F53 differential probe: every residual _kCF data symbol CF now defines must
 * resolve from CoreFoundation and hold the same CFString value the host has.
 * Usage: F53-kcf <symbol-list>; golden F53-kcf.host.txt from two host runs. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>

#define CF_PATH "/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"

int main(int argc, char **argv) {
    if (argc != 2) { printf("usage: %s <symbol-list>\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { printf("LIST-FAIL %s\n", argv[1]); return 2; }
    void *cf = dlopen(CF_PATH, RTLD_LAZY | RTLD_NOLOAD);
    if (!cf) cf = dlopen(CF_PATH, RTLD_LAZY);
    if (!cf) { printf("DLOPEN-FAIL %s\n", dlerror()); return 2; }
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        const char *name = line[0] == '_' ? line + 1 : line;
        void *sym = dlsym(cf, name);
        if (!sym) { printf("%s ABSENT\n", line); continue; }
        CFTypeRef value = *(CFTypeRef *)sym;
        if (value && CFGetTypeID(value) == CFStringGetTypeID()) {
            char buffer[512];
            if (CFStringGetCString((CFStringRef)value, buffer, sizeof buffer, kCFStringEncodingUTF8)) {
                printf("%s STR \"%s\"\n", line, buffer);
            } else {
                printf("%s STR-UNPRINTABLE\n", line);
            }
        } else {
            printf("%s NOT-STRING\n", line);
        }
    }
    fclose(f);
    return 0;
}
