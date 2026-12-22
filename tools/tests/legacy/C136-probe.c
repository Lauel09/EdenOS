// SPDX-License-Identifier: MPL-2.0
// C136 probe: fd and Mach-send/recv object ownership, equality and copy
// semantics of libxpc. Each check runs in a forked child; only facts that
// are identical on the Apple host and the EdenOS guest are printed (no
// addresses, port names or fd numbers). Host golden: C136-probe.host.txt.
#include <xpc/xpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <mach/mach.h>

extern xpc_object_t xpc_mach_send_create(mach_port_t);
extern xpc_object_t xpc_mach_recv_create(mach_port_t);
extern mach_port_t xpc_mach_send_copy_right(xpc_object_t);
extern mach_port_t xpc_mach_send_get_right(xpc_object_t);
extern mach_port_t xpc_mach_recv_extract_right(xpc_object_t);
extern void xpc_dictionary_set_mach_recv(xpc_object_t, const char *, mach_port_t);
extern void xpc_dictionary_set_mach_send(xpc_object_t, const char *, mach_port_t);
extern mach_port_t xpc_dictionary_copy_mach_send(xpc_object_t, const char *);
extern mach_port_t xpc_array_copy_mach_send(xpc_object_t, size_t);
extern void xpc_array_set_mach_send(xpc_object_t, size_t, mach_port_t);

static const char *
obj_state(xpc_object_t o)
{
    return o != NULL ? "nonnull" : "NULL";
}

static unsigned
send_refs(mach_port_t p)
{
    mach_port_urefs_t n = 0;

    if (mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND,
        &n) != KERN_SUCCESS)
        return 0;
    return n;
}

static mach_port_t
make_recv(mach_port_t *rp)
{
    *rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
        rp) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    return *rp;
}

static void
fd_create_dup(void)
{
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t o = xpc_fd_create(fd);
    int d;

    close(fd);
    d = xpc_fd_dup(o);
    printf("dup=%s\n", d >= 0 ? "ok" : "BAD");
    if (d >= 0)
        close(d);
    xpc_release(o);
}

static void
fd_create_closed(void)
{
    int fd = open("/dev/null", O_RDONLY);

    close(fd);
    printf("obj=%s\n", obj_state(xpc_fd_create(fd)));
}

static void
fd_create_neg(void)
{
    xpc_object_t o = xpc_fd_create(-1);

    printf("obj=%s dup=%d\n", obj_state(o), o != NULL ? xpc_fd_dup(o) : -2);
    xpc_release(o);
}

static void
fd_dup_cloexec(void)
{
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t o = xpc_fd_create(fd);
    int d = xpc_fd_dup(o);

    printf("cloexec=%d\n", d >= 0 ? !!(fcntl(d, F_GETFD) & FD_CLOEXEC) : -1);
    if (d >= 0)
        close(d);
    close(fd);
    xpc_release(o);
}

static void
fd_equal(void)
{
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t a = xpc_fd_create(fd);
    xpc_object_t b = xpc_fd_create(fd);
    xpc_object_t c = xpc_copy(a);

    printf("self=%d twin=%d copy=%d\n", xpc_equal(a, a), xpc_equal(a, b),
        xpc_equal(a, c));
    xpc_release(a);
    xpc_release(b);
    xpc_release(c);
    close(fd);
}

static void
fd_copy_survives(void)
{
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t a = xpc_fd_create(fd);
    xpc_object_t c = xpc_copy(a);
    int d;

    xpc_release(a);
    d = xpc_fd_dup(c);
    printf("dup_after_orig_release=%s\n", d >= 0 ? "ok" : "BAD");
    if (d >= 0)
        close(d);
    xpc_release(c);
    close(fd);
}

static void
fd_dict_set(void)
{
    xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
    int fd = open("/dev/null", O_RDONLY);
    int g;

    xpc_dictionary_set_fd(dict, "k", fd);
    close(fd);
    g = xpc_dictionary_dup_fd(dict, "k");
    printf("dup=%s cloexec=%d\n", g >= 0 ? "ok" : "BAD",
        g >= 0 ? !!(fcntl(g, F_GETFD) & FD_CLOEXEC) : -1);
    if (g >= 0)
        close(g);
    xpc_release(dict);
}

static void
fd_array_set(void)
{
    xpc_object_t arr = xpc_array_create(NULL, 0);
    int fd = open("/dev/null", O_RDONLY);
    int g;

    xpc_array_append_value(arr, xpc_null_create());
    xpc_array_set_fd(arr, 0, fd);
    close(fd);
    g = xpc_array_dup_fd(arr, 0);
    printf("dup=%s\n", g >= 0 ? "ok" : "BAD");
    if (g >= 0)
        close(g);
    xpc_release(arr);
}

static void
fd_get_type(void)
{
    xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t v;

    xpc_dictionary_set_fd(dict, "k", fd);
    v = xpc_dictionary_get_value(dict, "k");
    printf("type_fd=%d\n", xpc_get_type(v) == XPC_TYPE_FD);
    close(fd);
    xpc_release(dict);
}

static void
fd_release_keeps_caller(void)
{
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t o = xpc_fd_create(fd);

    xpc_release(o);
    printf("caller=%d\n", fcntl(fd, F_GETFD) != -1);
    close(fd);
}

static void
mach_send_create(void)
{
    mach_port_t rp;
    unsigned r0, r1, r2, r3, r4;
    xpc_object_t m;
    mach_port_t g, c;

    if (make_recv(&rp) == MACH_PORT_NULL) {
        printf("allocate=BAD\n");
        return;
    }
    mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    r0 = send_refs(rp);
    m = xpc_mach_send_create(rp);
    r1 = send_refs(rp);
    g = xpc_mach_send_get_right(m);
    r2 = send_refs(rp);
    c = xpc_mach_send_copy_right(m);
    r3 = send_refs(rp);
    printf("create=%d get=%d copy=%d same=%d,%d ",
        (int)r1 - (int)r0, (int)r2 - (int)r1, (int)r3 - (int)r2,
        g == rp, c == rp);
    xpc_release(m);
    r4 = send_refs(rp);
    printf("release=%d\n", (int)r4 - (int)r3);
    if (r4 > 0)
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND,
            -(int)r4);
    mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
mach_send_dict(void)
{
    mach_port_t rp;
    xpc_object_t d;
    unsigned r0, r1, r2, r3;
    mach_port_t c;

    if (make_recv(&rp) == MACH_PORT_NULL) {
        printf("allocate=BAD\n");
        return;
    }
    mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    d = xpc_dictionary_create(NULL, NULL, 0);
    r0 = send_refs(rp);
    xpc_dictionary_set_mach_send(d, "p", rp);
    r1 = send_refs(rp);
    c = xpc_dictionary_copy_mach_send(d, "p");
    r2 = send_refs(rp);
    xpc_release(d);
    r3 = send_refs(rp);
    printf("set=%d copy=%d same=%d release=%d\n", (int)r1 - (int)r0,
        (int)r2 - (int)r1, c == rp, (int)r3 - (int)r2);
    if (r3 > 0)
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND,
            -(int)r3);
    mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
mach_send_array(void)
{
    mach_port_t rp;
    xpc_object_t a;
    unsigned r0, r1, r2, r3;
    mach_port_t c;

    if (make_recv(&rp) == MACH_PORT_NULL) {
        printf("allocate=BAD\n");
        return;
    }
    mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    a = xpc_array_create(NULL, 0);
    xpc_array_append_value(a, xpc_null_create());
    r0 = send_refs(rp);
    xpc_array_set_mach_send(a, 0, rp);
    r1 = send_refs(rp);
    c = xpc_array_copy_mach_send(a, 0);
    r2 = send_refs(rp);
    xpc_release(a);
    r3 = send_refs(rp);
    printf("set=%d copy=%d same=%d release=%d\n", (int)r1 - (int)r0,
        (int)r2 - (int)r1, c == rp, (int)r3 - (int)r2);
    if (r3 > 0)
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND,
            -(int)r3);
    mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
mach_recv_owns(void)
{
    mach_port_t rp;
    xpc_object_t d;
    mach_port_urefs_t n = 0;
    int alive_set, alive_rel;

    if (make_recv(&rp) == MACH_PORT_NULL) {
        printf("allocate=BAD\n");
        return;
    }
    d = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_mach_recv(d, "r", rp);
    alive_set = mach_port_get_refs(mach_task_self(), rp,
        MACH_PORT_RIGHT_RECEIVE, &n) == KERN_SUCCESS;
    xpc_release(d);
    alive_rel = mach_port_get_refs(mach_task_self(), rp,
        MACH_PORT_RIGHT_RECEIVE, &n) == KERN_SUCCESS;
    printf("set_alive=%d release_alive=%d\n", alive_set, alive_rel);
    if (alive_rel)
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
mach_recv_extract(void)
{
    mach_port_t rp;
    xpc_object_t o;
    mach_port_t got;
    mach_port_urefs_t n = 0;
    int alive;

    if (make_recv(&rp) == MACH_PORT_NULL) {
        printf("allocate=BAD\n");
        return;
    }
    o = xpc_mach_recv_create(rp);
    got = xpc_mach_recv_extract_right(o);
    xpc_release(o);
    alive = mach_port_get_refs(mach_task_self(), rp,
        MACH_PORT_RIGHT_RECEIVE, &n) == KERN_SUCCESS;
    printf("first=%d alive_after_release=%d\n", got == rp, alive);
    if (alive)
        mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
}

static void
copy_immutable(void)
{
    xpc_object_t b = xpc_bool_create(true);
    xpc_object_t i = xpc_int64_create(9);
    xpc_object_t s = xpc_string_create("s");
    xpc_object_t n = xpc_null_create();
    xpc_object_t c[4];
    int same[4];
    int k;

    c[0] = xpc_copy(b); c[1] = xpc_copy(i); c[2] = xpc_copy(s); c[3] = xpc_copy(n);
    same[0] = c[0] == b; same[1] = c[1] == i; same[2] = c[2] == s; same[3] = c[3] == n;
    printf("bool=%d int=%d string=%d null=%d\n", same[0], same[1], same[2], same[3]);
    for (k = 0; k < 4; k++)
        xpc_release(c[k]);
    xpc_release(b); xpc_release(i); xpc_release(s); xpc_release(n);
}

static void
copy_error(void)
{
    xpc_object_t e = XPC_ERROR_CONNECTION_INVALID;
    xpc_object_t c = xpc_copy(e);
    const char *desc = c != NULL ?
        xpc_dictionary_get_string(c, XPC_ERROR_KEY_DESCRIPTION) : NULL;

    printf("nonnull=%d dict=%d equal=%d get=%s\n", c != NULL,
        c != NULL && xpc_get_type(c) == XPC_TYPE_DICTIONARY,
        c != NULL && xpc_equal(c, e), desc != NULL ? desc : "NULL");
    xpc_release(c);
}

static void
copy_mach_send(void)
{
    xpc_object_t m = xpc_mach_send_create(mach_task_self());
    xpc_object_t c = xpc_copy(m);

    printf("same=%d\n", c == m);
    xpc_release(c);
    xpc_release(m);
}

struct check {
    const char *name;
    void (*fn)(void);
};

static const struct check checks[] = {
    { "fd-create-dup", fd_create_dup },
    { "fd-create-closed", fd_create_closed },
    { "fd-create-neg", fd_create_neg },
    { "fd-dup-cloexec", fd_dup_cloexec },
    { "fd-equal", fd_equal },
    { "fd-copy-survives", fd_copy_survives },
    { "fd-dict-set", fd_dict_set },
    { "fd-array-set", fd_array_set },
    { "fd-get-type", fd_get_type },
    { "fd-release-caller", fd_release_keeps_caller },
    { "mach-send-create", mach_send_create },
    { "mach-send-dict", mach_send_dict },
    { "mach-send-array", mach_send_array },
    { "mach-recv-owns", mach_recv_owns },
    { "mach-recv-extract", mach_recv_extract },
    { "copy-immutable", copy_immutable },
    { "copy-error", copy_error },
    { "copy-mach-send", copy_mach_send },
};

int
main(void)
{
    size_t i;

    setvbuf(stdout, NULL, _IONBF, 0);
    for (i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        fflush(stdout);
        pid_t p = fork();
        if (p == 0) {
            printf("C136 %s: ", checks[i].name);
            checks[i].fn();
            fflush(stdout);
            _exit(0);
        }
        int st = 0;
        waitpid(p, &st, 0);
        if (WIFSIGNALED(st))
            printf("C136 %s: CRASH sig=%d\n", checks[i].name, WTERMSIG(st));
    }
    printf("C136-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
