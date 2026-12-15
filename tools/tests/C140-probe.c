// SPDX-License-Identifier: MPL-2.0
// C140 probe: typed getter defaults and xpc_equal edge semantics of libxpc.
// Each check runs in a forked child; only facts that are identical on the
// Apple host and the EdenOS guest are printed (no addresses, ports or fd
// numbers). Host golden: C140-probe.host.txt.
#include <xpc/xpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <math.h>

static xpc_object_t
mk(int kind)
{
    switch (kind) {
    case 0: return xpc_null_create();
    case 1: return xpc_bool_create(true);
    case 2: return xpc_int64_create(-7);
    case 3: return xpc_uint64_create(7);
    case 4: return xpc_double_create(1.5);
    case 5: return xpc_date_create(42);
    case 6: return xpc_string_create("s");
    case 7: return xpc_data_create("xy", 2);
    case 8: return xpc_uuid_create((uuid_t){ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 });
    case 9: return xpc_array_create(NULL, 0);
    case 10: return xpc_dictionary_create(NULL, NULL, 0);
    default: return NULL;
    }
}

static const char *const kind_names[] = {
    "null", "bool", "int", "uint", "dbl", "date", "str", "data", "uuid",
    "arr", "dict", "missing",
};

static void
print_getters(xpc_object_t container, const char *key, size_t index, int by_key)
{
    xpc_object_t v = by_key ? xpc_dictionary_get_value(container, key)
                            : xpc_array_get_value(container, index);
    size_t len = 99;
    const void *p = by_key ? xpc_dictionary_get_data(container, key, &len)
                          : xpc_array_get_data(container, index, &len);
    double d = by_key ? xpc_dictionary_get_double(container, key)
                      : xpc_array_get_double(container, index);
    char dbuf[16];

    if (isnan(d))
        snprintf(dbuf, sizeof(dbuf), "nan");
    else
        snprintf(dbuf, sizeof(dbuf), "%g", d);
    printf("%s: v=%d b=%d i=%lld u=%llu d=%s dt=%lld str=%d data=%d dlen=%zu "
        "uuid=%d arr=%d dict=%d\n", key,
        v != NULL, by_key ? xpc_dictionary_get_bool(container, key) : xpc_bool_get_value(v),
        by_key ? xpc_dictionary_get_int64(container, key) : xpc_int64_get_value(v),
        (unsigned long long)(by_key ? xpc_dictionary_get_uint64(container, key) : xpc_uint64_get_value(v)),
        dbuf,
        by_key ? 0LL : xpc_date_get_value(v),
        by_key ? xpc_dictionary_get_string(container, key) != NULL : xpc_string_get_string_ptr(v) != NULL,
        p != NULL, len,
        by_key ? xpc_dictionary_get_uuid(container, key) != NULL : xpc_uuid_get_bytes(v) != NULL,
        by_key ? xpc_dictionary_get_array(container, key) != NULL : xpc_get_type(xpc_array_get_value(container, index)) == XPC_TYPE_ARRAY,
        by_key ? xpc_dictionary_get_dictionary(container, key) != NULL : xpc_get_type(xpc_array_get_value(container, index)) == XPC_TYPE_DICTIONARY);
}

static void
dict_getter_matrix(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    int k;

    for (k = 0; k < 11; k++) {
        xpc_object_t v = mk(k);
        xpc_dictionary_set_value(d, kind_names[k], v);
        xpc_release(v);
    }
    for (k = 0; k < 12; k++)
        print_getters(d, kind_names[k], 0, 1);
    xpc_release(d);
}

static void
array_getter_matrix(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);
    int k;

    for (k = 0; k < 11; k++) {
        xpc_object_t v = mk(k);
        xpc_array_append_value(a, v);
        xpc_release(v);
    }
    for (k = 0; k < 11; k++)
        print_getters(a, kind_names[k], (size_t)k, 0);
    xpc_release(a);
}

static void
dict_ops(void)
{
    const char *keys[] = { "dup", "dup" };
    xpc_object_t vals[] = { xpc_int64_create(1), xpc_int64_create(2) };
    xpc_object_t d = xpc_dictionary_create(keys, vals, 2);
    xpc_object_t n = xpc_null_create();
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t f = xpc_fd_create(fd);

    xpc_dictionary_set_value(d, "nullv", n);
    xpc_dictionary_set_value(d, "gone", xpc_int64_create(3));
    xpc_dictionary_set_value(d, "gone", NULL);
    xpc_dictionary_set_int64(d, "dup", 5);
    xpc_dictionary_set_value(d, "fd", f);
    printf("count=%zu dup=%lld gone=%d null_nonnull=%d null_type=%d "
        "fd=%d fdi=%d fdmiss=%d\n",
        xpc_dictionary_get_count(d), xpc_dictionary_get_int64(d, "dup"),
        xpc_dictionary_get_value(d, "gone") == NULL,
        xpc_dictionary_get_value(d, "nullv") != NULL,
        xpc_get_type(xpc_dictionary_get_value(d, "nullv")) == XPC_TYPE_NULL,
        xpc_dictionary_dup_fd(d, "fd") >= 0, xpc_dictionary_dup_fd(d, "dup"),
        xpc_dictionary_dup_fd(d, "missing"));
    xpc_release(n); xpc_release(f); xpc_release(d); close(fd);
    xpc_release(vals[0]); xpc_release(vals[1]);
}

static void
array_ops(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t s = xpc_string_create("rep");
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t f = xpc_fd_create(fd);

    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 10);
    xpc_array_set_int64(a, XPC_ARRAY_APPEND, 20);
    xpc_array_set_value(a, 1, s);
    xpc_array_set_value(a, 0, f);
    printf("count=%zu v0_fd=%d v1=%s dup0=%d dup1=%d\n",
        xpc_array_get_count(a),
        xpc_get_type(xpc_array_get_value(a, 0)) == XPC_TYPE_FD,
        xpc_array_get_string(a, 1),
        xpc_array_dup_fd(a, 0) >= 0, xpc_array_dup_fd(a, 1));
    xpc_release(a); xpc_release(s); xpc_release(f); close(fd);
}

static void
typed_get_identity(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t ia = xpc_array_create(NULL, 0);
    xpc_object_t id = xpc_dictionary_create(NULL, NULL, 0);

    xpc_dictionary_set_value(d, "a", ia);
    xpc_dictionary_set_value(d, "d", id);
    xpc_dictionary_set_value(d, "i", xpc_int64_create(1));
    xpc_array_append_value(a, ia);
    xpc_array_append_value(a, id);
    printf("dict_arr_same=%d dict_dict_same=%d dict_cross=%d dict_miss=%d "
        "arr_arr_same=%d arr_dict_same=%d arr_cross=%d\n",
        xpc_dictionary_get_array(d, "a") == ia,
        xpc_dictionary_get_dictionary(d, "d") == id,
        xpc_dictionary_get_dictionary(d, "a") == NULL,
        xpc_dictionary_get_array(d, "missing") == NULL,
        xpc_array_get_value(a, 0) == ia,
        xpc_get_type(xpc_array_get_value(a, 1)) == XPC_TYPE_DICTIONARY,
        xpc_get_type(xpc_array_get_value(a, 0)) == XPC_TYPE_ARRAY);
    xpc_release(d); xpc_release(a); xpc_release(ia); xpc_release(id);
}

static void
equal_identity(void)
{
    xpc_object_t i = xpc_int64_create(7), s = xpc_string_create("s");
    xpc_object_t n = xpc_null_create(), e = (xpc_object_t)XPC_ERROR_CONNECTION_INVALID;
    xpc_object_t nan = xpc_double_create(__builtin_nan(""));
    xpc_object_t inf = xpc_double_create(__builtin_inf());
    xpc_object_t nz = xpc_double_create(-0.0), pz = xpc_double_create(0.0);
    int fd = open("/dev/null", O_RDONLY);
    xpc_object_t f = xpc_fd_create(fd);

    printf("int=%d str=%d null=%d err=%d nan=%d inf=%d fd=%d nan_twin=%d "
        "nan_inf=%d zz=%d\n",
        xpc_equal(i, i), xpc_equal(s, s), xpc_equal(n, n), xpc_equal(e, e),
        xpc_equal(nan, nan), xpc_equal(inf, inf), xpc_equal(f, f),
        xpc_equal(nan, xpc_double_create(__builtin_nan(""))),
        xpc_equal(nan, inf), xpc_equal(nz, pz));
    xpc_release(i); xpc_release(s); xpc_release(n);
    xpc_release(nan); xpc_release(inf); xpc_release(nz); xpc_release(pz);
    xpc_release(f); close(fd);
}

static void
equal_containers(void)
{
    xpc_object_t i = xpc_int64_create(7);
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t na = xpc_array_create(NULL, 0);
    xpc_object_t nd = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t nan = xpc_double_create(__builtin_nan(""));

    xpc_array_append_value(a, i);
    xpc_dictionary_set_value(d, "k", i);
    xpc_array_append_value(na, nan);
    xpc_dictionary_set_value(nd, "k", nan);
    printf("arr_self=%d dict_self=%d arr_copy=%d dict_copy=%d "
        "nan_arr_self=%d nan_arr_copy=%d nan_dict_self=%d nan_dict_copy=%d\n",
        xpc_equal(a, a), xpc_equal(d, d), xpc_equal(a, xpc_copy(a)),
        xpc_equal(d, xpc_copy(d)),
        xpc_equal(na, na), xpc_equal(na, xpc_copy(na)),
        xpc_equal(nd, nd), xpc_equal(nd, xpc_copy(nd)));
    xpc_release(i); xpc_release(a); xpc_release(d);
    xpc_release(na); xpc_release(nd); xpc_release(nan);
}

struct check {
    const char *name;
    void (*fn)(void);
};

static const struct check checks[] = {
    { "dict-getter-matrix", dict_getter_matrix },
    { "array-getter-matrix", array_getter_matrix },
    { "dict-ops", dict_ops },
    { "array-ops", array_ops },
    { "typed-get-identity", typed_get_identity },
    { "equal-identity", equal_identity },
    { "equal-containers", equal_containers },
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
            printf("C140 %s:\n", checks[i].name);
            checks[i].fn();
            fflush(stdout);
            _exit(0);
        }
        int st = 0;
        waitpid(p, &st, 0);
        if (WIFSIGNALED(st))
            printf("C140 %s: CRASH sig=%d\n", checks[i].name, WTERMSIG(st));
    }
    printf("C140-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
