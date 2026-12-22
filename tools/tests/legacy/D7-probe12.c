/* D7 batch-12 host/guest parity probe (Libc variants). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <dlfcn.h>

int
main(void)
{
	void *h = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	int (*creat_nc)(const char *, unsigned int);
	int (*wait_nc)(int *);
	int (*strsignal_r)(int, char *, size_t);
	void (*set_pcs)(void *);
	char buf[128];
	int fd, status = 0, r;

	setbuf(stdout, NULL);

	creat_nc = (int (*)(const char *, unsigned int))dlsym(h, "creat$NOCANCEL");
	wait_nc = (int (*)(int *))dlsym(h, "wait$NOCANCEL");
	strsignal_r = (int (*)(int, char *, size_t))dlsym(h, "strsignal_r");
	set_pcs = (void (*)(void *))dlsym(h, "backtrace_set_pcs_func");

	fd = creat_nc("/tmp/d7probe12", 0644);
	printf("D7:creat_nc ok=%d\n", fd >= 0);
	if (fd >= 0)
		close(fd);
	unlink("/tmp/d7probe12");
	printf("D7:wait_nc r=%d\n", wait_nc(&status));

	r = strsignal_r(SIGSEGV, buf, sizeof(buf));
	printf("D7:strsignal_r r=%d str=%s\n", r, r == 0 ? buf : "(?)");

	set_pcs(NULL);
	printf("D7:set_pcs ok=1\n");

	printf("D7:PROBE12-DONE\n");
	return 0;
}
