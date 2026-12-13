// SPDX-License-Identifier: MPL-2.0
#include <dlfcn.h>
#ifndef RTLDNow
#define RTLDNow RTLD_NOW
#define RTLDLocal RTLD_LOCAL
#endif
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static volatile unsigned char sink;

static const char *mapfile;

static int cycle(const char *path)
{
	void *h = dlopen(path, RTLDNow|RTLDLocal);
	if (!h)
		return -1;
	dlclose(h);
	int fd = open(mapfile, O_RDONLY);
	if (fd < 0)
		return -2;
	off_t sz = lseek(fd, 0, SEEK_END);
	if (sz <= 0) {
		close(fd);
		return -3;
	}
	void *m = mmap(0, (size_t)sz, PROT_READ, MAP_SHARED, fd, 0);
	if (m == MAP_FAILED) {
		close(fd);
		return -4;
	}
	volatile unsigned char *p = (volatile unsigned char *)m;
	for (off_t o = 0; o < sz; o += 4096)
		sink += p[o];
	sink += p[sz - 1];
	munmap(m, (size_t)sz);
	close(fd);
	return 0;
}

int main(int argc, char **argv)
{
	const char *libs[] = {
		"/usr/lib/libc++.1.dylib",
		"/usr/lib/libc++abi.dylib",
		"/usr/lib/libobjc.A.dylib",
		"/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation",
	};
	int n = (argc > 1) ? atoi(argv[1]) : 30;
	mapfile = (argc > 2) ? argv[2] : argv[0];
	int ok = 0, fail = 0;
	for (int i = 0; i < n; i++) {
		int rc = cycle(libs[i % 4]);
		if (rc == 0)
			ok++;
		else {
			fail++;
			printf("C21-pagein-fail i=%d rc=%d\n", i, rc);
			fflush(stdout);
		}
	}
	printf("C21-pagein ok=%d fail=%d total=%d\n", ok, fail, n);
	fflush(stdout);
	return fail ? 1 : 0;
}
