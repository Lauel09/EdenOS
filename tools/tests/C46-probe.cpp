// SPDX-License-Identifier: MPL-2.0
// C46: libc++/libc++abi/libunwind runtime-parity probe. One deterministic
// (<2s) binary built with the host SDK, run on the macOS host and in the
// guest; C46-compare.py classifies the outputs. No addresses, timings or
// hash-order output: every line is stable across runs.
#include <atomic>
#include <cerrno>
#include <charconv>
#include <condition_variable>
#include <csetjmp>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cxxabi.h>
#include <exception>
#include <fcntl.h>
#include <future>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <typeinfo>
#include <unordered_map>
#include <unistd.h>
#include <unwind.h>
#include <vector>

static int fails;
static void chk(const char* name, bool ok) {
  printf("%s=%s\n", name, ok ? "ok" : "BAD");
  if (!ok)
    fails++;
}
static void val(const char* name, long long v) { printf("%s=%lld\n", name, v); }

// ---------------------------------------------------------------- exceptions
struct MyErr : std::runtime_error {
  explicit MyErr(int c) : std::runtime_error("myerr"), code(c) {}
  int code;
};

__attribute__((noinline)) static void frame3(int depth) {
  if (depth > 0)
    frame3(depth - 1);
  else
    throw MyErr(5);
}
__attribute__((noinline)) static void frame2() {
  volatile int pad = 1;
  frame3(3);
  (void)pad;
}
__attribute__((noinline)) static void frame1() { frame2(); }

static void check_exceptions() {
  bool caught = false;
  int code = 0;
  try {
    frame1();
  } catch (const MyErr& e) {
    caught = true;
    code = e.code;
  }
  chk("exc.across_frames", caught && code == 5);

  caught = false;
  code = 0;
  try {
    try {
      frame1();
    } catch (const MyErr& e) {
      throw; // rethrow preserves the exception object
    }
  } catch (const std::runtime_error& e) {
    caught = true;
    code = std::strcmp(e.what(), "myerr") == 0;
  }
  chk("exc.rethrow_base", caught && code);

  caught = false;
  try {
    try {
      throw 11;
    } catch (...) {
      throw std::logic_error("from_catch");
    }
  } catch (const std::logic_error& e) {
    caught = std::strcmp(e.what(), "from_catch") == 0;
  }
  chk("exc.throw_in_catch", caught);

  std::exception_ptr p;
  try {
    throw 42;
  } catch (...) {
    p = std::current_exception();
  }
  int v = 0;
  try {
    std::rethrow_exception(p);
  } catch (int i) {
    v = i;
  }
  chk("exc.exception_ptr", v == 42);

  int nested_inner = 0;
  try {
    try {
      throw std::runtime_error("inner");
    } catch (...) {
      std::throw_with_nested(std::logic_error("outer"));
    }
  } catch (const std::logic_error& e) {
    try {
      std::rethrow_if_nested(e);
    } catch (const std::runtime_error& in) {
      nested_inner = std::strcmp(in.what(), "inner") == 0 ? 1 : -1;
    }
  }
  val("exc.nested_inner", nested_inner);
  chk("exc.nested", nested_inner == 1);

  struct Uncaught {
    int* seen;
    ~Uncaught() { *seen = std::uncaught_exceptions(); }
  };
  int seen = -1;
  try {
    Uncaught u{&seen};
    throw 1;
  } catch (int) {
  }
  val("exc.uncaught_in_dtor", seen);
  val("exc.uncaught_outside", std::uncaught_exceptions());

  std::optional<int> opt_caught;
  try {
    throw 7;
  } catch (...) {
    std::exception_ptr e = std::current_exception();
    try {
      std::rethrow_exception(e);
    } catch (int i) {
      opt_caught = i;
    }
  }
  chk("exc.catch_all_then_rethrow", opt_caught.has_value() && *opt_caught == 7);
}

// --------------------------------------------------------------- RTTI/dyncast
struct VB {
  virtual ~VB() = default;
  virtual int b() const { return 1; }
};
struct VLeft : virtual VB {
  int b() const override { return 2; }
};
struct VRight : virtual VB {
  int b() const override { return 3; }
};
struct VBoth : VLeft, VRight {
  int b() const override { return 4; }
};

static void check_rtti() {
  VBoth both;
  VB* base = &both;
  VLeft* left = dynamic_cast<VLeft*>(base);
  VRight* right = dynamic_cast<VRight*>(base);
  VBoth* full = dynamic_cast<VBoth*>(base);
  chk("rtti.dyn_up", base != nullptr);
  chk("rtti.dyn_cross_left", left != nullptr);
  chk("rtti.dyn_cross_right", right != nullptr);
  chk("rtti.dyn_down", full == &both);
  chk("rtti.dyn_void", dynamic_cast<void*>(left) == dynamic_cast<void*>(right));

  VB plain;
  chk("rtti.dyn_fail_ptr", dynamic_cast<VLeft*>(&plain) == nullptr);
  bool bad_cast = false;
  try {
    (void)dynamic_cast<VLeft&>(plain);
  } catch (const std::bad_cast&) {
    bad_cast = true;
  }
  chk("rtti.bad_cast_ref", bad_cast);

  chk("rtti.typeid_equal", typeid(both) == typeid(VBoth));
  chk("rtti.typeid_int", std::strcmp(typeid(int).name(), "i") == 0);
  chk("rtti.typeid_mytype", std::strcmp(typeid(MyErr).name(), "5MyErr") == 0);
}

// ---------------------------------------------------------------- terminate
static long wait_status(pid_t pid) {
  int st = 0;
  waitpid(pid, &st, 0);
  if (WIFSIGNALED(st))
    return WTERMSIG(st);
  if (WIFEXITED(st))
    return 100 + WEXITSTATUS(st);
  return -1;
}

static void silence_stderr() {
  int fd = open("/dev/null", O_WRONLY);
  if (fd >= 0) {
    dup2(fd, 2);
    close(fd);
  }
  signal(SIGABRT, SIG_DFL);
}

static void terminate_handler_marker() {
  fputs("terminate.handler_marker\n", stdout);
  fflush(stdout);
  _exit(42);
}

static void check_terminate() {
  std::terminate_handler old = std::set_terminate(terminate_handler_marker);
  chk("terminate.get", std::get_terminate() == terminate_handler_marker);
  pid_t pid = fork();
  if (pid == 0) {
    std::terminate();
    _exit(0);
  }
  long st = wait_status(pid);
  val("terminate.direct_status", st);
  chk("terminate.direct", st == 142);

  pid = fork();
  if (pid == 0) {
    silence_stderr();
    std::set_terminate(old);
    []() noexcept { throw 3; }();
    _exit(0);
  }
  st = wait_status(pid);
  val("terminate.noexcept_status", st);
  chk("terminate.noexcept_aborts", st == SIGABRT);

  pid = fork();
  if (pid == 0) {
    silence_stderr();
    std::set_terminate(old);
    throw 4;
  }
  st = wait_status(pid);
  val("terminate.uncaught_status", st);
  chk("terminate.uncaught_aborts", st == SIGABRT);

  std::set_terminate(old);
  chk("terminate.restore", std::get_terminate() == old);

  struct ThrowInDtor {
    ~ThrowInDtor() noexcept(false) { throw 1; }
  };
  pid = fork();
  if (pid == 0) {
    silence_stderr();
    std::set_terminate(old);
    try {
      ThrowInDtor d;
      throw 2;
    } catch (...) {
      _exit(0);
    }
    _exit(0);
  }
  st = wait_status(pid);
  val("terminate.dtor_throw_status", st);
  chk("terminate.dtor_throw_aborts", st == SIGABRT);
}

// ------------------------------------------------------------ foreign unwind
struct ForeignCleanup {
  int* ran;
  ~ForeignCleanup() { *ran = std::uncaught_exceptions(); }
};
static int foreign_cleanup_count;
static void foreign_cleanup(_Unwind_Reason_Code, _Unwind_Exception* exc) {
  foreign_cleanup_count++;
  delete[] reinterpret_cast<char*>(exc);
}
__attribute__((noinline)) static void raise_foreign(int* dtor_seen) {
  size_t sz = sizeof(_Unwind_Exception) + 64;
  char* mem = new char[sz]();
  _Unwind_Exception* ue = reinterpret_cast<_Unwind_Exception*>(mem);
  ue->exception_class = 0x466F726569676E21ULL; // not GNUCC++
  ue->exception_cleanup = foreign_cleanup;
  ForeignCleanup guard{dtor_seen};
  _Unwind_RaiseException(ue);
  // not reached: no handler would mean _URC_END_OF_STACK
  *dtor_seen = -99;
  delete[] mem;
}

static void check_foreign() {
  int dtor_seen = -1;
  bool caught = false;
  pid_t pid = fork();
  if (pid == 0) {
    try {
      raise_foreign(&dtor_seen);
    } catch (...) {
      caught = true;
    }
    printf("foreign.dtor_uncaught=%d\n", dtor_seen);
    printf("foreign.caught=%s\n", caught ? "ok" : "BAD");
    printf("foreign.cleanup_calls=%d\n", foreign_cleanup_count);
    fflush(stdout);
    _exit(caught && dtor_seen >= 0 && foreign_cleanup_count == 1 ? 0 : 1);
  }
  long st = wait_status(pid);
  val("foreign.child_status", st - 100);
  chk("foreign.child", st == 100);
}

// ------------------------------------------------------------- personality
extern "C" _Unwind_Reason_Code __gxx_personality_v0(int, _Unwind_Action, uint64_t, _Unwind_Exception*, _Unwind_Context*);
extern "C" int unw_resume_with_frames_walked(void*, unsigned);
extern "C" int __unw_is_pointer_auth_enabled(void);

struct BtState {
  int frames;
  int cfa_monotonic;
  uintptr_t last_cfa;
  void* enclosing;
  int found_self;
  void* self;
};

static _Unwind_Reason_Code bt_cb(_Unwind_Context* ctx, void* arg) {
  BtState* st = static_cast<BtState*>(arg);
  uintptr_t cfa = _Unwind_GetCFA(ctx);
  if (st->frames > 0 && cfa <= st->last_cfa)
    st->cfa_monotonic = 0;
  st->last_cfa = cfa;
  uintptr_t ip = _Unwind_GetIP(ctx);
  if (ip) {
    st->frames++;
    if (st->frames == 1)
      st->enclosing = _Unwind_FindEnclosingFunction(reinterpret_cast<void*>(ip));
    if (_Unwind_FindEnclosingFunction(reinterpret_cast<void*>(ip)) == st->self)
      st->found_self = 1;
  }
  return _URC_NO_REASON;
}

__attribute__((noinline)) static int walk_backtrace() {
  BtState st{0, 1, 0, nullptr, 0, reinterpret_cast<void*>(&walk_backtrace)};
  _Unwind_Backtrace(bt_cb, &st);
  printf("unwind.frames_ge2=%s\n", st.frames >= 2 ? "ok" : "BAD");
  printf("unwind.cfa_monotonic=%s\n", st.cfa_monotonic ? "ok" : "BAD");
  printf("unwind.enclosing=%s\n", st.enclosing ? "ok" : "BAD");
  printf("unwind.found_self=%s\n", st.found_self ? "ok" : "BAD");
  return st.frames >= 2 && st.cfa_monotonic && st.enclosing != nullptr && st.found_self;
}

static void check_unwind() {
  chk("unwind.backtrace", walk_backtrace() != 0);
  chk("unwind.personality_present", reinterpret_cast<void*>(&__gxx_personality_v0) != nullptr);
  chk("unwind.resume_walked_present", reinterpret_cast<void*>(&unw_resume_with_frames_walked) != nullptr);
  val("unwind.ptr_auth", __unw_is_pointer_auth_enabled());
  chk("unwind.ptr_auth_arm64", __unw_is_pointer_auth_enabled() == 0);
}

// --------------------------------------------------------------- __cxa glue
static int atexit_order[3];
static int atexit_n;
static void atexit_record(int tag) {
  atexit_order[atexit_n++] = tag;
  printf("atexit.handler_%d\n", tag);
  fflush(stdout);
}
static void atexit_h1() { atexit_record(1); }
static void atexit_h2() { atexit_record(2); }
static void atexit_h3() { atexit_record(3); }
static void atexit_summary() {
  printf("atexit.summary_n=%d\n", atexit_n);
  fflush(stdout);
}

static int guarded_calls;
static int guarded() {
  static int v = [] {
    guarded_calls++;
    return 17;
  }();
  return v;
}

static void check_cxa() {
  int status = -1;
  char* dem = abi::__cxa_demangle("_Z3fooi", nullptr, nullptr, &status);
  printf("cxa.demangle=%s\n", dem ? dem : "(null)");
  val("cxa.demangle_status", status);
  chk("cxa.demangle", dem && std::strcmp(dem, "foo(int)") == 0 && status == 0);
  std::free(dem);

  chk("cxa.guard", guarded() == 17 && guarded() == 17 && guarded_calls == 1);

  pid_t pid = fork();
  if (pid == 0) {
    atexit(atexit_summary);
    atexit(atexit_h1);
    atexit(atexit_h2);
    atexit(atexit_h3);
    exit(0);
  }
  long st = wait_status(pid);
  val("cxa.atexit_status", st - 100);
  chk("cxa.atexit_clean_exit", st == 100);

  try {
    throw std::runtime_error("t");
  } catch (...) {
    const std::type_info* ti = abi::__cxa_current_exception_type();
    chk("cxa.current_type", ti != nullptr && *ti == typeid(std::runtime_error));
    val("cxa.uncaught", abi::__cxa_uncaught_exceptions());
  }
}

// ----------------------------------------------------------- new / delete
static int new_handler_calls;
static void my_new_handler() {
  new_handler_calls++;
  throw std::bad_alloc();
}

struct SizedDelete {
  static int count;
  int x = 0;
  void operator delete(void* p, size_t n) noexcept {
    count += (n == sizeof(SizedDelete)) ? 1 : 100;
    ::operator delete(p);
  }
};
int SizedDelete::count = 0;

static void check_new_delete() {
  int* p = new int(3);
  chk("new.basic", p != nullptr && *p == 3);
  delete p;

  int* arr = new int[4]{1, 2, 3, 4};
  chk("new.array", arr[0] == 1 && arr[3] == 4);
  delete[] arr;

  int* nt = new (std::nothrow) int(5);
  chk("new.nothrow", nt != nullptr && *nt == 5);
  delete nt;

  struct alignas(64) A {
    char c;
  };
  A* a = new A;
  chk("new.aligned", (reinterpret_cast<uintptr_t>(a) % 64) == 0);
  delete a;

  SizedDelete* sd = new SizedDelete;
  delete sd;
  val("new.sized_delete", SizedDelete::count);
  chk("new.sized_delete_ok", SizedDelete::count == 1);

  std::new_handler old = std::set_new_handler(my_new_handler);
  bool bad_alloc = false;
  try {
    (void)::operator new(SIZE_MAX);
  } catch (const std::bad_alloc&) {
    bad_alloc = true;
  }
  std::set_new_handler(old);
  chk("new.bad_alloc", bad_alloc);
  chk("new.handler_called", new_handler_calls >= 1);

  bool nothrow_null = false;
  {
    void* q = ::operator new(SIZE_MAX, std::nothrow);
    nothrow_null = (q == nullptr);
    ::operator delete(q);
  }
  chk("new.nothrow_oom_null", nothrow_null);
}

// -------------------------------------------------------------- containers
static void check_containers() {
  std::string s = "short";
  chk("str.short", s.size() == 5 && s == "short");
  std::string l(100, 'x');
  l[0] = 'a';
  l[99] = 'z';
  chk("str.long", l.size() == 100 && l.front() == 'a' && l.back() == 'z');
  chk("str.find", l.find("xxx") == 1 && s.find('o') == 2 && s.find('q') == std::string::npos);
  chk("str.substr", l.substr(1, 3) == "xxx");
  chk("str.compare", std::string("abc").compare("abd") < 0);

  std::vector<int> v;
  for (int i = 1; i <= 10; i++)
    v.push_back(i);
  int sum = 0;
  for (int i : v)
    sum += i;
  chk("vec.values", sum == 55 && v.size() == 10 && v.capacity() >= v.size());
  v.reserve(100);
  chk("vec.reserve", v.capacity() >= 100 && v[9] == 10);
  v.erase(v.begin(), v.begin() + 5);
  chk("vec.erase", v.size() == 5 && v.front() == 6);

  std::map<int, std::string> m{{3, "c"}, {1, "a"}, {2, "b"}};
  std::string order;
  for (auto& kv : m)
    order += kv.second;
  chk("map.sorted", order == "abc" && m.size() == 3 && m.at(2) == "b");
  m.erase(2);
  chk("map.erase", m.size() == 2 && m.count(2) == 0);

  std::unordered_map<int, int> um{{1, 10}, {2, 20}, {3, 30}};
  int usum = 0;
  for (int k = 1; k <= 3; k++)
    usum += um[k];
  chk("umap.values", usum == 60 && um.size() == 3 && um.find(2) != um.end());
  um.erase(2);
  chk("umap.erase", um.size() == 2 && um.find(2) == um.end());
}

// ---------------------------------------------------------------- iostream
static void check_iostream() {
  std::ostringstream oss;
  std::streambuf* old = std::cout.rdbuf(oss.rdbuf());
  std::cout << 42 << ' ' << std::hex << 255 << std::dec << ' ' << std::boolalpha << true << ' '
            << std::setw(5) << std::setfill('0') << 7 << ' ' << std::fixed << std::setprecision(2) << 3.14159;
  std::cout.rdbuf(old);
  printf("io.cout=%s\n", oss.str().c_str());
  chk("io.cout_ok", oss.str() == "42 ff true 00007 3.14");

  std::istringstream iss("12 34.5 word");
  int a = 0;
  double d = 0;
  std::string w;
  iss >> a >> d >> w;
  chk("io.cin", a == 12 && d == 34.5 && w == "word");

  std::stringstream ss;
  ss << "x=" << 9;
  chk("io.stringstream", ss.str() == "x=9");
}

// -------------------------------------------------------------- ranges/CPO
struct Range {
  int a[3] = {1, 2, 3};
  int* begin() { return a; }
  int* end() { return a + 3; }
  size_t size() const { return 3; }
};

static void check_ranges() {
  int sum = 0;
  for (int x : Range{})
    sum += x;
  chk("ranges.member_begin_end", sum == 6);
  chk("ranges.size", std::ranges::size(Range{}) == 3);
  std::vector<int> v{1, 2, 3};
  int tsum = 0;
  for (int x : v | std::views::transform([](int i) { return i * 10; }))
    tsum += x;
  chk("ranges.views_transform", tsum == 60);
  chk("ranges.begin", &*std::ranges::begin(v) == v.data());
}

// ------------------------------------------------------------------ thread
static void check_thread() {
  std::atomic<int> counter{0};
  std::thread t([&] {
    for (int i = 0; i < 1000; i++)
      counter.fetch_add(1, std::memory_order_relaxed);
  });
  t.join();
  chk("thread.atomic", counter.load() == 1000);

  std::mutex mu;
  std::condition_variable cv;
  bool ready = false;
  int observed = 0;
  std::thread w([&] {
    std::unique_lock<std::mutex> lk(mu);
    cv.wait(lk, [&] { return ready; });
    observed = 7;
  });
  {
    std::lock_guard<std::mutex> lk(mu);
    ready = true;
  }
  cv.notify_one();
  w.join();
  chk("thread.cv", observed == 7);

  static int once_calls;
  static std::once_flag once;
  std::thread o1([] { std::call_once(once, [] { once_calls++; }); });
  std::thread o2([] { std::call_once(once, [] { once_calls++; }); });
  o1.join();
  o2.join();
  chk("thread.call_once", once_calls == 1);

  thread_local int tl = 0;
  std::atomic<int> tl_sum{0};
  std::thread ta([&] { tl = 1; tl_sum += tl; });
  std::thread tb([&] { tl = 2; tl_sum += tl; });
  ta.join();
  tb.join();
  chk("thread.thread_local", tl_sum.load() == 3 && tl == 0);

  std::promise<int> prom;
  std::future<int> fut = prom.get_future();
  std::thread tp([&] { prom.set_value(21); });
  int pv = fut.get();
  tp.join();
  chk("thread.promise", pv == 21);

  std::promise<int> perr;
  std::future<int> ferr = perr.get_future();
  std::thread te([&] { perr.set_exception(std::make_exception_ptr(std::runtime_error("fut"))); });
  bool fut_throw = false;
  try {
    (void)ferr.get();
  } catch (const std::runtime_error& e) {
    fut_throw = std::strcmp(e.what(), "fut") == 0;
  }
  te.join();
  chk("thread.future_exception", fut_throw);

  auto af = std::async(std::launch::async, [] { return 6 * 7; });
  chk("thread.async", af.get() == 42);
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  printf("C46-BEGIN\n");
  check_exceptions();
  check_rtti();
  check_terminate();
  check_foreign();
  check_unwind();
  check_cxa();
  check_new_delete();
  check_containers();
  check_iostream();
  check_ranges();
  check_thread();
  printf("C46-END fails=%d\n", fails);
  return fails ? 1 : 0;
}
