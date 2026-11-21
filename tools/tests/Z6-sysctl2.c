/*
 * Z6-sysctl2.c -- hw.optional.* / vm.* sysctl name/type/size parity probe.
 *
 * Continues Y6's sysctl parity work (Y6 next step 3).  Compiled unchanged for
 * the macOS host and the ravynOS guest.  Values are machine-dependent, so only
 * existence, type and size class are compared.  Apple: xnu
 * bsd/kern/kern_newsysctl.c; SDK: <sys/sysctl.h>.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <stdint.h>

static const char *names[] = {
    "hw.optional.floatingpoint", "hw.optional.mmx", "hw.optional.sse",
    "hw.optional.sse2", "hw.optional.sse3", "hw.optional.ssse3",
    "hw.optional.sse4_1", "hw.optional.sse4_2", "hw.optional.avx1_0",
    "hw.optional.avx2_0", "hw.optional.x86_64", "hw.optional.aes",
    "hw.optional.64bitops", "hw.optional.fma",
    "vm.page_free_count", "vm.page_gen_count", "vm.page_purge_count",
    "vm.page_in_count", "vm.page_out_count", "vm.swapusage",
    "vm.page_size", "vm.memory_pressure",
    NULL
};

static const char *typename_of(unsigned int kind)
{
    switch (kind & CTLTYPE) {
    case 1: return "node";
    case 2: return "int";
    case 3: return "string";
    case 4: return "quad";
    case 5: return "struct";
    default: return "other";
    }
}

static const char *sizeclass_of(size_t size)
{
    if (size == 0) return "z";
    if (size <= 4) return "4";
    if (size <= 8) return "8";
    if (size <= 16) return "16";
    if (size <= 64) return "64";
    return "str";
}

int main(void)
{
    int i;
    printf("Z6-SYSCTL2-BEGIN\n");
    for (i = 0; names[i] != NULL; i++) {
        const char *name = names[i];
        size_t size = 0;
        int exist = 0;
        unsigned int kind = 0;
        char fmt[64] = "-";
        int mib[CTL_MAXNAME];
        size_t miblen = CTL_MAXNAME;

        errno = 0;
        if (sysctlbyname(name, NULL, &size, NULL, 0) == 0 || errno == ENOMEM)
            exist = 1;

        if (exist && sysctlnametomib(name, mib, &miblen) == 0) {
            int qoid[CTL_MAXNAME + 2];
            u_char buf[1024];
            size_t j = sizeof(buf);
            qoid[0] = 0;
            qoid[1] = 4;
            memcpy(qoid + 2, mib, miblen * sizeof(int));
            if (sysctl(qoid, (unsigned int)miblen + 2, buf, &j, 0, 0) == 0 &&
                j >= sizeof(unsigned int)) {
                memcpy(&kind, buf, sizeof(kind));
                size_t flen = j - sizeof(unsigned int);
                if (flen >= sizeof(fmt)) flen = sizeof(fmt) - 1;
                memcpy(fmt, buf + sizeof(unsigned int), flen);
                fmt[flen] = '\0';
                if (fmt[0] == '\0') strcpy(fmt, "-");
            }
        }
        printf("name=%s exist=%d type=%s typeid=%u fmt=%s size=%zu sizeclass=%s\n",
            name, exist, exist ? typename_of(kind) : "-",
            exist ? (kind & CTLTYPE) : 0u, exist ? fmt : "-",
            size, exist ? sizeclass_of(size) : "-");
    }
    printf("Z6-SYSCTL2-END\n");
    return 0;
}
