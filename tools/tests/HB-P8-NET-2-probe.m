// SPDX-License-Identifier: MPL-2.0
// HB-P8-NET-2-probe.m -- Guest verification probe for P8-NET-2:
//   1. SCDynamicStore Mach MIG CRUD + live dispatch-queue notifications (<500ms)
//   2. SCPreferences atomic XML plist persistence across sessions
//   3. NSNetService publish + NSNetServiceBrowser discover + resolve (host/port/TXT)
//   4. getaddrinfo("<hostname>.local") direct mdns routing
//   5. SCNetworkReachability live PF_ROUTE callback on NIC toggle (<500ms)

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <net/if.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int g_passes = 0;
static int g_fails = 0;

static void check_ok(const char *name, int cond, const char *detail) {
    if (cond) {
        printf("PASS: %s (%s)\n", name, detail ? detail : "ok");
        g_passes++;
    } else {
        printf("FAIL: %s (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

// ---------------------------------------------------------------------------
// 1. SCDynamicStore Mach MIG CRUD + Dispatch Queue Notification
// ---------------------------------------------------------------------------
typedef struct {
    dispatch_semaphore_t sem;
    double fired_ms;
    int saw_key;
} DSNotifyState;

static void ds_callback(SCDynamicStoreRef store, CFArrayRef changedKeys, void *info) {
    (void)store;
    DSNotifyState *st = (DSNotifyState *)info;
    st->fired_ms = now_ms();
    if (changedKeys) {
        CFIndex n = CFArrayGetCount(changedKeys);
        for (CFIndex i = 0; i < n; i++) {
            CFStringRef k = (CFStringRef)CFArrayGetValueAtIndex(changedKeys, i);
            if (k && CFEqual(k, CFSTR("State:/Eden/P8NET2/LiveKey"))) {
                st->saw_key = 1;
            }
        }
    }
    dispatch_semaphore_signal(st->sem);
}

static void test_dynamic_store(void) {
    struct stat st;
    check_ok("sc.no_legacy_plist_polling",
             stat("/var/run/eden_sc_store.plist", &st) != 0,
             "legacy /var/run/eden_sc_store.plist absent");

    DSNotifyState nst = { dispatch_semaphore_create(0), 0.0, 0 };
    SCDynamicStoreContext ctx = { 0, &nst, NULL, NULL, NULL };
    SCDynamicStoreRef reader = SCDynamicStoreCreate(NULL, CFSTR("HB-P8-NET-2-reader"), ds_callback, &ctx);
    SCDynamicStoreRef writer = SCDynamicStoreCreate(NULL, CFSTR("HB-P8-NET-2-writer"), NULL, NULL);
    check_ok("sc.mig_open", reader != NULL && writer != NULL, "SCDynamicStoreCreate via Mach MIG");
    if (!reader || !writer) return;

    // Verify configd published Global IPv4, DNS, Proxies
    CFPropertyListRef ipv4 = SCDynamicStoreCopyValue(reader, CFSTR("State:/Network/Global/IPv4"));
    CFPropertyListRef dns  = SCDynamicStoreCopyValue(reader, CFSTR("State:/Network/Global/DNS"));
    CFDictionaryRef proxies = SCDynamicStoreCopyProxies(reader);

    check_ok("sc.global_ipv4", ipv4 != NULL && CFGetTypeID(ipv4) == CFDictionaryGetTypeID(),
             ipv4 ? "State:/Network/Global/IPv4 present" : "missing");
    check_ok("sc.global_dns", dns != NULL && CFGetTypeID(dns) == CFDictionaryGetTypeID(),
             dns ? "State:/Network/Global/DNS present" : "missing");
    check_ok("sc.copy_proxies", proxies != NULL && CFGetTypeID(proxies) == CFDictionaryGetTypeID(),
             proxies ? "SCDynamicStoreCopyProxies dict present" : "missing");

    if (ipv4) CFRelease(ipv4);
    if (dns) CFRelease(dns);
    if (proxies) CFRelease(proxies);

    // Subscribe to LiveKey on a dispatch queue
    CFStringRef watchKey = CFSTR("State:/Eden/P8NET2/LiveKey");
    CFArrayRef watchArr = CFArrayCreate(NULL, (const void **)&watchKey, 1, &kCFTypeArrayCallBacks);
    Boolean setk = SCDynamicStoreSetNotificationKeys(reader, watchArr, NULL);
    dispatch_queue_t q = dispatch_queue_create("com.eden.p8net2.ds", DISPATCH_QUEUE_SERIAL);
    Boolean setq = SCDynamicStoreSetDispatchQueue(reader, q);
    CFRelease(watchArr);
    check_ok("sc.notify_arm", setk && setq, "SetNotificationKeys + SetDispatchQueue");

    // Write from second client and measure callback latency
    CFStringRef valKey = CFSTR("Sentinel");
    CFStringRef valStr = CFSTR("MachMIG-Live-42");
    CFDictionaryRef valDict = CFDictionaryCreate(NULL,
        (const void **)&valKey, (const void **)&valStr, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    double t0 = now_ms();
    Boolean wrote = SCDynamicStoreSetValue(writer, watchKey, valDict);
    long waited = dispatch_semaphore_wait(nst.sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
    double lat = (waited == 0) ? (nst.fired_ms - t0) : -1.0;

    char buf[128];
    snprintf(buf, sizeof(buf), "wrote=%d waited=%ld saw_key=%d latency=%.1fms", wrote, waited, nst.saw_key, lat);
    check_ok("sc.notify_live_mach_callback", wrote && waited == 0 && nst.saw_key && lat < 500.0, buf);

    // Read back + CopyKeyList + Remove
    CFPropertyListRef got = SCDynamicStoreCopyValue(reader, watchKey);
    int match = 0;
    if (got && CFGetTypeID(got) == CFDictionaryGetTypeID()) {
        CFStringRef s = (CFStringRef)CFDictionaryGetValue((CFDictionaryRef)got, valKey);
        if (s && CFEqual(s, valStr)) match = 1;
    }
    check_ok("sc.crud_readback", match, "CopyValue matches written value");
    if (got) CFRelease(got);

    CFArrayRef list = SCDynamicStoreCopyKeyList(reader, CFSTR("State:/Eden/P8NET2/.*"));
    int listed = (list && CFArrayGetCount(list) >= 1);
    check_ok("sc.copy_key_list", listed, "CopyKeyList matched regex");
    if (list) CFRelease(list);

    Boolean removed = SCDynamicStoreRemoveValue(writer, watchKey);
    CFPropertyListRef after = SCDynamicStoreCopyValue(reader, watchKey);
    check_ok("sc.remove_value", removed && after == NULL, "RemoveValue deleted key");
    if (after) CFRelease(after);

    SCDynamicStoreSetDispatchQueue(reader, NULL);
    CFRelease(valDict);
    CFRelease(reader);
    CFRelease(writer);
}

// ---------------------------------------------------------------------------
// 2. SCPreferences Persistence Across Sessions
// ---------------------------------------------------------------------------
static void test_scpreferences(void) {
    CFStringRef prefsID = CFSTR("com.eden.p8net2.prefs.plist");
    SCPreferencesRef p1 = SCPreferencesCreate(NULL, CFSTR("HB-P8-NET-2"), prefsID);
    check_ok("scprefs.create", p1 != NULL, "SCPreferencesCreate");
    if (!p1) return;

    Boolean locked = SCPreferencesLock(p1, true);
    Boolean setOk = SCPreferencesSetValue(p1, CFSTR("P8NET2_Key"), CFSTR("EdenPersistedValue"));
    Boolean commitOk = SCPreferencesCommitChanges(p1);
    Boolean applyOk = SCPreferencesApplyChanges(p1);
    SCPreferencesUnlock(p1);
    CFRelease(p1);

    check_ok("scprefs.commit", locked && setOk && commitOk && applyOk, "Lock+Set+Commit+Apply");

    // Reopen fresh session and verify persistence
    SCPreferencesRef p2 = SCPreferencesCreate(NULL, CFSTR("HB-P8-NET-2-verify"), prefsID);
    CFPropertyListRef val = p2 ? SCPreferencesGetValue(p2, CFSTR("P8NET2_Key")) : NULL;
    int persisted = (val && CFGetTypeID(val) == CFStringGetTypeID() &&
                     CFEqual((CFStringRef)val, CFSTR("EdenPersistedValue")));
    check_ok("scprefs.persist_across_sessions", persisted, "Reopened SCPreferences matched value");

    if (p2) {
        SCPreferencesLock(p2, true);
        SCPreferencesRemoveValue(p2, CFSTR("P8NET2_Key"));
        SCPreferencesCommitChanges(p2);
        SCPreferencesUnlock(p2);
        CFRelease(p2);
    }
}

// ---------------------------------------------------------------------------
// 3. Bonjour NSNetService + NSNetServiceBrowser + .local getaddrinfo
// ---------------------------------------------------------------------------
@interface P8BonjourDelegate : NSObject <NSNetServiceDelegate>
@property (nonatomic, assign) BOOL published;
@property (nonatomic, assign) BOOL found;
@property (nonatomic, assign) BOOL resolved;
@property (nonatomic, assign) BOOL failed;
@property (nonatomic, retain) NSNetService *discoveredService;
@property (nonatomic, copy) NSString *resolvedHost;
@property (nonatomic, assign) int resolvedPort;
@property (nonatomic, retain) NSDictionary *resolvedTXT;
@property (nonatomic, assign) NSUInteger resolvedAddrCount;
@property (nonatomic, assign) double resolveStartMs;
@property (nonatomic, assign) double resolveElapsedMs;
@end

@implementation P8BonjourDelegate
@synthesize published, found, resolved, failed, discoveredService, resolvedHost, resolvedPort, resolvedTXT, resolvedAddrCount, resolveStartMs, resolveElapsedMs;

- (void)netServiceDidPublish:(NSNetService *)sender {
    (void)sender;
    self.published = YES;
}
- (void)netService:(NSNetService *)sender didNotPublish:(NSDictionary *)errorDict {
    (void)sender;
    printf("  [bonjour] didNotPublish: %s\n", [[errorDict description] UTF8String]);
    self.failed = YES;
}
- (void)netServiceBrowser:(NSNetServiceBrowser *)browser didFindService:(NSNetService *)service moreComing:(BOOL)moreComing {
    (void)browser; (void)moreComing;
    if ([[service name] isEqualToString:@"EdenP8Net2Svc"] && !self.found) {
        self.found = YES;
        self.discoveredService = service;
        self.resolveStartMs = now_ms();
        [service setDelegate:self];
        [service resolveWithTimeout:5.0];
    }
}
- (void)netServiceBrowser:(NSNetServiceBrowser *)browser didNotSearch:(NSDictionary *)errorDict {
    (void)browser;
    printf("  [bonjour] didNotSearch: %s\n", [[errorDict description] UTF8String]);
    self.failed = YES;
}
- (void)netServiceDidResolveAddress:(NSNetService *)sender {
    self.resolveElapsedMs = now_ms() - self.resolveStartMs;
    self.resolvedHost = [sender hostName];
    self.resolvedPort = (int)[sender port];
    self.resolvedAddrCount = [[sender addresses] count];
    NSData *txt = [sender TXTRecordData];
    if (txt) {
        self.resolvedTXT = [NSNetService dictionaryFromTXTRecordData:txt];
    }
    self.resolved = YES;
}
- (void)netService:(NSNetService *)sender didNotResolve:(NSDictionary *)errorDict {
    (void)sender;
    printf("  [bonjour] didNotResolve: %s\n", [[errorDict description] UTF8String]);
    self.failed = YES;
}
@end

static void test_bonjour_and_dotlocal(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    P8BonjourDelegate *del = [[P8BonjourDelegate alloc] init];

    NSNetService *pub = [[NSNetService alloc] initWithDomain:@"local."
                                                        type:@"_eden-test._tcp."
                                                        name:@"EdenP8Net2Svc"
                                                        port:18765];
    NSDictionary *txtDict = [NSDictionary dictionaryWithObjectsAndKeys:
                             [@"2" dataUsingEncoding:NSUTF8StringEncoding], @"ver",
                             [@"p8net2" dataUsingEncoding:NSUTF8StringEncoding], @"gate",
                             nil];
    NSData *txtData = [NSNetService dataFromTXTRecordDictionary:txtDict];
    BOOL txtSet = [pub setTXTRecordData:txtData];
    check_ok("bonjour.txt_set", txtData != nil && txtSet, "TXT record encoded and set");

    [pub setDelegate:del];
    [pub publish];

    NSNetServiceBrowser *browser = [[NSNetServiceBrowser alloc] init];
    [browser setDelegate:del];
    [browser searchForServicesOfType:@"_eden-test._tcp." inDomain:@"local."];

    double t0 = now_ms();
    while (!del.resolved && !del.failed && (now_ms() - t0) < 6000.0) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    }

    check_ok("bonjour.publish", del.published, "NSNetServiceDidPublish fired");
    check_ok("bonjour.browse", del.found, "NSNetServiceBrowser found EdenP8Net2Svc");

    int txtOk = 0;
    if (del.resolvedTXT) {
        NSData *v = [del.resolvedTXT objectForKey:@"ver"];
        NSData *g = [del.resolvedTXT objectForKey:@"gate"];
        if (v && g) {
            NSString *vs = [[[NSString alloc] initWithData:v encoding:NSUTF8StringEncoding] autorelease];
            NSString *gs = [[[NSString alloc] initWithData:g encoding:NSUTF8StringEncoding] autorelease];
            if ([vs isEqualToString:@"2"] && [gs isEqualToString:@"p8net2"]) txtOk = 1;
        }
    }
    char rbuf[256];
    snprintf(rbuf, sizeof(rbuf), "resolved=%d host=%s port=%d addrs=%lu txt=%d elapsed=%.1fms",
             del.resolved,
             del.resolvedHost ? [del.resolvedHost UTF8String] : "(null)",
             del.resolvedPort,
             (unsigned long)del.resolvedAddrCount,
             txtOk,
             del.resolveElapsedMs);
    check_ok("bonjour.resolve",
             del.resolved && del.resolvedPort == 18765 && del.resolvedHost != nil &&
             del.resolvedAddrCount > 0 && txtOk && del.resolveElapsedMs < 2000.0,
             rbuf);

    // Test getaddrinfo("<hostname>.local") direct mdns routing
    char localHost[256] = {0};
    if (del.resolvedHost && [del.resolvedHost length] > 0) {
        strlcpy(localHost, [del.resolvedHost UTF8String], sizeof(localHost));
        size_t l = strlen(localHost);
        if (l > 0 && localHost[l - 1] == '.') localHost[l - 1] = '\0';
    } else {
        char hn[128] = {0};
        gethostname(hn, sizeof(hn) - 1);
        char *dot = strchr(hn, '.');
        if (dot) *dot = '\0';
        snprintf(localHost, sizeof(localHost), "%s.local", hn[0] ? hn : "localhost");
    }

    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    double g0 = now_ms();
    int grc = getaddrinfo(localHost, NULL, &hints, &res);
    double g_ms = now_ms() - g0;
    char ipbuf[64] = "(none)";
    if (grc == 0 && res && res->ai_addr) {
        struct sockaddr_in *sin = (struct sockaddr_in *)res->ai_addr;
        inet_ntop(AF_INET, &sin->sin_addr, ipbuf, sizeof(ipbuf));
        freeaddrinfo(res);
    }
    char gbuf[256];
    snprintf(gbuf, sizeof(gbuf), "host=%s rc=%d ip=%s elapsed=%.1fms", localHost, grc, ipbuf, g_ms);
    check_ok("mdns.getaddrinfo_dotlocal", grc == 0 && g_ms < 500.0, gbuf);

    [browser stop];
    [pub stop];
    [browser release];
    [pub release];
    [del release];
    [pool drain];
}

// ---------------------------------------------------------------------------
// 4. SCNetworkReachability Live PF_ROUTE Callback (<500ms)
// ---------------------------------------------------------------------------
typedef struct {
    dispatch_semaphore_t sem;
    SCNetworkReachabilityFlags last_flags;
    double fired_ms;
    int count;
} ReachState;

static void reach_cb(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags flags, void *info) {
    (void)target;
    ReachState *rs = (ReachState *)info;
    rs->last_flags = flags;
    rs->fired_ms = now_ms();
    rs->count++;
    dispatch_semaphore_signal(rs->sem);
}

static int set_iface_up(const char *ifname, int up) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
    if (ioctl(fd, SIOCGIFFLAGS, &ifr) != 0) {
        close(fd);
        return -2;
    }
    if (up) ifr.ifr_flags |= IFF_UP;
    else    ifr.ifr_flags &= ~IFF_UP;
    int rc = ioctl(fd, SIOCSIFFLAGS, &ifr);
    close(fd);
    return rc;
}

static void test_reachability_live(void) {
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_len = sizeof(dst);
    dst.sin_family = AF_INET;
    inet_pton(AF_INET, "1.1.1.1", &dst.sin_addr);

    SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithAddress(NULL, (const struct sockaddr *)&dst);
    check_ok("reach.create", r != NULL, "SCNetworkReachabilityCreateWithAddress(1.1.1.1)");
    if (!r) return;

    SCNetworkReachabilityFlags f0 = 0;
    Boolean got0 = SCNetworkReachabilityGetFlags(r, &f0);
    char b0[128];
    snprintf(b0, sizeof(b0), "got=%d flags=0x%x", got0, (unsigned)f0);
    check_ok("reach.initial_reachable", got0 && (f0 & kSCNetworkReachabilityFlagsReachable), b0);

    ReachState rs = { dispatch_semaphore_create(0), f0, 0.0, 0 };
    SCNetworkReachabilityContext rctx = { 0, &rs, NULL, NULL, NULL };
    Boolean cbOk = SCNetworkReachabilitySetCallback(r, reach_cb, &rctx);
    dispatch_queue_t rq = dispatch_queue_create("com.eden.p8net2.reach", DISPATCH_QUEUE_SERIAL);
    Boolean qOk = SCNetworkReachabilitySetDispatchQueue(r, rq);
    check_ok("reach.arm_dispatch_queue", cbOk && qOk, "SetCallback + SetDispatchQueue");

    // Determine PrimaryInterface from State:/Network/Global/IPv4 (en0 on amd64, en1 on arm64)
    char primaryIf[32] = "en0";
    SCDynamicStoreRef tmpStore = SCDynamicStoreCreate(NULL, CFSTR("HB-P8-NET-2-if"), NULL, NULL);
    if (tmpStore) {
        CFPropertyListRef gv4 = SCDynamicStoreCopyValue(tmpStore, CFSTR("State:/Network/Global/IPv4"));
        if (gv4 && CFGetTypeID(gv4) == CFDictionaryGetTypeID()) {
            CFStringRef pif = (CFStringRef)CFDictionaryGetValue((CFDictionaryRef)gv4, CFSTR("PrimaryInterface"));
            if (pif && CFGetTypeID(pif) == CFStringGetTypeID()) {
                CFStringGetCString(pif, primaryIf, sizeof(primaryIf), kCFStringEncodingUTF8);
            }
        }
        if (gv4) CFRelease(gv4);
        CFRelease(tmpStore);
    }

    // Toggle primary NIC down via SIOCSIFFLAGS to trigger a real PF_ROUTE change
    double t0 = now_ms();
    int rc_down = set_iface_up(primaryIf, 0);
    long w = dispatch_semaphore_wait(rs.sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
    double lat = (w == 0) ? (rs.fired_ms - t0) : -1.0;

    char b1[160];
    snprintf(b1, sizeof(b1), "if=%s rc_down=%d waited=%ld flags=0x%x count=%d latency=%.1fms",
             primaryIf, rc_down, w, (unsigned)rs.last_flags, rs.count, lat);
    check_ok("reach.live_callback_on_nic_down",
             w == 0 && !(rs.last_flags & kSCNetworkReachabilityFlagsReachable) && lat < 500.0,
             b1);

    // Restore primary NIC up
    (void)set_iface_up(primaryIf, 1);

    SCNetworkReachabilitySetDispatchQueue(r, NULL);
    CFRelease(r);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    printf("=== HB-P8-NET-2-probe starting ===\n");
    test_dynamic_store();
    test_scpreferences();
    test_bonjour_and_dotlocal();
    test_reachability_live();
    printf("=== HB-P8-NET-2-probe summary: PASSES=%d FAILS=%d ===\n", g_passes, g_fails);
    return (g_fails == 0) ? 0 : 1;
}
