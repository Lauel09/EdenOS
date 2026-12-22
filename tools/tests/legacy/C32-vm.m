/* SPDX-License-Identifier: MPL-2.0 */
/* C32: Mach VM remap differential probe.  libobjc's block trampolines
   (imp_implementationWithBlock) vm_remap a read-only __TEXT page of
   libobjc-trampolines.dylib over a freshly allocated region; this pins the
   kern_return_t of each call shape on the host Mac and in the guest, then
   runs imp_implementationWithBlock in a child. */

#include <mach/mach.h>
#include <mach/mach_port.h>
#include <mach/mach_vm.h>
#include <mach/vm_map.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void
R(const char *k, kern_return_t kr)
{
	printf("C32-VM-%s=%d:0x%x\n", k, (int)kr, (unsigned)kr);
}

static void
imp_child(void)
{
	id block = ^long(id self) { (void)self; return 42; };
	void *imp = imp_implementationWithBlock(block);

	_exit(imp ? 0 : 7);
}

int
main(void)
{
	vm_address_t region = 0;
	vm_address_t text = ((vm_address_t)(uintptr_t)&main) & ~(vm_address_t)0xfff;
	vm_address_t dest;
	mach_vm_address_t mdest;
	vm_prot_t cur = 0, max = 0;
	kern_return_t kr;

	setbuf(stdout, NULL);

	kr = vm_allocate(mach_task_self(), &region, 4 * 4096, VM_FLAGS_ANYWHERE);
	R("ALLOC", kr);
	if (kr != KERN_SUCCESS) {
		printf("C32-VM-END rc=0\n");
		return 0;
	}

	dest = region + 4096;
	kr = vm_remap(mach_task_self(), &dest, 4096, 0,
	    VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(), text, TRUE,
	    &cur, &max, VM_INHERIT_SHARE);
	R("REMAP-FIXED-COPY", kr);

	dest = region + 8192;
	kr = vm_remap(mach_task_self(), &dest, 4096, 0,
	    VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(), text, FALSE,
	    &cur, &max, VM_INHERIT_SHARE);
	R("REMAP-FIXED-NOCOPY", kr);

	dest = 0;
	kr = vm_remap(mach_task_self(), &dest, 4096, 0, VM_FLAGS_ANYWHERE,
	    mach_task_self(), text, TRUE, &cur, &max, VM_INHERIT_SHARE);
	R("REMAP-ANYWHERE", kr);
	if (kr == KERN_SUCCESS) {
		vm_deallocate(mach_task_self(), dest, 4096);
	}

	mdest = region + 3 * 4096;
	kr = mach_vm_remap(mach_task_self(), &mdest, 4096, 0,
	    VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(), text, TRUE,
	    &cur, &max, VM_INHERIT_SHARE);
	R("MACH-REMAP-FIXED-COPY", kr);

	dest = region;
	kr = vm_remap(mach_task_self(), &dest, 4096, 0,
	    VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(),
	    region + 4096, TRUE, &cur, &max, VM_INHERIT_SHARE);
	R("REMAP-SELF-REGION", kr);

	fflush(stdout);
	pid_t p = fork();
	if (p == 0) {
		imp_child();
		_exit(9);
	}
	int st = 0;
	waitpid(p, &st, 0);
	if (WIFSIGNALED(st)) {
		printf("C32-VM-IMP-BLOCK-CHILD=sig%d\n", WTERMSIG(st));
	} else if (WIFEXITED(st)) {
		printf("C32-VM-IMP-BLOCK-CHILD=exit%d\n", WEXITSTATUS(st));
	} else {
		printf("C32-VM-IMP-BLOCK-CHILD=other\n");
	}

	printf("C32-VM-END rc=0\n");
	return 0;
}
