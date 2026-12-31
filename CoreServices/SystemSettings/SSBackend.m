/* SPDX-License-Identifier: MPL-2.0 */
#import "SSBackend.h"
#import "SSTheme.h"

#import <CoreFoundation/CoreFoundation.h>
#import <CoreWLAN/CoreWLAN.h>
#import <ImageIO/ImageIO.h>
#import <IOKit/IOKitLib.h>
#import <Security/Security.h>

#import <arpa/inet.h>
#import <dlfcn.h>
#import <errno.h>
#import <ifaddrs.h>
#import <math.h>
#import <net/if.h>
#import <net/if_media.h>
#import <netinet/in.h>
#import <sys/ioctl.h>
#import <sys/socket.h>
#import <notify.h>
#import <pwd.h>
#import <signal.h>
#import <stdatomic.h>
#import <stdlib.h>
#import <string.h>
#import <sys/stat.h>
#import <sys/statvfs.h>
#import <sys/sysctl.h>
#import <sys/types.h>
#import <sys/wait.h>
#import <unistd.h>

#ifndef kAudioHardwareServiceDeviceProperty_VirtualMainVolume
#define kAudioHardwareServiceDeviceProperty_VirtualMainVolume 'vmvc'
#endif

#ifndef kAudioObjectPropertyElementMain
#define kAudioObjectPropertyElementMain 0
#endif

/* Public IOGraphics display parameter API (kIODisplayBrightnessKey == "brightness"). */
extern IOReturn IODisplayGetFloatParameter(io_service_t service, IOOptionBits options,
                                           CFStringRef parameterName, float *value);
extern IOReturn IODisplaySetFloatParameter(io_service_t service, IOOptionBits options,
                                           CFStringRef parameterName, float value);

/* CGDisplayIOServicePort is absent from EdenOS CoreGraphics; resolve it only
 * when the host/runtime actually provides it, then fall back to IOFramebuffer. */
typedef io_service_t (*SS_CGDisplayIOServicePortFn)(CGDirectDisplayID);

/* Dynamic IOKit HID client bindings (exported by EdenOS IOKit.framework). */
typedef CFTypeRef (*SS_IOHIDCreateWithTypeFn)(CFAllocatorRef, int, CFDictionaryRef);
typedef CFTypeRef (*SS_IOHIDCreateSimpleFn)(CFAllocatorRef);
typedef Boolean (*SS_IOHIDSetPropFn)(CFTypeRef, CFStringRef, CFTypeRef);
typedef CFTypeRef (*SS_IOHIDCopyPropFn)(CFTypeRef, CFStringRef);

/* Dynamic SkyLight compositor bindings (exported by EdenOS SkyLight.framework). */
typedef struct SS_SLHarmonyPreferences {
    uint32_t mask;
    uint32_t theme_family;
    uint32_t accent_color;
    uint32_t enable_backdrop_blur;
    uint32_t reduce_motion;
    uint32_t increase_contrast;
    char theme_id[64];
} SS_SLHarmonyPreferences;

typedef int (*SS_SLSMainConnectionIDFn)(void);
typedef int (*SS_SLSSetAppearanceModeFn)(int, int);
typedef int (*SS_SLSGetDisplayPropertiesFn)(unsigned int, unsigned int *, unsigned int *, float *,
                                            uint32_t *, uint32_t *);
typedef int (*SS_SLSGetDisplayBackingScaleFactorFn)(unsigned int, double *);
typedef int (*SS_SLSSetDisplayBackingScaleFactorFn)(unsigned int, double);
typedef int (*SS_SLSSetHarmonyPreferencesFn)(int, const SS_SLHarmonyPreferences *);

static void *SSResolveSkyLightSymbol(const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (sym)
        return sym;
    static void *sSLHandle = NULL;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sSLHandle = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight",
                           RTLD_LAZY | RTLD_LOCAL);
    });
    return sSLHandle ? dlsym(sSLHandle, name) : NULL;
}

static const int kSSIOHIDClientTypePassive = 2;

static NSString *const kSSLoginwindowPlistPath =
    @"/Library/Preferences/com.apple.loginwindow.plist";
static NSString *const kSSDesktopPicturesDir = @"/System/Library/Desktop Pictures";
static NSString *const kSSEdenAuthPath = @"/usr/libexec/eden-auth";

/* Pure CoreFoundation <-> Foundation helpers (no toll-free bridging assumptions). */
static CFStringRef SSCFStringCreateFromNS(NSString *str) {
    if (!str)
        return NULL;
    const char *utf8 = [str UTF8String];
    if (!utf8)
        return NULL;
    return CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
}

static NSString *SSNSStringFromCF(CFStringRef cfStr) {
    if (!cfStr || CFGetTypeID(cfStr) != CFStringGetTypeID())
        return nil;
    CFIndex len = CFStringGetLength(cfStr);
    CFIndex maxSize = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    if (maxSize <= 1)
        return @"";
    char *buf = (char *)calloc(1, (size_t)maxSize);
    if (!buf)
        return nil;
    NSString *out = nil;
    if (CFStringGetCString(cfStr, buf, maxSize, kCFStringEncodingUTF8)) {
        out = [NSString stringWithUTF8String:buf];
    }
    free(buf);
    return out;
}

static CFArrayRef SSCFStringArrayCreateFromNS(NSArray<NSString *> *arr) {
    CFMutableArrayRef cfArr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (NSString *s in arr) {
        CFStringRef cfs = SSCFStringCreateFromNS(s);
        if (cfs) {
            CFArrayAppendValue(cfArr, cfs);
            CFRelease(cfs);
        }
    }
    return cfArr;
}

static NSArray<NSString *> *SSNSStringArrayFromCF(CFArrayRef cfArr) {
    NSMutableArray<NSString *> *out = [NSMutableArray array];
    if (!cfArr || CFGetTypeID(cfArr) != CFArrayGetTypeID())
        return out;
    CFIndex n = CFArrayGetCount(cfArr);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef elem = CFArrayGetValueAtIndex(cfArr, i);
        if (elem && CFGetTypeID(elem) == CFStringGetTypeID()) {
            NSString *s = SSNSStringFromCF((CFStringRef)elem);
            if (s.length > 0)
                [out addObject:s];
        }
    }
    return out;
}

/* ---- Model implementations ---- */

@implementation SSAboutInfo
@end

@implementation SSDisplayModeInfo

- (void)dealloc {
    if (_nativeMode != NULL) {
        CGDisplayModeRelease(_nativeMode);
        _nativeMode = NULL;
    }
}

- (NSString *)label {
    if (self.refreshRate >= 1.0) {
        return [NSString stringWithFormat:@"%lu x %lu (%.0f Hz)%@", (unsigned long)self.width,
                                          (unsigned long)self.height, self.refreshRate,
                                          self.hiDPI ? @" HiDPI" : @""];
    }
    return [NSString stringWithFormat:@"%lu x %lu%@", (unsigned long)self.width,
                                      (unsigned long)self.height, self.hiDPI ? @" HiDPI" : @""];
}

@end

@implementation SSAudioDeviceInfo
@end

@implementation SSNetInterfaceInfo
@end

@implementation SSWiFiStatus
@end

@implementation SSUserInfo
@end

@implementation SSBatteryInfo
@end

/* ---- CoreAudio chime & listener state ---- */

typedef struct {
    double phase1;
    double phase2;
    uint32_t sampleIndex;
    uint32_t totalSamples;
    double sampleRate;
} SSChimeState;

static OSStatus SSChimeIOProc(AudioObjectID inDevice, const AudioTimeStamp *inNow,
                              const AudioBufferList *inInputData, const AudioTimeStamp *inInputTime,
                              AudioBufferList *outOutputData, const AudioTimeStamp *inOutputTime,
                              void *inClientData) {
    (void)inDevice;
    (void)inNow;
    (void)inInputData;
    (void)inInputTime;
    (void)inOutputTime;
    SSChimeState *st = (SSChimeState *)inClientData;
    if (!st || !outOutputData || outOutputData->mNumberBuffers < 1) {
        return kAudioHardwareNoError;
    }
    float *buf = (float *)outOutputData->mBuffers[0].mData;
    UInt32 nbytes = outOutputData->mBuffers[0].mDataByteSize;
    UInt32 nch = outOutputData->mBuffers[0].mNumberChannels;
    if (!buf || nch == 0) {
        return kAudioHardwareNoError;
    }
    UInt32 frames = nbytes / (nch * sizeof(float));
    double step1 = 2.0 * M_PI * 880.0 / st->sampleRate;
    double step2 = 2.0 * M_PI * 1318.5 / st->sampleRate;

    for (UInt32 f = 0; f < frames; f++) {
        float s = 0.0f;
        if (st->sampleIndex < st->totalSamples) {
            double progress = (double)st->sampleIndex / (double)st->totalSamples;
            double env = sin(M_PI * progress);
            double wave = 0.65 * sin(st->phase1) + 0.35 * sin(st->phase2);
            s = (float)(0.28 * env * wave);
            st->phase1 += step1;
            st->phase2 += step2;
            st->sampleIndex++;
        }
        for (UInt32 c = 0; c < nch; c++) {
            buf[f * nch + c] = s;
        }
    }
    return kAudioHardwareNoError;
}

static OSStatus SSAudioListenerProc(AudioObjectID obj, UInt32 nAddr,
                                    const AudioObjectPropertyAddress *addrs, void *clientData) {
    (void)obj;
    (void)nAddr;
    (void)addrs;
    SSBackend *backend = (__bridge SSBackend *)clientData;
    if (!backend)
        return kAudioHardwareNoError;
    dispatch_async(dispatch_get_main_queue(), ^{
        [backend performSelector:@selector(_fireAudioListenerCallback)];
    });
    return kAudioHardwareNoError;
}

/* ---- SSBackend ---- */

@interface SSBackend () {
    AudioDeviceID _listenedDevice;
    BOOL _audioListenerInstalled;
    void (^_audioCallback)(void);

    SS_IOHIDCreateWithTypeFn _hidCreateWithType;
    SS_IOHIDCreateSimpleFn _hidCreateSimple;
    SS_IOHIDSetPropFn _hidSetProp;
    SS_IOHIDCopyPropFn _hidCopyProp;
    BOOL _hidSymbolsResolved;
}
- (io_service_t)_copyBrightnessServiceWithValue:(float *)outValue;
@end

@implementation SSBackend

+ (instancetype)sharedBackend {
    static SSBackend *sShared = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sShared = [[SSBackend alloc] init];
    });
    return sShared;
}

- (void)dealloc {
    [self stopAudioPropertyListener];
}

- (void)_fireAudioListenerCallback {
    if (_audioCallback) {
        _audioCallback();
    }
}

/* ========================================================================= */
/* 1. General -> About                                                       */
/* ========================================================================= */

static NSString *SSSysctlString(const char *name) {
    size_t len = 0;
    if (sysctlbyname(name, NULL, &len, NULL, 0) != 0 || len == 0 || len > 1024) {
        return nil;
    }
    char *buf = (char *)calloc(1, len + 1);
    if (!buf)
        return nil;
    NSString *result = nil;
    if (sysctlbyname(name, buf, &len, NULL, 0) == 0 && buf[0] != '\0') {
        result = [NSString stringWithUTF8String:buf];
    }
    free(buf);
    return result;
}

+ (NSString *)formatBytes:(uint64_t)bytes {
    double val = (double)bytes;
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    int u = 0;
    while (val >= 1024.0 && u < 4) {
        val /= 1024.0;
        u++;
    }
    if (u == 0) {
        return [NSString stringWithFormat:@"%llu B", (unsigned long long)bytes];
    }
    return [NSString stringWithFormat:@"%.2f %s", val, units[u]];
}

static BOOL SSContainsForbiddenBranding(NSString *s) {
    if (!s || s.length == 0)
        return NO;
    NSString *low = [s lowercaseString];
    return ([low containsString:@"apple"] || [low containsString:@"ravyn"] ||
            [low hasPrefix:@"mac"]);
}

static NSString *SSCleanLegacyOSName(NSString *s, NSString *fallback) {
    if (!s || s.length == 0)
        return fallback;
    NSString *low = [s lowercaseString];
    if ([low containsString:@"ravyn"] || [low containsString:@"apple"]) {
        return fallback;
    }
    return s;
}

- (SSAboutInfo *)readAboutInfo {
    SSAboutInfo *info = [[SSAboutInfo alloc] init];
    info.osName = @"EdenOS";

#if defined(__arm64__) || defined(__aarch64__)
    info.architecture = @"arm64";
#elif defined(__x86_64__)
    info.architecture = @"x86_64";
#else
    info.architecture = SSSysctlString("hw.machine") ?: @"unknown";
#endif

    info.osRelease = SSCleanLegacyOSName(SSSysctlString("kern.osrelease"), @"Unknown");
    info.osVersion = SSCleanLegacyOSName(SSSysctlString("kern.osversion"), @"EdenOS");
    info.hostname = SSCleanLegacyOSName(SSSysctlString("kern.hostname"), @"eden-host");

    NSString *rawModel = SSSysctlString("hw.model");
    if (!rawModel || rawModel.length == 0 || SSContainsForbiddenBranding(rawModel)) {
        info.hwModel = [NSString stringWithFormat:@"EdenOS (%@)", info.architecture];
    } else {
        info.hwModel = rawModel;
    }

    int32_t ncpu = 0;
    size_t ncpuLen = sizeof(ncpu);
    if (sysctlbyname("hw.ncpu", &ncpu, &ncpuLen, NULL, 0) != 0 || ncpu <= 0) {
        ncpu = (int32_t)sysconf(_SC_NPROCESSORS_ONLN);
        if (ncpu <= 0)
            ncpu = 1;
    }
    info.cpuCount = ncpu;

    NSString *brand = SSSysctlString("machdep.cpu.brand_string");
    if (!brand || brand.length == 0 || SSContainsForbiddenBranding(brand)) {
#if defined(__arm64__) || defined(__aarch64__)
        brand = @"ARM64 Processor";
#elif defined(__x86_64__)
        brand = @"x86_64 Processor";
#else
        brand = [NSString stringWithFormat:@"%@ Processor", info.architecture];
#endif
    }
    info.cpuBrand = brand;

    uint64_t mem = 0;
    size_t memLen = sizeof(mem);
    if (sysctlbyname("hw.memsize", &mem, &memLen, NULL, 0) != 0) {
        mem = 0;
    }
    info.memoryBytes = mem;

    struct statvfs vfs;
    memset(&vfs, 0, sizeof(vfs));
    if (statvfs("/", &vfs) == 0) {
        uint64_t bsz = (uint64_t)(vfs.f_frsize ? vfs.f_frsize : vfs.f_bsize);
        info.diskTotalBytes = (uint64_t)vfs.f_blocks * bsz;
        info.diskFreeBytes = (uint64_t)vfs.f_bavail * bsz;
    }

    CGDirectDisplayID disp = CGMainDisplayID();
    CGRect bounds = CGDisplayBounds(disp);
    size_t pw = CGDisplayPixelsWide(disp);
    size_t ph = CGDisplayPixelsHigh(disp);
    if (pw == 0 || ph == 0) {
        pw = (size_t)bounds.size.width;
        ph = (size_t)bounds.size.height;
    }
    if (pw > 0 && ph > 0) {
        info.displaySummary = [NSString stringWithFormat:@"Display #%u (%lu x %lu)", (unsigned)disp,
                                                         (unsigned long)pw, (unsigned long)ph];
    } else {
        info.displaySummary = @"VirtIO / Framebuffer Display";
    }

    return info;
}

/* ========================================================================= */
/* 2. Wallpaper & Appearance                                                 */
/* ========================================================================= */

- (void)_pushHarmonyPrefsToCompositorWithMask:(uint32_t)mask
                                      themeId:(NSString *)themeId
                                  themeFamily:(uint32_t)family
                                  accentColor:(uint32_t)accent
                           enableBackdropBlur:(uint32_t)blur {
    SS_SLSMainConnectionIDFn slsMain =
        (SS_SLSMainConnectionIDFn)SSResolveSkyLightSymbol("SLSMainConnectionID");
    SS_SLSSetHarmonyPreferencesFn slsSetHarm =
        (SS_SLSSetHarmonyPreferencesFn)SSResolveSkyLightSymbol("SLSSetHarmonyPreferences");
    if (slsMain && slsSetHarm) {
        int cid = slsMain();
        if (cid != 0) {
            SS_SLHarmonyPreferences prefs;
            memset(&prefs, 0, sizeof(prefs));
            prefs.mask = mask;
            prefs.theme_family = family;
            prefs.accent_color = accent;
            prefs.enable_backdrop_blur = blur;
            if (themeId && themeId.length > 0) {
                const char *utf8 = [themeId UTF8String];
                if (utf8) {
                    snprintf(prefs.theme_id, sizeof(prefs.theme_id), "%s", utf8);
                    prefs.mask |= (1u << 6); /* SLHarmonyPrefThemeId */
                }
            }
            (void)slsSetHarm(cid, &prefs);
        }
    }
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
    [SSTheme refreshWithExplicitDarkMode:[SSTheme isDarkMode]];
    notify_post("org.edenos.harmony.themeChanged");
    [[NSDistributedNotificationCenter defaultCenter]
        postNotificationName:SSAppleInterfaceThemeChangedNotification
                      object:nil
                    userInfo:nil
          deliverImmediately:YES];
}

- (BOOL)isDarkMode {
    return [SSTheme isDarkMode];
}

- (BOOL)setDarkMode:(BOOL)dark {
    CFStringRef val = dark ? CFSTR("Dark") : NULL;
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), val, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    Boolean synced = CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                                              kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    /* Apply the explicit target mode synchronously first so System Settings finishes
       painting and flushing its own window surface BEFORE other apps (Alacritty, Dock,
       SystemUIServer) receive the broadcast and trigger compositor damage over our rect. */
    [SSTheme refreshWithExplicitDarkMode:dark];
    SS_SLSMainConnectionIDFn slsMain =
        (SS_SLSMainConnectionIDFn)SSResolveSkyLightSymbol("SLSMainConnectionID");
    SS_SLSSetAppearanceModeFn slsSetApp =
        (SS_SLSSetAppearanceModeFn)SSResolveSkyLightSymbol("SLSSetAppearanceMode");
    if (slsMain && slsSetApp) {
        int cid = slsMain();
        if (cid != 0) {
            (void)slsSetApp(cid, dark ? 1 : 0);
        }
    }
    notify_post("org.edenos.harmony.themeChanged");
    [[NSDistributedNotificationCenter defaultCenter]
        postNotificationName:SSAppleInterfaceThemeChangedNotification
                      object:nil
                    userInfo:nil
          deliverImmediately:NO];
    return synced ? YES : YES;
}

- (NSInteger)harmonyThemeFamily {
    return [SSTheme harmonyThemeFamily];
}

- (NSString *)harmonyThemeId {
    return [SSTheme harmonyThemeId];
}

- (BOOL)setHarmonyThemeId:(NSString *)themeId {
    NSString *tid = (themeId && themeId.length > 0) ? themeId : @"modern";
    uint32_t legacyFam = [[tid lowercaseString] isEqualToString:@"classic"] ? 1u : 0u;
    CFStringRef cfId = SSCFStringCreateFromNS(tid);
    if (cfId) {
        CFPreferencesSetValue(CFSTR("ThemeId"), cfId, CFSTR("org.edenos.Harmony"),
                              kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
        CFRelease(cfId);
    }
    CFStringRef val = (legacyFam == 1u) ? CFSTR("Classic") : CFSTR("Modern");
    CFPreferencesSetValue(CFSTR("ThemeFamily"), val, CFSTR("org.edenos.Harmony"),
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [self _pushHarmonyPrefsToCompositorWithMask:((1u << 0) | (1u << 6))
                                        themeId:tid
                                    themeFamily:legacyFam
                                    accentColor:(uint32_t)[self harmonyAccentColor]
                             enableBackdropBlur:[self isBackdropBlurEnabled] ? 1u : 0u];
    return YES;
}

- (BOOL)setHarmonyThemeFamily:(NSInteger)family {
    return [self setHarmonyThemeId:(family == 1 ? @"classic" : @"modern")];
}

- (NSInteger)harmonyAccentColor {
    return [SSTheme harmonyAccentColor];
}

- (BOOL)setHarmonyAccentColor:(NSInteger)accent {
    static const CFStringRef kAccentNames[6] = {CFSTR("Teal"),   CFSTR("Sage"),
                                                CFSTR("Amber"),  CFSTR("Terracotta"),
                                                CFSTR("Indigo"), CFSTR("Graphite")};
    uint32_t clamped = (accent >= 0 && accent < 6) ? (uint32_t)accent : 0u;
    CFPreferencesSetValue(CFSTR("AccentColor"), kAccentNames[clamped], CFSTR("org.edenos.Harmony"),
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [self _pushHarmonyPrefsToCompositorWithMask:(1u << 1)
                                        themeId:[self harmonyThemeId]
                                    themeFamily:(uint32_t)[self harmonyThemeFamily]
                                    accentColor:clamped
                             enableBackdropBlur:[self isBackdropBlurEnabled] ? 1u : 0u];
    return YES;
}

- (BOOL)isBackdropBlurEnabled {
    return [SSTheme isBackdropBlurEnabled];
}

- (BOOL)setBackdropBlurEnabled:(BOOL)enabled {
    CFPreferencesSetValue(CFSTR("EnableBackdropBlur"), enabled ? kCFBooleanTrue : kCFBooleanFalse,
                          CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    /* Mirror com.apple.universalaccess.reduceTransparency for third-party macOS apps. */
    CFPreferencesSetValue(CFSTR("reduceTransparency"), enabled ? kCFBooleanFalse : kCFBooleanTrue,
                          CFSTR("com.apple.universalaccess"), kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("com.apple.universalaccess"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [self _pushHarmonyPrefsToCompositorWithMask:(1u << 2)
                                        themeId:[self harmonyThemeId]
                                    themeFamily:(uint32_t)[self harmonyThemeFamily]
                                    accentColor:(uint32_t)[self harmonyAccentColor]
                             enableBackdropBlur:enabled ? 1u : 0u];
    return YES;
}

- (NSArray<NSString *> *)availableWallpaperPaths {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSMutableArray<NSString *> *dirs = [NSMutableArray array];
    [dirs addObject:kSSDesktopPicturesDir];

    /* Also check bundle Resources/Wallpapers or repo fallback when running on host */
    NSString *bundleRes = [[NSBundle mainBundle] resourcePath];
    if (bundleRes) {
        [dirs addObject:[bundleRes stringByAppendingPathComponent:@"Wallpapers"]];
    }
    const char *envDir = getenv("EDEN_WALLPAPERS_DIR");
    if (envDir && envDir[0] != '\0') {
        [dirs addObject:[NSString stringWithUTF8String:envDir]];
    }

    NSMutableArray<NSString *> *paths = [NSMutableArray array];
    NSMutableSet<NSString *> *seenNames = [NSMutableSet set];
    for (NSString *dir in dirs) {
        BOOL isDir = NO;
        if (![fm fileExistsAtPath:dir isDirectory:&isDir] || !isDir)
            continue;
        NSArray<NSString *> *entries = [[fm contentsOfDirectoryAtPath:dir error:nil]
            sortedArrayUsingSelector:@selector(localizedCaseInsensitiveCompare:)];
        for (NSString *file in entries) {
            NSString *ext = [[file pathExtension] lowercaseString];
            if (!([ext isEqualToString:@"png"] || [ext isEqualToString:@"jpg"] ||
                  [ext isEqualToString:@"jpeg"])) {
                continue;
            }
            if ([seenNames containsObject:file])
                continue;
            [seenNames addObject:file];
            [paths addObject:[dir stringByAppendingPathComponent:file]];
        }
        if (paths.count > 0)
            break;
    }
    return paths;
}

- (NSString *)selectedWallpaperPath {
    CFPreferencesSynchronize(CFSTR("com.apple.desktop"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef val =
        CFPreferencesCopyValue(CFSTR("EdenDesktopPicture"), CFSTR("com.apple.desktop"),
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    NSString *result = nil;
    if (val) {
        if (CFGetTypeID(val) == CFStringGetTypeID()) {
            result = SSNSStringFromCF((CFStringRef)val);
        }
        CFRelease(val);
    }
    if (!result) {
        CFPropertyListRef bg =
            CFPreferencesCopyValue(CFSTR("Background"), CFSTR("com.apple.desktop"),
                                   kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
        if (bg && CFGetTypeID(bg) == CFDictionaryGetTypeID()) {
            CFTypeRef defVal = CFDictionaryGetValue((CFDictionaryRef)bg, CFSTR("default"));
            if (defVal && CFGetTypeID(defVal) == CFDictionaryGetTypeID()) {
                CFTypeRef imgVal =
                    CFDictionaryGetValue((CFDictionaryRef)defVal, CFSTR("ImageFilePath"));
                if (imgVal && CFGetTypeID(imgVal) == CFStringGetTypeID()) {
                    result = SSNSStringFromCF((CFStringRef)imgVal);
                }
            }
        }
        if (bg)
            CFRelease(bg);
    }
    if (!result) {
        NSArray<NSString *> *avail = [self availableWallpaperPaths];
        NSString *defPath = [kSSDesktopPicturesDir stringByAppendingPathComponent:@"Eden Meadow.jpg"];
        if ([avail containsObject:defPath])
            result = defPath;
        else if (avail.count > 0)
            result = avail[0];
    }
    return result;
}

- (BOOL)setSelectedWallpaperPath:(NSString *)path {
    if (!path || path.length == 0)
        return NO;
    CFStringRef cfPath = SSCFStringCreateFromNS(path);
    if (!cfPath)
        return NO;

    CFMutableDictionaryRef defDict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(defDict, CFSTR("ImageFilePath"), cfPath);
    CFDictionarySetValue(defDict, CFSTR("NewImageFilePath"), cfPath);
    CFDictionarySetValue(defDict, CFSTR("Placement"), CFSTR("Crop"));

    CFMutableDictionaryRef bgDict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(bgDict, CFSTR("default"), defDict);

    CFPreferencesSetValue(CFSTR("EdenDesktopPicture"), cfPath, CFSTR("com.apple.desktop"),
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSetValue(CFSTR("Background"), bgDict, CFSTR("com.apple.desktop"),
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    Boolean synced = CFPreferencesSynchronize(CFSTR("com.apple.desktop"), kCFPreferencesCurrentUser,
                                              kCFPreferencesAnyHost);
    CFRelease(bgDict);
    CFRelease(defDict);
    CFRelease(cfPath);

    [[NSDistributedNotificationCenter defaultCenter]
        postNotificationName:SSDesktopPictureChangedNotification
                      object:nil
                    userInfo:@{@"ImageFilePath" : path}
          deliverImmediately:YES];
    /* Wake SkyLightServer's idle kqueue so the new wallpaper renders immediately. */
    notify_post("com.apple.desktop.pictureChanged");
    return synced ? YES : YES;
}

- (NSImage *)thumbnailForWallpaperPath:(NSString *)path maxPixelSize:(NSUInteger)maxPx {
    if (!path || path.length == 0)
        return nil;
    const char *fsPath = [path fileSystemRepresentation];
    if (!fsPath || fsPath[0] == '\0')
        return nil;
    CFURLRef cfURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)fsPath, (CFIndex)strlen(fsPath), false);
    if (!cfURL) {
        return [[NSImage alloc] initWithContentsOfFile:path];
    }
    CGImageSourceRef src = CGImageSourceCreateWithURL(cfURL, NULL);
    CFRelease(cfURL);
    if (!src) {
        return [[NSImage alloc] initWithContentsOfFile:path];
    }
    int32_t maxVal = (int32_t)(maxPx > 0 ? maxPx : 320);
    CFNumberRef cfMax = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &maxVal);
    CFMutableDictionaryRef opts = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(opts, kCGImageSourceCreateThumbnailFromImageAlways, kCFBooleanTrue);
    CFDictionarySetValue(opts, kCGImageSourceThumbnailMaxPixelSize, cfMax);
    CFDictionarySetValue(opts, kCGImageSourceCreateThumbnailWithTransform, kCFBooleanTrue);

    CGImageRef cgImg = CGImageSourceCreateThumbnailAtIndex(src, 0, opts);
    CFRelease(opts);
    CFRelease(cfMax);
    if (!cgImg) {
        cgImg = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    }
    CFRelease(src);
    if (!cgImg) {
        return [[NSImage alloc] initWithContentsOfFile:path];
    }
    NSSize sz = NSMakeSize((CGFloat)CGImageGetWidth(cgImg), (CGFloat)CGImageGetHeight(cgImg));
    NSImage *img = [[NSImage alloc] initWithCGImage:cgImg size:sz];
    CGImageRelease(cgImg);
    return img;
}

/* ========================================================================= */
/* 3. Displays (CoreGraphics + HiDPI Scale Factor)                           */
/* ========================================================================= */

- (CGDirectDisplayID)mainDisplayID {
    return CGMainDisplayID();
}

- (NSArray<SSDisplayModeInfo *> *)availableDisplayModes {
    CGDirectDisplayID disp = [self mainDisplayID];
    NSMutableArray<SSDisplayModeInfo *> *modes = [NSMutableArray array];
    NSMutableSet<NSString *> *seen = [NSMutableSet set];

    CFArrayRef cfModes = CGDisplayCopyAllDisplayModes(disp, NULL);
    if (cfModes) {
        CFIndex count = CFArrayGetCount(cfModes);
        for (CFIndex i = 0; i < count; i++) {
            CGDisplayModeRef m = (CGDisplayModeRef)CFArrayGetValueAtIndex(cfModes, i);
            if (!m)
                continue;
            size_t w = CGDisplayModeGetWidth(m);
            size_t h = CGDisplayModeGetHeight(m);
            if (w < 800 || h < 600)
                continue;
            double hz = CGDisplayModeGetRefreshRate(m);
            if (hz < 1.0)
                hz = 60.0;
            NSString *key = [NSString stringWithFormat:@"%zux%zu", w, h];
            if ([seen containsObject:key])
                continue;
            [seen addObject:key];

            SSDisplayModeInfo *info = [[SSDisplayModeInfo alloc] init];
            info.width = w;
            info.height = h;
            info.refreshRate = hz;
            info.hiDPI = ([self displayScaleFactor] >= 1.5);
            info.hasNativeMode = YES;
            info.nativeMode = CGDisplayModeRetain(m);
            [modes addObject:info];
        }
        CFRelease(cfModes);
    }

    /* Ensure standard EdenOS resolution choices (1280x800 .. 2560x1600) are selectable
       even when WindowServer only reports a single VirtIO-GPU framebuffer mode. */
    static const struct {
        NSUInteger w;
        NSUInteger h;
    } kStdModes[] = {
        {1280, 800}, {1440, 900}, {1680, 1050}, {1920, 1080}, {2560, 1600},
    };
    for (size_t i = 0; i < sizeof(kStdModes) / sizeof(kStdModes[0]); i++) {
        NSString *key = [NSString stringWithFormat:@"%lux%lu", (unsigned long)kStdModes[i].w,
                                                   (unsigned long)kStdModes[i].h];
        if ([seen containsObject:key])
            continue;
        [seen addObject:key];
        SSDisplayModeInfo *info = [[SSDisplayModeInfo alloc] init];
        info.width = kStdModes[i].w;
        info.height = kStdModes[i].h;
        info.refreshRate = 60.0;
        info.hiDPI = ([self displayScaleFactor] >= 1.5);
        info.hasNativeMode = NO;
        info.nativeMode = NULL;
        [modes addObject:info];
    }

    [modes sortUsingComparator:^NSComparisonResult(SSDisplayModeInfo *a, SSDisplayModeInfo *b) {
        if (a.width != b.width)
            return (a.width < b.width) ? NSOrderedAscending : NSOrderedDescending;
        if (a.height != b.height)
            return (a.height < b.height) ? NSOrderedAscending : NSOrderedDescending;
        return NSOrderedSame;
    }];
    return modes;
}

- (SSDisplayModeInfo *)currentDisplayMode {
    CGDirectDisplayID disp = [self mainDisplayID];
    SSDisplayModeInfo *info = [[SSDisplayModeInfo alloc] init];
    CGDisplayModeRef cur = CGDisplayCopyDisplayMode(disp);
    if (cur) {
        info.width = CGDisplayModeGetWidth(cur);
        info.height = CGDisplayModeGetHeight(cur);
        info.refreshRate = CGDisplayModeGetRefreshRate(cur);
        if (info.refreshRate < 1.0)
            info.refreshRate = 60.0;
        info.hasNativeMode = YES;
        info.nativeMode = cur; /* already owned */
    } else {
        CGRect b = CGDisplayBounds(disp);
        info.width = (NSUInteger)(b.size.width > 0 ? b.size.width : 1280);
        info.height = (NSUInteger)(b.size.height > 0 ? b.size.height : 800);
        info.refreshRate = 60.0;
        info.hasNativeMode = NO;
        info.nativeMode = NULL;
    }
    info.hiDPI = ([self displayScaleFactor] >= 1.5);
    return info;
}

- (BOOL)applyDisplayMode:(SSDisplayModeInfo *)mode error:(NSString **)outError {
    if (!mode || mode.width == 0 || mode.height == 0) {
        if (outError)
            *outError = @"Invalid display mode.";
        return NO;
    }
    CGDirectDisplayID disp = [self mainDisplayID];
    BOOL applied = YES;
    if (disp != kCGNullDirectDisplay) {
        CGDisplayModeRef targetNative = NULL;
        BOOL ownedTarget = NO;
        if (mode.hasNativeMode && mode.nativeMode != NULL) {
            targetNative = mode.nativeMode;
        } else {
            CFArrayRef allModes = CGDisplayCopyAllDisplayModes(disp, NULL);
            if (allModes) {
                CFIndex n = CFArrayGetCount(allModes);
                for (CFIndex i = 0; i < n; i++) {
                    CGDisplayModeRef cand = (CGDisplayModeRef)CFArrayGetValueAtIndex(allModes, i);
                    if (cand && CGDisplayModeGetWidth(cand) == mode.width &&
                        CGDisplayModeGetHeight(cand) == mode.height) {
                        targetNative = CGDisplayModeRetain(cand);
                        ownedTarget = YES;
                        break;
                    }
                }
                CFRelease(allModes);
            }
        }
        if (targetNative != NULL) {
            CGError err = CGDisplaySetDisplayMode(disp, targetNative, NULL);
            if (err != kCGErrorSuccess) {
                applied = NO;
                if (outError) {
                    *outError = [NSString
                        stringWithFormat:@"Display mode not supported by hardware (error %d)",
                                         (int)err];
                }
            }
            if (ownedTarget) {
                CGDisplayModeRelease(targetNative);
            }
        }
    }
    int64_t wVal = (int64_t)mode.width;
    int64_t hVal = (int64_t)mode.height;
    double hzVal = mode.refreshRate;
    CFNumberRef cfW = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &wVal);
    CFNumberRef cfH = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &hVal);
    CFNumberRef cfHz = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &hzVal);
    CFMutableDictionaryRef modePref = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(modePref, CFSTR("Width"), cfW);
    CFDictionarySetValue(modePref, CFSTR("Height"), cfH);
    CFDictionarySetValue(modePref, CFSTR("RefreshRate"), cfHz);
    CFPreferencesSetValue(CFSTR("EdenPreferredDisplayMode"), modePref,
                          CFSTR("com.apple.windowserver"), kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("com.apple.windowserver"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFRelease(modePref);
    CFRelease(cfW);
    CFRelease(cfH);
    CFRelease(cfHz);
    return applied;
}

- (double)displayScaleFactor {
    /* Query live backing scale factor from EdenOS SkyLightServer first so 2x Retina
       sessions report 2.0x accurately even before any plist preference is written.
       Gate on EdenOS-specific SLSSetHarmonyPreferences to avoid calling incompatible
       private symbols during macOS host verification. */
    if (SSResolveSkyLightSymbol("SLSSetHarmonyPreferences") != NULL) {
        SS_SLSGetDisplayPropertiesFn slsGetProps =
            (SS_SLSGetDisplayPropertiesFn)SSResolveSkyLightSymbol("SLSGetDisplayProperties");
        if (slsGetProps) {
            unsigned int w = 0, h = 0;
            float liveScale = 0.0f;
            uint32_t presentSeq = 0, dirtyFrames = 0;
            if (slsGetProps(0, &w, &h, &liveScale, &presentSeq, &dirtyFrames) == 0 &&
                liveScale >= 0.5f) {
                double backingScale = (double)liveScale;
                SS_SLSGetDisplayBackingScaleFactorFn slsGetScale =
                    (SS_SLSGetDisplayBackingScaleFactorFn)SSResolveSkyLightSymbol(
                        "SLSGetDisplayBackingScaleFactor");
                if (slsGetScale) {
                    double queried = 0.0;
                    if (slsGetScale(0, &queried) == 0 && queried >= 0.5) {
                        backingScale = queried;
                    }
                }
                return (backingScale >= 1.5) ? 2.0 : 1.0;
            }
        }
    }

    /* Fallback to persisted preference when SkyLightServer is unreachable (e.g. headless). */
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef val =
        CFPreferencesCopyValue(CFSTR("AppleDisplayScaleFactor"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    double scale = 1.0;
    if (val) {
        if (CFGetTypeID(val) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)val, kCFNumberDoubleType, &scale);
        } else if (CFGetTypeID(val) == CFStringGetTypeID()) {
            NSString *s = SSNSStringFromCF((CFStringRef)val);
            scale = [s doubleValue];
        }
        CFRelease(val);
    }
    return (scale >= 1.5) ? 2.0 : 1.0;
}

- (BOOL)setDisplayScaleFactor:(double)scale {
    double clamped = (scale >= 1.5) ? 2.0 : 1.0;
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &clamped);
    CFPreferencesSetValue(CFSTR("AppleDisplayScaleFactor"), num, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSetValue(CFSTR("DisplayScaleFactor"), num, CFSTR("com.apple.windowserver"),
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFRelease(num);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("com.apple.windowserver"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    SS_SLSSetDisplayBackingScaleFactorFn slsSetScale =
        (SS_SLSSetDisplayBackingScaleFactorFn)SSResolveSkyLightSymbol(
            "SLSSetDisplayBackingScaleFactor");
    if (slsSetScale) {
        (void)slsSetScale((unsigned int)[self mainDisplayID], clamped);
    }
    return YES;
}

/* ========================================================================= */
/* 3b. Display Brightness (IOGraphics brightness parameter)                  */
/* ========================================================================= */

- (io_service_t)_copyBrightnessServiceWithValue:(float *)outValue {
    CFStringRef key = CFSTR("brightness");
    SS_CGDisplayIOServicePortFn portFn =
        (SS_CGDisplayIOServicePortFn)dlsym(RTLD_DEFAULT, "CGDisplayIOServicePort");
    if (portFn) {
        io_service_t service = portFn([self mainDisplayID]);
        if (service != IO_OBJECT_NULL) {
            float value = 0.0f;
            if (IODisplayGetFloatParameter(service, 0, key, &value) == kIOReturnSuccess) {
                if (outValue)
                    *outValue = value;
                return service;
            }
            IOObjectRelease(service);
        }
    }

    CFMutableDictionaryRef matching = IOServiceMatching("IOFramebuffer");
    if (!matching)
        return IO_OBJECT_NULL;
    io_iterator_t iter = IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, matching, &iter) != KERN_SUCCESS ||
        iter == IO_OBJECT_NULL)
        return IO_OBJECT_NULL;

    io_service_t service = IO_OBJECT_NULL;
    while ((service = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
        float value = 0.0f;
        if (IODisplayGetFloatParameter(service, 0, key, &value) == kIOReturnSuccess) {
            if (outValue)
                *outValue = value;
            IOObjectRelease(iter);
            return service;
        }
        IOObjectRelease(service);
    }
    IOObjectRelease(iter);
    return IO_OBJECT_NULL;
}

- (BOOL)brightnessSupported {
    io_service_t service = [self _copyBrightnessServiceWithValue:NULL];
    if (service == IO_OBJECT_NULL)
        return NO;
    IOObjectRelease(service);
    return YES;
}

- (float)displayBrightness {
    float value = 0.0f;
    io_service_t service = [self _copyBrightnessServiceWithValue:&value];
    if (service == IO_OBJECT_NULL)
        return 0.0f;
    IOObjectRelease(service);
    if (value < 0.0f)
        value = 0.0f;
    if (value > 1.0f)
        value = 1.0f;
    return value;
}

- (BOOL)setDisplayBrightness:(float)value {
    if (value < 0.0f)
        value = 0.0f;
    if (value > 1.0f)
        value = 1.0f;
    io_service_t service = [self _copyBrightnessServiceWithValue:NULL];
    if (service == IO_OBJECT_NULL)
        return NO;
    IOReturn err = IODisplaySetFloatParameter(service, 0, CFSTR("brightness"), value);
    IOObjectRelease(service);
    return err == kIOReturnSuccess ? YES : NO;
}

/* ========================================================================= */
/* 4. Sound (CoreAudio HAL)                                                  */
/* ========================================================================= */

- (AudioDeviceID)defaultOutputAudioDevice {
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
        kAudioHardwareNoError) {
        return kAudioObjectUnknown;
    }
    return dev;
}

- (BOOL)setDefaultOutputAudioDevice:(AudioDeviceID)deviceID {
    if (deviceID == kAudioObjectUnknown)
        return NO;
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    OSStatus st = AudioObjectSetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL,
                                             sizeof(deviceID), &deviceID);
    return (st == kAudioHardwareNoError);
}

- (NSArray<SSAudioDeviceInfo *> *)outputAudioDevices {
    NSMutableArray<SSAudioDeviceInfo *> *list = [NSMutableArray array];
    AudioDeviceID defaultOut = [self defaultOutputAudioDevice];

    AudioObjectPropertyAddress devsAddr = {kAudioHardwarePropertyDevices,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    UInt32 sz = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &devsAddr, 0, NULL, &sz) ==
            kAudioHardwareNoError &&
        sz >= sizeof(AudioDeviceID)) {
        UInt32 count = sz / sizeof(AudioDeviceID);
        AudioDeviceID *ids = (AudioDeviceID *)calloc(count, sizeof(AudioDeviceID));
        if (ids) {
            if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &devsAddr, 0, NULL, &sz,
                                           ids) == kAudioHardwareNoError) {
                for (UInt32 i = 0; i < count; i++) {
                    AudioDeviceID d = ids[i];
                    AudioObjectPropertyAddress streamAddr = {kAudioDevicePropertyStreams,
                                                             kAudioObjectPropertyScopeOutput,
                                                             kAudioObjectPropertyElementMain};
                    UInt32 streamSz = 0;
                    OSStatus sst =
                        AudioObjectGetPropertyDataSize(d, &streamAddr, 0, NULL, &streamSz);
                    if (sst == kAudioHardwareNoError && streamSz == 0 && d != defaultOut) {
                        continue;
                    }
                    CFStringRef cfName = NULL;
                    UInt32 nameSz = sizeof(cfName);
                    AudioObjectPropertyAddress nameAddr = {kAudioObjectPropertyName,
                                                           kAudioObjectPropertyScopeGlobal,
                                                           kAudioObjectPropertyElementMain};
                    NSString *name = nil;
                    if (AudioObjectGetPropertyData(d, &nameAddr, 0, NULL, &nameSz, &cfName) ==
                            kAudioHardwareNoError &&
                        cfName) {
                        name = SSNSStringFromCF(cfName);
                        CFRelease(cfName);
                    }
                    if (!name || name.length == 0) {
                        name = [NSString stringWithFormat:@"Audio Output #%u", (unsigned)d];
                    }
                    SSAudioDeviceInfo *info = [[SSAudioDeviceInfo alloc] init];
                    info.deviceID = d;
                    info.name = name;
                    info.isDefaultOutput = (d == defaultOut);
                    [list addObject:info];
                }
            }
            free(ids);
        }
    }

    if (list.count == 0 && defaultOut != kAudioObjectUnknown) {
        SSAudioDeviceInfo *info = [[SSAudioDeviceInfo alloc] init];
        info.deviceID = defaultOut;
        info.name = @"Built-in Output";
        info.isDefaultOutput = YES;
        [list addObject:info];
    }
    return list;
}

- (float)masterVolumeScalar {
    AudioDeviceID dev = [self defaultOutputAudioDevice];
    if (dev == kAudioObjectUnknown)
        return 0.5f;

    Float32 vol = 0.5f;
    UInt32 sz = sizeof(vol);
    AudioObjectPropertyAddress addr = {kAudioDevicePropertyVolumeScalar,
                                       kAudioObjectPropertyScopeOutput,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(dev, &addr, 0, NULL, &sz, &vol) == kAudioHardwareNoError) {
        return vol;
    }
    AudioObjectPropertyAddress vaddr = {kAudioHardwareServiceDeviceProperty_VirtualMainVolume,
                                        kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    sz = sizeof(vol);
    if (AudioObjectGetPropertyData(dev, &vaddr, 0, NULL, &sz, &vol) == kAudioHardwareNoError) {
        return vol;
    }
    return 0.5f;
}

- (float)masterVolumeDecibels {
    AudioDeviceID dev = [self defaultOutputAudioDevice];
    if (dev == kAudioObjectUnknown)
        return -6.0f;

    Float32 db = 0.0f;
    UInt32 sz = sizeof(db);
    AudioObjectPropertyAddress dbAddr = {kAudioDevicePropertyVolumeDecibels,
                                         kAudioObjectPropertyScopeOutput,
                                         kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(dev, &dbAddr, 0, NULL, &sz, &db) == kAudioHardwareNoError) {
        return db;
    }
    Float32 val = [self masterVolumeScalar];
    AudioObjectPropertyAddress s2db = {kAudioDevicePropertyVolumeScalarToDecibels,
                                       kAudioObjectPropertyScopeOutput,
                                       kAudioObjectPropertyElementMain};
    sz = sizeof(val);
    if (AudioObjectGetPropertyData(dev, &s2db, 0, NULL, &sz, &val) == kAudioHardwareNoError) {
        return val;
    }
    return (val > 0.0001f) ? (20.0f * log10f(val)) : -96.0f;
}

- (BOOL)setMasterVolumeScalar:(float)scalar {
    AudioDeviceID dev = [self defaultOutputAudioDevice];
    if (dev == kAudioObjectUnknown)
        return NO;
    if (scalar < 0.0f)
        scalar = 0.0f;
    if (scalar > 1.0f)
        scalar = 1.0f;

    Float32 v = scalar;
    AudioObjectPropertyAddress addr = {kAudioDevicePropertyVolumeScalar,
                                       kAudioObjectPropertyScopeOutput,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectSetPropertyData(dev, &addr, 0, NULL, sizeof(v), &v) == kAudioHardwareNoError) {
        return YES;
    }
    AudioObjectPropertyAddress vaddr = {kAudioHardwareServiceDeviceProperty_VirtualMainVolume,
                                        kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    return (AudioObjectSetPropertyData(dev, &vaddr, 0, NULL, sizeof(v), &v) ==
            kAudioHardwareNoError);
}

- (BOOL)isMuted {
    AudioDeviceID dev = [self defaultOutputAudioDevice];
    if (dev == kAudioObjectUnknown)
        return NO;
    UInt32 muted = 0;
    UInt32 sz = sizeof(muted);
    AudioObjectPropertyAddress addr = {kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(dev, &addr, 0, NULL, &sz, &muted) == kAudioHardwareNoError) {
        return muted != 0;
    }
    return NO;
}

- (BOOL)setMuted:(BOOL)muted {
    AudioDeviceID dev = [self defaultOutputAudioDevice];
    if (dev == kAudioObjectUnknown)
        return NO;
    UInt32 m = muted ? 1 : 0;
    AudioObjectPropertyAddress addr = {kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput,
                                       kAudioObjectPropertyElementMain};
    return (AudioObjectSetPropertyData(dev, &addr, 0, NULL, sizeof(m), &m) ==
            kAudioHardwareNoError);
}

- (BOOL)playTestAlertSound {
    AudioDeviceID dev = [self defaultOutputAudioDevice];
    if (dev == kAudioObjectUnknown)
        return NO;

    SSChimeState *state = (SSChimeState *)calloc(1, sizeof(SSChimeState));
    if (!state)
        return NO;
    state->sampleRate = 48000.0;
    state->totalSamples = (uint32_t)(state->sampleRate * 0.25);

    AudioDeviceIOProcID procID = NULL;
    if (AudioDeviceCreateIOProcID(dev, SSChimeIOProc, state, &procID) != kAudioHardwareNoError ||
        !procID) {
        free(state);
        return NO;
    }
    if (AudioDeviceStart(dev, procID) != kAudioHardwareNoError) {
        AudioDeviceDestroyIOProcID(dev, procID);
        free(state);
        return NO;
    }
    /* The chime lasts 250ms; keep the device running well past that so
     * startup latency and the final fade-out are never truncated. */
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(600 * NSEC_PER_MSEC)),
                   dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
                       AudioDeviceStop(dev, procID);
                       AudioDeviceDestroyIOProcID(dev, procID);
                       free(state);
                   });
    return YES;
}

- (void)startAudioPropertyListenerWithCallback:(void (^)(void))callback {
    [self stopAudioPropertyListener];
    AudioDeviceID dev = [self defaultOutputAudioDevice];
    if (dev == kAudioObjectUnknown)
        return;
    _audioCallback = [callback copy];
    _listenedDevice = dev;

    AudioObjectPropertyAddress volAddr = {kAudioDevicePropertyVolumeScalar,
                                          kAudioObjectPropertyScopeOutput,
                                          kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress muteAddr = {
        kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
    AudioObjectAddPropertyListener(dev, &volAddr, SSAudioListenerProc, (__bridge void *)self);
    AudioObjectAddPropertyListener(dev, &muteAddr, SSAudioListenerProc, (__bridge void *)self);
    _audioListenerInstalled = YES;
}

- (void)stopAudioPropertyListener {
    if (_audioListenerInstalled && _listenedDevice != kAudioObjectUnknown) {
        AudioObjectPropertyAddress volAddr = {kAudioDevicePropertyVolumeScalar,
                                              kAudioObjectPropertyScopeOutput,
                                              kAudioObjectPropertyElementMain};
        AudioObjectPropertyAddress muteAddr = {kAudioDevicePropertyMute,
                                               kAudioObjectPropertyScopeOutput,
                                               kAudioObjectPropertyElementMain};
        AudioObjectRemovePropertyListener(_listenedDevice, &volAddr, SSAudioListenerProc,
                                          (__bridge void *)self);
        AudioObjectRemovePropertyListener(_listenedDevice, &muteAddr, SSAudioListenerProc,
                                          (__bridge void *)self);
    }
    _audioListenerInstalled = NO;
    _listenedDevice = kAudioObjectUnknown;
    _audioCallback = nil;
}

/* ========================================================================= */
/* 5. Network & Wi-Fi (SystemConfiguration + getifaddrs + CoreWLAN)          */
/* ========================================================================= */

- (NSString *)globalRouterAddress {
    SCDynamicStoreRef store =
        SCDynamicStoreCreate(kCFAllocatorDefault, CFSTR("SystemSettings"), NULL, NULL);
    if (!store)
        return @"—";
    NSString *router = @"—";
    CFPropertyListRef ipv4 = SCDynamicStoreCopyValue(store, CFSTR("State:/Network/Global/IPv4"));
    if (ipv4) {
        if (CFGetTypeID(ipv4) == CFDictionaryGetTypeID()) {
            CFTypeRef rVal = CFDictionaryGetValue((CFDictionaryRef)ipv4, CFSTR("Router"));
            if (rVal && CFGetTypeID(rVal) == CFStringGetTypeID()) {
                NSString *r = SSNSStringFromCF((CFStringRef)rVal);
                if (r.length > 0)
                    router = r;
            }
        }
        CFRelease(ipv4);
    }
    CFRelease(store);
    return router;
}

static BOOL SSIsLinkMediaActive(const char *ifname) {
    if (!ifname || ifname[0] == '\0')
        return NO;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return NO;
    struct ifmediareq ifmr;
    memset(&ifmr, 0, sizeof(ifmr));
    strlcpy(ifmr.ifm_name, ifname, sizeof(ifmr.ifm_name));
    BOOL active = NO;
    if (ioctl(fd, SIOCGIFMEDIA, &ifmr) == 0) {
        if ((ifmr.ifm_status & IFM_AVALID) && (ifmr.ifm_status & IFM_ACTIVE)) {
            active = YES;
        }
    }
    close(fd);
    return active;
}

static BOOL SSIsPhysicalInterfaceName(NSString *name) {
    return ([name hasPrefix:@"en"] || [name hasPrefix:@"eth"] || [name hasPrefix:@"wlan"]);
}

- (NSArray<SSNetInterfaceInfo *> *)activeNetworkInterfaces {
    NSMutableDictionary<NSString *, SSNetInterfaceInfo *> *byName =
        [NSMutableDictionary dictionary];
    NSString *globalRouter = [self globalRouterAddress];
    SCDynamicStoreRef store =
        SCDynamicStoreCreate(kCFAllocatorDefault, CFSTR("SystemSettings"), NULL, NULL);

    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) == 0 && ifap != NULL) {
        for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
            if (!ifa->ifa_name || !ifa->ifa_addr)
                continue;
            NSString *name = [NSString stringWithUTF8String:ifa->ifa_name];
            if (name.length == 0)
                continue;
            sa_family_t fam = ifa->ifa_addr->sa_family;
            BOOL isPhysical = SSIsPhysicalInterfaceName(name);
            if (fam != AF_INET && !(fam == AF_LINK && isPhysical)) {
                continue;
            }

            SSNetInterfaceInfo *info = byName[name];
            if (!info) {
                info = [[SSNetInterfaceInfo alloc] init];
                info.name = name;
                info.ipv4Address = @"No IPv4 assigned";
                info.netmask = @"—";
                info.router = [name hasPrefix:@"lo"] ? @"—" : globalRouter;
                info.active = NO;
                byName[name] = info;
            }

            if ((ifa->ifa_flags & (IFF_UP | IFF_RUNNING)) == (IFF_UP | IFF_RUNNING)) {
                info.active = YES;
            }
            if (isPhysical && !info.active && SSIsLinkMediaActive(ifa->ifa_name)) {
                info.active = YES;
            }

            if (fam == AF_INET) {
                char ipBuf[INET_ADDRSTRLEN] = {0};
                char maskBuf[INET_ADDRSTRLEN] = {0};
                struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
                if (inet_ntop(AF_INET, &sin->sin_addr, ipBuf, sizeof(ipBuf)) && ipBuf[0]) {
                    info.ipv4Address = [NSString stringWithUTF8String:ipBuf];
                }
                if (ifa->ifa_netmask && ifa->ifa_netmask->sa_family == AF_INET) {
                    struct sockaddr_in *smask = (struct sockaddr_in *)ifa->ifa_netmask;
                    if (inet_ntop(AF_INET, &smask->sin_addr, maskBuf, sizeof(maskBuf)) &&
                        maskBuf[0]) {
                        info.netmask = [NSString stringWithUTF8String:maskBuf];
                    }
                }
                if ([info.netmask isEqualToString:@"—"]) {
                    info.netmask = @"255.255.255.0";
                }
            }
        }
        freeifaddrs(ifap);
    }

    /* Enrich any physical interface lacking AF_INET from SCDynamicStore if available. */
    if (store) {
        for (NSString *name in byName) {
            SSNetInterfaceInfo *info = byName[name];
            if ([name hasPrefix:@"lo"])
                continue;
            NSString *scKey = [NSString stringWithFormat:@"State:/Network/Interface/%@/IPv4", name];
            CFStringRef cfKey = SSCFStringCreateFromNS(scKey);
            if (cfKey) {
                CFPropertyListRef scVal = SCDynamicStoreCopyValue(store, cfKey);
                CFRelease(cfKey);
                if (scVal) {
                    if (CFGetTypeID(scVal) == CFDictionaryGetTypeID()) {
                        if ([info.ipv4Address hasPrefix:@"No IPv4"]) {
                            CFTypeRef addrs =
                                CFDictionaryGetValue((CFDictionaryRef)scVal, CFSTR("Addresses"));
                            NSArray<NSString *> *list =
                                (addrs && CFGetTypeID(addrs) == CFArrayGetTypeID())
                                    ? SSNSStringArrayFromCF((CFArrayRef)addrs)
                                    : @[];
                            if (list.count > 0) {
                                info.ipv4Address = list[0];
                                info.active = YES;
                            }
                        }
                        CFTypeRef rVal =
                            CFDictionaryGetValue((CFDictionaryRef)scVal, CFSTR("Router"));
                        if (rVal && CFGetTypeID(rVal) == CFStringGetTypeID()) {
                            NSString *r = SSNSStringFromCF((CFStringRef)rVal);
                            if (r.length > 0)
                                info.router = r;
                        }
                    }
                    CFRelease(scVal);
                }
            }
        }
        CFRelease(store);
    }

    NSArray<SSNetInterfaceInfo *> *sorted =
        [[byName allValues] sortedArrayUsingComparator:^NSComparisonResult(SSNetInterfaceInfo *a,
                                                                           SSNetInterfaceInfo *b) {
            BOOL aLo = [a.name hasPrefix:@"lo"];
            BOOL bLo = [b.name hasPrefix:@"lo"];
            if (aLo != bLo)
                return aLo ? NSOrderedDescending : NSOrderedAscending;
            BOOL aPhys = SSIsPhysicalInterfaceName(a.name);
            BOOL bPhys = SSIsPhysicalInterfaceName(b.name);
            if (aPhys != bPhys)
                return aPhys ? NSOrderedAscending : NSOrderedDescending;
            return [a.name compare:b.name options:NSNumericSearch];
        }];
    return sorted;
}

- (NSDictionary *)_readDNSDictionary {
    SCDynamicStoreRef store =
        SCDynamicStoreCreate(kCFAllocatorDefault, CFSTR("SystemSettings"), NULL, NULL);
    NSDictionary *dict = nil;
    if (store) {
        CFPropertyListRef val = SCDynamicStoreCopyValue(store, CFSTR("Setup:/Network/Global/DNS"));
        if (!val) {
            val = SCDynamicStoreCopyValue(store, CFSTR("State:/Network/Global/DNS"));
        }
        if (val) {
            if (CFGetTypeID(val) == CFDictionaryGetTypeID()) {
                CFTypeRef cfServers =
                    CFDictionaryGetValue((CFDictionaryRef)val, CFSTR("ServerAddresses"));
                CFTypeRef cfDomains =
                    CFDictionaryGetValue((CFDictionaryRef)val, CFSTR("SearchDomains"));
                NSArray<NSString *> *servers =
                    (cfServers && CFGetTypeID(cfServers) == CFArrayGetTypeID())
                        ? SSNSStringArrayFromCF((CFArrayRef)cfServers)
                        : @[];
                NSArray<NSString *> *domains =
                    (cfDomains && CFGetTypeID(cfDomains) == CFArrayGetTypeID())
                        ? SSNSStringArrayFromCF((CFArrayRef)cfDomains)
                        : @[];
                dict = @{@"ServerAddresses" : servers, @"SearchDomains" : domains};
            }
            CFRelease(val);
        }
        CFRelease(store);
    }
    if (!dict) {
        /* Fallback: parse /etc/resolv.conf */
        NSMutableArray *servers = [NSMutableArray array];
        NSMutableArray *domains = [NSMutableArray array];
        NSString *contents = [NSString stringWithContentsOfFile:@"/etc/resolv.conf"
                                                       encoding:NSUTF8StringEncoding
                                                          error:nil];
        for (NSString *line in
             [contents componentsSeparatedByCharactersInSet:[NSCharacterSet newlineCharacterSet]]) {
            NSString *trimmed =
                [line stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            if ([trimmed hasPrefix:@"nameserver "]) {
                NSString *ns = [[trimmed substringFromIndex:11]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                if (ns.length > 0)
                    [servers addObject:ns];
            } else if ([trimmed hasPrefix:@"search "]) {
                NSString *rest = [[trimmed substringFromIndex:7]
                    stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
                for (NSString *tok in
                     [rest componentsSeparatedByCharactersInSet:[NSCharacterSet
                                                                    whitespaceCharacterSet]]) {
                    if (tok.length > 0)
                        [domains addObject:tok];
                }
            }
        }
        dict = @{@"ServerAddresses" : servers, @"SearchDomains" : domains};
    }
    return dict;
}

- (NSArray<NSString *> *)dnsServers {
    NSDictionary *d = [self _readDNSDictionary];
    NSArray *s = d[@"ServerAddresses"];
    return [s isKindOfClass:[NSArray class]] ? s : @[];
}

- (NSArray<NSString *> *)dnsSearchDomains {
    NSDictionary *d = [self _readDNSDictionary];
    NSArray *doms = d[@"SearchDomains"];
    return [doms isKindOfClass:[NSArray class]] ? doms : @[];
}

- (BOOL)setDNSServers:(NSArray<NSString *> *)servers
        searchDomains:(NSArray<NSString *> *)domains
                error:(NSString **)outError {
    SCDynamicStoreRef store =
        SCDynamicStoreCreate(kCFAllocatorDefault, CFSTR("SystemSettings"), NULL, NULL);
    if (!store) {
        if (outError)
            *outError = [NSString stringWithUTF8String:SCErrorString(SCError())];
        return NO;
    }
    CFMutableDictionaryRef cfDict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (servers.count > 0) {
        CFArrayRef cfServers = SSCFStringArrayCreateFromNS(servers);
        CFDictionarySetValue(cfDict, CFSTR("ServerAddresses"), cfServers);
        CFRelease(cfServers);
    }
    if (domains.count > 0) {
        CFArrayRef cfDomains = SSCFStringArrayCreateFromNS(domains);
        CFDictionarySetValue(cfDict, CFSTR("SearchDomains"), cfDomains);
        CFRelease(cfDomains);
    }
    Boolean ok = SCDynamicStoreSetValue(store, CFSTR("Setup:/Network/Global/DNS"), cfDict);
    if (!ok && outError) {
        *outError = [NSString stringWithUTF8String:SCErrorString(SCError())];
    }
    CFRelease(cfDict);
    CFRelease(store);
    return ok ? YES : NO;
}

- (BOOL)resetDNSToAutomaticWithError:(NSString **)outError {
    SCDynamicStoreRef store =
        SCDynamicStoreCreate(kCFAllocatorDefault, CFSTR("SystemSettings"), NULL, NULL);
    if (!store) {
        if (outError)
            *outError = [NSString stringWithUTF8String:SCErrorString(SCError())];
        return NO;
    }
    Boolean ok = SCDynamicStoreRemoveValue(store, CFSTR("Setup:/Network/Global/DNS"));
    if (!ok && outError) {
        *outError = [NSString stringWithUTF8String:SCErrorString(SCError())];
    }
    CFRelease(store);
    return ok ? YES : NO;
}

- (SSWiFiStatus *)readWiFiStatus {
    SSWiFiStatus *st = [[SSWiFiStatus alloc] init];
    st.available = NO;
    st.interfaceName = @"—";
    st.ssid = @"Not Connected";
    st.statusText = @"No Wi-Fi hardware detected";

    CWWiFiClient *client = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = client ? [client interface] : nil;
    if (iface && iface.interfaceName.length > 0) {
        st.available = YES;
        st.interfaceName = iface.interfaceName;
        st.powerOn = [iface powerOn];
        NSString *ssid = [iface ssid];
        st.ssid = (ssid && ssid.length > 0) ? ssid : @"Not Connected";
        st.rssi = [iface rssiValue];
        CWChannel *ch = [iface wlanChannel];
        st.channel = ch ? [ch channelNumber] : 0;
        if (!st.powerOn) {
            st.statusText = [NSString stringWithFormat:@"%@ — Off", st.interfaceName];
        } else if (ssid && ssid.length > 0) {
            st.statusText = [NSString stringWithFormat:@"%@ — Connected to %@ (RSSI %ld dBm)",
                                                       st.interfaceName, ssid, (long)st.rssi];
        } else {
            st.statusText =
                [NSString stringWithFormat:@"%@ — On (Not Associated)", st.interfaceName];
        }
    }
    return st;
}

- (NSArray<NSString *> *)scanWiFiSSIDs:(NSString **)outError {
    NSMutableArray<NSString *> *ssids = [NSMutableArray array];
    CWInterface *iface = [[CWWiFiClient sharedWiFiClient] interface];
    if (!iface || iface.interfaceName.length == 0) {
        if (outError)
            *outError = @"No Wi-Fi hardware detected.";
        return ssids;
    }
    NSError *err = nil;
    NSSet *nets = [iface scanForNetworksWithName:nil error:&err];
    if (err && outError) {
        *outError = [err localizedDescription];
    }
    NSMutableSet *seen = [NSMutableSet set];
    for (CWNetwork *net in nets) {
        if (net.ssid.length > 0 && ![seen containsObject:net.ssid]) {
            [seen addObject:net.ssid];
            [ssids addObject:net.ssid];
        }
    }
    return ssids;
}

- (BOOL)joinWiFiSSID:(NSString *)ssid password:(NSString *)password error:(NSString **)outError {
    if (!ssid || ssid.length == 0) {
        if (outError)
            *outError = @"Network name (SSID) is required.";
        return NO;
    }
    CWInterface *iface = [[CWWiFiClient sharedWiFiClient] interface];
    if (!iface || iface.interfaceName.length == 0) {
        if (outError)
            *outError = @"No Wi-Fi hardware detected.";
        return NO;
    }
    NSError *err = nil;
    NSSet *nets = [iface scanForNetworksWithName:ssid error:&err];
    CWNetwork *target = [nets anyObject];
    if (!target) {
        if (outError)
            *outError = err ? [err localizedDescription] : @"Network not found.";
        return NO;
    }
    BOOL ok = [iface associateToNetwork:target
                               password:(password.length ? password : nil)error:&err];
    if (!ok && outError) {
        *outError = err ? [err localizedDescription] : @"Failed to join Wi-Fi network.";
    }
    return ok;
}

/* ========================================================================= */
/* 6. Keyboard & Mouse/Trackpad (IOKit HID + NSGlobalDomain)                 */
/* ========================================================================= */

- (void)_resolveHIDSymbols {
    if (_hidSymbolsResolved)
        return;
    _hidSymbolsResolved = YES;
    _hidCreateWithType =
        (SS_IOHIDCreateWithTypeFn)dlsym(RTLD_DEFAULT, "IOHIDEventSystemClientCreateWithType");
    _hidCreateSimple =
        (SS_IOHIDCreateSimpleFn)dlsym(RTLD_DEFAULT, "IOHIDEventSystemClientCreateSimpleClient");
    _hidSetProp = (SS_IOHIDSetPropFn)dlsym(RTLD_DEFAULT, "IOHIDEventSystemClientSetProperty");
    _hidCopyProp = (SS_IOHIDCopyPropFn)dlsym(RTLD_DEFAULT, "IOHIDEventSystemClientCopyProperty");
}

- (CFTypeRef)_createHIDClient {
    [self _resolveHIDSymbols];
    if (_hidCreateWithType) {
        CFTypeRef c = _hidCreateWithType(kCFAllocatorDefault, kSSIOHIDClientTypePassive, NULL);
        if (c)
            return c;
    }
    if (_hidCreateSimple) {
        return _hidCreateSimple(kCFAllocatorDefault);
    }
    return NULL;
}

- (BOOL)_setHIDProperty:(CFStringRef)key value:(CFTypeRef)val {
    CFTypeRef cli = [self _createHIDClient];
    if (!cli || !_hidSetProp) {
        if (cli)
            CFRelease(cli);
        return NO;
    }
    Boolean ok = _hidSetProp(cli, key, val);
    CFRelease(cli);
    return ok ? YES : NO;
}

- (CFTypeRef)_copyHIDProperty:(CFStringRef)key {
    CFTypeRef cli = [self _createHIDClient];
    if (!cli || !_hidCopyProp) {
        if (cli)
            CFRelease(cli);
        return NULL;
    }
    CFTypeRef val = _hidCopyProp(cli, key);
    CFRelease(cli);
    return val;
}

- (BOOL)isNaturalScrollingEnabled {
    CFTypeRef v = [self _copyHIDProperty:CFSTR("com.apple.swipescrolldirection")];
    if (v) {
        BOOL enabled = YES;
        if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
            enabled = CFBooleanGetValue((CFBooleanRef)v) ? YES : NO;
        }
        CFRelease(v);
        return enabled;
    }
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef pv = CFPreferencesCopyValue(CFSTR("com.apple.swipescrolldirection"),
                                                  kCFPreferencesAnyApplication,
                                                  kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL enabled = YES;
    if (pv) {
        if (CFGetTypeID(pv) == CFBooleanGetTypeID()) {
            enabled = CFBooleanGetValue((CFBooleanRef)pv) ? YES : NO;
        }
        CFRelease(pv);
    }
    return enabled;
}

- (BOOL)setNaturalScrollingEnabled:(BOOL)enabled {
    CFBooleanRef b = enabled ? kCFBooleanTrue : kCFBooleanFalse;
    BOOL hidOk = [self _setHIDProperty:CFSTR("com.apple.swipescrolldirection") value:b];
    CFPreferencesSetValue(CFSTR("com.apple.swipescrolldirection"), b, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    return hidOk || YES;
}

- (double)pointerTrackingSpeed {
    CFTypeRef v = [self _copyHIDProperty:CFSTR("HIDMouseAcceleration")];
    if (v) {
        double acc = 1.0;
        if (CFGetTypeID(v) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &acc);
        }
        CFRelease(v);
        if (acc < 0.25)
            acc = 0.25;
        if (acc > 3.0)
            acc = 3.0;
        return acc;
    }
    CFPropertyListRef pv =
        CFPreferencesCopyValue(CFSTR("com.apple.mouse.scaling"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    double acc = 1.0;
    if (pv) {
        if (CFGetTypeID(pv) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)pv, kCFNumberDoubleType, &acc);
        }
        CFRelease(pv);
    }
    return acc;
}

- (BOOL)setPointerTrackingSpeed:(double)speed {
    if (speed < 0.25)
        speed = 0.25;
    if (speed > 3.0)
        speed = 3.0;
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &speed);
    BOOL hidOk = [self _setHIDProperty:CFSTR("HIDMouseAcceleration") value:num];
    [self _setHIDProperty:CFSTR("HIDPointerResolution") value:num];
    CFPreferencesSetValue(CFSTR("com.apple.mouse.scaling"), num, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFRelease(num);
    return hidOk || YES;
}

- (int64_t)keyRepeatNanoseconds {
    CFTypeRef v = [self _copyHIDProperty:CFSTR("HIDKeyRepeat")];
    if (v) {
        int64_t ns = 33000000LL;
        if (CFGetTypeID(v) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &ns);
        }
        CFRelease(v);
        if (ns > 0)
            return ns;
    }
    CFPropertyListRef pv = CFPreferencesCopyValue(CFSTR("KeyRepeat"), kCFPreferencesAnyApplication,
                                                  kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    int64_t ticks = 2;
    if (pv) {
        if (CFGetTypeID(pv) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)pv, kCFNumberSInt64Type, &ticks);
        }
        CFRelease(pv);
    }
    if (ticks < 1)
        ticks = 2;
    return ticks * 15000000LL;
}

- (BOOL)setKeyRepeatNanoseconds:(int64_t)ns {
    if (ns < 15000000LL)
        ns = 15000000LL;
    if (ns > 150000000LL)
        ns = 150000000LL;
    CFNumberRef numNs = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &ns);
    BOOL hidOk = [self _setHIDProperty:CFSTR("HIDKeyRepeat") value:numNs];
    CFRelease(numNs);

    int64_t ticks = ns / 15000000LL;
    if (ticks < 1)
        ticks = 1;
    CFNumberRef numTicks = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &ticks);
    CFPreferencesSetValue(CFSTR("KeyRepeat"), numTicks, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFRelease(numTicks);
    return hidOk || YES;
}

- (int64_t)initialKeyRepeatNanoseconds {
    CFTypeRef v = [self _copyHIDProperty:CFSTR("HIDInitialKeyRepeat")];
    if (v) {
        int64_t ns = 300000000LL;
        if (CFGetTypeID(v) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &ns);
        }
        CFRelease(v);
        if (ns > 0)
            return ns;
    }
    CFPropertyListRef pv =
        CFPreferencesCopyValue(CFSTR("InitialKeyRepeat"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    int64_t ticks = 25;
    if (pv) {
        if (CFGetTypeID(pv) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)pv, kCFNumberSInt64Type, &ticks);
        }
        CFRelease(pv);
    }
    if (ticks < 10)
        ticks = 25;
    return ticks * 15000000LL;
}

- (BOOL)setInitialKeyRepeatNanoseconds:(int64_t)ns {
    if (ns < 150000000LL)
        ns = 150000000LL;
    if (ns > 1200000000LL)
        ns = 1200000000LL;
    CFNumberRef numNs = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &ns);
    BOOL hidOk = [self _setHIDProperty:CFSTR("HIDInitialKeyRepeat") value:numNs];
    CFRelease(numNs);

    int64_t ticks = ns / 15000000LL;
    if (ticks < 10)
        ticks = 10;
    CFNumberRef numTicks = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &ticks);
    CFPreferencesSetValue(CFSTR("InitialKeyRepeat"), numTicks, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFRelease(numTicks);
    return hidOk || YES;
}

/* ========================================================================= */
/* 7. Users & Login Options (getpwuid + eden-auth + loginwindow.plist)       */
/* ========================================================================= */

static BOOL SSReadFirstTokenFromFile(const char *path, char *outBuf, size_t outSize) {
    if (!path || !outBuf || outSize < 2)
        return NO;
    FILE *f = fopen(path, "r");
    if (!f)
        return NO;
    char line[256];
    BOOL ok = NO;
    if (fgets(line, sizeof(line), f) != NULL) {
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        char *end = strpbrk(p, "\r\n \t");
        if (end)
            *end = '\0';
        if (*p != '\0') {
            strlcpy(outBuf, p, outSize);
            ok = YES;
        }
    }
    fclose(f);
    return ok;
}

static BOOL SSReadLoginwindowReadyUser(const char *path, char *outBuf, size_t outSize) {
    if (!path || !outBuf || outSize < 2)
        return NO;
    FILE *f = fopen(path, "r");
    if (!f)
        return NO;
    char line[512];
    BOOL ok = NO;
    if (fgets(line, sizeof(line), f) != NULL) {
        char *u = strstr(line, "user=");
        if (u) {
            u += 5;
            char *end = strpbrk(u, " \t\r\n");
            if (end)
                *end = '\0';
            if (*u != '\0' && strcmp(u, "root") != 0) {
                strlcpy(outBuf, u, outSize);
                ok = YES;
            }
        }
    }
    fclose(f);
    return ok;
}

static NSString *SSDetectLoginwindowSessionUser(void) {
    char buf[128] = {0};
    if (SSReadLoginwindowReadyUser("/tmp/loginwindow.ready", buf, sizeof(buf)) ||
        SSReadLoginwindowReadyUser("/var/run/loginwindow.ready", buf, sizeof(buf))) {
        return [NSString stringWithUTF8String:buf];
    }
    if (SSReadFirstTokenFromFile("/etc/eden-login-user", buf, sizeof(buf)) &&
        strcmp(buf, "root") != 0) {
        return [NSString stringWithUTF8String:buf];
    }
    static const char *const kEnvUsers[] = {"EDEN_SESSION_USER", "USER", "LOGNAME", "SUDO_USER"};
    for (size_t i = 0; i < sizeof(kEnvUsers) / sizeof(kEnvUsers[0]); i++) {
        const char *u = getenv(kEnvUsers[i]);
        if (u && u[0] != '\0' && strcmp(u, "root") != 0) {
            return [NSString stringWithUTF8String:u];
        }
    }
    const char *homeEnv = getenv("HOME");
    if (homeEnv && strncmp(homeEnv, "/Users/", 7) == 0 && homeEnv[7] != '\0') {
        const char *slash = strchr(homeEnv + 7, '/');
        size_t n = slash ? (size_t)(slash - (homeEnv + 7)) : strlen(homeEnv + 7);
        if (n > 0 && n < sizeof(buf)) {
            memcpy(buf, homeEnv + 7, n);
            buf[n] = '\0';
            if (strcmp(buf, "root") != 0) {
                return [NSString stringWithUTF8String:buf];
            }
        }
    }
    struct stat cst;
    if (stat("/dev/console", &cst) == 0 && cst.st_uid != 0) {
        struct passwd *pw = getpwuid(cst.st_uid);
        if (pw && pw->pw_name && pw->pw_name[0] && strcmp(pw->pw_name, "root") != 0) {
            return [NSString stringWithUTF8String:pw->pw_name];
        }
    }
    return nil;
}

static BOOL SSPopulateUserInfoFromEdenPasswd(NSString *username, SSUserInfo *info) {
    if (!username || username.length == 0 || !info)
        return NO;
    const char *uname = [username UTF8String];
    if (!uname || uname[0] == '\0')
        return NO;
    FILE *f = fopen("/etc/eden-passwd", "r");
    if (!f)
        return NO;
    char line[512];
    size_t ulen = strlen(uname);
    BOOL found = NO;
    while (fgets(line, sizeof(line), f) != NULL) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        if (strncmp(line, uname, ulen) == 0 && line[ulen] == ':') {
            /* Format: name:pw:uid:gid:class:change:expire:gecos:home:shell */
            char *fields[10] = {0};
            char *p = line;
            for (int i = 0; i < 10 && p; i++) {
                fields[i] = p;
                char *sep = strpbrk(p, ":\r\n");
                if (sep) {
                    if (*sep == ':') {
                        *sep = '\0';
                        p = sep + 1;
                    } else {
                        *sep = '\0';
                        p = NULL;
                    }
                } else {
                    p = NULL;
                }
            }
            info.username = username;
            info.uid = (fields[2] && fields[2][0]) ? (uid_t)strtoul(fields[2], NULL, 10) : 501;
            info.gid = (fields[3] && fields[3][0]) ? (gid_t)strtoul(fields[3], NULL, 10) : 20;
            NSString *gecos =
                (fields[7] && fields[7][0]) ? [NSString stringWithUTF8String:fields[7]] : username;
            NSRange comma = [gecos rangeOfString:@","];
            if (comma.location != NSNotFound) {
                gecos = [gecos substringToIndex:comma.location];
            }
            info.fullName = gecos.length ? gecos : username;
            NSString *rawHome =
                (fields[8] && fields[8][0]) ? [NSString stringWithUTF8String:fields[8]] : nil;
            if (!rawHome || rawHome.length == 0 ||
                (![username isEqualToString:@"root"] &&
                 ([rawHome isEqualToString:@"/var/root"] || [rawHome isEqualToString:@"/"]))) {
                info.homeDirectory = [NSString stringWithFormat:@"/Users/%@", username];
            } else {
                info.homeDirectory = rawHome;
            }
            info.loginShell = (fields[9] && fields[9][0])
                                  ? [NSString stringWithUTF8String:fields[9]]
                                  : @"/bin/zsh";
            found = YES;
            break;
        }
    }
    fclose(f);
    return found;
}

static BOOL SSIsSystemAutologinActive(void) {
    if (access("/tmp/eden-force-login", F_OK) == 0 || access("/etc/eden-force-login", F_OK) == 0) {
        return NO;
    }
    if (access("/etc/eden-autologin", F_OK) == 0 || access("/tmp/eden-autologin", F_OK) == 0) {
        return YES;
    }
    char bootargs[512];
    size_t len = sizeof(bootargs) - 1;
    memset(bootargs, 0, sizeof(bootargs));
    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) == 0) {
        if (strstr(bootargs, "eden_autologin=1") != NULL ||
            strstr(bootargs, "eden.autologin=1") != NULL) {
            return YES;
        }
    }
    return NO;
}

- (SSUserInfo *)currentUserInfo {
    SSUserInfo *info = [[SSUserInfo alloc] init];
    BOOL populated = NO;
    uid_t uid = getuid();

    if (uid == 0) {
        /* Inside an EdenOS desktop session launched by loginwindow, resolve the active
           session user (e.g. eden uid=501) from loginwindow/eden-passwd rather than root. */
        NSString *sessionUser = SSDetectLoginwindowSessionUser();
        if (sessionUser.length > 0 && ![sessionUser isEqualToString:@"root"]) {
            if (SSPopulateUserInfoFromEdenPasswd(sessionUser, info)) {
                populated = YES;
            } else {
                struct passwd *pw = getpwnam([sessionUser UTF8String]);
                if (pw && pw->pw_uid != 0) {
                    info.username =
                        pw->pw_name ? [NSString stringWithUTF8String:pw->pw_name] : sessionUser;
                    NSString *gecos = (pw->pw_gecos && pw->pw_gecos[0])
                                          ? [NSString stringWithUTF8String:pw->pw_gecos]
                                          : info.username;
                    NSRange comma = [gecos rangeOfString:@","];
                    if (comma.location != NSNotFound) {
                        gecos = [gecos substringToIndex:comma.location];
                    }
                    info.fullName = gecos.length ? gecos : info.username;
                    info.uid = pw->pw_uid;
                    info.gid = pw->pw_gid;
                    info.homeDirectory =
                        pw->pw_dir ? [NSString stringWithUTF8String:pw->pw_dir]
                                   : [NSString stringWithFormat:@"/Users/%@", sessionUser];
                    info.loginShell =
                        pw->pw_shell ? [NSString stringWithUTF8String:pw->pw_shell] : @"/bin/zsh";
                    populated = YES;
                } else {
                    info.username = sessionUser;
                    info.fullName = [sessionUser capitalizedString];
                    info.uid = 501;
                    info.gid = 20;
                    info.homeDirectory = [NSString stringWithFormat:@"/Users/%@", sessionUser];
                    info.loginShell = @"/bin/zsh";
                    populated = YES;
                }
            }
        }
    }

    if (!populated) {
        struct passwd *pw = getpwuid(uid);
        if (pw) {
            info.username = pw->pw_name ? [NSString stringWithUTF8String:pw->pw_name] : @"user";
            NSString *gecos = (pw->pw_gecos && pw->pw_gecos[0])
                                  ? [NSString stringWithUTF8String:pw->pw_gecos]
                                  : info.username;
            NSRange comma = [gecos rangeOfString:@","];
            if (comma.location != NSNotFound) {
                gecos = [gecos substringToIndex:comma.location];
            }
            info.fullName = gecos.length ? gecos : info.username;
            info.uid = pw->pw_uid;
            info.gid = pw->pw_gid;
            info.homeDirectory = pw->pw_dir ? [NSString stringWithUTF8String:pw->pw_dir] : @"/";
            info.loginShell =
                pw->pw_shell ? [NSString stringWithUTF8String:pw->pw_shell] : @"/bin/zsh";
        } else {
            info.username = NSUserName() ?: @"user";
            info.fullName = NSFullUserName() ?: info.username;
            info.uid = uid;
            info.gid = getgid();
            info.homeDirectory = NSHomeDirectory() ?: @"/";
            info.loginShell = @"/bin/zsh";
        }
    }

    NSArray<NSString *> *parts = [info.fullName
        componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
    NSMutableString *init = [NSMutableString string];
    for (NSString *p in parts) {
        if (p.length > 0 && init.length < 2) {
            [init appendString:[[p substringToIndex:1] uppercaseString]];
        }
    }
    if (init.length == 0)
        [init appendString:@"U"];
    info.initials = init;
    return info;
}

- (NSString *)_loginwindowPlistPath {
    const char *overridePath = getenv("EDEN_LOGINWINDOW_PLIST");
    if (overridePath && overridePath[0] != '\0') {
        return [NSString stringWithUTF8String:overridePath];
    }
    return kSSLoginwindowPlistPath;
}

- (NSMutableDictionary *)_readLoginwindowPlist {
    NSString *path = [self _loginwindowPlistPath];
    const char *cpath = [path fileSystemRepresentation];
    if (!cpath || access(cpath, R_OK) != 0) {
        return [NSMutableDictionary dictionary];
    }
    FILE *fp = fopen(cpath, "rb");
    if (!fp) {
        return [NSMutableDictionary dictionary];
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return [NSMutableDictionary dictionary];
    }
    long sz = ftell(fp);
    if (sz <= 0 || sz > 1024 * 1024) {
        fclose(fp);
        return [NSMutableDictionary dictionary];
    }
    rewind(fp);
    void *buf = malloc((size_t)sz);
    if (!buf) {
        fclose(fp);
        return [NSMutableDictionary dictionary];
    }
    size_t nr = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    if (nr == 0) {
        free(buf);
        return [NSMutableDictionary dictionary];
    }
    NSData *data = [NSData dataWithBytesNoCopy:buf length:nr freeWhenDone:YES];
    if (data && data.length > 0) {
        id plist = [NSPropertyListSerialization
            propertyListWithData:data
                         options:NSPropertyListMutableContainersAndLeaves
                          format:NULL
                           error:nil];
        if ([plist isKindOfClass:[NSMutableDictionary class]]) {
            return (NSMutableDictionary *)plist;
        }
        if ([plist isKindOfClass:[NSDictionary class]]) {
            return [plist mutableCopy];
        }
    }
    return [NSMutableDictionary dictionary];
}

- (NSString *)autoLoginUser {
    NSDictionary *dict = [self _readLoginwindowPlist];
    id val = dict[@"autoLoginUser"];
    if ([val isKindOfClass:[NSString class]] && ((NSString *)val).length > 0) {
        return (NSString *)val;
    }
    const char *overridePath = getenv("EDEN_LOGINWINDOW_PLIST");
    if ((!overridePath || overridePath[0] == '\0') && ![dict[@"autoLoginDisabled"] boolValue] &&
        SSIsSystemAutologinActive()) {
        NSString *sessionUser = SSDetectLoginwindowSessionUser();
        if (sessionUser.length > 0) {
            return sessionUser;
        }
    }
    return nil;
}

- (BOOL)isAutoLoginEnabledForUser:(NSString *)username {
    NSString *cur = [self autoLoginUser];
    return (cur != nil && username != nil && [cur isEqualToString:username]);
}

- (BOOL)setAutoLoginUser:(NSString *)usernameOrNil error:(NSString **)outError {
    NSString *path = [self _loginwindowPlistPath];
    NSString *dir = [path stringByDeletingLastPathComponent];
    const char *cdir = [dir fileSystemRepresentation];
    if (cdir && access(cdir, F_OK) != 0) {
        NSFileManager *fm = [NSFileManager defaultManager];
        NSError *mkErr = nil;
        if (![fm createDirectoryAtPath:dir
                withIntermediateDirectories:YES
                                 attributes:nil
                                      error:&mkErr]) {
            if (outError)
                *outError = mkErr ? [mkErr localizedDescription]
                                  : @"Failed to create Preferences directory.";
            return NO;
        }
    }

    NSMutableDictionary *dict = [self _readLoginwindowPlist];
    if (usernameOrNil && usernameOrNil.length > 0) {
        dict[@"autoLoginUser"] = usernameOrNil;
        [dict removeObjectForKey:@"autoLoginDisabled"];
    } else {
        [dict removeObjectForKey:@"autoLoginUser"];
        const char *overridePath = getenv("EDEN_LOGINWINDOW_PLIST");
        if (!overridePath || overridePath[0] == '\0') {
            dict[@"autoLoginDisabled"] = @YES;
        }
    }

    NSError *serErr = nil;
    NSData *xmlData = [NSPropertyListSerialization dataWithPropertyList:dict
                                                                 format:NSPropertyListXMLFormat_v1_0
                                                                options:0
                                                                  error:&serErr];
    if (!xmlData) {
        if (outError)
            *outError =
                serErr ? [serErr localizedDescription] : @"Failed to serialize loginwindow plist.";
        return NO;
    }
    const char *cpath = [path fileSystemRepresentation];
    if (!cpath) {
        if (outError)
            *outError = @"Invalid loginwindow plist path.";
        return NO;
    }
    char tmpPath[1024];
    snprintf(tmpPath, sizeof(tmpPath), "%s.tmp.%d", cpath, (int)getpid());
    FILE *fp = fopen(tmpPath, "wb");
    if (!fp) {
        if (outError)
            *outError =
                @"Unable to update automatic login settings (administrator privileges required).";
        return NO;
    }
    size_t nw = fwrite(xmlData.bytes, 1, xmlData.length, fp);
    int ferr = ferror(fp);
    fflush(fp);
    fsync(fileno(fp));
    fclose(fp);
    if (nw != xmlData.length || ferr != 0 || rename(tmpPath, cpath) != 0) {
        unlink(tmpPath);
        if (outError)
            *outError =
                @"Unable to update automatic login settings (administrator privileges required).";
        return NO;
    }
    chmod(cpath, 0644);
    return YES;
}

static int SSRunEdenAuth(NSArray<NSString *> *args, NSString *stdinPassword, NSString **outErr) {
    NSString *authPath = kSSEdenAuthPath;
    if (access([authPath UTF8String], X_OK) != 0) {
        if (outErr)
            *outErr = @"/usr/libexec/eden-auth is not installed on this system.";
        return ENOENT;
    }

    int pfd[2];
    if (pipe(pfd) != 0) {
        if (outErr)
            *outErr = @"Failed to create pipe for eden-auth.";
        return errno;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        if (outErr)
            *outErr = @"Failed to fork eden-auth.";
        return errno;
    }
    if (pid == 0) {
        close(pfd[1]);
        dup2(pfd[0], STDIN_FILENO);
        close(pfd[0]);
        NSUInteger argc = args.count + 1;
        char **argv = (char **)calloc(argc + 1, sizeof(char *));
        argv[0] = (char *)[authPath UTF8String];
        for (NSUInteger i = 0; i < args.count; i++) {
            argv[i + 1] = (char *)[args[i] UTF8String];
        }
        argv[argc] = NULL;
        execv([authPath UTF8String], argv);
        _exit(127);
    }

    close(pfd[0]);
    if (stdinPassword) {
        NSString *line = [stdinPassword stringByAppendingString:@"\n"];
        NSData *d = [line dataUsingEncoding:NSUTF8StringEncoding];
        if (d.length > 0) {
            (void)write(pfd[1], d.bytes, d.length);
        }
    }
    close(pfd[1]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            break;
    }
    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    if (outErr)
        *outErr = @"eden-auth terminated abnormally.";
    return -1;
}

- (BOOL)changePasswordForUser:(NSString *)username
              currentPassword:(NSString *)currentPassword
                  newPassword:(NSString *)newPassword
                        error:(NSString **)outError {
    if (!username || username.length == 0) {
        if (outError)
            *outError = @"Username is required.";
        return NO;
    }
    if (!newPassword || newPassword.length == 0) {
        if (outError)
            *outError = @"New password cannot be empty.";
        return NO;
    }

    /* If a current password was provided, verify it first via eden-auth --verify. */
    if (currentPassword && currentPassword.length > 0) {
        NSString *vErr = nil;
        int vrc = SSRunEdenAuth(@[ @"--verify", username ], currentPassword, &vErr);
        if (vrc != 0) {
            if (outError)
                *outError = vErr ?: @"Current password verification failed.";
            return NO;
        }
    }

    NSString *sErr = nil;
    int rc = SSRunEdenAuth(@[ @"--set-password", username ], newPassword, &sErr);
    if (rc != 0) {
        if (outError) {
            *outError =
                sErr
                    ?: [NSString
                           stringWithFormat:@"eden-auth --set-password failed (exit %d).", rc];
        }
        return NO;
    }
    return YES;
}

/* ========================================================================= */
/* 8. Privacy & Security (Opt-In by default — all OFF unless enabled)        */
/* ========================================================================= */

- (BOOL)_harmonyOptInBoolForKey:(CFStringRef)key {
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
    CFPropertyListRef val = CFPreferencesCopyValue(
        key, CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL enabled = NO;
    if (val) {
        if (CFGetTypeID(val) == CFBooleanGetTypeID()) {
            enabled = CFBooleanGetValue((CFBooleanRef)val) ? YES : NO;
        } else if (CFGetTypeID(val) == CFNumberGetTypeID()) {
            int num = 0;
            if (CFNumberGetValue((CFNumberRef)val, kCFNumberIntType, &num)) {
                enabled = (num != 0);
            }
        }
        CFRelease(val);
    }
    return enabled;
}

- (BOOL)_setHarmonyOptInBool:(BOOL)enabled forKey:(CFStringRef)key {
    CFPreferencesSetValue(key, enabled ? kCFBooleanTrue : kCFBooleanFalse,
                          CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("org.edenos.Harmony"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
    return YES;
}

- (BOOL)isLocalAIEnabled {
    return [self _harmonyOptInBoolForKey:CFSTR("EnableLocalAI")];
}

- (BOOL)setLocalAIEnabled:(BOOL)enabled {
    return [self _setHarmonyOptInBool:enabled forKey:CFSTR("EnableLocalAI")];
}

- (BOOL)isLocationServicesEnabled {
    return [self _harmonyOptInBoolForKey:CFSTR("EnableLocationServices")];
}

- (BOOL)setLocationServicesEnabled:(BOOL)enabled {
    return [self _setHarmonyOptInBool:enabled forKey:CFSTR("EnableLocationServices")];
}

- (BOOL)isDiagnosticsTelemetryEnabled {
    return [self _harmonyOptInBoolForKey:CFSTR("EnableDiagnosticsTelemetry")];
}

- (BOOL)setDiagnosticsTelemetryEnabled:(BOOL)enabled {
    return [self _setHarmonyOptInBool:enabled forKey:CFSTR("EnableDiagnosticsTelemetry")];
}

- (BOOL)isCloudSyncEnabled {
    return [self _harmonyOptInBoolForKey:CFSTR("EnableCloudSync")];
}

- (BOOL)setCloudSyncEnabled:(BOOL)enabled {
    return [self _setHarmonyOptInBool:enabled forKey:CFSTR("EnableCloudSync")];
}

/* ========================================================================= */
/* 9. Battery & Power (IOKit IOPMPowerSource / AppleSmartBattery)            */
/* ========================================================================= */

static NSInteger SSDictInteger(NSDictionary *dict, NSString *key, NSInteger defVal) {
    id val = dict[key];
    if ([val isKindOfClass:[NSNumber class]]) {
        return [(NSNumber *)val integerValue];
    }
    return defVal;
}

- (SSBatteryInfo *)readBatteryInfo {
    SSBatteryInfo *info = [[SSBatteryInfo alloc] init];
    info.hasBattery = NO;
    info.currentCapacity = 0;
    info.maxCapacity = 0;
    info.percentage = -1;
    info.isCharging = NO;
    info.externalConnected = YES;
    info.cycleCount = 0;
    info.healthPercent = 0;
    info.powerSourceName = @"AC Power (Desktop / VM)";

    const char *classes[] = {"AppleSmartBattery", "IOPMPowerSource"};
    for (size_t i = 0; i < sizeof(classes) / sizeof(classes[0]); i++) {
        CFMutableDictionaryRef matching = IOServiceMatching(classes[i]);
        if (!matching)
            continue;
        io_service_t svc = IOServiceGetMatchingService(kIOMasterPortDefault, matching);
        if (svc == IO_OBJECT_NULL)
            continue;

        CFMutableDictionaryRef props = NULL;
        kern_return_t kr =
            IORegistryEntryCreateCFProperties(svc, &props, kCFAllocatorDefault, kNilOptions);
        IOObjectRelease(svc);
        if (kr != KERN_SUCCESS || !props) {
            if (props)
                CFRelease(props);
            continue;
        }

        NSDictionary *dict = (__bridge_transfer NSDictionary *)props;
        id installedObj = dict[@"BatteryInstalled"];
        BOOL installed =
            installedObj ? [installedObj boolValue] : (dict[@"CurrentCapacity"] != nil);
        if (!installed) {
            continue;
        }

        info.hasBattery = YES;
        info.powerSourceName = @"Internal Battery";
        info.currentCapacity = SSDictInteger(dict, @"CurrentCapacity", 0);
        info.maxCapacity = SSDictInteger(dict, @"MaxCapacity", 100);
        if (info.maxCapacity > 0) {
            NSInteger pct =
                (NSInteger)llround((double)info.currentCapacity * 100.0 / (double)info.maxCapacity);
            if (pct < 0)
                pct = 0;
            if (pct > 100)
                pct = 100;
            info.percentage = pct;
        } else {
            info.percentage = info.currentCapacity;
        }
        info.isCharging = [dict[@"IsCharging"] boolValue];
        info.externalConnected = [dict[@"ExternalConnected"] boolValue];
        info.cycleCount = SSDictInteger(dict, @"CycleCount", 0);

        NSInteger designCap = SSDictInteger(dict, @"DesignCapacity", 0);
        NSInteger rawMaxCap = SSDictInteger(dict, @"AppleRawMaxCapacity", 0);
        if (designCap > 0 && rawMaxCap > 0) {
            NSInteger hp = (NSInteger)llround((double)rawMaxCap * 100.0 / (double)designCap);
            if (hp > 100)
                hp = 100;
            if (hp < 0)
                hp = 0;
            info.healthPercent = hp;
        }
        break;
    }

    return info;
}

+ (NSString *)formatBatteryStatus:(SSBatteryInfo *)info {
    if (!info || !info.hasBattery) {
        return @"AC Power (Desktop / VM)";
    }
    NSInteger pct = info.percentage;
    if (pct < 0)
        pct = 0;
    if (pct > 100)
        pct = 100;
    if (info.isCharging) {
        return [NSString stringWithFormat:@"%ld%% • Charging", (long)pct];
    }
    if (info.externalConnected && pct >= 99) {
        return [NSString stringWithFormat:@"%ld%% • Charged (AC Power)", (long)pct];
    }
    if (info.externalConnected) {
        return [NSString stringWithFormat:@"%ld%% • Power Adapter", (long)pct];
    }
    return [NSString stringWithFormat:@"%ld%% • On Battery", (long)pct];
}

/* ========================================================================= */
/* 10. Date & Time (com.apple.menuextra.clock + timezone)                    */
/* ========================================================================= */

static CFStringRef const kSSClockDomain = CFSTR("com.apple.menuextra.clock");

- (NSString *)currentTimeZoneName {
    /* First honor explicit preference if user selected one in Settings without root. */
    CFPreferencesSynchronize(kSSClockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPropertyListRef pv = CFPreferencesCopyValue(CFSTR("TimeZoneName"), kSSClockDomain,
                                                  kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (pv) {
        if (CFGetTypeID(pv) == CFStringGetTypeID()) {
            NSString *prefTZ = SSNSStringFromCF((CFStringRef)pv);
            CFRelease(pv);
            if (prefTZ.length > 0 && [NSTimeZone timeZoneWithName:prefTZ] != nil) {
                return prefTZ;
            }
        } else {
            CFRelease(pv);
        }
    }

    char linkBuf[PATH_MAX];
    ssize_t len = readlink("/etc/localtime", linkBuf, sizeof(linkBuf) - 1);
    if (len > 0) {
        linkBuf[len] = '\0';
        NSString *target = [NSString stringWithUTF8String:linkBuf];
        NSRange range = [target rangeOfString:@"zoneinfo/"];
        if (range.location != NSNotFound) {
            NSString *tz = [target substringFromIndex:NSMaxRange(range)];
            if (tz.length > 0)
                return tz;
        }
    }

    NSTimeZone *sys = [NSTimeZone systemTimeZone];
    return sys.name ?: @"UTC";
}

- (NSArray<NSString *> *)commonTimeZoneNames {
    NSArray<NSString *> *preferred = @[
        @"UTC", @"America/Los_Angeles", @"America/Denver", @"America/Chicago", @"America/New_York",
        @"America/Toronto", @"America/Sao_Paulo", @"Europe/London", @"Europe/Paris",
        @"Europe/Berlin", @"Europe/Zurich", @"Europe/Amsterdam", @"Asia/Dubai", @"Asia/Kolkata",
        @"Asia/Singapore", @"Asia/Tokyo", @"Asia/Seoul", @"Asia/Shanghai", @"Australia/Sydney",
        @"Pacific/Auckland"
    ];
    NSSet<NSString *> *known = [NSSet setWithArray:[NSTimeZone knownTimeZoneNames]];
    NSMutableArray<NSString *> *out = [NSMutableArray array];
    for (NSString *name in preferred) {
        if (known.count == 0 || [known containsObject:name] || [name isEqualToString:@"UTC"]) {
            [out addObject:name];
        }
    }
    NSString *cur = [self currentTimeZoneName];
    if (cur.length > 0 && ![out containsObject:cur]) {
        [out insertObject:cur atIndex:0];
    }
    if (out.count == 0) {
        [out addObject:@"UTC"];
    }
    return out;
}

- (BOOL)setTimeZoneName:(NSString *)tzName error:(NSString **)outError {
    if (!tzName || tzName.length == 0 || ![NSTimeZone timeZoneWithName:tzName]) {
        if (outError)
            *outError = @"Invalid time zone identifier.";
        return NO;
    }

    /* Persist user preference in com.apple.menuextra.clock. */
    CFStringRef cfTZ = (__bridge CFStringRef)tzName;
    CFPreferencesSetValue(CFSTR("TimeZoneName"), cfTZ, kSSClockDomain, kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kSSClockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);

    /* Attempt atomic /etc/localtime symlink update when running with sufficient privilege. */
    NSString *zonePath = [NSString stringWithFormat:@"/usr/share/zoneinfo/%@", tzName];
    if (access([zonePath fileSystemRepresentation], R_OK) == 0) {
        NSString *tmpLink = @"/etc/.localtime.eden.tmp";
        unlink([tmpLink fileSystemRepresentation]);
        if (symlink([zonePath fileSystemRepresentation], [tmpLink fileSystemRepresentation]) == 0) {
            if (rename([tmpLink fileSystemRepresentation], "/etc/localtime") != 0) {
                unlink([tmpLink fileSystemRepresentation]);
            }
        }
    }

    notify_post("com.apple.system.timezone");
    notify_post("com.apple.system.clock_set");
    return YES;
}

- (BOOL)_clockBoolForKey:(CFStringRef)key defaultValue:(BOOL)defVal {
    CFPreferencesSynchronize(kSSClockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPropertyListRef pv =
        CFPreferencesCopyValue(key, kSSClockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL val = defVal;
    if (pv) {
        if (CFGetTypeID(pv) == CFBooleanGetTypeID()) {
            val = CFBooleanGetValue((CFBooleanRef)pv) ? YES : NO;
        } else if (CFGetTypeID(pv) == CFNumberGetTypeID()) {
            int n = 0;
            CFNumberGetValue((CFNumberRef)pv, kCFNumberIntType, &n);
            val = (n != 0);
        }
        CFRelease(pv);
    }
    return val;
}

- (BOOL)_setClockBool:(BOOL)enabled forKey:(CFStringRef)key {
    CFBooleanRef b = enabled ? kCFBooleanTrue : kCFBooleanFalse;
    CFPreferencesSetValue(key, b, kSSClockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL ok =
        CFPreferencesSynchronize(kSSClockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    notify_post("com.apple.system.clock_set");
    return ok;
}

- (BOOL)isClock24HourEnabled {
    return [self _clockBoolForKey:CFSTR("Show24Hour") defaultValue:NO];
}

- (BOOL)setClock24HourEnabled:(BOOL)enabled {
    return [self _setClockBool:enabled forKey:CFSTR("Show24Hour")];
}

- (BOOL)isClockShowSecondsEnabled {
    return [self _clockBoolForKey:CFSTR("ShowSeconds") defaultValue:NO];
}

- (BOOL)setClockShowSecondsEnabled:(BOOL)enabled {
    return [self _setClockBool:enabled forKey:CFSTR("ShowSeconds")];
}

- (BOOL)isClockShowDayOfWeekEnabled {
    return [self _clockBoolForKey:CFSTR("ShowDayOfWeek") defaultValue:YES];
}

- (BOOL)setClockShowDayOfWeekEnabled:(BOOL)enabled {
    return [self _setClockBool:enabled forKey:CFSTR("ShowDayOfWeek")];
}

+ (NSString *)formatClockSampleFor24Hour:(BOOL)is24Hour
                             showSeconds:(BOOL)showSeconds
                           showDayOfWeek:(BOOL)showDay
                                    date:(NSDate *)date
                                timeZone:(NSTimeZone *)tz {
    NSDateFormatter *fmt = [[NSDateFormatter alloc] init];
    [fmt setLocale:[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]];
    [fmt setTimeZone:(tz ?: [NSTimeZone systemTimeZone])];
    NSString *dayPrefix = showDay ? @"EEE " : @"";
    NSString *timeFmt = is24Hour ? (showSeconds ? @"HH:mm:ss" : @"HH:mm")
                                 : (showSeconds ? @"h:mm:ss a" : @"h:mm a");
    [fmt setDateFormat:[dayPrefix stringByAppendingString:timeFmt]];
    return [fmt stringFromDate:(date ?: [NSDate date])];
}

/* ========================================================================= */
/* 11. Dock & Menu Bar (com.apple.dock)                                      */
/* ========================================================================= */

static CFStringRef const kSSDockDomain = CFSTR("com.apple.dock");

+ (NSInteger)clampDockTileSize:(NSInteger)tileSize {
    if (tileSize < 32)
        return 32;
    if (tileSize > 72)
        return 72;
    return tileSize;
}

+ (NSString *)normalizeDockOrientation:(NSString *)orientation {
    if (!orientation || orientation.length == 0)
        return @"bottom";
    NSString *lower = [orientation lowercaseString];
    if ([lower isEqualToString:@"left"] || [lower isEqualToString:@"right"] ||
        [lower isEqualToString:@"bottom"]) {
        return lower;
    }
    return @"bottom";
}

- (NSInteger)dockTileSize {
    CFPreferencesSynchronize(kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPropertyListRef pv = CFPreferencesCopyValue(CFSTR("tilesize"), kSSDockDomain,
                                                  kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    NSInteger sz = 48;
    if (pv) {
        if (CFGetTypeID(pv) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)pv, kCFNumberNSIntegerType, &sz);
        }
        CFRelease(pv);
    }
    return [SSBackend clampDockTileSize:sz];
}

- (BOOL)setDockTileSize:(NSInteger)tileSize {
    NSInteger clamped = [SSBackend clampDockTileSize:tileSize];
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberNSIntegerType, &clamped);
    if (!num)
        return NO;
    CFPreferencesSetValue(CFSTR("tilesize"), num, kSSDockDomain, kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    BOOL ok =
        CFPreferencesSynchronize(kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFRelease(num);
    notify_post("com.apple.dock.prefschanged");
    return ok;
}

- (BOOL)_dockBoolForKey:(CFStringRef)key defaultValue:(BOOL)defVal {
    CFPreferencesSynchronize(kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPropertyListRef pv =
        CFPreferencesCopyValue(key, kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL val = defVal;
    if (pv) {
        if (CFGetTypeID(pv) == CFBooleanGetTypeID()) {
            val = CFBooleanGetValue((CFBooleanRef)pv) ? YES : NO;
        } else if (CFGetTypeID(pv) == CFNumberGetTypeID()) {
            int n = 0;
            CFNumberGetValue((CFNumberRef)pv, kCFNumberIntType, &n);
            val = (n != 0);
        }
        CFRelease(pv);
    }
    return val;
}

- (BOOL)_setDockBool:(BOOL)enabled forKey:(CFStringRef)key {
    CFBooleanRef b = enabled ? kCFBooleanTrue : kCFBooleanFalse;
    CFPreferencesSetValue(key, b, kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL ok =
        CFPreferencesSynchronize(kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    notify_post("com.apple.dock.prefschanged");
    return ok;
}

- (BOOL)isDockAutoHideEnabled {
    return [self _dockBoolForKey:CFSTR("autohide") defaultValue:NO];
}

- (BOOL)setDockAutoHideEnabled:(BOOL)enabled {
    return [self _setDockBool:enabled forKey:CFSTR("autohide")];
}

- (BOOL)isDockMagnificationEnabled {
    return [self _dockBoolForKey:CFSTR("magnification") defaultValue:YES];
}

- (BOOL)setDockMagnificationEnabled:(BOOL)enabled {
    return [self _setDockBool:enabled forKey:CFSTR("magnification")];
}

- (NSString *)dockOrientation {
    CFPreferencesSynchronize(kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPropertyListRef pv = CFPreferencesCopyValue(CFSTR("orientation"), kSSDockDomain,
                                                  kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    NSString *orient = @"bottom";
    if (pv) {
        if (CFGetTypeID(pv) == CFStringGetTypeID()) {
            orient = SSNSStringFromCF((CFStringRef)pv);
        }
        CFRelease(pv);
    }
    return [SSBackend normalizeDockOrientation:orient];
}

- (BOOL)setDockOrientation:(NSString *)orientation {
    NSString *norm = [SSBackend normalizeDockOrientation:orientation];
    CFPreferencesSetValue(CFSTR("orientation"), (__bridge CFStringRef)norm, kSSDockDomain,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL ok =
        CFPreferencesSynchronize(kSSDockDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    notify_post("com.apple.dock.prefschanged");
    return ok;
}

@end
