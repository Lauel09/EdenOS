// SPDX-License-Identifier: MPL-2.0
// C167 probe: xpc_copy / xpc_equal / xpc_hash round-trip over the public
// value types and nested containers, plus edge arguments. Each case runs in
// a forked child and prints values only (no addresses), so a crash is one
// CRASH line instead of losing the run. Raw hash values are printed only for
// types whose hash is a pure function of the value bytes; bool/null/fd hash
// constants are host-internal, so those print relations only.
// Host golden: C167-probe.host.txt (two identical host runs).
#include <xpc/xpc.h>
#include <math.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

extern const char *xpc_type_get_name(xpc_type_t);

static uint64_t
h(xpc_object_t o)
{
	return ((uint64_t)xpc_hash(o));
}

static void
rt_common(xpc_object_t o, int raw)
{
	xpc_object_t c = xpc_copy(o);

	printf("otype=%s ctype=%s id=%d eq=%d eqr=%d heq=%d",
	    xpc_type_get_name(xpc_get_type(o)),
	    xpc_type_get_name(xpc_get_type(c)),
	    o == c, xpc_equal(o, c), xpc_equal(c, o),
	    xpc_hash(o) == xpc_hash(c));
	if (raw)
		printf(" h=%016llx hc=%016llx",
		    (unsigned long long)h(o), (unsigned long long)h(c));
	xpc_release(c);
}

static void
rt(xpc_object_t o) { rt_common(o, 0); }

static void
rth(xpc_object_t o) { rt_common(o, 1); }

/* Dictionary with no bool/null/fd members, so its hash is fully pinnable. */
static xpc_object_t
nested_hashable(void)
{
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_array_append_value(a, xpc_string_create("x"));
	xpc_dictionary_set_value(d, "arr", a);
	xpc_dictionary_set_data(d, "data", "a\0b", 3);
	xpc_dictionary_set_string(d, "str", "h\xc3\xa9llo");
	xpc_dictionary_set_double(d, "d", 3.5);
	xpc_dictionary_set_uint64(d, "u", UINT64_MAX);
	xpc_release(a);
	return (d);
}

static void
c_rt_null(void) { rt(xpc_null_create()); }

static void
c_rt_bool_true(void) { rt(xpc_bool_create(true)); }

static void
c_rt_bool_false(void) { rt(xpc_bool_create(false)); }

static void
c_rt_int64_neg(void) { rth(xpc_int64_create(-42)); }

static void
c_rt_int64_zero(void) { rth(xpc_int64_create(0)); }

static void
c_rt_int64_max(void) { rth(xpc_int64_create(INT64_MAX)); }

static void
c_rt_int64_min(void) { rth(xpc_int64_create(INT64_MIN)); }

static void
c_rt_uint64_max(void) { rth(xpc_uint64_create(UINT64_MAX)); }

static void
c_rt_double(void) { rth(xpc_double_create(1.5)); }

static void
c_rt_double_nan(void) { rth(xpc_double_create(NAN)); }

static void
c_rt_double_negzero(void) { rth(xpc_double_create(-0.0)); }

static void
c_rt_double_bits(void)
{
	union { uint64_t u; double d; } v = { 0x1122334455667788ULL };

	rth(xpc_double_create(v.d));
}

static void
c_rt_date(void) { rth(xpc_date_create(1234567890123456789LL)); }

static void
c_rt_date_neg(void) { rth(xpc_date_create(-1)); }

static void
c_rt_string_empty(void) { rth(xpc_string_create("")); }

static void
c_rt_string_utf8(void) { rth(xpc_string_create("h\xc3\xa9llo w\xc3\xb6rld")); }

static void
c_rt_string_long(void)
{
	char buf[1024];

	memset(buf, 'q', sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = 0;
	buf[100] = 0;
	rth(xpc_string_create(buf));
}

static void
c_rt_data_empty(void) { rth(xpc_data_create("", 0)); }

static void
c_rt_data_nul(void) { rth(xpc_data_create("a\0b", 3)); }

static void
c_rt_data_big(void)
{
	unsigned char buf[4096];

	for (size_t i = 0; i < sizeof(buf); i++)
		buf[i] = (unsigned char)(i * 7 + 3);
	rth(xpc_data_create(buf, sizeof(buf)));
}

static void
c_rt_uuid(void)
{
	uuid_t u = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef,
	    0xfe, 0xdc, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10 };

	rth(xpc_uuid_create(u));
}

static void
c_rt_uuid_nul(void)
{
	uuid_t u = { 0x01, 0x02, 0x00, 0x04, 0x05, 0x06, 0x07, 0x08,
	    0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10 };

	rth(xpc_uuid_create(u));
}

static void
c_rt_array_empty(void) { rth(xpc_array_create(NULL, 0)); }

static void
c_rt_array_mixed(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_array_append_value(a, xpc_string_create("two"));
	xpc_array_append_value(a, xpc_double_create(3.5));
	xpc_array_append_value(a, xpc_data_create("d\0d", 3));
	rth(a);
}

static void
c_rt_dict_empty(void) { rth(xpc_dictionary_create(NULL, NULL, 0)); }

static void
c_rt_dict_hashable(void) { rth(nested_hashable()); }

static void
c_rt_dict_nested(void)
{
	xpc_object_t d = nested_hashable();

	xpc_dictionary_set_bool(d, "yes", true);
	xpc_dictionary_set_value(d, "null", xpc_null_create());
	rt(d);
}

static void
c_rt_dict_deep(void)
{
	xpc_object_t outer = xpc_dictionary_create(NULL, NULL, 0);

	for (int i = 0; i < 32; i++) {
		xpc_object_t next = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_value(next, "k", outer);
		xpc_dictionary_set_int64(next, "i", i);
		outer = next;
	}
	rth(outer);
}

static void
c_rt_fd(void)
{
	rt(xpc_fd_create(open("/dev/null", O_RDONLY)));
}

static void
c_eq_int_uint(void)
{
	printf("eq=%d eqr=%d h1=%016llx h2=%016llx",
	    xpc_equal(xpc_int64_create(1), xpc_uint64_create(1)),
	    xpc_equal(xpc_uint64_create(1), xpc_int64_create(1)),
	    (unsigned long long)h(xpc_int64_create(1)),
	    (unsigned long long)h(xpc_uint64_create(1)));
}

static void
c_eq_int_bool(void)
{
	printf("eq=%d", xpc_equal(xpc_int64_create(1), xpc_bool_create(true)));
}

static void
c_eq_double_int(void)
{
	printf("eq=%d", xpc_equal(xpc_double_create(1.0), xpc_int64_create(1)));
}

static void
c_eq_nan_same_obj(void)
{
	xpc_object_t n = xpc_double_create(NAN);

	printf("eq=%d eq_copy=%d", xpc_equal(n, n), xpc_equal(n, xpc_copy(n)));
}

static void
c_eq_nan_two(void)
{
	printf("eq=%d", xpc_equal(xpc_double_create(NAN),
	    xpc_double_create(NAN)));
}

static void
c_eq_negzero(void)
{
	printf("eq=%d eqr=%d h1=%016llx h2=%016llx",
	    xpc_equal(xpc_double_create(0.0), xpc_double_create(-0.0)),
	    xpc_equal(xpc_double_create(-0.0), xpc_double_create(0.0)),
	    (unsigned long long)h(xpc_double_create(0.0)),
	    (unsigned long long)h(xpc_double_create(-0.0)));
}

static void
c_eq_string_data(void)
{
	printf("eq=%d", xpc_equal(xpc_string_create("abc"),
	    xpc_data_create("abc", 3)));
}

static void
c_eq_string_utf8(void)
{
	printf("eq=%d", xpc_equal(xpc_string_create("h\xc3\xa9llo"),
	    xpc_string_create("h\xc3\xa9llo")));
}

static void
c_eq_dict_order(void)
{
	xpc_object_t a = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t b = xpc_dictionary_create(NULL, NULL, 0);

	xpc_dictionary_set_int64(a, "a", 1);
	xpc_dictionary_set_int64(a, "b", 2);
	xpc_dictionary_set_int64(b, "b", 2);
	xpc_dictionary_set_int64(b, "a", 1);
	printf("eq=%d eqr=%d", xpc_equal(a, b), xpc_equal(b, a));
}

static void
c_eq_dict_diffkey(void)
{
	xpc_object_t a = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t b = xpc_dictionary_create(NULL, NULL, 0);

	xpc_dictionary_set_int64(a, "a", 1);
	xpc_dictionary_set_int64(a, "b", 2);
	xpc_dictionary_set_int64(b, "a", 1);
	xpc_dictionary_set_int64(b, "c", 2);
	printf("eq=%d", xpc_equal(a, b));
}

static void
c_eq_dict_missing(void)
{
	xpc_object_t a = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t b = xpc_dictionary_create(NULL, NULL, 0);

	xpc_dictionary_set_int64(a, "a", 1);
	xpc_dictionary_set_int64(a, "b", 2);
	xpc_dictionary_set_int64(b, "a", 1);
	printf("eq=%d", xpc_equal(a, b));
}

static void
c_eq_array_order(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t b = xpc_array_create(NULL, 0);

	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_array_append_value(a, xpc_int64_create(2));
	xpc_array_append_value(b, xpc_int64_create(2));
	xpc_array_append_value(b, xpc_int64_create(1));
	printf("eq=%d", xpc_equal(a, b));
}

static void
c_eq_null_xpcnull(void)
{
	printf("eq=%d eqr=%d", xpc_equal(NULL, xpc_null_create()),
	    xpc_equal(xpc_null_create(), NULL));
}

static void
c_eq_fd_copy(void)
{
	xpc_object_t o = xpc_fd_create(open("/dev/null", O_RDONLY));
	xpc_object_t c = xpc_copy(o);

	printf("eq=%d eqr=%d", xpc_equal(o, c), xpc_equal(c, o));
}

static void
c_eq_self_nan_container(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_append_value(a, xpc_double_create(NAN));
	printf("eq_self=%d eq_copy=%d", xpc_equal(a, a), xpc_equal(a, xpc_copy(a)));
}

static void
c_eq_int_date(void)
{
	printf("eq=%d", xpc_equal(xpc_int64_create(0), xpc_date_create(0)));
}

static void
c_hash_dict_order(void)
{
	xpc_object_t a = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t b = xpc_dictionary_create(NULL, NULL, 0);

	xpc_dictionary_set_int64(a, "a", 1);
	xpc_dictionary_set_int64(a, "b", 2);
	xpc_dictionary_set_int64(b, "b", 2);
	xpc_dictionary_set_int64(b, "a", 1);
	printf("heq=%d h=%016llx h2=%016llx",
	    xpc_hash(a) == xpc_hash(b),
	    (unsigned long long)h(a), (unsigned long long)h(b));
}

static void
c_hash_dict_keys(void)
{
	xpc_object_t a = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t b = xpc_dictionary_create(NULL, NULL, 0);

	xpc_dictionary_set_int64(a, "a", 1);
	xpc_dictionary_set_int64(a, "b", 2);
	xpc_dictionary_set_int64(b, "zzz", 1);
	xpc_dictionary_set_int64(b, "q", 2);
	printf("heq=%d h=%016llx h2=%016llx",
	    xpc_hash(a) == xpc_hash(b),
	    (unsigned long long)h(a), (unsigned long long)h(b));
}

static void
c_hash_array_order(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t b = xpc_array_create(NULL, 0);

	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_array_append_value(a, xpc_int64_create(2));
	xpc_array_append_value(b, xpc_int64_create(2));
	xpc_array_append_value(b, xpc_int64_create(1));
	printf("heq=%d h=%016llx h2=%016llx",
	    xpc_hash(a) == xpc_hash(b),
	    (unsigned long long)h(a), (unsigned long long)h(b));
}

static void
c_hash_array_dict_same(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);

	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_array_append_value(a, xpc_int64_create(2));
	xpc_dictionary_set_int64(d, "x", 1);
	xpc_dictionary_set_int64(d, "y", 2);
	printf("heq=%d harr=%016llx hdict=%016llx",
	    xpc_hash(a) == xpc_hash(d),
	    (unsigned long long)h(a), (unsigned long long)h(d));
}

static void
c_hash_scalars_zero(void)
{
	printf("int=%016llx uint=%016llx dbl=%016llx date=%016llx "
	    "str=%016llx data=%016llx",
	    (unsigned long long)h(xpc_int64_create(0)),
	    (unsigned long long)h(xpc_uint64_create(0)),
	    (unsigned long long)h(xpc_double_create(0.0)),
	    (unsigned long long)h(xpc_date_create(0)),
	    (unsigned long long)h(xpc_string_create("")),
	    (unsigned long long)h(xpc_data_create("", 0)));
}

static void
c_hash_bool_relations(void)
{
	xpc_object_t bt = xpc_bool_create(true);
	xpc_object_t bf = xpc_bool_create(false);
	xpc_object_t at = xpc_array_create(NULL, 0);
	xpc_object_t dt = xpc_dictionary_create(NULL, NULL, 0);

	xpc_array_append_value(at, xpc_bool_create(true));
	xpc_dictionary_set_bool(dt, "k", true);
	printf("t_ne_f=%d t_eq_arr=%d t_eq_dict=%d",
	    xpc_hash(bt) != xpc_hash(bf), xpc_hash(bt) == xpc_hash(at),
	    xpc_hash(bt) == xpc_hash(dt));
}

static void
c_hash_null_relations(void)
{
	xpc_object_t nu = xpc_null_create();
	xpc_object_t an = xpc_array_create(NULL, 0);
	xpc_object_t dn = xpc_dictionary_create(NULL, NULL, 0);

	xpc_array_append_value(an, xpc_null_create());
	xpc_dictionary_set_value(dn, "k", xpc_null_create());
	printf("ne_int=%d n_eq_arr=%d n_eq_dict=%d",
	    xpc_hash(nu) != xpc_hash(xpc_int64_create(0)),
	    xpc_hash(nu) == xpc_hash(an), xpc_hash(nu) == xpc_hash(dn));
}

static void
c_hash_string_data(void)
{
	printf("str=%016llx data=%016llx",
	    (unsigned long long)h(xpc_string_create("abc")),
	    (unsigned long long)h(xpc_data_create("abc", 3)));
}

static void
c_hash_string_data_empty(void)
{
	printf("str=%016llx data=%016llx",
	    (unsigned long long)h(xpc_string_create("")),
	    (unsigned long long)h(xpc_data_create("", 0)));
}

static void
c_hash_data_interior_nul(void)
{
	printf("nul1=%016llx nul2=%016llx full=%016llx",
	    (unsigned long long)h(xpc_data_create("a\0b", 3)),
	    (unsigned long long)h(xpc_data_create("a\0c", 3)),
	    (unsigned long long)h(xpc_data_create("abc", 3)));
}

static void
c_hash_data_big(void)
{
	unsigned char buf[4096], buf2[4096];

	for (size_t i = 0; i < sizeof(buf); i++)
		buf[i] = (unsigned char)(i * 7 + 3);
	memcpy(buf2, buf, sizeof(buf));
	buf2[500] = 0;
	printf("h=%016llx h_nul=%016llx h_last=%016llx",
	    (unsigned long long)h(xpc_data_create(buf, sizeof(buf))),
	    (unsigned long long)h(xpc_data_create(buf2, sizeof(buf2))),
	    (unsigned long long)h(xpc_data_create(buf, 1000)));
}

static void
c_hash_empty(void)
{
	printf("arr=%016llx dict=%016llx",
	    (unsigned long long)h(xpc_array_create(NULL, 0)),
	    (unsigned long long)h(xpc_dictionary_create(NULL, NULL, 0)));
}

static void
c_copy_elem_identity(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t s = xpc_string_create("s");
	xpc_object_t inner = xpc_array_create(NULL, 0);
	xpc_object_t c;

	xpc_array_append_value(inner, xpc_int64_create(1));
	xpc_array_append_value(a, s);
	xpc_array_append_value(a, inner);
	c = xpc_copy(a);
	printf("str_id=%d arr_id=%d eq=%d",
	    xpc_array_get_value(c, 0) == s,
	    xpc_array_get_value(c, 1) == inner,
	    xpc_equal(a, c));
}

static void
c_copy_string_identity(void)
{
	xpc_object_t s = xpc_string_create("s");
	xpc_object_t c = xpc_copy(s);

	printf("id=%d eq=%d", c == s, xpc_equal(s, c));
}

static void
c_copy_data_identity(void)
{
	xpc_object_t d = xpc_data_create("abc", 3);
	xpc_object_t c = xpc_copy(d);

	printf("id=%d eq=%d", c == d, xpc_equal(d, c));
}

struct test_case {
	const char *name;
	void (*fn)(void);
};

static const struct test_case cases[] = {
	{ "rt_null", c_rt_null },
	{ "rt_bool_true", c_rt_bool_true },
	{ "rt_bool_false", c_rt_bool_false },
	{ "rt_int64_neg", c_rt_int64_neg },
	{ "rt_int64_zero", c_rt_int64_zero },
	{ "rt_int64_max", c_rt_int64_max },
	{ "rt_int64_min", c_rt_int64_min },
	{ "rt_uint64_max", c_rt_uint64_max },
	{ "rt_double", c_rt_double },
	{ "rt_double_nan", c_rt_double_nan },
	{ "rt_double_negzero", c_rt_double_negzero },
	{ "rt_double_bits", c_rt_double_bits },
	{ "rt_date", c_rt_date },
	{ "rt_date_neg", c_rt_date_neg },
	{ "rt_string_empty", c_rt_string_empty },
	{ "rt_string_utf8", c_rt_string_utf8 },
	{ "rt_string_long", c_rt_string_long },
	{ "rt_data_empty", c_rt_data_empty },
	{ "rt_data_nul", c_rt_data_nul },
	{ "rt_data_big", c_rt_data_big },
	{ "rt_uuid", c_rt_uuid },
	{ "rt_uuid_nul", c_rt_uuid_nul },
	{ "rt_array_empty", c_rt_array_empty },
	{ "rt_array_mixed", c_rt_array_mixed },
	{ "rt_dict_empty", c_rt_dict_empty },
	{ "rt_dict_hashable", c_rt_dict_hashable },
	{ "rt_dict_nested", c_rt_dict_nested },
	{ "rt_dict_deep", c_rt_dict_deep },
	{ "rt_fd", c_rt_fd },
	{ "eq_int_uint", c_eq_int_uint },
	{ "eq_int_bool", c_eq_int_bool },
	{ "eq_double_int", c_eq_double_int },
	{ "eq_nan_same_obj", c_eq_nan_same_obj },
	{ "eq_nan_two", c_eq_nan_two },
	{ "eq_negzero", c_eq_negzero },
	{ "eq_string_data", c_eq_string_data },
	{ "eq_string_utf8", c_eq_string_utf8 },
	{ "eq_dict_order", c_eq_dict_order },
	{ "eq_dict_diffkey", c_eq_dict_diffkey },
	{ "eq_dict_missing", c_eq_dict_missing },
	{ "eq_array_order", c_eq_array_order },
	{ "eq_null_xpcnull", c_eq_null_xpcnull },
	{ "eq_fd_copy", c_eq_fd_copy },
	{ "eq_self_nan_container", c_eq_self_nan_container },
	{ "eq_int_date", c_eq_int_date },
	{ "hash_dict_order", c_hash_dict_order },
	{ "hash_dict_keys", c_hash_dict_keys },
	{ "hash_array_order", c_hash_array_order },
	{ "hash_array_dict_same", c_hash_array_dict_same },
	{ "hash_scalars_zero", c_hash_scalars_zero },
	{ "hash_bool_relations", c_hash_bool_relations },
	{ "hash_null_relations", c_hash_null_relations },
	{ "hash_string_data", c_hash_string_data },
	{ "hash_string_data_empty", c_hash_string_data_empty },
	{ "hash_data_interior_nul", c_hash_data_interior_nul },
	{ "hash_data_big", c_hash_data_big },
	{ "hash_empty", c_hash_empty },
	{ "copy_elem_identity", c_copy_elem_identity },
	{ "copy_string_identity", c_copy_string_identity },
	{ "copy_data_identity", c_copy_data_identity },
};

static void
run_one(const struct test_case *tc)
{
	int st;
	pid_t p;

	fflush(stdout);
	p = fork();
	if (p == 0) {
		setbuf(stdout, NULL);
		alarm(10);
		printf("C167 %s: ", tc->name);
		tc->fn();
		printf("\n");
		_exit(0);
	}
	waitpid(p, &st, 0);
	if (WIFSIGNALED(st))
		printf("C167 %s: CRASH sig=%d\n", tc->name, WTERMSIG(st));
}

int
main(void)
{
	setbuf(stdout, NULL);
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
		run_one(&cases[i]);
	printf("C167-END cases=%d\n", (int)(sizeof(cases) / sizeof(cases[0])));
	return (0);
}
