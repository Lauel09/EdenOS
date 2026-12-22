// SPDX-License-Identifier: MPL-2.0
// Guest-side stand-in for <os/workgroup.h>: the ravynOS arm64 SDK does not
// ship the os/workgroup headers, so the C54 probe declares the subset it
// uses. Every declaration is copied from the macOS SDK's public header
// (os/workgroup_base.h, os/workgroup_object.h, os/workgroup_parallel.h),
// not invented; keep it in sync with the host.
#ifndef C54_WORKGROUP_COMPAT_H
#define C54_WORKGROUP_COMPAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define __OS_WORKGROUP_ATTR_SIZE__ 60
#define __OS_WORKGROUP_JOIN_TOKEN_SIZE__ 36

struct os_workgroup_attr_opaque_s {
	uint32_t sig;
	char opaque[__OS_WORKGROUP_ATTR_SIZE__];
};

struct os_workgroup_join_token_opaque_s {
	uint32_t sig;
	char opaque[__OS_WORKGROUP_JOIN_TOKEN_SIZE__];
};

typedef struct os_workgroup_s *os_workgroup_t;
typedef struct os_workgroup_attr_opaque_s *os_workgroup_attr_t;
typedef struct os_workgroup_join_token_opaque_s os_workgroup_join_token_s;
typedef struct os_workgroup_join_token_opaque_s *os_workgroup_join_token_t;
typedef uint32_t os_workgroup_index;
typedef void (*os_workgroup_working_arena_destructor_t)(void *);

os_workgroup_t os_workgroup_parallel_create(const char *name,
		os_workgroup_attr_t attr);
int os_workgroup_join(os_workgroup_t wg, os_workgroup_join_token_t token_out);
void os_workgroup_leave(os_workgroup_t wg, os_workgroup_join_token_t token);
void os_workgroup_cancel(os_workgroup_t wg);
bool os_workgroup_testcancel(os_workgroup_t wg);
int os_workgroup_set_working_arena(os_workgroup_t wg, void *arena,
		uint32_t max_workers,
		os_workgroup_working_arena_destructor_t destructor);
void *os_workgroup_get_working_arena(os_workgroup_t wg,
		os_workgroup_index *index_out);

#endif
