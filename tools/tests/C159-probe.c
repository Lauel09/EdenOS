// SPDX-License-Identifier: MPL-2.0
// C159 probe: libxpc dictionary typed accessors and their error paths -
// accessors on non-dictionary objects, every typed getter over wrong-typed,
// null and missing values, the data length out-parameter, the array and
// dictionary getters, dup_fd, NULL-value removal/replacement, create from a
// NULL value, apply early stop, and xpc_data_get_bytes offset/length edges.
// Each case runs in a forked child and prints values and formats only (no
// addresses, ports, fds or pids). API-misuse traps (NULL dictionary/key,
// set_string with a NULL value, get_data with a NULL bytes pointer) are not
// pinned: host libxpc traps there and C104/C153 excluded the same class.
// Host golden: C159-probe.host.txt.
#include <xpc/xpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* SPIs implemented by both Apple libxpc and Eden libxpc. */
extern const char *xpc_type_get_name(xpc_type_t);

static xpc_object_t
mkdict(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t n = xpc_dictionary_create(NULL, NULL, 0);

    xpc_array_append_value(a, xpc_int64_create(1));
    xpc_dictionary_set_int64(n, "k", 5);
    xpc_dictionary_set_bool(d, "bool", true);
    xpc_dictionary_set_int64(d, "int", -7);
    xpc_dictionary_set_uint64(d, "uint", 42);
    xpc_dictionary_set_double(d, "double", 1.5);
    xpc_dictionary_set_string(d, "str", "hi");
    xpc_dictionary_set_data(d, "data", "xy", 2);
    xpc_dictionary_set_uuid(d, "uuid", (const uuid_t){1, 2, 3, 4, 5, 6, 7, 8,
        9, 10, 11, 12, 13, 14, 15, 16});
    xpc_dictionary_set_date(d, "date", 42);
    xpc_dictionary_set_value(d, "arr", a);
    xpc_dictionary_set_value(d, "dict", n);
    xpc_dictionary_set_value(d, "null", xpc_null_create());
    return d;
}

static void
container_wrong(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);

    xpc_array_append_value(a, xpc_int64_create(1));
    xpc_array_append_value(a, xpc_int64_create(2));
    xpc_array_append_value(a, xpc_int64_create(3));
    printf("C159 container count: string=%zu int=%zu bool=%zu null=%zu "
        "array3=%zu error=%zu empty=%zu\n",
        xpc_dictionary_get_count(xpc_string_create("hello")),
        xpc_dictionary_get_count(xpc_int64_create(5)),
        xpc_dictionary_get_count(xpc_bool_create(true)),
        xpc_dictionary_get_count(xpc_null_create()),
        xpc_dictionary_get_count(a),
        xpc_dictionary_get_count((xpc_object_t)XPC_ERROR_CONNECTION_INVALID),
        xpc_dictionary_get_count(xpc_dictionary_create(NULL, NULL, 0)));
    printf("C159 container value: string=%d array=%d error=%d missing=%d\n",
        xpc_dictionary_get_value(xpc_string_create("s"), "x") != NULL,
        xpc_dictionary_get_value(a, "x") != NULL,
        xpc_dictionary_get_value(
            (xpc_object_t)XPC_ERROR_CONNECTION_INVALID, "x") != NULL,
        xpc_dictionary_get_value(mkdict(), "nope") != NULL);
    printf("C159 container remote: string=%d array=%d missing=%d\n",
        xpc_dictionary_get_remote_connection(xpc_string_create("s")) != NULL,
        xpc_dictionary_get_remote_connection(a) != NULL,
        xpc_dictionary_get_remote_connection(mkdict()) != NULL);
}

static void
getter_defaults(void)
{
    xpc_object_t d = mkdict();
    size_t len = 0xAA;
    const void *p;

    printf("C159 getters bool: int=%d str=%d null=%d missing=%d right=%d\n",
        xpc_dictionary_get_bool(d, "int"), xpc_dictionary_get_bool(d, "str"),
        xpc_dictionary_get_bool(d, "null"),
        xpc_dictionary_get_bool(d, "missing"),
        xpc_dictionary_get_bool(d, "bool"));
    printf("C159 getters int64: bool=%lld str=%lld uint=%lld null=%lld "
        "missing=%lld right=%lld\n",
        (long long)xpc_dictionary_get_int64(d, "bool"),
        (long long)xpc_dictionary_get_int64(d, "str"),
        (long long)xpc_dictionary_get_int64(d, "uint"),
        (long long)xpc_dictionary_get_int64(d, "null"),
        (long long)xpc_dictionary_get_int64(d, "missing"),
        (long long)xpc_dictionary_get_int64(d, "int"));
    printf("C159 getters uint64: int=%llu str=%llu null=%llu missing=%llu "
        "right=%llu\n",
        (unsigned long long)xpc_dictionary_get_uint64(d, "int"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "str"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "null"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "missing"),
        (unsigned long long)xpc_dictionary_get_uint64(d, "uint"));
    printf("C159 getters double: int=%f str=%f null=%f missing=%f right=%f\n",
        xpc_dictionary_get_double(d, "int"),
        xpc_dictionary_get_double(d, "str"),
        xpc_dictionary_get_double(d, "null"),
        xpc_dictionary_get_double(d, "missing"),
        xpc_dictionary_get_double(d, "double"));
    printf("C159 getters date: str=%lld null=%lld missing=%lld right=%lld\n",
        (long long)xpc_dictionary_get_date(d, "str"),
        (long long)xpc_dictionary_get_date(d, "null"),
        (long long)xpc_dictionary_get_date(d, "missing"),
        (long long)xpc_dictionary_get_date(d, "date"));
    printf("C159 getters string: int=%d data=%d null=%d missing=%d "
        "right=%s\n",
        xpc_dictionary_get_string(d, "int") != NULL,
        xpc_dictionary_get_string(d, "data") != NULL,
        xpc_dictionary_get_string(d, "null") != NULL,
        xpc_dictionary_get_string(d, "missing") != NULL,
        xpc_dictionary_get_string(d, "str"));
    p = xpc_dictionary_get_data(d, "str", &len);
    printf("C159 getters data: str=%d len=%zu", p != NULL, len);
    len = 0xAA;
    p = xpc_dictionary_get_data(d, "null", &len);
    printf(" null=%d len=%zu", p != NULL, len);
    len = 0xAA;
    p = xpc_dictionary_get_data(d, "missing", &len);
    printf(" missing=%d len=%zu", p != NULL, len);
    p = xpc_dictionary_get_data(d, "data", NULL);
    printf(" nolen=%d\n", p != NULL);
    printf("C159 getters uuid: str=%d null=%d missing=%d right=%d\n",
        xpc_dictionary_get_uuid(d, "str") != NULL,
        xpc_dictionary_get_uuid(d, "null") != NULL,
        xpc_dictionary_get_uuid(d, "missing") != NULL,
        xpc_dictionary_get_uuid(d, "uuid") != NULL);
    printf("C159 getters array: dict=%d str=%d null=%d missing=%d right=%d\n",
        xpc_dictionary_get_array(d, "dict") != NULL,
        xpc_dictionary_get_array(d, "str") != NULL,
        xpc_dictionary_get_array(d, "null") != NULL,
        xpc_dictionary_get_array(d, "missing") != NULL,
        xpc_dictionary_get_array(d, "arr") != NULL);
    printf("C159 getters dictionary: arr=%d str=%d null=%d missing=%d "
        "right=%d\n",
        xpc_dictionary_get_dictionary(d, "arr") != NULL,
        xpc_dictionary_get_dictionary(d, "str") != NULL,
        xpc_dictionary_get_dictionary(d, "null") != NULL,
        xpc_dictionary_get_dictionary(d, "missing") != NULL,
        xpc_dictionary_get_dictionary(d, "dict") != NULL);
    printf("C159 getters dup_fd: str=%d null=%d missing=%d\n",
        xpc_dictionary_dup_fd(d, "str"), xpc_dictionary_dup_fd(d, "null"),
        xpc_dictionary_dup_fd(d, "missing"));
}

static void
data_edges(void)
{
    xpc_object_t data = xpc_data_create("abcdef", 6);
    xpc_object_t empty = xpc_data_create("", 0);
    char buf[8];

    memset(buf, 0, sizeof(buf));
    printf("C159 data bytes: full=%zu rest=%zu at_end=%zu past=%zu "
        "zero=%zu empty=%zu str=%zu\n",
        xpc_data_get_bytes(data, buf, 0, 6),
        xpc_data_get_bytes(data, buf, 2, 100),
        xpc_data_get_bytes(data, buf, 6, 1),
        xpc_data_get_bytes(data, buf, 7, 1),
        xpc_data_get_bytes(data, buf, 0, 0),
        xpc_data_get_bytes(empty, buf, 0, 5),
        xpc_data_get_bytes(xpc_string_create("s"), buf, 0, 5));
    printf("C159 data miscast: len=%zu ptr=%d empty_len=%zu\n",
        xpc_data_get_length(xpc_string_create("s")),
        xpc_data_get_bytes_ptr(xpc_int64_create(5)) != NULL,
        xpc_data_get_length(empty));
}

static void
set_paths(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    const char *keys[2] = {"a", "b"};
    xpc_object_t vals[2];

    xpc_dictionary_set_int64(d, "a", 1);
    printf("C159 set: count1=%zu v1=%lld", xpc_dictionary_get_count(d),
        (long long)xpc_dictionary_get_int64(d, "a"));
    xpc_dictionary_set_value(d, "a", NULL);
    printf(" remove count=%zu get=%d", xpc_dictionary_get_count(d),
        xpc_dictionary_get_value(d, "a") != NULL);
    xpc_dictionary_set_value(d, "missing", NULL);
    printf(" noop count=%zu", xpc_dictionary_get_count(d));
    xpc_dictionary_set_int64(d, "a", 1);
    xpc_dictionary_set_int64(d, "a", 2);
    printf(" replace count=%zu v2=%lld\n", xpc_dictionary_get_count(d),
        (long long)xpc_dictionary_get_int64(d, "a"));
    vals[0] = xpc_int64_create(9);
    vals[1] = NULL;
    xpc_object_t c = xpc_dictionary_create(keys, vals, 2);
    printf("C159 create-null: count=%zu a=%lld b=%d\n",
        xpc_dictionary_get_count(c),
        (long long)xpc_dictionary_get_int64(c, "a"),
        xpc_dictionary_get_value(c, "b") != NULL);
}

static void
apply_stop(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    __block int seen = 0, seen2 = 0;

    xpc_dictionary_set_int64(d, "k", 5);
    bool stopped = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
        seen++;
        printf("C159 apply key=%s val=%lld\n", k,
            (long long)xpc_int64_get_value(v));
        return false;
    });
    bool all = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
        (void)k;
        (void)v;
        seen2++;
        return true;
    });
    printf("C159 apply: stopped=%d seen=%d all=%d seen2=%d\n", stopped, seen,
        all, seen2);
}

static struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    {"container", container_wrong},
    {"getters", getter_defaults},
    {"data", data_edges},
    {"set", set_paths},
    {"apply", apply_stop},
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
            printf("C159 %s: CRASH sig=%d\n", checks[i].name,
                WTERMSIG(st));
    }
    printf("C159-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
