// SPDX-License-Identifier: MPL-2.0
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
#include <mach/mach.h>
#include <dispatch/dispatch.h>
#include "eden_unimpl.h"
#include "workgroup_internal.h"

typedef struct os_workgroup_attr_opaque_s *os_workgroup_attr_t;
typedef struct os_workgroup_join_token_opaque_s *os_workgroup_join_token_t;
typedef struct os_workgroup_interval_data_opaque_s *os_workgroup_interval_data_t;

#define WG_TOKEN_SIG 0x57474A31u
#define WG_MAX_DEPTH 8

struct wg_token_view {
	uint32_t sig;
	os_workgroup_t wg;
	uint64_t seq;
};

static os_workgroup_t
wg_create_kind(const char *name, int kind)
{
	os_workgroup_t wg = (os_workgroup_t)_os_workgroup_objc_alloc(kind,
			sizeof(*wg));

	if (!wg) {
		errno = ENOMEM;
		return NULL;
	}
	wg->refcnt = 1;
	wg->name = name ? strdup(name) : NULL;
	wg->port = MACH_PORT_NULL;
	return wg;
}

static os_workgroup_t
wg_create_common(const char *name)
{
	return wg_create_kind(name, _os_workgroup_kind_base);
}

static struct { mach_port_t port; os_workgroup_t wg; } wg_ports[64];
static pthread_mutex_t wg_ports_lock = PTHREAD_MUTEX_INITIALIZER;

static os_workgroup_t wg_lookup_port(mach_port_t port)
{
	os_workgroup_t found = NULL;
	int i;

	pthread_mutex_lock(&wg_ports_lock);
	for (i = 0; i < 64; i++) {
		if (wg_ports[i].port == port && wg_ports[i].wg) {
			found = wg_ports[i].wg;
			break;
		}
	}
	pthread_mutex_unlock(&wg_ports_lock);
	return found;
}

static void wg_register_port(mach_port_t port, os_workgroup_t wg)
{
	int i;

	pthread_mutex_lock(&wg_ports_lock);
	for (i = 0; i < 64; i++) {
		if (!wg_ports[i].wg) {
			wg_ports[i].port = port;
			wg_ports[i].wg = wg;
			break;
		}
	}
	pthread_mutex_unlock(&wg_ports_lock);
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_create(const char *name, os_workgroup_attr_t attr)
{
	(void)attr;
	return wg_create_common(name);
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_create_with_workload_id(const char *name, os_workgroup_attr_t attr, uint64_t workload_id)
{
	(void)attr; (void)workload_id;
	return wg_create_common(name);
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_create_with_workload_id_and_port(const char *name, os_workgroup_attr_t attr, uint64_t workload_id, mach_port_t port)
{
	(void)attr; (void)workload_id;
	os_workgroup_t wg = wg_lookup_port(port);
	if (wg) return wg;
	EDEN_UNIMPL_LOG("libdispatch", os_workgroup_create_with_workload_id_and_port);
	wg = wg_create_common(name);
	if (wg) wg->kernel_backed = 1;
	return wg;
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_create_with_workload_id_and_workgroup(const char *name, os_workgroup_attr_t attr, uint64_t workload_id, os_workgroup_t parent)
{
	(void)attr; (void)workload_id; (void)parent;
	return wg_create_common(name);
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_create_with_port(const char *name, mach_port_t port)
{
	os_workgroup_t wg = wg_lookup_port(port);

	if (wg) return wg;
	/* New object from foreign port: not in registry; see create_with_workload_id_and_port */
	EDEN_UNIMPL_LOG("libdispatch", os_workgroup_create_with_port);
	errno = EINVAL;
	return NULL;
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_create_with_workgroup(const char *name, os_workgroup_t wg)
{
	(void)wg;
	return wg_create_common(name);
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_parallel_create(const char *name, os_workgroup_attr_t attr)
{
	os_workgroup_t wg = wg_create_kind(name, _os_workgroup_kind_parallel);

	(void)attr;
	if (wg) wg->parallel = 1;
	return wg;
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_interval_create(const char *name, os_workgroup_attr_t attr)
{
	(void)attr;
	return wg_create_kind(name, _os_workgroup_kind_interval);
}

__attribute__((visibility("default"))) os_workgroup_t
os_workgroup_interval_create_with_workload_id(const char *name, os_workgroup_attr_t attr, uint64_t workload_id)
{
	(void)attr; (void)workload_id;
	return wg_create_common(name);
}

__attribute__((visibility("default"))) int
os_workgroup_copy_port(os_workgroup_t wg, mach_port_t *mach_port_out)
{
	mach_port_t port = MACH_PORT_NULL;
	kern_return_t kr;

	if (!wg || !mach_port_out) return EINVAL;
	if (!wg->kernel_backed) return EINVAL;
	if (wg->port != MACH_PORT_NULL) {
		*mach_port_out = wg->port;
		return 0;
	}
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
	if (kr != KERN_SUCCESS) return ENOMEM;
	kr = mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
	if (kr != KERN_SUCCESS) {
		mach_port_deallocate(mach_task_self(), port);
		return ENOMEM;
	}
	wg->port = port;
	wg_register_port(port, wg);
	*mach_port_out = port;
	return 0;
}

struct wg_tls_entry {
	os_workgroup_t wg;
	uint64_t seq;
};

struct wg_tls {
	struct wg_tls_entry stack[WG_MAX_DEPTH];
	int depth;
};

static pthread_key_t wg_tls_key;
static pthread_once_t wg_tls_once = PTHREAD_ONCE_INIT;

static void
wg_tls_destroy(void *ptr)
{
	free(ptr);
}

static void
wg_tls_alloc(void)
{
	(void)pthread_key_create(&wg_tls_key, wg_tls_destroy);
}

static struct wg_tls *
wg_tls_get(void)
{
	struct wg_tls *tls;

	pthread_once(&wg_tls_once, wg_tls_alloc);
	tls = pthread_getspecific(wg_tls_key);
	if (!tls) {
		tls = calloc(1, sizeof(*tls));
		if (tls && pthread_setspecific(wg_tls_key, tls) != 0) {
			free(tls);
			tls = NULL;
		}
	}
	return tls;
}

__attribute__((visibility("default"))) int
os_workgroup_join(os_workgroup_t wg, os_workgroup_join_token_t token_out)
{
	struct wg_token_view *tv;
	struct wg_tls *tls;
	int i;

	if (!wg || !token_out) return EINVAL;
	if (wg->cancelled) return EINVAL;
	tls = wg_tls_get();
	if (!tls) return ENOMEM;
	if (tls->depth >= WG_MAX_DEPTH) return EALREADY;
	for (i = 0; i < tls->depth; i++) {
		if (tls->stack[i].wg == wg)
			return EALREADY;
	}
	tls->stack[tls->depth].wg = wg;
	tls->stack[tls->depth].seq = ++wg->seq;
	tls->depth++;
	__sync_fetch_and_add(&wg->members, 1);
	tv = (struct wg_token_view *)token_out;
	memset(tv, 0, sizeof(*tv));
	tv->sig = WG_TOKEN_SIG;
	tv->wg = wg;
	tv->seq = tls->stack[tls->depth - 1].seq;
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_join_self(os_workgroup_t wg, os_workgroup_join_token_t token_out)
{
	return os_workgroup_join(wg, token_out);
}

__attribute__((visibility("default"))) void
os_workgroup_leave(os_workgroup_t wg, os_workgroup_join_token_t token)
{
	struct wg_token_view *tv = (struct wg_token_view *)token;
	struct wg_tls *tls;
	int i;

	if (!wg || !token || tv->sig != WG_TOKEN_SIG || tv->wg != wg) {
		EDEN_UNIMPL_LOG("libdispatch", os_workgroup_leave_bad_token);
		return;
	}
	tls = wg_tls_get();
	for (i = tls ? tls->depth - 1 : -1; i >= 0; i--) {
		if (tls->stack[i].wg == wg && tls->stack[i].seq == tv->seq) {
			memmove(&tls->stack[i], &tls->stack[i + 1],
			    (tls->depth - i - 1) * sizeof(tls->stack[0]));
			tls->depth--;
			break;
		}
	}
	__sync_fetch_and_sub(&wg->members, 1);
}

__attribute__((visibility("default"))) void
os_workgroup_leave_self(os_workgroup_t wg, os_workgroup_join_token_t token)
{
	os_workgroup_leave(wg, token);
}

__attribute__((visibility("default"))) void
os_workgroup_cancel(os_workgroup_t wg)
{
	if (wg) wg->cancelled = 1;
}

__attribute__((visibility("default"))) int
os_workgroup_testcancel(os_workgroup_t wg)
{
	return wg ? wg->cancelled : 0;
}

__attribute__((visibility("default"))) int
os_workgroup_set_working_arena(os_workgroup_t wg, void *arena, uint32_t max_workers,
    void (*destructor)(void *))
{
	if (!wg) return EINVAL;
	if (wg->members > 0) return EBUSY;
	if (wg->arena && wg->arena_dtor) wg->arena_dtor(wg->arena);
	wg->arena = arena;
	wg->arena_max = max_workers;
	wg->arena_dtor = destructor;
	return 0;
}

__attribute__((visibility("default"))) void *
os_workgroup_get_working_arena(os_workgroup_t wg, uint32_t *index_out)
{
	struct wg_tls *tls;
	int i;

	if (!wg || !wg->arena) return NULL;
	tls = wg_tls_get();
	for (i = tls ? tls->depth - 1 : -1; i >= 0; i--) {
		if (tls->stack[i].wg == wg) {
			if (index_out) *index_out = (uint32_t)(tls->stack[i].seq - 1);
			return wg->arena;
		}
	}
	return NULL;
}

__attribute__((visibility("default"))) int
os_workgroup_max_parallel_threads(os_workgroup_t wg, void *attr)
{
	long n;

	(void)wg; (void)attr;
	n = sysconf(_SC_NPROCESSORS_ONLN);
	return n > 0 ? (int)n : 1;
}

__attribute__((visibility("default"))) int
os_workgroup_interval_start(os_workgroup_t wg, uint64_t start, uint64_t deadline,
    os_workgroup_interval_data_t data)
{
	(void)start; (void)data;
	if (!wg) return EINVAL;
	if (wg->interval_active) return EALREADY;
	wg->interval_active = 1;
	wg->interval_deadline = deadline;
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_interval_update(os_workgroup_t wg, uint64_t deadline, os_workgroup_interval_data_t data)
{
	(void)data;
	if (!wg || !wg->interval_active) return EINVAL;
	wg->interval_deadline = deadline;
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_interval_finish(os_workgroup_t wg, os_workgroup_interval_data_t data)
{
	(void)data;
	if (!wg || !wg->interval_active) return EINVAL;
	wg->interval_active = 0;
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_interval_copy_current_4AudioToolbox(os_workgroup_t wg, void *data_out)
{
	if (!wg) return EINVAL;
	if (data_out && wg->interval_active) {
		uint32_t *p = (uint32_t *)data_out;
		memset(data_out, 0, 60);
		p[0] = 0x52A74C4Du;
		memcpy((char *)data_out + 4, &wg->interval_deadline, sizeof(uint64_t));
	}
	return wg->interval_active ? 0 : EINVAL;
}

__attribute__((visibility("default"))) int
os_workgroup_attr_set_flags(os_workgroup_attr_t attr, uint32_t flags)
{
	if (!attr) return EINVAL;
	memcpy((char *)attr + 4, &flags, sizeof(flags));
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_attr_set_interval_type(os_workgroup_attr_t attr, uint32_t type)
{
	if (!attr) return EINVAL;
	memcpy((char *)attr + 8, &type, sizeof(type));
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_attr_set_telemetry_flavor(os_workgroup_attr_t attr, uint32_t flavor)
{
	if (!attr) return EINVAL;
	memcpy((char *)attr + 12, &flavor, sizeof(flavor));
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_interval_data_set_complexity(os_workgroup_interval_data_t data, uint64_t complexity)
{
	if (!data) return EINVAL;
	memcpy((char *)data + 4, &complexity, sizeof(complexity));
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_interval_data_set_flags(os_workgroup_interval_data_t data, uint32_t flags)
{
	if (!data) return EINVAL;
	memcpy((char *)data + 12, &flags, sizeof(flags));
	return 0;
}

__attribute__((visibility("default"))) int
os_workgroup_interval_data_set_telemetry(os_workgroup_interval_data_t data, uint32_t telemetry)
{
	if (!data) return EINVAL;
	memcpy((char *)data + 16, &telemetry, sizeof(telemetry));
	return 0;
}
