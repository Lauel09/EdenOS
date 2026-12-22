/* SPDX-License-Identifier: MPL-2.0 */
/* F49 differential probe: private _kCF keys that F40 did not pin. The host
 * stores C strings (const char *) in these data symbols. */
#include <dlfcn.h>
#include <stdio.h>

#define CF_PATH "/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"

static void probe(void *cf, const char *name) {
    const char **slot = dlsym(cf, name);
    if (!slot) {
        printf("%s = ABSENT\n", name);
        return;
    }
    printf("%s = [%s]\n", name, *slot ? *slot : "(null)");
}

int main(void) {
    void *cf = dlopen(CF_PATH, RTLD_LAZY | RTLD_NOLOAD);
    if (!cf) cf = dlopen(CF_PATH, RTLD_LAZY);
    if (!cf) { printf("DLOPEN-FAIL %s\n", dlerror()); return 2; }
    probe(cf, "kCFPreferencesSandboxExtensionRead");
    probe(cf, "kCFPreferencesSandboxExtensionWrite");
    return 0;
}
