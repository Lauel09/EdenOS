/*
 * a14crash.h — A14 bring-up crash evidence.
 *
 * A segfault inside an imported library leaves no log line.  This handler
 * prints the fault address, the register arguments, the selector name when
 * x1 is readable, and a frame-pointer backtrace with each return address
 * resolved to image+offset, so the failing call site can be named offline
 * against the unstaged dylib.  Temporary: remove once arm64 draws.
 */
#ifndef A14CRASH_H
#define A14CRASH_H

#include <stdint.h>
#include <stdio.h>
#include <signal.h>
#include <string.h>
#include <sys/ucontext.h>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <dlfcn.h>
#include <unistd.h>

static int a14crash_read(unsigned long addr, void *buf, unsigned long len)
{
	vm_size_t got = 0;
	kern_return_t kr;

	if (addr == 0)
		return 0;
	kr = vm_read_overwrite(mach_task_self(), (vm_address_t)addr,
	    (vm_size_t)len, (vm_address_t)(uintptr_t)buf, &got);
	return kr == KERN_SUCCESS && got == len;
}

static void a14crash_sym(const char *tag, unsigned long addr)
{
	Dl_info di;

	if (addr != 0 && dladdr((void *)addr, &di) && di.dli_fbase != NULL)
		dprintf(2, "%s 0x%lx %s+0x%lx\n", tag, addr,
		    di.dli_fname ? di.dli_fname : "?",
		    addr - (unsigned long)di.dli_fbase);
	else
		dprintf(2, "%s 0x%lx ?\n", tag, addr);
}

static void a14crash_dump(int sig, siginfo_t *info, void *ctx, const char *tag)
{
	ucontext_t *uc = (ucontext_t *)ctx;
	unsigned long pc = 0, lr = 0, sp = 0, fp = 0;
	unsigned long x0 = 0, x1 = 0, x2 = 0, x3 = 0;
	Dl_info di;

#if defined(__arm64__)
	_STRUCT_MCONTEXT *mc = uc->uc_mcontext;
	if (mc != NULL) {
		pc = (unsigned long)mc->__ss.__pc;
		lr = (unsigned long)mc->__ss.__lr;
		sp = (unsigned long)mc->__ss.__sp;
		fp = (unsigned long)mc->__ss.__fp;
		x0 = (unsigned long)mc->__ss.__x[0];
		x1 = (unsigned long)mc->__ss.__x[1];
		x2 = (unsigned long)mc->__ss.__x[2];
		x3 = (unsigned long)mc->__ss.__x[3];
	}
#elif defined(__x86_64__)
	pc = (unsigned long)uc->uc_mcontext->__ss.__rip;
	lr = (unsigned long)uc->uc_mcontext->__ss.__rbp;
	sp = (unsigned long)uc->uc_mcontext->__ss.__rsp;
	fp = (unsigned long)uc->uc_mcontext->__ss.__rbp;
	x0 = (unsigned long)uc->uc_mcontext->__ss.__rdi;
	x1 = (unsigned long)uc->uc_mcontext->__ss.__rsi;
	x2 = (unsigned long)uc->uc_mcontext->__ss.__rdx;
	x3 = (unsigned long)uc->uc_mcontext->__ss.__rcx;
#endif

	if (dladdr((void *)pc, &di) && di.dli_fbase != NULL)
		dprintf(2, "%s sig=%d addr=%p pc=0x%lx lr=0x%lx sp=0x%lx "
		    "img=%s off=0x%lx\n", tag, sig,
		    info ? info->si_addr : NULL, pc, lr, sp,
		    di.dli_fname ? di.dli_fname : "?",
		    pc - (unsigned long)di.dli_fbase);
	else
		dprintf(2, "%s sig=%d addr=%p pc=0x%lx lr=0x%lx sp=0x%lx "
		    "img=none\n", tag, sig, info ? info->si_addr : NULL,
		    pc, lr, sp);

	dprintf(2, "%s REGS x0=0x%lx x1=0x%lx x2=0x%lx x3=0x%lx fp=0x%lx\n",
	    tag, x0, x1, x2, x3, fp);
#if defined(__arm64__)
	if (mc != NULL)
		dprintf(2, "%s CALLEE x19=0x%lx x20=0x%lx x21=0x%lx x22=0x%lx "
		    "x23=0x%lx x24=0x%lx x25=0x%lx x26=0x%lx x27=0x%lx x28=0x%lx\n",
		    tag, (unsigned long)mc->__ss.__x[19],
		    (unsigned long)mc->__ss.__x[20],
		    (unsigned long)mc->__ss.__x[21],
		    (unsigned long)mc->__ss.__x[22],
		    (unsigned long)mc->__ss.__x[23],
		    (unsigned long)mc->__ss.__x[24],
		    (unsigned long)mc->__ss.__x[25],
		    (unsigned long)mc->__ss.__x[26],
		    (unsigned long)mc->__ss.__x[27],
		    (unsigned long)mc->__ss.__x[28]);
#endif

	if (x1 > 0x1000) {
		char name[96];
		memset(name, 0, sizeof(name));
		if (a14crash_read(x1, name, sizeof(name) - 1))
			dprintf(2, "%s SEL %s\n", tag, name);
	}

	a14crash_sym("BT  0(lr)", lr);
	if (fp >= sp && (fp & 15) == 0) {
		unsigned long frame = fp;
		int i;

		for (i = 1; i < 14; i++) {
			unsigned long pair[2];
			unsigned long next, ret;
			char label[16];

			if (!a14crash_read(frame, pair, sizeof(pair)))
				break;
			next = pair[0];
			ret = pair[1];
			if (ret == 0)
				break;
			snprintf(label, sizeof(label), "BT %2d(fp)", i);
			a14crash_sym(label, ret);
			if (next <= frame || (next - frame) > 0x400000)
				break;
			frame = next;
		}
	}
	_exit(139);
}

#endif /* A14CRASH_H */
