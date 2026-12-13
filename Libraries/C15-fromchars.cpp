#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <system_error>
#include <xlocale.h>
extern "C" double strtod_l(const char *, char **, locale_t);
extern "C" float strtof_l(const char *, char **, locale_t);
namespace std {
inline namespace __1 {
enum class chars_format { scientific = 0x1, fixed = 0x2, hex = 0x4, general = 0x3 };
template <class Fp> struct __from_chars_result {
	Fp value;
	ptrdiff_t n;
	errc ec;
};
template <class Fp>
__from_chars_result<Fp> __from_chars_floating_point(const char *, const char *, chars_format);
}
}
namespace {
inline bool is_digit(char c) { return c >= '0' && c <= '9'; }
inline bool is_hex(char c) { return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
inline char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
inline bool match_ci(const char *p, const char *last, const char *word) {
	while (*word) {
		if (p >= last || lower(*p) != *word) return false;
		p++;
		word++;
	}
	return true;
}
template <class Fp> std::__1::__from_chars_result<Fp> run(const char *first, const char *last, int fmt) {
	const char *p = first;
	if (p < last && *p == '-') p++;
	if (match_ci(p, last, "inf")) {
		const char *end = p + 3;
		if (match_ci(end, last, "inity")) end += 5;
		std::string buf(first, end);
		locale_t loc = newlocale(LC_ALL_MASK, "C", nullptr);
		Fp v = loc ? (Fp)strtod_l(buf.c_str(), nullptr, loc) : (Fp)strtod(buf.c_str(), nullptr);
		if (loc) freelocale(loc);
		return {v, (ptrdiff_t)(end - first), std::errc()};
	}
	if (match_ci(p, last, "nan")) {
		const char *end = p + 3;
		if (end < last && *end == '(') {
			const char *q = end + 1;
			while (q < last && (is_digit(*q) || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '_')) q++;
			if (q < last && *q == ')') end = q + 1;
		}
		std::string buf(first, end);
		locale_t loc = newlocale(LC_ALL_MASK, "C", nullptr);
		Fp v = loc ? (Fp)strtod_l(buf.c_str(), nullptr, loc) : (Fp)strtod(buf.c_str(), nullptr);
		if (loc) freelocale(loc);
		return {v, (ptrdiff_t)(end - first), std::errc()};
	}
	bool hexfmt = fmt == 4;
	bool any_nonzero = false;
	const char *digits_begin = p;
	while (p < last && (hexfmt ? is_hex(*p) : is_digit(*p))) {
		if (*p != '0') any_nonzero = true;
		p++;
	}
	size_t int_digits = (size_t)(p - digits_begin);
	size_t frac_digits = 0;
	if (p < last && *p == '.') {
		p++;
		const char *frac_begin = p;
		while (p < last && (hexfmt ? is_hex(*p) : is_digit(*p))) {
			if (*p != '0') any_nonzero = true;
			p++;
		}
		frac_digits = (size_t)(p - frac_begin);
	}
	if (int_digits + frac_digits == 0) return {Fp{}, 0, std::errc::invalid_argument};
	if (fmt != 2) {
		char e = hexfmt ? 'p' : 'e';
		const char *q = p;
		bool have_exp = false;
		if (q < last && (lower(*q) == e)) {
			const char *r = q + 1;
			if (r < last && (*r == '+' || *r == '-')) r++;
			const char *exp_begin = r;
			while (r < last && is_digit(*r)) r++;
			if (r > exp_begin) { p = r; have_exp = true; }
		}
		if (fmt == 1 && !have_exp) return {Fp{}, 0, std::errc::invalid_argument};
	}
	std::string buf(first, p);
	if (hexfmt) {
		size_t at = buf[0] == '-' ? 1 : 0;
		buf.insert(at, "0x");
		if (at + 2 < buf.size() && buf[at + 2] == '.') buf.insert(at + 2, "0");
	}
	locale_t loc = newlocale(LC_ALL_MASK, "C", nullptr);
	Fp v;
	if constexpr (sizeof(Fp) == 4)
		v = loc ? strtof_l(buf.c_str(), nullptr, loc) : strtof(buf.c_str(), nullptr);
	else
		v = loc ? strtod_l(buf.c_str(), nullptr, loc) : strtod(buf.c_str(), nullptr);
	if (loc) freelocale(loc);
	std::errc ec = std::errc();
	if (std::isinf(v) || (v == Fp{} && any_nonzero)) ec = std::errc::result_out_of_range;
	return {v, (ptrdiff_t)(p - first), ec};
}
}
namespace std {
inline namespace __1 {
template <> __from_chars_result<double> __from_chars_floating_point<double>(const char *first, const char *last, chars_format fmt) {
	return run<double>(first, last, (int)fmt);
}
template <> __from_chars_result<float> __from_chars_floating_point<float>(const char *first, const char *last, chars_format fmt) {
	return run<float>(first, last, (int)fmt);
}
}
}
#ifdef C15_GLUE_TEST_API
extern "C" void c15_parse_double(const char *s, long len, int fmt, double *out, long *consumed, int *ec) {
	auto r = run<double>(s, s + len, fmt);
	*out = r.value; *consumed = (long)r.n; *ec = (int)r.ec;
}
extern "C" void c15_parse_float(const char *s, long len, int fmt, float *out, long *consumed, int *ec) {
	auto r = run<float>(s, s + len, fmt);
	*out = r.value; *consumed = (long)r.n; *ec = (int)r.ec;
}
#endif
