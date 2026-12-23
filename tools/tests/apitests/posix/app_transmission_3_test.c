/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_transmission_3_test.c -- Differential parity test for APP-TRANSMISSION-3:
 *   1. launch_activate_socket() unmanaged process semantics (ESRCH) and
 *      output pointer preservation.
 *   2. Worker-thread getaddrinfo() + kqueue EVFILT_USER wakeup with
 *      pthread_cond_timedwait() handoff (matching Transmission tr_sessionInit).
 *   3. Optional --check-dnssd mode (used in guest gate): cold/warm
 *      DNSServiceCreateConnection() mDNSResponder activation latency (<10s)
 *      and valid socket FD on both main and worker threads.
 *
 * Strictly macOS-clean; prints deterministic CHECK lines for diff-oracle.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <dns_sd.h>
#include <errno.h>
#include <launch.h>
#include <netdb.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int g_fails = 0;

static void check_ok(const char *name, int cond) {
    if (cond) {
        printf("CHECK %s: OK\n", name);
    } else {
        printf("FAIL: %s\n", name);
        g_fails++;
    }
}

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

struct session_init_ctx {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    int check_dnssd;
    int kq;
    int done;
    int dnssd_err;
    int dnssd_fd_ok;
    int gai_err;
    int kq_woke;
};

static void *session_thread_fn(void *arg) {
    struct session_init_ctx *ctx = (struct session_init_ctx *)arg;
    int derr = 0;
    int fd_ok = 1;

    if (ctx->check_dnssd) {
        DNSServiceRef sd = NULL;
        derr = (int)DNSServiceCreateConnection(&sd);
        fd_ok = 0;
        if (derr == kDNSServiceErr_NoError && sd != NULL) {
            fd_ok = (DNSServiceRefSockFD(sd) >= 0) ? 1 : 0;
            DNSServiceRefDeallocate(sd);
        }
    }

    struct addrinfo hints;
    struct addrinfo *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    int gerr = getaddrinfo("localhost", "6881", &hints, &res);
    if (res != NULL) {
        freeaddrinfo(res);
    }

    struct kevent ev;
    EV_SET(&ev, 1, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
    int krc = kevent(ctx->kq, &ev, 1, NULL, 0, NULL);
    EV_SET(&ev, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
    int ktrig = kevent(ctx->kq, &ev, 1, NULL, 0, NULL);
    struct kevent out;
    struct timespec kts = {1, 0};
    int kwait = kevent(ctx->kq, NULL, 0, &out, 1, &kts);

    pthread_mutex_lock(&ctx->mu);
    ctx->dnssd_err = derr;
    ctx->dnssd_fd_ok = fd_ok;
    ctx->gai_err = gerr;
    ctx->kq_woke = (krc == 0 && ktrig == 0 && kwait == 1 && out.ident == 1) ? 1 : 0;
    ctx->done = 1;
    pthread_cond_signal(&ctx->cv);
    pthread_mutex_unlock(&ctx->mu);
    return NULL;
}

int main(int argc, char **argv) {
    int check_dnssd = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check-dnssd") == 0) {
            check_dnssd = 1;
        }
    }

    /* 1. launch_activate_socket() unmanaged process returns ESRCH */
    int *fds = NULL;
    size_t cnt = 0;
    int rc1 = launch_activate_socket("Listeners", &fds, &cnt);
    check_ok("launch_activate_socket_unmanaged_esrch", rc1 == ESRCH && fds == NULL && cnt == 0);

    int rc2 = launch_activate_socket("NonExistentSocket", &fds, &cnt);
    check_ok("launch_activate_socket_unknown_esrch", rc2 == ESRCH && fds == NULL && cnt == 0);

    /* 2. Optional cold/warm DNSServiceCreateConnection check */
    if (check_dnssd) {
        uint64_t t0 = now_ms();
        DNSServiceRef sd = NULL;
        DNSServiceErrorType derr = DNSServiceCreateConnection(&sd);
        uint64_t dt = now_ms() - t0;
        int sock_ok =
            (derr == kDNSServiceErr_NoError && sd != NULL && DNSServiceRefSockFD(sd) >= 0);
        if (sd != NULL) {
            DNSServiceRefDeallocate(sd);
        }
        check_ok("dnssd_create_connection_ok", derr == kDNSServiceErr_NoError && sock_ok);
        check_ok("dnssd_create_connection_fast", dt < 10000ULL);
    }

    /* 3. tr_sessionInit pattern: main waits on pthread_cond while worker runs DNS + kqueue */
    struct session_init_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    pthread_mutex_init(&ctx.mu, NULL);
    pthread_cond_init(&ctx.cv, NULL);
    ctx.check_dnssd = check_dnssd;
    ctx.kq = kqueue();
    check_ok("kqueue_create_ok", ctx.kq >= 0);

    pthread_t thr;
    int prc = pthread_create(&thr, NULL, session_thread_fn, &ctx);
    check_ok("session_thread_create", prc == 0);

    if (prc == 0) {
        struct timeval tv;
        gettimeofday(&tv, NULL);
        struct timespec deadline;
        deadline.tv_sec = tv.tv_sec + 10;
        deadline.tv_nsec = tv.tv_usec * 1000L;

        int wrc = 0;
        pthread_mutex_lock(&ctx.mu);
        while (!ctx.done && wrc == 0) {
            wrc = pthread_cond_timedwait(&ctx.cv, &ctx.mu, &deadline);
        }
        int done = ctx.done;
        int tderr = ctx.dnssd_err;
        int tfdok = ctx.dnssd_fd_ok;
        int tgerr = ctx.gai_err;
        int tkq = ctx.kq_woke;
        pthread_mutex_unlock(&ctx.mu);

        pthread_join(thr, NULL);
        check_ok("session_init_cond_wait_ok", wrc == 0 && done == 1);
        check_ok("session_init_worker_getaddrinfo_ok", tgerr == 0);
        check_ok("session_init_worker_kqueue_ok", tkq == 1);
        if (check_dnssd) {
            check_ok("session_init_worker_dnssd_ok", tderr == kDNSServiceErr_NoError && tfdok == 1);
        }
    }

    if (ctx.kq >= 0) {
        close(ctx.kq);
    }
    pthread_cond_destroy(&ctx.cv);
    pthread_mutex_destroy(&ctx.mu);

    /* 4. NSDictionary -getObjects:andKeys: NULL-buffer tolerance (CFDictionaryGetKeysAndValues) */
    Class ns_dict_cls = objc_getClass("NSDictionary");
    id (*msg_dict_with_obj)(id, SEL, id, id) = (id (*)(id, SEL, id, id))objc_msgSend;
    void (*msg_get_objs_keys)(id, SEL, id *, id *) = (void (*)(id, SEL, id *, id *))objc_msgSend;
    CFStringRef k1 = CFSTR("k1");
    CFStringRef v1 = CFSTR("v1");
    id dict = msg_dict_with_obj((id)ns_dict_cls, sel_registerName("dictionaryWithObject:forKey:"),
                                (id)v1, (id)k1);
    id out_key = nil;
    id out_val = nil;
    msg_get_objs_keys(dict, sel_registerName("getObjects:andKeys:"), NULL, &out_key);
    msg_get_objs_keys(dict, sel_registerName("getObjects:andKeys:"), &out_val, NULL);
    msg_get_objs_keys(dict, sel_registerName("getObjects:andKeys:"), NULL, NULL);
    check_ok("nsdict_get_objects_and_keys_null_safe",
             dict != nil && out_key == (id)k1 && out_val == (id)v1);

    const void *cf_key = NULL;
    const void *cf_val = NULL;
    CFDictionaryGetKeysAndValues((CFDictionaryRef)dict, &cf_key, NULL);
    CFDictionaryGetKeysAndValues((CFDictionaryRef)dict, NULL, &cf_val);
    check_ok("cfdict_bridged_get_keys_and_values_null_safe",
             cf_key == (const void *)k1 && cf_val == (const void *)v1);

    printf("FAILS=%d\n", g_fails);
    printf("APP-TRANSMISSION-3-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
