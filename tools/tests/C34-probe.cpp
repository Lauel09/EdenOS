// SPDX-License-Identifier: MPL-2.0
// C34: libc++ arm64 export-parity probe. Imports the 11 F1-listed symbols
// directly (eager bind at launch) and exercises each one. Same binary runs on
// the macOS host and in the guest; C34-compare.py diffs the two outputs.
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cxxabi.h>
#include <exception>
#include <expected>
#include <fcntl.h>
#include <iostream>
#include <sys/wait.h>
#include <unistd.h>
#include <unwind.h>

static int fails;
#define CHK(c, n)                                                                                                      \
  do {                                                                                                                 \
    bool _c = (c);                                                                                                     \
    printf("%s=%s\n", n, _c ? "ok" : "BAD");                                                                            \
    if (!_c)                                                                                                           \
      fails++;                                                                                                         \
  } while (0)

// Direct imports of the 11 arm64 symbols F1.md listed as missing.
extern "C" const char c34_zti_void asm("__ZTINSt3__119bad_expected_accessIvEE");
extern "C" const char c34_zts_void asm("__ZTSNSt3__119bad_expected_accessIvEE");
extern "C" const char c34_ztv_void asm("__ZTVNSt3__119bad_expected_accessIvEE");
std::exception_ptr c34_from_native(void*) asm("__ZNSt13exception_ptr31__from_native_exception_pointerEPv");
extern "C" void __cxa_call_terminate(void*) throw();

namespace std {
inline namespace __1 {
FILE* __get_ostream_file(ostream&);
bool __is_posix_terminal(FILE*);
} // namespace __1
} // namespace std

static void check_expected() {
  bool caught = false;
  const char* what = nullptr;
  try {
    std::expected<void, int> e(std::unexpect, 7);
    e.value();
  } catch (const std::bad_expected_access<void>& ex) {
    caught = true;
    what = ex.what();
  }
  CHK(caught, "expected.caught_base");
  printf("expected.what=%s\n", what ? what : "(null)");
  CHK(what && std::strcmp(what, "bad access to std::expected") == 0, "expected.what_matches");
  CHK(&c34_zti_void != nullptr && &c34_zts_void != nullptr && &c34_ztv_void != nullptr, "expected.vtable_rtti_imported");
  CHK(std::strcmp(typeid(std::bad_expected_access<void>).name(), "NSt3__119bad_expected_accessIvEE") == 0,
      "expected.typeid_name");
}

static void check_from_native() {
  bool ok = false;
  int val = 0;
  try {
    throw 42;
  } catch (int) {
    void* prim = __cxxabiv1::__cxa_current_primary_exception();
    std::exception_ptr p = c34_from_native(prim);
    try {
      std::rethrow_exception(p);
    } catch (int i) {
      val = i;
    }
    __cxxabiv1::__cxa_decrement_exception_refcount(prim);
    ok = (prim != nullptr && val == 42);
  }
  CHK(ok, "from_native.retains_primary");
}

static void check_streams() {
  FILE* f = std::__get_ostream_file(std::cout);
  CHK(f == stdout, "ostream_file.is_stdout");
  int agree = 1;
  FILE* streams[3] = {stdout, stderr, fopen("/dev/null", "r")};
  for (FILE* s : streams) {
    if (!s)
      continue;
    bool got = std::__is_posix_terminal(s);
    bool want = isatty(fileno(s));
    if (got != want)
      agree = 0;
  }
  if (streams[2])
    fclose(streams[2]);
  CHK(agree, "posix_terminal.matches_isatty");
}

static void check_from_chars() {
  const char* inputs[] = {"1.5", "-0.25", "1e10", "0x1.8p3", "inf", "nan", "3.4028235e38", "1e-45", "junk", "1.2.3"};
  for (const char* in : inputs) {
    auto d = std::__from_chars_floating_point<double>(in, in + std::strlen(in), std::chars_format::general);
    uint64_t bits;
    std::memcpy(&bits, &d.__value, sizeof bits);
    printf("from_chars.double.%s=%016llx,%td,%d\n", in, (unsigned long long)bits, d.__n, (int)d.__ec);
    auto f = std::__from_chars_floating_point<float>(in, in + std::strlen(in), std::chars_format::general);
    uint32_t fbits;
    std::memcpy(&fbits, &f.__value, sizeof fbits);
    printf("from_chars.float.%s=%08x,%td,%d\n", in, (unsigned)fbits, f.__n, (int)f.__ec);
  }
}

static void check_cxa() {
  void* obj = __cxxabiv1::__cxa_allocate_exception(sizeof(int));
  *(int*)obj = 7;
  void* h = __cxxabiv1::__cxa_init_primary_exception(obj, (std::type_info*)&typeid(int), nullptr);
  CHK(h != nullptr && (char*)h < (char*)obj, "cxa_init.header_before_object");
  __cxxabiv1::__cxa_free_exception(obj);

  void* obj2 = __cxxabiv1::__cxa_allocate_exception(sizeof(int));
  *(int*)obj2 = 9;
  int got = 0;
  try {
    __cxxabiv1::__cxa_throw(obj2, (std::type_info*)&typeid(int), nullptr);
  } catch (int i) {
    got = i;
  }
  CHK(got == 9, "cxa_init.throw_value");

  pid_t pid = fork();
  if (pid == 0) {
    // Fresh macOS process: SIGABRT default. Guest libobjc may install a fatal
    // handler (C32); this check measures libc++abi's terminate->abort path.
    signal(SIGABRT, SIG_DFL);
    int devnull = open("/dev/null", 1);
    dup2(devnull, 2);
    void* o = __cxxabiv1::__cxa_allocate_exception(sizeof(int));
    *(int*)o = 5;
    __cxxabiv1::__cxa_init_primary_exception(o, (std::type_info*)&typeid(int), nullptr);
    _Unwind_Exception* ue = (_Unwind_Exception*)((char*)o - sizeof(_Unwind_Exception));
    __cxa_call_terminate(ue);
    _exit(0);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  printf("cxa_call_terminate.status=%d\n", WIFSIGNALED(status) ? WTERMSIG(status) : 100 + WEXITSTATUS(status));
  CHK(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT, "cxa_call_terminate.aborts");
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  printf("C34-BEGIN\n");
  check_expected();
  check_from_native();
  check_streams();
  check_from_chars();
  check_cxa();
  printf("C34-END fails=%d\n", fails);
  return fails ? 1 : 0;
}
