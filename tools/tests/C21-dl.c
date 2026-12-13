// SPDX-License-Identifier: MPL-2.0
#include <dlfcn.h>
#ifndef RTLDNow
#define RTLDNow RTLD_NOW
#define RTLDLocal RTLD_LOCAL
#endif
#include <stdio.h>
int main()
{
	void *h = dlopen("/usr/lib/libc++.1.dylib", RTLDNow|RTLDLocal);
	if (!h) {
		printf("C21DLFAIL %s\n", dlerror());
		return 1;
	}
	printf("C21DLOK\n");
	fflush(stdout);
	dlclose(h);
	return 0;
}
