#include <dlfcn.h>
#include <stdio.h>

int
main(int argc, char **argv)
{
	const char *lib = argc > 1 ? argv[1] : "/usr/lib/libc++.1.dylib";
	void *h;

	printf("DL begin %s\n", lib);
	fflush(stdout);
	h = dlopen(lib, RTLD_NOW);
	printf("DL handle=%p err=%s\n", h, h ? "-" : dlerror());
	fflush(stdout);
	return h ? 0 : 1;
}
