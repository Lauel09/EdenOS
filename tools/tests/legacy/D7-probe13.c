/* D7 batch-13 host/guest parity probe (sandbox exported constants). */
#include <stdio.h>
#include <dlfcn.h>

int
main(void)
{
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	const char *nums[] = {
	    "SANDBOX_CHECK_NO_APPROVAL", "SANDBOX_CHECK_ALLOW_APPROVAL",
	    "SANDBOX_CHECK_POSIX_READABLE", "SANDBOX_CHECK_POSIX_WRITEABLE",
	    "SANDBOX_EXTENSION_CANONICAL", "SANDBOX_EXTENSION_DEFAULT",
	    "SANDBOX_EXTENSION_NOFOLLOW", "SANDBOX_EXTENSION_PREFIXMATCH",
	    "SANDBOX_EXTENSION_USER_INTENT", "SANDBOX_PROFILE_TYPE_PLATFORM",
	    "SANDBOX_PROFILE_TYPE_PROCESS"
	};
	const char *strs[] = {
	    "APP_SANDBOX_READ", "APP_SANDBOX_READ_WRITE",
	    "APP_SANDBOX_IOKIT_CLIENT", "APP_SANDBOX_MACH"
	};
	void *p;
	const char *v;
	int i;

	setbuf(stdout, NULL);
	for (i = 0; i < 11; i++) {
		p = dlsym(h, nums[i]);
		if (p)
			printf("D7:%s=%llx\n", nums[i],
			    *(unsigned long long *)p);
		else
			printf("D7:%s=(null)\n", nums[i]);
	}
	for (i = 0; i < 4; i++) {
		p = dlsym(h, strs[i]);
		v = p ? *(const char **)p : NULL;
		printf("D7:%s=%s\n", strs[i], v ? v : "(null)");
	}
	printf("D7:PROBE13-DONE\n");
	return 0;
}
