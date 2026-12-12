/*
 * C11-sysctl.c - CANON Phase 1 differential probe: Darwin identity and
 * hardware sysctls (uname, kern.*, hw.*).  <2s, no network, no argv/env
 * dependence.  Exact-identity values must match the macOS host byte for
 * byte; machine-variant values are printed raw and format-checked by
 * tools/tests/C11-sysctl-classify.py (see Docs/compat/C11.md).
 */
#include <errno.h>
#include <mach/machine.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#include <unistd.h>

static int
sysctl_str(const char *name, char *buf, size_t cap, size_t *lenp)
{
	size_t len = cap;
	int rc;

	memset(buf, 0, cap);
	errno = 0;
	rc = sysctlbyname(name, buf, &len, NULL, 0);
	*lenp = len;
	return rc == 0 ? 0 : errno;
}

static void
print_str(const char *name)
{
	char buf[1024];
	size_t len = 0;
	int e = sysctl_str(name, buf, sizeof(buf), &len);

	if (e == 0) {
		printf("C11 sysctl %s rc=0 len=%zu value=%s\n", name, len, buf);
	} else {
		printf("C11 sysctl %s rc=-1 errno=%d\n", name, e);
	}
}

static void
print_num(const char *name)
{
	uint64_t v64 = 0;
	size_t len = sizeof(v64);
	int e;

	errno = 0;
	if (sysctlbyname(name, &v64, &len, NULL, 0) == 0) {
		printf("C11 sysctl %s rc=0 len=%zu value=%llu\n", name, len,
		    (unsigned long long)v64);
		return;
	}
	e = errno;
	printf("C11 sysctl %s rc=-1 errno=%d\n", name, e);
}

static int
has_prefix(const char *s, const char *p)
{
	return strncmp(s, p, strlen(p)) == 0;
}

int
main(void)
{
	struct utsname u;
	char kv[1024], kr[64];
	size_t kvlen = 0, krlen = 0;
	int urc, kve, kre;

	printf("C11SYS-BEGIN\n");

	print_str("kern.ostype");
	print_str("kern.osrelease");
	print_str("kern.osversion");
	print_str("kern.osproductversion");
	print_str("kern.version");
	print_num("kern.osrevision");

	print_str("hw.machine");
	print_str("hw.model");
	print_num("hw.ncpu");
	print_num("hw.physicalcpu");
	print_num("hw.logicalcpu");
	print_num("hw.physicalcpu_max");
	print_num("hw.logicalcpu_max");
	print_num("hw.cputype");
	print_num("hw.cpusubtype");
	print_num("hw.cpufamily");
	print_num("hw.pagesize");
	print_num("hw.pagesize32");
	print_num("vm.pagesize");
	print_num("hw.optional.arm64");
	print_num("hw.optional.arm64e");
	print_num("hw.memsize");
	print_num("hw.tbfrequency");
	print_str("machdep.cpu.brand_string");

	printf("C11 pagesize getpagesize=%d sysconf=%ld\n", getpagesize(),
	    sysconf(_SC_PAGESIZE));

	memset(&u, 0, sizeof(u));
	errno = 0;
	urc = uname(&u);
	printf("C11 uname rc=%d errno=%d sysname=%s nodename=%s release=%s "
	    "machine=%s\n", urc, urc == 0 ? 0 : errno, u.sysname, u.nodename,
	    u.release, u.machine);

	kve = sysctl_str("kern.version", kv, sizeof(kv), &kvlen);
	kre = sysctl_str("kern.osrelease", kr, sizeof(kr), &krlen);

	{
		const char *v = kve == 0 ? kv : "";
		const char *r = kre == 0 ? kr : "";
		char want[80];

		snprintf(want, sizeof(want), "Darwin Kernel Version %s: ", r);
		printf("C11 kern.version-prefix ok=%d\n",
		    has_prefix(v, want) ? 1 : 0);
		printf("C11 kern.version-shape ok=%d\n",
		    (strstr(v, "; ") != NULL &&
		    has_prefix(v, "Darwin Kernel Version ")) ? 1 : 0);
	}

	printf("C11 cputype arm64_const=%d\n", CPU_TYPE_ARM64);
	printf("C11SYS-END\n");
	return 0;
}
