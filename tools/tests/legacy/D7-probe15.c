/* D7 batch-15 host/guest parity probe (sandbox string constants). */
#include <stdio.h>
#include <dlfcn.h>

int
main(void)
{
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	const char *ptrs[] = {
	    "IOS_SANDBOX_APPLICATION_GROUP", "IOS_SANDBOX_CONTAINER"
	};
	const char *arrays[] = {
	    "kSBXProfileNoInternet", "kSBXProfileNoNetwork",
	    "kSBXProfileNoWrite", "kSBXProfileNoWriteExceptTemporary",
	    "kSBXProfilePureComputation"
	};
	void *p;
	int i;

	setbuf(stdout, NULL);
	for (i = 0; i < 2; i++) {
		p = dlsym(h, ptrs[i]);
		printf("D7:%s=%s\n", ptrs[i],
		    p ? *(const char **)p : "(null)");
	}
	for (i = 0; i < 5; i++) {
		p = dlsym(h, arrays[i]);
		printf("D7:%s=%s\n", arrays[i], p ? (const char *)p : "(null)");
	}
	printf("D7:PROBE15-DONE\n");
	return 0;
}
