// SPDX-License-Identifier: MPL-2.0
// C156 probe: libxpc description variants - xpc_copy_clean_description,
// xpc_copy_short_description, xpc_copy_debug_description and the inspect
// variants across every deterministic value type and nesting shape. Each
// case runs in a forked child and prints values and formats only (object
// addresses normalized to 0xADDR; no ports, fds or pids). Multi-key
// dictionaries are avoided: Apple iterates them in hash order, Eden in
// insertion order (C144). fd/shmem/endpoint descriptions are excluded:
// they keep the full form and print page size / descriptor state.
// Host golden: C156-probe.host.txt (TZ=UTC0).
#include <xpc/xpc.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* SPIs implemented by both Apple libxpc and Eden libxpc. */
extern char *xpc_copy_clean_description(xpc_object_t);
extern char *xpc_copy_short_description(xpc_object_t);
extern char *xpc_copy_debug_description(xpc_object_t);
extern char *xpc_inspect_copy_description(xpc_object_t);
extern char *xpc_inspect_copy_short_description(xpc_object_t);
extern char *xpc_inspect_copy_description_local(xpc_object_t);
extern char *xpc_inspect_copy_short_description_local(xpc_object_t);

static void
norm_desc(const char *in, char *out, size_t n)
{
    static const char *const fields[] = {"voucher = ", "string cache = "};
    size_t o = 0;

    for (size_t i = 0; in[i] != 0 && o + 8 < n;) {
        int handled = 0;

        for (size_t f = 0; f < sizeof(fields) / sizeof(fields[0]); f++) {
            size_t fl = strlen(fields[f]);

            if (strncmp(in + i, fields[f], fl) != 0)
                continue;
            o += snprintf(out + o, n - o, "%s0xADDR", fields[f]);
            i += fl;
            while (in[i] == '0' && in[i + 1] == 'x') {
                i += 2;
                while (isxdigit((unsigned char)in[i]))
                    i++;
            }
            handled = 1;
            break;
        }
        if (handled)
            continue;
        if (in[i] == ':' && in[i + 1] == ' ' && in[i + 2] == '0'
            && in[i + 3] == 'x') {
            size_t j = i + 4;

            while (isxdigit((unsigned char)in[j]))
                j++;
            if (in[j] == '>') {
                o += snprintf(out + o, n - o, ": 0xADDR");
                i = j;
                continue;
            }
        }
        out[o++] = in[i++];
    }
    out[o] = 0;
}

static void
show(const char *label, char *s)
{
    char buf[8192];

    if (s == NULL) {
        printf("%s: (null)\n", label);
        return;
    }
    norm_desc(s, buf, sizeof(buf));
    printf("%s: %s\n", label, buf);
    free(s);
}

static xpc_object_t
mkuuid(void)
{
    uuid_t u = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    return (xpc_uuid_create(u));
}

static xpc_object_t
mkarray(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);

    xpc_array_append_value(a, xpc_int64_create(-7));
    xpc_array_append_value(a, xpc_string_create("s"));
    xpc_array_append_value(a, xpc_null_create());
    xpc_array_append_value(a, xpc_bool_create(true));
    xpc_array_append_value(a, xpc_data_create("xy", 2));
    return (a);
}

static xpc_object_t
mkdict(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);

    xpc_dictionary_set_value(d, "arr", mkarray());
    return (d);
}

static void
scalars(void)
{
    xpc_object_t objs[] = {
        xpc_null_create(), xpc_bool_create(true), xpc_bool_create(false),
        xpc_int64_create(-7), xpc_uint64_create(42),
        xpc_double_create(1.5), xpc_double_create(-0.0),
        xpc_double_create(nan("")), xpc_double_create(INFINITY),
        xpc_string_create("hi"), xpc_string_create(""),
        xpc_data_create("xy", 2), xpc_data_create("", 0), mkuuid(),
        xpc_date_create(42),
    };
    const char *names[] = {
        "null", "bool-true", "bool-false", "int64", "uint64", "double",
        "double-negzero", "double-nan", "double-inf", "string", "string-empty",
        "data", "data-empty", "uuid", "date",
    };
    char label[64];

    for (size_t i = 0; i < sizeof(objs) / sizeof(objs[0]); i++) {
        snprintf(label, sizeof(label), "C156 clean %s", names[i]);
        show(label, xpc_copy_clean_description(objs[i]));
        snprintf(label, sizeof(label), "C156 short %s", names[i]);
        show(label, xpc_copy_short_description(objs[i]));
    }
}

static void
containers(void)
{
    xpc_object_t emptya = xpc_array_create(NULL, 0);
    xpc_object_t emptyd = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t nesteda = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t nestedb = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t deep = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t mid = xpc_array_create(NULL, 0);
    xpc_object_t leaf = xpc_dictionary_create(NULL, NULL, 0);

    xpc_dictionary_set_int64(leaf, "k", 5);
    xpc_array_append_value(mid, leaf);
    xpc_dictionary_set_value(deep, "arr", mid);
    xpc_dictionary_set_value(nesteda, "a", mkarray());
    xpc_dictionary_set_value(nestedb, "b", deep);

    show("C156 clean array-empty", xpc_copy_clean_description(emptya));
    show("C156 clean dict-empty", xpc_copy_clean_description(emptyd));
    show("C156 clean array", xpc_copy_clean_description(mkarray()));
    show("C156 clean dict-array", xpc_copy_clean_description(nesteda));
    show("C156 clean dict-deep", xpc_copy_clean_description(nestedb));
    show("C156 clean error",
        xpc_copy_clean_description((xpc_object_t)XPC_ERROR_CONNECTION_INVALID));
    show("C156 short array-empty", xpc_copy_short_description(emptya));
    show("C156 short dict-empty", xpc_copy_short_description(emptyd));
    show("C156 short array", xpc_copy_short_description(mkarray()));
    show("C156 short dict-array", xpc_copy_short_description(nesteda));
    show("C156 short dict-deep", xpc_copy_short_description(nestedb));
    show("C156 short error",
        xpc_copy_short_description((xpc_object_t)XPC_ERROR_CONNECTION_INVALID));
}

static void
debug_eq_desc(void)
{
    xpc_object_t objs[] = {
        xpc_null_create(), xpc_bool_create(true), xpc_int64_create(-7),
        xpc_uint64_create(42), xpc_double_create(1.5),
        xpc_string_create("hi"), xpc_data_create("xy", 2), mkuuid(),
        xpc_date_create(42), mkarray(), mkdict(),
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
    };
    int equal = 0;

    for (size_t i = 0; i < sizeof(objs) / sizeof(objs[0]); i++) {
        char *g = xpc_copy_description(objs[i]);
        char *d = xpc_copy_debug_description(objs[i]);

        if (g != NULL && d != NULL && strcmp(g, d) == 0)
            equal++;
        free(g);
        free(d);
    }
    printf("C156 debug-eq-desc %d/%zu\n", equal,
        sizeof(objs) / sizeof(objs[0]));
}

static void
inspect_null(void)
{
    char *(*fns[])(xpc_object_t) = {
        xpc_inspect_copy_description, xpc_inspect_copy_short_description,
        xpc_inspect_copy_description_local,
        xpc_inspect_copy_short_description_local,
    };
    xpc_object_t objs[] = {
        xpc_null_create(), xpc_bool_create(true), xpc_int64_create(-7),
        xpc_uint64_create(42), xpc_double_create(1.5),
        xpc_string_create("hi"), xpc_data_create("xy", 2), mkuuid(),
        xpc_date_create(42), mkarray(), mkdict(),
        (xpc_object_t)XPC_ERROR_CONNECTION_INVALID,
    };
    int nulls = 0;

    for (size_t f = 0; f < sizeof(fns) / sizeof(fns[0]); f++) {
        for (size_t i = 0; i < sizeof(objs) / sizeof(objs[0]); i++) {
            char *s = fns[f](objs[i]);

            if (s == NULL)
                nulls++;
            free(s);
        }
    }
    printf("C156 inspect-null %d/%zu\n", nulls,
        4 * sizeof(objs) / sizeof(objs[0]));
}

struct test {
    const char *name;
    void (*fn)(void);
};

int
main(void)
{
    struct test tests[] = {
        {"scalars", scalars},
        {"containers", containers},
        {"debug_eq_desc", debug_eq_desc},
        {"inspect_null", inspect_null},
    };
    int cases = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
        pid_t pid = fork();

        if (pid == 0) {
            tests[i].fn();
            _exit(0);
        }
        int status = 0;

        waitpid(pid, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            printf("C156 CRASH %s status=%d\n", tests[i].name, status);
            continue;
        }
        cases++;
    }
    printf("C156-END cases=%d\n", cases);
    return (cases == (int)(sizeof(tests) / sizeof(tests[0])) ? 0 : 1);
}
