// SPDX-License-Identifier: MPL-2.0
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdarg.h>
#include <unistd.h>
#include <errno.h>
#include <xpc/xpc.h>
#include <xpc/launchd.h>
#include "launch.h"
#include "core.h"
#include "log.h"

static void
b14_console_log(const char *fmt, ...)
{
	static int fd = -2;
	char buf[1024];
	va_list ap;
	int n;

	if (fd == -2)
		fd = open("/dev/console", O_WRONLY);
	if (fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0) {
		if ((size_t)n >= sizeof(buf))
			n = sizeof(buf) - 1;
		(void)write(fd, buf, n);
	}
}

/* Unconditional console note, used by B14 tracing (see /tmp/B14-trace). */
void
b14_console_note(const char *fmt, ...)
{
	static int fd = -2;
	char buf[1024];
	va_list ap;
	int n;

	if (fd == -2)
		fd = open("/dev/console", O_WRONLY);
	if (fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0) {
		if ((size_t)n >= sizeof(buf))
			n = sizeof(buf) - 1;
		(void)write(fd, buf, n);
	}
}

bool
b14_trace_enabled(void)
{
	return access("/tmp/B14-trace", F_OK) == 0;
}

/* Console diagnostics for B14 parity work; enabled by /tmp/B14-trace. */
void
b14_diag(const char *fmt, ...)
{
	static int fd = -2;
	char buf[1024];
	va_list ap;
	int n;

	if (!b14_trace_enabled())
		return;
	if (fd == -2)
		fd = open("/dev/console", O_WRONLY);
	if (fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0) {
		if ((size_t)n >= sizeof(buf))
			n = sizeof(buf) - 1;
		(void)write(fd, buf, n);
	}
}

/* Request dump for B14 tracing; only when EDEN_XPC_PIPE_DEBUG=1. */
static void
b14_log_obj(xpc_object_t obj, int depth, const char *key)
{
	const char *env = getenv("EDEN_XPC_PIPE_DEBUG");
	char *desc;

	(void)depth;
	(void)key;
	if (env == NULL || strcmp(env, "1") != 0)
		return;
	desc = xpc_copy_description(obj);
	if (desc != NULL) {
		b14_console_log("B14OBJ %s\n", desc);
		free(desc);
	}
}

/* B14 front-end state: overridden labels (launchctl enable/disable) and the
 * plist each job was bootstrapped from (shown by "launchctl print"). */
static xpc_object_t b14_disabled;
static xpc_object_t b14_paths;

static void
b14_state_init(void)
{
	if (b14_disabled == NULL)
		b14_disabled = xpc_dictionary_create(NULL, NULL, 0);
	if (b14_paths == NULL)
		b14_paths = xpc_dictionary_create(NULL, NULL, 0);
}

static void
b14_set_disabled(const char *label, bool disabled)
{
	b14_state_init();
	xpc_dictionary_set_bool(b14_disabled, label, disabled);
}

static void
b14_set_path(const char *label, const char *path)
{
	b14_state_init();
	if (label != NULL && path != NULL)
		xpc_dictionary_set_string(b14_paths, label, path);
}

static const char *
b14_label_path(const char *label)
{
	b14_state_init();
	return label ? xpc_dictionary_get_string(b14_paths, label) : NULL;
}

static xpc_object_t
b14_plist_load(const char *path)
{
	struct stat st;
	xpc_object_t plist;
	uint8_t *buf;
	ssize_t n;
	int fd;

	fd = open(path, O_RDONLY);
	if (fd < 0)
		return NULL;
	if (fstat(fd, &st) != 0 || st.st_size <= 0 || st.st_size > (1 << 20)) {
		close(fd);
		return NULL;
	}
	buf = malloc((size_t)st.st_size);
	if (buf == NULL) {
		close(fd);
		return NULL;
	}
	n = read(fd, buf, (size_t)st.st_size);
	close(fd);
	if (n != st.st_size) {
		free(buf);
		return NULL;
	}
	plist = xpc_create_from_plist(buf, (size_t)n);
	free(buf);
	return plist;
}

/* launch_data_t -> xpc_object_t (recursive).  Mirrors the launch_data type
 * tree into an XPC tree so job_export() results can be shipped back to
 * launchctl over the XPC pipe. */
static void
b14_ld_dict_to_xpc(launch_data_t v, const char *k, void *ctx);

static xpc_object_t
b14_ld_to_xpc(launch_data_t ld);

static void
b14_ld_dict_to_xpc(launch_data_t v, const char *k, void *ctx)
{
	xpc_object_t d = ctx;
	xpc_object_t xv = b14_ld_to_xpc(v);
	if (xv != NULL)
		xpc_dictionary_set_value(d, k, xv);
}

static xpc_object_t
b14_ld_to_xpc(launch_data_t ld)
{
	if (ld == NULL)
		return NULL;
	switch (launch_data_get_type(ld)) {
	case LAUNCH_DATA_DICTIONARY: {
		xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
		if (d != NULL)
			launch_data_dict_iterate(ld, b14_ld_dict_to_xpc, d);
		return d;
	}
	case LAUNCH_DATA_ARRAY: {
		xpc_object_t a = xpc_array_create(NULL, 0);
		size_t cnt = launch_data_array_get_count(ld), i;
		for (i = 0; i < cnt; i++)
			xpc_array_append_value(a, b14_ld_to_xpc(launch_data_array_get_index(ld, i)));
		return a;
	}
	case LAUNCH_DATA_STRING:
		return xpc_string_create(launch_data_get_string(ld));
	case LAUNCH_DATA_INTEGER:
		return xpc_int64_create(launch_data_get_integer(ld));
	case LAUNCH_DATA_BOOL:
		return xpc_bool_create(launch_data_get_bool(ld));
	case LAUNCH_DATA_REAL:
		return xpc_double_create(launch_data_get_real(ld));
	case LAUNCH_DATA_OPAQUE:
		return xpc_data_create(launch_data_get_opaque(ld), launch_data_get_opaque_size(ld));
	default:
		return NULL;
	}
}

static launch_data_t
b14_xpc_to_ld(xpc_object_t obj)
{
	if (obj == NULL)
		return NULL;
	xpc_type_t type = xpc_get_type(obj);
	if (type == XPC_TYPE_DICTIONARY) {
		launch_data_t dict = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
		if (dict == NULL)
			return NULL;
		xpc_dictionary_apply(obj, ^bool(const char *key, xpc_object_t value) {
			launch_data_t child = b14_xpc_to_ld(value);
			if (child != NULL) {
				launch_data_dict_insert(dict, child, key);
			}
			return true;
		});
		return dict;
	} else if (type == XPC_TYPE_ARRAY) {
		launch_data_t array = launch_data_alloc(LAUNCH_DATA_ARRAY);
		if (array == NULL)
			return NULL;
		size_t count = xpc_array_get_count(obj);
		for (size_t i = 0; i < count; i++) {
			launch_data_t child = b14_xpc_to_ld(xpc_array_get_value(obj, i));
			if (child != NULL) {
				launch_data_array_set_index(array, child, i);
			}
		}
		return array;
	} else if (type == XPC_TYPE_STRING) {
		return launch_data_new_string(xpc_string_get_string_ptr(obj));
	} else if (type == XPC_TYPE_INT64) {
		return launch_data_new_integer(xpc_int64_get_value(obj));
	} else if (type == XPC_TYPE_UINT64) {
		return launch_data_new_integer((int64_t)xpc_uint64_get_value(obj));
	} else if (type == XPC_TYPE_BOOL) {
		return launch_data_new_bool(xpc_bool_get_value(obj));
	} else if (type == XPC_TYPE_DATA) {
		return launch_data_new_opaque(xpc_data_get_bytes_ptr(obj), xpc_data_get_length(obj));
	} else if (type == XPC_TYPE_DOUBLE) {
		return launch_data_new_integer((int64_t)xpc_double_get_value(obj));
	}
	return NULL;
}

static const char * const b14_cmds[] = {
	LAUNCH_KEY_SUBMITJOB,
	LAUNCH_KEY_REMOVEJOB,
	LAUNCH_KEY_STARTJOB,
	LAUNCH_KEY_STOPJOB,
	LAUNCH_KEY_GETJOB,
	LAUNCH_KEY_GETJOBS,
	NULL
};

/* Modern launchctl protocol: the private libxpc pipe carries a dictionary
 * whose "routine" key (injected by libxpc) selects the operation.  The
 * numbers below come from launchctl's call sites (out/B14/lc.dis in the
 * lane notes): 0x33c print domain, 0x2c4 print service, 0x32f list. */
#define B14_ROUTINE_PRINT_DOMAIN   0x33c
#define B14_ROUTINE_PRINT_SERVICE  0x2c4
#define B14_ROUTINE_LIST           0x32f
#define B14_ROUTINE_KICKSTART      0x2be
#define B14_ROUTINE_BOOTSTRAP      0x320
#define B14_ROUTINE_BOOTOUT        0x321
#define B14_ROUTINE_ENABLE         0x328
#define B14_ROUTINE_DISABLE        0x329
#define B14_ROUTINE_SPAWN_XPC_SERVICE 0x340

static uint64_t
b14_request_routine(xpc_object_t request)
{
	xpc_object_t r = xpc_dictionary_get_value(request, "routine");
	xpc_type_t t = r ? xpc_get_type(r) : NULL;

	if (t == XPC_TYPE_UINT64)
		return xpc_uint64_get_value(r);
	if (t == XPC_TYPE_INT64)
		return (uint64_t)xpc_int64_get_value(r);
	return 0;
}

static const char *
b14_domain_name(uint64_t type, uint64_t handle, char *tmp, size_t tmpsz)
{
	switch (type) {
	case 2:
		snprintf(tmp, tmpsz, "user/%llu", (unsigned long long)handle);
		return tmp;
	case 3:
		snprintf(tmp, tmpsz, "login/%llu", (unsigned long long)handle);
		return tmp;
	case 5:
		snprintf(tmp, tmpsz, "pid/%llu", (unsigned long long)handle);
		return tmp;
	case 8:
		snprintf(tmp, tmpsz, "gui/%llu", (unsigned long long)handle);
		return tmp;
	case 1:
	default:
		return "system";
	}
}

/* Fill the client's shared-memory print buffer. Returns bytes written. */
static size_t
b14_write_shmem(xpc_object_t request, const char *text, size_t len)
{
	xpc_object_t sh = xpc_dictionary_get_value(request, "shmem");
	void *region = NULL;
	size_t cap;

	if (sh == NULL || xpc_get_type(sh) != XPC_TYPE_SHMEM)
		return 0;
	cap = xpc_shmem_map(sh, &region);
	if (region == NULL || cap == 0)
		return 0;
	if (len > cap)
		len = cap;
	memcpy(region, text, len);
	return len;
}

/* "launchctl print-disabled": overridden labels and their state. */
static size_t
b14_print_disabled(char *buf, size_t cap)
{
	__block size_t off = 0;

	b14_state_init();
	xpc_dictionary_apply(b14_disabled, ^bool(const char *label, xpc_object_t v) {
		int n;

		if (off >= cap)
			return false;
		n = snprintf(buf + off, cap - off, "\t\t\"%s\" => %s\n", label,
		    xpc_bool_get_value(v) ? "disabled" : "enabled");
		if (n > 0)
			off += ((size_t)n < cap - off) ? (size_t)n : cap - off;
		return true;
	});
	return off;
}

static jobmgr_t
b14_resolve_domain(uint64_t type, uint64_t handle, bool create)
{
	if (type == 8) {
		return jobmgr_b14_find_gui_domain((uid_t)handle, create);
	}
	return root_jobmgr;
}

static int
b14_bootstrap(xpc_object_t request)
{
	uint64_t type = xpc_dictionary_get_uint64(request, "type");
	uint64_t handle = xpc_dictionary_get_uint64(request, "handle");
	xpc_object_t paths = xpc_dictionary_get_value(request, "paths");
	bool enable = xpc_dictionary_get_bool(request, "enable");
	jobmgr_t jm = b14_resolve_domain(type, handle, true);
	uid_t target_uid = (type == 8) ? (uid_t)handle : 0;
	char labelbuf[512];
	int err = 0;

	if (jm == NULL)
		return ENOMEM;

	if (b14_trace_enabled()) {
		char *desc = xpc_copy_description(request);

		b14_console_log("B14BOOT req=%s\n", desc ? desc : "(null)");
		free(desc);
	}
	if (paths == NULL || xpc_get_type(paths) != XPC_TYPE_ARRAY)
		return EINVAL;
	size_t count = xpc_array_get_count(paths);
	if (count == 0)
		return EINVAL;
	for (size_t i = 0; i < count; i++) {
		xpc_object_t el = xpc_array_get_value(paths, i);
		bool isstr = el != NULL && xpc_get_type(el) == XPC_TYPE_STRING;
		const char *path = isstr ? xpc_string_get_string_ptr(el) : NULL;
		xpc_object_t plist;
		const char *label;
		launch_data_t ld;

		if (b14_trace_enabled()) {
			unsigned char head[8] = {0};
			size_t hlen = isstr ? xpc_string_get_length(el) : 0;

			if (path != NULL)
				memcpy(head, path, hlen < sizeof(head) ? hlen : sizeof(head));
			b14_console_log("B14BOOT[%zu] el=%p str=%d len=%zu bytes=%02x%02x%02x%02x%02x%02x%02x%02x\n",
			    i, (void *)el, isstr, hlen, head[0], head[1], head[2], head[3],
			    head[4], head[5], head[6], head[7]);
		}
		if (path == NULL) {
			err = EINVAL;
			break;
		}
		plist = b14_plist_load(path);
		if (plist == NULL || xpc_get_type(plist) != XPC_TYPE_DICTIONARY) {
			if (plist != NULL)
				xpc_release(plist);
			if (b14_trace_enabled())
				b14_console_log("B14BOOT plist failed: %s errno=%d\n", path, errno);
			err = EIO;
			break;
		}
		label = xpc_dictionary_get_string(plist, "Label");
		if (label == NULL) {
			xpc_release(plist);
			if (b14_trace_enabled())
				b14_console_log("B14BOOT no Label: %s\n", path);
			err = EIO;
			break;
		}
		strlcpy(labelbuf, label, sizeof(labelbuf));
		if (enable)
			b14_set_disabled(labelbuf, false);
		if (job_find(jm, labelbuf) != NULL) {
			xpc_release(plist);
			if (b14_trace_enabled())
				b14_console_log("B14BOOT exists: %s\n", labelbuf);
			err = EIO;
			break;
		}
		ld = b14_xpc_to_ld(plist);
		xpc_release(plist);
		if (ld == NULL) {
			if (b14_trace_enabled())
				b14_console_log("B14BOOT convert failed: %s\n", labelbuf);
			err = EIO;
			break;
		}
		b14_set_path(labelbuf, path);
		{
			job_t nj = job_import_in_domain(jm, ld, target_uid);

			b14_diag("B14BOOT imported j=%p jm=%p root=%p pid=%d\n",
			    nj, job_b14_mgr(nj), root_jobmgr, getpid());
			if (nj == NULL) {
				if (b14_trace_enabled())
					b14_console_log("B14BOOT import failed: %s errno=%d\n", labelbuf, errno);
				err = errno != 0 ? errno : EIO;
			}
		}
		launch_data_free(ld);
		if (err != 0)
			break;
	}
	return err;
}

static int
b14_bootout(xpc_object_t request)
{
	uint64_t type = xpc_dictionary_get_uint64(request, "type");
	uint64_t handle = xpc_dictionary_get_uint64(request, "handle");
	const char *name = xpc_dictionary_get_string(request, "name");
	xpc_object_t paths = xpc_dictionary_get_value(request, "paths");
	xpc_object_t disablev = xpc_dictionary_get_value(request, "disable");
	bool has_paths = (paths != NULL && xpc_get_type(paths) == XPC_TYPE_ARRAY &&
	    xpc_array_get_count(paths) > 0);
	char labelbuf[512];
	const char *label = name;
	jobmgr_t jm;
	job_t j = NULL;

	/* Whole-domain teardown for gui/<uid> when neither name nor paths is given. */
	if (type == 8 && name == NULL && !has_paths) {
		return jobmgr_b14_bootout_gui_domain((uid_t)handle);
	}

	jm = b14_resolve_domain(type, handle, false);
	if (jm == NULL) {
		return 113;
	}

	labelbuf[0] = '\0';
	if (name != NULL) {
		j = job_find(jm, name);
	} else if (has_paths) {
		const char *path = xpc_array_get_string(paths, 0);
		xpc_object_t plist = path ? b14_plist_load(path) : NULL;

		if (plist != NULL) {
			const char *plabel = xpc_dictionary_get_string(plist, "Label");

			if (plabel != NULL) {
				strlcpy(labelbuf, plabel, sizeof(labelbuf));
				label = labelbuf;
				j = job_find(jm, label);
			}
			xpc_release(plist);
		}
	}
	if (j == NULL)
		return 113;
	if (disablev != NULL && xpc_bool_get_value(disablev) && label != NULL)
		b14_set_disabled(label, true);
	return jobmgr_b14_bootout_job(jm, j);
}

static int
b14_kickstart(xpc_object_t request)
{
	uint64_t type = xpc_dictionary_get_uint64(request, "type");
	uint64_t handle = xpc_dictionary_get_uint64(request, "handle");
	const char *name = xpc_dictionary_get_string(request, "name");
	bool kill = xpc_dictionary_get_bool(request, "kill");
	jobmgr_t jm = b14_resolve_domain(type, handle, false);
	job_t j = (jm && name) ? job_find(jm, name) : NULL;

	if (j == NULL)
		return 113;
	job_b14_kickstart(j, kill);
	return 0;
}

static int
b14_set_enabled(xpc_object_t request, bool disabled)
{
	xpc_object_t names = xpc_dictionary_get_value(request, "names");

	if (names == NULL || xpc_get_type(names) != XPC_TYPE_ARRAY)
		return EINVAL;
	for (size_t i = 0; i < xpc_array_get_count(names); i++) {
		const char *label = xpc_array_get_string(names, i);

		if (label != NULL)
			b14_set_disabled(label, disabled);
	}
	return 0;
}

static bool
b14_handle_routine(uint64_t routine, xpc_object_t request, xpc_object_t reply)
{
	uint64_t type = xpc_dictionary_get_uint64(request, "type");
	uint64_t handle = xpc_dictionary_get_uint64(request, "handle");
	const char *name = xpc_dictionary_get_string(request, "name");
	char domname[64];
	const char *dom;
	size_t len;

	dom = b14_domain_name(type, handle, domname, sizeof(domname));

	switch (routine) {
	case B14_ROUTINE_PRINT_DOMAIN: {
		bool disabled = xpc_dictionary_get_bool(request, "disabled");
		jobmgr_t jm = disabled ? root_jobmgr : b14_resolve_domain(type, handle, false);
		char *text;

		if (!disabled && type == 8 && jm == NULL) {
			xpc_dictionary_set_int64(reply, "error", 113);
			return true;
		}
		text = calloc(1, 1 << 20);
		if (text == NULL) {
			xpc_dictionary_set_int64(reply, "error", ENOMEM);
			return true;
		}
		if (disabled)
			len = b14_print_disabled(text, 1 << 20);
		else
			len = jobmgr_b14_print_domain(jm, dom, type, handle, text, 1 << 20);
		if (xpc_dictionary_get_value(request, "shmem") != NULL) {
			len = b14_write_shmem(request, text, len);
		} else {
			xpc_dictionary_set_string(reply, "output", text);
		}
		free(text);
		xpc_dictionary_set_int64(reply, "error", 0);
		xpc_dictionary_set_uint64(reply, "bytes-written", (uint64_t)len);
		return true;
	}
	case B14_ROUTINE_PRINT_SERVICE: {
		jobmgr_t jm = b14_resolve_domain(type, handle, false);
		char *text = calloc(1, 1 << 20);
		job_t j = (jm && name) ? job_find(jm, name) : NULL;

		if (j == NULL) {
			free(text);
			xpc_dictionary_set_int64(reply, "error", 113);
			return true;
		}
		if (text == NULL) {
			xpc_dictionary_set_int64(reply, "error", ENOMEM);
			return true;
		}
		len = job_b14_print(j, dom, b14_label_path(name),
		    type == 1 ? "LaunchDaemon" : "LaunchAgent", text, 1 << 20);
		if (xpc_dictionary_get_value(request, "shmem") != NULL) {
			len = b14_write_shmem(request, text, len);
		} else {
			xpc_dictionary_set_string(reply, "output", text);
		}
		free(text);
		xpc_dictionary_set_int64(reply, "error", 0);
		xpc_dictionary_set_uint64(reply, "bytes-written", (uint64_t)len);
		return true;
	}
	case B14_ROUTINE_LIST: {
		jobmgr_t jm = b14_resolve_domain(type, handle, false);
		jobmgr_b14_check(jm ? jm : root_jobmgr, name);
		jobmgr_b14_list(jm ? jm : root_jobmgr, name, reply);
		return true;
	}
	case B14_ROUTINE_KICKSTART:
		xpc_dictionary_set_int64(reply, "error", b14_kickstart(request));
		return true;
	case B14_ROUTINE_BOOTSTRAP:
		xpc_dictionary_set_int64(reply, "error", b14_bootstrap(request));
		return true;
	case B14_ROUTINE_BOOTOUT:
		xpc_dictionary_set_int64(reply, "error", b14_bootout(request));
		return true;
	case B14_ROUTINE_ENABLE:
	case B14_ROUTINE_DISABLE:
		xpc_dictionary_set_int64(reply, "error",
		    b14_set_enabled(request, routine == B14_ROUTINE_DISABLE));
		return true;
	case B14_ROUTINE_SPAWN_XPC_SERVICE: {
		const char *service = xpc_dictionary_get_string(request, "service");
		const char *executable = xpc_dictionary_get_string(request, "executable");
		int err = 0;

		if (service == NULL || service[0] == '\0' ||
		    executable == NULL || executable[0] == '\0') {
			xpc_dictionary_set_int64(reply, "error", EINVAL);
			return true;
		}
		if (access(executable, X_OK) != 0) {
			xpc_dictionary_set_int64(reply, "error", errno != 0 ? errno : ENOENT);
			return true;
		}

		job_t j = job_find(NULL, service);
		if (j == NULL) {
			launch_data_t ld = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
			launch_data_t argv = launch_data_alloc(LAUNCH_DATA_ARRAY);
			launch_data_t mach_svcs = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
			launch_data_t env = launch_data_alloc(LAUNCH_DATA_DICTIONARY);

			if (ld == NULL || argv == NULL || mach_svcs == NULL || env == NULL) {
				if (ld) launch_data_free(ld);
				if (argv) launch_data_free(argv);
				if (mach_svcs) launch_data_free(mach_svcs);
				if (env) launch_data_free(env);
				xpc_dictionary_set_int64(reply, "error", ENOMEM);
				return true;
			}

			launch_data_array_set_index(argv, launch_data_new_string(executable), 0);
			launch_data_dict_insert(mach_svcs, launch_data_new_bool(true), service);
			launch_data_dict_insert(env, launch_data_new_string(service), "EDEN_XPC_SERVICE_NAME");
			launch_data_dict_insert(env, launch_data_new_string(service), "XPC_SERVICE_NAME");

			launch_data_dict_insert(ld, launch_data_new_string(service), LAUNCH_JOBKEY_LABEL);
			launch_data_dict_insert(ld, launch_data_new_string(executable), LAUNCH_JOBKEY_PROGRAM);
			launch_data_dict_insert(ld, argv, LAUNCH_JOBKEY_PROGRAMARGUMENTS);
			launch_data_dict_insert(ld, mach_svcs, LAUNCH_JOBKEY_MACHSERVICES);
			launch_data_dict_insert(ld, env, LAUNCH_JOBKEY_ENVIRONMENTVARIABLES);

			j = job_import(ld);
			launch_data_free(ld);
			if (j == NULL)
				err = errno != 0 ? errno : EIO;
		}
		if (j != NULL && err == 0) {
			if (job_dispatch(j, true) == NULL)
				err = errno != 0 ? errno : EIO;
		}
		b14_console_log("B14SPAWN_XPC service=%s exec=%s err=%d\n", service, executable, err);
		xpc_dictionary_set_int64(reply, "error", (int64_t)err);
		return true;
	}
	default:
		return false;
	}
}

bool
eden_launchd_pipe_demux(mach_port_t port, xpc_object_t request, xpc_object_t *reply)
{
	(void)port;
	audit_token_t token;
	memset(&token, 0, sizeof(token));
	xpc_dictionary_get_audit_token(request, &token);
	b14_console_log( "B14PIPE client pid=%u uid=%u gid=%u msg:\n", token.val[5], token.val[1], token.val[2]);
	b14_log_obj(request, 1, NULL);

	xpc_object_t r = xpc_dictionary_create_reply(request);
	if (r == NULL)
		return false;

	uint64_t routine = b14_request_routine(request);
	if (b14_trace_enabled())
		b14_console_log("B14ROUTINE %llu\n", (unsigned long long)routine);
	if (routine != 0 && b14_handle_routine(routine, request, r)) {
		*reply = r;
		return true;
	}

	int err = ENOSYS;
	bool found = false;
	__block const char *cmd = NULL;
	__block xpc_object_t value = NULL;

	xpc_dictionary_apply(request, ^bool(const char *k, xpc_object_t v) {
		for (size_t i = 0; b14_cmds[i]; i++) {
			if (strcmp(k, b14_cmds[i]) == 0) {
				cmd = k;
				value = v;
				return false;
			}
		}
		return true;
	});

	if (cmd != NULL) {
		found = true;
		if (strcmp(cmd, LAUNCH_KEY_GETJOB) == 0) {
			const char *label = NULL;
			if (xpc_get_type(value) == XPC_TYPE_STRING)
				label = xpc_string_get_string_ptr(value);
			if (label != NULL) {
				job_t j = job_find(NULL, label);
				if (j != NULL) {
					launch_data_t ld = job_export(j);
					if (ld != NULL) {
						xpc_object_t jd = b14_ld_to_xpc(ld);
						if (jd != NULL) {
							xpc_dictionary_apply(jd, ^bool(const char *k, xpc_object_t v) {
								xpc_dictionary_set_value(r, k, v);
								return true;
							});
							xpc_release(jd);
						}
						launch_data_free(ld);
					}
					err = 0;
				} else {
					err = ESRCH;
				}
			} else {
				err = EINVAL;
			}
		} else if (strcmp(cmd, LAUNCH_KEY_GETJOBS) == 0) {
			launch_data_t all = job_export_all();
			if (all != NULL) {
				xpc_object_t arr = b14_ld_to_xpc(all);
				if (arr != NULL) {
					xpc_dictionary_set_value(r, LAUNCH_KEY_GETJOBS, arr);
					xpc_release(arr);
				}
				launch_data_free(all);
			}
			err = 0;
		} else if (strcmp(cmd, LAUNCH_KEY_SUBMITJOB) == 0) {
			launch_data_t ld = b14_xpc_to_ld(value);
			if (ld != NULL) {
				if (job_import(ld) != NULL)
					err = 0;
				else
					err = errno != 0 ? errno : EIO;
				launch_data_free(ld);
			} else {
				err = EINVAL;
			}
		} else if (strcmp(cmd, LAUNCH_KEY_REMOVEJOB) == 0) {
			const char *label = NULL;
			if (xpc_get_type(value) == XPC_TYPE_STRING)
				label = xpc_string_get_string_ptr(value);
			if (label != NULL) {
				job_t j = job_find(NULL, label);
				if (j != NULL) {
					job_remove(j);
					err = 0;
				} else {
					err = ESRCH;
				}
			} else {
				err = EINVAL;
			}
		} else if (strcmp(cmd, LAUNCH_KEY_STARTJOB) == 0) {
			const char *label = NULL;
			if (xpc_get_type(value) == XPC_TYPE_STRING)
				label = xpc_string_get_string_ptr(value);
			if (label != NULL) {
				job_t j = job_find(NULL, label);
				if (j != NULL) {
					err = job_dispatch(j, true) != NULL ? 0 : errno;
				} else {
					err = ESRCH;
				}
			} else {
				err = EINVAL;
			}
		} else if (strcmp(cmd, LAUNCH_KEY_STOPJOB) == 0) {
			const char *label = NULL;
			if (xpc_get_type(value) == XPC_TYPE_STRING)
				label = xpc_string_get_string_ptr(value);
			if (label != NULL) {
				job_t j = job_find(NULL, label);
				if (j != NULL) {
					job_stop(j);
					err = 0;
				} else {
					err = ESRCH;
				}
			} else {
				err = EINVAL;
			}
		}
	}

	if (cmd != NULL)
		found = true;

	xpc_dictionary_set_int64(r, "error", (int64_t)err);
	*reply = r;
	return found;
}
