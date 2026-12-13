// SPDX-License-Identifier: MPL-2.0
/*
 * B14 interposer for launchctl's private libxpc/Mach entry points.
 *
 * Usage (guest):
 *   DYLD_INSERT_LIBRARIES=/usr/local/lib/B14-lcshim.dylib \
 *   B14_SHIM_LOG=/tmp/B14/shim.log /usr/local/bin/launchctl.byte <subcommand>
 *
 * Logs every bootstrap/XPC call launchctl makes so the launchd-side protocol
 * can be reconstructed when the source is not available.
 */
#include <xpc/xpc.h>
#include <mach/mach.h>
#include <mach/host_special_ports.h>
#include <servers/bootstrap.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef xpc_object_t xpc_pipe_t;

extern int xpc_pipe_routine(xpc_pipe_t, xpc_object_t, xpc_object_t *);
extern xpc_pipe_t xpc_pipe_create_from_port(mach_port_t, uint64_t);
extern int _xpc_pipe_interface_routine(xpc_pipe_t, uint64_t, xpc_object_t, xpc_object_t *, uint64_t);
extern kern_return_t bootstrap_get_root(mach_port_t, mach_port_t *);

static int
shim_log_fd(void)
{
	static int fd = -2;
	if (fd == -2) {
		const char *p = getenv("B14_SHIM_LOG");
		fd = p ? open(p, O_WRONLY | O_CREAT | O_APPEND, 0644) : -1;
	}
	return fd;
}

static void
shim_log(const char *fmt, ...)
{
	va_list ap;
	char buf[4096];
	int n, fd = shim_log_fd();

	if (fd < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n > 0)
		(void)write(fd, buf, n);
}

static void
shim_dump(const char *tag, xpc_object_t msg)
{
	char *desc = msg ? xpc_copy_description(msg) : NULL;
	shim_log("B14SHIM %s=%s\n", tag, desc ? desc : "(null)");
	free(desc);
}

int
b14_xpc_pipe_routine(xpc_pipe_t pipe, xpc_object_t msg, xpc_object_t *reply)
{
	static int (*real)(xpc_pipe_t, xpc_object_t, xpc_object_t *);
	shim_log("B14SHIM pipe_routine pipe=%p\n", (void *)pipe);
	shim_dump("msg", msg);
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "xpc_pipe_routine");
	if (real == NULL) {
		shim_log("B14SHIM no real xpc_pipe_routine\n");
		return 22;
	}
	int r = real(pipe, msg, reply);
	shim_log("B14SHIM pipe_routine -> %d\n", r);
	if (reply && *reply)
		shim_dump("reply", *reply);
	return r;
}

int
b14_xpc_pipe_interface_routine(xpc_pipe_t pipe, uint64_t routine, xpc_object_t msg,
    xpc_object_t *reply, uint64_t flags)
{
	static int (*real)(xpc_pipe_t, uint64_t, xpc_object_t, xpc_object_t *, uint64_t);
	static xpc_pipe_t fallback;
	shim_log("B14SHIM iface pipe=%p routine=%llu flags=%llx\n", (void *)pipe,
	    (unsigned long long)routine, (unsigned long long)flags);
	shim_dump("msg", msg);
	if (pipe == NULL) {
		if (fallback == NULL) {
			kern_return_t (*hgsp)(host_priv_t, int, int, mach_port_t *) =
			    dlsym(RTLD_NEXT, "host_get_special_port");
			xpc_pipe_t (*cfp)(mach_port_t, uint64_t) =
			    dlsym(RTLD_NEXT, "xpc_pipe_create_from_port");
			mach_port_t sp = MACH_PORT_NULL;
			kern_return_t kr = hgsp ? hgsp(mach_host_self(), HOST_LOCAL_NODE,
			    HOST_LAUNCHCTL_PORT, &sp) : KERN_FAILURE;
			shim_log("B14SHIM fallback host port kr=0x%x port=%x\n", kr, sp);
			if (kr == KERN_SUCCESS && MACH_PORT_VALID(sp) && cfp)
				fallback = cfp(sp, 0);
			shim_log("B14SHIM fallback pipe=%p\n", (void *)fallback);
		}
		if (fallback != NULL)
			pipe = fallback;
	}
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "_xpc_pipe_interface_routine");
	if (real == NULL) {
		shim_log("B14SHIM no real _xpc_pipe_interface_routine\n");
		return 22;
	}
	int r = real(pipe, routine, msg, reply, flags);
	shim_log("B14SHIM iface -> %d\n", r);
	if (reply && *reply)
		shim_dump("reply", *reply);
	return r;
}

xpc_pipe_t
b14_xpc_pipe_create_from_port(mach_port_t port, uint64_t flags)
{
	static xpc_pipe_t (*real)(mach_port_t, uint64_t);
	xpc_pipe_t r;

	if (real == NULL)
		real = dlsym(RTLD_NEXT, "xpc_pipe_create_from_port");
	shim_log("B14SHIM create_from_port port=%x flags=%llx real=%p\n", port,
	    (unsigned long long)flags, (void *)real);
	if (real == NULL)
		return NULL;
	r = real(port, flags);
	shim_log("B14SHIM create_from_port -> %p\n", (void *)r);
	return r;
}

kern_return_t
b14_host_get_special_port(host_priv_t hp, int node, int id, mach_port_t *port)
{
	static kern_return_t (*real)(host_priv_t, int, int, mach_port_t *);
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "host_get_special_port");
	kern_return_t kr = real ? real(hp, node, id, port) : KERN_FAILURE;
	shim_log("B14SHIM host_get_special_port node=%d id=%d -> kr=0x%x port=%x\n",
	    node, id, kr, (kr == KERN_SUCCESS && port) ? *port : 0);
	return kr;
}

kern_return_t
b14_task_get_special_port(task_t t, int which, mach_port_t *port)
{
	static kern_return_t (*real)(task_t, int, mach_port_t *);
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "task_get_special_port");
	kern_return_t kr = real ? real(t, which, port) : KERN_FAILURE;
	shim_log("B14SHIM task_get_special_port which=%d -> kr=0x%x port=%x\n",
	    which, kr, (kr == KERN_SUCCESS && port) ? *port : 0);
	return kr;
}

kern_return_t
b14_bootstrap_get_root(mach_port_t bp, mach_port_t *root)
{
	static kern_return_t (*real)(mach_port_t, mach_port_t *);
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "bootstrap_get_root");
	kern_return_t kr = real ? real(bp, root) : KERN_FAILURE;
	shim_log("B14SHIM bootstrap_get_root bp=%x -> kr=%d port=%x\n", bp, kr,
	    (kr == 0 && root) ? *root : 0);
	return kr;
}

xpc_connection_t
b14_xpc_connection_create_mach_service(const char *name, dispatch_queue_t q, uint64_t flags)
{
	static xpc_connection_t (*real)(const char *, dispatch_queue_t, uint64_t);
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "xpc_connection_create_mach_service");
	xpc_connection_t c = real ? real(name, q, flags) : NULL;
	shim_log("B14SHIM xpc_connection_create_mach_service name=%s flags=%llx -> %p\n",
	    name ? name : "(null)", (unsigned long long)flags, (void *)c);
	return c;
}

void
b14_xpc_connection_send_message(xpc_connection_t c, xpc_object_t msg)
{
	static void (*real)(xpc_connection_t, xpc_object_t);
	shim_log("B14SHIM xpc_connection_send_message conn=%p\n", (void *)c);
	shim_dump("msg", msg);
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "xpc_connection_send_message");
	if (real)
		real(c, msg);
}

xpc_object_t
b14_xpc_connection_send_message_with_reply_sync(xpc_connection_t c, xpc_object_t msg)
{
	static xpc_object_t (*real)(xpc_connection_t, xpc_object_t);
	shim_log("B14SHIM xpc_connection_send_sync conn=%p\n", (void *)c);
	shim_dump("msg", msg);
	if (real == NULL)
		real = dlsym(RTLD_NEXT, "xpc_connection_send_message_with_reply_sync");
	if (real == NULL)
		return NULL;
	xpc_object_t r = real(c, msg);
	shim_dump("reply", r);
	return r;
}

#define DYLD_INTERPOSE(_replacement, _replacee) \
	__attribute__((used)) static struct { \
		const void *replacement; \
		const void *replacee; \
	} _interpose_##_replacee \
	__attribute__((section("__DATA,__interpose"))) = \
	{ (const void *)(unsigned long)&_replacement, \
	  (const void *)(unsigned long)&_replacee };

DYLD_INTERPOSE(b14_xpc_pipe_routine, xpc_pipe_routine);
DYLD_INTERPOSE(b14_xpc_pipe_interface_routine, _xpc_pipe_interface_routine);
DYLD_INTERPOSE(b14_xpc_pipe_create_from_port, xpc_pipe_create_from_port);
DYLD_INTERPOSE(b14_host_get_special_port, host_get_special_port);
DYLD_INTERPOSE(b14_task_get_special_port, task_get_special_port);
DYLD_INTERPOSE(b14_bootstrap_get_root, bootstrap_get_root);
DYLD_INTERPOSE(b14_xpc_connection_create_mach_service, xpc_connection_create_mach_service);
DYLD_INTERPOSE(b14_xpc_connection_send_message, xpc_connection_send_message);
DYLD_INTERPOSE(b14_xpc_connection_send_message_with_reply_sync, xpc_connection_send_message_with_reply_sync);
