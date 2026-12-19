/* SPDX-License-Identifier: MPL-2.0 */
/* HB-P7-session-settings-stress-probe.m — Dual-arch stress probe for P7-T20:
 *   - Control socket client for /var/run/eden-loginwindow.sock (--cmd)
 *   - Monotonic clock helper (--now-ms)
 *   - Persistent gui/<uid> session agent (--user-agent <ready_file>)
 *   - SkyLight choreography & session-reset telemetry (--skylight-stats)
 *   - Cycle 1 live System Settings mutations (--cycle1-mutate)
 *   - Cycle 2 persistence verification & daemon re-bind revert (--cycle2-verify-and-revert)
 */

#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <dlfcn.h>
#import <errno.h>
#import <fcntl.h>
#import <math.h>
#import <signal.h>
#import <stdint.h>
#import <stdio.h>
#import <stdlib.h>
#import <string.h>
#import <sys/socket.h>
#import <sys/un.h>
#import <time.h>
#import <unistd.h>

#import "SSBackend.h"
#import "SSTheme.h"

#define LW_CTRL_SOCK_PATH "/var/run/eden-loginwindow.sock"

typedef struct {
    uint64_t frames_total;
    uint64_t p99_us;
    uint32_t last_dirty_rects;
    uint32_t max_dirty_rects;
    uint64_t last_teardown_us;
    uint32_t dark_mode;
    float    backing_scale;
    uint32_t scale_changes;
    uint64_t anim_frames;
    uint32_t anim_active;
    uint32_t shield_active;
    uint32_t shield_blocked_events;
    uint32_t session_resets;
    uint32_t active_windows;
    uint32_t active_surfaces;
} ProbeSLSChoreographyStats;

typedef int (*ProbeSLSMainConnFn)(void);
typedef int (*ProbeSLSGetChoreographyStatsFn)(int, ProbeSLSChoreographyStats *);

static void *probe_sl_sym(const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (sym) return sym;
    static void *sHandle = NULL;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sHandle = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight",
                         RTLD_LAZY | RTLD_LOCAL);
    });
    return sHandle ? dlsym(sHandle, name) : NULL;
}

static BOOL probe_read_skylight_stats(int *outCid, ProbeSLSChoreographyStats *outStats) {
    ProbeSLSMainConnFn mainConn = (ProbeSLSMainConnFn)probe_sl_sym("SLSMainConnectionID");
    ProbeSLSGetChoreographyStatsFn getStats =
        (ProbeSLSGetChoreographyStatsFn)probe_sl_sym("SLSGetChoreographyStats");
    if (!mainConn || !getStats) return NO;
    int cid = mainConn();
    if (outCid) *outCid = cid;
    if (cid == 0) return NO;
    memset(outStats, 0, sizeof(*outStats));
    return (getStats(cid, outStats) == 0);
}

static int64_t probe_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static int send_lw_cmd(const char *cmd) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        fprintf(stderr, "socket failed: %d\n", errno);
        return 2;
    }
    struct timeval tv = { .tv_sec = 10, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, LW_CTRL_SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        fprintf(stderr, "connect(%s) failed: %d\n", LW_CTRL_SOCK_PATH, errno);
        close(fd);
        return 3;
    }

    size_t len = strlen(cmd);
    char line[256];
    if (len + 2 > sizeof(line)) len = sizeof(line) - 2;
    memcpy(line, cmd, len);
    line[len] = '\n';
    line[len + 1] = '\0';
    if (write(fd, line, len + 1) < 0) {
        close(fd);
        return 4;
    }

    char resp[512];
    ssize_t n = read(fd, resp, sizeof(resp) - 1);
    close(fd);
    if (n <= 0) {
        fprintf(stderr, "empty response\n");
        return 5;
    }
    resp[n] = '\0';
    fputs(resp, stdout);
    fflush(stdout);
    return 0;
}

static volatile sig_atomic_t g_agent_stop = 0;
static void on_agent_term(int sig) {
    (void)sig;
    g_agent_stop = 1;
}

static int run_user_agent(const char *ready_file) {
    signal(SIGTERM, on_agent_term);
    signal(SIGINT, on_agent_term);
    if (ready_file && ready_file[0]) {
        FILE *f = fopen(ready_file, "w");
        if (f) {
            fprintf(f, "pid=%d uid=%u\n", (int)getpid(), (unsigned)getuid());
            fclose(f);
        }
    }
    while (!g_agent_stop) {
        usleep(50000);
    }
    return 0;
}

static void pump_runloop(double seconds) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:seconds];
    [[NSRunLoop currentRunLoop] runUntilDate:until];
}

@interface ProbeNotifCatcher : NSObject
@property (nonatomic, assign) int count;
@property (nonatomic, copy) NSString *lastStyle;
- (void)onThemeChanged:(NSNotification *)note;
@end

@implementation ProbeNotifCatcher
- (void)onThemeChanged:(NSNotification *)note {
    self.count++;
    id st = note.userInfo[@"AppleInterfaceStyle"];
    if ([st isKindOfClass:[NSString class]]) {
        self.lastStyle = (NSString *)st;
    }
}
@end

static int run_cycle1_mutations(void) {
    int fails = 0;
    SSBackend *be = [SSBackend sharedBackend];

    /* 1. Appearance Light -> Dark + AppleInterfaceThemeChangedNotification + cfprefsd */
    [be setDarkMode:NO];
    pump_runloop(0.15);

    ProbeNotifCatcher *catcher = [[ProbeNotifCatcher alloc] init];
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:catcher
           selector:@selector(onThemeChanged:)
               name:SSAppleInterfaceThemeChangedNotification
             object:nil];

    [be setDarkMode:YES];
    pump_runloop(0.45);

    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef rawStyle = CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"),
                                                        kCFPreferencesAnyApplication,
                                                        kCFPreferencesCurrentUser,
                                                        kCFPreferencesAnyHost);
    BOOL cfDark = NO;
    if (rawStyle) {
        if (CFGetTypeID(rawStyle) == CFStringGetTypeID()) {
            cfDark = (CFStringCompare((CFStringRef)rawStyle, CFSTR("Dark"), 0) == kCFCompareEqualTo);
        }
        CFRelease(rawStyle);
    }
    BOOL darkOk = ([be isDarkMode] && cfDark && catcher.count >= 1);

    int cid = 0;
    ProbeSLSChoreographyStats sls;
    BOOL slsOk = probe_read_skylight_stats(&cid, &sls);
    printf("C1_MUTATE_APPEARANCE=%s isDark=%d cfDark=%d notif=%d sls_ok=%d sls_dark=%u\n",
           darkOk ? "PASS" : "FAIL",
           [be isDarkMode] ? 1 : 0, cfDark ? 1 : 0, catcher.count,
           slsOk ? 1 : 0, slsOk ? sls.dark_mode : 0);
    if (!darkOk) fails++;
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:catcher];

    /* 2. Sound output gain & mute via CoreAudio HAL */
    AudioDeviceID dev = [be defaultOutputAudioDevice];
    BOOL volSet = [be setMasterVolumeScalar:0.65f];
    float volRead = [be masterVolumeScalar];
    BOOL muteOnSet = [be setMuted:YES];
    BOOL muteOnRead = [be isMuted];
    BOOL muteOffSet = [be setMuted:NO];
    BOOL muteOffRead = [be isMuted];
    BOOL soundOk = (dev != kAudioObjectUnknown && volSet && fabsf(volRead - 0.65f) < 0.08f &&
                    muteOnSet && muteOnRead && muteOffSet && !muteOffRead);
    printf("C1_MUTATE_SOUND=%s dev=%u vol=%.2f mute_on=%d mute_off=%d\n",
           soundOk ? "PASS" : "FAIL",
           (unsigned)dev, volRead, muteOnRead ? 1 : 0, muteOffRead ? 1 : 0);
    if (!soundOk) fails++;

    /* 3. Keyboard/Mouse (hidd key-repeat & natural-scroll) */
    [be setNaturalScrollingEnabled:NO];
    BOOL natRead = [be isNaturalScrollingEnabled];
    [be setKeyRepeatNanoseconds:45000000LL];
    int64_t krRead = [be keyRepeatNanoseconds];
    BOOL hidOk = (!natRead && krRead >= 30000000LL && krRead <= 60000000LL);
    printf("C1_MUTATE_HID=%s natural=%d key_repeat_ns=%lld\n",
           hidOk ? "PASS" : "FAIL", natRead ? 1 : 0, (long long)krRead);
    if (!hidOk) fails++;

    /* 4. Users/Auto-Login preference toggle + restore safe state */
    NSString *origAuto = [be autoLoginUser];
    NSString *uErr = nil;
    BOOL setAutoOk = [be setAutoLoginUser:@"eden" error:&uErr];
    NSString *readAuto = [be autoLoginUser];
    NSString *rErr = nil;
    BOOL restoreAutoOk = [be setAutoLoginUser:origAuto error:&rErr];
    NSString *afterRestore = [be autoLoginUser];
    BOOL autoRestored = (origAuto == nil) ? (afterRestore == nil) : [afterRestore isEqualToString:origAuto];
    BOOL usersOk = (setAutoOk && [readAuto isEqualToString:@"eden"] && restoreAutoOk && autoRestored);
    printf("C1_MUTATE_USERS=%s set=%d read=%s restored=%d\n",
           usersOk ? "PASS" : "FAIL",
           setAutoOk ? 1 : 0,
           readAuto ? [readAuto UTF8String] : "nil",
           autoRestored ? 1 : 0);
    if (!usersOk) fails++;

    /* 5. Displays live resolution/HiDPI scale check + clean revert */
    NSArray<SSDisplayModeInfo *> *modes = [be availableDisplayModes];
    SSDisplayModeInfo *curMode = [be currentDisplayMode];
    [be setDisplayScaleFactor:2.0];
    double scale2 = [be displayScaleFactor];
    [be setDisplayScaleFactor:1.0];
    double scale1 = [be displayScaleFactor];
    ProbeSLSChoreographyStats slsAfterDisp;
    BOOL slsPostDisp = probe_read_skylight_stats(&cid, &slsAfterDisp);
    BOOL dispOk = (modes.count >= 4 && curMode.width >= 800 && curMode.height >= 600 &&
                   fabs(scale2 - 2.0) < 0.01 && fabs(scale1 - 1.0) < 0.01 && slsPostDisp);
    printf("C1_MUTATE_DISPLAYS=%s modes=%lu cur=%lux%lu scale2=%.1f scale1=%.1f sls_scale_changes=%u\n",
           dispOk ? "PASS" : "FAIL",
           (unsigned long)modes.count,
           (unsigned long)curMode.width, (unsigned long)curMode.height,
           scale2, scale1,
           slsPostDisp ? slsAfterDisp.scale_changes : 0);
    if (!dispOk) fails++;

    printf("CYCLE1_MUTATE_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

static int run_cycle2_verify_and_revert(void) {
    int fails = 0;
    SSBackend *be = [SSBackend sharedBackend];

    /* 1. Verify Cycle 1 persisted preferences survived Logout -> Re-Login */
    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef rawStyle = CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"),
                                                        kCFPreferencesAnyApplication,
                                                        kCFPreferencesCurrentUser,
                                                        kCFPreferencesAnyHost);
    BOOL persistedDark = NO;
    if (rawStyle) {
        if (CFGetTypeID(rawStyle) == CFStringGetTypeID()) {
            persistedDark = (CFStringCompare((CFStringRef)rawStyle, CFSTR("Dark"), 0) == kCFCompareEqualTo);
        }
        CFRelease(rawStyle);
    }
    BOOL persistedNatFalse = ![be isNaturalScrollingEnabled];
    int64_t persistedKR = [be keyRepeatNanoseconds];
    BOOL persistOk = ([be isDarkMode] && persistedDark && persistedNatFalse &&
                      persistedKR >= 30000000LL && persistedKR <= 60000000LL);
    printf("C2_PERSIST_CHECK=%s isDark=%d cfDark=%d natural=%d key_repeat_ns=%lld\n",
           persistOk ? "PASS" : "FAIL",
           [be isDarkMode] ? 1 : 0, persistedDark ? 1 : 0,
           [be isNaturalScrollingEnabled] ? 1 : 0, (long long)persistedKR);
    if (!persistOk) fails++;

    /* 2. Mutate Appearance back Dark -> Light + verify distnoted + SkyLight */
    ProbeNotifCatcher *catcher = [[ProbeNotifCatcher alloc] init];
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:catcher
           selector:@selector(onThemeChanged:)
               name:SSAppleInterfaceThemeChangedNotification
             object:nil];

    [be setDarkMode:NO];
    pump_runloop(0.45);

    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef postStyle = CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"),
                                                         kCFPreferencesAnyApplication,
                                                         kCFPreferencesCurrentUser,
                                                         kCFPreferencesAnyHost);
    BOOL cfLight = (postStyle == NULL);
    if (postStyle) CFRelease(postStyle);

    int cid = 0;
    ProbeSLSChoreographyStats sls;
    BOOL slsOk = probe_read_skylight_stats(&cid, &sls);
    BOOL revertLightOk = (![be isDarkMode] && cfLight && catcher.count >= 1 && slsOk);
    printf("C2_REVERT_APPEARANCE=%s isDark=%d cfLight=%d notif=%d sls_ok=%d sls_dark=%u\n",
           revertLightOk ? "PASS" : "FAIL",
           [be isDarkMode] ? 1 : 0, cfLight ? 1 : 0, catcher.count,
           slsOk ? 1 : 0, slsOk ? sls.dark_mode : 99);
    if (!revertLightOk) fails++;
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:catcher];

    /* 3. Re-bind & mutate Sound in Cycle 2 */
    AudioDeviceID dev = [be defaultOutputAudioDevice];
    BOOL volSet = [be setMasterVolumeScalar:0.40f];
    float volRead = [be masterVolumeScalar];
    BOOL muteOn = [be setMuted:YES] && [be isMuted];
    BOOL muteOff = [be setMuted:NO] && ![be isMuted];
    BOOL soundOk = (dev != kAudioObjectUnknown && volSet && fabsf(volRead - 0.40f) < 0.08f &&
                    muteOn && muteOff);
    printf("C2_REBIND_SOUND=%s dev=%u vol=%.2f mute_roundtrip=%d\n",
           soundOk ? "PASS" : "FAIL", (unsigned)dev, volRead, (muteOn && muteOff) ? 1 : 0);
    if (!soundOk) fails++;

    /* 4. Re-bind & mutate HID in Cycle 2 */
    [be setNaturalScrollingEnabled:YES];
    BOOL natRead = [be isNaturalScrollingEnabled];
    [be setKeyRepeatNanoseconds:30000000LL];
    int64_t krRead = [be keyRepeatNanoseconds];
    BOOL hidOk = (natRead && krRead >= 15000000LL && krRead <= 45000000LL);
    printf("C2_REBIND_HID=%s natural=%d key_repeat_ns=%lld\n",
           hidOk ? "PASS" : "FAIL", natRead ? 1 : 0, (long long)krRead);
    if (!hidOk) fails++;

    printf("CYCLE2_VERIFY_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IOLBF, 0);
        if (argc < 2) {
            fprintf(stderr, "usage: %s --cmd <CMD> | --now-ms | --user-agent <file> | --skylight-stats | --cycle1-mutate | --cycle2-verify-and-revert\n", argv[0]);
            return 2;
        }
        if (strcmp(argv[1], "--now-ms") == 0) {
            printf("%lld\n", (long long)probe_now_ms());
            return 0;
        }
        if (strcmp(argv[1], "--cmd") == 0 && argc >= 3) {
            return send_lw_cmd(argv[2]);
        }
        if (strcmp(argv[1], "--user-agent") == 0) {
            return run_user_agent(argc >= 3 ? argv[2] : NULL);
        }
        if (strcmp(argv[1], "--skylight-stats") == 0) {
            int cid = 0;
            ProbeSLSChoreographyStats st;
            if (!probe_read_skylight_stats(&cid, &st)) {
                printf("SLS_STATS=ERR cid=%d\n", cid);
                return 1;
            }
            printf("SLS_STATS=OK cid=%d dark_mode=%u backing_scale=%.1f scale_changes=%u shield_active=%u session_resets=%u active_windows=%u active_surfaces=%u\n",
                   cid, st.dark_mode, st.backing_scale, st.scale_changes,
                   st.shield_active, st.session_resets, st.active_windows, st.active_surfaces);
            return 0;
        }
        if (strcmp(argv[1], "--cycle1-mutate") == 0) {
            return run_cycle1_mutations();
        }
        if (strcmp(argv[1], "--cycle2-verify-and-revert") == 0) {
            return run_cycle2_verify_and_revert();
        }
        fprintf(stderr, "unknown option: %s\n", argv[1]);
        return 2;
    }
}
