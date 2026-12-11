/*
 * a14-sls-connect.c — host probe: which bootstrap name does macOS's own
 * SkyLight client API look up when it opens a connection, and what does
 * SLSDefaultConnection() return?  Facts only (no disassembly).
 *
 * Build:
 *   clang -o a14-sls-connect a14-sls-connect.c
 * Run:
 *   DYLD_INSERT_LIBRARIES=./a14-bootstrap-spy.dylib ./a14-sls-connect
 */
#include <stdio.h>
#include <dlfcn.h>
#include <stdint.h>

typedef int32_t CGSConnectionID;
typedef CGSConnectionID (*conn_fn)(void);

int main(void)
{
    void *sky = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight",
        RTLD_LAZY);
    if (!sky) {
        printf("dlopen-fail %s\n", dlerror());
        return 1;
    }
    const char *fns[] = { "SLSDefaultConnection", "SLSMainConnectionID",
        "SLSDefaultConnectionForThread", "SLSNewConnection", NULL };
    for (int i = 0; fns[i]; i++) {
        void *p = dlsym(sky, fns[i]);
        printf("symbol %-32s %s\n", fns[i], p ? "present" : "absent");
        if (!p || (i > 0 && i != 1))
            continue;
        conn_fn f = (conn_fn)p;
        CGSConnectionID c = f();
        printf("call   %-32s -> %d\n", fns[i], (int)c);
    }
    return 0;
}
