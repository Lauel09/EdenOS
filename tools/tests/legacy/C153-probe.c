// SPDX-License-Identifier: MPL-2.0
// C153 probe: libxpc array typed accessors and their error paths - accessors
// on non-array containers, typed getters over wrong-typed and null elements,
// the data length out-parameter, fd setter, XPC_ARRAY_APPEND, create from
// objects, apply order/early stop and replacement. Each case runs in a forked
// child and prints values and formats only (no addresses, ports, fds or pids).
// API-misuse traps (out-of-range index, set past the end, NULL array/object)
// are not pinned: host libxpc traps there and C104 excluded the same class.
// Host golden: C153-probe.host.txt.
#include <xpc/xpc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* SPIs implemented by both Apple libxpc and Eden libxpc. */
extern const char *xpc_type_get_name(xpc_type_t);
extern xpc_object_t xpc_array_get_array(xpc_object_t, size_t);
extern xpc_object_t xpc_array_get_dictionary(xpc_object_t, size_t);

static xpc_object_t
mkarray(void)
{
    uuid_t u = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    xpc_object_t a = xpc_array_create(NULL, 0);

    xpc_array_append_value(a, xpc_bool_create(true));
    xpc_array_append_value(a, xpc_int64_create(-7));
    xpc_array_append_value(a, xpc_string_create("s"));
    xpc_array_append_value(a, xpc_data_create("xy", 2));
    xpc_array_append_value(a, xpc_uuid_create(u));
    xpc_array_append_value(a, xpc_date_create(42));
    xpc_array_append_value(a, xpc_double_create(1.5));
    xpc_array_append_value(a, xpc_null_create());
    xpc_array_append_value(a, xpc_array_create(NULL, 0));
    xpc_array_append_value(a, xpc_dictionary_create(NULL, NULL, 0));
    return a;
}

static void
container_wrong(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);

    xpc_dictionary_set_int64(d, "a", 1);
    xpc_dictionary_set_int64(d, "b", 2);
    xpc_dictionary_set_int64(d, "c", 3);
    printf("C153 container count: string=%zu int=%zu bool=%zu null=%zu dict3=%zu error=%zu\n",
        xpc_array_get_count(xpc_string_create("hello")),
        xpc_array_get_count(xpc_int64_create(5)),
        xpc_array_get_count(xpc_bool_create(true)),
        xpc_array_get_count(xpc_null_create()),
        xpc_array_get_count(d),
        xpc_array_get_count((xpc_object_t)XPC_ERROR_CONNECTION_INVALID));
    printf("C153 container value: dict 0=%d 1=%d 2=%d string=%d error=%d\n",
        xpc_array_get_value(d, 0) != NULL, xpc_array_get_value(d, 1) != NULL,
        xpc_array_get_value(d, 2) != NULL,
        xpc_array_get_value(xpc_string_create("s"), 0) != NULL,
        xpc_array_get_value((xpc_object_t)XPC_ERROR_CONNECTION_INVALID, 0) != NULL);
}

static void
getter_defaults(void)
{
    xpc_object_t a = mkarray();
    size_t len = 0xAA;
    const void *p;

    printf("C153 getters bool: int=%d string=%d null=%d bool=%d\n",
        xpc_array_get_bool(a, 1), xpc_array_get_bool(a, 2),
        xpc_array_get_bool(a, 7), xpc_array_get_bool(a, 0));
    printf("C153 getters int64: bool=%lld uint=%lld date=%lld double=%lld null=%lld int=%lld\n",
        (long long)xpc_array_get_int64(a, 0),
        (long long)xpc_array_get_int64(a, 1),
        (long long)xpc_array_get_int64(a, 5),
        (long long)xpc_array_get_int64(a, 6),
        (long long)xpc_array_get_int64(a, 7),
        (long long)xpc_array_get_int64(a, 1));
    printf("C153 getters uint64: int=%llu null=%llu\n",
        (unsigned long long)xpc_array_get_uint64(a, 1),
        (unsigned long long)xpc_array_get_uint64(a, 7));
    printf("C153 getters double: int=%f nan_on_int=%d nan_on_null=%d val=%f\n",
        xpc_array_get_double(a, 1), isnan(xpc_array_get_double(a, 1)),
        isnan(xpc_array_get_double(a, 7)), xpc_array_get_double(a, 6));
    printf("C153 getters date: string=%lld null=%lld date=%lld\n",
        (long long)xpc_array_get_date(a, 2),
        (long long)xpc_array_get_date(a, 7),
        (long long)xpc_array_get_date(a, 5));
    printf("C153 getters string: data=%d null=%d string=%d\n",
        xpc_array_get_string(a, 3) != NULL, xpc_array_get_string(a, 7) != NULL,
        xpc_array_get_string(a, 2) != NULL);
    p = xpc_array_get_data(a, 2, &len);
    printf("C153 getters data: string=%d len=%zu", p != NULL, len);
    len = 0xAA;
    p = xpc_array_get_data(a, 7, &len);
    printf(" null=%d len=%zu", p != NULL, len);
    p = xpc_array_get_data(a, 3, NULL);
    printf(" nolen=%d\n", p != NULL);
    printf("C153 getters uuid: string=%d null=%d uuid=%d\n",
        xpc_array_get_uuid(a, 2) != NULL, xpc_array_get_uuid(a, 7) != NULL,
        xpc_array_get_uuid(a, 4) != NULL);
    printf("C153 getters array: dict=%d null=%d array=%d\n",
        xpc_array_get_array(a, 9) != NULL, xpc_array_get_array(a, 7) != NULL,
        xpc_array_get_array(a, 8) != NULL);
    printf("C153 getters dictionary: array=%d null=%d dict=%d\n",
        xpc_array_get_dictionary(a, 8) != NULL,
        xpc_array_get_dictionary(a, 7) != NULL,
        xpc_array_get_dictionary(a, 9) != NULL);
    printf("C153 getters dup_fd: string=%d null=%d\n",
        xpc_array_dup_fd(a, 2), xpc_array_dup_fd(a, 7));
}

static void
fd_setter(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);

    xpc_array_append_value(a, xpc_int64_create(1));
    xpc_array_set_fd(a, 0, -1);
    printf("C153 fd: count=%zu type=%s dup=%d\n", xpc_array_get_count(a),
        xpc_type_get_name(xpc_get_type(xpc_array_get_value(a, 0))),
        xpc_array_dup_fd(a, 0));
}

static void
append_path(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);

    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 9);
    xpc_array_set_string(a, XPC_ARRAY_APPEND, "t");
    printf("C153 append: count=%zu v0=%lld v1=%d v1len=%zu\n",
        xpc_array_get_count(a), (long long)xpc_array_get_int64(a, 0),
        xpc_array_get_string(a, 1) != NULL, xpc_string_get_length(
        xpc_array_get_value(a, 1)));
}

static void
create_objects(void)
{
    xpc_object_t o[3];

    o[0] = xpc_int64_create(1);
    o[1] = xpc_string_create("x");
    o[2] = xpc_bool_create(true);
    xpc_object_t a = xpc_array_create(o, 3);
    printf("C153 create: count=%zu t0=%s t1=%s t2=%s i0=%lld\n",
        xpc_array_get_count(a),
        xpc_type_get_name(xpc_get_type(xpc_array_get_value(a, 0))),
        xpc_type_get_name(xpc_get_type(xpc_array_get_value(a, 1))),
        xpc_type_get_name(xpc_get_type(xpc_array_get_value(a, 2))),
        (long long)xpc_array_get_int64(a, 0));
}

static void
apply_order(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);
    __block int seen = 0, seen2 = 0;

    for (int i = 0; i < 5; i++)
        xpc_array_append_value(a, xpc_int64_create(i * 10));
    bool all = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) {
        printf("C153 apply %zu=%lld\n", i, (long long)xpc_int64_get_value(v));
        seen++;
        return true;
    });
    bool stopped = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) {
        (void)v;
        seen2++;
        return i < 1;
    });
    printf("C153 apply: all=%d seen=%d stop=%d seen2=%d\n", all, seen,
        stopped, seen2);
}

static void
replace_value(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);

    xpc_array_append_value(a, xpc_int64_create(1));
    xpc_array_append_value(a, xpc_int64_create(2));
    xpc_array_set_string(a, 0, "z");
    printf("C153 replace: count=%zu t0=%s t1=%s\n", xpc_array_get_count(a),
        xpc_type_get_name(xpc_get_type(xpc_array_get_value(a, 0))),
        xpc_type_get_name(xpc_get_type(xpc_array_get_value(a, 1))));
}

static struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    {"container", container_wrong},
    {"getters", getter_defaults},
    {"fd", fd_setter},
    {"append", append_path},
    {"create", create_objects},
    {"apply", apply_order},
    {"replace", replace_value},
};

int
main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        fflush(stdout);
        pid_t p = fork();

        if (p == 0) {
            checks[i].fn();
            fflush(stdout);
            _exit(0);
        }
        int st = 0;

        waitpid(p, &st, 0);
        if (WIFSIGNALED(st))
            printf("C153 %s: CRASH sig=%d\n", checks[i].name,
                WTERMSIG(st));
    }
    printf("C153-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
