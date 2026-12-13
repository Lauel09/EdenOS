// SPDX-License-Identifier: MPL-2.0
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static void
on_alarm(int sig)
{
	const char msg[] = "K4P-TIMEOUT\n";
	(void)sig;
	(void)!write(2, msg, sizeof(msg) - 1);
	_exit(99);
}

static int
run_dlopen(const char *lib, int iters, const char *tag)
{
	int fails = 0;
	int i;

	for (i = 0; i < iters; i++) {
		void *h = dlopen(lib, RTLD_NOW);

		printf("K4P-%s-%d: %s\n", tag, i, h != NULL ? "ok" : "FAIL");
		fflush(stdout);
		if (h == NULL)
			fails++;
		else
			dlclose(h);
	}
	return fails;
}

static int
run_mmap(const char *dir, int passes)
{
	char path[256];
	int fails = 0;
	int p;

	snprintf(path, sizeof(path), "%s/big.bin", dir);
	{
		int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
		char block[4096];
		int i;

		if (fd < 0)
			return passes;
		memset(block, 0x5a, sizeof(block));
		for (i = 0; i < 4096; i++)
			if (write(fd, block, sizeof(block)) < 0)
				break;
		close(fd);
	}
	for (p = 0; p < passes; p++) {
		int fd = open(path, O_RDONLY);
		unsigned long sum = 0;
		size_t len = 16u * 1024 * 1024, off;
		unsigned char *map;

		if (fd < 0) {
			fails++;
			continue;
		}
		map = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fd, 0);
		close(fd);
		if (map == MAP_FAILED) {
			fails++;
			continue;
		}
		for (off = 0; off < len; off += 4096)
			sum += map[off];
		munmap(map, len);
		printf("K4P-mmap-%d: sum=%lu\n", p, sum);
		fflush(stdout);
		if (sum != (unsigned long)(len / 4096) * 0x5a)
			fails++;
	}
	unlink(path);
	return fails;
}

int
main(int argc, char **argv)
{
	int fails = 0;
	const char *dir = argc > 1 ? argv[1] : "/tmp/k4c";

	signal(SIGALRM, on_alarm);
	alarm(180);
	printf("K4P-begin\n");
	fflush(stdout);
	fails += run_dlopen("/usr/lib/libc++.1.dylib", 5, "cxx");
	fails += run_dlopen("/usr/lib/libobjc.A.dylib", 3, "objc");
	fails += run_mmap(dir, 3);
	printf("K4P-RESULT: %s\n", fails == 0 ? "PASS" : "FAIL");
	fflush(stdout);
	return fails == 0 ? 0 : 1;
}
