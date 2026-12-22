#include "C15-helper.h"
#include <atomic>
#include <format>
#include <string>
#include <thread>
#include <vector>
C15Base::~C15Base() = default;
int C15Base::value() const { return 10; }
int C15Derived::value() const { return 20; }
const char *C15Error::what() const noexcept { return "c15-helper-error"; }
extern "C" int c15_helper_throw_int() { throw 77; }
extern "C" int c15_helper_throw_string() { throw std::string("helper-string"); }
extern "C" int c15_helper_throw_derived_error() { throw C15DerivedError(991); }
extern "C" int c15_helper_call_cb(int (*cb)()) {
	try { return cb(); } catch (int v) { return v; } catch (...) { return -1; }
}
extern "C" int c15_helper_call_cb_error(int (*cb)()) {
	try { return cb(); } catch (const C15DerivedError &e) { return e.code; } catch (...) { return -1; }
}
extern "C" void *c15_helper_new_derived() { return new C15Derived(); }
extern "C" int c15_helper_typeid_int_double_equal() { return typeid(int) == typeid(double) ? 1 : 0; }
extern "C" const char *c15_helper_typeid_derived_name() { return typeid(C15Derived).name(); }
namespace {
std::atomic<int> tl_dtor_count{0};
struct TLTrack {
	~TLTrack() { tl_dtor_count.fetch_add(1); }
	void touch() {}
};
thread_local TLTrack helper_tl;
std::atomic<int> static_init_count{0};
int helper_static_value() {
	static int v = [] { static_init_count.fetch_add(1); return 42; }();
	return v;
}
}
extern "C" int c15_helper_thread_local_count() {
	int before = tl_dtor_count.load();
	std::thread t([] { helper_tl.touch(); });
	t.join();
	return tl_dtor_count.load() - before;
}
extern "C" int c15_helper_static_count() {
	std::vector<std::thread> ts;
	for (int i = 0; i < 8; i++) ts.emplace_back([] { (void)helper_static_value(); });
	for (auto &t : ts) t.join();
	return static_init_count.load() * 100 + helper_static_value();
}
extern "C" int c15_helper_format_len() {
	std::string s = std::format("{}-{}", 123, "helper");
	return (int)s.size();
}
