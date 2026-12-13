// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>

static void str(const char* name) {
    char v[256]; size_t l = sizeof v;
    if (sysctlbyname(name, v, &l, 0, 0) == 0) printf("%s=%s ", name, v);
    else printf("%s=? ", name);
}

static void num(const char* name) {
    int v = 0; size_t l = sizeof v;
    if (sysctlbyname(name, &v, &l, 0, 0) == 0) printf("%s=%d ", name, v);
    else printf("%s=? ", name);
}

int main(void) {
    struct utsname u;
    if (uname(&u) == 0) printf("SYSCTL uname=%s/%s ", u.sysname, u.release);
    str("kern.ostype");
    str("kern.osversion");
    str("kern.osproductversion");
    num("hw.optional.arm64");
    num("hw.pagesize");
    printf("\n");
    return 0;
}
