// SPDX-License-Identifier: MPL-2.0
// C164 probe: libxpc data/uuid/date edge arguments -
// xpc_data_get_bytes offset/length edges including SIZE_MAX offsets and
// lengths, zero-length and empty-data pointers, equality/hash/copy of data,
// uuid and date objects, and wrong-type getters. Each case runs in a forked
// child and prints values and formats only (no addresses, ports, fds or
// pids). API-misuse traps (NULL bytes with a non-zero length, a NULL buffer
// with bytes to copy) are not pinned: host libxpc traps there and
// C104/C153/C159 excluded the same class.
// Host golden: C164-probe.host.txt.
#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* SPI implemented by both Apple libxpc and Eden libxpc. */
extern const char *xpc_type_get_name(xpc_type_t);
/* The ravynOS SDK declares this in xpc.h behind #if 0; the host declares it. */
extern xpc_object_t xpc_data_create_with_dispatch_data(dispatch_data_t ddata);

static void
data_bytes_edges(void)
{
    xpc_object_t data = xpc_data_create("abcdef", 6);
    xpc_object_t empty_null = xpc_data_create(NULL, 0);
    xpc_object_t empty_str = xpc_data_create("", 0);
    char buf[8];

    memset(buf, 0xAA, sizeof(buf));
    printf("C164 data full=%zu rest=%zu at_end=%zu past=%zu max_off=%zu "
        "zero_len=%zu\n",
        xpc_data_get_bytes(data, buf, 0, 6),
        xpc_data_get_bytes(data, buf, 2, 100),
        xpc_data_get_bytes(data, buf, 6, 1),
        xpc_data_get_bytes(data, buf, 7, 1),
        xpc_data_get_bytes(data, buf, SIZE_MAX, SIZE_MAX),
        xpc_data_get_bytes(data, buf, 1, 0));
    memset(buf, 0xAA, sizeof(buf));
    printf("C164 data partial=%zu keep=%d,%d\n",
        xpc_data_get_bytes(data, buf, 2, 2), buf[2] == (char)0xAA,
        buf[3] == (char)0xAA);
    printf("C164 data size_max: rest=%zu last=%zu\n",
        xpc_data_get_bytes(data, buf, 1, SIZE_MAX),
        xpc_data_get_bytes(data, buf, 5, SIZE_MAX));
    printf("C164 data empties: null_len=%zu null_ptr=%d str_len=%zu "
        "str_ptr=%d null_bytes=%zu\n",
        xpc_data_get_length(empty_null),
        xpc_data_get_bytes_ptr(empty_null) != NULL,
        xpc_data_get_length(empty_str),
        xpc_data_get_bytes_ptr(empty_str) != NULL,
        xpc_data_get_bytes(empty_null, buf, 0, 5));
    printf("C164 data wrong-type: str_len=%zu str_ptr=%d int_bytes=%zu "
        "uuid_len=%zu\n",
        xpc_data_get_length(xpc_string_create("hello")),
        xpc_data_get_bytes_ptr(xpc_int64_create(5)) != NULL,
        xpc_data_get_bytes(xpc_string_create("s"), buf, 0, 5),
        xpc_data_get_length(xpc_uuid_create((const uuid_t){
            1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16})));
}

static void
data_equal_copy(void)
{
    xpc_object_t a = xpc_data_create("hello", 5);
    xpc_object_t b = xpc_data_create("hello", 5);
    xpc_object_t c = xpc_data_create("hellp", 5);
    xpc_object_t d = xpc_data_create("hello!", 6);
    xpc_object_t e1 = xpc_data_create(NULL, 0);
    xpc_object_t e2 = xpc_data_create("", 0);
    xpc_object_t cp = xpc_copy(a);

    printf("C164 data equal: same=%d diff=%d longer=%d empty=%d "
        "empty_str=%d string=%d copy=%d copy_ptr_same=%d\n",
        xpc_equal(a, b), xpc_equal(a, c), xpc_equal(a, d),
        xpc_equal(e1, e2), xpc_equal(e1, xpc_data_create(NULL, 0)),
        xpc_equal(a, xpc_string_create("hello")), xpc_equal(a, cp),
        xpc_data_get_bytes_ptr(a) == xpc_data_get_bytes_ptr(cp));
    printf("C164 data hash: same=%d empty=%d diff=%d\n",
        xpc_hash(a) == xpc_hash(b), xpc_hash(e1) == xpc_hash(e2),
        xpc_hash(a) != xpc_hash(c));
    printf("C164 data copy: len=%zu bytes=%c%c\n",
        xpc_data_get_length(cp),
        ((const char *)xpc_data_get_bytes_ptr(cp))[0],
        ((const char *)xpc_data_get_bytes_ptr(cp))[4]);
}

static void
uuid_edges(void)
{
    uuid_t u = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    uuid_t v = {15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0};
    xpc_object_t a = xpc_uuid_create(u);
    xpc_object_t b = xpc_uuid_create(u);
    xpc_object_t c = xpc_uuid_create(v);
    xpc_object_t data16 = xpc_data_create(u, sizeof(uuid_t));
    xpc_object_t cp = xpc_copy(a);
    const uint8_t *p = xpc_uuid_get_bytes(a);

    printf("C164 uuid bytes: %02x%02x%02x%02x-%02x%02x%02x%02x-%02x%02x"
        "%02x%02x-%02x%02x%02x%02x\n", p[0], p[1], p[2], p[3], p[4], p[5],
        p[6], p[7], p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15]);
    printf("C164 uuid get: null=%d data=%d str=%d\n",
        xpc_uuid_get_bytes(NULL) != NULL,
        xpc_uuid_get_bytes(data16) != NULL,
        xpc_uuid_get_bytes(xpc_string_create("s")) != NULL);
    printf("C164 uuid equal: same=%d diff=%d data=%d copy=%d hash=%d\n",
        xpc_equal(a, b), xpc_equal(a, c), xpc_equal(a, data16),
        xpc_equal(a, cp), xpc_hash(a) == xpc_hash(b));
    printf("C164 uuid copy: bytes=%d\n",
        memcmp(xpc_uuid_get_bytes(cp), u, sizeof(uuid_t)) == 0);
}

static void
date_edges(void)
{
    xpc_object_t lo = xpc_date_create(INT64_MIN);
    xpc_object_t hi = xpc_date_create(INT64_MAX);
    xpc_object_t z = xpc_date_create(0);
    xpc_object_t z2 = xpc_date_create(0);
    xpc_object_t cp = xpc_copy(z);
    xpc_object_t now = xpc_date_create_from_current();

    printf("C164 date value: min=%lld max=%lld zero=%lld\n",
        (long long)xpc_date_get_value(lo),
        (long long)xpc_date_get_value(hi),
        (long long)xpc_date_get_value(z));
    printf("C164 date get: null=%lld str=%lld data=%lld uint=%lld\n",
        (long long)xpc_date_get_value(NULL),
        (long long)xpc_date_get_value(xpc_string_create("s")),
        (long long)xpc_date_get_value(xpc_data_create("x", 1)),
        (long long)xpc_date_get_value(xpc_uint64_create(7)));
    printf("C164 date equal: same=%d diff=%d int64=%d copy=%d hash=%d\n",
        xpc_equal(z, z2), xpc_equal(z, xpc_date_create(1)),
        xpc_equal(z, xpc_int64_create(0)), xpc_equal(z, cp),
        xpc_hash(z) == xpc_hash(z2));
    printf("C164 date now: positive=%d\n",
        xpc_date_get_value(now) > 0);
}

static void
data_offset_overflow(void)
{
    xpc_object_t data = xpc_data_create("abcdef", 6);
    xpc_object_t empty = xpc_data_create(NULL, 0);
    char buf[8];

    memset(buf, 0xAA, sizeof(buf));
    printf("C164 data ovf: off2max=%zu off2max1=%zu off5max=%zu "
        "empty_max=%zu nullbuf=%zu\n",
        xpc_data_get_bytes(data, buf, 2, SIZE_MAX),
        xpc_data_get_bytes(data, buf, 2, SIZE_MAX - 1),
        xpc_data_get_bytes(data, buf, 5, SIZE_MAX),
        xpc_data_get_bytes(empty, buf, SIZE_MAX, SIZE_MAX),
        xpc_data_get_bytes(data, NULL, 0, 0));
    printf("C164 data ovf keep=%d,%d,%d\n", buf[0] == (char)0xAA,
        buf[1] == (char)0xAA, buf[2] == (char)0xAA);
    printf("C164 data ptr stable=%d copy stable=%d\n",
        xpc_data_get_bytes_ptr(data) == xpc_data_get_bytes_ptr(data),
        xpc_data_get_bytes_ptr(xpc_copy(data)) ==
        xpc_data_get_bytes_ptr(data));
}

static void
container_data_getters(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t a = xpc_array_create(NULL, 0);
    size_t len;
    const void *p;

    xpc_dictionary_set_data(d, "data", "xyz", 3);
    xpc_dictionary_set_string(d, "str", "s");
    xpc_dictionary_set_uuid(d, "uuid", (const uuid_t){
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
    xpc_dictionary_set_date(d, "date", 42);
    len = 0xAA;
    p = xpc_dictionary_get_data(d, "data", &len);
    printf("C164 cdict data: right=%d len=%zu", p != NULL, len);
    len = 0xAA;
    p = xpc_dictionary_get_data(d, "str", &len);
    printf(" str=%d len=%zu", p != NULL, len);
    len = 0xAA;
    p = xpc_dictionary_get_data(d, "missing", &len);
    printf(" missing=%d len=%zu\n", p != NULL, len);
    printf("C164 cdict uuid: right=%d str=%d date=%d missing=%d\n",
        xpc_dictionary_get_uuid(d, "uuid") != NULL,
        xpc_dictionary_get_uuid(d, "str") != NULL,
        xpc_dictionary_get_uuid(d, "date") != NULL,
        xpc_dictionary_get_uuid(d, "missing") != NULL);
    printf("C164 cdict date: right=%lld str=%lld uuid=%lld missing=%lld\n",
        (long long)xpc_dictionary_get_date(d, "date"),
        (long long)xpc_dictionary_get_date(d, "str"),
        (long long)xpc_dictionary_get_date(d, "uuid"),
        (long long)xpc_dictionary_get_date(d, "missing"));

    xpc_array_append_value(a, xpc_data_create("ab", 2));
    xpc_array_append_value(a, xpc_string_create("s"));
    xpc_array_append_value(a, xpc_uuid_create((const uuid_t){
        9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9}));
    xpc_array_append_value(a, xpc_date_create(-5));
    len = 0xAA;
    p = xpc_array_get_data(a, 0, &len);
    printf("C164 carr data: right=%d len=%zu", p != NULL, len);
    len = 0xAA;
    p = xpc_array_get_data(a, 1, &len);
    printf(" str=%d len=%zu", p != NULL, len);
    printf("C164 carr uuid: right=%d str=%d data=%d\n",
        xpc_array_get_uuid(a, 2) != NULL, xpc_array_get_uuid(a, 1) != NULL,
        xpc_array_get_uuid(a, 0) != NULL);
    printf("C164 carr date: right=%lld str=%lld\n",
        (long long)xpc_array_get_date(a, 3),
        (long long)xpc_array_get_date(a, 1));
}

static void
scalar_getters(void)
{
    xpc_object_t str = xpc_string_create("hi");
    xpc_object_t data = xpc_data_create("xy", 2);
    xpc_object_t nul = xpc_null_create();

    printf("C164 scalar string: len_null=%zu len_int=%zu len_data=%zu "
        "ptr_null=%d ptr_int=%d right=%s\n",
        xpc_string_get_length(NULL),
        xpc_string_get_length(xpc_int64_create(5)),
        xpc_string_get_length(data),
        xpc_string_get_string_ptr(NULL) != NULL,
        xpc_string_get_string_ptr(xpc_int64_create(5)) != NULL,
        xpc_string_get_string_ptr(str));
    printf("C164 scalar prim: int_str=%lld int_null=%lld uint_str=%llu "
        "bool_int=%d bool_null=%d double_str=%f double_null=%f\n",
        (long long)xpc_int64_get_value(str),
        (long long)xpc_int64_get_value(NULL),
        (unsigned long long)xpc_uint64_get_value(str),
        xpc_bool_get_value(xpc_int64_create(1)),
        xpc_bool_get_value(NULL),
        xpc_double_get_value(str),
        xpc_double_get_value(NULL));
    printf("C164 scalar type: null=%d null_name=%s int=%s data=%s "
        "err=%s\n",
        xpc_get_type(NULL) == NULL,
        xpc_type_get_name(xpc_get_type(nul)),
        xpc_type_get_name(xpc_get_type(xpc_int64_create(1))),
        xpc_type_get_name(xpc_get_type(data)),
        xpc_type_get_name(xpc_get_type(
            (xpc_object_t)XPC_ERROR_CONNECTION_INVALID)));
}

static void
dispatch_data_edges(void)
{
    const char *msg = "hello-world";
    dispatch_data_t dd = dispatch_data_create(msg, strlen(msg), NULL,
        DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    const void *mp = NULL;
    size_t ml = 0;
    dispatch_data_t mapped = dispatch_data_create_map(dd, &mp, &ml);
    xpc_object_t xd = xpc_data_create_with_dispatch_data(dd);
    int same_before = xpc_data_get_bytes_ptr(xd) == mp;
    char buf[16];
    size_t n;

    dispatch_release(mapped);
    dispatch_release(dd);
    n = xpc_data_get_bytes(xd, buf, 0, sizeof(buf));
    printf("C164 dd: same_before=%d n=%zu eq=%d same_after=%d eq_data=%d "
        "empty=%zu\n", same_before, n,
        n == strlen(msg) && memcmp(buf, msg, n) == 0,
        xpc_data_get_bytes_ptr(xd) == mp,
        xpc_equal(xd, xpc_data_create(msg, strlen(msg))),
        xpc_data_get_length(xpc_data_create_with_dispatch_data(
            dispatch_data_create("", 0, NULL,
            DISPATCH_DATA_DESTRUCTOR_DEFAULT))));
    xpc_release(xd);
}

static struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    {"data-bytes", data_bytes_edges},
    {"data-equal", data_equal_copy},
    {"uuid", uuid_edges},
    {"date", date_edges},
    {"data-ovf", data_offset_overflow},
    {"container", container_data_getters},
    {"scalar", scalar_getters},
    {"dispatch-data", dispatch_data_edges},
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
            printf("C164 %s: CRASH sig=%d\n", checks[i].name,
                WTERMSIG(st));
    }
    printf("C164-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
