#include "C15-helper.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <locale>
#include <codecvt>
#include <mutex>
#include <numeric>
#include <regex>
#include <semaphore>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>
using namespace std::chrono_literals;
static int fails;
static void report(const char *name, bool ok, const char *extra = "") {
	printf("C15 %s ok=%d %s\n", name, ok ? 1 : 0, extra);
	fflush(stdout);
	if (!ok) fails++;
}
static void watchdog(int) {
	printf("C15-DONE fails=99 watchdog=1\n");
	fflush(stdout);
	_exit(3);
}
struct ProbeBase { virtual ~ProbeBase() = default; virtual int v() const { return 1; } };
struct ProbeDerived : ProbeBase { int v() const override { return 2; } };
struct ProbeSibling : ProbeBase { int v() const override { return 3; } };
struct ProbeError : std::runtime_error { using std::runtime_error::runtime_error; };
static std::atomic<int> tl_dtor{0};
struct TLTrack { ~TLTrack() { tl_dtor.fetch_add(1); } void touch() {} };
thread_local TLTrack probe_tl;
static std::atomic<int> static_inits{0};
static int guarded_value() {
	static int v = [] { static_inits.fetch_add(1); return 42; }();
	return v;
}
static int cb_throw_int() { throw 55; }
static int cb_throw_derived_error() { throw C15DerivedError(1234); }
typedef void *(*typed_new_fn)(size_t, unsigned long long);
typedef void (*typed_delete_fn)(void *, unsigned long long);
static void *dsym_lookup(void *h, const char *name) {
	if (!h) return nullptr;
	if (name[0] == '_') name++;
	return dlsym(h, name);
}
static bool dsym_present(void *h, const char *name) { return dsym_lookup(h, name) != nullptr; }
int main() {
	setvbuf(stdout, nullptr, _IONBF, 0);
	std::signal(SIGALRM, watchdog);
	alarm(20);
	printf("C15-BEGIN\n");
	fflush(stdout);
	{
		void *hxx = dlopen("/usr/lib/libc++.1.dylib", RTLD_NOW | RTLD_GLOBAL);
		void *habi = dlopen("/usr/lib/libc++abi.dylib", RTLD_NOW | RTLD_GLOBAL);
		void *hunwind = dlopen("/usr/lib/system/libunwind.dylib", RTLD_NOW | RTLD_GLOBAL);
		bool ok = hxx && habi;
		char buf[512];
		auto add = [&](const char *label, bool present) {
			ok = ok && present;
			std::snprintf(buf + std::strlen(buf), sizeof(buf) - std::strlen(buf), "%s=%d ", label, present ? 1 : 0);
		};
		buf[0] = 0;
		add("fromchars_d", dsym_present(hxx, "__ZNSt3__127__from_chars_floating_pointIdEENS_19__from_chars_resultIT_EEPKcS5_NS_12chars_formatE"));
		add("fromchars_f", dsym_present(hxx, "__ZNSt3__127__from_chars_floating_pointIfEENS_19__from_chars_resultIT_EEPKcS5_NS_12chars_formatE"));
		add("zts_codecvt_utf8Di", dsym_present(hxx, "__ZTSNSt3__114__codecvt_utf8IDiEE"));
		add("zts_codecvt_utf8Ds", dsym_present(hxx, "__ZTSNSt3__114__codecvt_utf8IDsEE"));
		add("zts_shared_count", dsym_present(hxx, "__ZTSNSt3__114__shared_countE"));
		add("zts_assoc_sub", dsym_present(hxx, "__ZTSNSt3__117__assoc_sub_stateE"));
		add("zts_narrow16", dsym_present(hxx, "__ZTSNSt3__116__narrow_to_utf8ILm16EEE"));
		add("zts_widen32", dsym_present(hxx, "__ZTSNSt3__117__widen_from_utf8ILm32EEE"));
		add("zts_byname_c", dsym_present(hxx, "__ZTSNSt3__114codecvt_bynameIDic11__mbstate_tEE"));
		add("zts_utf8_utf16Di", dsym_present(hxx, "__ZTSNSt3__120__codecvt_utf8_utf16IDiEE"));
		add("typed_new", dsym_present(habi, "__ZnwmSt19__type_descriptor_t"));
		add("typed_newarr", dsym_present(habi, "__ZnamSt19__type_descriptor_t"));
		add("typed_delete", dsym_present(habi, "__ZdlPvSt19__type_descriptor_t"));
		add("unwind_resume", dsym_present(hunwind, "__Unwind_Resume") || dsym_present(habi, "__Unwind_Resume") || dsym_present(hxx, "__Unwind_Resume"));
		add("personality", dsym_present(habi, "___gxx_personality_v0"));
		bool typed_ok = true;
		auto tn = (typed_new_fn)dsym_lookup(habi, "__ZnwmSt19__type_descriptor_t");
		auto td = (typed_delete_fn)dsym_lookup(habi, "__ZdlPvSt19__type_descriptor_t");
		if (tn && td) {
			void *p = tn(32, 0);
			typed_ok = p != nullptr;
			if (p) { std::memset(p, 0x5a, 32); typed_ok = typed_ok && ((unsigned char *)p)[31] == 0x5a; td(p, 0); }
		} else typed_ok = false;
		char extra[64];
		std::snprintf(extra, sizeof(extra), "typed_call=%d", typed_ok ? 1 : 0);
		ok = ok && typed_ok;
		report("syms", ok, buf);
		report("syms_typed_call", typed_ok, extra);
	}
	{
		bool ok = true;
		try { throw 42; ok = false; } catch (int v) { ok = ok && v == 42; }
		try { throw std::string("probe-string"); ok = false; } catch (const std::string &s) { ok = ok && s == "probe-string"; }
		try { throw ProbeError("probe-boom"); ok = false; } catch (const ProbeError &e) { ok = ok && std::strcmp(e.what(), "probe-boom") == 0; }
		bool nested = false;
		try {
			try { throw std::runtime_error("inner"); } catch (...) { std::throw_with_nested(std::runtime_error("outer")); }
		} catch (const std::nested_exception &) { nested = true; }
		ok = ok && nested;
		report("exc_basic", ok);
	}
	{
		bool ok = true;
		std::exception_ptr saved;
		try { throw ProbeError("saved"); } catch (...) { saved = std::current_exception(); }
		ok = ok && saved != nullptr;
		try { std::rethrow_exception(saved); ok = false; } catch (const ProbeError &e) { ok = ok && std::strcmp(e.what(), "saved") == 0; }
		try { std::rethrow_exception(std::make_exception_ptr(7)); ok = false; } catch (int v) { ok = ok && v == 7; }
		report("exc_ptr", ok);
	}
	{
		bool ok = true;
		try { c15_helper_throw_int(); ok = false; } catch (int v) { ok = ok && v == 77; }
		try { c15_helper_throw_string(); ok = false; } catch (const std::string &s) { ok = ok && s == "helper-string"; }
		try { c15_helper_throw_derived_error(); ok = false; } catch (const C15DerivedError &e) { ok = ok && e.code == 991 && std::strcmp(e.what(), "c15-helper-error") == 0; }
		ok = ok && c15_helper_call_cb(cb_throw_int) == 55;
		ok = ok && c15_helper_call_cb_error(cb_throw_derived_error) == 1234;
		report("exc_dylib", ok);
	}
	{
		bool ok = true;
		ProbeBase *b = new ProbeDerived();
		ok = ok && dynamic_cast<ProbeDerived *>(b) != nullptr;
		ok = ok && dynamic_cast<ProbeDerived *>(b)->v() == 2;
		ok = ok && dynamic_cast<ProbeSibling *>(b) == nullptr;
		ok = ok && dynamic_cast<void *>(b) != nullptr;
		ok = ok && typeid(*b) == typeid(ProbeDerived);
		ok = ok && typeid(*b) != typeid(ProbeBase);
		delete b;
		void *raw = c15_helper_new_derived();
		C15Base *hb = static_cast<C15Base *>(raw);
		C15Derived *hd = dynamic_cast<C15Derived *>(hb);
		ok = ok && hd != nullptr && hd->value() == 20 && hd->extra == 7;
		ok = ok && typeid(*hb) == typeid(C15Derived);
		ok = ok && std::strcmp(typeid(*hb).name(), c15_helper_typeid_derived_name()) == 0;
		ok = ok && c15_helper_typeid_int_double_equal() == 0;
		ok = ok && std::strcmp(typeid(int).name(), "i") == 0 && std::strcmp(typeid(double).name(), "d") == 0;
		delete hb;
		report("rtti", ok);
	}
	{
		std::ostringstream oss;
		oss << 42 << ' ' << 3.5 << ' ' << std::hex << 255 << ' ' << std::dec << std::boolalpha << true;
		bool ok = oss.str() == "42 3.5 ff true";
		std::ostringstream oss2;
		oss2 << std::setw(5) << std::setfill('0') << 42;
		ok = ok && oss2.str() == "00042";
		std::istringstream iss("17 2.5 word");
		int iv = 0; double dv = 0; std::string sv;
		iss >> iv >> dv >> sv;
		ok = ok && iv == 17 && dv == 2.5 && sv == "word";
		std::ostringstream capture;
		auto *old = std::cout.rdbuf(capture.rdbuf());
		std::cout << "cout-ok " << 7;
		std::cout.rdbuf(old);
		ok = ok && capture.str() == "cout-ok 7";
		char buf[128];
		std::snprintf(buf, sizeof(buf), "oss=%s", oss.str().c_str());
		report("iostream", ok, buf);
	}
	{
		bool ok = true;
		std::locale loc("C");
		ok = ok && loc.name() == "C";
		ok = ok && std::locale::classic().name() == "C";
		auto &np = std::use_facet<std::numpunct<char>>(loc);
		ok = ok && np.decimal_point() == '.' && np.thousands_sep() == ',' && np.grouping().empty();
		std::ostringstream oss;
		oss.imbue(loc);
		oss << 1234.5;
		ok = ok && oss.str() == "1234.5";
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
		std::wstring_convert<std::codecvt_utf8<char16_t>, char16_t> conv16;
		std::string u8 = conv16.to_bytes(std::u16string(u"hi"));
		ok = ok && u8 == "hi";
		std::wstring_convert<std::codecvt_utf8<char32_t>, char32_t> conv32;
		std::string u8b = conv32.to_bytes(std::u32string(U"hi"));
		ok = ok && u8b == "hi";
		auto back16 = conv16.from_bytes(u8);
		ok = ok && back16 == std::u16string(u"hi");
#pragma clang diagnostic pop
		auto &ctp = std::use_facet<std::ctype<char>>(loc);
		ok = ok && ctp.is(std::ctype_base::digit, '7') && !ctp.is(std::ctype_base::digit, 'x');
		report("locale", ok);
	}
	{
		bool ok = true;
		std::error_code ec;
		std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / ("eden-c15-" + std::to_string((long long)getpid()));
		std::filesystem::remove_all(dir, ec);
		ec.clear();
		ok = ok && std::filesystem::create_directories(dir, ec) && !ec;
		std::filesystem::path f = dir / "data.txt";
		{ std::ofstream out(f); out << "hello"; }
		ok = ok && std::filesystem::is_regular_file(f);
		ok = ok && std::filesystem::file_size(f) == 5;
		std::ifstream in(f);
		std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		ok = ok && content == "hello";
		std::filesystem::path f2 = dir / "renamed.txt";
		std::filesystem::rename(f, f2, ec);
		ok = ok && !ec && std::filesystem::exists(f2) && !std::filesystem::exists(f);
		auto removed = std::filesystem::remove_all(dir, ec);
		ok = ok && !ec && removed >= 1 && !std::filesystem::exists(dir);
		report("filesystem", ok);
	}
	{
		std::mutex m;
		int sum = 0;
		std::vector<std::thread> ts;
		for (int i = 1; i <= 4; i++) ts.emplace_back([&, i] { std::lock_guard<std::mutex> lk(m); sum += i; });
		for (auto &t : ts) t.join();
		bool ok = sum == 10;
		std::mutex cm;
		std::condition_variable cv;
		bool ready = false;
		int delivered = 0;
		std::thread consumer([&] {
			std::unique_lock<std::mutex> lk(cm);
			cv.wait(lk, [&] { return ready; });
			delivered = 77;
		});
		std::this_thread::sleep_for(10ms);
		{ std::lock_guard<std::mutex> lk(cm); ready = true; }
		cv.notify_one();
		consumer.join();
		ok = ok && delivered == 77;
		auto fut = std::async(std::launch::async, [] { return 6 * 7; });
		ok = ok && fut.get() == 42;
		std::packaged_task<int()> task([]() -> int { throw 123; });
		auto tfut = task.get_future();
		std::thread tt(std::move(task));
		tt.join();
		bool caught = false;
		try { (void)tfut.get(); } catch (int v) { caught = v == 123; }
		ok = ok && caught;
		report("thread_mutex_cv", ok);
	}
	{
		std::atomic<int> aw{0};
		int seen = -1;
		std::thread t([&] { aw.wait(0); seen = aw.load(); });
		std::this_thread::sleep_for(20ms);
		aw.store(1);
		aw.notify_one();
		t.join();
		bool ok = seen == 1;
		std::atomic_flag flag = ATOMIC_FLAG_INIT;
		std::thread t2([&] { flag.wait(false); flag.test_and_set(); flag.notify_one(); });
		std::this_thread::sleep_for(10ms);
		flag.test_and_set();
		flag.notify_one();
		t2.join();
		ok = ok && flag.test();
		std::binary_semaphore sem(0);
		std::thread t3([&] { sem.acquire(); });
		std::this_thread::sleep_for(10ms);
		sem.release();
		t3.join();
		report("atomic_wait", ok);
	}
	{
		probe_tl.touch();
		std::thread t([] { probe_tl.touch(); });
		t.join();
		bool ok = tl_dtor.load() == 1;
		std::vector<std::thread> ts;
		for (int i = 0; i < 8; i++) ts.emplace_back([] { (void)guarded_value(); });
		for (auto &x : ts) x.join();
		ok = ok && guarded_value() == 42 && static_inits.load() == 1;
		ok = ok && c15_helper_thread_local_count() == 1;
		ok = ok && c15_helper_static_count() == 142;
		ok = ok && c15_helper_format_len() == 10;
		char buf[96];
		std::snprintf(buf, sizeof(buf), "tl=%d statics=%d helper_static=%d", tl_dtor.load(), static_inits.load(), c15_helper_static_count());
		report("thread_local_static", ok, buf);
	}
	{
		using namespace std::chrono;
		auto d = sys_days{year(2024) / month(2) / day(29)};
		year_month_day ymd(d);
		weekday wd(d);
		bool ok = (int)ymd.year() == 2024 && (unsigned)ymd.month() == 2 && (unsigned)ymd.day() == 29;
		ok = ok && wd == weekday(4);
		ok = ok && duration_cast<milliseconds>(1500ms).count() == 1500;
		ok = ok && duration_cast<seconds>(milliseconds(2500)).count() == 2;
		auto later = sys_days{year(2024) / month(3) / day(1)};
		ok = ok && (later - d) == days(1);
		auto t1 = system_clock::time_point(d);
		auto t2 = system_clock::time_point(later);
		ok = ok && duration_cast<seconds>(t2 - t1).count() == 86400;
		auto s1 = steady_clock::now();
		std::this_thread::sleep_for(2ms);
		auto s2 = steady_clock::now();
		ok = ok && s2 > s1;
		char buf[128];
		std::snprintf(buf, sizeof(buf), "ymd=%d-%u-%u wd=%u", (int)ymd.year(), (unsigned)ymd.month(), (unsigned)ymd.day(), wd.c_encoding());
		report("chrono", ok, buf);
	}
	{
		bool ok = true;
		char buf[64];
		auto r1 = std::to_chars(buf, buf + sizeof(buf), 42);
		ok = ok && r1.ec == std::errc() && std::string(buf, r1.ptr) == "42";
		auto r2 = std::to_chars(buf, buf + sizeof(buf), -7);
		ok = ok && std::string(buf, r2.ptr) == "-7";
		auto r3 = std::to_chars(buf, buf + sizeof(buf), 1.5);
		ok = ok && std::string(buf, r3.ptr) == "1.5";
		int iv = 0;
		const char *s1 = "123x";
		auto f1 = std::from_chars(s1, s1 + 4, iv);
		ok = ok && f1.ec == std::errc() && iv == 123 && f1.ptr == s1 + 3;
		const char *s2 = "99999999999999999999";
		auto f2 = std::from_chars(s2, s2 + 20, iv);
		ok = ok && f2.ec == std::errc::result_out_of_range && f2.ptr == s2 + 20;
		const char *s3 = "x1";
		iv = -5;
		auto f3 = std::from_chars(s3, s3 + 2, iv);
		ok = ok && f3.ec == std::errc::invalid_argument && f3.ptr == s3 && iv == -5;
		report("charconv_int", ok);
	}
	{
		bool ok = true;
		std::regex re(R"((\w+)@(\w+)\.com)");
		std::match_results<std::string::const_iterator> match;
		std::string email = "user@example.com";
		ok = ok && std::regex_match(email, match, re);
		ok = ok && match[1].str() == "user" && match[2].str() == "example";
		ok = ok && std::regex_search("xx abc123 yy", re) == false;
		std::regex digits(R"(\d+)");
		ok = ok && std::regex_search("xx abc123 yy", digits);
		std::string replaced = std::regex_replace("abc123def", digits, "N");
		ok = ok && replaced == "abcNdef";
		report("regex", ok);
	}
	{
		std::string s = std::format("{:05d}|{:.2f}|{:x}|{}", 42, 3.14159, 255, "str");
		bool ok = s == "00042|3.14|ff|str";
		char buf[64];
		char *end = buf;
		end += std::snprintf(end, sizeof(buf), "%s", s.c_str());
		std::string s2 = std::format("{:.3f}", 2.5);
		ok = ok && s2 == "2.500";
		report("format", ok, buf);
	}
	{
		bool ok = true;
		std::optional<int> o = 41;
		ok = ok && o.has_value() && *o == 41;
		std::expected<int, int> e = std::unexpected(7);
		bool caught = false;
		try { (void)e.value(); } catch (const std::bad_expected_access<int> &ex) { caught = true; ok = ok && ex.error() == 7 && std::strcmp(ex.what(), "bad access to std::expected") == 0; }
		ok = ok && caught;
		std::string str = "hello";
		std::vector<int> v{3, 1, 2};
		std::sort(v.begin(), v.end());
		ok = ok && str.size() == 5 && v[0] == 1 && v[2] == 3;
		report("expected_containers", ok);
	}
	{
		bool ok = true;
		struct Case { const char *s; std::chars_format fmt; double want; long consumed; int ec; };
		std::vector<Case> cases = {
			{"1.5", std::chars_format::general, 1.5, 3, 0},
			{"-0.125xyz", std::chars_format::general, -0.125, 6, 0},
			{".5", std::chars_format::general, 0.5, 2, 0},
			{"5.", std::chars_format::general, 5.0, 2, 0},
			{"1e", std::chars_format::general, 1.0, 1, 0},
			{"1e+", std::chars_format::general, 1.0, 1, 0},
			{"0x1.8p1", std::chars_format::hex, 0.0, 1, 0},
			{"1.8p1", std::chars_format::hex, 3.0, 5, 0},
			{"-1.8p1", std::chars_format::hex, -3.0, 6, 0},
			{"10", std::chars_format::hex, 16.0, 2, 0},
			{"3.25e2", std::chars_format::fixed, 3.25, 4, 0},
			{"2.5e3!", std::chars_format::scientific, 2500.0, 5, 0},
			{"15e-1", std::chars_format::scientific, 1.5, 5, 0},
			{"+1.5", std::chars_format::general, -999.0, 0, 22},
			{" 1.5", std::chars_format::general, -999.0, 0, 22},
			{"-", std::chars_format::general, -999.0, 0, 22},
			{".", std::chars_format::general, -999.0, 0, 22},
			{"1.5", std::chars_format::scientific, -999.0, 0, 22},
			{"0.1", std::chars_format::general, 0.1, 3, 0},
		};
		for (auto &c : cases) {
			double v = -999.0;
			auto r = std::from_chars(c.s, c.s + std::strlen(c.s), v, c.fmt);
			ok = ok && (int)r.ec == c.ec && (long)(r.ptr - c.s) == c.consumed && v == c.want;
		}
		{
			double v = 0;
			const char *s = "inf";
			auto r = std::from_chars(s, s + 3, v);
			ok = ok && r.ec == std::errc() && std::isinf(v) && r.ptr == s + 3;
			const char *s2 = "-infinity";
			auto r2 = std::from_chars(s2, s2 + 9, v);
			ok = ok && std::signbit(v) && std::isinf(v) && r2.ptr == s2 + 9;
			const char *s3 = "nan(abc)";
			auto r3 = std::from_chars(s3, s3 + 8, v);
			ok = ok && std::isnan(v) && r3.ptr == s3 + 8;
			const char *s4 = "nan(a-b)";
			auto r4 = std::from_chars(s4, s4 + 8, v);
			ok = ok && std::isnan(v) && r4.ptr == s4 + 3;
		}
		{
			double v = 0;
			const char *s = "1e999";
			auto r = std::from_chars(s, s + 5, v);
			ok = ok && r.ec == std::errc::result_out_of_range && std::isinf(v) && r.ptr == s + 5;
			const char *s2 = "1e-999";
			auto r2 = std::from_chars(s2, s2 + 6, v);
			ok = ok && r2.ec == std::errc::result_out_of_range && v == 0.0 && r2.ptr == s2 + 6;
			float fv = 0;
			const char *s3 = "1.5";
			auto r3 = std::from_chars(s3, s3 + 3, fv);
			ok = ok && r3.ec == std::errc() && fv == 1.5f && r3.ptr == s3 + 3;
			const char *s4 = "1e-320";
			auto r4 = std::from_chars(s4, s4 + 6, fv);
			ok = ok && r4.ec == std::errc::result_out_of_range && fv == 0.0f && r4.ptr == s4 + 6;
			const char *s5 = "0.1";
			auto r5 = std::from_chars(s5, s5 + 3, fv);
			ok = ok && r5.ec == std::errc() && fv == 0.1f;
		}
		report("charconv_float", ok);
	}
	printf("C15-DONE fails=%d\n", fails);
	fflush(stdout);
	return fails ? 1 : 0;
}
