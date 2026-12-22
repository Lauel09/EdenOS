/*
 * A6-taskport.c - probe BSD syscalls 538/539 (task_inspect/read_for_pid).
 *
 * Clean-room probe: calls the two public libsystem_kernel entry points directly.
 * Apple: xnu bsd/sys/proc.h, bsd/sys/syscall.h (538/539),
 * bsd/kern/kern_proc.c; SDK: sys/syscall.h.  The raw syscall returns the
 * kernel int (0, or an errno), not the libc -1/errno convention.
 */
#include <mach/mach.h>
#include <mach/mach_types.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>

extern int task_read_for_pid(unsigned int target_tport, int pid, unsigned int *t);
extern int task_inspect_for_pid(unsigned int target_tport, int pid, unsigned int *t);

static void probe(const char *name,
    int (*fn)(unsigned int, int, unsigned int *),
    unsigned int self, int pid)
{
	unsigned int t = 0;
	int rc;
	errno = 0;
	rc = fn(self, pid, &t);
	printf("%s-PID%d rc=%d errno=%d port=%s\n", name, pid, rc, errno,
	    (rc == 0 && t != MACH_PORT_NULL) ? "valid" : "null");
}

int main(void)
{
	unsigned int self = (unsigned int)mach_task_self();

	probe("TASKREAD", task_read_for_pid, self, getpid());
	probe("TASKINSPECT", task_inspect_for_pid, self, getpid());

	/* Apple: kernel_task (pid 0) is always EPERM. */
	probe("TASKREAD", task_read_for_pid, self, 0);
	probe("TASKINSPECT", task_inspect_for_pid, self, 0);

	/* Apple: an invalid target_tport is EINVAL. */
	{
		unsigned int t = 0;
		int rc;
		errno = 0;
		rc = task_read_for_pid(MACH_PORT_NULL, getpid(), &t);
		printf("TASKREAD-BADPORT rc=%d errno=%d port=%s\n", rc, errno,
		    t != MACH_PORT_NULL ? "valid" : "null");
		t = 0;
		errno = 0;
		rc = task_inspect_for_pid(MACH_PORT_NULL, getpid(), &t);
		printf("TASKINSPECT-BADPORT rc=%d errno=%d port=%s\n", rc, errno,
		    t != MACH_PORT_NULL ? "valid" : "null");
	}

	/* Apple: an unknown pid is ESRCH. */
	probe("TASKREAD", task_read_for_pid, self, 999999);
	probe("TASKINSPECT", task_inspect_for_pid, self, 999999);

	printf("TASKPORT-DONE=%d\n", (6 * 7));
	return 0;
}
