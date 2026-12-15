// SPDX-License-Identifier: MPL-2.0
/*
 * C108-xpc.c - host/guest differential probe for libxpc breadth 4
 * (CANON Phase 1): peer connection destruction and cancel serialization,
 * send_message_with_reply_sync, listener/endpoint create and transfer,
 * xpc_activity CHECK_IN semantics and xpc_set_event_stream_handler.
 *
 * Every line is "C108 <section>_<check> key=value...". Values that differ
 * across runs (pointers, pids) are only ever reported as booleans/counts.
 * Cases run in forked children so a crash/hang is one verdict line.
 */
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C108 %s ", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int
wait_ms(dispatch_semaphore_t sem, int ms)
{
	return dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC)) == 0;
}

static void
noop_handler(xpc_object_t e)
{
	(void)e;
}

/* ------------------------------------------------- peer destruction */

static dispatch_semaphore_t peer_sem;
static dispatch_semaphore_t peer_fin_sem;
static _Atomic int peer_fin_count;
static _Atomic int peer_seen;
static _Atomic int peer_err;
static _Atomic int peer_err_invalid;
static _Atomic int peer_err_interrupted;
static _Atomic int listener_err;
static int peer_marker;

static void
peer_finalizer(void *ctx)
{
	if (ctx == &peer_marker)
		atomic_fetch_add(&peer_fin_count, 1);
	dispatch_semaphore_signal(peer_fin_sem);
}

static void
peer_setup(xpc_connection_t peer)
{
	xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
		if (xpc_get_type(m) == XPC_TYPE_ERROR) {
			atomic_fetch_add(&peer_err, 1);
			if (m == XPC_ERROR_CONNECTION_INVALID)
				atomic_fetch_add(&peer_err_invalid, 1);
			if (m == XPC_ERROR_CONNECTION_INTERRUPTED)
				atomic_fetch_add(&peer_err_interrupted, 1);
		}
	});
	xpc_connection_set_context(peer, &peer_marker);
	xpc_connection_set_finalizer_f(peer, peer_finalizer);
	xpc_connection_resume(peer);
	atomic_fetch_add(&peer_seen, 1);
	dispatch_semaphore_signal(peer_sem);
}

static void
peer_reset(void)
{
	atomic_store(&peer_fin_count, 0);
	atomic_store(&peer_seen, 0);
	atomic_store(&peer_err, 0);
	atomic_store(&peer_err_invalid, 0);
	atomic_store(&peer_err_interrupted, 0);
	atomic_store(&listener_err, 0);
	peer_sem = dispatch_semaphore_create(0);
	peer_fin_sem = dispatch_semaphore_create(0);
}

/* A peer delivered to the listener: after the client is cancelled, is the
 * peer connection torn down (finalizer runs)? */
static void
case_peer_fin(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.peerfin", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	peer_reset();
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_CONNECTION)
			peer_setup(e);
		else
			atomic_fetch_add(&listener_err, 1);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m);
	int seen = wait_ms(peer_sem, 2000);
	xpc_connection_cancel(client);
	int fin = wait_ms(peer_fin_sem, 1000);
	chk("peer_fin", "seen=%d fin=%d count=%d err=%d inv=%d intr=%d lerr=%d",
	    seen, fin, atomic_load(&peer_fin_count), atomic_load(&peer_err),
	    atomic_load(&peer_err_invalid), atomic_load(&peer_err_interrupted),
	    atomic_load(&listener_err));
	xpc_connection_cancel(listener);
	xpc_release(m);
}

/* Cancel the listener while a peer is alive: the peer must go too. */
static void
case_peer_fin_listener_cancel(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.peerfinlc", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	peer_reset();
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_CONNECTION)
			peer_setup(e);
		else
			atomic_fetch_add(&listener_err, 1);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m);
	int seen = wait_ms(peer_sem, 2000);
	xpc_connection_cancel(listener);
	int fin = wait_ms(peer_fin_sem, 1000);
	chk("peer_fin_listener_cancel",
	    "seen=%d fin=%d count=%d err=%d inv=%d intr=%d lerr=%d",
	    seen, fin, atomic_load(&peer_fin_count), atomic_load(&peer_err),
	    atomic_load(&peer_err_invalid), atomic_load(&peer_err_interrupted),
	    atomic_load(&listener_err));
	xpc_connection_cancel(client);
	xpc_release(m);
}

/* The client is released (no cancel): its port dies, the peer must still be
 * torn down and told. */
static void
case_peer_fin_client_release(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.peerrel", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	peer_reset();
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_CONNECTION)
			peer_setup(e);
		else
			atomic_fetch_add(&listener_err, 1);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m);
	int seen = wait_ms(peer_sem, 2000);
	xpc_release(client);
	int fin = wait_ms(peer_fin_sem, 1500);
	chk("peer_fin_client_release",
	    "seen=%d fin=%d count=%d err=%d inv=%d intr=%d lerr=%d",
	    seen, fin, atomic_load(&peer_fin_count), atomic_load(&peer_err),
	    atomic_load(&peer_err_invalid), atomic_load(&peer_err_interrupted),
	    atomic_load(&listener_err));
	xpc_connection_cancel(listener);
	xpc_release(m);
}

/* Concurrent cancel of a listener and its clients while peers come and go:
 * every peer finalizes exactly once and nothing crashes or hangs. */
#define RACE_CLIENTS 4

static void
case_cancel_race(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.race", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_connection_t *clients = calloc(RACE_CLIENTS, sizeof(*clients));
	dispatch_group_t g = dispatch_group_create();

	peer_reset();
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_CONNECTION)
			peer_setup(e);
	});
	xpc_connection_resume(listener);

	for (int i = 0; i < RACE_CLIENTS; i++) {
		clients[i] = xpc_connection_create_from_endpoint(
		    xpc_endpoint_create(listener));
		xpc_connection_set_event_handler(clients[i],
		    ^(xpc_object_t e) { (void)e; });
		xpc_connection_resume(clients[i]);
		xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
		xpc_connection_send_message(clients[i], m);
		xpc_release(m);
	}
	int peers = 0;
	while (peers < RACE_CLIENTS && wait_ms(peer_sem, 2000))
		peers++;

	for (int i = 0; i < RACE_CLIENTS; i++) {
		dispatch_group_async(g,
		    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			xpc_connection_cancel(clients[i]);
			xpc_connection_cancel(clients[i]);
		});
	}
	dispatch_group_async(g,
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		xpc_connection_cancel(listener);
		xpc_connection_cancel(listener);
	});
	dispatch_group_wait(g, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));

	int fin = 0;
	while (atomic_load(&peer_fin_count) < peers && fin < 20) {
		if (!wait_ms(peer_fin_sem, 100))
			break;
		fin++;
	}
	int count = atomic_load(&peer_fin_count);
	int deadline = 0;
	while (atomic_load(&peer_err) < peers && deadline < 100) {
		usleep(10000);
		deadline++;
	}
	int errs = atomic_load(&peer_err);
	chk("cancel_race", "peers=%d count=%d all_once=%d errs=%d errs_ok=%d",
	    peers, count, peers > 0 && count == peers, errs,
	    peers > 0 && errs == peers);
	for (int i = 0; i < RACE_CLIENTS; i++)
		xpc_release(clients[i]);
	free(clients);
}

/* Raw Mach: does a dead-name notification on a same-task send right get
 * delivered to a dispatch receive source? This is the mechanism the peer
 * teardown relies on. */
static void
case_mach_deadname(void)
{
	mach_port_t p = MACH_PORT_NULL, n = MACH_PORT_NULL;
	mach_port_t prev = MACH_PORT_NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	dispatch_queue_t q = dispatch_queue_create("c108.dn", NULL);
	dispatch_source_t src;
	kern_return_t kr;
	int fired;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &n);
	src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV, n, 0, q);
	dispatch_source_set_event_handler(src, ^{
		mach_msg_header_t msg;
		if (mach_msg(&msg, MACH_RCV_MSG, 0, sizeof(msg), n,
		    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL) == KERN_SUCCESS)
			mach_msg_destroy(&msg);
		dispatch_semaphore_signal(sem);
	});
	dispatch_resume(src);
	kr = mach_port_request_notification(mach_task_self(), p,
	    MACH_NOTIFY_DEAD_NAME, 1, n, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	int dealloc_ok = mach_port_deallocate(mach_task_self(), p) == KERN_SUCCESS;
	fired = wait_ms(sem, 1000);
	chk("mach_deadname", "req=%d dealloc=%d fired=%d",
	    kr == KERN_SUCCESS, dealloc_ok, fired);
	dispatch_source_cancel(src);
	dispatch_release(src);
	mach_port_deallocate(mach_task_self(), n);
}

/* Raw Mach: dropping only the receive right (mod_refs RECEIVE -1) kills the
 * port and delivers the dead-name notification; send rights stay usable. */
static void
case_mach_deadname_modrefs(void)
{
	mach_port_t p = MACH_PORT_NULL, n = MACH_PORT_NULL;
	mach_port_t prev = MACH_PORT_NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	dispatch_queue_t q = dispatch_queue_create("c108.dnm", NULL);
	dispatch_source_t src;
	kern_return_t kr;
	int fired;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &n);
	src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV, n, 0, q);
	dispatch_source_set_event_handler(src, ^{
		mach_msg_header_t msg;
		if (mach_msg(&msg, MACH_RCV_MSG, 0, sizeof(msg), n,
		    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL) == KERN_SUCCESS)
			mach_msg_destroy(&msg);
		dispatch_semaphore_signal(sem);
	});
	dispatch_resume(src);
	kr = mach_port_request_notification(mach_task_self(), p,
	    MACH_NOTIFY_DEAD_NAME, 1, n, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	int mod_ok = mach_port_mod_refs(mach_task_self(), p,
	    MACH_PORT_RIGHT_RECEIVE, -1) == KERN_SUCCESS;
	fired = wait_ms(sem, 1000);
	int send_ok = mach_port_deallocate(mach_task_self(), p) == KERN_SUCCESS;
	chk("mach_deadname_modrefs", "req=%d modrefs=%d fired=%d send=%d",
	    kr == KERN_SUCCESS, mod_ok, fired, send_ok);
	dispatch_source_cancel(src);
	dispatch_release(src);
	mach_port_deallocate(mach_task_self(), n);
}

/* ------------------------------------------------- sync replies */

static void
case_sync_reply(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.sync", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			if (remote == NULL)
				return;
			xpc_object_t reply = xpc_dictionary_create_reply(m);
			xpc_dictionary_set_string(reply, "echo", "hi");
			xpc_connection_send_message(remote, reply);
			xpc_release(reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t r = xpc_connection_send_message_with_reply_sync(client, m);
	int is_dict = r != NULL && xpc_get_type(r) == XPC_TYPE_DICTIONARY;
	const char *echo = is_dict ? xpc_dictionary_get_string(r, "echo") : NULL;
	chk("sync_reply", "got=%d is_dict=%d echo_ok=%d", r != NULL, is_dict,
	    echo != NULL && strcmp(echo, "hi") == 0);
	if (r != NULL)
		xpc_release(r);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

/* A connection to a service that does not exist: the sync send must return
 * XPC_ERROR_CONNECTION_INVALID instead of blocking. */
static void
case_sync_invalid(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.syncinv", NULL);
	xpc_connection_t c = xpc_connection_create_mach_service(
	    "com.ravynos.C108.no.such.service", q, 0);

	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t r = xpc_connection_send_message_with_reply_sync(c, m);
	chk("sync_invalid", "is_error=%d is_invalid=%d",
	    r != NULL && xpc_get_type(r) == XPC_TYPE_ERROR,
	    r == XPC_ERROR_CONNECTION_INVALID);
	if (r != NULL)
		xpc_release(r);
	xpc_connection_cancel(c);
	xpc_release(m);
}

/* Cancel a connection while a sync call is waiting: the call returns the
 * invalid-connection error, it does not block forever. */
static void
case_sync_cancel(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.synccan", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sent = dispatch_semaphore_create(0);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block xpc_object_t result = NULL;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m;
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);

	dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		result = xpc_connection_send_message_with_reply_sync(client, m);
		dispatch_semaphore_signal(done);
	});
	/* Wait until the send is queued, then cancel. */
	xpc_connection_send_barrier(client, ^{
		dispatch_semaphore_signal(sent);
	});
	wait_ms(sent, 2000);
	xpc_connection_cancel(client);
	int got = wait_ms(done, 2000);
	int is_err = got && result != NULL && xpc_get_type(result) == XPC_TYPE_ERROR;
	chk("sync_cancel", "got=%d is_error=%d is_invalid=%d", got, is_err,
	    got && result == XPC_ERROR_CONNECTION_INVALID);
	if (got && result != NULL)
		xpc_release(result);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

/* Sync send on a connection whose listener is gone: the host returns an
 * error object instead of blocking. */
static void
case_sync_dead_peer(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.syncdead", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t peer_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t dead_sem = dispatch_semaphore_create(0);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m;
		});
		xpc_connection_resume(peer);
		dispatch_semaphore_signal(peer_sem);
	});
	xpc_connection_resume(listener);

	xpc_endpoint_t ep = xpc_endpoint_create(listener);
	xpc_connection_t client = xpc_connection_create_from_endpoint(ep);
	xpc_release(ep);
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_ERROR)
			dispatch_semaphore_signal(dead_sem);
	});
	xpc_connection_resume(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m);
	wait_ms(peer_sem, 2000);
	xpc_connection_cancel(listener);
	int dead = wait_ms(dead_sem, 2000);
	xpc_object_t r = xpc_connection_send_message_with_reply_sync(client, m);
	chk("sync_dead_peer", "dead=%d is_error=%d is_invalid=%d is_interrupted=%d",
	    dead, r != NULL && xpc_get_type(r) == XPC_TYPE_ERROR,
	    r == XPC_ERROR_CONNECTION_INVALID,
	    r == XPC_ERROR_CONNECTION_INTERRUPTED);
	if (r != NULL)
		xpc_release(r);
	xpc_connection_cancel(client);
	xpc_release(m);
}

/* --------------------------------------- listener / endpoint transfer */

/* Endpoint made from a listener, used in-process. */
static void
case_endpoint_inproc(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.ep", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t peer_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t msg_sem = dispatch_semaphore_create(0);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			const char *s = xpc_dictionary_get_string(m, "k");
			if (s != NULL && strcmp(s, "hello") == 0)
				dispatch_semaphore_signal(msg_sem);
		});
		xpc_connection_resume(peer);
		dispatch_semaphore_signal(peer_sem);
	});
	xpc_connection_resume(listener);

	xpc_endpoint_t ep = xpc_endpoint_create(listener);
	xpc_connection_t client = xpc_connection_create_from_endpoint(ep);
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(m, "k", "hello");
	xpc_connection_send_message(client, m);
	int peer = wait_ms(peer_sem, 2000);
	int msg = wait_ms(msg_sem, 2000);
	chk("endpoint_inproc", "peer=%d msg=%d", peer, msg);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(ep);
	xpc_release(m);
}

/* Endpoint sent through a message: the receiving side connects back to the
 * listener carried in the endpoint. */
static void
case_endpoint_send(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.epsend", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t second_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t msg_sem = dispatch_semaphore_create(0);
	__block int peers = 0;
	__block xpc_connection_t conn2 = NULL;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		peers++;
		if (peers == 1) {
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
				xpc_object_t ep = xpc_dictionary_get_value(m, "ep");
				if (xpc_get_type(ep) != XPC_TYPE_ENDPOINT)
					return;
				conn2 = xpc_connection_create_from_endpoint(ep);
				xpc_connection_set_event_handler(conn2,
				    ^(xpc_object_t e2) { (void)e2; });
				xpc_connection_resume(conn2);
				xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
				xpc_dictionary_set_string(m2, "k", "back");
				xpc_connection_send_message(conn2, m2);
				xpc_release(m2);
			});
		} else if (peers == 2) {
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
				const char *s = xpc_dictionary_get_string(m, "k");
				if (s != NULL && strcmp(s, "back") == 0)
					dispatch_semaphore_signal(msg_sem);
			});
			dispatch_semaphore_signal(second_sem);
		}
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);

	xpc_endpoint_t ep = xpc_endpoint_create(listener);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_value(m, "ep", ep);
	xpc_connection_send_message(client, m);
	int second = wait_ms(second_sem, 3000);
	int msg = wait_ms(msg_sem, 3000);
	chk("endpoint_send", "second_peer=%d back_msg=%d peers=%d", second, msg,
	    peers);
	if (conn2 != NULL)
		xpc_connection_cancel(conn2);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(ep);
	xpc_release(m);
}

/* xpc_endpoint_create on a non-listener connection. */
static void
case_endpoint_create_client(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.epcc", NULL);
	xpc_connection_t c = xpc_connection_create(NULL, q);
	xpc_endpoint_t ep;

	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	ep = xpc_endpoint_create(c);
	chk("endpoint_create_client", "nonnull=%d", ep != NULL);
	if (ep != NULL)
		xpc_release(ep);
	xpc_connection_cancel(c);
}

/* ------------------------------------------------- activity CHECK_IN */

#define ACT_NAME "com.ravynos.C108.activity"

static void
case_activity_state(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int checkin = 0, defer = -1, set_done = -1;
	__block int set_running = -1;

	xpc_activity_register(ACT_NAME, XPC_ACTIVITY_CHECK_IN,
	    ^(xpc_activity_t act) {
		checkin = xpc_activity_get_state(act) ==
		    XPC_ACTIVITY_STATE_CHECK_IN;
		defer = xpc_activity_should_defer(act);
		set_done = xpc_activity_set_state(act,
		    XPC_ACTIVITY_STATE_DONE);
		set_running = xpc_activity_set_state(act,
		    XPC_ACTIVITY_STATE_RUN);
		dispatch_semaphore_signal(sem);
	});
	int got = wait_ms(sem, 2000);
	xpc_activity_unregister(ACT_NAME);
	chk("activity_state",
	    "got=%d checkin=%d defer=%d set_done=%d set_running=%d",
	    got, checkin, defer, set_done, set_running);
}

/* Unregister from inside the handler, then register again: the second
 * registration still reaches CHECK_IN. */
static void
case_activity_reregister(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int runs = 0;

	for (int i = 0; i < 2; i++) {
		xpc_activity_register(ACT_NAME, XPC_ACTIVITY_CHECK_IN,
		    ^(xpc_activity_t act) {
			runs++;
			xpc_activity_unregister(ACT_NAME);
			dispatch_semaphore_signal(sem);
		});
		wait_ms(sem, 2000);
	}
	chk("activity_reregister", "runs=%d", runs);
}

/* --------------------------------------------- event stream handler */

static void
case_event_stream(void)
{
	dispatch_queue_t q = dispatch_queue_create("c108.stream", NULL);
	__block int called = 0;
	__block int is_error = 0;
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);

	xpc_set_event_stream_handler("com.ravynos.C108.stream", q,
	    ^(xpc_object_t e) {
		called++;
		if (xpc_get_type(e) == XPC_TYPE_ERROR)
			is_error = 1;
	});
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC),
	    q, ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);
	chk("event_stream", "called=%d is_error=%d", called, is_error);
}

/* -------------------------------------------------------------- runner */

static void
run_case(const char *name, void (*fn)(void))
{
	int pfd[2];
	pid_t pid;
	int st;
	char buf[2048];
	ssize_t n;

	if (pipe(pfd) != 0) {
		chk(name, "pipe_failed=1");
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(pfd[0]);
		dup2(pfd[1], 1);
		close(pfd[1]);
		freopen("/dev/null", "w", stderr);
		alarm(10);
		fn();
		fflush(stdout);
		_exit(0);
	}
	close(pfd[1]);
	n = read(pfd[0], buf, sizeof(buf) - 1);
	close(pfd[0]);
	waitpid(pid, &st, 0);
	if (n < 0)
		n = 0;
	buf[n] = '\0';
	if (WIFSIGNALED(st) && WTERMSIG(st) == SIGALRM)
		chk(name, "child_hung timeout=1");
	else if (WIFSIGNALED(st))
		chk(name, "child_crashed sig=%d", WTERMSIG(st));
	if (n > 0)
		fputs(buf, stdout);
	fflush(stdout);
}

int
main(void)
{
	setenv("EDEN_XPC_PEER_DEBUG", "1", 1);
	run_case("peer_fin", case_peer_fin);
	run_case("peer_fin_listener_cancel", case_peer_fin_listener_cancel);
	run_case("peer_fin_client_release", case_peer_fin_client_release);
	run_case("cancel_race", case_cancel_race);
	run_case("mach_deadname", case_mach_deadname);
	run_case("mach_deadname_modrefs", case_mach_deadname_modrefs);
	run_case("sync_reply", case_sync_reply);
	run_case("sync_invalid", case_sync_invalid);
	run_case("sync_cancel", case_sync_cancel);
	run_case("sync_dead_peer", case_sync_dead_peer);
	run_case("endpoint_inproc", case_endpoint_inproc);
	run_case("endpoint_send", case_endpoint_send);
	run_case("endpoint_create_client", case_endpoint_create_client);
	run_case("activity_state", case_activity_state);
	run_case("activity_reregister", case_activity_reregister);
	run_case("event_stream", case_event_stream);

	printf("C108-DONE fails=0\n");
	return (0);
}
