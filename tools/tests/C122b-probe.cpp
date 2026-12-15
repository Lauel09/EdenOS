// SPDX-License-Identifier: MPL-2.0
// C122b: libc++ runtime breadth probe, part b - complements C122-probe.cpp
// (locale/iostream/filesystem/regex/chrono/string/thread). One deterministic
// binary built with the host SDK, run on the macOS host (golden) and in the
// guest against the ravynOS libc++/libc++abi/libunwind. No addresses, timings,
// thread ids or hash-order output: every line is stable across runs.
#include <algorithm>
#include <any>
#include <array>
#include <atomic>
#include <barrier>
#include <bit>
#include <bitset>
#include <charconv>
#include <chrono>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cxxabi.h>
#include <deque>
#include <exception>
#include <forward_list>
#include <functional>
#include <future>
#include <initializer_list>
#include <iterator>
#include <latch>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <memory_resource>
#include <mutex>
#include <new>
#include <numbers>
#include <numeric>
#include <optional>
#include <queue>
#include <random>
#include <ranges>
#include <ratio>
#include <semaphore>
#include <set>
#include <shared_mutex>
#include <source_location>
#include <span>
#include <stack>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <valarray>
#include <variant>
#include <vector>
#include <unwind.h>

static int fails;
static void chk(const char* name, bool ok) {
  printf("%s=%s\n", name, ok ? "ok" : "BAD");
  if (!ok)
    fails++;
}
static void val(const char* name, long long v) { printf("%s=%lld\n", name, v); }
static void sval(const char* name, const std::string& v) { printf("%s=%s\n", name, v.c_str()); }

// ---------------------------------------------------------------- charconv
static void check_charconv() {
  char buf[128];
  auto tc = [&](auto v, int base = 10) {
    auto r = std::to_chars(buf, buf + sizeof buf, v, base);
    return r.ec == std::errc() ? std::string(buf, r.ptr) : std::string("<err>");
  };
  sval("cc.i42", tc(42));
  sval("cc.i_neg", tc(-7));
  sval("cc.i_hex", tc(255, 16));
  sval("cc.i_oct", tc(8, 8));
  sval("cc.i_bin", tc(5, 2));
  sval("cc.i_b36", tc(1295, 36));
  sval("cc.i_min", tc(std::numeric_limits<long long>::min()));
  int iv = 0;
  const char* s = "12345";
  auto fr = std::from_chars(s, s + 5, iv);
  chk("cc.from_i", fr.ec == std::errc() && iv == 12345 && fr.ptr == s + 5);
  s = "-99xyz";
  fr = std::from_chars(s, s + 6, iv);
  chk("cc.from_i_stop", fr.ec == std::errc() && iv == -99 && fr.ptr == s + 3);
  s = "999999999999999999999999";
  fr = std::from_chars(s, s + 24, iv);
  chk("cc.from_i_range", fr.ec == std::errc::result_out_of_range);
  s = "0xff";
  unsigned uv = 0;
  fr = std::from_chars(s + 2, s + 4, uv, 16);
  chk("cc.from_u_hex", fr.ec == std::errc() && uv == 255);
  s = "+5";
  int pv = 7;
  fr = std::from_chars(s, s + 2, pv);
  val("cc.from_i_plus_ec", (long long)fr.ec);
  val("cc.from_i_plus_v", pv);

  auto tcf = [&](double v, std::chars_format f, int prec) {
    auto r = prec < 0 ? std::to_chars(buf, buf + sizeof buf, v, f)
                      : std::to_chars(buf, buf + sizeof buf, v, f, prec);
    return r.ec == std::errc() ? std::string(buf, r.ptr) : std::string("<err>");
  };
  sval("cc.f_15", tcf(1.5, std::chars_format::general, -1));
  sval("cc.f_01", tcf(0.1, std::chars_format::general, -1));
  sval("cc.f_1e10", tcf(1e10, std::chars_format::general, -1));
  sval("cc.f_1e_10", tcf(1e-10, std::chars_format::general, -1));
  sval("cc.f_fixed2", tcf(3.14159, std::chars_format::fixed, 2));
  sval("cc.f_sci3", tcf(12345.678, std::chars_format::scientific, 3));
  sval("cc.f_hex", tcf(1.0, std::chars_format::hex, 4));
  sval("cc.f_zero", tcf(0.0, std::chars_format::general, -1));
  sval("cc.f_negzero", tcf(-0.0, std::chars_format::fixed, 1));
  double dv = 0;
  s = "2.5";
  auto ffr = std::from_chars(s, s + 3, dv);
  chk("cc.from_f", ffr.ec == std::errc() && dv == 2.5);
  s = "1e400";
  ffr = std::from_chars(s, s + 5, dv);
  chk("cc.from_f_range", ffr.ec == std::errc::result_out_of_range);
  s = "1p3";
  ffr = std::from_chars(s, s + 3, dv, std::chars_format::hex);
  chk("cc.from_f_hex", ffr.ec == std::errc() && dv == 8.0);
  int rt_ok = 0;
  const double vals[] = {0.5, 1.0, 2.0, 1234.5678, 1e-7, 1e300, -42.25};
  for (double v : vals) {
    auto r = std::to_chars(buf, buf + sizeof buf, v);
    double back = 0;
    auto r2 = std::from_chars(buf, r.ptr, back);
    if (r.ec == std::errc() && r2.ec == std::errc() && back == v)
      rt_ok++;
  }
  val("cc.f_roundtrip", rt_ok);
}

// ---------------------------------------------------------------- containers
static void check_containers() {
  std::vector<int> v{3, 1, 4, 1, 5};
  std::sort(v.begin(), v.end());
  chk("vec.sorted", (v == std::vector<int>{1, 1, 3, 4, 5}));
  v.push_back(9);
  chk("vec.back", v.back() == 9 && v.front() == 1);
  std::vector<bool> vb{true, false, true};
  vb.flip();
  chk("vec.bool", vb[1] && !vb[0] && std::count(vb.begin(), vb.end(), true) == 1);
  std::deque<int> dq{2, 3};
  dq.push_front(1);
  dq.push_back(4);
  chk("deque.order", (std::vector<int>(dq.begin(), dq.end()) == std::vector<int>{1, 2, 3, 4}));
  std::list<int> li{3, 1, 2};
  li.sort();
  li.unique();
  li.splice(li.end(), li, li.begin());
  chk("list.sort_splice", (std::vector<int>(li.begin(), li.end()) == std::vector<int>{2, 3, 1}));
  std::forward_list<int> fl{1, 2, 3};
  fl.reverse();
  chk("flist.reverse", std::distance(fl.begin(), fl.end()) == 3 && *fl.begin() == 3);
  std::set<int> st{5, 1, 3, 1};
  chk("set.unique", st.size() == 3 && *st.lower_bound(2) == 3);
  std::multiset<int> mst{1, 1, 2};
  chk("mset.count", mst.count(1) == 2);
  std::map<std::string, int> mp;
  mp["b"] = 2;
  mp["a"] = 1;
  mp.insert({"c", 3});
  chk("map.order", mp.begin()->first == "a" && mp.rbegin()->first == "c");
  chk("map.hint", mp.insert(mp.end(), {"d", 4})->second);
  std::multimap<int, int> mm{{1, 1}, {1, 2}, {2, 3}};
  auto er = mm.equal_range(1);
  chk("mmap.equal_range", std::distance(er.first, er.second) == 2);
  struct H {
    size_t operator()(int x) const { return (size_t)x * 2654435761u; }
  };
  std::unordered_set<int, H> us{1, 2, 3, 4};
  us.reserve(64);
  us.rehash(128);
  chk("uset.rehash", us.size() == 4 && us.bucket_count() >= 128 && us.contains(3));
  std::unordered_map<int, std::string, H> um;
  for (int k = 0; k < 20; k++) um[k] = "v" + std::to_string(k);
  chk("umap.values", um.size() == 20 && um[7] == "v7" && um.at(19) == "v19");
  std::stack<int> stk;
  for (int k : {1, 2, 3}) stk.push(k);
  chk("stack.lifo", stk.top() == 3 && (stk.pop(), stk.top()) == 2);
  std::queue<int> q;
  for (int k : {1, 2, 3}) q.push(k);
  chk("queue.fifo", q.front() == 1 && (q.pop(), q.front()) == 2);
  std::priority_queue<int> pq;
  for (int k : {3, 1, 4, 1, 5}) pq.push(k);
  chk("pqueue.top", pq.top() == 5);
  std::bitset<8> bs(std::string("10101010"));
  chk("bitset.count", bs.count() == 4 && bs.to_string() == "10101010" && bs.to_ulong() == 170);
  bs.flip(0);
  bs.set(7, false);
  chk("bitset.flip", bs.test(0) && !bs[7] && bs.any() && !bs.all());
  std::valarray<int> va{1, 2, 3, 4};
  chk("valarray.sum", va.sum() == 10 && (va * 2).sum() == 20 && va.max() == 4 && va.min() == 1);
  std::valarray<int> sh = va.shift(1);
  chk("valarray.shift", sh[0] == 2 && sh[3] == 0);
  std::array<int, 3> ar{1, 2, 3};
  std::array<int, 3> ar2{1, 2, 4};
  chk("array.compare", ar < ar2 && ar.size() == 3 && ar.front() == 1);
  std::span<int, 3> sp(ar);
  std::span<const int> spd(ar);
  chk("span", sp[1] == 2 && sp.size() == 3 && spd.back() == 3);
  std::initializer_list<int> il{3, 2, 1};
  chk("init_list", std::distance(il.begin(), il.end()) == 3 && *il.begin() == 3);
}

// ---------------------------------------------------------------- memory
static void check_memory() {
  int deleted = 0;
  {
    auto del = [&deleted](int* p) {
      for (int k = 0; k < 3; k++) deleted += p[k];
      delete[] p;
    };
    std::unique_ptr<int[], decltype(del)> up(new int[3]{1, 2, 3}, del);
    chk("mem.unique_array", up[2] == 3);
    up.reset(new int[3]{4, 5, 6});
  }
  chk("mem.unique_deleter", deleted == 21);
  auto sp = std::make_shared<int>(5);
  std::weak_ptr<int> wp = sp;
  chk("mem.shared", sp.use_count() == 1 && wp.use_count() == 1 && !wp.expired());
  auto sp2 = sp;
  chk("mem.shared2", sp.use_count() == 2 && *wp.lock() == 5);
  sp.reset();
  sp2.reset();
  chk("mem.weak_expired", wp.expired() && !wp.lock());
  struct E : std::enable_shared_from_this<E> {
    int v = 9;
  };
  auto e = std::make_shared<E>();
  auto e2 = e->shared_from_this();
  chk("mem.enable_sft", e2.get() == e.get() && e2.use_count() == 2);
  int raw = 3;
  std::shared_ptr<int> alias(e, &raw);
  chk("mem.alias", *alias == 3 && alias.use_count() == 3);
  std::shared_ptr<int> alias2(e, nullptr);
  chk("mem.owner_before", !std::owner_less<>{}(alias, alias2) && !std::owner_less<>{}(alias2, alias));
  std::shared_ptr<void> vp = e;
  chk("mem.void_cast", static_cast<E*>(vp.get()) == e.get());
  alignas(16) unsigned char pool[256];
  std::pmr::monotonic_buffer_resource res(pool, sizeof pool);
  std::pmr::vector<int> pv(&res);
  for (int k = 0; k < 20; k++) pv.push_back(k);
  chk("mem.pmr", pv.size() == 20 && pv[19] == 19 && pv.get_allocator().resource() == &res);
  int cell = 0;
  std::construct_at(&cell, 17);
  chk("mem.construct_at", cell == 17);
  std::destroy_at(&cell);
  chk("mem.align", reinterpret_cast<uintptr_t>(pool) % 16 == 0);
}

// ---------------------------------------------------------------- functional
static int twice(int x) { return 2 * x; }
struct Adder {
  int base;
  int add(int x) const { return base + x; }
};
static void check_functional() {
  int cap = 10;
  std::function<int(int)> f = [cap](int x) { return x + cap; };
  chk("fn.lambda", f(5) == 15);
  auto g = f;
  chk("fn.copy", g(1) == 11);
  auto b = std::bind(twice, std::placeholders::_1);
  chk("fn.bind", b(21) == 42);
  Adder a{7};
  auto mf = std::mem_fn(&Adder::add);
  chk("fn.mem_fn", mf(a, 3) == 10);
  chk("fn.invoke", std::invoke(&Adder::add, a, 4) == 11 && std::invoke(twice, 6) == 12);
  int rr = 1;
  std::reference_wrapper<int> rw = rr;
  rw.get() = 2;
  chk("fn.ref_wrap", rr == 2);
  auto nf = std::not_fn([](int x) { return x > 0; });
  chk("fn.not_fn", nf(-1) && !nf(1));
  std::hash<std::string> hs;
  size_t h1 = hs("abc"), h2 = hs("abc"), h3 = hs("abd");
  chk("fn.hash", h1 == h2 && h1 != h3);
}

// ---------------------------------------------------------------- utilities
static void check_utilities() {
  std::optional<int> o;
  chk("util.opt.empty", !o && o.value_or(7) == 7);
  o = 5;
  chk("util.opt.value", o.has_value() && *o == 5);
  o.reset();
  std::variant<int, std::string> var = std::string("hi");
  chk("util.var.index", var.index() == 1 && std::holds_alternative<std::string>(var));
  chk("util.var.get", std::get<std::string>(var) == "hi" && std::get_if<int>(&var) == nullptr);
  var = 3;
  int visited = std::visit([](auto&& x) -> int { return (int)sizeof(x); }, var);
  chk("util.var.visit", visited == (int)sizeof(int));
  std::any any = 42;
  chk("util.any", any.type() == typeid(int) && std::any_cast<int>(any) == 42 && any.has_value());
  bool any_bad = false;
  try {
    (void)std::any_cast<std::string>(any);
  } catch (const std::bad_any_cast&) {
    any_bad = true;
  }
  chk("util.any.bad", any_bad);
  auto tup = std::make_tuple(1, std::string("x"), 2.5);
  int ti = 0;
  std::string ts;
  double td = 0;
  std::tie(ti, ts, td) = tup;
  chk("util.tuple.tie", ti == 1 && ts == "x" && td == 2.5);
  int applied = std::apply(
      [](int a, const std::string& b, double c) { return a + (int)b.size() + (int)c; }, tup);
  chk("util.tuple.apply", applied == 4);
  int ex = 1;
  int ex2 = std::exchange(ex, 9);
  chk("util.exchange", ex2 == 1 && ex == 9);
  static_assert(std::is_same_v<std::remove_cv_t<const int>, int>);
  static_assert(std::is_integral_v<long>);
  static_assert(std::is_convertible_v<int, double>);
  static_assert(std::is_trivially_copyable_v<int>);
  static_assert(std::rank_v<int[2][3]> == 2 && std::extent_v<int[2][3], 1> == 3);
  static_assert(std::is_invocable_v<decltype(twice), int>);
  chk("util.ratio", std::ratio<2, 4>::num == 1 && std::ratio<2, 4>::den == 2);
  auto seq = []<int... Is>(std::integer_sequence<int, Is...>) { return (Is + ... + 0); };
  chk("util.int_seq", seq(std::make_integer_sequence<int, 4>{}) == 6);
  int a1 = 3, b1 = 8;
  chk("util.gcd_lcm", std::gcd(a1, b1) == 1 && std::lcm(a1, b1) == 24);
  chk("util.midpoint", std::midpoint(2, 8) == 5);
  uint64_t bits = std::bit_cast<uint64_t>(1.0);
  chk("util.bit_cast", bits == 0x3ff0000000000000ULL);
  chk("util.byteswap", std::byteswap((uint32_t)0x11223344) == 0x44332211u);
  std::complex<double> c(3, 4);
  chk("util.complex", std::abs(c) == 5.0 && std::abs(std::arg(std::complex<double>(0, 1)) - std::numbers::pi / 2) < 1e-15);
  chk("util.numbers", std::abs(std::numbers::pi - 3.141592653589793) < 1e-15);
  using namespace std::chrono_literals;
  auto d = 1s + 250ms;
  chk("util.chrono.dur", d.count() == 1250);
  auto secs = std::chrono::duration_cast<std::chrono::seconds>(d);
  chk("util.chrono.cast", secs.count() == 1);
  auto tp = std::chrono::system_clock::now();
  chk("util.chrono.now", tp.time_since_epoch().count() > 0);
  auto t0 = std::chrono::steady_clock::now();
  auto t1 = std::chrono::steady_clock::now();
  chk("util.chrono.steady", t1 >= t0);
  auto floored = std::chrono::floor<std::chrono::seconds>(1250ms);
  chk("util.chrono.floor", floored.count() == 1);
  auto sl = std::source_location::current();
  chk("util.source_loc", sl.line() > 0 && std::string(sl.file_name()).ends_with(".cpp"));
}

// ---------------------------------------------------------------- algorithms
static void check_algorithms() {
  std::vector<int> v{5, 2, 8, 1, 9, 3, 7, 4, 6, 0};
  std::sort(v.begin(), v.end());
  chk("alg.sort", std::is_sorted(v.begin(), v.end()) && v.front() == 0 && v.back() == 9);
  std::vector<int> v2{3, 1, 2, 1, 3};
  std::stable_sort(v2.begin(), v2.end(), [](int a, int b) { return a < b; });
  chk("alg.stable_sort", (v2 == std::vector<int>{1, 1, 2, 3, 3}));
  std::nth_element(v.begin(), v.begin() + 4, v.end());
  chk("alg.nth", v[4] == 4);
  std::partial_sort(v.begin(), v.begin() + 3, v.end());
  chk("alg.partial_sort", v[0] == 0 && v[1] == 1 && v[2] == 2);
  chk("alg.binary_search", std::binary_search(v.begin(), v.end(), 7));
  auto lb = std::lower_bound(v.begin(), v.end(), 5);
  chk("alg.lower_bound", lb != v.end() && *lb == 5);
  auto er = std::equal_range(v.begin(), v.end(), 5);
  chk("alg.equal_range", er.first == lb && std::distance(er.first, er.second) == 1);
  std::vector<int> perm{1, 2, 3};
  std::next_permutation(perm.begin(), perm.end());
  chk("alg.perm", (perm == std::vector<int>{1, 3, 2}));
  auto mm = std::minmax_element(v.begin(), v.end());
  chk("alg.minmax", *mm.first == 0 && *mm.second == 9);
  chk("alg.accumulate", std::accumulate(v.begin(), v.end(), 0) == 45);
  chk("alg.reduce", std::reduce(v.begin(), v.end(), 0) == 45);
  chk("alg.inner_product", std::inner_product(v.begin(), v.begin() + 3, v.begin(), 0) ==
                               v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  std::vector<int> tv{1, 2, 3};
  std::transform(tv.begin(), tv.end(), tv.begin(), [](int x) { return x * x; });
  chk("alg.transform", (tv == std::vector<int>{1, 4, 9}));
  tv.erase(std::remove_if(tv.begin(), tv.end(), [](int x) { return x % 2 == 0; }), tv.end());
  chk("alg.remove_if", (tv == std::vector<int>{1, 9}));
  std::rotate(tv.begin(), tv.begin() + 1, tv.end());
  chk("alg.rotate", tv[0] == 9 && tv[1] == 1);
  std::reverse(tv.begin(), tv.end());
  chk("alg.reverse", tv[0] == 1 && tv[1] == 9);
  std::vector<int> pv{1, 2, 3, 4, 5, 6};
  std::partition(pv.begin(), pv.end(), [](int x) { return x % 2 == 0; });
  chk("alg.partition", std::all_of(pv.begin(), pv.begin() + 3, [](int x) { return x % 2 == 0; }));
  std::vector<int> m1{1, 3, 5}, m2{2, 3, 6}, merged;
  std::merge(m1.begin(), m1.end(), m2.begin(), m2.end(), std::back_inserter(merged));
  chk("alg.merge", (merged == std::vector<int>{1, 2, 3, 3, 5, 6}));
  chk("alg.includes", std::includes(merged.begin(), merged.end(), m1.begin(), m1.end()));
  std::vector<int> un{1, 1, 2, 2, 3};
  un.erase(std::unique(un.begin(), un.end()), un.end());
  chk("alg.unique", un.size() == 3);
  std::vector<int> sh{1, 2, 3, 4, 5};
  std::mt19937 gen(12345);
  std::shuffle(sh.begin(), sh.end(), gen);
  std::sort(sh.begin(), sh.end());
  chk("alg.shuffle_perm", (sh == std::vector<int>{1, 2, 3, 4, 5}));

  std::vector<int> rv{1, 2, 3, 4, 5, 6};
  std::ranges::sort(rv);
  chk("rng.sort", std::ranges::is_sorted(rv));
  auto view = std::views::iota(1, 10) | std::views::filter([](int x) { return x % 2 == 0; }) |
              std::views::transform([](int x) { return x * 10; }) | std::views::take(3);
  std::vector<int> got;
  for (int x : view) got.push_back(x);
  chk("rng.pipeline", (got == std::vector<int>{20, 40, 60}));
  auto rev = std::views::iota(1, 4) | std::views::reverse;
  chk("rng.reverse", *rev.begin() == 3);
  chk("rng.count", std::ranges::count_if(rv, [](int x) { return x > 3; }) == 3);
  auto dropped = std::views::iota(0, 6) | std::views::drop(2);
  chk("rng.drop", *dropped.begin() == 2);
}

// ---------------------------------------------------------------- numerics
static void check_numerics() {
  std::mt19937 mt(5489);
  unsigned m0 = mt(), m1 = mt(), m2 = mt();
  val("num.mt19937", (long long)m0);
  val("num.mt19937_2", (long long)m1);
  val("num.mt19937_3", (long long)m2);
  std::minstd_rand0 mr(1);
  val("num.minstd", (long long)mr());
  std::seed_seq seq{1, 2, 3};
  std::mt19937 seeded(seq);
  chk("num.seed_seq", seeded() != mt());
  std::uniform_int_distribution<int> uid(1, 6);
  std::mt19937 g2(7);
  bool in_range = true;
  int seen[7] = {};
  for (int k = 0; k < 600; k++) {
    int roll = uid(g2);
    if (roll < 1 || roll > 6)
      in_range = false;
    else
      seen[roll]++;
  }
  chk("num.uid_range", in_range && seen[1] > 0 && seen[6] > 0);
  std::normal_distribution<double> nd(0, 1);
  double z = nd(g2);
  chk("num.normal", std::isfinite(z) && std::abs(z) < 20);
  chk("num.gamma", std::tgamma(5.0) == 24.0 && std::lgamma(1.0) == 0.0);
}

// ---------------------------------------------------------------- atomics
static void check_atomics() {
  std::atomic<int> a{10};
  chk("atom.add", a.fetch_add(5) == 10 && a.load() == 15);
  chk("atom.sub", a.fetch_sub(3) == 15 && a.load() == 12);
  chk("atom.exchange", a.exchange(7) == 12 && a.load() == 7);
  int expected = 7;
  bool cas = a.compare_exchange_strong(expected, 8);
  chk("atom.cas", cas && a.load() == 8 && expected == 7);
  expected = 99;
  cas = a.compare_exchange_strong(expected, 1);
  chk("atom.cas_fail", !cas && a.load() == 8 && expected == 8);
  std::atomic<int> b{0};
  int prev = 0;
  bool weak_ok = false;
  do {
    weak_ok = b.compare_exchange_weak(prev, prev + 1);
  } while (!weak_ok);
  chk("atom.cas_weak", b.load() == 1);
  std::atomic<int> mo{0};
  mo.store(1, std::memory_order_relaxed);
  mo.fetch_add(1, std::memory_order_acq_rel);
  chk("atom.orders", mo.load(std::memory_order_acquire) == 2);
  std::atomic_flag flag = ATOMIC_FLAG_INIT;
  bool first = flag.test_and_set();
  bool second = flag.test_and_set();
  flag.clear();
  chk("atom.flag", !first && second && !flag.test_and_set());
}

// ---------------------------------------------------------------- threads
static void check_threads() {
  std::binary_semaphore sem(0);
  int produced = 0;
  std::thread prod([&] {
    produced = 41;
    sem.release();
  });
  sem.acquire();
  prod.join();
  chk("thr.semaphore", produced == 41 && !sem.try_acquire());

  std::latch latch(3);
  std::vector<std::thread> latchers;
  for (int k = 0; k < 3; k++) latchers.emplace_back([&latch] { latch.count_down(); });
  latch.wait();
  for (auto& t : latchers) t.join();
  chk("thr.latch", true);

  int arrived = 0;
  std::barrier bar(2, [&arrived] { arrived++; });
  std::thread bt([&] { bar.arrive_and_wait(); });
  bar.arrive_and_wait();
  bt.join();
  chk("thr.barrier", arrived == 1);

  std::stop_source src;
  std::stop_token tok = src.get_token();
  bool cb = false;
  std::stop_callback scb(tok, [&cb] { cb = true; });
  chk("thr.stop_before", !tok.stop_requested() && !cb);
  src.request_stop();
  chk("thr.stop_after", tok.stop_requested() && cb);

  std::jthread jt([](std::stop_token st) {
    while (!st.stop_requested()) std::this_thread::yield();
  });
  bool joinable = jt.joinable();
  jt.request_stop();
  jt.join();
  chk("thr.jthread", joinable);

  std::recursive_mutex rm;
  rm.lock();
  rm.lock();
  rm.unlock();
  rm.unlock();
  chk("thr.recursive_mutex", true);

  std::shared_mutex sm;
  {
    std::shared_lock<std::shared_mutex> r1(sm);
    std::shared_lock<std::shared_mutex> r2(sm);
    chk("thr.shared_read", true);
  }
  {
    std::unique_lock<std::shared_mutex> w(sm);
    chk("thr.shared_write", true);
  }

  std::atomic<int> init_calls{0};
  auto guarded = [&init_calls] {
    static int v = [&init_calls] {
      init_calls.fetch_add(1);
      return 5;
    }();
    return v;
  };
  std::thread g1(guarded), g2(guarded);
  g1.join();
  g2.join();
  chk("thr.static_guard", guarded() == 5 && init_calls.load() == 1);
}

// ---------------------------------------------------------------- C++ ABI
static void check_abi() {
  {
    int status = 0;
    char* d = abi::__cxa_demangle("_Z3fooi", nullptr, nullptr, &status);
    chk("abi.demangle_simple", status == 0 && d && std::string(d) == "foo(int)");
    std::free(d);
  }
  {
    int status = 0;
    char* d = abi::__cxa_demangle("_ZNSt3__16vectorIiEC1Ev", nullptr, nullptr, &status);
    chk("abi.demangle_template",
        status == 0 && d && std::string(d).find("vector<int>") != std::string::npos);
    std::free(d);
  }
  {
    int status = 0;
    char* d = abi::__cxa_demangle("_Zzzz", nullptr, nullptr, &status);
    chk("abi.demangle_invalid", d == nullptr && status == -2);
  }
  std::exception_ptr ep = std::current_exception();
  chk("abi.exception_ptr_null", !ep);
  try {
    throw std::runtime_error("x");
  } catch (...) {
    ep = std::current_exception();
  }
  int caught = 0;
  try {
    std::rethrow_exception(ep);
  } catch (const std::runtime_error&) {
    caught = 1;
  }
  chk("abi.exception_ptr_rethrow", caught == 1 && ep);
}

// ---------------------------------------------------------------- libunwind
static int bt_frames;
static _Unwind_Reason_Code bt_cb(struct _Unwind_Context* ctx, void*) {
  if (_Unwind_GetIP(ctx)) bt_frames++;
  return _URC_NO_REASON;
}
__attribute__((noinline)) static void bt_deep(int n) {
  if (n > 0) {
    bt_deep(n - 1);
    asm volatile("" ::: "memory");
    return;
  }
  _Unwind_Backtrace(bt_cb, nullptr);
}
static void check_unwind() {
  bt_frames = 0;
  bt_deep(3);
  chk("unw.backtrace_count", bt_frames >= 3);
  void* enclosing = _Unwind_FindEnclosingFunction((void*)&check_unwind);
  chk("unw.enclosing", enclosing != nullptr);
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  printf("C122B-BEGIN\n");
  check_charconv();
  check_containers();
  check_memory();
  check_functional();
  check_utilities();
  check_algorithms();
  check_numerics();
  check_atomics();
  check_threads();
  check_abi();
  check_unwind();
  printf("C122B-END fails=%d\n", fails);
  return fails ? 1 : 0;
}
