/* SPDX-License-Identifier: MPL-2.0 */
#import <Cocoa/Cocoa.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreGraphics/CoreGraphics.h>
#import <SystemConfiguration/SystemConfiguration.h>

/* ---- 1. General -> About ---- */
@interface SSAboutInfo : NSObject
@property (nonatomic, copy) NSString *osName;
@property (nonatomic, copy) NSString *osRelease;
@property (nonatomic, copy) NSString *osVersion;
@property (nonatomic, copy) NSString *hostname;
@property (nonatomic, copy) NSString *hwModel;
@property (nonatomic, copy) NSString *cpuBrand;
@property (nonatomic, assign) int32_t cpuCount;
@property (nonatomic, assign) uint64_t memoryBytes;
@property (nonatomic, copy) NSString *architecture;
@property (nonatomic, assign) uint64_t diskTotalBytes;
@property (nonatomic, assign) uint64_t diskFreeBytes;
@property (nonatomic, copy) NSString *displaySummary;
@end

/* ---- 3. Displays ---- */
@interface SSDisplayModeInfo : NSObject
@property (nonatomic, assign) NSUInteger width;
@property (nonatomic, assign) NSUInteger height;
@property (nonatomic, assign) double refreshRate;
@property (nonatomic, assign) BOOL hiDPI;
@property (nonatomic, assign) BOOL hasNativeMode;
@property (nonatomic, assign) CGDisplayModeRef nativeMode; /* retained if non-NULL */
- (NSString *)label;
@end

/* ---- 4. Sound ---- */
@interface SSAudioDeviceInfo : NSObject
@property (nonatomic, assign) AudioDeviceID deviceID;
@property (nonatomic, copy) NSString *name;
@property (nonatomic, assign) BOOL isDefaultOutput;
@end

/* ---- 5. Network & Wi-Fi ---- */
@interface SSNetInterfaceInfo : NSObject
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *ipv4Address;
@property (nonatomic, copy) NSString *netmask;
@property (nonatomic, copy) NSString *router;
@property (nonatomic, assign) BOOL active;
@end

@interface SSWiFiStatus : NSObject
@property (nonatomic, assign) BOOL available;
@property (nonatomic, copy) NSString *interfaceName;
@property (nonatomic, assign) BOOL powerOn;
@property (nonatomic, copy) NSString *ssid;
@property (nonatomic, assign) NSInteger rssi;
@property (nonatomic, assign) NSInteger channel;
@property (nonatomic, copy) NSString *statusText;
@end

/* ---- 7. Users & Login Options ---- */
@interface SSUserInfo : NSObject
@property (nonatomic, copy) NSString *username;
@property (nonatomic, copy) NSString *fullName;
@property (nonatomic, copy) NSString *initials;
@property (nonatomic, assign) uid_t uid;
@property (nonatomic, assign) gid_t gid;
@property (nonatomic, copy) NSString *homeDirectory;
@property (nonatomic, copy) NSString *loginShell;
@end

/* ---- 9. Battery & Power ---- */
@interface SSBatteryInfo : NSObject
@property (nonatomic, assign) BOOL hasBattery;
@property (nonatomic, assign) NSInteger currentCapacity;
@property (nonatomic, assign) NSInteger maxCapacity;
@property (nonatomic, assign) NSInteger percentage;
@property (nonatomic, assign) BOOL isCharging;
@property (nonatomic, assign) BOOL externalConnected;
@property (nonatomic, assign) NSInteger cycleCount;
@property (nonatomic, assign) NSInteger healthPercent;
@property (nonatomic, copy) NSString *powerSourceName;
@end

@interface SSBackend : NSObject

+ (instancetype)sharedBackend;

/* 1. General -> About */
- (SSAboutInfo *)readAboutInfo;
+ (NSString *)formatBytes:(uint64_t)bytes;

/* 2. Wallpaper & Appearance */
- (BOOL)isDarkMode;
- (BOOL)setDarkMode:(BOOL)dark;
- (NSInteger)harmonyThemeFamily;
- (BOOL)setHarmonyThemeFamily:(NSInteger)family;
- (NSString *)harmonyThemeId;
- (BOOL)setHarmonyThemeId:(NSString *)themeId;
- (NSInteger)harmonyAccentColor;
- (BOOL)setHarmonyAccentColor:(NSInteger)accent;
- (BOOL)isBackdropBlurEnabled;
- (BOOL)setBackdropBlurEnabled:(BOOL)enabled;
- (NSArray<NSString *> *)availableWallpaperPaths;
- (NSString *)selectedWallpaperPath;
- (BOOL)setSelectedWallpaperPath:(NSString *)path;
- (NSImage *)thumbnailForWallpaperPath:(NSString *)path maxPixelSize:(NSUInteger)maxPx;

/* 3. Displays */
- (CGDirectDisplayID)mainDisplayID;
- (NSArray<SSDisplayModeInfo *> *)availableDisplayModes;
- (SSDisplayModeInfo *)currentDisplayMode;
- (BOOL)applyDisplayMode:(SSDisplayModeInfo *)mode error:(NSString **)outError;
- (double)displayScaleFactor;
- (BOOL)setDisplayScaleFactor:(double)scale;
- (BOOL)brightnessSupported;
- (float)displayBrightness;
- (BOOL)setDisplayBrightness:(float)value;

/* 4. Sound (CoreAudio HAL) */
- (NSArray<SSAudioDeviceInfo *> *)outputAudioDevices;
- (AudioDeviceID)defaultOutputAudioDevice;
- (BOOL)setDefaultOutputAudioDevice:(AudioDeviceID)deviceID;
- (float)masterVolumeScalar;
- (float)masterVolumeDecibels;
- (BOOL)setMasterVolumeScalar:(float)scalar;
- (BOOL)isMuted;
- (BOOL)setMuted:(BOOL)muted;
- (BOOL)playTestAlertSound;
- (void)startAudioPropertyListenerWithCallback:(void (^)(void))callback;
- (void)stopAudioPropertyListener;

/* 5. Network & Wi-Fi (SystemConfiguration + getifaddrs + CoreWLAN) */
- (NSArray<SSNetInterfaceInfo *> *)activeNetworkInterfaces;
- (NSString *)globalRouterAddress;
- (NSArray<NSString *> *)dnsServers;
- (NSArray<NSString *> *)dnsSearchDomains;
- (BOOL)setDNSServers:(NSArray<NSString *> *)servers
        searchDomains:(NSArray<NSString *> *)domains
                error:(NSString **)outError;
- (BOOL)resetDNSToAutomaticWithError:(NSString **)outError;
- (SSWiFiStatus *)readWiFiStatus;
- (NSArray<NSString *> *)scanWiFiSSIDs:(NSString **)outError;
- (BOOL)joinWiFiSSID:(NSString *)ssid password:(NSString *)password error:(NSString **)outError;

/* 6. Keyboard & Mouse/Trackpad (IOKit HID + NSGlobalDomain) */
- (BOOL)isNaturalScrollingEnabled;
- (BOOL)setNaturalScrollingEnabled:(BOOL)enabled;
- (double)pointerTrackingSpeed;
- (BOOL)setPointerTrackingSpeed:(double)speed;
- (int64_t)keyRepeatNanoseconds;
- (BOOL)setKeyRepeatNanoseconds:(int64_t)ns;
- (int64_t)initialKeyRepeatNanoseconds;
- (BOOL)setInitialKeyRepeatNanoseconds:(int64_t)ns;

/* 7. Users & Login Options (getpwuid + /usr/libexec/eden-auth + loginwindow.plist) */
- (SSUserInfo *)currentUserInfo;
- (BOOL)isAutoLoginEnabledForUser:(NSString *)username;
- (NSString *)autoLoginUser;
- (BOOL)setAutoLoginUser:(NSString *)usernameOrNil error:(NSString **)outError;
- (BOOL)changePasswordForUser:(NSString *)username
              currentPassword:(NSString *)currentPassword
                  newPassword:(NSString *)newPassword
                        error:(NSString **)outError;

/* 8. Privacy & Security (Opt-In by default — all OFF unless explicitly enabled) */
- (BOOL)isLocalAIEnabled;
- (BOOL)setLocalAIEnabled:(BOOL)enabled;
- (BOOL)isLocationServicesEnabled;
- (BOOL)setLocationServicesEnabled:(BOOL)enabled;
- (BOOL)isDiagnosticsTelemetryEnabled;
- (BOOL)setDiagnosticsTelemetryEnabled:(BOOL)enabled;
- (BOOL)isCloudSyncEnabled;
- (BOOL)setCloudSyncEnabled:(BOOL)enabled;

/* 9. Battery & Power (IOKit IOPMPowerSource / AppleSmartBattery) */
- (SSBatteryInfo *)readBatteryInfo;
+ (NSString *)formatBatteryStatus:(SSBatteryInfo *)info;

/* 10. Date & Time (com.apple.menuextra.clock + timezone) */
- (NSString *)currentTimeZoneName;
- (NSArray<NSString *> *)commonTimeZoneNames;
- (BOOL)setTimeZoneName:(NSString *)tzName error:(NSString **)outError;
- (BOOL)isClock24HourEnabled;
- (BOOL)setClock24HourEnabled:(BOOL)enabled;
- (BOOL)isClockShowSecondsEnabled;
- (BOOL)setClockShowSecondsEnabled:(BOOL)enabled;
- (BOOL)isClockShowDayOfWeekEnabled;
- (BOOL)setClockShowDayOfWeekEnabled:(BOOL)enabled;
+ (NSString *)formatClockSampleFor24Hour:(BOOL)is24Hour
                             showSeconds:(BOOL)showSeconds
                           showDayOfWeek:(BOOL)showDay
                                    date:(NSDate *)date
                                timeZone:(NSTimeZone *)tz;

/* 11. Dock & Menu Bar (com.apple.dock) */
+ (NSInteger)clampDockTileSize:(NSInteger)tileSize;
+ (NSString *)normalizeDockOrientation:(NSString *)orientation;
- (NSInteger)dockTileSize;
- (BOOL)setDockTileSize:(NSInteger)tileSize;
- (BOOL)isDockAutoHideEnabled;
- (BOOL)setDockAutoHideEnabled:(BOOL)enabled;
- (BOOL)isDockMagnificationEnabled;
- (BOOL)setDockMagnificationEnabled:(BOOL)enabled;
- (NSString *)dockOrientation;
- (BOOL)setDockOrientation:(NSString *)orientation;

@end
