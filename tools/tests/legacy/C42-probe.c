/* SPDX-License-Identifier: MPL-2.0 */
/* C42 differential probe: libsystem_notify and launchd client (liblaunch).
 * Runs identically on the host Mac and in the EdenOS guest; the host output
 * is the golden.  Every line is one check with normalized values (booleans
 * instead of pointers, ports, fds or pids), so the output is deterministic
 * across runs and machines.  Daemon-backed sections use a pid-suffixed name
 * (never printed) so a warm guest's leftover state cannot leak in. */
#define _DARWIN_C_SOURCE 1
#include <bootstrap.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <launch.h>
#include <mach/mach.h>
#include <notify.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xpc/xpc.h>

static char outbuf[262144];
static size_t outlen;
static int check_mode;
static const char *golden_path;
static const char *variants_path;
static char *self_path;

static void
out(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0) {
		outlen += (size_t)n < sizeof(outbuf) - outlen ?
		    (size_t)n : sizeof(outbuf) - outlen - 1;
	}
}

static void
L(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0) {
		outlen += (size_t)n < sizeof(outbuf) - outlen ?
		    (size_t)n : sizeof(outbuf) - outlen - 1;
	}
	out("\n");
}

static void
append(const char *buf, size_t n)
{
	if (outlen + n >= sizeof(outbuf)) {
		n = sizeof(outbuf) - outlen - 1;
	}
	memcpy(outbuf + outlen, buf, n);
	outlen += n;
}

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)

static dispatch_semaphore_t g_sem;
static int g_count;
static int g_seen;

static int
wait_check(int token, int want, int ms)
{
	int c = -1, waited = 0;
	while (waited < ms) {
		c = 0;
		if (notify_check(token, &c) != 0) {
			return -1;
		}
		if (c == want) {
			return c;
		}
		usleep(5000);
		waited += 5;
	}
	return c;
}

static void
notify_suite(const char *tag, const char *prefix)
{
	char name[160];
	int t1 = -1, t2 = -1, c = -1;
	uint64_t s = 0;
	uint32_t rc;

	snprintf(name, sizeof name, "%s.check", prefix);
	rc = notify_register_check(name, &t1);
	L("%s.check.reg: rc=%u valid=%d", tag, rc, notify_is_valid_token(t1));
	L("%s.check.isvalid: valid=%d", tag, notify_is_valid_token(t1));
	rc = notify_set_state(t1, 77);
	L("%s.check.state.set: rc=%u", tag, rc);
	s = 0;
	rc = notify_get_state(t1, &s);
	L("%s.check.state.get: rc=%u state=%llu", tag, rc, (unsigned long long)s);
	c = -1;
	rc = notify_check(t1, &c);
	L("%s.check.first: rc=%u check=%d", tag, rc, c);
	c = -1;
	rc = notify_check(t1, &c);
	L("%s.check.clear: rc=%u check=%d", tag, rc, c);
	rc = notify_post(name);
	L("%s.check.post: rc=%u", tag, rc);
	L("%s.check.posted: observed=%d", tag, wait_check(t1, 1, 1000));
	L("%s.check.posted.drain: drained=%d", tag, wait_check(t1, 0, 1000));
	rc = notify_post(name);
	uint32_t rc2 = notify_post(name);
	L("%s.check.coalesce.post: rc=%u rc2=%u", tag, rc, rc2);
	L("%s.check.coalesce: observed=%d", tag, wait_check(t1, 1, 1000));
	L("%s.check.coalesce.drain: drained=%d", tag, wait_check(t1, 0, 1000));
	rc = notify_register_check(name, &t2);
	L("%s.check.reg2: rc=%u valid=%d differ=%d", tag, rc,
	    notify_is_valid_token(t2), t1 != t2);
	c = -1;
	rc = notify_check(t2, &c);
	L("%s.check2.first: rc=%u check=%d", tag, rc, c);
	c = -1;
	rc = notify_check(t2, &c);
	L("%s.check2.clear: rc=%u check=%d", tag, rc, c);
	rc = notify_set_state(t2, 88);
	L("%s.check2.state.set: rc=%u", tag, rc);
	s = 0;
	rc = notify_get_state(t1, &s);
	L("%s.check1.state.get: rc=%u state=%llu", tag, rc, (unsigned long long)s);
	rc = notify_cancel(t1);
	L("%s.check1.cancel: rc=%u", tag, rc);
	L("%s.check1.valid.after: valid=%d", tag, notify_is_valid_token(t1));
	s = 0;
	rc = notify_get_state(t1, &s);
	L("%s.check1.getstate.cancelled: rc=%u", tag, rc);
	c = -1;
	rc = notify_check(t1, &c);
	L("%s.check1.check.cancelled: rc=%u", tag, rc);
	rc = notify_post(name);
	L("%s.check.post.aftercancel: rc=%u", tag, rc);
	L("%s.check2.posted: observed=%d", tag, wait_check(t2, 1, 1000));
	L("%s.check2.posted.drain: drained=%d", tag, wait_check(t2, 0, 1000));
	rc = notify_cancel(t2);
	L("%s.check2.cancel: rc=%u", tag, rc);
	c = -1;
	rc = notify_check(t2, &c);
	L("%s.check2.check.cancelled: rc=%u", tag, rc);

	int fd = -1, ft = -1;
	snprintf(name, sizeof name, "%s.fd", prefix);
	rc = notify_register_file_descriptor(name, &fd, 0, &ft);
	L("%s.fd.reg: rc=%u fd_ok=%d valid=%d", tag, rc, fd >= 0,
	    notify_is_valid_token(ft));
	struct pollfd pf = { .fd = fd, .events = POLLIN, .revents = 0 };
	int pr = fd >= 0 ? poll(&pf, 1, 0) : -1;
	L("%s.fd.empty: poll=%d readable=%d", tag, pr, (pf.revents & POLLIN) != 0);
	rc = notify_post(name);
	L("%s.fd.post: rc=%u", tag, rc);
	pf.revents = 0;
	pr = fd >= 0 ? poll(&pf, 1, 2000) : -1;
	L("%s.fd.poll: poll=%d readable=%d", tag, pr, (pf.revents & POLLIN) != 0);
	int got = 0;
	ssize_t n = -1;
	if (pr == 1 && (pf.revents & POLLIN)) {
		n = read(fd, &got, sizeof got);
	}
	L("%s.fd.read: n=%d token_match=%d", tag, (int)n,
	    n == (ssize_t)sizeof got && memcmp(&got, &ft, sizeof got) == 0);
	rc = notify_cancel(ft);
	L("%s.fd.cancel: rc=%u", tag, rc);
	if (rc == 0 && fd >= 0) {
		close(fd);
	}

	int dt = -1;
	snprintf(name, sizeof name, "%s.dispatch", prefix);
	g_sem = dispatch_semaphore_create(0);
	g_count = 0;
	g_seen = -1;
	dispatch_queue_t q = dispatch_queue_create("C42.probe.q", NULL);
	rc = notify_register_dispatch(name, &dt, q, ^(int token) {
		g_count++;
		g_seen = token;
		dispatch_semaphore_signal(g_sem);
	});
	L("%s.dispatch.reg: rc=%u valid=%d", tag, rc, notify_is_valid_token(dt));
	int waited = 0;
	if (rc == 0) {
		notify_post(name);
		waited = dispatch_semaphore_wait(g_sem,
		    dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC)) == 0;
	}
	L("%s.dispatch.post: waited=%d count=%d token_match=%d", tag, waited,
	    g_count, g_seen == dt);
	rc = notify_cancel(dt);
	L("%s.dispatch.cancel: rc=%u", tag, rc);
	if (dt >= 0) {
		notify_post(name);
	}
	waited = dispatch_semaphore_wait(g_sem,
	    dispatch_time(DISPATCH_TIME_NOW, 500 * NSEC_PER_MSEC)) == 0;
	L("%s.dispatch.aftercancel: waited=%d count=%d", tag, waited, g_count);
	dispatch_release(q);
	dispatch_release(g_sem);
}

struct keyctx {
	char keys[16][64];
	size_t n;
};

static void
dict_iter(const launch_data_t lval, const char *key, void *ctx)
{
	struct keyctx *k = ctx;
	(void)lval;
	if (k->n < 16) {
		snprintf(k->keys[k->n], sizeof k->keys[0], "%s", key);
		k->n++;
	}
}

static int
cmpkey(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static void
launch_data_suite(void)
{
	launch_data_t ld, dict, arr, cp;

	ld = launch_data_new_string("abc");
	L("ld.string.type: type=%d", (int)launch_data_get_type(ld));
	const char *str = launch_data_get_string(ld);
	L("ld.string.get: len=%d eq=%d", str ? (int)strlen(str) : -1,
	    str && strcmp(str, "abc") == 0);
	L("ld.string.set: ok=%d", launch_data_set_string(ld, "wxyz"));
	str = launch_data_get_string(ld);
	L("ld.string.set.get: eq=%d", str && strcmp(str, "wxyz") == 0);
	L("ld.string.integer.get: eq0=%d", launch_data_get_integer(ld) == 0);
	launch_data_free(ld);

	ld = launch_data_new_integer(-42);
	L("ld.integer.get: v=%lld", launch_data_get_integer(ld));
	launch_data_free(ld);

	ld = launch_data_new_bool(true);
	L("ld.bool.get: v=%d", launch_data_get_bool(ld) ? 1 : 0);
	launch_data_free(ld);

	ld = launch_data_new_real(3.25);
	L("ld.real.get: v=%.3f", launch_data_get_real(ld));
	launch_data_free(ld);

	ld = launch_data_new_opaque("ABCD", 4);
	L("ld.opaque.size: n=%zu", launch_data_get_opaque_size(ld));
	const void *op = launch_data_get_opaque(ld);
	L("ld.opaque.get: match=%d", op && memcmp(op, "ABCD", 4) == 0);
	launch_data_free(ld);

	int dn = open("/dev/null", O_RDONLY);
	ld = launch_data_new_fd(dn);
	L("ld.fd.get: eq=%d", launch_data_get_fd(ld) == dn);
	launch_data_free(ld);
	if (dn >= 0) {
		close(dn);
	}

	ld = launch_data_new_machport(mach_task_self());
	L("ld.port.get: eq=%d", launch_data_get_machport(ld) == mach_task_self());
	launch_data_free(ld);

	ld = launch_data_new_string("abc");
	L("ld.crosstype.bool: v=%d", launch_data_get_bool(ld) ? 1 : 0);
	L("ld.crosstype.real: v=%.3f", launch_data_get_real(ld));
	L("ld.crosstype.opaque_size: n=%zu", launch_data_get_opaque_size(ld));
	L("ld.crosstype.fd: v=%d", launch_data_get_fd(ld));
	L("ld.crosstype.opaque: null=%d", launch_data_get_opaque(ld) == NULL);
	launch_data_free(ld);
	ld = launch_data_new_integer(9);
	L("ld.crosstype.string: null=%d", launch_data_get_string(ld) == NULL);
	L("ld.crosstype.bool_int: v=%d", launch_data_get_bool(ld) ? 1 : 0);
	L("ld.crosstype.real_int: v=%.3f", launch_data_get_real(ld));
	L("ld.crosstype.opaque_size_int: n=%zu", launch_data_get_opaque_size(ld));
	L("ld.crosstype.fd_int: v=%d", launch_data_get_fd(ld));
	launch_data_free(ld);
	dict = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
	L("ld.crosstype.integer_dict: v=%lld", launch_data_get_integer(dict));
	launch_data_free(dict);

	dict = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
	L("ld.dict.new: type=%d count=%zu", (int)launch_data_get_type(dict),
	    launch_data_dict_get_count(dict));
	L("ld.dict.insert1: ok=%d", launch_data_dict_insert(dict,
	    launch_data_new_string("v1"), "k1"));
	L("ld.dict.insert2: ok=%d", launch_data_dict_insert(dict,
	    launch_data_new_integer(5), "k2"));
	L("ld.dict.count: n=%zu", launch_data_dict_get_count(dict));
	str = launch_data_get_string(launch_data_dict_lookup(dict, "k1"));
	L("ld.dict.lookup1: eq=%d", str && strcmp(str, "v1") == 0);
	L("ld.dict.lookup.missing: null=%d",
	    launch_data_dict_lookup(dict, "nope") == NULL);
	L("ld.dict.wrongtype.get: null=%d", launch_data_get_string(dict) == NULL);
	L("ld.dict.insert.dup: ok=%d", launch_data_dict_insert(dict,
	    launch_data_new_string("v2"), "k1"));
	str = launch_data_get_string(launch_data_dict_lookup(dict, "k1"));
	L("ld.dict.dup: count=%zu eq=%d", launch_data_dict_get_count(dict),
	    str && strcmp(str, "v2") == 0);
	struct keyctx kc = { .n = 0 };
	launch_data_dict_iterate(dict, dict_iter, &kc);
	qsort(kc.keys, kc.n, sizeof kc.keys[0], cmpkey);
	L("ld.dict.iter: n=%zu key0=%s key1=%s", kc.n,
	    kc.n > 0 ? kc.keys[0] : "-", kc.n > 1 ? kc.keys[1] : "-");
	L("ld.dict.remove: ok=%d count=%zu", launch_data_dict_remove(dict, "k1"),
	    launch_data_dict_get_count(dict));
	L("ld.dict.remove.missing: ok=%d", launch_data_dict_remove(dict, "k1"));
	launch_data_free(dict);

	arr = launch_data_alloc(LAUNCH_DATA_ARRAY);
	L("ld.array.new: type=%d count=%zu", (int)launch_data_get_type(arr),
	    launch_data_array_get_count(arr));
	L("ld.array.set0: ok=%d", launch_data_array_set_index(arr,
	    launch_data_new_string("a"), 0));
	L("ld.array.set1: ok=%d", launch_data_array_set_index(arr,
	    launch_data_new_string("b"), 1));
	L("ld.array.set2: ok=%d", launch_data_array_set_index(arr,
	    launch_data_new_string("c"), 2));
	L("ld.array.count: n=%zu", launch_data_array_get_count(arr));
	str = launch_data_get_string(launch_data_array_get_index(arr, 1));
	L("ld.array.get1: eq=%d", str && strcmp(str, "b") == 0);
	L("ld.array.replace: ok=%d", launch_data_array_set_index(arr,
	    launch_data_new_string("B"), 1));
	str = launch_data_get_string(launch_data_array_get_index(arr, 1));
	L("ld.array.replace.get: count=%zu eq=%d",
	    launch_data_array_get_count(arr), str && strcmp(str, "B") == 0);
	launch_data_free(arr);

	dict = launch_data_alloc(LAUNCH_DATA_DICTIONARY);
	arr = launch_data_alloc(LAUNCH_DATA_ARRAY);
	launch_data_array_set_index(arr, launch_data_new_string("n0"), 0);
	launch_data_dict_insert(dict, arr, "arr");
	cp = launch_data_copy(dict);
	launch_data_free(dict);
	launch_data_t carr = launch_data_dict_lookup(cp, "arr");
	str = carr ? launch_data_get_string(launch_data_array_get_index(carr, 0)) :
	    NULL;
	L("ld.copy.nested: type=%d count=%zu eq=%d", (int)launch_data_get_type(carr),
	    carr ? launch_data_array_get_count(carr) : 0,
	    str && strcmp(str, "n0") == 0);
	launch_data_free(cp);
}

static void
child_launch_msg(void)
{
	launch_data_t req = launch_data_new_string(LAUNCH_KEY_GETJOBS);
	launch_data_t resp = launch_msg(req);
	if (resp == NULL) {
		P("launch.msg.getjobs: resp_null=1 errno=%d", errno);
		return;
	}
	launch_data_type_t t = launch_data_get_type(resp);
	size_t count = 0;
	if (t == LAUNCH_DATA_DICTIONARY) {
		count = launch_data_dict_get_count(resp);
	} else if (t == LAUNCH_DATA_ARRAY) {
		count = launch_data_array_get_count(resp);
	}
	P("launch.msg.getjobs: resp_null=0 type=%d count_positive=%d", (int)t,
	    count > 0);
	launch_data_free(resp);
}

static void
child_bootstrap(void)
{
	mach_port_t bp = MACH_PORT_NULL;
	kern_return_t tkr = task_get_special_port(mach_task_self(),
	    TASK_BOOTSTRAP_PORT, &bp);
	P("bootstrap.special_port: kr=%d port_ok=%d", (int)tkr,
	    bp != MACH_PORT_NULL);
	mach_port_t sp = MACH_PORT_NULL;
	kern_return_t kr = bootstrap_look_up(bp,
	    "com.apple.system.notification_center", &sp);
	P("bootstrap.lookup.notify: kr=%d port_ok=%d", (int)kr,
	    sp != MACH_PORT_NULL);
	if (sp != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), sp);
	}
	sp = MACH_PORT_NULL;
	kr = bootstrap_look_up(bp, "com.apple.C42.nonexistent", &sp);
	P("bootstrap.lookup.missing: kr=%d port_ok=%d", (int)kr,
	    sp != MACH_PORT_NULL);
	if (sp != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), sp);
	}
	if (bp != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), bp);
	}
}

static void
child_set_integer(void)
{
	launch_data_t ld = launch_data_new_integer(1);
	int ok = launch_data_set_integer(ld, 7);
	P("ld.set_integer: ok=%d value=%lld", ok, launch_data_get_integer(ld));
	launch_data_free(ld);
}

static void
child_xpc(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int got_error = 0;
	__block int kind = 0;
	xpc_connection_t c = xpc_connection_create_mach_service(
	    "com.apple.C42.nonexistent", NULL, 0);
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_ERROR) {
			got_error = 1;
			kind = (e == XPC_ERROR_CONNECTION_INVALID) ? 1 : 2;
		}
		dispatch_semaphore_signal(sem);
	});
	xpc_connection_resume(c);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(c, m);
	xpc_release(m);
	int waited = dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC)) == 0;
	P("xpc.lookup.missing: waited=%d error=%d kind=%d", waited, got_error,
	    kind);
	xpc_connection_cancel(c);
	dispatch_release(sem);
}

static void
guarded(const char *label, const char *child)
{
	int fds[2];
	if (pipe(fds) != 0) {
		L("%s.exit: signaled=0 status=-1", label);
		return;
	}
	fflush(stdout);
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		execl(self_path, self_path, "--child", child, (char *)NULL);
		_exit(127);
	}
	close(fds[1]);
	char buf[4096];
	ssize_t n;
	while ((n = read(fds[0], buf, sizeof buf)) > 0) {
		append(buf, (size_t)n);
	}
	close(fds[0]);
	int st = 0;
	waitpid(pid, &st, 0);
	if (WIFSIGNALED(st)) {
		L("%s.exit: signaled=1 sig=%d", label, WTERMSIG(st));
	} else {
		L("%s.exit: signaled=0 status=%d", label, WEXITSTATUS(st));
	}
}

static char *
read_file(const char *path)
{
	FILE *f = fopen(path, "r");
	if (f == NULL) {
		return NULL;
	}
	size_t cap = 4096, len = 0;
	char *buf = malloc(cap);
	if (buf == NULL) {
		fclose(f);
		return NULL;
	}
	size_t n;
	while ((n = fread(buf + len, 1, cap - len - 1, f)) > 0) {
		len += n;
		if (len + 1 >= cap) {
			cap *= 2;
			char *nb = realloc(buf, cap);
			if (nb == NULL) {
				free(buf);
				fclose(f);
				return NULL;
			}
			buf = nb;
		}
	}
	buf[len] = 0;
	fclose(f);
	return buf;
}

static int
split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p != NULL && *p != 0 && n < max) {
		char *nl = strchr(p, '\n');
		if (nl != NULL) {
			*nl = 0;
		}
		size_t len = strlen(p);
		if (len > 0 && p[len - 1] == '\r') {
			p[len - 1] = 0;
		}
		lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int
check_output(void)
{
	char *gbuf = read_file(golden_path);
	if (gbuf == NULL) {
		printf("C42-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	char *vbuf = variants_path ? read_file(variants_path) : NULL;
	static char *gold[4096];
	static char *got[4096];
	static char *vextra[256];
	static char *vmissing[256];
	int ng = split_lines(gbuf, gold, 4096);
	int no = split_lines(outbuf, got, 4096);
	int nx = 0, nm = 0;
	if (vbuf != NULL) {
		static char *vlines[512];
		int nv = split_lines(vbuf, vlines, 512);
		for (int i = 0; i < nv; i++) {
			if (strncmp(vlines[i], "extra: ", 7) == 0) {
				vextra[nx++] = vlines[i] + 7;
			} else if (strncmp(vlines[i], "missing: ", 9) == 0) {
				vmissing[nm++] = vlines[i] + 9;
			}
		}
	}
	int diffs = 0, matched = 0, variants = 0;
	for (int i = 0; i < ng; i++) {
		for (int j = 0; j < no; j++) {
			if (gold[i] && got[j] && strcmp(gold[i], got[j]) == 0) {
				gold[i] = got[j] = NULL;
				matched++;
				break;
			}
		}
	}
	for (int j = 0; j < no; j++) {
		if (got[j] == NULL) {
			continue;
		}
		int k;
		for (k = 0; k < nx; k++) {
			if (strcmp(got[j], vextra[k]) == 0) {
				printf("C42-VARIANT extra=%s\n", got[j]);
				variants++;
				break;
			}
		}
		if (k == nx) {
			printf("C42-DIFF extra=%s\n", got[j]);
			diffs++;
		}
	}
	for (int i = 0; i < ng; i++) {
		if (gold[i] == NULL) {
			continue;
		}
		int k;
		for (k = 0; k < nm; k++) {
			if (strcmp(gold[i], vmissing[k]) == 0) {
				printf("C42-VARIANT missing=%s\n", gold[i]);
				variants++;
				break;
			}
		}
		if (k == nm) {
			printf("C42-DIFF missing=%s\n", gold[i]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C42-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n", ng,
		    matched, diffs, variants);
		return 1;
	}
	printf("C42-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched,
	    variants);
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc == 3 && strcmp(argv[1], "--child") == 0) {
		signal(SIGALRM, SIG_DFL);
		alarm(5);
		if (strcmp(argv[2], "launch_msg") == 0) {
			child_launch_msg();
		} else if (strcmp(argv[2], "bootstrap") == 0) {
			child_bootstrap();
		} else if (strcmp(argv[2], "xpc") == 0) {
			child_xpc();
		} else if (strcmp(argv[2], "set_integer") == 0) {
			child_set_integer();
		}
		_exit(0);
	}
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--check") == 0 && i + 1 < argc) {
			check_mode = 1;
			golden_path = argv[++i];
			if (i + 1 < argc && strncmp(argv[i + 1], "--", 2) != 0) {
				variants_path = argv[++i];
			}
		}
	}
	self_path = realpath(argv[0], NULL);
	if (self_path == NULL) {
		self_path = strdup(argv[0]);
	}
	char daemon_prefix[64];
	snprintf(daemon_prefix, sizeof daemon_prefix, "C42.%d", (int)getpid());

	L("C42-BEGIN");
	notify_suite("self", "self.C42");
	notify_suite("daemon", daemon_prefix);
	launch_data_suite();
	guarded("ld.set_integer", "set_integer");
	guarded("launch.msg.getjobs", "launch_msg");
	guarded("bootstrap.lookup", "bootstrap");
	guarded("xpc.lookup", "xpc");
	L("C42-END");

	fwrite(outbuf, 1, outlen, stdout);
	fflush(stdout);
	return check_mode ? check_output() : 0;
}
