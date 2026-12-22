// SPDX-License-Identifier: MPL-2.0
// C144 probe: xpc_copy_description format across every value type, array
// capacity growth and date rendering. Each check runs in a forked child and
// prints a normalized line (object addresses become 0xADDR; data contents
// stay raw). Host golden: C144-probe.host.txt.
#include <xpc/xpc.h>
#include <ctype.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <uuid/uuid.h>
#include <sys/wait.h>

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
print_desc(const char *name, xpc_object_t o)
{
    char *d = xpc_copy_description(o);
    char buf[16384];

    norm_desc(d, buf, sizeof(buf));
    printf("%s => %s\n", name, buf);
    free(d);
}

static int
line_cmp(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void
print_desc_sorted(const char *name, xpc_object_t o)
{
    char *d = xpc_copy_description(o);
    char buf[16384];
    char *lines[128];
    size_t count = 0;

    norm_desc(d, buf, sizeof(buf));
    for (char *p = strtok(buf, "\n"); p != NULL; p = strtok(NULL, "\n")) {
        if (count < sizeof(lines) / sizeof(lines[0]))
            lines[count++] = p;
    }
    qsort(lines, count, sizeof(lines[0]), line_cmp);
    printf("%s =>\n", name);
    for (size_t i = 0; i < count; i++)
        printf("| %s\n", lines[i]);
    free(d);
}

static void
print_first_line(const char *name, xpc_object_t o)
{
    char *d = xpc_copy_description(o);
    char buf[16384];
    char *nl;

    norm_desc(d, buf, sizeof(buf));
    nl = strchr(buf, '\n');
    if (nl != NULL)
        *nl = 0;
    printf("%s => %s\n", name, buf);
    free(d);
}

static void
scalars(void)
{
    xpc_object_t o;

    o = xpc_null_create();
    print_desc("null", o);
    xpc_release(o);
    o = xpc_bool_create(true);
    print_desc("bool-true", o);
    xpc_release(o);
    o = xpc_bool_create(false);
    print_desc("bool-false", o);
    xpc_release(o);
    o = xpc_int64_create(-7);
    print_desc("int-neg", o);
    xpc_release(o);
    o = xpc_int64_create(INT64_MIN);
    print_desc("int-min", o);
    xpc_release(o);
    o = xpc_int64_create(INT64_MAX);
    print_desc("int-max", o);
    xpc_release(o);
    o = xpc_uint64_create(0);
    print_desc("uint-0", o);
    xpc_release(o);
    o = xpc_uint64_create(UINT64_MAX);
    print_desc("uint-max", o);
    xpc_release(o);
    o = xpc_double_create(1.5);
    print_desc("dbl-1.5", o);
    xpc_release(o);
    o = xpc_double_create(-0.0);
    print_desc("dbl-neg0", o);
    xpc_release(o);
    o = xpc_double_create(NAN);
    print_desc("dbl-nan", o);
    xpc_release(o);
    o = xpc_double_create(INFINITY);
    print_desc("dbl-inf", o);
    xpc_release(o);
    o = xpc_double_create(0.1);
    print_desc("dbl-0.1", o);
    xpc_release(o);
    o = xpc_double_create(DBL_MIN);
    print_desc("dbl-min", o);
    xpc_release(o);
    {
        uuid_t u = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};

        o = xpc_uuid_create(u);
        print_desc("uuid", o);
        xpc_release(o);
    }
}

static void
dates(void)
{
    static const int64_t values[] = {
        0, 42, 999999999, 1000000000, 1234567890LL * 1000000000LL,
        -1, -1000000000LL, INT64_MAX, INT64_MIN
    };
    char name[32];

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        xpc_object_t o = xpc_date_create(values[i]);

        snprintf(name, sizeof(name), "date-%zu", i);
        print_desc(name, o);
        xpc_release(o);
    }
}

static void
strings(void)
{
    xpc_object_t o;

    o = xpc_string_create("s");
    print_desc("str", o);
    xpc_release(o);
    o = xpc_string_create("");
    print_desc("str-empty", o);
    xpc_release(o);
    o = xpc_string_create("h\xc3\xa9llo\xe2\x98\x83");
    print_desc("str-utf8", o);
    xpc_release(o);
    o = xpc_string_create("a\"b\\c\nd\te\x01f");
    print_desc("str-raw", o);
    xpc_release(o);
}

static void
datas(void)
{
    unsigned char bytes[20];
    xpc_object_t o;

    o = xpc_data_create("", 0);
    print_desc("data-0", o);
    xpc_release(o);
    o = xpc_data_create("xy", 2);
    print_desc("data-2", o);
    xpc_release(o);
    for (size_t i = 0; i < sizeof(bytes); i++)
        bytes[i] = (unsigned char)i;
    o = xpc_data_create(bytes, sizeof(bytes));
    print_desc("data-20", o);
    xpc_release(o);
}

static void
array_value(void)
{
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t v;

    print_desc("array-empty", a);
    v = xpc_string_create("x");
    xpc_array_append_value(a, v);
    xpc_release(v);
    v = xpc_int64_create(5);
    xpc_array_append_value(a, v);
    xpc_release(v);
    v = xpc_double_create(2.5);
    xpc_array_append_value(a, v);
    xpc_release(v);
    print_desc("array-3", a);
    xpc_release(a);
}

static void
array_capacity(void)
{
    static const size_t counts[] = {0, 1, 8, 9, 16, 17, 33, 100};
    char name[32];

    for (size_t c = 0; c < sizeof(counts) / sizeof(counts[0]); c++) {
        xpc_object_t a = xpc_array_create(NULL, 0);

        for (size_t i = 0; i < counts[c]; i++) {
            xpc_object_t v = xpc_null_create();

            xpc_array_append_value(a, v);
            xpc_release(v);
        }
        snprintf(name, sizeof(name), "capacity-%zu", counts[c]);
        print_first_line(name, a);
        xpc_release(a);
    }
}

static void
dictionary_value(void)
{
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t v;

    print_desc("dict-empty", d);
    v = xpc_int64_create(-3);
    xpc_dictionary_set_value(d, "n", v);
    xpc_release(v);
    print_desc("dict-one", d);
    v = xpc_string_create("v");
    xpc_dictionary_set_value(d, "key", v);
    xpc_release(v);
    v = xpc_bool_create(true);
    xpc_dictionary_set_value(d, "b", v);
    xpc_release(v);
    print_desc_sorted("dict-three", d);
    xpc_release(d);
}

static void
dictionary_keys(void)
{
    static const char *const keys[] = {
        "a\"b", "a\\b", "a\nb", "a\tb", "h\xc3\xa9", "sp ace", "eq=key"
    };
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);

    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
        xpc_object_t v = xpc_null_create();

        xpc_dictionary_set_value(d, keys[k], v);
        xpc_release(v);
    }
    print_desc_sorted("dict-keys", d);
    xpc_release(d);
}

static void
nested(void)
{
    xpc_object_t outer = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t arr = xpc_array_create(NULL, 0);
    xpc_object_t inner = xpc_dictionary_create(NULL, NULL, 0);
    xpc_object_t v;

    v = xpc_int64_create(1);
    xpc_dictionary_set_value(inner, "deep", v);
    xpc_release(v);
    v = xpc_data_create("ab", 2);
    xpc_dictionary_set_value(inner, "bytes", v);
    xpc_release(v);
    xpc_array_append_value(arr, inner);
    xpc_release(inner);
    xpc_dictionary_set_value(outer, "arr", arr);
    xpc_release(arr);
    print_desc("nested", outer);
    xpc_release(outer);
}

static const struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    {"scalars", scalars},
    {"dates", dates},
    {"strings", strings},
    {"data", datas},
    {"array", array_value},
    {"array-capacity", array_capacity},
    {"dictionary", dictionary_value},
    {"dictionary-keys", dictionary_keys},
    {"nested", nested},
};

int
main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setenv("TZ", "UTC0", 1);
    tzset();
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        fflush(stdout);
        pid_t p = fork();

        if (p == 0) {
            printf("C144 %s:\n", checks[i].name);
            checks[i].fn();
            fflush(stdout);
            _exit(0);
        }
        int st = 0;

        waitpid(p, &st, 0);
        if (WIFSIGNALED(st))
            printf("C144 %s: CRASH sig=%d\n", checks[i].name,
                WTERMSIG(st));
    }
    printf("C144-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
