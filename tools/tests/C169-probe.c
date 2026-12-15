// SPDX-License-Identifier: MPL-2.0
// C169 probe: libxpc breadth 14 survey - get/apply edges, data/string
// subranges, scalar get/copy/equal, xpc_get_type(NULL), error objects,
// retain under copies. Each case runs in a forked child and prints values
// only (no addresses), so one crash is one CRASH line.
// Host golden: C169-probe.host.txt (two identical host runs).
#include <xpc/xpc.h>
#include <math.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

extern const char *xpc_type_get_name(xpc_type_t);
extern xpc_object_t xpc_pointer_create(void *value, unsigned long flags);

static char order[512];

static void
ord_reset(void)
{
	order[0] = 0;
}

static void
ord_add(const char *s)
{
	strlcat(order, s, sizeof(order));
}

static void
ord_addi(int i)
{
	char b[16];

	snprintf(b, sizeof(b), "%d", i);
	ord_add(b);
}

static const char *
tn(xpc_object_t o)
{
	return xpc_type_get_name(xpc_get_type(o));
}

static void
pstr(const char *s)
{
	if (s == NULL)
		printf(" str=NULL");
	else
		printf(" str=\"%s\"", s);
}

static void
phex(const char *tag, const void *p, size_t n)
{
	const unsigned char *b = p;

	printf(" %s=", tag);
	if (p == NULL) {
		printf("NULL");
		return;
	}
	printf("[");
	for (size_t i = 0; i < n && i < 12; i++)
		printf("%02x", b[i]);
	printf("]");
}

static xpc_object_t
mkdict(void)
{
	return xpc_dictionary_create(NULL, NULL, 0);
}

/* ---- dictionary getters: missing key / wrong type ---- */

static void g_str_missing(void) { xpc_object_t d = mkdict(); pstr(xpc_dictionary_get_string(d, "k")); }
static void g_str_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", 7); pstr(xpc_dictionary_get_string(d, "k")); }
static void g_str_bool(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_bool(d, "k", true); pstr(xpc_dictionary_get_string(d, "k")); }
static void g_str_data(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_data(d, "k", "ab", 2); pstr(xpc_dictionary_get_string(d, "k")); }
static void g_str_null(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_value(d, "k", xpc_null_create()); pstr(xpc_dictionary_get_string(d, "k")); }

static void g_int_missing(void) { xpc_object_t d = mkdict(); printf(" v=%lld", (long long)xpc_dictionary_get_int64(d, "k")); }
static void g_int_str(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_string(d, "k", "hi"); printf(" v=%lld", (long long)xpc_dictionary_get_int64(d, "k")); }
static void g_int_bool(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_bool(d, "k", true); printf(" v=%lld", (long long)xpc_dictionary_get_int64(d, "k")); }
static void g_int_uint(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_uint64(d, "k", 9); printf(" v=%lld", (long long)xpc_dictionary_get_int64(d, "k")); }

static void g_bool_missing(void) { xpc_object_t d = mkdict(); printf(" v=%d", xpc_dictionary_get_bool(d, "k")); }
static void g_bool_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", 1); printf(" v=%d", xpc_dictionary_get_bool(d, "k")); }
static void g_bool_str(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_string(d, "k", "x"); printf(" v=%d", xpc_dictionary_get_bool(d, "k")); }
static void g_bool_true(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_bool(d, "k", true); printf(" v=%d", xpc_dictionary_get_bool(d, "k")); }

static void g_uint_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", -1); printf(" v=%llu", (unsigned long long)xpc_dictionary_get_uint64(d, "k")); }
static void g_uint_str(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_string(d, "k", "5"); printf(" v=%llu", (unsigned long long)xpc_dictionary_get_uint64(d, "k")); }
static void g_uint_missing(void) { xpc_object_t d = mkdict(); printf(" v=%llu", (unsigned long long)xpc_dictionary_get_uint64(d, "k")); }

static void g_double_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", 1); printf(" nan=%d v=%g", isnan(xpc_dictionary_get_double(d, "k")), xpc_dictionary_get_double(d, "k")); }
static void g_double_missing(void) { xpc_object_t d = mkdict(); printf(" nan=%d", isnan(xpc_dictionary_get_double(d, "k"))); }

static void g_date_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", 5); printf(" v=%lld", (long long)xpc_dictionary_get_date(d, "k")); }
static void g_date_missing(void) { xpc_object_t d = mkdict(); printf(" v=%lld", (long long)xpc_dictionary_get_date(d, "k")); }

static void g_uuid_missing(void) { xpc_object_t d = mkdict(); printf(" null=%d", xpc_dictionary_get_uuid(d, "k") == NULL); }
static void g_uuid_data(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_data(d, "k", "0123456789abcdef", 16); printf(" null=%d", xpc_dictionary_get_uuid(d, "k") == NULL); }
static void g_uuid_ok(void)
{
	xpc_object_t d = mkdict();
	uuid_t u = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	const uint8_t *p;

	xpc_dictionary_set_uuid(d, "k", u);
	p = xpc_dictionary_get_uuid(d, "k");
	phex("u", p, 16);
}

static void g_data_missing(void) { xpc_object_t d = mkdict(); size_t n = 99; const void *p = xpc_dictionary_get_data(d, "k", &n); printf(" len=%zu ptrnull=%d", n, p == NULL); }
static void g_data_str(void) { xpc_object_t d = mkdict(); size_t n = 99; const void *p = xpc_dictionary_get_data(d, "k", &n); printf(" len=%zu ptrnull=%d", n, p == NULL); }
static void g_data_int(void) { xpc_object_t d = mkdict(); size_t n = 99; const void *p; xpc_dictionary_set_int64(d, "k", 3); p = xpc_dictionary_get_data(d, "k", &n); printf(" len=%zu ptrnull=%d", n, p == NULL); }
static void g_data_nolen(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_data(d, "k", "abcd", 4); printf(" ptrnull=%d", xpc_dictionary_get_data(d, "k", NULL) == NULL); }

static void g_fd_missing(void) { xpc_object_t d = mkdict(); printf(" fd=%d", xpc_dictionary_dup_fd(d, "k")); }
static void g_fd_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", 3); printf(" fd=%d", xpc_dictionary_dup_fd(d, "k")); }
static void g_fd_ok(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_fd(d, "k", open("/dev/null", O_RDONLY)); printf(" fd>=0=%d", xpc_dictionary_dup_fd(d, "k") >= 0); }

static void g_array_missing(void) { xpc_object_t d = mkdict(); printf(" null=%d", xpc_dictionary_get_array(d, "k") == NULL); }
static void g_array_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", 1); printf(" null=%d", xpc_dictionary_get_array(d, "k") == NULL); }
static void g_dict_int(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_int64(d, "k", 1); printf(" null=%d", xpc_dictionary_get_dictionary(d, "k") == NULL); }

static void g_value_int(void) { xpc_object_t o = xpc_int64_create(4); printf(" same=%d null=%d", xpc_dictionary_get_value(o, "k") == o, xpc_dictionary_get_value(o, "k") == NULL); }
static void g_value_nullval(void) { xpc_object_t d = mkdict(); xpc_dictionary_set_value(d, "k", xpc_null_create()); printf(" null=%d type=%s", xpc_dictionary_get_value(d, "k") == NULL, tn(xpc_dictionary_get_value(d, "k"))); }
static void g_count_int(void) { printf(" v=%zu", xpc_dictionary_get_count(xpc_int64_create(1))); }

/* ---- array getters ---- */

static void ag_int_oob(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_array_append_value(a, xpc_int64_create(7)); printf(" v=%lld", (long long)xpc_array_get_int64(a, 5)); }
static void ag_str_oob(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_array_append_value(a, xpc_int64_create(7)); pstr(xpc_array_get_string(a, 5)); }
static void ag_str_int(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_array_append_value(a, xpc_int64_create(7)); pstr(xpc_array_get_string(a, 0)); }
static void ag_int_str(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_array_append_value(a, xpc_string_create("x")); printf(" v=%lld", (long long)xpc_array_get_int64(a, 0)); }
static void ag_bool_int(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_array_append_value(a, xpc_int64_create(1)); printf(" v=%d", xpc_array_get_bool(a, 0)); }
static void ag_data_str(void) { xpc_object_t a = xpc_array_create(NULL, 0); size_t n = 99; const void *p; xpc_array_append_value(a, xpc_string_create("ab")); p = xpc_array_get_data(a, 0, &n); printf(" len=%zu ptrnull=%d", n, p == NULL); }
static void ag_uuid_oob(void) { xpc_object_t a = xpc_array_create(NULL, 0); printf(" null=%d", xpc_array_get_uuid(a, 3) == NULL); }
static void ag_value_oob(void) { xpc_object_t a = xpc_array_create(NULL, 0); printf(" null=%d", xpc_array_get_value(a, 0) == NULL); }
static void ag_value_elem(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_object_t v = xpc_int64_create(3); xpc_array_append_value(a, v); printf(" same=%d", xpc_array_get_value(a, 0) == v); }
static void ag_get_array_wrong(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_array_append_value(a, xpc_int64_create(3)); printf(" null=%d", xpc_array_get_array(a, 0) == NULL); }
static void ag_get_dict_wrong(void) { xpc_object_t a = xpc_array_create(NULL, 0); xpc_array_append_value(a, xpc_int64_create(3)); printf(" null=%d", xpc_array_get_dictionary(a, 0) == NULL); }
static void ag_count_int(void) { printf(" v=%zu", xpc_array_get_count(xpc_int64_create(1))); }

/* ---- null / wrong object getters ---- */

static void n_str(void) { pstr(xpc_string_get_string_ptr(xpc_null_create())); }
static void n_int(void) { printf(" v=%lld", (long long)xpc_int64_get_value(xpc_null_create())); }
static void n_bool(void) { printf(" v=%d", xpc_bool_get_value(xpc_null_create())); }
static void n_uint(void) { printf(" v=%llu", (unsigned long long)xpc_uint64_get_value(xpc_null_create())); }
static void n_double(void) { printf(" v=%g", xpc_double_get_value(xpc_null_create())); }
static void n_date(void) { printf(" v=%lld", (long long)xpc_date_get_value(xpc_null_create())); }
static void n_uuid(void) { printf(" null=%d", xpc_uuid_get_bytes(xpc_null_create()) == NULL); }
static void n_data_len(void) { printf(" v=%zu", xpc_data_get_length(xpc_null_create())); }
static void n_data_ptr(void) { printf(" null=%d", xpc_data_get_bytes_ptr(xpc_null_create()) == NULL); }
static void n_data_bytes(void) { char b[8] = {}; printf(" v=%zu", xpc_data_get_bytes(xpc_null_create(), b, 0, 4)); }
static void n_get_type(void) { printf(" name=%s", tn(xpc_null_create())); }

static void n_str_argnull(void) { pstr(xpc_string_get_string_ptr(NULL)); }
static void n_int_argnull(void) { printf(" v=%lld", (long long)xpc_int64_get_value(NULL)); }
static void n_bool_argnull(void) { printf(" v=%d", xpc_bool_get_value(NULL)); }
static void n_data_len_argnull(void) { printf(" v=%zu", xpc_data_get_length(NULL)); }
static void n_type_argnull(void) { printf(" null=%d name=%s", xpc_get_type(NULL) == NULL, xpc_type_get_name(xpc_get_type(NULL))); }
static void n_type_argint(void) { printf(" name=%s", tn(xpc_int64_create(1))); }
static void n_type_names(void)
{
	printf(" null=%s bool=%s int=%s uint=%s dbl=%s date=%s str=%s data=%s uuid=%s arr=%s dict=%s err=%s fd=%s",
	    tn(xpc_null_create()), tn(xpc_bool_create(1)), tn(xpc_int64_create(1)),
	    tn(xpc_uint64_create(1)), tn(xpc_double_create(1)), tn(xpc_date_create(1)),
	    tn(xpc_string_create("s")), tn(xpc_data_create("d", 1)),
	    tn(xpc_uuid_create((uuid_t){1})), tn(xpc_array_create(NULL, 0)),
	    tn(mkdict()), tn(XPC_ERROR_CONNECTION_INTERRUPTED),
	    tn(xpc_fd_create(open("/dev/null", O_RDONLY))));
}

/* ---- data / string subranges ---- */

static void d_subrange(size_t off, size_t len)
{
	xpc_object_t o = xpc_data_create("abcdef", 6);
	unsigned char b[16];
	size_t n;

	memset(b, 0xee, sizeof(b));
	n = xpc_data_get_bytes(o, b, off, len);
	printf(" off=%zu len=%zu n=%zu", off, len, n);
	phex("b", b, n);
}

static void d_sub_0_0(void) { d_subrange(0, 0); }
static void d_sub_0_100(void) { d_subrange(0, 100); }
static void d_sub_2_100(void) { d_subrange(2, 100); }
static void d_sub_6_0(void) { d_subrange(6, 0); }
static void d_sub_6_3(void) { d_subrange(6, 3); }
static void d_sub_7_3(void) { d_subrange(7, 3); }
static void d_sub_5_max(void) { d_subrange(5, SIZE_MAX); }
static void d_sub_max_3(void) { d_subrange(SIZE_MAX, 3); }
static void d_bytes_on_string(void) { char b[8]; printf(" v=%zu", xpc_data_get_bytes(xpc_string_create("xy"), b, 0, 4)); }
static void d_bytes_empty(void) { char b[8]; printf(" v=%zu", xpc_data_get_bytes(xpc_data_create("", 0), b, 0, 4)); }
static void d_ptr_empty(void) { printf(" null=%d", xpc_data_get_bytes_ptr(xpc_data_create("", 0)) == NULL); }
static void d_ptr_null_zero(void) { xpc_object_t o = xpc_data_create(NULL, 0); printf(" len=%zu null=%d", xpc_data_get_length(o), xpc_data_get_bytes_ptr(o) == NULL); }
static void d_len_string(void) { printf(" v=%zu", xpc_data_get_length(xpc_string_create("abc"))); }
static void s_len_utf8(void) { printf(" v=%zu", xpc_string_get_length(xpc_string_create("h\xc3\xa9llo"))); }
static void s_len_data(void) { printf(" v=%zu", xpc_string_get_length(xpc_data_create("abc", 3))); }
static void s_ptr_data(void) { pstr(xpc_string_get_string_ptr(xpc_data_create("abc", 3))); }
static void s_ptr_empty(void) { const char *p = xpc_string_get_string_ptr(xpc_string_create("")); printf(" null=%d len=%zu", p == NULL, p ? strlen(p) : 0); }

/* ---- scalar value getters on wrong type ---- */

static void v_bool_int(void) { printf(" v=%d", xpc_bool_get_value(xpc_int64_create(1))); }
static void v_bool_false_int0(void) { printf(" v=%d", xpc_bool_get_value(xpc_int64_create(0))); }
static void v_int_bool(void) { printf(" v=%lld", (long long)xpc_int64_get_value(xpc_bool_create(true))); }
static void v_int_uint(void) { printf(" v=%lld", (long long)xpc_int64_get_value(xpc_uint64_create(UINT64_MAX))); }
static void v_uint_int(void) { printf(" v=%llu", (unsigned long long)xpc_uint64_get_value(xpc_int64_create(-1))); }
static void v_uint_date(void) { printf(" v=%llu", (unsigned long long)xpc_uint64_get_value(xpc_date_create(5))); }
static void v_double_int(void) { printf(" v=%g", xpc_double_get_value(xpc_int64_create(3))); }
static void v_double_uint(void) { printf(" v=%g", xpc_double_get_value(xpc_uint64_create(3))); }
static void v_date_int(void) { printf(" v=%lld", (long long)xpc_date_get_value(xpc_int64_create(5))); }
static void v_uuid_data(void) { const uint8_t *p = xpc_uuid_get_bytes(xpc_data_create("0123456789abcdef", 16)); printf(" null=%d", p == NULL); }
static void v_int_date(void) { printf(" v=%lld", (long long)xpc_int64_get_value(xpc_date_create(5))); }

/* ---- copy identity and equality ---- */

#define COPY_ID(name, make) \
	static void name(void) { \
		xpc_object_t o = (make); \
		xpc_object_t c = xpc_copy(o); \
		printf(" id=%d eq=%d", c == o, xpc_equal(o, c)); \
	}

COPY_ID(ci_null, xpc_null_create())
COPY_ID(ci_bool, xpc_bool_create(true))
COPY_ID(ci_int, xpc_int64_create(3))
COPY_ID(ci_uint, xpc_uint64_create(3))
COPY_ID(ci_double, xpc_double_create(1.5))
COPY_ID(ci_date, xpc_date_create(5))
COPY_ID(ci_string, xpc_string_create("abc"))
COPY_ID(ci_data, xpc_data_create("abc", 3))
COPY_ID(ci_uuid, xpc_uuid_create((uuid_t){1, 2, 3}))
COPY_ID(ci_fd, xpc_fd_create(open("/dev/null", O_RDONLY)))
COPY_ID(ci_array, xpc_array_create(NULL, 0))
COPY_ID(ci_dict, mkdict())
COPY_ID(ci_error, XPC_ERROR_CONNECTION_INTERRUPTED)

static void ci_pointer(void)
{
	int v = 5;
	xpc_object_t o = xpc_pointer_create(&v, 0);
	xpc_object_t c = xpc_copy(o);
	printf(" id=%d eq=%d", c == o, xpc_equal(o, c));
}

static void eq_date(void) { printf(" same=%d diff=%d", xpc_equal(xpc_date_create(5), xpc_date_create(5)), xpc_equal(xpc_date_create(5), xpc_date_create(6))); }
static void eq_uuid(void)
{
	uuid_t a = { 1 }, b = { 1 }, c = { 2 };

	printf(" same=%d diff=%d", xpc_equal(xpc_uuid_create(a), xpc_uuid_create(b)),
	    xpc_equal(xpc_uuid_create(a), xpc_uuid_create(c)));
}
static void eq_fd_self(void) { xpc_object_t o = xpc_fd_create(open("/dev/null", O_RDONLY)); printf(" eq=%d", xpc_equal(o, o)); }
static void eq_str_same(void) { printf(" eq=%d", xpc_equal(xpc_string_create("a"), xpc_string_create("a"))); }

/* ---- apply ---- */

static void a_apply_order(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	ord_reset();
	for (int i = 0; i < 3; i++)
		xpc_array_append_value(a, xpc_int64_create(i));
	bool r = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) {
		ord_addi((int)i);
		ord_add(":");
		ord_addi((int)xpc_int64_get_value(v));
		ord_add(",");
		return true;
	});
	printf(" ret=%d order=%s", r, order);
}

static void a_apply_stop(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	ord_reset();
	for (int i = 0; i < 3; i++)
		xpc_array_append_value(a, xpc_int64_create(i));
	bool r = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) {
		(void)v;
		ord_addi((int)i);
		return i < 1;
	});
	printf(" ret=%d order=%s", r, order);
}

static void a_apply_empty(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	bool r = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) { (void)i; (void)v; return true; });
	printf(" ret=%d", r);
}

static void a_apply_nonarray(void)
{
	xpc_object_t o = xpc_int64_create(1);
	bool r = xpc_array_apply(o, ^bool(size_t i, xpc_object_t v) { (void)i; (void)v; return true; });
	printf(" ret=%d", r);
}

static void a_apply_null(void)
{
	bool r = xpc_array_apply(NULL, ^bool(size_t i, xpc_object_t v) { (void)i; (void)v; return true; });
	printf(" ret=%d", r);
}

static void a_apply_mutate(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	__block int visits = 0;

	xpc_array_append_value(a, xpc_int64_create(0));
	bool r = xpc_array_apply(a, ^bool(size_t i, xpc_object_t v) {
		(void)i; (void)v;
		visits++;
		if (visits == 1)
			xpc_array_append_value(a, xpc_int64_create(99));
		return visits < 8;
	});
	printf(" ret=%d visits=%d count=%zu", r, visits, xpc_array_get_count(a));
}

static void d_apply_order(void)
{
	xpc_object_t d = mkdict();

	ord_reset();
	xpc_dictionary_set_int64(d, "a", 1);
	xpc_dictionary_set_int64(d, "b", 2);
	xpc_dictionary_set_int64(d, "c", 3);
	bool r = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
		ord_add(k);
		ord_addi((int)xpc_int64_get_value(v));
		ord_add(",");
		return true;
	});
	printf(" ret=%d order=%s", r, order);
}

static void d_apply_stop(void)
{
	xpc_object_t d = mkdict();

	ord_reset();
	xpc_dictionary_set_int64(d, "a", 1);
	xpc_dictionary_set_int64(d, "b", 2);
	xpc_dictionary_set_int64(d, "c", 3);
	bool r = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
		(void)v;
		ord_add(k);
		return k[0] != 'b';
	});
	printf(" ret=%d order=%s", r, order);
}

static void d_apply_empty(void)
{
	xpc_object_t d = mkdict();
	bool r = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) { (void)k; (void)v; return true; });
	printf(" ret=%d", r);
}

static void d_apply_nondict(void)
{
	xpc_object_t o = xpc_int64_create(1);
	bool r = xpc_dictionary_apply(o, ^bool(const char *k, xpc_object_t v) { (void)k; (void)v; return true; });
	printf(" ret=%d", r);
}

static void d_apply_set(void)
{
	xpc_object_t d = mkdict();
	__block int visits = 0;

	xpc_dictionary_set_int64(d, "a", 1);
	xpc_dictionary_set_int64(d, "b", 2);
	bool r = xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
		(void)v;
		visits++;
		if (k[0] == 'a')
			xpc_dictionary_set_int64(d, "a", 10);
		return true;
	});
	printf(" ret=%d visits=%d a=%lld", r, visits, (long long)xpc_dictionary_get_int64(d, "a"));
}

/* ---- retain / release under copies ---- */

static void r_copy_string(void)
{
	xpc_object_t s = xpc_string_create("keep");
	xpc_object_t c = xpc_copy(s);

	xpc_release(s);
	pstr(xpc_string_get_string_ptr(c));
	printf(" hash_eq=%d", xpc_hash(c) == xpc_hash(xpc_string_create("keep")));
	xpc_release(c);
}

static void r_array_twice(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t v = xpc_string_create("v");

	xpc_array_append_value(a, v);
	xpc_array_append_value(a, v);
	xpc_release(v);
	printf(" count=%zu same=%d", xpc_array_get_count(a), xpc_array_get_value(a, 0) == xpc_array_get_value(a, 1));
	pstr(xpc_array_get_string(a, 1));
	xpc_release(a);
}

static void r_dict_twice(void)
{
	xpc_object_t d = mkdict();
	xpc_object_t v = xpc_string_create("v");

	xpc_dictionary_set_value(d, "k", v);
	xpc_dictionary_set_value(d, "k", v);
	xpc_release(v);
	printf(" count=%zu", xpc_dictionary_get_count(d));
	pstr(xpc_dictionary_get_string(d, "k"));
	xpc_release(d);
}

static void r_copy_child(void)
{
	xpc_object_t s = xpc_string_create("kid");
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t c;

	xpc_array_append_value(a, s);
	c = xpc_copy(a);
	xpc_release(a);
	xpc_release(s);
	printf(" same=%d", xpc_array_get_value(c, 0) == s);
	pstr(xpc_array_get_string(c, 0));
	xpc_release(c);
}

static void r_set_replace(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t s2 = xpc_string_create("two");

	xpc_array_append_value(a, xpc_string_create("one"));
	xpc_array_set_value(a, 0, s2);
	xpc_release(s2);
	pstr(xpc_array_get_string(a, 0));
	xpc_release(a);
}

static void r_fd_copy(void)
{
	xpc_object_t o = xpc_fd_create(open("/dev/null", O_RDONLY));
	xpc_object_t c = xpc_copy(o);

	xpc_release(o);
	printf(" dup>=0=%d", xpc_fd_dup(c) >= 0);
	xpc_release(c);
}

static void r_dict_set_remove(void)
{
	xpc_object_t d = mkdict();
	xpc_object_t v = xpc_string_create("v");

	xpc_dictionary_set_value(d, "k", v);
	xpc_dictionary_set_value(d, "k", NULL);
	xpc_release(v);
	printf(" count=%zu null=%d", xpc_dictionary_get_count(d), xpc_dictionary_get_value(d, "k") == NULL);
	xpc_release(d);
}

/* ---- error objects ---- */

static void e_type(void)
{
	xpc_object_t e = XPC_ERROR_CONNECTION_INTERRUPTED;

	printf(" name=%s typeerr=%d count=%zu", tn(e), xpc_get_type(e) == XPC_TYPE_ERROR, xpc_dictionary_get_count(e));
}

static void e_desc(void)
{
	printf(" int=\"%s\" inv=\"%s\" term=\"%s\"",
	    xpc_dictionary_get_string(XPC_ERROR_CONNECTION_INTERRUPTED, XPC_ERROR_KEY_DESCRIPTION),
	    xpc_dictionary_get_string(XPC_ERROR_CONNECTION_INVALID, XPC_ERROR_KEY_DESCRIPTION),
	    xpc_dictionary_get_string(XPC_ERROR_TERMINATION_IMMINENT, XPC_ERROR_KEY_DESCRIPTION));
}

static void e_copy(void)
{
	xpc_object_t e = XPC_ERROR_CONNECTION_INTERRUPTED;
	xpc_object_t c = xpc_copy(e);

	printf(" id=%d eq=%d desc=\"%s\"", c == e, xpc_equal(e, c),
	    xpc_dictionary_get_string(c, XPC_ERROR_KEY_DESCRIPTION));
}

static void e_equal(void)
{
	printf(" same=%d diff=%d", xpc_equal(XPC_ERROR_CONNECTION_INTERRUPTED, XPC_ERROR_CONNECTION_INTERRUPTED),
	    xpc_equal(XPC_ERROR_CONNECTION_INTERRUPTED, XPC_ERROR_CONNECTION_INVALID));
}

static void e_apply(void)
{
	ord_reset();
	bool r = xpc_dictionary_apply(XPC_ERROR_CONNECTION_INTERRUPTED, ^bool(const char *k, xpc_object_t v) {
		ord_add(k);
		ord_add("=");
		ord_add(xpc_string_get_string_ptr(v));
		return true;
	});
	printf(" ret=%d order=%s", r, order);
}

static void e_get_int(void)
{
	printf(" v=%lld", (long long)xpc_dictionary_get_int64(XPC_ERROR_CONNECTION_INTERRUPTED, "XPCErrorCode"));
}

static void e_array_count(void)
{
	printf(" v=%zu", xpc_array_get_count(XPC_ERROR_CONNECTION_INTERRUPTED));
}

static void e_get_value_type(void)
{
	xpc_object_t v = xpc_dictionary_get_value(XPC_ERROR_CONNECTION_INTERRUPTED, XPC_ERROR_KEY_DESCRIPTION);

	printf(" name=%s", tn(v));
}

static void e_hash_self(void)
{
	xpc_object_t e = XPC_ERROR_CONNECTION_INTERRUPTED;

	printf(" heq=%d", xpc_hash(e) == xpc_hash(e));
}

/* ---- batch 2: identity, copy sharing, order at scale, data edges ---- */

static void id_bool(void)
{
	printf(" t_global=%d f_global=%d t_t=%d f_f=%d t_f=%d gv=%d",
	    xpc_bool_create(true) == XPC_BOOL_TRUE,
	    xpc_bool_create(false) == XPC_BOOL_FALSE,
	    xpc_bool_create(true) == xpc_bool_create(true),
	    xpc_bool_create(false) == xpc_bool_create(false),
	    xpc_bool_create(true) == xpc_bool_create(false),
	    xpc_bool_get_value(XPC_BOOL_TRUE));
}

static void id_null(void)
{
	printf(" nn=%d ncopy=%d", xpc_null_create() == xpc_null_create(),
	    xpc_copy(xpc_null_create()) == xpc_null_create());
}

static void copy_share_dict(void)
{
	xpc_object_t d = mkdict();
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t c;

	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_dictionary_set_value(d, "a", a);
	xpc_dictionary_set_value(d, "b", a);
	c = xpc_copy(d);
	printf(" orig_same=%d copy_same=%d copy_eq_orig=%d",
	    xpc_dictionary_get_value(d, "a") == xpc_dictionary_get_value(d, "b"),
	    xpc_dictionary_get_value(c, "a") == xpc_dictionary_get_value(c, "b"),
	    xpc_dictionary_get_value(c, "a") == xpc_dictionary_get_value(d, "a"));
}

static void copy_share_array(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t inner = xpc_array_create(NULL, 0);
	xpc_object_t c;

	xpc_array_append_value(inner, xpc_int64_create(1));
	xpc_array_append_value(a, inner);
	xpc_array_append_value(a, inner);
	c = xpc_copy(a);
	printf(" orig_same=%d copy_same=%d copy_eq_orig=%d",
	    xpc_array_get_value(a, 0) == xpc_array_get_value(a, 1),
	    xpc_array_get_value(c, 0) == xpc_array_get_value(c, 1),
	    xpc_array_get_value(c, 0) == xpc_array_get_value(a, 0));
}

static void
order_of(xpc_object_t d, char *buf, size_t cap)
{
	buf[0] = 0;
	ord_reset();
	xpc_dictionary_apply(d, ^bool(const char *k, xpc_object_t v) {
		(void)v;
		ord_add(k);
		ord_add(",");
		return true;
	});
	strlcpy(buf, order, cap);
}

static void apply_order10(void)
{
	xpc_object_t d = mkdict();
	char o[256];

	for (int i = 0; i < 10; i++)
		xpc_dictionary_set_int64(d, (char[8]){ 'k', (char)('0' + i), 0 }, i);
	order_of(d, o, sizeof(o));
	printf(" order=%s", o);
}

static void apply_order10_rev(void)
{
	xpc_object_t d = mkdict();
	char o[256];

	for (int i = 9; i >= 0; i--)
		xpc_dictionary_set_int64(d, (char[8]){ 'k', (char)('0' + i), 0 }, i);
	order_of(d, o, sizeof(o));
	printf(" order=%s", o);
}

static void apply_order_insert_delete(void)
{
	xpc_object_t d = mkdict();
	char o[256];

	xpc_dictionary_set_int64(d, "a", 1);
	xpc_dictionary_set_int64(d, "b", 2);
	xpc_dictionary_set_int64(d, "c", 3);
	xpc_dictionary_set_value(d, "b", NULL);
	xpc_dictionary_set_int64(d, "d", 4);
	order_of(d, o, sizeof(o));
	printf(" order=%s count=%zu", o, xpc_dictionary_get_count(d));
}

static void copy_order10(void)
{
	xpc_object_t d = mkdict();
	xpc_object_t c;
	char o1[256], o2[256];

	for (int i = 0; i < 6; i++)
		xpc_dictionary_set_int64(d, (char[8]){ 'k', (char)('0' + i), 0 }, i);
	c = xpc_copy(d);
	order_of(d, o1, sizeof(o1));
	order_of(c, o2, sizeof(o2));
	printf(" before=%s after=%s", o1, o2);
}

static void dict_duplicate_keys(void)
{
	const char *keys[2] = { "a", "a" };
	xpc_object_t vals[2] = { xpc_int64_create(1), xpc_int64_create(2) };
	xpc_object_t d = xpc_dictionary_create(keys, vals, 2);

	printf(" count=%zu v=%lld", xpc_dictionary_get_count(d),
	    (long long)xpc_dictionary_get_int64(d, "a"));
}

static void dict_create_kv(void)
{
	const char *keys[2] = { "a", "b" };
	xpc_object_t vals[2] = { xpc_int64_create(1), xpc_string_create("two") };
	xpc_object_t d = xpc_dictionary_create(keys, vals, 2);

	printf(" count=%zu a=%lld b=", xpc_dictionary_get_count(d),
	    (long long)xpc_dictionary_get_int64(d, "a"));
	pstr(xpc_dictionary_get_string(d, "b"));
}

static void array_create_from_objs(void)
{
	xpc_object_t s = xpc_string_create("s");
	xpc_object_t objs[2];
	xpc_object_t a;

	objs[0] = s;
	objs[1] = xpc_int64_create(3);
	a = xpc_array_create(objs, 2);
	xpc_release(s);
	printf(" count=%zu ", xpc_array_get_count(a));
	pstr(xpc_array_get_string(a, 0));
}

static void array_append_null(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_append_value(a, NULL);
	printf(" count=%zu null=%d", xpc_array_get_count(a),
	    xpc_array_get_value(a, 0) == NULL);
}

static void array_set_append(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_set_value(a, XPC_ARRAY_APPEND, xpc_int64_create(1));
	xpc_array_set_value(a, XPC_ARRAY_APPEND, xpc_int64_create(2));
	printf(" count=%zu v0=%lld v1=%lld", xpc_array_get_count(a),
	    (long long)xpc_array_get_int64(a, 0), (long long)xpc_array_get_int64(a, 1));
}

static void array_set_replace(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_append_value(a, xpc_int64_create(1));
	xpc_array_set_value(a, 0, xpc_int64_create(2));
	printf(" count=%zu v=%lld", xpc_array_get_count(a),
	    (long long)xpc_array_get_int64(a, 0));
}

static void array_set_oob(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_set_value(a, 5, xpc_int64_create(1));
	printf(" count=%zu", xpc_array_get_count(a));
}

static void data_null_len5(void)
{
	xpc_object_t o = xpc_data_create(NULL, 5);

	printf(" len=%zu ptrnull=%d", xpc_data_get_length(o),
	    xpc_data_get_bytes_ptr(o) == NULL);
}

static void string_invalid_utf8(void)
{
	xpc_object_t o = xpc_string_create("\xff\xfe");
	const char *p = xpc_string_get_string_ptr(o);

	printf(" len=%zu b0=%02x b1=%02x", xpc_string_get_length(o),
	    (unsigned char)p[0], (unsigned char)p[1]);
}

static void string_format(void)
{
	xpc_object_t o = xpc_string_create_with_format("%d-%s", 42, "x");

	pstr(xpc_string_get_string_ptr(o));
}

static void string_format_empty(void)
{
	xpc_object_t o = xpc_string_create_with_format("");

	printf(" len=%zu", xpc_string_get_length(o));
}

static void equal_data_diff_len(void)
{
	printf(" eq=%d", xpc_equal(xpc_data_create("ab", 2),
	    xpc_data_create("ab\0", 3)));
}

static void equal_error_vs_dict(void)
{
	xpc_object_t d = mkdict();

	xpc_dictionary_set_string(d, XPC_ERROR_KEY_DESCRIPTION,
	    "Connection interrupted");
	printf(" eq=%d eqr=%d", xpc_equal(XPC_ERROR_CONNECTION_INTERRUPTED, d),
	    xpc_equal(d, XPC_ERROR_CONNECTION_INTERRUPTED));
}

static void get_error_otherkey(void)
{
	xpc_object_t e = XPC_ERROR_CONNECTION_INTERRUPTED;

	printf(" null=%d v=%lld", xpc_dictionary_get_value(e, "XPCErrorCode") == NULL,
	    (long long)xpc_dictionary_get_int64(e, "XPCErrorCode"));
}

static void hash_bool_global(void)
{
	printf(" heq=%d", xpc_hash(XPC_BOOL_TRUE) == xpc_hash(xpc_bool_create(true)));
}

static void get_global_bool_value(void)
{
	printf(" name=%s", tn(XPC_BOOL_TRUE));
}

/* ---- batch 3: singleton identity, invalid values, NULL args ---- */

static void id_scalars(void)
{
	uuid_t z = {};
	uuid_t z2 = {};

	printf(" int=%d uint=%d dbl=%d date=%d uuid=%d str=%d data=%d ptr=%d",
	    xpc_int64_create(0) == xpc_int64_create(0),
	    xpc_uint64_create(0) == xpc_uint64_create(0),
	    xpc_double_create(0) == xpc_double_create(0),
	    xpc_date_create(0) == xpc_date_create(0),
	    xpc_uuid_create(z) == xpc_uuid_create(z2),
	    xpc_string_create("") == xpc_string_create(""),
	    xpc_data_create("", 0) == xpc_data_create("", 0),
	    xpc_pointer_create(NULL, 0) == xpc_pointer_create(NULL, 0));
}

static void id_bool_dict(void)
{
	xpc_object_t d = mkdict();
	xpc_object_t v;

	xpc_dictionary_set_bool(d, "k", true);
	v = xpc_dictionary_get_value(d, "k");
	printf(" is_global=%d copy_global=%d equal=%d", v == XPC_BOOL_TRUE,
	    xpc_copy(v) == XPC_BOOL_TRUE, xpc_equal(v, XPC_BOOL_TRUE));
}

static void id_null_dict(void)
{
	xpc_object_t d = mkdict();
	xpc_object_t v;

	xpc_dictionary_set_value(d, "k", xpc_null_create());
	v = xpc_dictionary_get_value(d, "k");
	printf(" is_single=%d copy_single=%d", v == xpc_null_create(),
	    xpc_copy(v) == xpc_null_create());
}

static void global_retain_release(void)
{
	xpc_retain(XPC_BOOL_TRUE);
	xpc_release(XPC_BOOL_TRUE);
	xpc_release(XPC_BOOL_TRUE);
	printf(" v=%d", xpc_bool_get_value(XPC_BOOL_TRUE));
}

static void global_retain_error(void)
{
	xpc_object_t e = XPC_ERROR_CONNECTION_INVALID;

	xpc_retain(e);
	xpc_release(e);
	xpc_release(e);
	printf(" desc=\"%s\"", xpc_dictionary_get_string(e, XPC_ERROR_KEY_DESCRIPTION));
}

static void global_hash(void)
{
	printf(" heq=%d", xpc_hash(XPC_BOOL_TRUE) == xpc_hash(xpc_bool_create(true)));
}

static void fd_invalid_neg1(void)
{
	xpc_object_t o = xpc_fd_create(-1);

	printf(" null=%d name=%s", o == NULL, o ? tn(o) : "-");
	if (o != NULL)
		printf(" dup=%d", xpc_fd_dup(o));
}

static void fd_invalid_big(void)
{
	xpc_object_t o = xpc_fd_create(999999);

	printf(" null=%d", o == NULL);
	if (o != NULL)
		printf(" dup=%d", xpc_fd_dup(o));
}

static void data_off_max_zero(void)
{
	char b[4] = { 1, 2, 3, 4 };

	printf(" n=%zu", xpc_data_get_bytes(xpc_data_create("abc", 3), b, SIZE_MAX, 0));
}

static void data_buf_null_zero(void)
{
	printf(" n=%zu", xpc_data_get_bytes(xpc_data_create("abc", 3), NULL, 0, 0));
}

static void string_create_null(void)
{
	xpc_object_t o = xpc_string_create(NULL);

	printf(" null=%d", o == NULL);
}

static void dict_set_string_null(void)
{
	xpc_object_t d = mkdict();

	xpc_dictionary_set_string(d, "k", NULL);
	printf(" count=%zu null=%d", xpc_dictionary_get_count(d),
	    xpc_dictionary_get_value(d, "k") == NULL);
}

static void dict_set_absent_null(void)
{
	xpc_object_t d = mkdict();

	xpc_dictionary_set_value(d, "k", NULL);
	printf(" count=%zu", xpc_dictionary_get_count(d));
}

static void array_set_append_null(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);

	xpc_array_set_value(a, XPC_ARRAY_APPEND, NULL);
	printf(" count=%zu", xpc_array_get_count(a));
}

static void equal_bool_global(void)
{
	printf(" eq=%d", xpc_equal(XPC_BOOL_TRUE, xpc_bool_create(true)));
}

static void copy_bool_global(void)
{
	printf(" id=%d", xpc_copy(XPC_BOOL_TRUE) == XPC_BOOL_TRUE);
}

static void error_hash_globals(void)
{
	printf(" ne=%d", xpc_hash(XPC_ERROR_CONNECTION_INTERRUPTED) !=
	    xpc_hash(XPC_ERROR_CONNECTION_INVALID));
}

/* ---- table ---- */

struct test_case {
	const char *name;
	void (*fn)(void);
	int info;
};

static const struct test_case cases[] = {
	{ "g_str_missing", g_str_missing },
	{ "g_str_int", g_str_int },
	{ "g_str_bool", g_str_bool },
	{ "g_str_data", g_str_data },
	{ "g_str_null", g_str_null },
	{ "g_int_missing", g_int_missing },
	{ "g_int_str", g_int_str },
	{ "g_int_bool", g_int_bool },
	{ "g_int_uint", g_int_uint },
	{ "g_bool_missing", g_bool_missing },
	{ "g_bool_int", g_bool_int },
	{ "g_bool_str", g_bool_str },
	{ "g_bool_true", g_bool_true },
	{ "g_uint_int", g_uint_int },
	{ "g_uint_str", g_uint_str },
	{ "g_uint_missing", g_uint_missing },
	{ "g_double_int", g_double_int },
	{ "g_double_missing", g_double_missing },
	{ "g_date_int", g_date_int },
	{ "g_date_missing", g_date_missing },
	{ "g_uuid_missing", g_uuid_missing },
	{ "g_uuid_data", g_uuid_data },
	{ "g_uuid_ok", g_uuid_ok },
	{ "g_data_missing", g_data_missing },
	{ "g_data_str", g_data_str },
	{ "g_data_int", g_data_int },
	{ "g_data_nolen", g_data_nolen },
	{ "g_fd_missing", g_fd_missing },
	{ "g_fd_int", g_fd_int },
	{ "g_fd_ok", g_fd_ok },
	{ "g_array_missing", g_array_missing },
	{ "g_array_int", g_array_int },
	{ "g_dict_int", g_dict_int },
	{ "g_value_int", g_value_int },
	{ "g_value_nullval", g_value_nullval },
	{ "g_count_int", g_count_int },
	{ "ag_int_oob", ag_int_oob, 1 },
	{ "ag_str_oob", ag_str_oob, 1 },
	{ "ag_str_int", ag_str_int },
	{ "ag_int_str", ag_int_str },
	{ "ag_bool_int", ag_bool_int },
	{ "ag_data_str", ag_data_str },
	{ "ag_uuid_oob", ag_uuid_oob, 1 },
	{ "ag_value_oob", ag_value_oob, 1 },
	{ "ag_value_elem", ag_value_elem },
	{ "ag_get_array_wrong", ag_get_array_wrong },
	{ "ag_get_dict_wrong", ag_get_dict_wrong },
	{ "ag_count_int", ag_count_int },
	{ "n_str", n_str },
	{ "n_int", n_int },
	{ "n_bool", n_bool },
	{ "n_uint", n_uint },
	{ "n_double", n_double },
	{ "n_date", n_date },
	{ "n_uuid", n_uuid },
	{ "n_data_len", n_data_len },
	{ "n_data_ptr", n_data_ptr },
	{ "n_data_bytes", n_data_bytes },
	{ "n_get_type", n_get_type },
	{ "n_str_argnull", n_str_argnull },
	{ "n_int_argnull", n_int_argnull },
	{ "n_bool_argnull", n_bool_argnull },
	{ "n_data_len_argnull", n_data_len_argnull },
	{ "n_type_argnull", n_type_argnull },
	{ "n_type_argint", n_type_argint },
	{ "n_type_names", n_type_names },
	{ "d_sub_0_0", d_sub_0_0 },
	{ "d_sub_0_100", d_sub_0_100 },
	{ "d_sub_2_100", d_sub_2_100 },
	{ "d_sub_6_0", d_sub_6_0 },
	{ "d_sub_6_3", d_sub_6_3 },
	{ "d_sub_7_3", d_sub_7_3 },
	{ "d_sub_5_max", d_sub_5_max },
	{ "d_sub_max_3", d_sub_max_3 },
	{ "d_bytes_on_string", d_bytes_on_string },
	{ "d_bytes_empty", d_bytes_empty },
	{ "d_ptr_empty", d_ptr_empty },
	{ "d_ptr_null_zero", d_ptr_null_zero },
	{ "d_len_string", d_len_string },
	{ "s_len_utf8", s_len_utf8 },
	{ "s_len_data", s_len_data },
	{ "s_ptr_data", s_ptr_data },
	{ "s_ptr_empty", s_ptr_empty },
	{ "v_bool_int", v_bool_int },
	{ "v_bool_false_int0", v_bool_false_int0 },
	{ "v_int_bool", v_int_bool },
	{ "v_int_uint", v_int_uint },
	{ "v_uint_int", v_uint_int },
	{ "v_uint_date", v_uint_date },
	{ "v_double_int", v_double_int },
	{ "v_double_uint", v_double_uint },
	{ "v_date_int", v_date_int },
	{ "v_uuid_data", v_uuid_data },
	{ "v_int_date", v_int_date },
	{ "ci_null", ci_null },
	{ "ci_bool", ci_bool },
	{ "ci_int", ci_int },
	{ "ci_uint", ci_uint },
	{ "ci_double", ci_double },
	{ "ci_date", ci_date },
	{ "ci_string", ci_string },
	{ "ci_data", ci_data },
	{ "ci_uuid", ci_uuid },
	{ "ci_fd", ci_fd },
	{ "ci_array", ci_array },
	{ "ci_dict", ci_dict },
	{ "ci_error", ci_error },
	{ "ci_pointer", ci_pointer },
	{ "eq_date", eq_date },
	{ "eq_uuid", eq_uuid },
	{ "eq_fd_self", eq_fd_self },
	{ "eq_str_same", eq_str_same },
	{ "a_apply_order", a_apply_order },
	{ "a_apply_stop", a_apply_stop },
	{ "a_apply_empty", a_apply_empty },
	{ "a_apply_nonarray", a_apply_nonarray, 1 },
	{ "a_apply_null", a_apply_null, 1 },
	{ "a_apply_mutate", a_apply_mutate, 1 },
	{ "d_apply_order", d_apply_order },
	{ "d_apply_stop", d_apply_stop },
	{ "d_apply_empty", d_apply_empty },
	{ "d_apply_nondict", d_apply_nondict, 1 },
	{ "d_apply_set", d_apply_set, 1 },
	{ "r_copy_string", r_copy_string },
	{ "r_array_twice", r_array_twice },
	{ "r_dict_twice", r_dict_twice },
	{ "r_copy_child", r_copy_child },
	{ "r_set_replace", r_set_replace },
	{ "r_fd_copy", r_fd_copy },
	{ "r_dict_set_remove", r_dict_set_remove },
	{ "e_type", e_type },
	{ "e_desc", e_desc },
	{ "e_copy", e_copy },
	{ "e_equal", e_equal },
	{ "e_apply", e_apply },
	{ "e_get_int", e_get_int },
	{ "e_array_count", e_array_count },
	{ "e_get_value_type", e_get_value_type },
	{ "e_hash_self", e_hash_self },
	{ "id_bool", id_bool },
	{ "id_null", id_null },
	{ "copy_share_dict", copy_share_dict },
	{ "copy_share_array", copy_share_array },
	{ "apply_order10", apply_order10, 1 },
	{ "apply_order10_rev", apply_order10_rev, 1 },
	{ "apply_order_insert_delete", apply_order_insert_delete },
	{ "copy_order10", copy_order10 },
	{ "dict_duplicate_keys", dict_duplicate_keys },
	{ "dict_create_kv", dict_create_kv },
	{ "array_create_from_objs", array_create_from_objs },
	{ "array_append_null", array_append_null },
	{ "array_set_append", array_set_append },
	{ "array_set_replace", array_set_replace },
	{ "array_set_oob", array_set_oob, 1 },
	{ "data_null_len5", data_null_len5, 1 },
	{ "string_invalid_utf8", string_invalid_utf8 },
	{ "string_format", string_format },
	{ "string_format_empty", string_format_empty },
	{ "equal_data_diff_len", equal_data_diff_len },
	{ "equal_error_vs_dict", equal_error_vs_dict },
	{ "get_error_otherkey", get_error_otherkey },
	{ "hash_bool_global", hash_bool_global },
	{ "get_global_bool_value", get_global_bool_value },
	{ "id_scalars", id_scalars, 1 },
	{ "id_bool_dict", id_bool_dict },
	{ "id_null_dict", id_null_dict },
	{ "global_retain_release", global_retain_release },
	{ "global_retain_error", global_retain_error },
	{ "global_hash", global_hash },
	{ "fd_invalid_neg1", fd_invalid_neg1 },
	{ "fd_invalid_big", fd_invalid_big },
	{ "data_off_max_zero", data_off_max_zero },
	{ "data_buf_null_zero", data_buf_null_zero },
	{ "string_create_null", string_create_null, 1 },
	{ "dict_set_string_null", dict_set_string_null, 1 },
	{ "dict_set_absent_null", dict_set_absent_null },
	{ "array_set_append_null", array_set_append_null },
	{ "equal_bool_global", equal_bool_global },
	{ "copy_bool_global", copy_bool_global },
	{ "error_hash_globals", error_hash_globals },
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
		alarm(5);
		printf("C169%s %s:", tc->info ? "I" : "", tc->name);
		tc->fn();
		printf("\n");
		_exit(0);
	}
	waitpid(p, &st, 0);
	if (WIFSIGNALED(st))
		printf("C169%s %s: CRASH sig=%d\n", tc->info ? "I" : "",
		    tc->name, WTERMSIG(st));
}

int
main(void)
{
	setbuf(stdout, NULL);
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
		run_one(&cases[i]);
	printf("C169-END cases=%d\n", (int)(sizeof(cases) / sizeof(cases[0])));
	return (0);
}
