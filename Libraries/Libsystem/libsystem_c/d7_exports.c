/*
 * D7: Libsystem export-gap batch 1 — sbrk/sigaltstack.
 *
 * Ported verbatim (logic) from Apple open-source Libc, with the original
 * APSL license headers retained from the in-tree copies of these files:
 *   Libraries/Libsystem/libsystem_c/emulated/brk.c
 *   Libraries/Libsystem/libsystem_c/compat-43/sigaltstk.c
 * Apple: Libc (github.com/apple-oss-distributions/Libc), APSL 2.0.
 *
 * Copyright (c) 1999-2010 Apple Inc. All rights reserved.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. The rights granted to you under the License
 * may not be used to create, or enable the creation or redistribution of,
 * unlawful or unlicensed copies of an Apple operating system, or to
 * circumvent, violate, or enable the circumvention or violation of, any
 * terms of an Apple operating system software license agreement.
 *
 * Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_END@
 *
 * Copyright (c) 2005, 2006 Apple Computer, Inc. All rights reserved.
 *
 * @APPLE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_LICENSE_HEADER_END@
 */

#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <mach/mach.h>
#include <mach/vm_statistics.h>

extern int __sigaltstack(const stack_t * __restrict, stack_t * __restrict);

/* Apple Libc emulated/brk.c: simulate the break region with a VM allocation. */
static int d7_sbrk_needs_init = 1;
static vm_size_t d7_sbrk_region_size = 4 * 1024 * 1024;
static vm_address_t d7_sbrk_curbrk;

void *
sbrk(int size)
{
	kern_return_t ret;

	if (d7_sbrk_needs_init) {
		d7_sbrk_needs_init = 0;
		ret = vm_allocate(mach_task_self(), &d7_sbrk_curbrk,
		    d7_sbrk_region_size, VM_MAKE_TAG(VM_MEMORY_SBRK) | TRUE);
		if (ret != KERN_SUCCESS) {
			errno = ENOMEM;
			return ((void *)-1);
		}
	}

	if (size <= 0)
		return ((void *)d7_sbrk_curbrk);
	else if (size > d7_sbrk_region_size) {
		errno = ENOMEM;
		return ((void *)-1);
	}
	d7_sbrk_curbrk += size;
	d7_sbrk_region_size -= size;
	return ((void *)(d7_sbrk_curbrk - size));
}

/* Apple Libc compat-43/sigaltstk.c: UNIX03 wrapper (MINSIGSTKSZ check). */
int
sigaltstack(const stack_t * __restrict nstack, stack_t * __restrict ostack)
{
	if (nstack && nstack->ss_size < MINSIGSTKSZ) {
		errno = ENOMEM;
		return -1;
	}
	return __sigaltstack(nstack, ostack);
}
