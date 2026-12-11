/*
 * a14-bootstrap-spy.c — interpose the public Mach/XPC lookup entry points so a
 * host probe can log which service names the real SkyLight client asks for.
 * Facts only; no disassembly.
 */
#include <stdio.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <dlfcn.h>
#include <xpc/xpc.h>

typedef kern_return_t (*lookup_fn)(mach_port_t, const char *, mach_port_t *);

static kern_return_t my_look_up(mach_port_t bp, const char *name, mach_port_t *sp)
{
    lookup_fn orig = (lookup_fn)dlsym(RTLD_NEXT, "bootstrap_look_up");
    fprintf(stderr, "SPY bootstrap_look_up(%s)\n", name ? name : "(null)");
    return orig(bp, name, sp);
}

typedef xpc_connection_t (*xpc_create_fn)(const char *, xpc_connection_t,
    uint64_t);

static xpc_connection_t my_xpc_create_mach(const char *name,
    xpc_connection_t target, uint64_t flags)
{
    xpc_create_fn orig = (xpc_create_fn)dlsym(RTLD_NEXT,
        "xpc_connection_create_mach_service");
    fprintf(stderr, "SPY xpc_connection_create_mach_service(%s)\n",
        name ? name : "(null)");
    return orig(name, target, flags);
}

static xpc_connection_t my_xpc_create(const char *name, xpc_connection_t target,
    uint64_t flags)
{
    xpc_create_fn orig = (xpc_create_fn)dlsym(RTLD_NEXT, "xpc_connection_create");
    fprintf(stderr, "SPY xpc_connection_create(%s)\n", name ? name : "(null)");
    return orig(name, target, flags);
}

__attribute__((used)) static struct {
    const void *fn;
    const void *repl;
} interposers[] __attribute__((section("__DATA,__interpose"))) = {
    { (const void *)bootstrap_look_up, (const void *)my_look_up },
    { (const void *)xpc_connection_create_mach_service,
      (const void *)my_xpc_create_mach },
    { (const void *)xpc_connection_create, (const void *)my_xpc_create },
};
