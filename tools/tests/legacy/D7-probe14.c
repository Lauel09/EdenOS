/* D7 batch-14 host/guest parity probe (remaining sandbox constants). */
#include <stdio.h>
#include <dlfcn.h>

int
main(void)
{
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	const char *names[] = {
	    "SANDBOX_EXTENSION_MACL_LEARNING",
	    "SANDBOX_EXTENSION_NOFOLLOW_ANY", "SANDBOX_EXTENSION_NO_REPORT",
	    "SANDBOX_EXTENSION_NO_STORAGE_CLASS",
	    "SANDBOX_PROFILE_TYPE_AUTOBOX", "SANDBOX_PROFILE_TYPE_BASTION",
	    "SANDBOX_PROFILE_TYPE_GLOBAL_OVERRIDE",
	    "SANDBOX_STORAGE_CLASS_GROUP_ANY",
	    "SANDBOX_STORAGE_CLASS_PROPERTY_ACCEPTS_USER_APPROVAL",
	    "SANDBOX_STORAGE_CLASS_PROPERTY_READ_RESTRICTED",
	    "SANDBOX_STORAGE_CLASS_PROPERTY_REPLACEMENT_RESTRICTED",
	    "SANDBOX_STORAGE_CLASS_PROPERTY_WRITE_RESTRICTED"
	};
	void *p;
	int i;

	setbuf(stdout, NULL);
	for (i = 0; i < 12; i++) {
		p = dlsym(h, names[i]);
		if (p)
			printf("D7:%s=%llx\n", names[i],
			    *(unsigned long long *)p);
		else
			printf("D7:%s=(null)\n", names[i]);
	}
	printf("D7:PROBE14-DONE\n");
	return 0;
}
