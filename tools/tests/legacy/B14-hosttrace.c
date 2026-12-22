// SPDX-License-Identifier: MPL-2.0
// Host-side interposer: logs the bootstrap/XPC calls /bin/launchctl makes.
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <xpc/xpc.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>

kern_return_t b14_bootstrap_look_up(mach_port_t bp, const char *name, mach_port_t *sp);
xpc_connection_t b14_xpc_connection_create_mach_service(const char *name, dispatch_queue_t q, uint64_t flags);
void b14_xpc_connection_send_message(xpc_connection_t c, xpc_object_t msg);
xpc_object_t b14_xpc_connection_send_message_with_reply_sync(xpc_connection_t c, xpc_object_t msg);

static void logstr(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fflush(stderr);
}

kern_return_t
b14_bootstrap_look_up(mach_port_t bp, const char *name, mach_port_t *sp)
{
    kern_return_t kr = bootstrap_look_up(bp, name, sp);
    logstr("HTRACE look_up name=%s bp=%x -> kr=%d port=%x\n", name, bp, kr, kr == 0 ? *sp : 0);
    return kr;
}

xpc_connection_t
b14_xpc_connection_create_mach_service(const char *name, dispatch_queue_t q, uint64_t flags)
{
    xpc_connection_t c = xpc_connection_create_mach_service(name, q, flags);
    logstr("HTRACE xpc_mach_service name=%s flags=%llx -> %p\n", name, (unsigned long long)flags, (void *)c);
    return c;
}

void
b14_xpc_connection_send_message(xpc_connection_t c, xpc_object_t msg)
{
    char *s = msg ? xpc_copy_description(msg) : NULL;
    logstr("HTRACE send conn=%p msg=%s\n", (void *)c, s ? s : "(null)");
    free(s);
    xpc_connection_send_message(c, msg);
}

xpc_object_t
b14_xpc_connection_send_message_with_reply_sync(xpc_connection_t c, xpc_object_t msg)
{
    char *s = msg ? xpc_copy_description(msg) : NULL;
    logstr("HTRACE send_sync conn=%p msg=%s\n", (void *)c, s ? s : "(null)");
    free(s);
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(c, msg);
    char *rs = r ? xpc_copy_description(r) : NULL;
    logstr("HTRACE send_sync reply=%s\n", rs ? rs : "(null)");
    free(rs);
    return r;
}

#define INTERPOSE(f) \
    __attribute__((used)) static struct { const void *repl; const void *orig; } _i_##f \
        __attribute__((section("__DATA,__interpose"))) = { (const void *)b14_##f, (const void *)f }

INTERPOSE(bootstrap_look_up);
INTERPOSE(xpc_connection_create_mach_service);
INTERPOSE(xpc_connection_send_message);
INTERPOSE(xpc_connection_send_message_with_reply_sync);
