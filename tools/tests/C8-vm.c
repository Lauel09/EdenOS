/*
 * C8-vm.c - mach_vm_* differential probe (CANON Phase 1, C8).
 *
 * Built once with the host SDK and run unmodified on the macOS host and in
 * the ravynOS guest. Addresses and region extents are reduced to booleans;
 * only kernel-defined values (kern_return_t, protection bits) are printed.
 */
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_region.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void
on_alarm(int sig)
{
	static const char msg[] = "C8VM WATCHDOG-EXPIRED\n";

	(void)sig;
	write(1, msg, sizeof(msg) - 1);
	_exit(99);
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, on_alarm);
	alarm(15);
	printf("C8VM probe=begin\n");

	mach_vm_address_t addr = 0;
	mach_vm_size_t size = 4 * 16384;
	kern_return_t kr = mach_vm_allocate(mach_task_self(), &addr, size,
	    VM_FLAGS_ANYWHERE);
	printf("C8VM allocate kr=%d valid=%d aligned=%d\n", (int)kr,
	    addr != 0, addr % 16384 == 0);

	uint64_t pattern[8] = { 0x0102030405060708ull, 0x1112131415161718ull,
	    0x2122232425262728ull, 0x3132333435363738ull, 0x4142434445464748ull,
	    0x5152535455565758ull, 0x6162636465666768ull, 0x7172737475767778ull };
	kr = mach_vm_write(mach_task_self(), addr, (vm_offset_t)pattern,
	    sizeof(pattern));
	printf("C8VM write kr=%d\n", (int)kr);

	uint64_t back[8] = { 0 };
	mach_vm_size_t outsize = 0;
	kr = mach_vm_read_overwrite(mach_task_self(), addr, sizeof(pattern),
	    (mach_vm_address_t)back, &outsize);
	printf("C8VM read_overwrite kr=%d size_ok=%d data_ok=%d\n", (int)kr,
	    outsize == sizeof(pattern), memcmp(back, pattern, sizeof(pattern)) == 0);

	kr = mach_vm_protect(mach_task_self(), addr, size, FALSE, VM_PROT_READ);
	printf("C8VM protect_ro kr=%d\n", (int)kr);
	kr = mach_vm_write(mach_task_self(), addr, (vm_offset_t)pattern,
	    sizeof(pattern));
	printf("C8VM write_ro kr=%d\n", (int)kr);
	kr = mach_vm_protect(mach_task_self(), addr, size, FALSE,
	    VM_PROT_READ | VM_PROT_WRITE);
	printf("C8VM protect_rw kr=%d\n", (int)kr);

	vm_region_basic_info_data_64_t info;
	mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
	mach_port_t object = MACH_PORT_NULL;
	mach_vm_address_t raddr = addr;
	mach_vm_size_t rsize = 0;
	kr = mach_vm_region(mach_task_self(), &raddr, &rsize,
	    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &count, &object);
	printf("C8VM region kr=%d base_ok=%d size_ok=%d prot_ok=%d shared_ok=%d\n",
	    (int)kr, raddr == addr, rsize >= size && rsize % 16384 == 0,
	    info.protection == (VM_PROT_READ | VM_PROT_WRITE),
	    info.shared == FALSE);
	if (object != MACH_PORT_NULL)
		mach_port_deallocate(mach_task_self(), object);

	kr = mach_vm_inherit(mach_task_self(), addr, size, VM_INHERIT_NONE);
	printf("C8VM inherit kr=%d\n", (int)kr);

	kr = mach_vm_deallocate(mach_task_self(), addr, size);
	printf("C8VM deallocate kr=%d\n", (int)kr);

	raddr = addr;
	count = VM_REGION_BASIC_INFO_COUNT_64;
	kr = mach_vm_region(mach_task_self(), &raddr, &rsize,
	    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &count, &object);
	printf("C8VM region_gone kr=%d\n", (int)kr);

	uint64_t readback = 0;
	outsize = 0;
	kr = mach_vm_read_overwrite(mach_task_self(), addr, sizeof(readback),
	    (mach_vm_address_t)&readback, &outsize);
	printf("C8VM read_gone kr=%d\n", (int)kr);

	mach_vm_address_t fixed = 0x400000000ull;
	kr = mach_vm_allocate(mach_task_self(), &fixed, 16384,
	    VM_FLAGS_FIXED);
	printf("C8VM fixed_mid kr=%d base_ok=%d\n", (int)kr,
	    fixed == 0x400000000ull);
	if (kr == KERN_SUCCESS) {
		kr = mach_vm_deallocate(mach_task_self(), fixed, 16384);
		printf("C8VM fixed_mid_dealloc kr=%d\n", (int)kr);
	}

	fixed = 0x700000000000ull;
	kr = mach_vm_allocate(mach_task_self(), &fixed, 16384,
	    VM_FLAGS_FIXED);
	printf("C8VM fixed_high kr=%d base_ok=%d\n", (int)kr,
	    fixed == 0x700000000000ull);
	if (kr == KERN_SUCCESS)
		(void)mach_vm_deallocate(mach_task_self(), fixed, 16384);

	fixed = 0x7FFFFDFFC000ull;
	kr = mach_vm_allocate(mach_task_self(), &fixed, 16384,
	    VM_FLAGS_FIXED);
	printf("C8VM fixed_top kr=%d base_ok=%d\n", (int)kr,
	    fixed == 0x7FFFFDFFC000ull);
	if (kr == KERN_SUCCESS)
		(void)mach_vm_deallocate(mach_task_self(), fixed, 16384);

	printf("C8VM probe=end\n");
	return 0;
}
