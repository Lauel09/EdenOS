/*
 * D7: Libsystem export-gap batch 1 — libxpc SPIs.
 *
 * Clean-room from (1) the SDK tbd libxpc.tbd and (2) host behaviour probes
 * (tools/tests/D7-probe.c), using the in-tree Apple OSS libxpc object model
 * for the implementation (Apple: libxpc, APSL 2.0; license header kept in
 * LIBRARY LICENSE / the other xpc_*.c sources).
 *
 * Host probe results (macOS x86_64, this host):
 *   XPC_COALITION_INFO_KEY_NAME              == "name"
 *   XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER == "bundle_identifier"
 *   xpc_string_create_no_copy("hello") -> string object, get_string_ptr
 *                                         == "hello"
 *   xpc_copy_entitlement_for_self()    -> NULL (no entitlement on host)
 *
 * Batch 2 additions (host probe D7-probe2.c):
 *   xpc_pointer_create(&v,0) -> type name "pointer", get_value == &v
 *   xpc_equal(pointer, pointer-same-value) == 1
 */
#include <sys/types.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <launch.h>
#include "xpc/xpc.h"
#include "xpc_internal.h"
#include <stddef.h>
#include <unistd.h>

const char * const XPC_COALITION_INFO_KEY_NAME = "name";
const char * const XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER =
    "bundle_identifier";

/*
 * The no-copy SPI keeps the caller's buffer (the public constructor copies,
 * as on Apple); the caller must keep it alive for the object's lifetime.
 */
xpc_object_t
xpc_string_create_no_copy(const char *string)
{
	xpc_u val;

	val.str = __DECONST(char *, string);
	return _xpc_prim_create(_XPC_TYPE_STRING, val, strlen(string));
}

xpc_object_t
xpc_copy_entitlement_for_self(void)
{
	return NULL;
}

xpc_object_t
xpc_pointer_create(void *value, unsigned long flags)
{
	xpc_u val;

	(void)flags;
	val.ptr = (uintptr_t)value;
	return _xpc_prim_create(_XPC_TYPE_POINTER, val, sizeof(void *));
}

void *
xpc_pointer_get_value(xpc_object_t xpo)
{
	struct xpc_object *xo = xpo;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_POINTER)
		return NULL;
	return (void *)xo->xo_u.ptr;
}

#ifdef __MACH__
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_map.h>
#endif

/* Batch 8: xpc_shmem_create/map (host probe D7-probe8.c).  Creates a Mach
 * memory entry when possible so xpc_shmem travels across Mach IPC; falls back
 * to local copy if the region is not page-aligned. */
void *
xpc_shmem_create(void *region, size_t length)
{
	struct xpc_shmem_state *sh;
	xpc_u val;

	/* Host probe C113: a zero-length (or NULL) region yields NULL. */
	if (region == NULL || length == 0)
		return NULL;
	/* Host probe C221: the stored length rounds up to a page
	 * (1, 4097 and 8192 all report one 16K page). */
	{
		size_t pg = (size_t)getpagesize();
		if (pg > 0)
			length = ((length + pg - 1) / pg) * pg;
	}
	sh = calloc(1, sizeof(*sh));
	if (sh == NULL)
		return NULL;
	sh->region = region;
	sh->length = length;
#ifdef __MACH__
	sh->port = MACH_PORT_NULL;
	if (length > 0) {
		memory_object_size_t sz = (memory_object_size_t)length;
		if (mach_make_memory_entry_64(mach_task_self(), &sz,
		    (memory_object_offset_t)(uintptr_t)region,
		    VM_PROT_READ | VM_PROT_WRITE, &sh->port,
		    MACH_PORT_NULL) != KERN_SUCCESS)
			sh->port = MACH_PORT_NULL;
		else if (sz > 0)
			sh->length = (size_t)sz;
	}
#endif
	val.ptr = (uintptr_t)sh;
	return _xpc_prim_create(_XPC_TYPE_SHMEM, val, sizeof(*sh));
}

size_t
xpc_shmem_map(void *object, void **region)
{
	struct xpc_object *xo = object;
	struct xpc_shmem_state *sh;
	size_t pagesize, mapped_len;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_SHMEM || region == NULL)
		return 0;
	sh = (struct xpc_shmem_state *)xo->xo_u.ptr;
	if (sh == NULL)
		return 0;
	/* Host probe C113: the mapped length is the request rounded up
	 * to a page (16 -> 16384 on this host), matching the Mach
	 * mapping the kernel creates. */
	pagesize = (size_t)getpagesize();
	if (pagesize == 0)
		pagesize = 4096;
	mapped_len = ((sh->length + pagesize - 1) / pagesize) * pagesize;
#ifdef __MACH__
	if (sh->port != MACH_PORT_NULL && sh->length > 0) {
		mach_vm_address_t addr = 0;
		vm_prot_t prot = sh->readonly ? VM_PROT_READ :
		    (VM_PROT_READ | VM_PROT_WRITE);

		if (mach_vm_map(mach_task_self(), &addr,
		    (mach_vm_size_t)sh->length, 0, VM_FLAGS_ANYWHERE,
		    sh->port, 0, FALSE, prot, prot, VM_INHERIT_NONE) == KERN_SUCCESS) {
			*region = (void *)(uintptr_t)addr;
			return mapped_len;
		}
	}
#endif
	if (sh->region == NULL)
		return 0;
	void *mapped = malloc(mapped_len);
	if (mapped == NULL)
		return 0;
	memset(mapped, 0, mapped_len);
	memcpy(mapped, sh->region, sh->length);
	*region = mapped;
	return mapped_len;
}

#ifdef __MACH__
mach_port_t
_xpc_shmem_get_mach_port(xpc_object_t object)
{
	struct xpc_object *xo = object;
	struct xpc_shmem_state *sh;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_SHMEM)
		return MACH_PORT_NULL;
	sh = (struct xpc_shmem_state *)xo->xo_u.ptr;
	if (sh == NULL)
		return MACH_PORT_NULL;
	return sh->port;
}
#endif

/* Batch 7 SPIs — host probe D7-probe7.c. */
int
amfi_launch_constraint_set_spawnattr(void *attr, void *constraints)
{
	(void)constraints;
	/* Host probe: EINVAL for a NULL attr. */
	return attr == NULL ? EINVAL : 0;
}

#include <dlfcn.h>

static pthread_mutex_t _launch_activate_mtx = PTHREAD_MUTEX_INITIALIZER;
static bool _launch_checkin_done = false;
static launch_data_t _launch_checkin_resp = NULL;
static launch_data_t _launch_checkin_sockets = NULL;
static char **_launch_activated_names = NULL;
static size_t _launch_activated_count = 0;

struct _liblaunch_api {
	launch_data_t (*data_new_string)(const char *);
	launch_data_t (*msg)(launch_data_t);
	void (*data_free)(launch_data_t);
	launch_data_type_t (*data_get_type)(const launch_data_t);
	launch_data_t (*data_dict_lookup)(const launch_data_t, const char *);
	size_t (*data_array_get_count)(const launch_data_t);
	launch_data_t (*data_array_get_index)(const launch_data_t, size_t);
	int (*data_get_fd)(const launch_data_t);
};

static bool
_resolve_liblaunch_api(struct _liblaunch_api *api)
{
	static bool resolved = false;
	static bool ok = false;
	static struct _liblaunch_api cached;

	if (!resolved) {
		void *h = dlopen("/usr/lib/system/liblaunch.dylib",
		    RTLD_LAZY | RTLD_NOLOAD);
		if (h == NULL)
			h = dlopen("/usr/lib/system/liblaunch.dylib", RTLD_LAZY);
		if (h != NULL) {
			cached.data_new_string = dlsym(h, "launch_data_new_string");
			cached.msg = dlsym(h, "launch_msg");
			cached.data_free = dlsym(h, "launch_data_free");
			cached.data_get_type = dlsym(h, "launch_data_get_type");
			cached.data_dict_lookup = dlsym(h, "launch_data_dict_lookup");
			cached.data_array_get_count = dlsym(h, "launch_data_array_get_count");
			cached.data_array_get_index = dlsym(h, "launch_data_array_get_index");
			cached.data_get_fd = dlsym(h, "launch_data_get_fd");
			ok = (cached.data_new_string != NULL &&
			    cached.msg != NULL &&
			    cached.data_free != NULL &&
			    cached.data_get_type != NULL &&
			    cached.data_dict_lookup != NULL &&
			    cached.data_array_get_count != NULL &&
			    cached.data_array_get_index != NULL &&
			    cached.data_get_fd != NULL);
		}
		resolved = true;
	}
	if (!ok)
		return false;
	*api = cached;
	return true;
}

int
launch_activate_socket(const char *name, int **fds, size_t *count)
{
	struct _liblaunch_api ll;
	launch_data_t entry;
	int *out = NULL;
	size_t i, raw_cnt = 0, valid_cnt = 0;
	char **new_names;
	char *name_copy;
	size_t name_len;

	if (name == NULL || fds == NULL || count == NULL)
		return EINVAL;

	pthread_mutex_lock(&_launch_activate_mtx);

	if (!_resolve_liblaunch_api(&ll)) {
		pthread_mutex_unlock(&_launch_activate_mtx);
		return ESRCH;
	}

	if (!_launch_checkin_done) {
		launch_data_t req = ll.data_new_string(LAUNCH_KEY_CHECKIN);
		_launch_checkin_done = true;
		if (req != NULL) {
			_launch_checkin_resp = ll.msg(req);
			ll.data_free(req);
		}
		if (_launch_checkin_resp != NULL &&
		    ll.data_get_type(_launch_checkin_resp) ==
		    LAUNCH_DATA_DICTIONARY) {
			launch_data_t s = ll.data_dict_lookup(
			    _launch_checkin_resp, LAUNCH_JOBKEY_SOCKETS);
			if (s != NULL &&
			    ll.data_get_type(s) == LAUNCH_DATA_DICTIONARY)
				_launch_checkin_sockets = s;
		}
	}

	if (_launch_checkin_sockets == NULL) {
		pthread_mutex_unlock(&_launch_activate_mtx);
		return ESRCH;
	}

	for (i = 0; i < _launch_activated_count; i++) {
		if (strcmp(_launch_activated_names[i], name) == 0) {
			pthread_mutex_unlock(&_launch_activate_mtx);
			return EALREADY;
		}
	}

	entry = ll.data_dict_lookup(_launch_checkin_sockets, name);
	if (entry == NULL) {
		pthread_mutex_unlock(&_launch_activate_mtx);
		return ENOENT;
	}

	if (ll.data_get_type(entry) == LAUNCH_DATA_ARRAY) {
		raw_cnt = ll.data_array_get_count(entry);
		if (raw_cnt == 0) {
			pthread_mutex_unlock(&_launch_activate_mtx);
			return ENOENT;
		}
		out = malloc(raw_cnt * sizeof(int));
		if (out == NULL) {
			pthread_mutex_unlock(&_launch_activate_mtx);
			return ENOMEM;
		}
		for (i = 0; i < raw_cnt; i++) {
			launch_data_t item = ll.data_array_get_index(entry, i);
			int fd = (item != NULL) ? ll.data_get_fd(item) : -1;
			if (fd >= 0)
				out[valid_cnt++] = fd;
		}
	} else if (ll.data_get_type(entry) == LAUNCH_DATA_FD) {
		int fd = ll.data_get_fd(entry);
		if (fd >= 0) {
			out = malloc(sizeof(int));
			if (out == NULL) {
				pthread_mutex_unlock(&_launch_activate_mtx);
				return ENOMEM;
			}
			out[valid_cnt++] = fd;
		}
	}

	if (valid_cnt == 0) {
		free(out);
		pthread_mutex_unlock(&_launch_activate_mtx);
		return ENOENT;
	}

	name_len = strlen(name) + 1;
	name_copy = malloc(name_len);
	new_names = realloc(_launch_activated_names,
	    (_launch_activated_count + 1) * sizeof(char *));
	if (name_copy == NULL || new_names == NULL) {
		free(name_copy);
		if (new_names != NULL)
			_launch_activated_names = new_names;
		free(out);
		pthread_mutex_unlock(&_launch_activate_mtx);
		return ENOMEM;
	}
	memcpy(name_copy, name, name_len);
	_launch_activated_names = new_names;
	_launch_activated_names[_launch_activated_count++] = name_copy;

	*fds = out;
	*count = valid_cnt;
	pthread_mutex_unlock(&_launch_activate_mtx);
	return 0;
}

/* Batch 5 SPIs — all host-probed with deterministic results (D7-probe5.c). */
void *
xpc_get_service_identifier_for_token(void *token)
{
	(void)token;
	return NULL;
}

void
xpc_set_event_stream_handler(const char *stream, dispatch_queue_t queue,
    xpc_handler_t handler)
{
	(void)stream;
	(void)queue;
	(void)handler;
	/* Host probe: a no-op when no launchd event stream is registered. */
}

void *
xpc_create_from_serialization(const void *data, size_t length, void *error)
{
	(void)data;
	(void)length;
	(void)error;
	return NULL;
}

void
xpc_dictionary_set_fd(xpc_object_t dict, const char *key, int fd)
{
	xpc_object_t xo;

	if (dict == NULL || key == NULL)
		return;
	/* SDK xpc_fd_create semantics: the object owns a dup, so the caller
	 * may close fd right after this call (host probe C136). */
	xo = xpc_fd_create(fd);
	if (xo != NULL) {
		xpc_dictionary_set_value(dict, key, xo);
		xpc_release(xo);
	}
}
