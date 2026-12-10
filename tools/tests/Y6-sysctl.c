/*
 * Y6-sysctl.c -- kernel sysctl name/type/size parity probe.
 *
 * Compiled unchanged for the macOS host and the ravynOS guest.  For a fixed
 * set of sysctl names that real applications use, print existence, type and
 * size class.  Type is obtained the same way the Apple `sysctl` tool does it
 * (sysctl.4.oidfmt / {0,4}+mib -> u_int kind followed by a fmt string).
 *
 * Apple: xnu bsd/kern/kern_newsysctl.c (sysctl_sysctl_oidfmt),
 *        bsd/usr.sbin/sysctl/sysctl.c (oidfmt()); SDK: <sys/sysctl.h>.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <stdint.h>

static const char *names[] = {
    "kern.ostype", "kern.osrelease", "kern.osversion", "kern.version",
    "kern.hostname", "kern.boottime", "kern.maxproc", "kern.argmax",
    "hw.ncpu", "hw.activecpu", "hw.memsize", "hw.pagesize",
    "hw.machine", "hw.model", "machdep.cpu.brand_string",
    "machdep.cpu.features", "kern.osproductversion", "sysctl.proc_translated",
    "sysctl.proc_native", "sysctl.proc_cputype",
    NULL
};

static const char *
typename_of(unsigned int kind)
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

/* Size class: a stable bucket, not the raw value (values differ by machine). */
static const char *
sizeclass_of(size_t size)
{
    if (size == 0) return "z";
    if (size <= 4) return "4";
    if (size <= 8) return "8";
    if (size <= 16) return "16";
    if (size <= 64) return "64";
    return "str";
}

int
main(void)
{
    int i;

    printf("Y6-SYSCTL-BEGIN\n");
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
            qoid[1] = 4; /* sysctl.oidfmt */
            memcpy(qoid + 2, mib, miblen * sizeof(int));
            if (sysctl(qoid, (unsigned int)miblen + 2, buf, &j, 0, 0) == 0 &&
                j >= sizeof(unsigned int)) {
                memcpy(&kind, buf, sizeof(kind));
                size_t flen = j - sizeof(unsigned int);
                if (flen >= sizeof(fmt))
                    flen = sizeof(fmt) - 1;
                memcpy(fmt, buf + sizeof(unsigned int), flen);
                fmt[flen] = '\0';
                if (fmt[0] == '\0')
                    strcpy(fmt, "-");
            }
        }

        printf("name=%s exist=%d type=%s typeid=%u fmt=%s size=%zu sizeclass=%s\n",
            name, exist, exist ? typename_of(kind) : "-",
            exist ? (kind & CTLTYPE) : 0u, exist ? fmt : "-",
            size, exist ? sizeclass_of(size) : "-");
    }
    printf("Y6-SYSCTL-END\n");
    return 0;
}
