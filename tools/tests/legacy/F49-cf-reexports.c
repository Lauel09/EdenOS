/* SPDX-License-Identifier: MPL-2.0 */
/* F49 differential probe: every symbol in the CF reexport list must resolve
 * from CoreFoundation, and class/metaclass symbols must be the same object
 * the ObjC runtime returns for that class name. */
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

#define CF_PATH "/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"

int main(int argc, char **argv) {
    if (argc != 2) { printf("usage: %s <list>\n", argv[0]); return 2; }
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
        if (!sym) {
            printf("%s = ABSENT\n", name);
        } else if (strncmp(name, "OBJC_CLASS_$_", 13) == 0) {
            Class c = objc_getClass(name + 13);
            printf("%s = PRESENT same=%d\n", name, c && (void *)c == sym);
        } else if (strncmp(name, "OBJC_METACLASS_$_", 17) == 0) {
            Class c = objc_getClass(name + 17);
            printf("%s = PRESENT same=%d\n", name,
                   c && object_getClass((id)c) == (Class)sym);
        } else {
            printf("%s = PRESENT\n", name);
        }
    }
    fclose(f);
    return 0;
}
