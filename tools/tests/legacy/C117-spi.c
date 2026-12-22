// SPDX-License-Identifier: MPL-2.0
/*
 * C117-spi.c - host/guest differential probe for the libxpc session
 * SPI slice (CANON Phase 1): _xpc_session_create_from_connection_4SWIFT
 * and _xpc_session_get_peer_audit_token_4SWIFT. Every line is
 * "C117SPI <case> key=value...". Cases run in forked children.
 * Host-trap shapes (sync reply on a from-connection session,
 * extract_connection, misuse_info outside a debugger) excluded.
 */
#include <dispatch/dispatch.h>
#include <errno.h>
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
typedef struct xpc_object *xpc_rich_error_t;
#endif
extern xpc_session_t xpc_session_create_xpc_endpoint(xpc_endpoint_t, dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern char *xpc_session_copy_description(xpc_session_t);
extern void xpc_session_cancel(xpc_session_t);
extern bool xpc_session_activate(xpc_session_t, xpc_rich_error_t *);
extern xpc_rich_error_t xpc_session_send_message(xpc_session_t, xpc_object_t);
extern xpc_object_t xpc_dictionary_create_empty(void);
extern audit_token_t _xpc_session_get_peer_audit_token_4SWIFT(xpc_session_t);
extern xpc_session_t _xpc_session_create_from_connection_4SWIFT(xpc_connection_t, dispatch_queue_t, uint64_t, void (^)(xpc_object_t), void (^)(xpc_rich_error_t), xpc_rich_error_t *);

static void
chk(const char *n, const char *f, ...)
{
	va_list ap;

	printf("C117SPI %s ", n);
	va_start(ap, f);
	vprintf(f, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int
wait_ms(dispatch_semaphore_t s, int ms)
{
	return (dispatch_semaphore_wait(s,
	    dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC)) == 0);
}

/* Listener whose peers record "mark" messages onto msem. */
static xpc_connection_t
mk_listener(dispatch_queue_t q, dispatch_semaphore_t msem)
{
	xpc_connection_t l = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(l, ^(xpc_object_t e) {
		xpc_connection_t peer;

		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_dictionary_get_string(m, "mark") != NULL &&
			    msem != NULL)
				dispatch_semaphore_signal(msem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(l);
	return (l);
}

static xpc_connection_t
mk_client(xpc_connection_t listener)
{
	xpc_connection_t client =
	    xpc_connection_create_from_endpoint(xpc_endpoint_create(listener));

	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	return (client);
}

static xpc_session_t
mk_fc_session(xpc_connection_t client, uint64_t flags, xpc_rich_error_t *err)
{
	return (_xpc_session_create_from_connection_4SWIFT(client,
	    dispatch_get_global_queue(0, 0), flags,
	    ^(xpc_object_t m) { (void)m; },
	    ^(xpc_rich_error_t e) { (void)e; }, err));
}

static void
c_fc_create(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117spi.fc.listen", NULL);
	xpc_connection_t client = mk_client(mk_listener(q, NULL));
	xpc_rich_error_t err = NULL;
	xpc_session_t s = mk_fc_session(client, 0, &err);
	char *d = s != NULL ? xpc_session_copy_description(s) : NULL;

	chk("fc_create", "sess=%d err_null=%d desc=%s", s != NULL, err == NULL,
	    d != NULL ? d : "(null)");
}

static void
c_fc_send(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117spi.fs.listen", NULL);
	dispatch_semaphore_t msem = dispatch_semaphore_create(0);
	xpc_connection_t client = mk_client(mk_listener(q, msem));
	xpc_session_t s = mk_fc_session(client, 0, NULL);
	xpc_object_t out;
	xpc_rich_error_t se;
	int got = 0;

	if (s != NULL) {
		out = xpc_dictionary_create_empty();
		xpc_dictionary_set_string(out, "mark", "1");
		se = xpc_session_send_message(s, out);
		got = wait_ms(msem, 3000);
		chk("fc_send", "sess=%d send_err_null=%d got=%d", s != NULL,
		    se == NULL, got);
	} else {
		chk("fc_send", "sess=0 send_err_null=0 got=0");
	}
}

static void
c_fc_audit(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117spi.fa.listen", NULL);
	xpc_connection_t client = mk_client(mk_listener(q, NULL));
	xpc_session_t s = mk_fc_session(client, 0, NULL);
	audit_token_t t;
	uint32_t sum = 0;
	int i;

	memset(&t, 0xA5, sizeof(t));
	if (s != NULL)
		t = _xpc_session_get_peer_audit_token_4SWIFT(s);
	for (i = 0; i < 8; i++)
		sum += t.val[i];
	chk("fc_audit", "sess=%d sum=%u", s != NULL, sum);
}

static void
c_ep_audit(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117spi.ea.listen", NULL);
	xpc_session_t s = xpc_session_create_xpc_endpoint(
	    xpc_endpoint_create(mk_listener(q, NULL)),
	    dispatch_get_global_queue(0, 0), 0, NULL);
	audit_token_t t;
	uint32_t sum = 0;
	int i;

	memset(&t, 0xA5, sizeof(t));
	if (s != NULL)
		t = _xpc_session_get_peer_audit_token_4SWIFT(s);
	for (i = 0; i < 8; i++)
		sum += t.val[i];
	chk("ep_audit", "sess=%d sum=%u", s != NULL, sum);
}

static void
c_fc_cancel(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117spi.fx.listen", NULL);
	dispatch_semaphore_t msem = dispatch_semaphore_create(0);
	xpc_connection_t client = mk_client(mk_listener(q, msem));
	xpc_session_t s = mk_fc_session(client, 0, NULL);
	char *d = NULL;
	int got_after = 0;

	if (s != NULL) {
		xpc_session_cancel(s);
		d = xpc_session_copy_description(s);
		xpc_object_t out = xpc_dictionary_create_empty();

		xpc_dictionary_set_string(out, "mark", "1");
		xpc_connection_send_message(client, out);
		got_after = wait_ms(msem, 1200);
	}
	chk("fc_cancel", "sess=%d desc=%s conn_send_after=%d", s != NULL,
	    d != NULL ? d : "(null)", got_after);
}

static void
c_fc_inactive(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117spi.fi.listen", NULL);
	xpc_connection_t client = mk_client(mk_listener(q, NULL));
	xpc_session_t s = mk_fc_session(client, 1, NULL);
	char *d0 = s != NULL ? xpc_session_copy_description(s) : NULL;
	bool ok = false;
	char *d1 = NULL;

	if (s != NULL) {
		ok = xpc_session_activate(s, NULL);
		d1 = xpc_session_copy_description(s);
	}
	chk("fc_inactive", "sess=%d desc0=%s activate=%d desc1=%s", s != NULL,
	    d0 != NULL ? d0 : "(null)", ok, d1 != NULL ? d1 : "(null)");
}

struct c117spi_case {
	const char *name;
	void (*fn)(void);
};

static struct c117spi_case cases[] = {
	{ "fc_create", c_fc_create },
	{ "fc_send", c_fc_send },
	{ "fc_audit", c_fc_audit },
	{ "ep_audit", c_ep_audit },
	{ "fc_cancel", c_fc_cancel },
	{ "fc_inactive", c_fc_inactive },
};

int
main(void)
{
	size_t i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("C117SPI-BEGIN\n");
	fflush(stdout);
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		pid_t pid = fork();
		int st = 0;

		if (pid == 0) {
			alarm(25);
			cases[i].fn();
			fflush(stdout);
			_exit(0);
		}
		while (waitpid(pid, &st, 0) < 0) {
			if (errno != EINTR)
				break;
		}
		if (WIFSIGNALED(st))
			printf("C117SPI %s CRASH sig=%d\n", cases[i].name,
			    WTERMSIG(st));
		else if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
			printf("C117SPI %s EXIT st=%d\n", cases[i].name, st);
		fflush(stdout);
	}
	printf("C117SPI-DONE\n");
	return (0);
}
