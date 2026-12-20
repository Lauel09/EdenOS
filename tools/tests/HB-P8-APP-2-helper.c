/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-APP-2-helper.c -- XPC service helper binary for P8-APP-2 gate.
 *
 * Packaged inside TestHost.app/Contents/XPCServices/com.eden.TestHelper.xpc/
 * Contents/MacOS/com.eden.TestHelper and spawned on demand when TestHost
 * connects to "com.eden.TestHelper".
 */
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xpc/xpc.h>

typedef mach_port_t (*copy_mach_send_fn)(xpc_object_t, const char *);

static mach_port_t
extract_mach_send(xpc_object_t dict, const char *key)
{
    copy_mach_send_fn fn = (copy_mach_send_fn)dlsym(RTLD_DEFAULT,
        "xpc_dictionary_copy_mach_send");
    if (!fn) {
        fn = (copy_mach_send_fn)dlsym(RTLD_DEFAULT,
            "_xpc_dictionary_extract_mach_send");
    }
    if (!fn)
        return MACH_PORT_NULL;
    return fn(dict, key);
}

static void
handle_event(xpc_connection_t peer, xpc_object_t event)
{
    if (!event || xpc_get_type(event) != XPC_TYPE_DICTIONARY)
        return;

    const char *op = xpc_dictionary_get_string(event, "op");
    if (!op)
        return;

    xpc_object_t reply = xpc_dictionary_create_reply(event);
    if (!reply)
        return;

    xpc_dictionary_set_int64(reply, "helper_pid", (int64_t)getpid());

    if (strcmp(op, "ping") == 0) {
        xpc_dictionary_set_bool(reply, "ok", true);
        xpc_dictionary_set_string(reply, "pong", "helper_alive");
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }

    if (strcmp(op, "oob") == 0) {
        bool ep_ok = false;
        bool mach_ok = false;
        bool shmem_ok = false;
        bool fd_ok = false;

        /* 1. XPC_TYPE_ENDPOINT: connect back to caller's anonymous listener */
        xpc_object_t ep = xpc_dictionary_get_value(event, "endpoint");
        if (ep && xpc_get_type(ep) == XPC_TYPE_ENDPOINT) {
            xpc_connection_t cb = xpc_connection_create_from_endpoint(ep);
            if (cb) {
                xpc_connection_set_event_handler(cb, ^(xpc_object_t ev) {
                    (void)ev;
                });
                xpc_connection_resume(cb);
                xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
                xpc_dictionary_set_string(req, "op", "ep_ping");
                xpc_dictionary_set_int64(req, "from_pid", (int64_t)getpid());
                xpc_object_t resp = xpc_connection_send_message_with_reply_sync(cb, req);
                xpc_release(req);
                if (resp && xpc_get_type(resp) == XPC_TYPE_DICTIONARY &&
                    xpc_dictionary_get_bool(resp, "ep_pong")) {
                    ep_ok = true;
                }
                if (resp)
                    xpc_release(resp);
                xpc_connection_cancel(cb);
                xpc_release(cb);
            }
        }

        /* 2. XPC_TYPE_MACH_SEND: send a Mach message to the transferred port */
        mach_port_t send_port = extract_mach_send(event, "mach_send");
        if (MACH_PORT_VALID(send_port)) {
            struct {
                mach_msg_header_t hdr;
                uint32_t magic;
                int32_t pid;
            } msg;
            memset(&msg, 0, sizeof(msg));
            msg.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
            msg.hdr.msgh_size = sizeof(msg);
            msg.hdr.msgh_remote_port = send_port;
            msg.hdr.msgh_local_port = MACH_PORT_NULL;
            msg.hdr.msgh_id = 0x4544454E;
            msg.magic = 0xCAFEBABEu;
            msg.pid = (int32_t)getpid();
            kern_return_t kr = mach_msg(&msg.hdr,
                MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                sizeof(msg), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
            if (kr == KERN_SUCCESS)
                mach_ok = true;
            mach_port_deallocate(mach_task_self(), send_port);
        }

        /* 3. XPC_TYPE_SHMEM: map shared page, verify & mutate */
        xpc_object_t sh = xpc_dictionary_get_value(event, "shmem");
        if (sh && xpc_get_type(sh) == XPC_TYPE_SHMEM) {
            void *ptr = NULL;
            size_t len = xpc_shmem_map(sh, &ptr);
            if (len >= 64 && ptr != NULL) {
                if (memcmp(ptr, "EDEN_SHMEM_REQ", 14) == 0) {
                    memcpy(ptr, "EDEN_SHMEM_ACK", 15);
                    shmem_ok = true;
                }
                munmap(ptr, len);
            }
        }

        /* 4. XPC_TYPE_FD: dup fd and read cross-process payload */
        int fd = xpc_dictionary_dup_fd(event, "fd");
        if (fd >= 0) {
            char buf[64];
            memset(buf, 0, sizeof(buf));
            ssize_t n = read(fd, buf, sizeof(buf) - 1);
            if (n >= 15 && memcmp(buf, "EDEN_FD_PAYLOAD", 15) == 0)
                fd_ok = true;
            close(fd);
        }

        xpc_dictionary_set_bool(reply, "ep_ok", ep_ok);
        xpc_dictionary_set_bool(reply, "mach_ok", mach_ok);
        xpc_dictionary_set_bool(reply, "shmem_ok", shmem_ok);
        xpc_dictionary_set_bool(reply, "fd_ok", fd_ok);
        xpc_dictionary_set_bool(reply, "ok",
            ep_ok && mach_ok && shmem_ok && fd_ok);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }

    xpc_dictionary_set_bool(reply, "ok", false);
    xpc_connection_send_message(peer, reply);
    xpc_release(reply);
}

static void
helper_peer_handler(xpc_connection_t peer)
{
    xpc_connection_set_event_handler(peer, ^(xpc_object_t event) {
        if (xpc_get_type(event) == XPC_TYPE_ERROR)
            return;
        handle_event(peer, event);
    });
    xpc_connection_resume(peer);
}

int
main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    xpc_main(helper_peer_handler);
    return 0;
}
