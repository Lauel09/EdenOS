// SPDX-License-Identifier: MPL-2.0
/*
 * C119-xpc.c - host/guest differential probe for libxpc breadth 8
 * (CANON Phase 1). Every line is "C119 <section> key=value...".
 * Cases run in forked children so a crash/hang is one verdict line;
 * host misuse traps (SIGTRAP) are pinned as CRASH lines. Values
 * that differ across runs (pointers, pids) are booleans only.
 * Children discard stderr so Eden's fatal-signal dump does not
 * leak into the byte-compared output.
 * Sources: SDK xpc/listener.h, session.h, XPC.swiftmodule
 * package.swiftinterface; host explores out/C119/explore*-host.txt.
 */
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <xpc/xpc.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef __XPC_SESSION_H__
typedef struct xpc_object *xpc_session_t;
typedef struct xpc_object *xpc_listener_t;
typedef struct xpc_object *xpc_rich_error_t;
#endif
extern xpc_listener_t xpc_listener_create(const char *, dispatch_queue_t, uint64_t, void (^)(xpc_session_t), xpc_rich_error_t *);
extern xpc_listener_t xpc_listener_create_anonymous(dispatch_queue_t, uint64_t, void (^)(xpc_session_t), xpc_rich_error_t *);
extern xpc_endpoint_t xpc_listener_create_endpoint(xpc_listener_t);
extern void xpc_listener_set_incoming_session_handler(xpc_listener_t, void (^)(xpc_session_t));
extern char *xpc_listener_copy_description(xpc_listener_t);
extern bool xpc_listener_activate(xpc_listener_t, xpc_rich_error_t *);
extern void xpc_listener_cancel(xpc_listener_t);
extern void xpc_listener_reject_peer(xpc_session_t, const char *);
extern xpc_session_t xpc_session_create_xpc_endpoint(xpc_endpoint_t, dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern char *xpc_session_copy_description(xpc_session_t);
extern bool xpc_session_activate(xpc_session_t, xpc_rich_error_t *);
extern void xpc_session_cancel(xpc_session_t);
extern xpc_rich_error_t xpc_session_send_message(xpc_session_t, xpc_object_t);
extern xpc_object_t xpc_session_send_message_with_reply_sync(xpc_session_t, xpc_object_t, xpc_rich_error_t *);
extern void xpc_session_set_incoming_message_handler(xpc_session_t, void (^)(xpc_object_t));
extern void xpc_session_set_cancel_handler(xpc_session_t, void (^)(xpc_rich_error_t));
extern void xpc_session_set_target_queue(xpc_session_t, dispatch_queue_t);
extern char *xpc_rich_error_copy_description(xpc_rich_error_t);
extern bool xpc_is_xpcservice(void);
extern void xpc_transaction_begin(void);
extern void xpc_transaction_end(void);
extern bool xpc_transaction_try_exit_clean(void);

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C119 %s ", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int
wait_ms(dispatch_semaphore_t sem, int ms)
{
	return (dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC)) == 0);
}

static xpc_session_t
mk_ep_sess(uint64_t flags)
{
	dispatch_queue_t q = dispatch_queue_create("c119.listen", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	xpc_connection_t l = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(l, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_set_event_handler((xpc_connection_t)e,
		    ^(xpc_object_t m) { (void)m; });
		xpc_connection_resume((xpc_connection_t)e);
		dispatch_semaphore_signal(sem);
	});
	xpc_connection_resume(l);
	return (xpc_session_create_xpc_endpoint(xpc_endpoint_create(l),
	    dispatch_get_global_queue(0, 0), flags, NULL));
}

static void
case_anon_active(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int stage = 0;
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.anon", NULL), 0,
	    ^(xpc_session_t peer) {
		stage = 1;
		xpc_session_set_incoming_message_handler(peer,
		    ^(xpc_object_t m) {
			(void)m;
			stage = 2;
			dispatch_semaphore_signal(sem);
		    });
	    }, &err);
	xpc_endpoint_t ep = l ? xpc_listener_create_endpoint(l) : NULL;
	char *d = l ? xpc_listener_copy_description(l) : NULL;
	xpc_session_t cs = ep ? xpc_session_create_xpc_endpoint(ep,
	    dispatch_get_global_queue(0, 0), 0, NULL) : NULL;
	xpc_rich_error_t se = cs ? xpc_session_send_message(cs,
	    xpc_dictionary_create(NULL, NULL, 0)) : NULL;
	int w = wait_ms(sem, 3000);

	chk("anon_active", "nonnull=%d err_null=%d desc=[%s] ep=%d sess=%d "
	    "serr_null=%d waited=%d stage=%d",
	    l != NULL, err == NULL, d ? d : "(null)", ep != NULL,
	    cs != NULL, se == NULL, w, stage);
}

static void
case_anon_inactive(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int stage = 0;
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.anoni", NULL), 1,
	    ^(xpc_session_t peer) {
		stage = 1;
		xpc_session_set_incoming_message_handler(peer,
		    ^(xpc_object_t m) {
			(void)m;
			stage = 2;
			dispatch_semaphore_signal(sem);
		    });
	    }, &err);
	char *d0 = l ? xpc_listener_copy_description(l) : NULL;
	bool act = l ? xpc_listener_activate(l, &err) : false;
	char *d1 = l ? xpc_listener_copy_description(l) : NULL;
	xpc_endpoint_t ep = l ? xpc_listener_create_endpoint(l) : NULL;
	xpc_session_t cs = ep ? xpc_session_create_xpc_endpoint(ep,
	    dispatch_get_global_queue(0, 0), 0, NULL) : NULL;
	xpc_rich_error_t se = cs ? xpc_session_send_message(cs,
	    xpc_dictionary_create(NULL, NULL, 0)) : NULL;
	int w = wait_ms(sem, 3000);

	chk("anon_inactive", "desc0=[%s] act=%d desc1=[%s] sess=%d "
	    "serr_null=%d waited=%d stage=%d",
	    d0 ? d0 : "(null)", act, d1 ? d1 : "(null)", cs != NULL,
	    se == NULL, w, stage);
}

static void
case_anon_replace(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int which = 0;
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.anonr", NULL), 1,
	    ^(xpc_session_t peer) {
		which = 1;
		xpc_session_set_incoming_message_handler(peer,
		    ^(xpc_object_t m) { (void)m; });
		dispatch_semaphore_signal(sem);
	    }, &err);

	if (l != NULL)
		xpc_listener_set_incoming_session_handler(l,
		    ^(xpc_session_t peer) {
			which = 2;
			xpc_session_set_incoming_message_handler(peer,
			    ^(xpc_object_t m) { (void)m; });
			dispatch_semaphore_signal(sem);
		    });
	bool act = l ? xpc_listener_activate(l, &err) : false;
	xpc_endpoint_t ep = l ? xpc_listener_create_endpoint(l) : NULL;
	xpc_session_t cs = ep ? xpc_session_create_xpc_endpoint(ep,
	    dispatch_get_global_queue(0, 0), 0, NULL) : NULL;
	xpc_rich_error_t se = cs ? xpc_session_send_message(cs,
	    xpc_dictionary_create(NULL, NULL, 0)) : NULL;
	int w = wait_ms(sem, 3000);

	chk("anon_replace", "act=%d serr_null=%d waited=%d which=%d",
	    act, se == NULL, w, which);
}

static void
case_anon_cancel(void)
{
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.anoncan", NULL), 1,
	    ^(xpc_session_t p) { (void)p; }, &err);
	char *d0 = l ? xpc_listener_copy_description(l) : NULL;

	if (l != NULL)
		xpc_listener_cancel(l);
	char *d1 = l ? xpc_listener_copy_description(l) : NULL;
	xpc_endpoint_t ep = l ? xpc_listener_create_endpoint(l) : NULL;

	chk("anon_cancel", "desc0=[%s] desc1=[%s] ep_after_cancel=%d",
	    d0 ? d0 : "(null)", d1 ? d1 : "(null)", ep != NULL);
}

static void
case_anon_oldclient(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int stage = 0;
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.anonold", NULL), 0,
	    ^(xpc_session_t peer) {
		stage = 1;
		xpc_session_set_incoming_message_handler(peer,
		    ^(xpc_object_t m) {
			(void)m;
			stage = 2;
			dispatch_semaphore_signal(sem);
		    });
	    }, &err);
	xpc_endpoint_t ep = l ? xpc_listener_create_endpoint(l) : NULL;
	xpc_connection_t cc = ep ? xpc_connection_create_from_endpoint(ep)
	    : NULL;

	if (cc != NULL) {
		xpc_connection_set_event_handler(cc,
		    ^(xpc_object_t e) { (void)e; });
		xpc_connection_resume(cc);
		xpc_connection_send_message(cc,
		    xpc_dictionary_create(NULL, NULL, 0));
	}
	int w = wait_ms(sem, 3000);

	chk("anon_oldclient", "cc=%d waited=%d stage=%d", cc != NULL, w, stage);
}

static void
case_named_ep(void)
{
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create("com.c119.bogus-svc",
	    dispatch_queue_create("c119.named", NULL), 1,
	    ^(xpc_session_t s) { (void)s; }, &err);
	xpc_endpoint_t ep = l ? xpc_listener_create_endpoint(l) : NULL;
	char *d0 = l ? xpc_listener_copy_description(l) : NULL;

	/* Activation of a named listener is not pinned: the host refuses
	 * it in a plain process (error 141) but Eden's bootstrap lets the
	 * process check the name in, so it activates. Documented in
	 * Docs/compat/C119.md. */
	chk("named_ep", "ep=%d desc0=[%s] create_err_null=%d",
	    ep != NULL, d0 ? d0 : "(null)", err == NULL);
}

static void
case_reject_peer(void)
{
	__block int stage = 0;
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.reject", NULL), 0,
	    ^(xpc_session_t peer) {
		stage = 1;
		xpc_listener_reject_peer(peer, "c119-nope");
	    }, &err);
	xpc_endpoint_t ep = l ? xpc_listener_create_endpoint(l) : NULL;
	xpc_session_t cs = ep ? xpc_session_create_xpc_endpoint(ep,
	    dispatch_get_global_queue(0, 0), 0, NULL) : NULL;
	xpc_rich_error_t serr = NULL;
	xpc_object_t reply = cs ?
	    xpc_session_send_message_with_reply_sync(cs,
	    xpc_dictionary_create(NULL, NULL, 0), &serr) : NULL;

	chk("reject_peer", "stage=%d reply_null=%d serr_null=%d",
	    stage, reply == NULL, serr == NULL);
}

static void
case_is_xpcservice(void)
{
	chk("is_xpcservice", "v=%d", xpc_is_xpcservice());
}

static void
case_conn_async_rc(void)
{
	xpc_connection_t c = xpc_connection_create("com.apple.cfprefsd",
	    dispatch_get_global_queue(0, 0));
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int got = 0;
	__block xpc_object_t reply = NULL;
	const char *errstr = NULL;

	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	xpc_connection_send_message_with_reply(c,
	    xpc_dictionary_create(NULL, NULL, 0),
	    dispatch_get_global_queue(0, 0), ^(xpc_object_t r) {
		got = 1;
		reply = r;
		dispatch_semaphore_signal(sem);
	    });
	xpc_connection_cancel(c);
	int w = wait_ms(sem, 3000);

	if (reply != NULL && xpc_get_type(reply) == XPC_TYPE_ERROR)
		errstr = xpc_dictionary_get_string(reply,
		    "XPCErrorDescription");
	chk("conn_async_rc", "waited=%d got=%d is_error=%d errdesc=[%s]",
	    w, got, reply != NULL && xpc_get_type(reply) == XPC_TYPE_ERROR,
	    errstr ? errstr : "(null)");
}

static void
case_tx_cancel_edges(void)
{
	xpc_transaction_begin();
	xpc_transaction_begin();
	xpc_transaction_end();
	bool t = xpc_transaction_try_exit_clean();

	xpc_transaction_end();
	xpc_session_t s = mk_ep_sess(1);
	__block const char *which = "none";
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);

	if (s != NULL) {
		xpc_session_set_cancel_handler(s,
		    ^(xpc_rich_error_t e) {
			(void)e;
			which = "A";
			dispatch_semaphore_signal(sem);
		    });
		xpc_session_set_cancel_handler(s,
		    ^(xpc_rich_error_t e) {
			(void)e;
			which = "B";
			dispatch_semaphore_signal(sem);
		    });
		xpc_session_activate(s, NULL);
		xpc_session_cancel(s);
	}
	int w = wait_ms(sem, 3000);

	chk("tx_cancel_edges", "tx_try_2begin1end=%d sess_cancel_waited=%d "
	    "which=%s", t, w, which);
}

/* ---- host misuse traps (SIGTRAP), pinned as CRASH lines ---- */

static void
case_trap_sess_set_incoming(void)
{
	xpc_session_t s = mk_ep_sess(1);

	xpc_session_set_incoming_message_handler(s,
	    ^(xpc_object_t m) { (void)m; });
	bool a = xpc_session_activate(s, NULL);
	chk("trap_sess_set_incoming", "pre=1 act=%d", a);
	xpc_session_set_incoming_message_handler(s,
	    ^(xpc_object_t m) { (void)m; });
	chk("trap_sess_set_incoming", "survived=1");
}

static void
case_trap_sess_set_cancel(void)
{
	xpc_session_t s = mk_ep_sess(0);

	chk("trap_sess_set_cancel", "pre=1 sess=%d", s != NULL);
	xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t e) { (void)e; });
	chk("trap_sess_set_cancel", "survived=1");
}

static void
case_trap_sess_set_queue(void)
{
	xpc_session_t s = mk_ep_sess(0);

	chk("trap_sess_set_queue", "pre=1 sess=%d", s != NULL);
	xpc_session_set_target_queue(s, dispatch_get_global_queue(0, 0));
	chk("trap_sess_set_queue", "survived=1");
}

static void
case_trap_sess_double_act(void)
{
	xpc_session_t s = mk_ep_sess(0);

	chk("trap_sess_double_act", "pre=1 sess=%d", s != NULL);
	bool a = xpc_session_activate(s, NULL);
	chk("trap_sess_double_act", "second=%d", a);
}

static void
case_trap_sess_cancel_act(void)
{
	xpc_session_t s = mk_ep_sess(1);
	bool a1 = xpc_session_activate(s, NULL);

	xpc_session_cancel(s);
	chk("trap_sess_cancel_act", "pre=1 a1=%d", a1);
	bool a2 = xpc_session_activate(s, NULL);
	chk("trap_sess_cancel_act", "second=%d", a2);
}

static void
case_trap_listener_double_act(void)
{
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.trapda", NULL), 0,
	    ^(xpc_session_t p) { (void)p; }, &err);

	chk("trap_listener_double_act", "pre=1 listener=%d", l != NULL);
	bool a = xpc_listener_activate(l, &err);
	chk("trap_listener_double_act", "second=%d", a);
}

static void
case_trap_listener_set_handler(void)
{
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.trapsh", NULL), 0,
	    ^(xpc_session_t p) { (void)p; }, &err);

	chk("trap_listener_set_handler", "pre=1 listener=%d", l != NULL);
	xpc_listener_set_incoming_session_handler(l,
	    ^(xpc_session_t p) { (void)p; });
	chk("trap_listener_set_handler", "survived=1");
}

static void
case_trap_listener_cancel_act(void)
{
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.trapca", NULL), 1,
	    ^(xpc_session_t p) { (void)p; }, &err);

	if (l != NULL)
		xpc_listener_cancel(l);
	chk("trap_listener_cancel_act", "pre=1 listener=%d", l != NULL);
	bool a = xpc_listener_activate(l, &err);
	chk("trap_listener_cancel_act", "second=%d", a);
}

static void
case_trap_null_handler(void)
{
	xpc_rich_error_t err = NULL;
	xpc_listener_t l = xpc_listener_create_anonymous(
	    dispatch_queue_create("c119.trapnull", NULL), 1, NULL, &err);

	chk("trap_null_handler", "survived listener_nonnull=%d", l != NULL);
}

typedef void (*case_fn)(void);

static const struct {
	const char *name;
	case_fn fn;
} cases[] = {
	{ "anon_active", case_anon_active },
	{ "anon_inactive", case_anon_inactive },
	{ "anon_replace", case_anon_replace },
	{ "anon_cancel", case_anon_cancel },
	{ "anon_oldclient", case_anon_oldclient },
	{ "named_ep", case_named_ep },
	{ "reject_peer", case_reject_peer },
	{ "is_xpcservice", case_is_xpcservice },
	{ "conn_async_rc", case_conn_async_rc },
	{ "tx_cancel_edges", case_tx_cancel_edges },
	{ "trap_sess_set_incoming", case_trap_sess_set_incoming },
	{ "trap_sess_set_cancel", case_trap_sess_set_cancel },
	{ "trap_sess_set_queue", case_trap_sess_set_queue },
	{ "trap_sess_double_act", case_trap_sess_double_act },
	{ "trap_sess_cancel_act", case_trap_sess_cancel_act },
	{ "trap_listener_double_act", case_trap_listener_double_act },
	{ "trap_listener_set_handler", case_trap_listener_set_handler },
	{ "trap_listener_cancel_act", case_trap_listener_cancel_act },
	{ "trap_null_handler", case_trap_null_handler },
};

int
main(void)
{
	size_t i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("C119-BEGIN\n");
	fflush(stdout);
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		pid_t pid = fork();

		if (pid == 0) {
			int fd = open("/dev/null", O_WRONLY);

			if (fd >= 0) {
				dup2(fd, 2);
				close(fd);
			}
			alarm(15);
			cases[i].fn();
			fflush(stdout);
			_exit(0);
		}
		{
			int st = 0;

			waitpid(pid, &st, 0);
			if (WIFSIGNALED(st))
				printf("C119 %s CRASH sig=%d\n", cases[i].name,
				    WTERMSIG(st));
			else if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
				printf("C119 %s EXIT st=%d\n", cases[i].name, st);
			fflush(stdout);
		}
	}
	printf("C119-DONE fails=0\n");
	return (0);
}
