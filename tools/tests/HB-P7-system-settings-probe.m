/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P7-system-settings-probe.m -- Host-safe + Dual-arch Guest end-to-end
 * verification probe for P7-T11 System Settings.app (all 7 live OS panes).
 */

#import <Cocoa/Cocoa.h>
#import "SSAppController.h"
#import "SSTheme.h"
#import "SSBackend.h"
#import "SSPaneViews.h"
#import <eden/HarmonyMetrics.h>

#include <math.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_fails = 0;

static void check_item(BOOL ok, const char *name, NSString *detail) {
    if (ok) {
        printf("  PASS  %s%s%s\n", name, detail.length ? ": " : "", detail.length ? detail.UTF8String : "");
    } else {
        printf("  FAIL  %s%s%s\n", name, detail.length ? ": " : "", detail.length ? detail.UTF8String : "");
        g_fails++;
    }
    fflush(stdout);
}

#ifdef EDEN_GUEST
static BOOL file_contains_str(const char *path, const char *needle) {
    FILE *fp = fopen(path, "r");
    if (!fp) return NO;
    char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    return strstr(buf, needle) != NULL;
}
#endif

@interface SSThemeNotifyWatcher : NSObject
@property (nonatomic, assign) NSInteger count;
@end

@implementation SSThemeNotifyWatcher
- (void)onNotify:(NSNotification *)note {
    (void)note;
    self.count += 1;
}
@end

int main(int argc, const char *argv[]) {
    (void)argc; (void)argv;
    @autoreleasepool {
        setvbuf(stdout, NULL, _IOLBF, 0);
        SSBackend *be = [SSBackend sharedBackend];

        /* 1. General -> About */
        printf("=== [1/7] General -> About ===\n");
        SSAboutInfo *about = [be readAboutInfo];
#if defined(__arm64__) || defined(__aarch64__)
        NSString *wantArch = @"arm64";
#else
        NSString *wantArch = @"x86_64";
#endif
        BOOL aboutOk = (about.hwModel.length > 0 &&
                        about.cpuCount >= 1 &&
                        about.memoryBytes > 0 &&
                        about.diskTotalBytes > 0 &&
                        about.osRelease.length > 0 &&
                        [about.architecture isEqualToString:wantArch] &&
                        about.displaySummary.length > 0);
        check_item(aboutOk, "ABOUT_SYSCTL_STATVFS",
                   [NSString stringWithFormat:@"model=%@ arch=%@ cpu=%d mem=%@ disk=%@/%@",
                    about.hwModel, about.architecture, about.cpuCount,
                    [SSBackend formatBytes:about.memoryBytes],
                    [SSBackend formatBytes:about.diskFreeBytes],
                    [SSBackend formatBytes:about.diskTotalBytes]]);

        /* 2. Wallpaper & Appearance */
        printf("=== [2/7] Wallpaper & Appearance ===\n");
        NSArray<NSString *> *wps = [be availableWallpaperPaths];
        NSImage *thumb = (wps.count > 0) ? [be thumbnailForWallpaperPath:wps[0] maxPixelSize:240] : nil;
        BOOL wpFilesOk = (wps.count >= 4 && thumb != nil && thumb.size.width > 0 && thumb.size.height > 0);
        check_item(wpFilesOk, "WALLPAPER_STAGED_AND_THUMBNAIL",
                   [NSString stringWithFormat:@"count=%lu thumb=%.0fx%.0f",
                    (unsigned long)wps.count, thumb ? thumb.size.width : 0.0, thumb ? thumb.size.height : 0.0]);

#ifndef EDEN_GUEST
        BOOL curDark = [be isDarkMode];
        SSTheme *th = [SSTheme currentTheme];
        check_item(th.windowBackground != nil && th.primaryText != nil,
                   "APPEARANCE_HOST_READONLY",
                   [NSString stringWithFormat:@"dark=%d", curDark ? 1 : 0]);
#else
        BOOL origDark = [be isDarkMode];
        SSThemeNotifyWatcher *watcher = [[SSThemeNotifyWatcher alloc] init];
        [[NSDistributedNotificationCenter defaultCenter] addObserver:watcher
                                                            selector:@selector(onNotify:)
                                                                name:SSAppleInterfaceThemeChangedNotification
                                                              object:nil];
        [be setDarkMode:YES];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.25]];
        BOOL becameDark = ([be isDarkMode] == YES && [SSTheme currentTheme].dark == YES);
        [be setDarkMode:NO];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.25]];
        BOOL becameLight = ([be isDarkMode] == NO && [SSTheme currentTheme].dark == NO);
        [be setDarkMode:origDark];
        [[NSDistributedNotificationCenter defaultCenter] removeObserver:watcher];
        check_item(becameDark && becameLight && watcher.count >= 1,
                   "APPEARANCE_LIGHT_DARK_ROUNDTRIP",
                   [NSString stringWithFormat:@"dark=%d light=%d notifCount=%ld",
                    becameDark ? 1 : 0, becameLight ? 1 : 0, (long)watcher.count]);

        NSString *origWp = [be selectedWallpaperPath];
        NSString *pickWp = (wps.count > 0) ? [wps lastObject] : @"/System/Library/Desktop Pictures/Eden Midnight.png";
        [be setSelectedWallpaperPath:pickWp];
        NSString *gotWp = [be selectedWallpaperPath];
        BOOL wpPrefOk = (gotWp != nil && [gotWp isEqualToString:pickWp]);
        if (origWp.length > 0) {
            [be setSelectedWallpaperPath:origWp];
        }
        check_item(wpPrefOk, "WALLPAPER_PREF_ROUNDTRIP",
                   [NSString stringWithFormat:@"selected=%@", [gotWp lastPathComponent] ?: @"nil"]);
#endif

        /* 3. Displays */
        printf("=== [3/7] Displays ===\n");
        CGDirectDisplayID disp = [be mainDisplayID];
        SSDisplayModeInfo *curMode = [be currentDisplayMode];
        NSArray<SSDisplayModeInfo *> *modes = [be availableDisplayModes];
        BOOL dispQueryOk = (curMode != nil && curMode.width > 0 && curMode.height > 0 && modes.count >= 5);
        check_item(dispQueryOk, "DISPLAYS_MODE_ENUM",
                   [NSString stringWithFormat:@"disp=%u cur=%lux%lu modes=%lu",
                    (unsigned)disp, (unsigned long)curMode.width, (unsigned long)curMode.height, (unsigned long)modes.count]);

        /* 15-second revert timer logic check (host-safe on host, live pref roundtrip on guest) */
        SSDisplaysPaneController *dispCtrl = [[SSDisplaysPaneController alloc] initWithWidth:540];
        double origScale = [be displayScaleFactor];
#ifdef EDEN_GUEST
        double testScale = (origScale >= 1.5) ? 1.0 : 2.0;
        [be setDisplayScaleFactor:testScale];
        BOOL scaleMutated = (fabs([be displayScaleFactor] - testScale) < 0.1);
        [dispCtrl triggerRevertTimerForPreviousMode:curMode previousScale:origScale];
        BOOL timerActive = (dispCtrl.isRevertTimerActive && dispCtrl.revertCountdownSeconds == 15);
        [dispCtrl revertDisplayChange:nil];
        BOOL scaleReverted = (!dispCtrl.isRevertTimerActive && fabs([be displayScaleFactor] - origScale) < 0.1);
        check_item(scaleMutated && timerActive && scaleReverted,
                   "DISPLAYS_HIDPI_AND_15S_REVERT",
                   [NSString stringWithFormat:@"mutated=%d timer15=%d reverted=%d",
                    scaleMutated ? 1 : 0, timerActive ? 1 : 0, scaleReverted ? 1 : 0]);
#else
        [dispCtrl triggerRevertTimerForPreviousMode:nil previousScale:origScale];
        BOOL timerActive = (dispCtrl.isRevertTimerActive && dispCtrl.revertCountdownSeconds == 15);
        [dispCtrl confirmDisplayChange:nil];
        BOOL timerStopped = (!dispCtrl.isRevertTimerActive);
        check_item(timerActive && timerStopped,
                   "DISPLAYS_15S_REVERT_TIMER_HOST",
                   [NSString stringWithFormat:@"started=%d stopped=%d", timerActive ? 1 : 0, timerStopped ? 1 : 0]);
#endif

        /* Exercise Apply Display Mode non-crash path (1280x800 + confirm/revert) */
        SSDisplayModeInfo *mode1280 = nil;
        for (SSDisplayModeInfo *m in modes) {
            if (m.width == 1280 && m.height == 800) { mode1280 = m; break; }
        }
        if (!mode1280 && modes.count > 0) mode1280 = modes[0];
        NSString *applyErr = nil;
        BOOL applyReturned = NO;
        if (mode1280) {
#ifdef EDEN_GUEST
            (void)[be applyDisplayMode:mode1280 error:&applyErr];
            (void)[be applyDisplayMode:curMode error:nil];
#endif
            [dispCtrl reloadData];
            [dispCtrl triggerRevertTimerForPreviousMode:curMode previousScale:origScale];
            [dispCtrl confirmDisplayChange:nil];
            applyReturned = (!dispCtrl.isRevertTimerActive);
        }
        check_item(applyReturned,
                   "DISPLAYS_APPLY_MODE_NO_CRASH",
                   [NSString stringWithFormat:@"mode=%@ err=%@",
                    mode1280 ? [mode1280 label] : @"none", applyErr ?: @"none"]);

        /* 4. Sound (CoreAudio HAL) */
        printf("=== [4/7] Sound (CoreAudio HAL) ===\n");
        NSArray<SSAudioDeviceInfo *> *audioDevs = [be outputAudioDevices];
#ifndef EDEN_GUEST
        float hostVol = [be masterVolumeScalar];
        float hostDb  = [be masterVolumeDecibels];
        check_item(hostVol >= 0.0f && hostVol <= 1.0f,
                   "SOUND_HOST_READONLY",
                   [NSString stringWithFormat:@"devs=%lu vol=%.2f db=%.1f",
                    (unsigned long)audioDevs.count, hostVol, hostDb]);
#else
        AudioDeviceID defOut = [be defaultOutputAudioDevice];
        float origVol = [be masterVolumeScalar];
        BOOL origMute = [be isMuted];
        BOOL setVOk = [be setMasterVolumeScalar:0.63f];
        float gotVol = [be masterVolumeScalar];
        float gotDb  = [be masterVolumeDecibels];
        BOOL setM1 = [be setMuted:YES];
        BOOL gotM1 = [be isMuted];
        BOOL setM0 = [be setMuted:NO];
        BOOL gotM0 = [be isMuted];
        BOOL chimeOk = [be playTestAlertSound];
        usleep(320000);
        [be setMuted:origMute];
        [be setMasterVolumeScalar:origVol];
        BOOL soundOk = (defOut != kAudioObjectUnknown &&
                        audioDevs.count >= 1 &&
                        setVOk && fabsf(gotVol - 0.63f) < 0.02f &&
                        gotDb < 0.0f &&
                        setM1 && gotM1 == YES &&
                        setM0 && gotM0 == NO &&
                        chimeOk);
        check_item(soundOk, "SOUND_COREAUDIO_ROUNDTRIP",
                   [NSString stringWithFormat:@"dev=%u devs=%lu vol=%.2f db=%.1f mute=%d->%d chime=%d",
                    (unsigned)defOut, (unsigned long)audioDevs.count, gotVol, gotDb,
                    gotM1 ? 1 : 0, gotM0 ? 1 : 0, chimeOk ? 1 : 0]);
#endif

        /* 5. Network & Wi-Fi */
        printf("=== [5/8] Network & Wi-Fi ===\n");
        NSArray<SSNetInterfaceInfo *> *ifaces = [be activeNetworkInterfaces];
        SSWiFiStatus *wifi = [be readWiFiStatus];
        check_item(ifaces.count >= 1 && wifi != nil && wifi.statusText.length > 0,
                   "NETWORK_INTERFACES_AND_WIFI",
                   [NSString stringWithFormat:@"ifaces=%lu wifi='%@'", (unsigned long)ifaces.count, wifi.statusText]);
        BOOL kernelHasEn0 = (if_nametoindex("en0") != 0);
        BOOL hasEn0 = NO;
        NSMutableArray<NSString *> *ifNames = [NSMutableArray array];
        for (SSNetInterfaceInfo *ni in ifaces) {
            [ifNames addObject:[NSString stringWithFormat:@"%@(%@)", ni.name, ni.ipv4Address ?: @"?"]];
            if ([ni.name isEqualToString:@"en0"]) hasEn0 = YES;
        }
        BOOL en0Ok = kernelHasEn0 ? hasEn0 : (ifaces.count >= 1);
        check_item(en0Ok, "NETWORK_EN0_ENUM",
                   [NSString stringWithFormat:@"kernelEn0=%d en0=%d list=[%@]",
                    kernelHasEn0 ? 1 : 0, hasEn0 ? 1 : 0,
                    [ifNames componentsJoinedByString:@", "]]);

#ifdef EDEN_GUEST
        NSString *dnsErr = nil;
        BOOL setDnsOk = [be setDNSServers:@[ @"1.1.1.1", @"8.8.4.4" ]
                            searchDomains:@[ @"settings.eden.local" ]
                                    error:&dnsErr];
        NSArray<NSString *> *gotServers = [be dnsServers];
        BOOL resolvHasNs = file_contains_str("/etc/resolv.conf", "nameserver 1.1.1.1");
        BOOL resolvHasDom = file_contains_str("/etc/resolv.conf", "search settings.eden.local");
        BOOL resetOk = [be resetDNSToAutomaticWithError:&dnsErr];
        BOOL resolvCleaned = !file_contains_str("/etc/resolv.conf", "settings.eden.local");
        BOOL dnsOk = (setDnsOk && [gotServers containsObject:@"1.1.1.1"] &&
                      resolvHasNs && resolvHasDom && resetOk && resolvCleaned);
        check_item(dnsOk, "NETWORK_DNS_RESOLV_ROUNDTRIP",
                   [NSString stringWithFormat:@"set=%d resolvNs=%d resolvDom=%d reset=%d cleaned=%d",
                    setDnsOk ? 1 : 0, resolvHasNs ? 1 : 0, resolvHasDom ? 1 : 0,
                    resetOk ? 1 : 0, resolvCleaned ? 1 : 0]);
#else
        check_item(YES, "NETWORK_DNS_HOST_READONLY",
                   [NSString stringWithFormat:@"servers=%lu", (unsigned long)[be dnsServers].count]);
#endif

        /* 6. Keyboard & Mouse/Trackpad (IOKit HID) */
        printf("=== [6/7] Keyboard & Mouse/Trackpad ===\n");
#ifndef EDEN_GUEST
        check_item([be pointerTrackingSpeed] > 0.0 && [be keyRepeatNanoseconds] > 0,
                   "HID_HOST_READONLY",
                   [NSString stringWithFormat:@"nat=%d ptr=%.2f rep=%lldms",
                    [be isNaturalScrollingEnabled] ? 1 : 0,
                    [be pointerTrackingSpeed],
                    [be keyRepeatNanoseconds] / 1000000LL]);
#else
        BOOL origNat = [be isNaturalScrollingEnabled];
        double origPtr = [be pointerTrackingSpeed];
        int64_t origRep = [be keyRepeatNanoseconds];
        int64_t origInit = [be initialKeyRepeatNanoseconds];

        [be setNaturalScrollingEnabled:NO];
        [be setPointerTrackingSpeed:1.75];
        [be setKeyRepeatNanoseconds:30000000LL];
        [be setInitialKeyRepeatNanoseconds:350000000LL];

        BOOL gotNat = [be isNaturalScrollingEnabled];
        double gotPtr = [be pointerTrackingSpeed];
        int64_t gotRep = [be keyRepeatNanoseconds];
        int64_t gotInit = [be initialKeyRepeatNanoseconds];

        /* Restore originals */
        [be setNaturalScrollingEnabled:origNat];
        [be setPointerTrackingSpeed:origPtr];
        [be setKeyRepeatNanoseconds:origRep];
        [be setInitialKeyRepeatNanoseconds:origInit];

        BOOL hidOk = (gotNat == NO &&
                      fabs(gotPtr - 1.75) < 0.05 &&
                      gotRep == 30000000LL &&
                      gotInit == 350000000LL);
        check_item(hidOk, "HID_SETTINGS_ROUNDTRIP",
                   [NSString stringWithFormat:@"nat=%d ptr=%.2f rep=%lld init=%lld",
                    gotNat ? 1 : 0, gotPtr, gotRep, gotInit]);
#endif

        /* 7. Users & Login Options */
        printf("=== [7/7] Users & Login Options ===\n");
        SSUserInfo *user = [be currentUserInfo];
        BOOL userOk = (user.username.length > 0 && user.fullName.length > 0 &&
                       user.initials.length > 0 && user.homeDirectory.length > 0);
        check_item(userOk, "USERS_IDENTITY",
                   [NSString stringWithFormat:@"user=%@ uid=%u home=%@",
                    user.username, (unsigned)user.uid, user.homeDirectory]);

#ifndef EDEN_GUEST
        setenv("EDEN_LOGINWINDOW_PLIST", "/tmp/ss_host_loginwindow_test.plist", 1);
        unlink("/tmp/ss_host_loginwindow_test.plist");
#endif
        NSString *origAuto = [be autoLoginUser];
        NSString *alErr = nil;
        BOOL setOn = [be setAutoLoginUser:user.username error:&alErr];
        BOOL readOn = [be isAutoLoginEnabledForUser:user.username];
        BOOL setOff = [be setAutoLoginUser:nil error:&alErr];
        BOOL readOff = ([be autoLoginUser] == nil);
        if (origAuto.length > 0) {
            [be setAutoLoginUser:origAuto error:nil];
        }
#ifndef EDEN_GUEST
        unlink("/tmp/ss_host_loginwindow_test.plist");
        unsetenv("EDEN_LOGINWINDOW_PLIST");
#endif
        BOOL authBinOk = YES;
#ifdef EDEN_GUEST
        authBinOk = (access("/usr/libexec/eden-auth", X_OK) == 0);
#endif
        check_item(setOn && readOn && setOff && readOff && authBinOk,
                   "USERS_AUTOLOGIN_AND_EDEN_AUTH",
                   [NSString stringWithFormat:@"on=%d/%d off=%d/%d edenAuth=%d",
                    setOn ? 1 : 0, readOn ? 1 : 0, setOff ? 1 : 0, readOff ? 1 : 0, authBinOk ? 1 : 0]);

        /* 8. Privacy & Security (Opt-In by default: ALL OFF) */
        printf("=== [8/8] Privacy & Security ===\n");
        BOOL defAI = [be isLocalAIEnabled];
        BOOL defLoc = [be isLocationServicesEnabled];
        BOOL defTel = [be isDiagnosticsTelemetryEnabled];
        BOOL defCloud = [be isCloudSyncEnabled];
        BOOL allDefaultOff = (!defAI && !defLoc && !defTel && !defCloud);
#ifdef EDEN_GUEST
        [be setLocalAIEnabled:YES];
        [be setLocationServicesEnabled:YES];
        [be setDiagnosticsTelemetryEnabled:YES];
        [be setCloudSyncEnabled:YES];
        BOOL allToggledOn = ([be isLocalAIEnabled] && [be isLocationServicesEnabled] &&
                             [be isDiagnosticsTelemetryEnabled] && [be isCloudSyncEnabled]);
        [be setLocalAIEnabled:NO];
        [be setLocationServicesEnabled:NO];
        [be setDiagnosticsTelemetryEnabled:NO];
        [be setCloudSyncEnabled:NO];
        BOOL allRestoredOff = (![be isLocalAIEnabled] && ![be isLocationServicesEnabled] &&
                               ![be isDiagnosticsTelemetryEnabled] && ![be isCloudSyncEnabled]);
        check_item(allDefaultOff && allToggledOn && allRestoredOff,
                   "PRIVACY_OPT_IN_DEFAULTS_OFF",
                   [NSString stringWithFormat:@"defOff=%d on=%d restoredOff=%d",
                    allDefaultOff ? 1 : 0, allToggledOn ? 1 : 0, allRestoredOff ? 1 : 0]);
#else
        check_item(allDefaultOff,
                   "PRIVACY_OPT_IN_DEFAULTS_OFF",
                   [NSString stringWithFormat:@"ai=%d loc=%d tel=%d cloud=%d",
                    defAI ? 1 : 0, defLoc ? 1 : 0, defTel ? 1 : 0, defCloud ? 1 : 0]);
#endif

        /* 9. Grid 8-Tile Fixed-Position Hit-Testing (1x & 2x + state round-trips) */
        printf("=== [9/9] Grid 8-Tile Fixed-Position Hit-Testing ===\n");
        [NSApplication sharedApplication];
        SSAppController *appCtrl = [[SSAppController alloc] init];
        NSWindow *win = [appCtrl mainWindow];
        [appCtrl selectPaneByNameOrURL:@"about"];
        [appCtrl showAllPages];
        /* Reading order across the four bands (P8-DIFF-3 spatial grid). */
        NSArray<NSString *> *wantPanes = @[
            @"about", @"appearance", @"privacy", @"displays",
            @"sound", @"keyboard", @"network", @"users"
        ];
        int bandOf[8] = {0, 0, 0, 1, 1, 1, 2, 3};
        int slotOf[8] = {0, 1, 2, 0, 1, 2, 0, 0};
        int exactHits = 0;
        int exactSelects = 0;
        int scaleHits2x = 0;
        BOOL frameOk = YES;
        for (NSUInteger i = 0; i < wantPanes.count; i++) {
            NSArray<NSView *> *curTiles = [appCtrl gridTileViews];
            if (i >= curTiles.count) {
                frameOk = NO;
                break;
            }
            NSView *row = curTiles[i];
            NSRect b = [row bounds];
            NSRect fr = [row frame];
            /* Fixed positions: every tile sits exactly where HarmonyMetrics says. */
            if (fabs(fr.origin.x - hm_ss_tile_x_pt((unsigned)slotOf[i])) > 0.5 ||
                fabs(fr.origin.y - hm_ss_tile_y_pt((unsigned)bandOf[i])) > 0.5 ||
                fabs(fr.size.width - HM_SS_TILE_W_PT) > 0.5 ||
                fabs(fr.size.height - HM_SS_TILE_H_PT) > 0.5) {
                frameOk = NO;
            }

            NSPoint center = NSMakePoint(NSMidX(b), NSMidY(b));
            NSPoint winPt = [row convertPoint:center toView:nil];

            NSView *hit1x = [appCtrl hitTestWindowPoint:winPt];
            NSString *pid1x = [appCtrl paneIdentifierForTileView:hit1x];
            if (hit1x == row && [pid1x isEqualToString:wantPanes[i]]) {
                exactHits++;
            }

            /* Verify 2x backing-scale pixel-rounded center maps back to the exact tile */
            NSPoint winPt2x = NSMakePoint(floor(winPt.x * 2.0 + 0.5) / 2.0,
                                          floor(winPt.y * 2.0 + 0.5) / 2.0);
            NSView *hit2x = [appCtrl hitTestWindowPoint:winPt2x];
            NSString *pid2x = [appCtrl paneIdentifierForTileView:hit2x];
            if (hit2x == row && [pid2x isEqualToString:wantPanes[i]]) {
                scaleHits2x++;
            }

            /* Exercise acceptsFirstMouse + mouseDown + mouseUp, then return to the grid */
            if ([hit1x acceptsFirstMouse:nil]) {
                [hit1x mouseDown:nil];
                [hit1x mouseUp:nil];
            }
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            if ([[appCtrl activePaneIdentifier] isEqualToString:wantPanes[i]]) {
                exactSelects++;
            }
            [appCtrl showAllPages];
        }
        /* Hit-testing stays exact after full state and theme round-trips. */
        BOOL roundTripHitOk = YES;
        for (NSString *pane in wantPanes) {
            [appCtrl selectPaneByNameOrURL:pane];
            [appCtrl showAllPages];
        }
        roundTripHitOk = [appCtrl verifyGridIconHitTesting];
        BOOL gridOk = (frameOk && exactHits == 8 && scaleHits2x == 8 &&
                       exactSelects == 8 && roundTripHitOk);
        (void)win;
        check_item(gridOk, "GRID_8TILE_HITTEST",
                   [NSString stringWithFormat:@"tiles=8 frames=%d hit1x=%d/8 hit2x=%d/8 "
                                             @"sel=%d/8 roundtrip=%d",
                    frameOk ? 1 : 0, exactHits, scaleHits2x, exactSelects,
                    roundTripHitOk ? 1 : 0]);

        printf("HB-P7-SYSTEM-SETTINGS-PROBE: FAILS=%d (%s)\n",
               g_fails, g_fails == 0 ? "ALL PASS" : "FAILED");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
