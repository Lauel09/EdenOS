/*
 * SPDX-License-Identifier: MPL-2.0
 * HB-P8-FND-4a-libxpc-objc-pipe-gate.m
 *
 * Differential parity probe (Host macOS vs EdenOS) for P8-FND-4a:
 *   1. Concrete OS_xpc_* ObjC subclass hierarchy (18 classes) & instance isa
 *   2. isEqual: / hash / description / debugDescription parity
 *   3. Real Mach xpc_pipe_routine, xpc_pipe_routine_with_flags,
 *      xpc_pipe_routine_async, xpc_pipe_routine_forward roundtrips
 *   4. xpc_connection_activate idempotency, xpc_connection_send_barrier ordering,
 *      XPC_TYPE_FD & XPC_TYPE_SHMEM transfer, and FREEDOM
 *      xpc_connection_set_peer_code_signing_requirement
 */

#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xpc/xpc.h>

typedef xpc_object_t xpc_pipe_t;
extern xpc_pipe_t xpc_pipe_create_from_port(mach_port_t port, uint64_t flags);
extern void xpc_pipe_invalidate(xpc_pipe_t pipe);
extern int xpc_pipe_routine(xpc_pipe_t pipe, xpc_object_t msg, xpc_object_t *reply);
extern int xpc_pipe_routine_with_flags(xpc_pipe_t pipe, xpc_object_t msg,
    xpc_object_t *reply, uint64_t flags);
extern int xpc_pipe_routine_async(xpc_pipe_t pipe, xpc_object_t msg,
    mach_port_t reply_port);
extern int xpc_pipe_routine_forward(xpc_pipe_t forward_to, xpc_object_t request);
extern int xpc_pipe_routine_reply(xpc_object_t reply);
extern int xpc_pipe_try_receive(mach_port_t ipc_port_set, xpc_object_t *request,
    mach_port_t *recvp,
    boolean_t (*demux)(mach_msg_header_t *, mach_msg_header_t *),
    mach_msg_size_t msg_size, int flags);
extern xpc_object_t xpc_mach_send_create(mach_port_t port);
extern int xpc_connection_set_peer_code_signing_requirement(
    xpc_connection_t connection, const char *requirement);

static int g_checks = 0;
static int g_fails = 0;

static void
emit_check(const char *key, const char *val, int ok)
{
	g_checks++;
	if (!ok)
		g_fails++;
	printf("CHECK %s: %s\n", key, val);
}

static void
check_class_instance(const char *tag, xpc_object_t obj, const char *expected_cls)
{
	Class base = objc_getClass("OS_xpc_object");
	Class cls = objc_getClass(expected_cls);
	Class super_cls = cls ? class_getSuperclass(cls) : Nil;
	const char *inst_cls = obj ? object_getClassName((id)obj) : "NULL";
	int kind_base = (obj && base)
	    ? ([(id)obj isKindOfClass:base] ? 1 : 0)
	    : 0;
	int kind_cls = (obj && cls)
	    ? ([(id)obj isKindOfClass:cls] ? 1 : 0)
	    : 0;
	int super_ok = (super_cls && base && super_cls == base) ? 1 : 0;
	char key[128], val[256];

	snprintf(key, sizeof(key), "objc_cls_%s", tag);
	snprintf(val, sizeof(val), "%s,super=%d,base=%d,cls=%d",
	    inst_cls, super_ok, kind_base, kind_cls);
	emit_check(key, val,
	    strcmp(inst_cls, expected_cls) == 0 && super_ok && kind_base &&
	    kind_cls);
}

static boolean_t
dummy_demux(mach_msg_header_t *in, mach_msg_header_t *out)
{
	(void)in;
	(void)out;
	return 0;
}

static int
recv_xpc_from_portset(mach_port_t ps, xpc_object_t *out_msg)
{
	for (int tries = 0; tries < 20; tries++) {
		xpc_object_t msg = NULL;
		mach_port_t recvp = MACH_PORT_NULL;
		int rc = xpc_pipe_try_receive(ps, &msg, &recvp, dummy_demux,
		    8192, 0);
		if (rc == 0 && msg != NULL) {
			*out_msg = msg;
			return 0;
		}
		if (rc != 1)
			return rc;
	}
	return ETIMEDOUT;
}

static int
recv_xpc_reply(mach_port_t rp, mach_port_t ps, xpc_object_t *out_msg)
{
	if (dlsym(RTLD_DEFAULT, "xpc_pipe_send") == NULL) {
		typedef int (*pipe_recv_fn)(mach_port_t, xpc_object_t *, uint64_t);
		pipe_recv_fn fn = (pipe_recv_fn)dlsym(RTLD_DEFAULT,
		    "xpc_pipe_receive");
		if (fn != NULL)
			return fn(rp, out_msg, 0);
	}
	return recv_xpc_from_portset(ps, out_msg);
}

typedef struct {
	mach_port_t port_set;
	mach_port_t fwd_port;
	int count;
	int forward_rc;
} pipe_srv_arg_t;

static void *
pipe_reply_server(void *arg)
{
	pipe_srv_arg_t *a = (pipe_srv_arg_t *)arg;
	for (int i = 0; i < a->count; i++) {
		xpc_object_t req = NULL;
		int rc = recv_xpc_from_portset(a->port_set, &req);
		if (rc != 0 || req == NULL)
			break;
		int64_t seq = xpc_dictionary_get_int64(req, "seq");
		xpc_object_t rep = xpc_dictionary_create_reply(req);
		if (rep != NULL) {
			xpc_dictionary_set_int64(rep, "echo", seq * 10);
			(void)xpc_pipe_routine_reply(rep);
			xpc_release(rep);
		}
		xpc_release(req);
	}
	return NULL;
}

static void *
pipe_forward_server(void *arg)
{
	pipe_srv_arg_t *a = (pipe_srv_arg_t *)arg;
	xpc_pipe_t fwd = xpc_pipe_create_from_port(a->fwd_port, 0);
	xpc_object_t req = NULL;
	int rc = recv_xpc_from_portset(a->port_set, &req);
	if (rc == 0 && req != NULL && fwd != NULL) {
		a->forward_rc = xpc_pipe_routine_forward(fwd, req);
		xpc_release(req);
	} else {
		a->forward_rc = rc != 0 ? rc : EIO;
	}
	if (fwd != NULL) {
		xpc_pipe_invalidate(fwd);
		xpc_release(fwd);
	}
	return NULL;
}

static void
test_objc_subclasses(void)
{
	Class base = objc_getClass("OS_xpc_object");
	Class os_obj = objc_getClass("OS_object");
	int base_ok = (base != Nil && os_obj != Nil &&
	    class_getSuperclass(base) == os_obj) ? 1 : 0;
	emit_check("objc_base_super", base_ok ? "OS_object" : "BAD", base_ok);

	xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t arr = xpc_array_create(NULL, 0);
	xpc_connection_t conn = xpc_connection_create(NULL, NULL);
	xpc_endpoint_t ep = xpc_endpoint_create(conn);
	xpc_object_t data = xpc_data_create("abc", 3);
	xpc_object_t str = xpc_string_create("hello");
	int pfd[2] = { -1, -1 };
	(void)pipe(pfd);
	xpc_object_t xfd = xpc_fd_create(pfd[0]);
	size_t pg = (size_t)getpagesize();
	void *mem = mmap(NULL, pg, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	xpc_object_t xsh = (mem != MAP_FAILED) ? xpc_shmem_create(mem, pg) : NULL;
	xpc_object_t xnull = xpc_null_create();
	xpc_object_t xbool = XPC_BOOL_TRUE;
	xpc_object_t xi64 = xpc_int64_create(-42);
	xpc_object_t xu64 = xpc_uint64_create(42);
	xpc_object_t xdbl = xpc_double_create(3.25);
	xpc_object_t xdate = xpc_date_create(123456789LL);
	uuid_t u = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	xpc_object_t xuuid = xpc_uuid_create(u);

	mach_port_t mp = MACH_PORT_NULL;
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &mp);
	mach_port_insert_right(mach_task_self(), mp, mp, MACH_MSG_TYPE_MAKE_SEND);
	xpc_object_t xms = xpc_mach_send_create(mp);
	xpc_pipe_t xpipe = xpc_pipe_create_from_port(mp, 0);

	check_class_instance("dictionary", dict, "OS_xpc_dictionary");
	check_class_instance("array", arr, "OS_xpc_array");
	check_class_instance("connection", conn, "OS_xpc_connection");
	check_class_instance("endpoint", ep, "OS_xpc_endpoint");
	check_class_instance("data", data, "OS_xpc_data");
	check_class_instance("string", str, "OS_xpc_string");
	check_class_instance("fd", xfd, "OS_xpc_fd");
	check_class_instance("shmem", xsh, "OS_xpc_shmem");
	check_class_instance("error", XPC_ERROR_CONNECTION_INTERRUPTED, "OS_xpc_error");
	check_class_instance("null", xnull, "OS_xpc_null");
	check_class_instance("bool", xbool, "OS_xpc_bool");
	check_class_instance("int64", xi64, "OS_xpc_int64");
	check_class_instance("uint64", xu64, "OS_xpc_uint64");
	check_class_instance("double", xdbl, "OS_xpc_double");
	check_class_instance("date", xdate, "OS_xpc_date");
	check_class_instance("uuid", xuuid, "OS_xpc_uuid");
	check_class_instance("mach_send", xms, "OS_xpc_mach_send");
	check_class_instance("pipe", xpipe, "OS_xpc_pipe");

	/* isEqual: / hash / description / debugDescription */
	xpc_object_t s1 = xpc_string_create("eden_alpha");
	xpc_object_t s2 = xpc_string_create("eden_alpha");
	xpc_object_t s3 = xpc_string_create("eden_beta");
	id o1 = (id)s1;
	id o3 = (id)s3;

	int eq_self = [o1 isEqual:o1] ? 1 : 0;
	int eq_diff = [o1 isEqual:o3] ? 1 : 0;
	int eq_nil = [o1 isEqual:nil] ? 1 : 0;
	int eq_nsstr = [o1 isEqual:@"eden_alpha"] ? 1 : 0;
	int xpc_eq_same = xpc_equal(s1, s2) ? 1 : 0;
	int xpc_eq_diff = xpc_equal(s1, s3) ? 1 : 0;
	int hash_nonzero = ([o1 hash] != 0) ? 1 : 0;
	int xpc_hash_eq = (xpc_hash(s1) == xpc_hash(s2) && xpc_hash(s1) != 0) ? 1 : 0;

	char eqbuf[128];
	snprintf(eqbuf, sizeof(eqbuf), "self=%d,diff=%d,nil=%d,ns=%d,xeq=%d,xdiff=%d,hnz=%d,xheq=%d",
	    eq_self, eq_diff, eq_nil, eq_nsstr, xpc_eq_same, xpc_eq_diff,
	    hash_nonzero, xpc_hash_eq);
	emit_check("objc_equal_hash", eqbuf,
	    eq_self == 1 && eq_diff == 0 && eq_nil == 0 && eq_nsstr == 0 &&
	    xpc_eq_same == 1 && xpc_eq_diff == 0 && hash_nonzero == 1 &&
	    xpc_hash_eq == 1);

	NSString *desc = [o1 description];
	NSString *dbg = [o1 debugDescription];
	int desc_ok = (desc != nil &&
	    [desc isKindOfClass:[NSString class]] &&
	    [desc containsString:@"OS_xpc_string"] &&
	    [desc containsString:@"eden_alpha"]) ? 1 : 0;
	int dbg_ok = (dbg != nil &&
	    [dbg isKindOfClass:[NSString class]] &&
	    [dbg containsString:@"OS_xpc_string"] &&
	    [dbg containsString:@"eden_alpha"]) ? 1 : 0;
	char dbuf[64];
	snprintf(dbuf, sizeof(dbuf), "desc=%d,debug=%d", desc_ok, dbg_ok);
	emit_check("objc_description", dbuf, desc_ok && dbg_ok);

	xpc_release(s1);
	xpc_release(s2);
	xpc_release(s3);
	xpc_pipe_invalidate(xpipe);
	xpc_release(xpipe);
	xpc_release(xms);
	(void)mach_port_mod_refs(mach_task_self(), mp, MACH_PORT_RIGHT_RECEIVE, -1);
	(void)mach_port_deallocate(mach_task_self(), mp);
	xpc_release(xuuid);
	xpc_release(xdate);
	xpc_release(xdbl);
	xpc_release(xu64);
	xpc_release(xi64);
	xpc_release(xnull);
	if (xsh)
		xpc_release(xsh);
	if (mem != MAP_FAILED)
		munmap(mem, pg);
	xpc_release(xfd);
	if (pfd[0] >= 0)
		close(pfd[0]);
	if (pfd[1] >= 0)
		close(pfd[1]);
	xpc_release(str);
	xpc_release(data);
	xpc_release(ep);
	xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
		(void)ev;
	});
	xpc_connection_activate(conn);
	xpc_connection_cancel(conn);
	xpc_release(conn);
	xpc_release(arr);
	xpc_release(dict);
}

static void
test_xpc_pipe_routines(void)
{
	mach_port_t p1 = MACH_PORT_NULL, ps1 = MACH_PORT_NULL;
	mach_port_t p2 = MACH_PORT_NULL, ps2 = MACH_PORT_NULL;
	mach_port_t arp = MACH_PORT_NULL, aps = MACH_PORT_NULL;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p1);
	mach_port_insert_right(mach_task_self(), p1, p1, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &ps1);
	mach_port_move_member(mach_task_self(), p1, ps1);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p2);
	mach_port_insert_right(mach_task_self(), p2, p2, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &ps2);
	mach_port_move_member(mach_task_self(), p2, ps2);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &arp);
	mach_port_insert_right(mach_task_self(), arp, arp, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &aps);
	mach_port_move_member(mach_task_self(), arp, aps);

	pipe_srv_arg_t s2 = { .port_set = ps2, .fwd_port = MACH_PORT_NULL, .count = 4, .forward_rc = -1 };
	pipe_srv_arg_t s1 = { .port_set = ps1, .fwd_port = p2, .count = 1, .forward_rc = -1 };
	pthread_t t1, t2;
	pthread_create(&t2, NULL, pipe_reply_server, &s2);
	pthread_create(&t1, NULL, pipe_forward_server, &s1);

	xpc_pipe_t pipe2 = xpc_pipe_create_from_port(p2, 0);
	xpc_pipe_t pipe1 = xpc_pipe_create_from_port(p1, 0);

	/* 1. xpc_pipe_routine */
	xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m1, "seq", 1);
	xpc_object_t r1 = NULL;
	int rc1 = xpc_pipe_routine(pipe2, m1, &r1);
	int64_t e1 = r1 ? xpc_dictionary_get_int64(r1, "echo") : -1;
	char buf[128];
	snprintf(buf, sizeof(buf), "rc=%d,echo=%lld", rc1, (long long)e1);
	emit_check("pipe_routine", buf, rc1 == 0 && e1 == 10);
	xpc_release(m1);
	if (r1)
		xpc_release(r1);

	/* 2. xpc_pipe_routine_with_flags */
	xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m2, "seq", 2);
	xpc_object_t r2 = NULL;
	int rc2 = xpc_pipe_routine_with_flags(pipe2, m2, &r2, 0);
	int64_t e2 = r2 ? xpc_dictionary_get_int64(r2, "echo") : -1;
	snprintf(buf, sizeof(buf), "rc=%d,echo=%lld", rc2, (long long)e2);
	emit_check("pipe_routine_with_flags", buf, rc2 == 0 && e2 == 20);
	xpc_release(m2);
	if (r2)
		xpc_release(r2);

	/* 3. xpc_pipe_routine_async */
	xpc_object_t m3 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m3, "seq", 3);
	int rc3 = xpc_pipe_routine_async(pipe2, m3, arp);
	xpc_object_t r3 = NULL;
	int rcv3 = (rc3 == 0) ? recv_xpc_reply(arp, aps, &r3) : -1;
	int64_t e3 = r3 ? xpc_dictionary_get_int64(r3, "echo") : -1;
	snprintf(buf, sizeof(buf), "rc=%d,rcv=%d,echo=%lld", rc3, rcv3, (long long)e3);
	emit_check("pipe_routine_async", buf, rc3 == 0 && rcv3 == 0 && e3 == 30);
	xpc_release(m3);
	if (r3)
		xpc_release(r3);

	/* 4. xpc_pipe_routine_forward */
	xpc_object_t m4 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m4, "seq", 99);
	int rc4 = xpc_pipe_routine_async(pipe1, m4, arp);
	xpc_object_t r4 = NULL;
	int rcv4 = (rc4 == 0) ? recv_xpc_reply(arp, aps, &r4) : -1;
	int64_t e4 = r4 ? xpc_dictionary_get_int64(r4, "echo") : -1;
	pthread_join(t1, NULL);
	pthread_join(t2, NULL);
	snprintf(buf, sizeof(buf), "rc=%d,fwd=%d,rcv=%d,echo=%lld",
	    rc4, s1.forward_rc, rcv4, (long long)e4);
	emit_check("pipe_routine_forward", buf,
	    rc4 == 0 && s1.forward_rc == 0 && rcv4 == 0 && e4 == 990);
	xpc_release(m4);
	if (r4)
		xpc_release(r4);

	xpc_pipe_invalidate(pipe1);
	xpc_pipe_invalidate(pipe2);
	xpc_release(pipe1);
	xpc_release(pipe2);
	(void)mach_port_mod_refs(mach_task_self(), ps1, MACH_PORT_RIGHT_PORT_SET, -1);
	(void)mach_port_mod_refs(mach_task_self(), ps2, MACH_PORT_RIGHT_PORT_SET, -1);
	(void)mach_port_mod_refs(mach_task_self(), aps, MACH_PORT_RIGHT_PORT_SET, -1);
	(void)mach_port_mod_refs(mach_task_self(), p1, MACH_PORT_RIGHT_RECEIVE, -1);
	(void)mach_port_deallocate(mach_task_self(), p1);
	(void)mach_port_mod_refs(mach_task_self(), p2, MACH_PORT_RIGHT_RECEIVE, -1);
	(void)mach_port_deallocate(mach_task_self(), p2);
	(void)mach_port_mod_refs(mach_task_self(), arp, MACH_PORT_RIGHT_RECEIVE, -1);
	(void)mach_port_deallocate(mach_task_self(), arp);
}

static void
test_connection_barrier_fd_shmem(void)
{
	dispatch_queue_t q = dispatch_queue_create("com.edenos.p8fnd4a.test",
	    DISPATCH_QUEUE_SERIAL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	/* Validate code signing requirement API on a dedicated connection so host
	 * macOS enforcement does not reject the ad-hoc unsigned test peer below. */
	xpc_connection_t cs_conn = xpc_connection_create(NULL, q);
	int cs_rc = xpc_connection_set_peer_code_signing_requirement(cs_conn,
	    "identifier \"com.edenos.unsigned\"");
	xpc_connection_set_event_handler(cs_conn, ^(xpc_object_t ev) { (void)ev; });
	xpc_connection_activate(cs_conn);
	xpc_connection_cancel(cs_conn);
	xpc_release(cs_conn);
	char csbuf[32];
	snprintf(csbuf, sizeof(csbuf), "rc=%d", cs_rc);
	emit_check("conn_cs_req", csbuf, cs_rc == 0);

	int seq_order_buf[3] = { 0, 0, 0 };
	int *seq_order = seq_order_buf;
	__block int seq_idx = 0;
	dispatch_semaphore_t order_sem = dispatch_semaphore_create(0);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t peer_ev) {
		if (xpc_get_type(peer_ev) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = (xpc_connection_t)peer_ev;
		xpc_connection_set_target_queue(peer, q);
		xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
			if (xpc_get_type(msg) != XPC_TYPE_DICTIONARY)
				return;
			const char *op = xpc_dictionary_get_string(msg, "op");
			if (op && strcmp(op, "seq") == 0) {
				int64_t n = xpc_dictionary_get_int64(msg, "n");
				if (seq_idx < 3)
					seq_order[seq_idx++] = (int)n;
				if (seq_idx == 3)
					dispatch_semaphore_signal(order_sem);
			} else if (op && strcmp(op, "oob") == 0) {
				int fd_ok = 0, shmem_ok = 0;
				int fd = xpc_dictionary_dup_fd(msg, "fd");
				if (fd >= 0) {
					char rbuf[16] = { 0 };
					ssize_t nr = read(fd, rbuf, 5);
					if (nr == 5 && memcmp(rbuf, "FD_OK", 5) == 0)
						fd_ok = 1;
					close(fd);
				}
				xpc_object_t sh = xpc_dictionary_get_value(msg, "sh");
				if (sh != NULL && xpc_get_type(sh) == XPC_TYPE_SHMEM) {
					void *mapped = NULL;
					size_t mlen = xpc_shmem_map(sh, &mapped);
					if (mlen > 0 && mapped != NULL &&
					    memcmp(mapped, "SHMEM_OK", 8) == 0)
						shmem_ok = 1;
					if (mapped != NULL && mlen > 0)
						munmap(mapped, mlen);
				}
				xpc_object_t rep = xpc_dictionary_create_reply(msg);
				if (rep != NULL) {
					xpc_dictionary_set_int64(rep, "fd_ok", fd_ok);
					xpc_dictionary_set_int64(rep, "shmem_ok", shmem_ok);
					xpc_connection_send_message(peer, rep);
					xpc_release(rep);
				}
			}
		});
		/* Idempotent activate on peer */
		xpc_connection_activate(peer);
		xpc_connection_activate(peer);
	});

	/* Idempotent activate on listener */
	xpc_connection_activate(listener);
	xpc_connection_activate(listener);

	xpc_endpoint_t ep = xpc_endpoint_create(listener);
	xpc_connection_t client = xpc_connection_create_from_endpoint(ep);
	xpc_connection_set_event_handler(client, ^(xpc_object_t ev) {
		(void)ev;
	});
	xpc_connection_activate(client);
	xpc_connection_activate(client);

	/* Send 3 ordered messages + barrier */
	for (int i = 1; i <= 3; i++) {
		xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_string(m, "op", "seq");
		xpc_dictionary_set_int64(m, "n", i);
		xpc_connection_send_message(client, m);
		xpc_release(m);
	}
	__block int barrier_fired = 0;
	dispatch_semaphore_t bar_sem = dispatch_semaphore_create(0);
	xpc_connection_send_barrier(client, ^{
		barrier_fired = 1;
		dispatch_semaphore_signal(bar_sem);
	});

	long bw = dispatch_semaphore_wait(bar_sem,
	    dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
	long ow = dispatch_semaphore_wait(order_sem,
	    dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
	char bbuf[128];
	snprintf(bbuf, sizeof(bbuf), "bar=%d,bw=%ld,ow=%ld,seq=%d,%d,%d",
	    barrier_fired, bw, ow, seq_order[0], seq_order[1], seq_order[2]);
	emit_check("conn_activate_barrier", bbuf,
	    barrier_fired == 1 && bw == 0 && ow == 0 &&
	    seq_order[0] == 1 && seq_order[1] == 2 && seq_order[2] == 3);

	/* Transfer XPC_TYPE_FD + XPC_TYPE_SHMEM over connection */
	int fds[2] = { -1, -1 };
	(void)pipe(fds);
	(void)write(fds[1], "FD_OK", 5);
	close(fds[1]);

	size_t pg = (size_t)getpagesize();
	void *mem = mmap(NULL, pg, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	if (mem != MAP_FAILED)
		memcpy(mem, "SHMEM_OK", 9);

	xpc_object_t oob = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(oob, "op", "oob");
	xpc_dictionary_set_fd(oob, "fd", fds[0]);
	close(fds[0]);
	xpc_object_t xsh = (mem != MAP_FAILED) ? xpc_shmem_create(mem, pg) : NULL;
	if (xsh != NULL) {
		xpc_dictionary_set_value(oob, "sh", xsh);
		xpc_release(xsh);
	}

	xpc_object_t rep = xpc_connection_send_message_with_reply_sync(client, oob);
	int fd_ok = 0, shmem_ok = 0;
	if (rep != NULL && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
		fd_ok = (int)xpc_dictionary_get_int64(rep, "fd_ok");
		shmem_ok = (int)xpc_dictionary_get_int64(rep, "shmem_ok");
	}
	char obuf[64];
	snprintf(obuf, sizeof(obuf), "fd_ok=%d,shmem_ok=%d", fd_ok, shmem_ok);
	emit_check("conn_fd_shmem_transfer", obuf, fd_ok == 1 && shmem_ok == 1);

	if (rep != NULL)
		xpc_release(rep);
	xpc_release(oob);
	if (mem != MAP_FAILED)
		munmap(mem, pg);
	xpc_connection_cancel(client);
	xpc_release(client);
	xpc_release(ep);
	xpc_connection_cancel(listener);
	xpc_release(listener);
}

int
main(void)
{
	@autoreleasepool {
		setvbuf(stdout, NULL, _IONBF, 0);
		test_objc_subclasses();
		test_xpc_pipe_routines();
		test_connection_barrier_fd_shmem();
		printf("CHECKS=%d\n", g_checks);
		printf("FAILS=%d\n", g_fails);
		printf("HB-P8-FND-4A-PROBE-DONE\n");
	}
	return g_fails == 0 ? 0 : 1;
}
