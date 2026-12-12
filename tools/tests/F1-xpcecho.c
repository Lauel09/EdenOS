#include <stdio.h>
#include <string.h>
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
/* ravyn SDK headers predate activate (resume-era) but lib exports it. */
extern void xpc_connection_activate(xpc_connection_t connection);

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    xpc_connection_t server = xpc_connection_create(NULL, NULL);
    if (!server) { printf("XPCECHO-FAIL create-anon-listener\n"); return 1; }
    printf("XPCECHO anon-listener-created\n");
    xpc_connection_set_event_handler(server, ^(xpc_object_t msg) {
        if (xpc_get_type(msg) == XPC_TYPE_CONNECTION) {
            xpc_connection_t peer = (xpc_connection_t)msg;
            xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
                printf("XPCECHO server-peer-event\n");
                if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
                    int64_t v = xpc_dictionary_get_int64(m, "v");
                    xpc_object_t reply = xpc_dictionary_create_reply(m);
                    if (reply) {
                        xpc_dictionary_set_int64(reply, "echo", v + 1);
                        xpc_connection_send_message(peer, reply);
                        xpc_release(reply);
                    }
                }
            });
            xpc_connection_activate(peer);
        } else if (xpc_get_type(msg) == XPC_TYPE_ERROR) {
            printf("XPCECHO server-listener-error desc=%s\n",
                xpc_dictionary_get_string(msg, XPC_ERROR_KEY_DESCRIPTION));
        }
    });
    xpc_connection_activate(server);

    xpc_endpoint_t ep = xpc_endpoint_create(server);
    if (!ep) { printf("XPCECHO-FAIL endpoint-create\n"); return 1; }
    printf("XPCECHO endpoint-created\n");

    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    __block int64_t result = -1;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
        xpc_connection_t client = xpc_connection_create_from_endpoint(ep);
        if (!client) { dispatch_semaphore_signal(done); return; }
        xpc_connection_set_event_handler(client, ^(xpc_object_t msg) {
            if (xpc_get_type(msg) == XPC_TYPE_ERROR)
                printf("XPCECHO client-error desc=%s\n",
                    xpc_dictionary_get_string(msg, XPC_ERROR_KEY_DESCRIPTION));
        });
        xpc_connection_activate(client);
        xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_int64(msg, "v", 41);
        xpc_object_t reply = xpc_connection_send_message_with_reply_sync(client, msg);
        if (reply && xpc_get_type(reply) == XPC_TYPE_DICTIONARY)
            result = xpc_dictionary_get_int64(reply, "echo");
        if (reply) xpc_release(reply);
        xpc_release(msg);
        xpc_release(client);
        dispatch_semaphore_signal(done);
    });
    long rc = dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 10LL * 1000000000));
    if (rc == 0 && result == 42) printf("XPCECHO-PASS echo=42\n");
    else printf("XPCECHO-FAIL rc=%ld echo=%lld\n", rc, (long long)result);
    return (rc == 0 && result == 42) ? 0 : 1;
}
