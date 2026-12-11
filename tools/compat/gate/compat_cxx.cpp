// compat_cxx -- A15 host-SDK-built C++ CLI for the arm64 compatibility gate.
//
// Exercises libc++: iostream, std::string, containers, exceptions,
// std::sort, std::unique_ptr, stringstream. Built with the host SDK.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/ucontext.h>
#include <unistd.h>
#include <dlfcn.h>
#include <signal.h>

// Constructors with priority 101 run before C++ static constructors such as
// std::ios_base::Init, so a crash during iostream initialisation is caught
// and its stack is recorded.
static void cxx_crash(int sig, siginfo_t *info, void *ctx)
{
    ucontext_t *uc = (ucontext_t *)ctx;
    Dl_info di;
    uintptr_t pc = 0, lr = 0, fp = 0;
#if defined(__arm64__)
    _STRUCT_MCONTEXT *mc = uc->uc_mcontext;
    if (mc) {
        pc = (uintptr_t)mc->__ss.__pc;
        lr = (uintptr_t)mc->__ss.__lr;
        fp = (uintptr_t)mc->__ss.__fp;
    }
#else
    pc = (uintptr_t)uc->uc_mcontext->__ss.__rip;
    lr = (uintptr_t)uc->uc_mcontext->__ss.__rbp;
    fp = (uintptr_t)uc->uc_mcontext->__ss.__rsp;
#endif
    if (dladdr((void *)pc, &di) && di.dli_fbase)
        dprintf(2, "A15-CXX-SIG sig=%d addr=%p pc=%s+0x%lx lr=0x%lx\n", sig,
                info ? info->si_addr : NULL,
                di.dli_fname ? di.dli_fname : "?",
                pc - (uintptr_t)di.dli_fbase, (unsigned long)lr);
    else
        dprintf(2, "A15-CXX-SIG sig=%d addr=%p pc=0x%lx\n", sig,
                info ? info->si_addr : NULL, (unsigned long)pc);
    for (int i = 0; i < 12 && fp; i++) {
        uintptr_t next = ((uintptr_t *)fp)[0];
        uintptr_t ret = ((uintptr_t *)fp)[1];
        if (!next || next <= fp || next - fp > (1 << 20))
            break;
        if (dladdr((void *)ret, &di) && di.dli_fbase)
            dprintf(2, "A15-CXX-FRAME %d %s+0x%lx\n", i,
                    di.dli_fname ? di.dli_fname : "?",
                    ret - (uintptr_t)di.dli_fbase);
        else
            dprintf(2, "A15-CXX-FRAME %d 0x%lx\n", i, (unsigned long)ret);
        fp = next;
    }
    _exit(139);
}

__attribute__((constructor(101))) static void cxx_early(void)
{
    struct sigaction sa;
    setvbuf(stdout, NULL, _IONBF, 0);
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = cxx_crash;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    static const char m[] = "A15-CXX-EARLY-OK\n";
    (void)!write(2, m, sizeof m - 1);
}

static void mark(const char *s)
{
    dprintf(2, "A15-CXX-STAGE %s\n", s);
}

static int fail(const char *what)
{
    std::printf("A15-CXX-%s-FAIL\n", what);
    return 1;
}

struct Item {
    int key;
    std::string name;
    bool operator<(const Item &o) const { return key < o.key; }
};

int main()
{
    mark("main-enter");
    std::printf("A15-CXX-START\n");
    std::cout << "A15-CXX-STREAM-OK" << std::endl;

    std::string s = "eden";
    s += "-";
    s.append("cxx");
    if (s != "eden-cxx" || s.size() != 8)
        return fail("STRING");
    std::printf("A15-CXX-STRING-OK\n");

    std::vector<int> v = {5, 3, 9, 1, 7};
    std::sort(v.begin(), v.end());
    if (v.front() != 1 || v.back() != 9 || v.size() != 5)
        return fail("VECTOR");
    std::printf("A15-CXX-VECTOR-OK\n");

    std::map<std::string, int> m;
    m["one"] = 1;
    m["two"] = 2;
    if (m.size() != 2 || m["two"] != 2 || m.find("one") == m.end())
        return fail("MAP");
    std::printf("A15-CXX-MAP-OK\n");

    auto item = std::unique_ptr<Item>(new Item{7, "seven"});
    if (item->name != "seven" || item->key != 7)
        return fail("PTR");
    std::printf("A15-CXX-PTR-OK\n");

    std::ostringstream os;
    os << "value=" << item->key;
    if (os.str() != "value=7")
        return fail("SSTREAM");
    std::printf("A15-CXX-SSTREAM-OK\n");

    int caught = 0;
    try {
        throw std::runtime_error("boom");
    } catch (const std::exception &e) {
        caught = std::strcmp(e.what(), "boom") == 0 ? 1 : -1;
    }
    if (caught != 1)
        return fail("EXCEPTION");
    std::printf("A15-CXX-EXCEPTION-OK\n");

    std::printf("A15-CXX-OK\n");
    return 0;
}
