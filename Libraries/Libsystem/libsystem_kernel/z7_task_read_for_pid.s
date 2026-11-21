/*
 * Z7: task_read_for_pid / task_inspect_for_pid syscall stubs.
 *
 * Apple's public prototype (xnu bsd/sys/proc.h):
 *   int task_read_for_pid(unsigned int target_tport, int pid, unsigned int *t);
 *   int task_inspect_for_pid(unsigned int target_tport, int pid, unsigned int *t);
 * Syscall numbers (Apple bsd/sys/syscall.h, host SDK sys/syscall.h:578-579):
 *   SYS_task_inspect_for_pid = 538, SYS_task_read_for_pid = 539.
 *
 * These are raw BSD syscall stubs in Apple's libsystem_kernel: the kernel's
 * int is returned directly (not through libc's -1/errno convention).  The
 * x86_64 ABI is SYSCALL_CLASS_UNIX(2) << 24 | number, i.e. 0x02000000 | 539.
 * Apple: xnu bsd/sys/proc.h, bsd/sys/syscall.h; SDK: sys/syscall.h.
 */
#if defined(__x86_64__)

	.text
	.globl _task_read_for_pid
_task_read_for_pid:
	movl $0x0200021b, %eax		/* SYSCALL_CLASS_UNIX | 539 */
	syscall
	ret

	.globl _task_inspect_for_pid
_task_inspect_for_pid:
	movl $0x0200021a, %eax		/* SYSCALL_CLASS_UNIX | 538 */
	syscall
	ret

#endif /* __x86_64__ */
