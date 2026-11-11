/*
 * D11 XPC check, run in the guest.
 *   xpctest server  -- launchd job (org.ravyn.xpctest.plist) owning the
 *                      MachService org.ravyn.xpctest; replies to each request
 *   xpctest client  -- looks the service up through launchd, sends
 *                      {op: "add", a, b, tag}, and expects {sum, tag, pid}
 * Public XPC API only, as a macOS program would use it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>

#define SERVICE "org.ravyn.xpctest"

static int
server(void)
{
	xpc_connection_t listener = xpc_connection_create_mach_service(SERVICE,
	    NULL, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	if (listener == NULL) {
		fprintf(stderr, "XPCTEST-SERVER-FAIL create\n");
		return 1;
	}
	xpc_connection_set_event_handler(listener, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
			if (xpc_get_type(msg) != XPC_TYPE_DICTIONARY)
				return;
			xpc_object_t reply = xpc_dictionary_create_reply(msg);
			if (reply == NULL)
				return;
			int64_t a = xpc_dictionary_get_int64(msg, "a");
			int64_t b = xpc_dictionary_get_int64(msg, "b");
			const char *tag = xpc_dictionary_get_string(msg, "tag");
			xpc_dictionary_set_int64(reply, "sum", a + b);
			xpc_dictionary_set_string(reply, "tag", tag ? tag : "");
			xpc_dictionary_set_int64(reply, "pid", getpid());
			xpc_connection_send_message(peer, reply);
			xpc_release(reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	dispatch_main();
}

static int
client(void)
{
	xpc_connection_t conn = xpc_connection_create_mach_service(SERVICE, NULL, 0);
	if (conn == NULL) {
		printf("XPCTEST-FAIL no connection object\n");
		return 1;
	}
	xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
		if (xpc_get_type(ev) == XPC_TYPE_ERROR)
			printf("xpctest: connection event: %s\n",
			    xpc_dictionary_get_string(ev, XPC_ERROR_KEY_DESCRIPTION));
	});
	xpc_connection_resume(conn);

	int ok = 0;
	for (int i = 1; i <= 3; i++) {
		char tag[32];
		snprintf(tag, sizeof(tag), "round-%d", i);
		xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_string(msg, "op", "add");
		xpc_dictionary_set_int64(msg, "a", 40 * i);
		xpc_dictionary_set_int64(msg, "b", 2);
		xpc_dictionary_set_string(msg, "tag", tag);
		xpc_object_t reply = xpc_connection_send_message_with_reply_sync(conn, msg);
		xpc_release(msg);
		if (reply == NULL || xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
			printf("XPCTEST-FAIL round %d: %s\n", i,
			    reply && xpc_get_type(reply) == XPC_TYPE_ERROR ?
			    xpc_dictionary_get_string(reply, XPC_ERROR_KEY_DESCRIPTION) : "no reply");
			return 1;
		}
		int64_t sum = xpc_dictionary_get_int64(reply, "sum");
		const char *rtag = xpc_dictionary_get_string(reply, "tag");
		int64_t pid = xpc_dictionary_get_int64(reply, "pid");
		printf("xpctest: %s sum=%lld server-pid=%lld\n", rtag ? rtag : "(null)",
		    (long long)sum, (long long)pid);
		if (sum == 40 * i + 2 && rtag && strcmp(rtag, tag) == 0 && pid > 1 && pid != getpid())
			ok++;
		xpc_release(reply);
	}
	printf(ok == 3 ? "XPCTEST-OK\n" : "XPCTEST-FAIL %d/3\n", ok);
	return ok == 3 ? 0 : 1;
}

int
main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "server") == 0)
		return server();
	if (argc > 1 && strcmp(argv[1], "client") == 0)
		return client();
	fprintf(stderr, "usage: xpctest server|client\n");
	return 2;
}
