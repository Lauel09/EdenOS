/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_cfhost_test.c -- Differential macOS parity probe for APP-SHARED-CFHOST-1:
 *   All 12 CFHost.h APIs + constants:
 *     - CFHostGetTypeID
 *     - CFHostCreateWithName / CFHostCreateWithAddress / CFHostCreateCopy
 *     - CFHostStartInfoResolution (kCFHostAddresses, kCFHostNames, kCFHostReachability)
 *     - CFHostGetAddressing / CFHostGetNames / CFHostGetReachability + hasBeenResolved
 *     - CFHostCancelInfoResolution
 *     - CFHostSetClient (retain/release/copyDescription lifecycle, NULL clears)
 *     - CFHostScheduleWithRunLoop / CFHostUnscheduleFromRunLoop (default & custom modes)
 *     - kCFStreamErrorDomainNetDB (12), kCFStreamErrorDomainSystemConfiguration (13)
 *
 * Strictly macOS-clean: identical CHECK output on host macOS and EdenOS.
 */

#include <CFNetwork/CFNetwork.h>
#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void record_check(const char *name, int ok, const char *detail) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    if (detail && *detail) {
        printf("CHECK %s: %s ok=%d\n", name, detail, ok);
    } else {
        printf("CHECK %s: ok=%d\n", name, ok);
    }
}

static int array_has_ipv4(CFArrayRef arr, const char *expected_ip) {
    if (!arr) {
        return 0;
    }
    struct in_addr want;
    if (inet_pton(AF_INET, expected_ip, &want) != 1) {
        return 0;
    }
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        CFDataRef d = (CFDataRef)CFArrayGetValueAtIndex(arr, i);
        if (!d || CFDataGetLength(d) < (CFIndex)sizeof(struct sockaddr_in)) {
            continue;
        }
        const struct sockaddr *sa = (const struct sockaddr *)CFDataGetBytePtr(d);
        if (sa->sa_family == AF_INET) {
            const struct sockaddr_in *sin = (const struct sockaddr_in *)sa;
            if (sin->sin_addr.s_addr == want.s_addr) {
                return 1;
            }
        }
    }
    return 0;
}

static int array_has_loopback(CFArrayRef arr) {
    if (!arr) {
        return 0;
    }
    if (array_has_ipv4(arr, "127.0.0.1")) {
        return 1;
    }
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        CFDataRef d = (CFDataRef)CFArrayGetValueAtIndex(arr, i);
        if (!d || CFDataGetLength(d) < (CFIndex)sizeof(struct sockaddr_in6)) {
            continue;
        }
        const struct sockaddr *sa = (const struct sockaddr *)CFDataGetBytePtr(d);
        if (sa->sa_family == AF_INET6) {
            const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)sa;
            if (IN6_IS_ADDR_LOOPBACK(&sin6->sin6_addr)) {
                return 1;
            }
        }
    }
    return 0;
}

static int array_has_nonempty_string(CFArrayRef arr) {
    if (!arr || CFArrayGetCount(arr) < 1) {
        return 0;
    }
    CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(arr, 0);
    return (s && CFGetTypeID(s) == CFStringGetTypeID() && CFStringGetLength(s) > 0) ? 1 : 0;
}

static CFDataRef make_ipv4_sockaddr_data(const char *ip) {
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_len = sizeof(sin);
    sin.sin_family = AF_INET;
    inet_pton(AF_INET, ip, &sin.sin_addr);
    return CFDataCreate(kCFAllocatorDefault, (const UInt8 *)&sin, (CFIndex)sizeof(sin));
}

typedef struct {
    int magic;
    int retain_count;
    int release_count;
    int desc_count;
    int cb_count;
    int host_match;
    CFHostRef expected_host;
    CFHostInfoType last_type;
    CFStreamError last_err;
    int stop_rl;
} host_client_state_t;

static const void *host_ctx_retain(const void *info) {
    host_client_state_t *st = (host_client_state_t *)info;
    if (st) {
        st->retain_count++;
    }
    return info;
}

static void host_ctx_release(const void *info) {
    host_client_state_t *st = (host_client_state_t *)info;
    if (st) {
        st->release_count++;
    }
}

static CFStringRef host_ctx_copy_desc(const void *info) {
    host_client_state_t *st = (host_client_state_t *)info;
    if (st) {
        st->desc_count++;
    }
    return CFStringCreateCopy(kCFAllocatorDefault, CFSTR("EdenHostClientInfo"));
}

static void host_async_cb(CFHostRef theHost, CFHostInfoType typeInfo, const CFStreamError *error,
                          void *info) {
    host_client_state_t *st = (host_client_state_t *)info;
    if (st) {
        st->cb_count++;
        st->host_match = (theHost == st->expected_host) ? 1 : 0;
        st->last_type = typeInfo;
        if (error) {
            st->last_err = *error;
        } else {
            st->last_err.domain = 0;
            st->last_err.error = 0;
        }
        if (st->stop_rl) {
            CFRunLoopStop(CFRunLoopGetCurrent());
        }
    }
}

static void pump_until(int *flag, CFStringRef mode, int max_iters) {
    for (int i = 0; i < max_iters && *flag == 0; i++) {
        CFRunLoopRunInMode(mode, 0.1, false);
    }
}

int main(void) {
    char detail[256];

    /* 1. Constants & CFTypeID */
    int domains_ok =
        (kCFStreamErrorDomainNetDB == 12 && kCFStreamErrorDomainSystemConfiguration == 13);
    snprintf(detail, sizeof(detail), "netdb=%d sysconf=%d", (int)kCFStreamErrorDomainNetDB,
             (int)kCFStreamErrorDomainSystemConfiguration);
    record_check("error_domains", domains_ok, detail);

    CFTypeID tid = CFHostGetTypeID();
    CFHostRef h_name = CFHostCreateWithName(kCFAllocatorDefault, CFSTR("127.0.0.1"));
    int type_ok = (tid != 0 && h_name != NULL && CFGetTypeID(h_name) == tid);
    snprintf(detail, sizeof(detail), "tid_nonzero=%d match=%d", tid != 0 ? 1 : 0, type_ok);
    record_check("type_id_and_create_name", type_ok, detail);

    /* 2. Pre-resolution state for CFHostCreateWithName */
    Boolean r_addr = true, r_names = false, r_reach = true;
    CFArrayRef pre_addr = CFHostGetAddressing(h_name, &r_addr);
    CFArrayRef pre_names = CFHostGetNames(h_name, &r_names);
    CFDataRef pre_reach = CFHostGetReachability(h_name, &r_reach);
    int name_pre_ok = (pre_addr == NULL && !r_addr && pre_names != NULL &&
                       CFArrayGetCount(pre_names) == 1 && r_names && pre_reach == NULL && !r_reach);
    snprintf(detail, sizeof(detail),
             "addr_null=%d r_addr=%d names_cnt=%ld r_names=%d reach_null=%d r_reach=%d",
             pre_addr == NULL ? 1 : 0, r_addr ? 1 : 0,
             pre_names ? (long)CFArrayGetCount(pre_names) : -1L, r_names ? 1 : 0,
             pre_reach == NULL ? 1 : 0, r_reach ? 1 : 0);
    record_check("name_pre_resolution_state", name_pre_ok, detail);

    /* 3. Sync forward resolution on "127.0.0.1" */
    CFStreamError err = {99, 99};
    Boolean ok = CFHostStartInfoResolution(h_name, kCFHostAddresses, &err);
    r_addr = false;
    CFArrayRef addrs_127 = CFHostGetAddressing(h_name, &r_addr);
    int has_127 = array_has_ipv4(addrs_127, "127.0.0.1");
    int sync_127_ok = (ok && err.domain == 0 && err.error == 0 && r_addr && has_127);
    snprintf(detail, sizeof(detail), "start=%d dom=%d code=%d resolved=%d has_127=%d", ok ? 1 : 0,
             (int)err.domain, (int)err.error, r_addr ? 1 : 0, has_127);
    record_check("sync_resolve_127", sync_127_ok, detail);

    /* 4. Sync reachability resolution on "127.0.0.1" */
    err.domain = 99;
    err.error = 99;
    ok = CFHostStartInfoResolution(h_name, kCFHostReachability, &err);
    r_reach = false;
    CFDataRef reach_127 = CFHostGetReachability(h_name, &r_reach);
    uint32_t rflags = 0;
    int rlen_ok = (reach_127 != NULL &&
                   CFDataGetLength(reach_127) == (CFIndex)sizeof(SCNetworkConnectionFlags));
    if (rlen_ok) {
        memcpy(&rflags, CFDataGetBytePtr(reach_127), sizeof(rflags));
    }
    int reachable_bit = (rflags & kSCNetworkFlagsReachable) != 0 ? 1 : 0;
    int sync_reach_ok =
        (ok && err.domain == 0 && err.error == 0 && r_reach && rlen_ok && reachable_bit);
    snprintf(detail, sizeof(detail), "start=%d resolved=%d len_ok=%d reachable=%d", ok ? 1 : 0,
             r_reach ? 1 : 0, rlen_ok, reachable_bit);
    record_check("sync_reachability_127", sync_reach_ok, detail);

    /* 5. Sync forward resolution on "localhost" (NULL error out-param) */
    CFHostRef h_local = CFHostCreateWithName(kCFAllocatorDefault, CFSTR("localhost"));
    ok = CFHostStartInfoResolution(h_local, kCFHostAddresses, NULL);
    r_addr = false;
    CFArrayRef addrs_local = CFHostGetAddressing(h_local, &r_addr);
    int has_lo = array_has_loopback(addrs_local);
    int sync_local_ok = (h_local != NULL && ok && r_addr && has_lo);
    snprintf(detail, sizeof(detail), "start=%d resolved=%d has_loopback=%d", ok ? 1 : 0,
             r_addr ? 1 : 0, has_lo);
    record_check("sync_resolve_localhost", sync_local_ok, detail);

    /* 6. CFHostCreateWithAddress + pre-resolution state + reverse kCFHostNames */
    CFDataRef addr_data = make_ipv4_sockaddr_data("127.0.0.1");
    CFHostRef h_addr = CFHostCreateWithAddress(kCFAllocatorDefault, addr_data);
    r_addr = false;
    r_names = true;
    r_reach = true;
    CFArrayRef a_pre = CFHostGetAddressing(h_addr, &r_addr);
    CFArrayRef n_pre = CFHostGetNames(h_addr, &r_names);
    CFDataRef c_pre = CFHostGetReachability(h_addr, &r_reach);
    int addr_pre_ok =
        (h_addr != NULL && CFGetTypeID(h_addr) == tid && a_pre != NULL &&
         CFArrayGetCount(a_pre) == 1 && r_addr && array_has_ipv4(a_pre, "127.0.0.1") &&
         n_pre == NULL && !r_names && c_pre == NULL && !r_reach);
    snprintf(detail, sizeof(detail),
             "addr_cnt=%ld r_addr=%d names_null=%d r_names=%d reach_null=%d",
             a_pre ? (long)CFArrayGetCount(a_pre) : -1L, r_addr ? 1 : 0, n_pre == NULL ? 1 : 0,
             r_names ? 1 : 0, c_pre == NULL ? 1 : 0);
    record_check("addr_pre_resolution_state", addr_pre_ok, detail);

    err.domain = 99;
    err.error = 99;
    ok = CFHostStartInfoResolution(h_addr, kCFHostNames, &err);
    r_names = false;
    CFArrayRef rev_names = CFHostGetNames(h_addr, &r_names);
    int rev_ok = (ok && err.domain == 0 && err.error == 0 && r_names &&
                  array_has_nonempty_string(rev_names));
    snprintf(detail, sizeof(detail), "start=%d dom=%d code=%d resolved=%d has_name=%d", ok ? 1 : 0,
             (int)err.domain, (int)err.error, r_names ? 1 : 0,
             array_has_nonempty_string(rev_names));
    record_check("sync_reverse_127", rev_ok, detail);

    /* 7. Sync reachability on address host */
    err.domain = 99;
    err.error = 99;
    ok = CFHostStartInfoResolution(h_addr, kCFHostReachability, &err);
    r_reach = false;
    CFDataRef reach_addr = CFHostGetReachability(h_addr, &r_reach);
    uint32_t aflags = 0;
    int alen_ok = (reach_addr != NULL &&
                   CFDataGetLength(reach_addr) == (CFIndex)sizeof(SCNetworkConnectionFlags));
    if (alen_ok) {
        memcpy(&aflags, CFDataGetBytePtr(reach_addr), sizeof(aflags));
    }
    int addr_reach_ok = (ok && r_reach && alen_ok && ((aflags & kSCNetworkFlagsReachable) != 0));
    snprintf(detail, sizeof(detail), "start=%d resolved=%d len_ok=%d reachable=%d", ok ? 1 : 0,
             r_reach ? 1 : 0, alen_ok, (aflags & kSCNetworkFlagsReachable) != 0 ? 1 : 0);
    record_check("sync_reachability_addr", addr_reach_ok, detail);

    /* 8. Invalid hostname sync resolution */
    CFHostRef h_inv =
        CFHostCreateWithName(kCFAllocatorDefault, CFSTR("nonexistent.edenos.invalid"));
    err.domain = 0;
    err.error = 0;
    ok = CFHostStartInfoResolution(h_inv, kCFHostAddresses, &err);
    r_addr = false;
    CFArrayRef inv_addrs = CFHostGetAddressing(h_inv, &r_addr);
    int inv_ok = (!ok && err.domain == kCFStreamErrorDomainNetDB && err.error != 0 &&
                  inv_addrs == NULL && r_addr);
    snprintf(detail, sizeof(detail), "start=%d dom=%d err_nz=%d addr_null=%d resolved=%d",
             ok ? 1 : 0, (int)err.domain, err.error != 0 ? 1 : 0, inv_addrs == NULL ? 1 : 0,
             r_addr ? 1 : 0);
    record_check("sync_invalid_hostname", inv_ok, detail);

    /* 9. CFHostCreateCopy preserves resolved data and is independent */
    CFHostRef h_copy = CFHostCreateCopy(kCFAllocatorDefault, h_name);
    Boolean cp_ra = false, cp_rn = false, cp_rc = false;
    CFArrayRef cp_addrs = h_copy ? CFHostGetAddressing(h_copy, &cp_ra) : NULL;
    CFArrayRef cp_names = h_copy ? CFHostGetNames(h_copy, &cp_rn) : NULL;
    CFDataRef cp_reach = h_copy ? CFHostGetReachability(h_copy, &cp_rc) : NULL;
    int copy_ok = (h_copy != NULL && h_copy != h_name && CFGetTypeID(h_copy) == tid && cp_ra &&
                   array_has_ipv4(cp_addrs, "127.0.0.1") && cp_rn &&
                   array_has_nonempty_string(cp_names) && cp_rc && cp_reach != NULL);
    snprintf(detail, sizeof(detail), "diff=%d tid=%d addr=%d names=%d reach=%d",
             (h_copy && h_copy != h_name) ? 1 : 0, (h_copy && CFGetTypeID(h_copy) == tid) ? 1 : 0,
             (cp_ra && array_has_ipv4(cp_addrs, "127.0.0.1")) ? 1 : 0,
             (cp_rn && array_has_nonempty_string(cp_names)) ? 1 : 0,
             (cp_rc && cp_reach != NULL) ? 1 : 0);
    record_check("host_create_copy", copy_ok, detail);

    /* 10. CFHostSetClient retain/release/clear/finalize lifecycle */
    host_client_state_t st_life;
    memset(&st_life, 0, sizeof(st_life));
    st_life.magic = 0x484F5354;
    CFHostClientContext ctx_life = {0, &st_life, host_ctx_retain, host_ctx_release,
                                    host_ctx_copy_desc};
    CFHostRef h_life = CFHostCreateWithName(kCFAllocatorDefault, CFSTR("127.0.0.1"));
    Boolean set1 = CFHostSetClient(h_life, host_async_cb, &ctx_life);
    int ret_after_set = st_life.retain_count;
    int rel_after_set = st_life.release_count;
    Boolean clr1 = CFHostSetClient(h_life, NULL, NULL);
    int rel_after_clr = st_life.release_count;
    Boolean set2 = CFHostSetClient(h_life, host_async_cb, &ctx_life);
    int ret_after_set2 = st_life.retain_count;
    CFRelease(h_life);
    int rel_after_fin = st_life.release_count;
    int life_ok = (set1 && clr1 && set2 && ret_after_set == 1 && rel_after_set == 0 &&
                   rel_after_clr == 1 && ret_after_set2 == 2 && rel_after_fin == 2);
    snprintf(detail, sizeof(detail), "set1=%d clr1=%d set2=%d ret=%d rel_clr=%d rel_fin=%d",
             set1 ? 1 : 0, clr1 ? 1 : 0, set2 ? 1 : 0, ret_after_set2, rel_after_clr,
             rel_after_fin);
    record_check("client_context_lifecycle", life_ok, detail);

    /* 11. Async forward resolution on default runloop mode */
    host_client_state_t st_a1;
    memset(&st_a1, 0, sizeof(st_a1));
    st_a1.magic = 0x484F5354;
    st_a1.stop_rl = 1;
    CFHostRef h_a1 = CFHostCreateWithName(kCFAllocatorDefault, CFSTR("127.0.0.1"));
    st_a1.expected_host = h_a1;
    CFHostClientContext ctx_a1 = {0, &st_a1, host_ctx_retain, host_ctx_release, NULL};
    CFHostSetClient(h_a1, host_async_cb, &ctx_a1);
    CFHostScheduleWithRunLoop(h_a1, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    err.domain = 99;
    err.error = 99;
    ok = CFHostStartInfoResolution(h_a1, kCFHostAddresses, &err);
    pump_until(&st_a1.cb_count, kCFRunLoopDefaultMode, 40);
    r_addr = false;
    CFArrayRef a1_addrs = CFHostGetAddressing(h_a1, &r_addr);
    int a1_ok = (ok && st_a1.cb_count == 1 && st_a1.host_match == 1 &&
                 st_a1.last_type == kCFHostAddresses && st_a1.last_err.domain == 0 &&
                 st_a1.last_err.error == 0 && r_addr && array_has_ipv4(a1_addrs, "127.0.0.1"));
    snprintf(detail, sizeof(detail),
             "start=%d cb=%d hmatch=%d type=%d err=(%d,%d) resolved=%d has_127=%d", ok ? 1 : 0,
             st_a1.cb_count, st_a1.host_match, (int)st_a1.last_type, (int)st_a1.last_err.domain,
             (int)st_a1.last_err.error, r_addr ? 1 : 0, array_has_ipv4(a1_addrs, "127.0.0.1"));
    record_check("async_resolve_127", a1_ok, detail);
    CFHostUnscheduleFromRunLoop(h_a1, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostSetClient(h_a1, NULL, NULL);
    CFRelease(h_a1);

    /* 12. Async reverse kCFHostNames resolution */
    host_client_state_t st_rev;
    memset(&st_rev, 0, sizeof(st_rev));
    st_rev.stop_rl = 1;
    CFHostRef h_arev = CFHostCreateWithAddress(kCFAllocatorDefault, addr_data);
    st_rev.expected_host = h_arev;
    CFHostClientContext ctx_rev = {0, &st_rev, host_ctx_retain, host_ctx_release, NULL};
    CFHostSetClient(h_arev, host_async_cb, &ctx_rev);
    CFHostScheduleWithRunLoop(h_arev, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    ok = CFHostStartInfoResolution(h_arev, kCFHostNames, &err);
    pump_until(&st_rev.cb_count, kCFRunLoopDefaultMode, 40);
    r_names = false;
    CFArrayRef arev_names = CFHostGetNames(h_arev, &r_names);
    int arev_ok = (ok && st_rev.cb_count == 1 && st_rev.host_match == 1 &&
                   st_rev.last_type == kCFHostNames && st_rev.last_err.domain == 0 &&
                   st_rev.last_err.error == 0 && r_names && array_has_nonempty_string(arev_names));
    snprintf(detail, sizeof(detail), "start=%d cb=%d type=%d err=(%d,%d) resolved=%d has_name=%d",
             ok ? 1 : 0, st_rev.cb_count, (int)st_rev.last_type, (int)st_rev.last_err.domain,
             (int)st_rev.last_err.error, r_names ? 1 : 0, array_has_nonempty_string(arev_names));
    record_check("async_reverse_127", arev_ok, detail);
    CFHostUnscheduleFromRunLoop(h_arev, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostSetClient(h_arev, NULL, NULL);
    CFRelease(h_arev);

    /* 13. Async reachability resolution */
    host_client_state_t st_rc;
    memset(&st_rc, 0, sizeof(st_rc));
    st_rc.stop_rl = 1;
    CFHostRef h_arc = CFHostCreateWithName(kCFAllocatorDefault, CFSTR("127.0.0.1"));
    st_rc.expected_host = h_arc;
    CFHostClientContext ctx_rc = {0, &st_rc, host_ctx_retain, host_ctx_release, NULL};
    CFHostSetClient(h_arc, host_async_cb, &ctx_rc);
    CFHostScheduleWithRunLoop(h_arc, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    ok = CFHostStartInfoResolution(h_arc, kCFHostReachability, &err);
    pump_until(&st_rc.cb_count, kCFRunLoopDefaultMode, 40);
    r_reach = false;
    CFDataRef arc_data = CFHostGetReachability(h_arc, &r_reach);
    uint32_t arc_flags = 0;
    int arc_len_ok = (arc_data != NULL &&
                      CFDataGetLength(arc_data) == (CFIndex)sizeof(SCNetworkConnectionFlags));
    if (arc_len_ok) {
        memcpy(&arc_flags, CFDataGetBytePtr(arc_data), sizeof(arc_flags));
    }
    int arc_ok = (ok && st_rc.cb_count == 1 && st_rc.host_match == 1 &&
                  st_rc.last_type == kCFHostReachability && st_rc.last_err.domain == 0 &&
                  st_rc.last_err.error == 0 && r_reach && arc_len_ok &&
                  ((arc_flags & kSCNetworkFlagsReachable) != 0));
    snprintf(detail, sizeof(detail), "start=%d cb=%d type=%d resolved=%d len_ok=%d reachable=%d",
             ok ? 1 : 0, st_rc.cb_count, (int)st_rc.last_type, r_reach ? 1 : 0, arc_len_ok,
             (arc_flags & kSCNetworkFlagsReachable) != 0 ? 1 : 0);
    record_check("async_reachability_127", arc_ok, detail);
    CFHostUnscheduleFromRunLoop(h_arc, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostSetClient(h_arc, NULL, NULL);
    CFRelease(h_arc);

    /* 14. Async invalid hostname delivers NetDB error */
    host_client_state_t st_inv;
    memset(&st_inv, 0, sizeof(st_inv));
    st_inv.stop_rl = 1;
    CFHostRef h_ainv =
        CFHostCreateWithName(kCFAllocatorDefault, CFSTR("nonexistent.edenos.invalid"));
    st_inv.expected_host = h_ainv;
    CFHostClientContext ctx_inv = {0, &st_inv, host_ctx_retain, host_ctx_release, NULL};
    CFHostSetClient(h_ainv, host_async_cb, &ctx_inv);
    CFHostScheduleWithRunLoop(h_ainv, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    ok = CFHostStartInfoResolution(h_ainv, kCFHostAddresses, &err);
    pump_until(&st_inv.cb_count, kCFRunLoopDefaultMode, 60);
    int ainv_ok =
        (ok && st_inv.cb_count == 1 && st_inv.last_type == kCFHostAddresses &&
         st_inv.last_err.domain == kCFStreamErrorDomainNetDB && st_inv.last_err.error != 0);
    snprintf(detail, sizeof(detail), "start=%d cb=%d dom=%d err_nz=%d", ok ? 1 : 0, st_inv.cb_count,
             (int)st_inv.last_err.domain, st_inv.last_err.error != 0 ? 1 : 0);
    record_check("async_invalid_hostname", ainv_ok, detail);
    CFHostUnscheduleFromRunLoop(h_ainv, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostSetClient(h_ainv, NULL, NULL);
    CFRelease(h_ainv);

    /* 15. Custom runloop mode isolation */
    CFStringRef customMode = CFSTR("EdenCFHostCustomMode");
    host_client_state_t st_cm;
    memset(&st_cm, 0, sizeof(st_cm));
    st_cm.stop_rl = 1;
    CFHostRef h_cm = CFHostCreateWithName(kCFAllocatorDefault, CFSTR("127.0.0.1"));
    st_cm.expected_host = h_cm;
    CFHostClientContext ctx_cm = {0, &st_cm, host_ctx_retain, host_ctx_release, NULL};
    CFHostSetClient(h_cm, host_async_cb, &ctx_cm);
    CFHostScheduleWithRunLoop(h_cm, CFRunLoopGetCurrent(), customMode);
    ok = CFHostStartInfoResolution(h_cm, kCFHostAddresses, &err);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.15, false);
    int cb_default = st_cm.cb_count;
    pump_until(&st_cm.cb_count, customMode, 40);
    int cm_ok = (ok && cb_default == 0 && st_cm.cb_count == 1 && st_cm.host_match == 1);
    snprintf(detail, sizeof(detail), "start=%d cb_default=%d cb_custom=%d", ok ? 1 : 0, cb_default,
             st_cm.cb_count);
    record_check("async_custom_runloop_mode", cm_ok, detail);
    CFHostUnscheduleFromRunLoop(h_cm, CFRunLoopGetCurrent(), customMode);
    CFHostSetClient(h_cm, NULL, NULL);
    CFRelease(h_cm);

    /* 16. CFHostCancelInfoResolution delivers cancellation callback cleanly without crash */
    host_client_state_t st_can;
    memset(&st_can, 0, sizeof(st_can));
    st_can.stop_rl = 1;
    CFHostRef h_can =
        CFHostCreateWithName(kCFAllocatorDefault, CFSTR("nonexistent.invalid.edenos.test"));
    st_can.expected_host = h_can;
    CFHostClientContext ctx_can = {0, &st_can, host_ctx_retain, host_ctx_release, NULL};
    CFHostSetClient(h_can, host_async_cb, &ctx_can);
    CFHostScheduleWithRunLoop(h_can, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    ok = CFHostStartInfoResolution(h_can, kCFHostAddresses, &err);
    CFHostCancelInfoResolution(h_can, kCFHostAddresses);
    pump_until(&st_can.cb_count, kCFRunLoopDefaultMode, 30);
    CFHostUnscheduleFromRunLoop(h_can, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostSetClient(h_can, NULL, NULL);
    CFRelease(h_can);
    int can_ok = (ok && st_can.cb_count == 1 && st_can.last_err.domain == 0 &&
                  st_can.last_err.error == 0 && st_can.retain_count == st_can.release_count);
    snprintf(detail, sizeof(detail), "start=%d cb=%d err=(%d,%d) balanced=%d", ok ? 1 : 0,
             st_can.cb_count, (int)st_can.last_err.domain, (int)st_can.last_err.error,
             st_can.retain_count == st_can.release_count ? 1 : 0);
    record_check("async_cancel_resolution", can_ok, detail);

    /* 17. Unschedule prevents callback delivery until rescheduled */
    host_client_state_t st_un;
    memset(&st_un, 0, sizeof(st_un));
    st_un.stop_rl = 1;
    CFHostRef h_un = CFHostCreateWithName(kCFAllocatorDefault, CFSTR("127.0.0.1"));
    st_un.expected_host = h_un;
    CFHostClientContext ctx_un = {0, &st_un, host_ctx_retain, host_ctx_release, NULL};
    CFHostSetClient(h_un, host_async_cb, &ctx_un);
    CFHostScheduleWithRunLoop(h_un, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostUnscheduleFromRunLoop(h_un, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    ok = CFHostStartInfoResolution(h_un, kCFHostAddresses, &err);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.15, false);
    int cb_while_unscheduled = st_un.cb_count;
    CFHostScheduleWithRunLoop(h_un, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    pump_until(&st_un.cb_count, kCFRunLoopDefaultMode, 40);
    CFHostUnscheduleFromRunLoop(h_un, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFHostSetClient(h_un, NULL, NULL);
    CFRelease(h_un);
    int un_ok = (ok && cb_while_unscheduled == 0 && st_un.cb_count == 1 &&
                 st_un.retain_count == st_un.release_count);
    snprintf(detail, sizeof(detail), "start=%d cb_unsched=%d cb_resched=%d balanced=%d", ok ? 1 : 0,
             cb_while_unscheduled, st_un.cb_count,
             st_un.retain_count == st_un.release_count ? 1 : 0);
    record_check("async_unschedule_reschedule", un_ok, detail);

    CFRelease(h_copy);
    CFRelease(h_inv);
    CFRelease(h_addr);
    CFRelease(addr_data);
    CFRelease(h_local);
    CFRelease(h_name);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-CFHOST-DONE\n");
    return g_fails ? 1 : 0;
}
