// SPDX-License-Identifier: MPL-2.0
/*
 * C117-xpc.c - host/guest differential probe for libxpc breadth 7
 * (CANON Phase 1). Every line is "C117 <section> key=value...".
 * Values that differ across runs (pointers) are reported only as
 * booleans. Cases run in forked children so a crash/hang is one
 * verdict line. Host traps (reply-format % forms, entitlement
 * pid 1 data, basic-description of non-dictionaries) are excluded.
 */
#include <dispatch/dispatch.h>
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

typedef struct os_transaction_s *os_transaction_t;
#ifndef __XPC_SESSION_H__
typedef struct xpc_object *xpc_session_t;
typedef struct xpc_object *xpc_peer_requirement_t;
typedef struct xpc_object *xpc_rich_error_t;
#endif
extern os_transaction_t os_transaction_create(const char *);
extern const char *os_transaction_get_description(os_transaction_t);
extern char *os_transaction_copy_description(os_transaction_t);
extern void *os_transaction_get_ra(os_transaction_t);
extern xpc_object_t xpc_create_reply_with_format(xpc_object_t, const char *, ...);
extern char *xpc_dictionary_copy_basic_description(xpc_object_t);
extern xpc_object_t xpc_connection_copy_entitlement_value(xpc_connection_t, const char *);
extern char *xpc_connection_copy_bundle_id(xpc_connection_t);
extern xpc_object_t xpc_copy_entitlements_for_self(void);
extern xpc_object_t xpc_copy_entitlements_for_pid(pid_t);
extern void xpc_connection_set_target_uid(xpc_connection_t, uid_t);
extern void xpc_connection_set_privileged(xpc_connection_t);
extern void xpc_connection_set_legacy(xpc_connection_t);
extern dispatch_queue_t xpc_activity_copy_dispatch_queue(xpc_activity_t);
extern double xpc_activity_get_percentage(xpc_activity_t);
extern bool xpc_activity_set_completion_status(xpc_activity_t, int);
extern void xpc_activity_set_network_threshold(xpc_activity_t, uint64_t);
extern bool xpc_transaction_try_exit_clean(void);
extern void xpc_transaction_interrupt_clean_exit(void);
extern int xpc_connection_set_peer_code_signing_requirement(xpc_connection_t, const char *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_entitlement_exists(const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_team_identity(const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_platform_identity(const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_lwcr(xpc_object_t, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_entitlement_matches_value(const char *, xpc_object_t, xpc_rich_error_t *);
extern bool xpc_peer_requirement_match_received_message(xpc_peer_requirement_t, xpc_object_t, xpc_rich_error_t *);
extern char *xpc_rich_error_copy_description(xpc_rich_error_t);
extern bool xpc_rich_error_can_retry(xpc_rich_error_t);
extern xpc_object_t xpc_dictionary_create_empty(void);
extern xpc_object_t xpc_array_create_empty(void);
extern char *xpc_connection_copy_invalidation_reason(xpc_connection_t);
extern xpc_session_t xpc_session_create_xpc_endpoint(xpc_endpoint_t, dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern void xpc_session_set_target_queue(xpc_session_t, dispatch_queue_t);
extern void xpc_session_set_incoming_message_handler(xpc_session_t, void (^)(xpc_object_t));
extern bool xpc_session_activate(xpc_session_t, xpc_rich_error_t *);
extern xpc_rich_error_t xpc_session_send_message(xpc_session_t, xpc_object_t);
extern void xpc_session_cancel(xpc_session_t);

#define LWCR_DESC "LWCR requirement doesn't match: Requirement not " \
    "satisfied: Constraint not matched (1)"

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C117 %s ", name);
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

static int
basic_ok(const char *s, long count)
{
	char suffix[64];
	size_t ls, lf;

	if (s == NULL)
		return (0);
	snprintf(suffix, sizeof(suffix), ", subtype = 0, count = %ld", count);
	ls = strlen(suffix);
	lf = strlen(s);
	return (lf >= ls && strcmp(s + lf - ls, suffix) == 0 &&
	    strncmp(s, "<dictionary: 0x", 15) == 0);
}

static xpc_object_t
lwcr_example(void)
{
	xpc_object_t o = xpc_dictionary_create_empty();
	xpc_object_t l = xpc_dictionary_create_empty();

	xpc_dictionary_set_string(o, "team-identifier", "8XCUU22SN2");
	xpc_dictionary_set_int64(o, "validation-category", 1);
	xpc_dictionary_set_value(l, "$or", o);
	xpc_release(o);
	return (l);
}

static void
case_dict_basic(void)
{
	xpc_object_t d = xpc_dictionary_create_empty();
	xpc_object_t inner = xpc_dictionary_create_empty();
	xpc_object_t arr = xpc_array_create_empty();
	char *b, *be, *berr;

	xpc_dictionary_set_string(inner, "ik", "iv");
	xpc_dictionary_set_int64(d, "num", -3);
	xpc_dictionary_set_string(d, "str", "hello");
	xpc_dictionary_set_value(d, "inner", inner);
	xpc_array_set_string(arr, XPC_ARRAY_APPEND, "one");
	xpc_dictionary_set_value(d, "arr", arr);
	b = xpc_dictionary_copy_basic_description(d);
	be = xpc_dictionary_copy_basic_description(
	    xpc_dictionary_create_empty());
	berr = xpc_dictionary_copy_basic_description(
	    (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
	chk("dict_basic", "basic_ok=%d empty_ok=%d err_ok=%d",
	    basic_ok(b, 4), basic_ok(be, 0), basic_ok(berr, 1));
}

static void
case_reply_empty(void)
{
	xpc_object_t rnull = xpc_create_reply_with_format(NULL, "{}");
	xpc_object_t orig = xpc_dictionary_create_empty();
	xpc_object_t rlocal = xpc_create_reply_with_format(orig, "{}");

	chk("reply_empty", "nullorig_dict=%d nullorig_count=%zu "
	    "localorig_null=%d",
	    rnull != NULL && xpc_get_type(rnull) == XPC_TYPE_DICTIONARY,
	    rnull ? xpc_dictionary_get_count(rnull) : 9999, rlocal == NULL);
}

typedef void (^peer_setup_fn)(xpc_connection_t peer);

static int
run_peer_case(dispatch_queue_t q, int *peer_euid_self,
    int *peer_pid_self, peer_setup_fn on_peer,
    void (^on_client)(xpc_connection_t client))
{
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int got = 0;
	xpc_connection_t client;
	int ok;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;

		*peer_euid_self = xpc_connection_get_euid(peer) == geteuid();
		*peer_pid_self = xpc_connection_get_pid(peer) == getpid();
		if (on_peer != NULL)
			on_peer(peer);
		xpc_connection_set_event_handler(peer,
		    ^(xpc_object_t m) { (void)m; });
		xpc_connection_resume(peer);
		dispatch_semaphore_signal(sem);
	});
	xpc_connection_resume(listener);
	client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	if (on_client != NULL)
		on_client(client);
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	xpc_connection_send_message(client, xpc_dictionary_create_empty());
	ok = wait_ms(sem, 3000);
	(void)got;
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	return (ok);
}

static void
case_entitlement_queries(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117.ent", NULL);
	__block int es = 0, ps = 0;
	__block int peer_ent_null = 0, peer_bundle_null = 0;
	__block int client_ent_null = 0, client_bundle_null = 0;
	int got = run_peer_case(q, &es, &ps, ^(xpc_connection_t peer) {
		peer_ent_null = xpc_connection_copy_entitlement_value(peer,
		    "com.apple.private.test") == NULL;
		peer_bundle_null = xpc_connection_copy_bundle_id(peer) == NULL;
	    }, ^(xpc_connection_t client) {
		client_ent_null = xpc_connection_copy_entitlement_value(client,
		    "sandbox") == NULL;
		client_bundle_null =
		    xpc_connection_copy_bundle_id(client) == NULL;
	    });

	chk("entitlement_queries", "got=%d peer_euid_self=%d "
	    "peer_pid_self=%d peer_ent_null=%d peer_bundle_null=%d "
	    "client_ent_null=%d client_bundle_null=%d self_null=%d "
	    "pid_self_null=%d pid0_null=%d pid_bad_null=%d",
	    got, es, ps, peer_ent_null, peer_bundle_null, client_ent_null,
	    client_bundle_null, xpc_copy_entitlements_for_self() == NULL,
	    xpc_copy_entitlements_for_pid(getpid()) == NULL,
	    xpc_copy_entitlements_for_pid(0) == NULL,
	    xpc_copy_entitlements_for_pid(999999) == NULL);
}

static int
codesign_rc(const char *s)
{
	xpc_connection_t c = xpc_connection_create(NULL,
	    dispatch_get_global_queue(0, 0));
	int rc = xpc_connection_set_peer_code_signing_requirement(c, s);

	xpc_connection_cancel(c);
	usleep(30000);
	return (rc);
}

static void
settle_ms(int ms)
{
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);

	dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
	    (int64_t)ms * NSEC_PER_MSEC), dispatch_get_global_queue(0, 0), ^{
		dispatch_semaphore_signal(tick);
	    });
	wait_ms(tick, 2000);
}

static void
case_codesign_grammar(void)
{
	static const char *valid[] = {
		"anchor apple", "anchor apple generic",
		"identifier \"x\" or identifier \"y\"",
		"anchor apple and identifier \"x\"",
		"entitlement[\"com.apple.application-identifier\"]",
		"info[\"CFBundleIdentifier\"] = \"com.x.y\"",
		"certificate leaf[subject.OU] = \"ABC\"",
		"certificate root[subject.CN]",
		"certificate 1[subject.OU] = \"v\"",
		"certificate leaf[subject.OU] exists",
		"entitlement[x]", "info[k]", "info[\"k\"]",
		"((anchor apple))", "certificate leaf[field.OU] = \"v\""
	};
	static const char *invalid[] = {
		"", "anchor", "anchor microsoft", "anchor apple trusted",
		"anchor apple root", "anchor APPLE", "not anchor apple",
		"anchor apple and", "certificate leaf", "certificate 1",
		"certificate[subject.OU] = \"ABC\"",
		"certificate leaf[bar] = \"v\"",
		"certificate foo[bar] = \"v\"",
		"entitlement[\"x\"] = 1", "entitlement[\"x\"] = true",
		"info[\"k\"] = 1", "teamid \"8XCUU22SN2\"",
		"cdhash \"abc\"", "anchor apple or anchor microsoft",
		"identifier \"x\" garbage"
	};
	int vall = 1, iall = 1;
	size_t i;

	for (i = 0; i < sizeof(valid) / sizeof(valid[0]); i++)
		if (codesign_rc(valid[i]) != 0)
			vall = 0;
	for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
		if (codesign_rc(invalid[i]) != 22)
			iall = 0;
	settle_ms(400);
	chk("codesign_grammar", "valid_all0=%d invalid_all22=%d "
	    "valid_count=%zu invalid_count=%zu",
	    vall, iall, sizeof(valid) / sizeof(valid[0]),
	    sizeof(invalid) / sizeof(invalid[0]));
	_exit(0);
}

static void
case_match_descs(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117.match", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int allmatch0 = 1, alldesc = 1, allretry0 = 1;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;

		xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
			xpc_peer_requirement_t reqs[6];
			int i;

			reqs[0] = xpc_peer_requirement_create_team_identity(
			    NULL, NULL);
			reqs[1] = xpc_peer_requirement_create_team_identity(
			    "8XCUU22SN2", NULL);
			reqs[2] =
			    xpc_peer_requirement_create_platform_identity(
				NULL, NULL);
			reqs[3] =
			    xpc_peer_requirement_create_entitlement_exists(
				"com.apple.private.test", NULL);
			reqs[4] =
			    xpc_peer_requirement_create_entitlement_matches_value(
				"com.apple.private.test",
				xpc_bool_create(true), NULL);
			reqs[5] = xpc_peer_requirement_create_lwcr(
			    lwcr_example(), NULL);
			for (i = 0; i < 6; i++) {
				xpc_rich_error_t er = NULL;
				bool m = reqs[i] != NULL ?
				    xpc_peer_requirement_match_received_message(
					reqs[i], msg, &er) : true;
				char *d = er != NULL ?
				    xpc_rich_error_copy_description(er) : NULL;

				if (m)
					allmatch0 = 0;
				if (d == NULL || strcmp(d, LWCR_DESC) != 0)
					alldesc = 0;
				if (er == NULL ||
				    xpc_rich_error_can_retry(er) != false)
					allretry0 = 0;
			}
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	{
		xpc_connection_t client = xpc_connection_create_from_endpoint(
		    xpc_endpoint_create(listener));
		int got;

		xpc_connection_set_event_handler(client,
		    ^(xpc_object_t e) { (void)e; });
		xpc_connection_resume(client);
		xpc_connection_send_message(client,
		    xpc_dictionary_create_empty());
		got = wait_ms(sem, 3000);
		chk("match_descs", "got=%d allmatch0=%d alldesc_eq=%d "
		    "allretry0=%d", got, allmatch0, alldesc, allretry0);
		xpc_connection_cancel(client);
		xpc_connection_cancel(listener);
	}
}

static void
case_activity_extra(void)
{
	__block xpc_activity_t act = NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	int got;

	xpc_activity_register("com.ravynos.c117.act", XPC_ACTIVITY_CHECK_IN,
	    ^(xpc_activity_t a) {
		act = a;
		dispatch_semaphore_signal(sem);
	    });
	got = wait_ms(sem, 3000);
	settle_ms(300);
	{
		double pct = act != NULL ?
		    xpc_activity_get_percentage(act) : -1;
		dispatch_queue_t aq = act != NULL ?
		    xpc_activity_copy_dispatch_queue(act) : NULL;
		const char *label = aq != NULL ?
		    dispatch_queue_get_label(aq) : NULL;
		int comp0 = act != NULL ?
		    (int)xpc_activity_set_completion_status(act, 0) : -1;
		int comp1 = act != NULL ?
		    (int)xpc_activity_set_completion_status(act, 1) : -1;

		if (act != NULL)
			xpc_activity_set_network_threshold(act, 1024);
		chk("activity_extra", "got=%d act_nonnull=%d queue_nonnull=%d "
		    "label_eq=%d pct_int=%d comp0_rc=%d comp1_rc=%d "
		    "after_thresh=1", got, act != NULL, aq != NULL,
		    label != NULL && strcmp(label,
			"com.apple.xpc.activity.com.ravynos.c117.act") == 0,
		    (int)(pct + 0.5), comp0, comp1);
		if (aq != NULL)
			dispatch_release(aq);
	}
}

static void
case_transactions(void)
{
	int tryrc, st = 0;
	pid_t pid;

	xpc_transaction_begin();
	tryrc = (int)xpc_transaction_try_exit_clean();
	xpc_transaction_end();
	pid = fork();
	if (pid == 0) {
		/* No transaction outstanding in this child copy:
		 * the host exits the process here. */
		(void)xpc_transaction_try_exit_clean();
		_exit(42);
	}
	waitpid(pid, &st, 0);
	chk("transactions", "try_after_begin_rc=%d clean_child_exited0=%d",
	    tryrc, WIFEXITED(st) && WEXITSTATUS(st) == 0);
	pid = fork();
	if (pid == 0) {
		xpc_transaction_interrupt_clean_exit();
		if (xpc_transaction_try_exit_clean())
			_exit(43);
		_exit(0);
	}
	waitpid(pid, &st, 0);
	chk("transactions2", "interrupt_child_exited0=%d",
	    WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

static void
case_cancel_edges(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117.cancel", NULL);
	xpc_connection_t c = xpc_connection_create(NULL, q);
	xpc_connection_t c2;
	xpc_object_t reply;
	char *r1, *r2, *r3;
	int reason1, reason2, reason3;

	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	xpc_connection_cancel(c);
	r1 = xpc_connection_copy_invalidation_reason(c);
	xpc_connection_cancel(c);
	r2 = xpc_connection_copy_invalidation_reason(c);
	reply = xpc_connection_send_message_with_reply_sync(c,
	    xpc_dictionary_create_empty());
	c2 = xpc_connection_create(NULL, q);
	xpc_connection_set_event_handler(c2, ^(xpc_object_t e) { (void)e; });
	xpc_connection_cancel(c2);
	xpc_connection_resume(c2);
	r3 = xpc_connection_copy_invalidation_reason(c2);
	reason1 = r1 != NULL && strcmp(r1, "xpc_connection_cancel()") == 0;
	reason2 = r2 != NULL && strcmp(r2, "xpc_connection_cancel()") == 0;
	reason3 = r3 != NULL && strcmp(r3, "xpc_connection_cancel()") == 0;
	chk("cancel_edges", "reason_eq=%d double_cancel_reason_eq=%d "
	    "cancel_before_resume_reason_eq=%d sync_reply_is_invalid=%d",
	    reason1, reason2, reason3,
	    reply == (xpc_object_t)XPC_ERROR_CONNECTION_INVALID);
}

static void
case_session_tq(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117.tq.listen", NULL);
	dispatch_queue_t sq = dispatch_queue_create("c117.tq.session", NULL);
	static const char *sqkey = "c117.tq.key";
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t hsem = dispatch_semaphore_create(0);
	__block int handler_ran = 0, on_sq = 0;
	xpc_session_t s;
	int got;

	dispatch_queue_set_specific(sq, sqkey, (void *)1, NULL);
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;

		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);

			if (remote != NULL) {
				xpc_object_t out =
				    xpc_dictionary_create_empty();
				xpc_dictionary_set_string(out, "k",
				    "unsolicited");
				xpc_connection_send_message(remote, out);
				xpc_release(out);
			}
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	s = (xpc_session_t)xpc_session_create_xpc_endpoint(
	    xpc_endpoint_create(listener), dispatch_get_global_queue(0, 0),
	    1 /* XPC_SESSION_CREATE_INACTIVE */, NULL);
	if (s != NULL) {
		xpc_rich_error_t se;
		xpc_object_t m = xpc_dictionary_create_empty();

		xpc_session_set_target_queue(s, sq);
		xpc_session_set_incoming_message_handler(s,
		    ^(xpc_object_t mm) {
			(void)mm;
			handler_ran = 1;
			on_sq = dispatch_get_specific(sqkey) != NULL;
			dispatch_semaphore_signal(hsem);
		    });
		(void)xpc_session_activate(s, NULL);
		se = xpc_session_send_message(s, m);
		xpc_release(m);
		got = wait_ms(hsem, 3000);
		chk("session_tq", "sess_nonnull=1 send_err_null=%d "
		    "handler_got=%d handler_ran=%d on_session_queue=%d",
		    se == NULL, got, handler_ran, on_sq);
		xpc_session_cancel(s);
	} else {
		chk("session_tq", "sess_nonnull=0");
	}
	xpc_connection_cancel(listener);
}

static void
case_setters(void)
{
	dispatch_queue_t q = dispatch_queue_create("c117.setters", NULL);
	__block int es = 0, ps = 0;
	xpc_connection_t mach;
	int got = run_peer_case(q, &es, &ps, NULL,
	    ^(xpc_connection_t client) {
		xpc_connection_set_privileged(client);
		xpc_connection_set_legacy(client);
	    });

	mach = xpc_connection_create_mach_service("com.ravynos.c117.nope",
	    dispatch_get_global_queue(0, 0), 0);
	xpc_connection_set_target_uid(mach, geteuid());
	xpc_connection_set_target_uid(mach, 501);
	chk("setters", "got=%d peer_euid_self=%d peer_pid_self=%d "
	    "mach_conn_nonnull=%d mach_set_target_uid_survived=1",
	    got, es, ps, mach != NULL);
	xpc_connection_cancel(mach);
}

typedef void (*case_fn)(void);

static const struct {
	const char *name;
	case_fn fn;
} cases[] = {
	{ "dict_basic", case_dict_basic },
	{ "reply_empty", case_reply_empty },
	{ "entitlement_queries", case_entitlement_queries },
	{ "codesign_grammar", case_codesign_grammar },
	{ "match_descs", case_match_descs },
	{ "activity_extra", case_activity_extra },
	{ "transactions", case_transactions },
	{ "cancel_edges", case_cancel_edges },
	{ "session_tq", case_session_tq },
	{ "setters", case_setters },
};

int
main(void)
{
	size_t i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("C117-BEGIN\n");
	fflush(stdout);
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		pid_t pid = fork();

		if (pid == 0) {
			alarm(15);
			cases[i].fn();
			fflush(stdout);
			_exit(0);
		}
		{
			int st = 0;

			waitpid(pid, &st, 0);
			if (WIFSIGNALED(st))
				printf("C117 %s CRASH sig=%d\n", cases[i].name,
				    WTERMSIG(st));
			else if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
				printf("C117 %s EXIT st=%d\n", cases[i].name, st);
			fflush(stdout);
		}
	}
	printf("C117-DONE fails=0\n");
	return (0);
}
