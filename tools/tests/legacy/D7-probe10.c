/* D7 batch-10 host/guest parity probe (Libc). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>

extern char *strchrnul(const char *, int);
extern char *getenv_copy_np(const char *);
extern void environ_lock_np(void);
extern void environ_unlock_np(void);

int
main(void)
{
	char *copy;
	void (*old)(int);

	setbuf(stdout, NULL);

	printf("D7:strchrnul b=%ld z=%ld\n",
	    (long)(strchrnul("abc", 'b') - "abc"),
	    (long)(strchrnul("abc", 'z') - "abc"));

	setenv("D7VAR", "hello", 1);
	copy = getenv_copy_np("D7VAR");
	printf("D7:getenv_copy=%s\n", copy ? copy : "(null)");
	free(copy);

	environ_lock_np();
	environ_unlock_np();
	printf("D7:envlock ok=1\n");

	old = bsd_signal(SIGUSR1, SIG_DFL);
	printf("D7:bsd_signal ok=%d\n", old != SIG_ERR);

	errno = 0;
	printf("D7:brk fail=%d errno=%d\n", brk(NULL) == (void *)-1, errno);

	printf("D7:PROBE10-DONE\n");
	return 0;
}
