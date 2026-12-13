// SPDX-License-Identifier: MPL-2.0
/*
 * C33: cross-process XPC differential probe (Apple libxpc on the host,
 * ravyn libxpc in the guest). Same C source on both sides.
 *
 *   C33-xproc server <service-name>
 *   C33-xproc client <service-name>
 *
 * The server checks in a bootstrap Mach service name, the client looks it
 * up, and messages flow both ways: plain values (int64/string/data/64 KiB
 * payload), an endpoint in a reply, and an endpoint in a request whose
 * listener is then driven back by the server.
 */

#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <mach/mach.h>

extern void xpc_connection_activate(xpc_connection_t);

#define TIMEOUT_S 8
#define BIGLEN (64 * 1024)

static char g_name[128];
static int g_pass, g_fail;
static xpc_object_t g_keep[16];
static int g_nkeep;

static void
keep(xpc_object_t o)
{
	if (o != NULL && g_nkeep < 16)
		g_keep[g_nkeep++] = o;
}

static void
check(const char *name, int ok)
{
	printf("C33 check=%s %s\n", name, ok ? "PASS" : "FAIL");
	if (ok)
		g_pass++;
	else
		g_fail++;
}

static xpc_object_t
send_sync(xpc_connection_t c, xpc_object_t msg)
{
	__block xpc_object_t result = NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);

	xpc_connection_send_message_with_reply(c, msg,
	    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^(xpc_object_t o) {
		result = xpc_retain(o);
		dispatch_semaphore_signal(sem);
	});
	if (dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW,
	    (int64_t)TIMEOUT_S * NSEC_PER_SEC)) != 0)
		printf("C33 send-timeout\n");
	dispatch_release(sem);
	return (result);
}

static void
echo_reply(xpc_connection_t peer, xpc_object_t msg)
{
	xpc_object_t rep = xpc_dictionary_create_reply(msg);
	const char *s;
	size_t dl = 0;
	const void *db;

	if (rep == NULL)
		return;
	xpc_dictionary_set_int64(rep, "echo",
	    xpc_dictionary_get_int64(msg, "v") + 1);
	s = xpc_dictionary_get_string(msg, "s");
	if (s != NULL)
		xpc_dictionary_set_string(rep, "s", s);
	db = xpc_dictionary_get_data(msg, "d", &dl);
	if (db != NULL)
		xpc_dictionary_set_data(rep, "d", db, dl);
	xpc_connection_send_message(peer, rep);
	xpc_release(rep);
}

static void setup_echo_peer(xpc_connection_t peer);

static void
peer_event(xpc_connection_t peer, xpc_object_t msg)
{
	xpc_type_t t = xpc_get_type(msg);

	if (t == XPC_TYPE_ERROR) {
		printf("C33 peer-error %s\n",
		    xpc_dictionary_get_string(msg, XPC_ERROR_KEY_DESCRIPTION) ?
		    xpc_dictionary_get_string(msg, XPC_ERROR_KEY_DESCRIPTION) : "?");
		return;
	}
	if (t != XPC_TYPE_DICTIONARY)
		return;
	if (xpc_dictionary_get_int64(msg, "client_ep") == 1) {
		xpc_endpoint_t ep = xpc_dictionary_get_value(msg, "ep");
		xpc_connection_t c;
		xpc_object_t m, rep2, rep;

		if (ep == NULL || xpc_get_type(ep) != XPC_TYPE_ENDPOINT) {
			printf("C33 server client-ep-missing\n");
			return;
		}
		keep(xpc_retain(ep));
		c = xpc_connection_create_from_endpoint(ep);
		if (c == NULL) {
			printf("C33 server client-ep-conn-null\n");
			return;
		}
		xpc_connection_set_event_handler(c, ^(xpc_object_t o) {
			(void)o;
		});
		xpc_connection_activate(c);
		m = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_int64(m, "v", 7);
		rep2 = send_sync(c, m);
		xpc_release(m);
		if (rep2 == NULL)
			printf("C33 server client-ep-reply-timeout\n");
		rep = xpc_dictionary_create_reply(msg);
		if (rep != NULL) {
			xpc_dictionary_set_int64(rep, "remote_echo",
			    rep2 ? xpc_dictionary_get_int64(rep2, "echo") : -1);
			xpc_connection_send_message(peer, rep);
			xpc_release(rep);
		}
		if (rep2 != NULL)
			xpc_release(rep2);
		return;
	}
	if (xpc_dictionary_get_int64(msg, "endpoint_req") == 1) {
		xpc_connection_t l2 = xpc_connection_create(NULL,
		    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0));
		xpc_endpoint_t ep = xpc_endpoint_create(l2);
		xpc_object_t rep = xpc_dictionary_create_reply(msg);

		xpc_connection_set_event_handler(l2, ^(xpc_object_t o) {
			if (xpc_get_type(o) == XPC_TYPE_CONNECTION)
				setup_echo_peer((xpc_connection_t)o);
		});
		xpc_connection_activate(l2);
		if (rep != NULL) {
			xpc_dictionary_set_value(rep, "ep", ep);
			xpc_dictionary_set_int64(rep, "stage", 1);
			xpc_connection_send_message(peer, rep);
			xpc_release(rep);
		}
		keep(l2);
		keep(ep);
		return;
	}
	echo_reply(peer, msg);
}

static void
setup_echo_peer(xpc_connection_t peer)
{
	xpc_connection_set_event_handler(peer, ^(xpc_object_t o) {
		peer_event(peer, o);
	});
	xpc_connection_activate(peer);
}

static void
listener_event(xpc_connection_t listener, xpc_object_t ev)
{
	(void)listener;
	if (xpc_get_type(ev) == XPC_TYPE_CONNECTION)
		setup_echo_peer((xpc_connection_t)ev);
	else if (xpc_get_type(ev) == XPC_TYPE_ERROR)
		printf("C33 listener-error %s\n",
		    xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION) ?
		    xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION) : "?");
}

static int
run_server(void)
{
	xpc_connection_t l = xpc_connection_create_mach_service(g_name,
	    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0),
	    XPC_CONNECTION_MACH_SERVICE_LISTENER);

	if (l == NULL) {
		printf("C33 server listener-null\n");
		return (1);
	}
	xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
		listener_event(l, ev);
	});
	xpc_connection_activate(l);
	printf("C33 server-ready name=%s\n", g_name);
	dispatch_main();
	return (0);
}

static xpc_connection_t
client_connect(void)
{
	int i;

	for (i = 0; i < 80; i++) {
		xpc_connection_t c = xpc_connection_create_mach_service(g_name,
		    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), 0);
		xpc_object_t m, r;

		if (c == NULL)
			return (NULL);
		xpc_connection_set_event_handler(c, ^(xpc_object_t o) {
			(void)o;
		});
		xpc_connection_activate(c);
		m = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_int64(m, "v", 41);
		r = send_sync(c, m);
		xpc_release(m);
		if (r != NULL && xpc_get_type(r) == XPC_TYPE_DICTIONARY)
			return (c);
		if (r != NULL)
			xpc_release(r);
		xpc_release(c);
		usleep(100 * 1000);
	}
	return (NULL);
}

static int
run_client(void)
{
	xpc_connection_t c, c2, c3;
	xpc_object_t m, r, ep;
	char big[BIGLEN];
	int i, ok;

	memset(big, 0x5a, sizeof(big));
	c = client_connect();
	check("connect", c != NULL);
	if (c == NULL)
		goto out;

	m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, "v", 41);
	xpc_dictionary_set_string(m, "s", "hello-xpc");
	xpc_dictionary_set_data(m, "d", "abcd", 4);
	r = send_sync(c, m);
	xpc_release(m);
	check("echo-int", r != NULL &&
	    xpc_dictionary_get_int64(r, "echo") == 42);
	check("echo-str", r != NULL &&
	    xpc_dictionary_get_string(r, "s") != NULL &&
	    strcmp(xpc_dictionary_get_string(r, "s"), "hello-xpc") == 0);
	{
		size_t dl = 0;
		const void *db = r ? xpc_dictionary_get_data(r, "d", &dl) : NULL;
		check("echo-data", db != NULL && dl == 4 &&
		    memcmp(db, "abcd", 4) == 0);
	}
	if (r)
		xpc_release(r);

	m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_data(m, "d", big, sizeof(big));
	r = send_sync(c, m);
	xpc_release(m);
	{
		size_t dl = 0;
		const void *db = r ? xpc_dictionary_get_data(r, "d", &dl) : NULL;
		check("big-64k", db != NULL && dl == sizeof(big) &&
		    memcmp(db, big, sizeof(big)) == 0);
	}
	if (r)
		xpc_release(r);

	m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, "endpoint_req", 1);
	r = send_sync(c, m);
	xpc_release(m);
	ep = r ? xpc_dictionary_get_value(r, "ep") : NULL;
	check("endpoint-in-reply", ep != NULL &&
	    xpc_get_type(ep) == XPC_TYPE_ENDPOINT);
	c2 = ep ? xpc_connection_create_from_endpoint(ep) : NULL;
	check("endpoint-conn", c2 != NULL);
	if (c2 != NULL) {
		xpc_connection_set_event_handler(c2, ^(xpc_object_t o) {
			(void)o;
		});
		xpc_connection_activate(c2);
		m = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_int64(m, "v", 100);
		xpc_object_t r2 = send_sync(c2, m);
		xpc_release(m);
		check("endpoint-echo", r2 != NULL &&
		    xpc_dictionary_get_int64(r2, "echo") == 101);
		if (r2)
			xpc_release(r2);
	}
	if (r)
		xpc_release(r);

	c3 = xpc_connection_create(NULL,
	    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0));
	xpc_connection_set_event_handler(c3, ^(xpc_object_t o) {
		if (xpc_get_type(o) == XPC_TYPE_CONNECTION) {
			xpc_connection_t p = (xpc_connection_t)o;
			xpc_connection_set_event_handler(p, ^(xpc_object_t q) {
				if (xpc_get_type(q) == XPC_TYPE_DICTIONARY)
					echo_reply(p, q);
			});
			xpc_connection_activate(p);
		}
	});
	xpc_connection_activate(c3);
	m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, "client_ep", 1);
	xpc_dictionary_set_value(m, "ep", xpc_endpoint_create(c3));
	r = send_sync(c, m);
	xpc_release(m);
	check("endpoint-in-request", r != NULL &&
	    xpc_dictionary_get_int64(r, "remote_echo") == 8);
	if (r)
		xpc_release(r);

	/* Cancel the top-level connection: peers see INVALID/INTERRUPTED,
	 * never a silent hang (parity detail printed, not counted). */
	xpc_connection_cancel(c);

out:
	printf("C33-END pass=%d fail=%d\n", g_pass, g_fail);
	ok = g_fail == 0;
	for (i = 0; i < g_nkeep; i++)
		xpc_release(g_keep[i]);
	return (ok ? 0 : 1);
}

int
main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 3)
		return (2);
	snprintf(g_name, sizeof(g_name), "%s", argv[2]);
	if (strcmp(argv[1], "server") == 0)
		return (run_server());
	if (strcmp(argv[1], "client") == 0)
		return (run_client());
	return (2);
}
