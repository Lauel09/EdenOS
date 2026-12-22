// SPDX-License-Identifier: MPL-2.0
// C150 probe: libxpc object metadata - type names, xpc_strerror, the xpc_copy
// matrix across every public type (plus shmem/pointer), the XPC_ERROR_*
// globals and shared-memory create/map/roundtrip facts. Each check runs in a
// forked child and prints lines with values, formats and boolean facts only
// (no addresses, ports, fds, pids or page sizes). Host golden:
// C150-probe.host.txt.
#include <xpc/xpc.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* SPIs implemented by both Apple libxpc and Eden libxpc. */
extern const char *xpc_strerror(int);
extern size_t xpc_shmem_get_length(xpc_object_t);
extern xpc_object_t xpc_pointer_create(void *, unsigned long);
extern const char *xpc_type_get_name(xpc_type_t);

static void
type_names(void)
{
    xpc_object_t objs[] = {
        xpc_null_create(),
        xpc_bool_create(true),
        xpc_int64_create(1),
        xpc_uint64_create(1),
        xpc_double_create(1.0),
        xpc_date_create(1),
        xpc_data_create("d", 1),
        xpc_string_create("s"),
        xpc_uuid_create((const unsigned char *)"0123456789abcdef"),
        xpc_array_create(NULL, 0),
        xpc_dictionary_create(NULL, NULL, 0),
        XPC_ERROR_CONNECTION_INVALID,
        xpc_fd_create(open("/dev/null", O_RDONLY)),
    };

    printf("C150 type_names:");
    for (size_t i = 0; i < sizeof(objs) / sizeof(objs[0]); i++)
        printf(" %s", xpc_type_get_name(xpc_get_type(objs[i])));
    printf("\n");
    printf("C150 type_name_unknown: [%s]\n",
        xpc_type_get_name((xpc_type_t)(void *)0x1234));
}

static void
strerror_range(void)
{
    for (int i = -1; i <= 8; i++)
        printf("C150 strerror %d: [%s]\n", i, xpc_strerror(i));
    printf("C150 strerror 106: [%s]\n", xpc_strerror(106));
}

static void
print_copy(const char *name, xpc_object_t o)
{
    xpc_object_t c = xpc_copy(o);

    printf("C150 copy %s: null=%d", name, c == NULL);
    if (c != NULL) {
        int eq = xpc_equal(o, c);

        printf(" type=%s equal=%d", xpc_type_get_name(xpc_get_type(c)), eq);
        if (eq)
            printf(" hash_eq=%d", xpc_hash(o) == xpc_hash(c));
    }
    printf("\n");
}

static void
copy_matrix(void)
{
    static char raw[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uuid_t u = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    xpc_object_t a = xpc_array_create(NULL, 0);
    xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);

    xpc_array_append_value(a, xpc_int64_create(1));
    xpc_dictionary_set_string(d, "k", "v");
    print_copy("null", xpc_null_create());
    print_copy("bool", xpc_bool_create(true));
    print_copy("int64", xpc_int64_create(-5));
    print_copy("uint64", xpc_uint64_create(5));
    print_copy("double", xpc_double_create(1.5));
    print_copy("date", xpc_date_create(123456789));
    print_copy("data", xpc_data_create(raw, sizeof(raw)));
    print_copy("string", xpc_string_create("hello"));
    print_copy("uuid", xpc_uuid_create(u));
    print_copy("array", a);
    print_copy("dictionary", d);
    print_copy("error_invalid", XPC_ERROR_CONNECTION_INVALID);
    print_copy("fd", xpc_fd_create(open("/dev/null", O_RDONLY)));
    print_copy("connection", xpc_connection_create(NULL, NULL));
    print_copy("pointer", xpc_pointer_create(raw, 0));
}

static void
error_globals(void)
{
    xpc_object_t errs[] = {
        XPC_ERROR_CONNECTION_INVALID,
        XPC_ERROR_CONNECTION_INTERRUPTED,
        XPC_ERROR_TERMINATION_IMMINENT,
    };
    const char *names[] = {"invalid", "interrupted", "termination"};

    printf("C150 error key: [%s]\n", XPC_ERROR_KEY_DESCRIPTION);
    for (size_t i = 0; i < sizeof(errs) / sizeof(errs[0]); i++) {
        const char *desc = xpc_dictionary_get_string(errs[i],
            XPC_ERROR_KEY_DESCRIPTION);

        printf("C150 error %s: type=%s count=%zu desc=[%s] self=%d other=%d\n",
            names[i], xpc_type_get_name(xpc_get_type(errs[i])),
            xpc_dictionary_get_count(errs[i]), desc ? desc : "(null)",
            xpc_equal(errs[i], errs[i]),
            xpc_equal(errs[i], errs[(i + 1) % 3]));
    }
}

static void
shmem_facts(void)
{
    size_t ps = (size_t)getpagesize();
    char *reg = mmap(NULL, ps, PROT_READ | PROT_WRITE,
        MAP_SHARED | MAP_ANON, -1, 0);
    xpc_object_t sh, sh2, c;
    void *m = NULL, *m2 = NULL, *m3 = NULL;
    size_t len, ml, ml2, ml3;

    if (reg == MAP_FAILED)
        return;
    memset(reg, 'A', ps);
    sh = xpc_shmem_create(reg, 16);
    len = sh ? xpc_shmem_get_length(sh) : 0;
    printf("C150 shmem create: nonnull=%d aligned=%d ge16=%d\n", sh != NULL,
        len % ps == 0, len >= 16);
    ml = xpc_shmem_map(sh, &m);
    printf("C150 shmem map: nonnull=%d len_eq=%d aligned=%d first=%c last=%c\n",
        m != NULL, ml == len, ml % ps == 0,
        m ? ((char *)m)[0] : '?', m ? ((char *)m)[15] : '?');
    if (m != NULL) {
        ((char *)m)[0] = 'B';
        printf("C150 shmem write: through=%d\n", reg[0] == 'B');
    }
    ml2 = xpc_shmem_map(sh, &m2);
    printf("C150 shmem map2: nonnull=%d len_eq=%d distinct=%d through=%d\n",
        m2 != NULL, ml2 == ml, m2 != m, m2 ? ((char *)m2)[0] == 'B' : 0);
    sh2 = xpc_shmem_create(reg, 16);
    printf("C150 shmem equal: self=%d other=%d\n", xpc_equal(sh, sh),
        xpc_equal(sh, sh2));
    c = xpc_copy(sh);
    printf("C150 shmem copy: null=%d type=%s equal_orig=%d len_eq=%d\n",
        c == NULL, c ? xpc_type_get_name(xpc_get_type(c)) : "-",
        xpc_equal(sh, c), c ? xpc_shmem_get_length(c) == len : 0);
    if (c != NULL) {
        ml3 = xpc_shmem_map(c, &m3);
        printf("C150 shmem copy map: nonnull=%d len_eq=%d first=%c\n",
            m3 != NULL, ml3 == ml, m3 ? ((char *)m3)[0] : '?');
        if (m3 != NULL) {
            ((char *)m3)[1] = 'Q';
            printf("C150 shmem copy write: through=%d\n", reg[1] == 'Q');
        }
    }
    void *m4 = (void *)0x1;
    printf("C150 shmem map_non: len=%zu untouched=%d\n",
        xpc_shmem_map(xpc_int64_create(3), &m4), m4 == (void *)0x1);
    printf("C150 shmem invalid: null=%d zero=%d\n",
        xpc_shmem_create(NULL, 16) == NULL, xpc_shmem_create(reg, 0) == NULL);
}

static struct {
    const char *name;
    void (*fn)(void);
} checks[] = {
    {"type_names", type_names},
    {"strerror", strerror_range},
    {"copy_matrix", copy_matrix},
    {"error_globals", error_globals},
    {"shmem", shmem_facts},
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
            printf("C150 %s: CRASH sig=%d\n", checks[i].name,
                WTERMSIG(st));
    }
    printf("C150-END cases=%zu\n", sizeof(checks) / sizeof(checks[0]));
    return 0;
}
