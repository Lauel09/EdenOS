#include <stdio.h>
#include <string.h>
#include <dlfcn.h>

int main(void) {
    void *h = dlopen("/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices", RTLD_NOW);
    if (!h) {
        printf("csload.fail=%s\n", dlerror());
        return 1;
    }
    double *n = (double *)dlsym(h, "CoreServicesVersionNumber");
    char *s = (char *)dlsym(h, "CoreServicesVersionString");
    printf("csload.ok=1\n");
    printf("csver.num=%f\n", n ? *n : -1.0);
    printf("csver.str=%s", s ? s : "(null)\n");
    if (s && s[0] && s[strlen(s) - 1] != '\n') printf("\n");
    return 0;
}
