// SPDX-License-Identifier: MPL-2.0
// Host probe: speak the launchctl<->launchd XPC pipe protocol directly.
// Sends routine 0x33c (print domain) for the system domain with a shmem
// buffer and dumps the reply + buffer. Read-only; safe on the host.
#include <mach/mach.h>
#include <xpc/xpc.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef xpc_object_t (*pipe_create_from_port_t)(mach_port_t, uint64_t);
typedef int (*pipe_iface_t)(xpc_object_t, uint64_t, xpc_object_t, xpc_object_t *, uint64_t);

extern mach_port_t bootstrap_port;

static void dump(const char *tag, xpc_object_t o)
{
    char *s = o ? xpc_copy_description(o) : NULL;
    printf("%s=%s\n", tag, s ? s : "(null)");
    free(s);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *dom = argc > 1 ? argv[1] : "system";
    uint64_t type = argc > 2 ? strtoull(argv[2], NULL, 0) : 1;
    uint64_t handle = argc > 3 ? strtoull(argv[3], NULL, 0) : 0;

    void *h = dlopen("/usr/lib/system/libxpc.dylib", RTLD_NOW);
    if (!h) { printf("dlopen failed: %s\n", dlerror()); return 1; }
    pipe_create_from_port_t cfp = (pipe_create_from_port_t)dlsym(h, "xpc_pipe_create_from_port");
    pipe_iface_t pir = (pipe_iface_t)dlsym(h, "_xpc_pipe_interface_routine");
    printf("bootstrap_port=%x cfp=%p pir=%p\n", bootstrap_port, (void *)cfp, (void *)pir);
    if (!pir || !cfp)
        return 1;

    xpc_object_t pipe = cfp(bootstrap_port, 4);
    dump("pipe", pipe);

    size_t cap = 1 << 20;
    void *region = NULL;
    if (posix_memalign(&region, 16384, cap) != 0 || region == NULL)
        return 1;
    memset(region, 0, cap);
    xpc_object_t shmem = xpc_shmem_create(region, cap);
    xpc_object_t msg = xpc_dictionary_create_empty();
    xpc_dictionary_set_uint64(msg, "type", type);
    xpc_dictionary_set_uint64(msg, "handle", handle);
    xpc_dictionary_set_value(msg, "shmem", shmem);
    dump("msg", msg);

    xpc_object_t reply = NULL;
    int r = pir(pipe, 0x33c, msg, &reply, 0);
    printf("pir rc=%d\n", r);
    dump("reply", reply);
    if (reply) {
        uint64_t n = xpc_dictionary_get_uint64(reply, "bytes-written");
        printf("bytes-written=%llu\n", (unsigned long long)n);
        if (n > 0 && n <= cap) {
            printf("----buffer----\n%.*s----end----\n", (int)n, (char *)region);
        }
        xpc_release(reply);
    }
    xpc_release(msg);
    xpc_release(shmem);
    return 0;
}
