/* SPDX-License-Identifier: MPL-2.0 */
/* C30 diagnostic: locate the guest SIGSEGV seen after C30-FUNC fences=ok.
   Each step runs in a child with a fault handler that prints si_addr, pc and
   the pc offset inside the owning image, so one boot identifies the fault. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>

#define COMMPAGE_CPU_CAP 0xFFFFFC020ULL

static const char *step_name;
static uintptr_t img_base;

static void fault(int sig, siginfo_t *si, void *uc) {
    ucontext_t *u = (ucontext_t *)uc;
    uintptr_t pc = (uintptr_t)u->uc_mcontext->__ss.__pc;
    printf("C30D-FAULT step=%s sig=%d addr=%p pc=%p base=%p off=0x%llx\n",
           step_name, sig, si->si_addr, (void *)pc, (void *)img_base,
           (unsigned long long)(pc - img_base));
    fflush(stdout);
    _exit(99);
}

static void child_run(const char *name, void (*fn)(void)) {
    fflush(stdout);
    pid_t p = fork();
    if (p == 0) {
        step_name = name;
        Dl_info di;
        if (dladdr((void *)fn, &di)) img_base = (uintptr_t)di.dli_fbase;
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_sigaction = fault;
        sa.sa_flags = SA_SIGINFO;
        sigaction(SIGSEGV, &sa, NULL);
        sigaction(SIGBUS, &sa, NULL);
        sigaction(SIGILL, &sa, NULL);
        fn();
        _exit(0);
    }
    int st = 0;
    if (p < 0) { printf("C30D-STEP %s child=forkfail\n", name); return; }
    waitpid(p, &st, 0);
    if (WIFEXITED(st)) {
        printf("C30D-STEP %s child_rc=%d\n", name, WEXITSTATUS(st));
    } else if (WIFSIGNALED(st)) {
        printf("C30D-STEP %s child_sig=%d\n", name, WTERMSIG(st));
    } else {
        printf("C30D-STEP %s child_status=0x%x\n", name, st);
    }
    fflush(stdout);
}

static void do_commpage(void) {
    volatile uint32_t v = *(volatile uint32_t *)COMMPAGE_CPU_CAP;
    printf("C30D-COMMPAGE value=0x%x\n", v);
}

static void do_icinvalidate(void) {
    char buf[64];
    memset(buf, 0, sizeof buf);
    void (*fn)(void *, size_t) = (void (*)(void *, size_t))dlsym(RTLD_DEFAULT, "sys_icache_invalidate");
    if (!fn) { printf("C30D-ICINV nosym\n"); return; }
    Dl_info di;
    if (dladdr((void *)fn, &di)) img_base = (uintptr_t)di.dli_fbase;
    fn(buf, sizeof buf);
}

static void do_icdirect(void) {
    char buf[64];
    uintptr_t a = (uintptr_t)buf & ~(uintptr_t)63;
    uintptr_t e = ((uintptr_t)buf + sizeof buf + 63) & ~(uintptr_t)63;
    __asm__ volatile("dsb ish" ::: "memory");
    for (; a < e; a += 64) __asm__ volatile("ic ivau, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb ish\n\tisb" ::: "memory");
}

extern void g_clear_cache(void *, void *) __asm("___clear_cache");
static void do_clearcache(void) {
    char buf[64];
    memset(buf, 0, sizeof buf);
    g_clear_cache(buf, buf + sizeof buf);
}

int main(void) {
    printf("C30D-BEGIN\n");
    mach_vm_address_t addr = 0xFFFFFC000ULL, size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t obj = MACH_PORT_NULL;
    kern_return_t kr = mach_vm_region(mach_task_self(), &addr, &size, VM_REGION_BASIC_INFO_64,
                                     (vm_region_info_t)&info, &count, &obj);
    printf("C30D-REGION kr=%d addr=0x%llx size=0x%llx prot=%d maxprot=%d\n", kr,
           (unsigned long long)addr, (unsigned long long)size, info.protection, info.max_protection);
    child_run("commpage", do_commpage);
    child_run("icinvalidate", do_icinvalidate);
    child_run("icdirect", do_icdirect);
    child_run("clearcache", do_clearcache);
    printf("C30D-DONE\n");
    return 0;
}
