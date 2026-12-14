// SPDX-License-Identifier: MPL-2.0
// Shared layout of an os_workgroup object: the ObjC isa is the first word,
// the C implementation state follows it. Used by workgroup.c (C API) and
// workgroup_objc.m (the OS_os_workgroup class family).

#ifndef __DISPATCH_WORKGROUP_INTERNAL__
#define __DISPATCH_WORKGROUP_INTERNAL__

#include <stdint.h>
#include <stddef.h>
#include <mach/mach.h>

typedef struct os_workgroup_s *os_workgroup_t;

struct os_workgroup_s {
	void *isa;
	volatile int32_t refcnt;
	char *name;
	int cancelled;
	int members;
	uint64_t seq;
	void *arena;
	uint32_t arena_max;
	void (*arena_dtor)(void *);
	mach_port_t port;
	int interval_active;
	uint64_t interval_deadline;
	int parallel;
	int kernel_backed;
};

enum {
	_os_workgroup_kind_base,
	_os_workgroup_kind_parallel,
	_os_workgroup_kind_interval,
};

void *_os_workgroup_objc_alloc(int kind, size_t size);

#endif
