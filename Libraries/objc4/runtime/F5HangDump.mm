/*
 * F5HangDump.mm -- guest-only hang diagnostic for the F5 CF-bridging hang.
 *
 * When /etc/f5trace.cfg exists, a watchdog thread dumps every thread's stack
 * (Mach thread state, frame-pointer walk, dladdr symbolication) to the
 * console after 45s, then twice more.  It does not need the ObjC runtime, so
 * it still reports when a process deadlocks inside +initialize or CF.
 *
 * Temporary instrumentation: remove it with the other F5 diagnostics.
 */

#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <mach/mach.h>
#if __arm64__
#include <mach/arm/thread_status.h>
#elif __x86_64__
#include <mach/i386/thread_status.h>
#endif

static int f5_console_fd = -1;

static void f5_out(const char *s, size_t len) {
    if (f5_console_fd < 0) return;
    (void)!write(f5_console_fd, s, len);
}

static void f5_printf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) f5_out(buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1);
}

static void f5_sym(const char *tag, uintptr_t addr) {
    Dl_info info;
    if (addr < 0x1000) return;
    if (dladdr((void *)addr, &info) && info.dli_fname) {
        f5_printf("  %s %p %s %s+%lx\n", tag, (void *)addr, info.dli_fname,
                  info.dli_sname ? info.dli_sname : "?",
                  (unsigned long)(addr - (uintptr_t)info.dli_saddr));
    } else {
        f5_printf("  %s %p\n", tag, (void *)addr);
    }
}

#if __arm64__
static void f5_dump_thread(thread_t th, int idx) {
    arm_thread_state64_t st;
    mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;
    if (thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&st, &cnt) != KERN_SUCCESS)
        return;
    uintptr_t pc = (uintptr_t)arm_thread_state64_get_pc(st);
    uintptr_t fp = (uintptr_t)arm_thread_state64_get_fp(st);
    uintptr_t lr = (uintptr_t)arm_thread_state64_get_lr(st);
    pc &= 0x0000000fffffffffULL;
    lr &= 0x0000000fffffffffULL;
    f5_printf("F5STACK th%d pc=%p lr=%p fp=%p\n", idx, (void *)pc, (void *)lr, (void *)fp);
    f5_sym("#0", pc);
    f5_sym("#1", lr);
    for (int i = 2; i < 40 && fp >= 0x1000 && (fp & 7) == 0; i++) {
        uintptr_t ret = ((uintptr_t *)fp)[1];
        uintptr_t next = ((uintptr_t *)fp)[0];
        ret &= 0x0000000fffffffffULL;
        if (ret < 0x1000) break;
        f5_sym("#", ret);
        if (next <= fp) break;
        fp = next;
    }
}
#elif __x86_64__
static void f5_dump_thread(thread_t th, int idx) {
    x86_thread_state64_t st;
    mach_msg_type_number_t cnt = x86_THREAD_STATE64_COUNT;
    if (thread_get_state(th, x86_THREAD_STATE64, (thread_state_t)&st, &cnt) != KERN_SUCCESS)
        return;
    uintptr_t pc = (uintptr_t)st.__rip;
    uintptr_t fp = (uintptr_t)st.__rbp;
    f5_printf("F5STACK th%d pc=%p fp=%p\n", idx, (void *)pc, (void *)fp);
    f5_sym("#0", pc);
    for (int i = 1; i < 40 && fp >= 0x1000 && (fp & 7) == 0; i++) {
        uintptr_t ret = ((uintptr_t *)fp)[1];
        uintptr_t next = ((uintptr_t *)fp)[0];
        if (ret < 0x1000) break;
        f5_sym("#", ret);
        if (next <= fp) break;
        fp = next;
    }
}
#else
static void f5_dump_thread(thread_t th, int idx) { (void)th; (void)idx; }
#endif

static void *f5_watchdog(void *unused) {
    (void)unused;
    sleep(45);
    for (int round = 0; round < 3; round++) {
        f5_printf("F5HANG-DUMP pid=%d round=%d\n", (int)getpid(), round);
        thread_act_array_t threads = NULL;
        mach_msg_type_number_t count = 0;
        if (task_threads(mach_task_self(), &threads, &count) == KERN_SUCCESS) {
            for (mach_msg_type_number_t i = 0; i < count; i++) {
                thread_suspend(threads[i]);
                f5_dump_thread(threads[i], (int)i);
                thread_resume(threads[i]);
                mach_port_deallocate(mach_task_self(), threads[i]);
            }
            vm_deallocate(mach_task_self(), (vm_address_t)threads,
                          count * sizeof(thread_t));
        }
        f5_printf("F5HANG-DUMP-END\n");
        sleep(30);
    }
    return NULL;
}

__attribute__((constructor))
static void f5_hang_dump_init(void) {
    if (access("/etc/f5trace.cfg", F_OK) != 0) return;
    f5_console_fd = open("/dev/console", O_WRONLY | O_NOCTTY);
    if (f5_console_fd < 0) f5_console_fd = 2;
    pthread_t t;
    if (pthread_create(&t, NULL, f5_watchdog, NULL) == 0) pthread_detach(t);
}
