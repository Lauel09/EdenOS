/* SPDX-License-Identifier: MPL-2.0
 * guest_agent.c -- EdenOS-only helper of HB-GUI-interact-gate.sh, run inside the guest.
 *
 * It is an ordinary IOHID event system client. The host has no other way into the guest, so it
 * asks with keys that no program uses:
 *   Scroll Lock  run the pointer input test (the host injects what each INJECT line names)
 *   Pause        print the compositor's counters (CA_MSG_COMP_STATS)
 *   Print Screen start /usr/local/bin/guigate-nsevent
 * With --panic-after SECONDS it panics the kernel then, to test the gate's panic capture.
 * The input test is the only source of the expected events, so host and guest cannot drift.
 */
#include "CARenderProto.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>
#include <math.h>
#include <pthread.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/reboot.h>
#include <time.h>
#include <unistd.h>
#include "SkyLight.h"

#define USAGE_PRINTSCREEN 0x46
#define USAGE_SCROLLLOCK 0x47
#define USAGE_PAUSE 0x48

typedef enum { STEP_ABS, STEP_REL, STEP_BUTTON } step_kind_t;

typedef struct {
    step_kind_t kind;
    const char *name;
    double x, y; /* ABS: fraction of the screen; REL: counts; BUTTON: x is 1 for down */
} step_t;

/* (1,0), (0,1) and (1,1) lie within 0..1, so only the flag tells them from a tablet position. */
static const step_t STEPS[] = {
    {STEP_ABS, "tablet-first", 0.25, 0.25},
    {STEP_REL, "mouse-1-0", 1, 0},
    {STEP_REL, "mouse-0-1", 0, 1},
    {STEP_REL, "mouse-1-1", 1, 1},
    {STEP_REL, "mouse-neg", -3, -2},
    {STEP_REL, "mouse-large", 40, -25},
    {STEP_ABS, "tablet-after-mouse", 0.75, 0.6},
    {STEP_ABS, "tablet-top-left", 0.0005, 0.0005},
    {STEP_REL, "mouse-after-tablet", 1, 0},
    {STEP_ABS, "tablet-wallpaper", 0.06, 0.5},
    {STEP_BUTTON, "button-down", 1, 0},
    {STEP_BUTTON, "button-up", 0, 0},
};
#define NSTEPS ((int)(sizeof(STEPS) / sizeof(STEPS[0])))

static IOHIDEventSystemClientRef g_client;
static CFRunLoopTimerRef g_timeout;
static int g_step = -1, g_fails;
static uint64_t g_sender[2]; /* by STEP_ABS, STEP_REL */

static void say(const char *line) {
    /* One write per line: the console is shared with every other daemon. */
    char buf[512];
    int n = snprintf(buf, sizeof(buf), "GUIPROBE %s\n", line);
    if (n > 0)
        (void)write(STDOUT_FILENO, buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1);
}

static void check(const char *name, int ok, const char *detail) {
    char line[400];
    snprintf(line, sizeof(line), "CHECK hid-%s: %s %s", name, ok ? "PASS" : "FAIL", detail);
    say(line);
    g_fails += !ok;
}

/* The product name of the service that sent an event, or "?" */
static void product_of(uint64_t sender, char *out, size_t len) {
    snprintf(out, len, "?");
    CFArrayRef services = IOHIDEventSystemClientCopyServices(g_client);
    for (CFIndex i = 0; services && i < CFArrayGetCount(services); i++) {
        IOHIDServiceClientRef s = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(services, i);
        uint64_t id = 0;
        CFTypeRef rid = IOHIDServiceClientCopyProperty(s, CFSTR("RegistryID"));
        if (rid && CFGetTypeID(rid) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)rid, kCFNumberSInt64Type, &id);
        if (rid)
            CFRelease(rid);
        if (id != sender)
            continue;
        CFTypeRef name = IOHIDServiceClientCopyProperty(s, CFSTR("Product"));
        if (name && CFGetTypeID(name) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)name, out, (CFIndex)len, kCFStringEncodingUTF8);
        if (name)
            CFRelease(name);
        break;
    }
    if (services)
        CFRelease(services);
}

static void next_step(void);

static void step_timed_out(CFRunLoopTimerRef timer, void *info) {
    (void)timer;
    (void)info;
    check(STEPS[g_step].name, 0, "no pointer event within 3s");
    next_step();
}

static void stop_timeout(void) {
    if (g_timeout) {
        CFRunLoopTimerInvalidate(g_timeout);
        CFRelease(g_timeout);
        g_timeout = NULL;
    }
}

static void next_step(void) {
    char line[200];
    stop_timeout();
    if (++g_step >= NSTEPS) {
        snprintf(line, sizeof(line), "HID DONE checks=%d fails=%d", NSTEPS, g_fails);
        say(line);
        g_step = -1;
        return;
    }
    const step_t *s = &STEPS[g_step];
    g_timeout =
        CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 3.0, 0, 0, 0, step_timed_out, NULL);
    CFRunLoopAddTimer(CFRunLoopGetCurrent(), g_timeout, kCFRunLoopDefaultMode);
    snprintf(line, sizeof(line), "INJECT %d %s %.6f %.6f", g_step,
             s->kind == STEP_ABS   ? "abs"
             : s->kind == STEP_REL ? "rel"
                                   : "btn",
             s->x, s->y);
    say(line);
}

static void judge(IOHIDEventRef event) {
    const step_t *s = &STEPS[g_step];
    double x = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
    double y = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
    long btn = (long)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
    int absolute = (IOHIDEventGetEventFlags(event) & kIOHIDEventOptionIsAbsolute) != 0;
    uint64_t sender = IOHIDEventGetSenderID(event);
    char product[96], detail[300];
    int ok;

    product_of(sender, product, sizeof(product));
    snprintf(detail, sizeof(detail),
             "abs=%d x=%.6f y=%.6f buttons=%ld sender=0x%llx product=\"%s\"", absolute, x, y, btn,
             (unsigned long long)sender, product);
    if (s->kind == STEP_BUTTON) {
        /* Which device QEMU routes a button to is not specified, so only the mask counts. */
        ok = (btn & 1) == (long)s->x && sender != 0;
    } else {
        int want_abs = s->kind == STEP_ABS;
        /* The tablet's range is 0..32767: allow the host's rounding and one unit. */
        double tol = want_abs ? 2.0 / 32767.0 : 0.001;
        ok = absolute == want_abs && fabs(x - s->x) <= tol && fabs(y - s->y) <= tol && sender != 0;
        if (ok) {
            if (g_sender[s->kind] == 0)
                g_sender[s->kind] = sender;
            ok = sender == g_sender[s->kind] && sender != g_sender[!s->kind] &&
                 strstr(product, want_abs ? "Tablet" : "Mouse") != NULL;
        }
    }
    check(s->name, ok, detail);
    next_step();
}

static void print_stats(void) {
    static unsigned seq;
    mach_port_t server = MACH_PORT_NULL, reply = MACH_PORT_NULL;
    struct {
        ca_msg_comp_stats_rep_t rep;
        mach_msg_trailer_t trailer;
    } r;
    ca_msg_comp_stats_req_t req;
    char line[320];

    memset(&req, 0, sizeof(req));
    memset(&r, 0, sizeof(r));
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &server) != KERN_SUCCESS ||
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        say("STATS ERROR cannot reach the compositor");
        return;
    }
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = server;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_COMP_STATS;
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                                MACH_PORT_NULL, 1000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS)
        kr = mach_msg(&r.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(r), reply, 2000,
                      MACH_PORT_NULL);
    if (kr != KERN_SUCCESS || r.rep.status != 0) {
        snprintf(line, sizeof(line), "STATS ERROR kr=0x%x status=%d", kr, r.rep.status);
    } else {
        snprintf(line, sizeof(line),
                 "STATS seq=%u frames=%llu rects=%llu pixels=%llu full=%llu presented=%llu "
                 "last_us=%llu p99_us=%llu",
                 ++seq, (unsigned long long)r.rep.frames_total,
                 (unsigned long long)r.rep.total_dirty_rects,
                 (unsigned long long)r.rep.dirty_pixels_copied,
                 (unsigned long long)r.rep.full_repaints,
                 (unsigned long long)r.rep.frames_presented,
                 (unsigned long long)r.rep.last_frame_us, (unsigned long long)r.rep.p99_us);
    }
    say(line);
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    mach_port_deallocate(mach_task_self(), server);
}

static void start_nsevent(void) {
    static char path[] = "/usr/local/bin/guigate-nsevent";
    char *const argv[] = {path, NULL};
    extern char **environ;
    pid_t pid;
    int err = posix_spawn(&pid, path, NULL, NULL, argv, environ);
    if (err != 0) {
        char line[128];
        snprintf(line, sizeof(line), "NSEVENT ERROR spawn: %s", strerror(err));
        say(line);
    }
}

static void hid_event(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)refcon;
    (void)sender;
    if (!event)
        return;
    if (IOHIDEventGetType(event) == kIOHIDEventTypeKeyboard) {
        if (!IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown))
            return;
        CFIndex usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        if (usage == USAGE_SCROLLLOCK && g_step < 0) {
            g_fails = 0;
            g_sender[0] = g_sender[1] = 0;
            next_step();
        } else if (usage == USAGE_PAUSE) {
            print_stats();
        } else if (usage == USAGE_PRINTSCREEN) {
            start_nsevent();
        }
    } else if (IOHIDEventGetType(event) == kIOHIDEventTypePointer && g_step >= 0) {
        judge(event);
    }
}

static void deliberate_panic(CFRunLoopTimerRef timer, void *info) {
    (void)timer;
    (void)info;
    say("panicking the kernel on request");
    if (reboot_np(RB_PANIC, "guigate-agent: deliberate panic (EDEN_GUI_BREAK=panic)") != 0)
        say("ERROR reboot_np(RB_PANIC) failed");
}

struct sky_thread {
    int id;
    int calls;
    int ok;
    int fail;
    long long max_ms;
    int ready;
};

static pthread_mutex_t g_sky_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_sky_cv = PTHREAD_COND_INITIALIZER;
static int g_sky_ready;
static volatile int g_sky_stop;

static long long sky_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + (long long)ts.tv_nsec / 1000000LL;
}

static void *sky_thread_main(void *arg) {
    struct sky_thread *t = (struct sky_thread *)arg;
    CGSConnectionID cid = SLSMainConnectionID();
    pthread_mutex_lock(&g_sky_mu);
    t->ready = 1;
    g_sky_ready++;
    pthread_cond_broadcast(&g_sky_cv);
    pthread_mutex_unlock(&g_sky_mu);
    while (!g_sky_stop) {
        uint32_t fw = 0, wc = 0, vc = 0, sw = 0;
        char app[64], menu[64];
        long long t0 = sky_now_ms();
        int rc = SLSQueryWMState(cid, &fw, &wc, &vc, &sw, app, sizeof(app), menu, sizeof(menu));
        long long dt = sky_now_ms() - t0;
        if (dt > t->max_ms)
            t->max_ms = dt;
        t->calls++;
        if (rc == kSLSErrorSuccess)
            t->ok++;
        else
            t->fail++;
        usleep(10000);
    }
    return NULL;
}

static int run_skylight_threads(int seconds) {
    if (seconds <= 0)
        seconds = 6;
    pthread_t th[2];
    struct sky_thread t[2];
    memset(t, 0, sizeof(t));
    g_sky_ready = 0;
    g_sky_stop = 0;
    for (int i = 0; i < 2; i++) {
        t[i].id = i;
        if (pthread_create(&th[i], NULL, sky_thread_main, &t[i]) != 0)
            return 1;
    }
    pthread_mutex_lock(&g_sky_mu);
    while (g_sky_ready < 2)
        pthread_cond_wait(&g_sky_cv, &g_sky_mu);
    pthread_mutex_unlock(&g_sky_mu);
    say("SKYLIGHT-THREADS BEGIN");
    long long end = sky_now_ms() + (long long)seconds * 1000LL;
    while (sky_now_ms() < end)
        usleep(20000);
    g_sky_stop = 1;
    for (int i = 0; i < 2; i++)
        pthread_join(th[i], NULL);
    char line[256];
    snprintf(line, sizeof(line),
             "SKYLIGHT-THREADS DONE calls0=%d ok0=%d fail0=%d max0=%lld "
             "calls1=%d ok1=%d fail1=%d max1=%lld",
             t[0].calls, t[0].ok, t[0].fail, t[0].max_ms, t[1].calls, t[1].ok, t[1].fail,
             t[1].max_ms);
    say(line);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--skylight-threads") == 0)
        return run_skylight_threads(argc >= 3 ? atoi(argv[2]) : 6);
    signal(SIGCHLD, SIG_IGN);
    g_client = IOHIDEventSystemClientCreateWithType(kCFAllocatorDefault,
                                                    kIOHIDEventSystemClientTypeMonitor, NULL);
    if (!g_client) {
        say("ERROR no IOHID event system client");
        return 1;
    }
    IOHIDEventSystemClientRegisterEventCallback(g_client, hid_event, NULL, NULL);
    IOHIDEventSystemClientScheduleWithRunLoop(g_client, CFRunLoopGetCurrent(),
                                              kCFRunLoopDefaultMode);
    if (argc == 3 && strcmp(argv[1], "--panic-after") == 0) {
        CFRunLoopTimerRef t = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + atoi(argv[2]),
                                                   0, 0, 0, deliberate_panic, NULL);
        CFRunLoopAddTimer(CFRunLoopGetCurrent(), t, kCFRunLoopDefaultMode);
    }
    say("READY");
    CFRunLoopRun();
    return 0;
}
