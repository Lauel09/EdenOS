/* SPDX-License-Identifier: MPL-2.0
 * HB-kern2 parity probe: verifies XNU arm64 + libsystem_kernel parity for:
 *   1. TASK_VM_INFO / TASK_VM_INFO_PURGEABLE count == TASK_VM_INFO_COUNT (93, rev7)
 *   2. HOST_VM_INFO64 count == HOST_VM_INFO64_COUNT (40, rev2)
 *   3. proc_pidfdinfo(PROC_PIDFDSOCKETINFO) on non-socket fd -> ENOTSOCK (38)
 *   4. pcblist64 sysctls (net.local.{stream,dgram}.pcblist64, net.inet.{tcp,udp,raw}.pcblist64)
 *   5. vm_copy() 64-bit copy parity (kr == 0, bytes copied)
 *   6. mprotect() on genuinely unmapped page (2-page mmap, munmap 2nd) -> ENOMEM
 *   7. mach_port_extract_member sequential (kr1 == 0, kr2 == KERN_NOT_IN_SET)
 */
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/proc_info.h>
#include <sys/sysctl.h>
#include <unistd.h>

static int fails = 0;

static void
check(const char *name, int ok, const char *detail)
{
	printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", name,
	    detail && detail[0] ? ": " : "", detail ? detail : "");
	if (!ok) {
		fails++;
	}
}

int
main(void)
{
	char msg[128];

	/* 1. TASK_VM_INFO & TASK_VM_INFO_PURGEABLE rev7 count */
	{
		task_vm_info_data_t tvi;
		mach_msg_type_number_t cnt = TASK_VM_INFO_COUNT;
		memset(&tvi, 0, sizeof(tvi));
		kern_return_t kr = task_info(mach_task_self(), TASK_VM_INFO,
		    (task_info_t)&tvi, &cnt);
		snprintf(msg, sizeof(msg), "kr=%d cnt=%u want=%u", kr, cnt,
		    (unsigned)TASK_VM_INFO_COUNT);
		check("task_vm_info", kr == KERN_SUCCESS && cnt == TASK_VM_INFO_COUNT, msg);

		cnt = TASK_VM_INFO_COUNT;
		memset(&tvi, 0, sizeof(tvi));
		kr = task_info(mach_task_self(), TASK_VM_INFO_PURGEABLE,
		    (task_info_t)&tvi, &cnt);
		snprintf(msg, sizeof(msg), "kr=%d cnt=%u want=%u", kr, cnt,
		    (unsigned)TASK_VM_INFO_COUNT);
		check("task_vm_info_purgeable",
		    kr == KERN_SUCCESS && cnt == TASK_VM_INFO_COUNT, msg);
	}

	/* 2. HOST_VM_INFO64 rev2 count */
	{
		vm_statistics64_data_t vs;
		mach_msg_type_number_t cnt = HOST_VM_INFO64_COUNT;
		memset(&vs, 0, sizeof(vs));
		kern_return_t kr = host_statistics64(mach_host_self(),
		    HOST_VM_INFO64, (host_info64_t)&vs, &cnt);
		snprintf(msg, sizeof(msg), "kr=%d cnt=%u want=%u wire=%u", kr, cnt,
		    (unsigned)HOST_VM_INFO64_COUNT, vs.wire_count);
		check("host_vm_info64",
		    kr == KERN_SUCCESS && cnt == HOST_VM_INFO64_COUNT && vs.wire_count > 0,
		    msg);
	}

	/* 3. proc_pidfdinfo PROC_PIDFDSOCKETINFO on non-socket fd -> ENOTSOCK */
	{
		int fd = open("/dev/null", O_RDONLY);
		struct socket_fdinfo si;
		memset(&si, 0, sizeof(si));
		errno = 0;
		int r = proc_pidfdinfo(getpid(), fd, PROC_PIDFDSOCKETINFO,
		    &si, sizeof(si));
		int e = errno;
		if (fd >= 0) close(fd);
		snprintf(msg, sizeof(msg), "r=%d errno=%d want=%d", r, e, ENOTSOCK);
		check("fdinfo_wrongflavor", r == 0 && e == ENOTSOCK, msg);
	}

	/* 4. pcblist64 sysctls */
	{
		static const char *names[] = {
			"net.local.stream.pcblist64",
			"net.local.dgram.pcblist64",
			"net.inet.tcp.pcblist64",
			"net.inet.udp.pcblist64",
			"net.inet.raw.pcblist64",
		};
		int ok_all = 1;
		int first_bad = -1, first_err = 0;
		for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
			size_t len = 0;
			errno = 0;
			if (sysctlbyname(names[i], NULL, &len, NULL, 0) != 0 || len == 0) {
				ok_all = 0;
				if (first_bad < 0) {
					first_bad = (int)i;
					first_err = errno;
				}
			}
		}
		if (ok_all) {
			snprintf(msg, sizeof(msg), "5/5 sysctls present");
		} else {
			snprintf(msg, sizeof(msg), "failed %s errno=%d",
			    names[first_bad], first_err);
		}
		check("pcblist64_sysctls", ok_all, msg);
	}

	/* 5. vm_copy 64-bit */
	{
		mach_vm_size_t sz = (mach_vm_size_t)getpagesize();
		mach_vm_address_t a1 = 0, a2 = 0;
		kern_return_t kr1 = mach_vm_allocate(mach_task_self(), &a1, sz,
		    VM_FLAGS_ANYWHERE);
		kern_return_t kr2 = mach_vm_allocate(mach_task_self(), &a2, sz,
		    VM_FLAGS_ANYWHERE);
		int eq = 0;
		kern_return_t kr = -1;
		if (kr1 == KERN_SUCCESS && kr2 == KERN_SUCCESS) {
			memset((void *)(uintptr_t)a1, 0x5a, (size_t)sz);
			memset((void *)(uintptr_t)a2, 0x00, (size_t)sz);
			kr = vm_copy(mach_task_self(), (vm_address_t)a1,
			    (vm_size_t)sz, (vm_address_t)a2);
			eq = (memcmp((void *)(uintptr_t)a1, (void *)(uintptr_t)a2,
			    (size_t)sz) == 0);
		}
		if (a1) mach_vm_deallocate(mach_task_self(), a1, sz);
		if (a2) mach_vm_deallocate(mach_task_self(), a2, sz);
		snprintf(msg, sizeof(msg), "kr=%d eq=%d", kr, eq);
		check("vm_copy", kr == KERN_SUCCESS && eq == 1, msg);
	}

	/* 6. mprotect on genuinely unmapped page -> ENOMEM */
	{
		size_t pg = (size_t)getpagesize();
		char *p = mmap(NULL, pg * 2, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		int r = 0, e = 0;
		if (p != MAP_FAILED) {
			munmap(p + pg, pg);
			errno = 0;
			r = mprotect(p + pg, pg, PROT_READ);
			e = errno;
			munmap(p, pg);
		}
		snprintf(msg, sizeof(msg), "r=%d errno=%d want=%d", r, e, ENOMEM);
		check("mprotect_unmapped", p != MAP_FAILED && r == -1 && e == ENOMEM, msg);
	}

	/* 7. mach_port_extract_member sequential */
	{
		mach_port_t p = MACH_PORT_NULL, s1 = MACH_PORT_NULL, s2 = MACH_PORT_NULL;
		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &s1);
		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &s2);
		mach_port_insert_member(mach_task_self(), p, s1);
		mach_port_insert_member(mach_task_self(), p, s2);
		kern_return_t kr1 = mach_port_extract_member(mach_task_self(), p, s2);
		kern_return_t kr2 = mach_port_extract_member(mach_task_self(), p, s2);
		mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE, -1);
		mach_port_mod_refs(mach_task_self(), s1, MACH_PORT_RIGHT_PORT_SET, -1);
		mach_port_mod_refs(mach_task_self(), s2, MACH_PORT_RIGHT_PORT_SET, -1);
		snprintf(msg, sizeof(msg), "kr1=%d kr2=%d", kr1, kr2);
		check("ps_extract_seq",
		    kr1 == KERN_SUCCESS && kr2 == KERN_NOT_IN_SET, msg);
	}

	printf("HB-kern2-probe: %d failures\n", fails);
	return fails ? 1 : 0;
}
