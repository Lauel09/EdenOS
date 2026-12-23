/* SPDX-License-Identifier: MPL-2.0 */
/* Clean-room ScreenCaptureKit implementation matching macOS ABI and defaults. */

#import "ScreenCaptureKit.h"
#include <pthread.h>
#include <unistd.h>

NSString *const SCStreamErrorDomain = @"com.apple.ScreenCaptureKit.SCStreamErrorDomain";

SCStreamFrameInfo const SCStreamFrameInfoStatus = @"SCStreamUpdateFrameStatus";
SCStreamFrameInfo const SCStreamFrameInfoDisplayTime = @"SCStreamUpdateFrameDisplayTime";
SCStreamFrameInfo const SCStreamFrameInfoScaleFactor = @"SCStreamUpdateFrameDisplayResolution";
SCStreamFrameInfo const SCStreamFrameInfoContentScale = @"SCStreamUpdateFrameContentScale";
SCStreamFrameInfo const SCStreamFrameInfoContentRect = @"SCStreamUpdateFrameContentRect";
SCStreamFrameInfo const SCStreamFrameInfoDirtyRects = @"SCStreamUpdateFrameDirtyRect";
SCStreamFrameInfo const SCStreamFrameInfoScreenRect = @"SCStreamUpdateFrameScreenRect";
SCStreamFrameInfo const SCStreamFrameInfoBoundingRect = @"SCStreamUpdateFrameBoundingRect";
SCStreamFrameInfo const SCStreamFrameInfoPresenterOverlayContentRect =
    @"SCStreamUpdateFramePresenterOverlayContentRect";

static const OSType kSCPixelFormat420v = 0x34323076U; /* '420v' */
static const OSType kSCPixelFormatL10r = 0x6C313072U; /* 'l10r' */

static NSError *sc_make_error(SCStreamErrorCode code, NSString *description) {
    NSDictionary *userInfo =
        description ? @{NSLocalizedDescriptionKey : description} : nil;
    return [NSError errorWithDomain:SCStreamErrorDomain code:code userInfo:userInfo];
}

/* ========================================================================
 * SCRunningApplication
 * ======================================================================== */

@interface SCRunningApplication ()
- (instancetype)_initWithBundleIdentifier:(NSString *)bundleID
                          applicationName:(NSString *)appName
                                processID:(pid_t)pid;
@end

@implementation SCRunningApplication {
    NSString *_bundleIdentifier;
    NSString *_applicationName;
    pid_t _processID;
}

- (instancetype)_initWithBundleIdentifier:(NSString *)bundleID
                          applicationName:(NSString *)appName
                                processID:(pid_t)pid {
    self = [super init];
    if (self) {
        _bundleIdentifier = bundleID ? [bundleID copy] : @"";
        _applicationName = appName ? [appName copy] : @"";
        _processID = pid;
    }
    return self;
}

- (NSString *)bundleIdentifier {
    return _bundleIdentifier;
}

- (NSString *)applicationName {
    return _applicationName;
}

- (pid_t)processID {
    return _processID;
}

@end

/* ========================================================================
 * SCWindow
 * ======================================================================== */

@interface SCWindow ()
- (instancetype)_initWithWindowID:(CGWindowID)windowID
                            frame:(CGRect)frame
                            title:(NSString *_Nullable)title
                      windowLayer:(NSInteger)windowLayer
                owningApplication:(SCRunningApplication *_Nullable)owningApp
                         onScreen:(BOOL)onScreen
                           active:(BOOL)active;
@end

@implementation SCWindow {
    CGWindowID _windowID;
    CGRect _frame;
    NSString *_title;
    NSInteger _windowLayer;
    SCRunningApplication *_owningApplication;
    BOOL _onScreen;
    BOOL _active;
}

- (instancetype)_initWithWindowID:(CGWindowID)windowID
                            frame:(CGRect)frame
                            title:(NSString *_Nullable)title
                      windowLayer:(NSInteger)windowLayer
                owningApplication:(SCRunningApplication *_Nullable)owningApp
                         onScreen:(BOOL)onScreen
                           active:(BOOL)active {
    self = [super init];
    if (self) {
        _windowID = windowID;
        _frame = frame;
        _title = [title copy];
        _windowLayer = windowLayer;
        _owningApplication = owningApp;
        _onScreen = onScreen;
        _active = active;
    }
    return self;
}

- (CGWindowID)windowID {
    return _windowID;
}

- (CGRect)frame {
    return _frame;
}

- (NSString *)title {
    return _title;
}

- (NSInteger)windowLayer {
    return _windowLayer;
}

- (SCRunningApplication *)owningApplication {
    return _owningApplication;
}

- (BOOL)isOnScreen {
    return _onScreen;
}

- (BOOL)isActive {
    return _active;
}

@end

/* ========================================================================
 * SCDisplay
 * ======================================================================== */

@interface SCDisplay ()
- (instancetype)_initWithDisplayID:(CGDirectDisplayID)displayID
                             width:(NSInteger)width
                            height:(NSInteger)height
                             frame:(CGRect)frame;
@end

@implementation SCDisplay {
    CGDirectDisplayID _displayID;
    NSInteger _width;
    NSInteger _height;
    CGRect _frame;
}

- (instancetype)_initWithDisplayID:(CGDirectDisplayID)displayID
                             width:(NSInteger)width
                            height:(NSInteger)height
                             frame:(CGRect)frame {
    self = [super init];
    if (self) {
        _displayID = displayID;
        _width = width;
        _height = height;
        _frame = frame;
    }
    return self;
}

- (CGDirectDisplayID)displayID {
    return _displayID;
}

- (NSInteger)width {
    return _width;
}

- (NSInteger)height {
    return _height;
}

- (CGRect)frame {
    return _frame;
}

@end

/* ========================================================================
 * SCShareableContentInfo
 * ======================================================================== */

@interface SCShareableContentInfo ()
- (instancetype)_initWithStyle:(SCShareableContentStyle)style
               pointPixelScale:(float)pointPixelScale
                   contentRect:(CGRect)contentRect;
@end

@implementation SCShareableContentInfo {
    SCShareableContentStyle _style;
    float _pointPixelScale;
    CGRect _contentRect;
}

- (instancetype)_initWithStyle:(SCShareableContentStyle)style
               pointPixelScale:(float)pointPixelScale
                   contentRect:(CGRect)contentRect {
    self = [super init];
    if (self) {
        _style = style;
        _pointPixelScale = pointPixelScale;
        _contentRect = contentRect;
    }
    return self;
}

- (SCShareableContentStyle)style {
    return _style;
}

- (float)pointPixelScale {
    return _pointPixelScale;
}

- (CGRect)contentRect {
    return _contentRect;
}

@end

/* ========================================================================
 * SCShareableContent
 * ======================================================================== */

@interface SCShareableContent ()
- (instancetype)_initWithWindows:(NSArray *)windows
                        displays:(NSArray *)displays
                    applications:(NSArray *)applications;
@end

@implementation SCShareableContent {
    NSArray *_windows;
    NSArray *_displays;
    NSArray *_applications;
}

- (instancetype)_initWithWindows:(NSArray *)windows
                        displays:(NSArray *)displays
                    applications:(NSArray *)applications {
    self = [super init];
    if (self) {
        _windows = windows ? [windows copy] : @[];
        _displays = displays ? [displays copy] : @[];
        _applications = applications ? [applications copy] : @[];
    }
    return self;
}

- (NSArray *)windows {
    return _windows;
}

- (NSArray *)displays {
    return _displays;
}

- (NSArray *)applications {
    return _applications;
}

+ (dispatch_queue_t)_contentQueue {
    static dispatch_queue_t s_queue = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_queue = dispatch_queue_create("org.edenos.screencapturekit.content",
                                        DISPATCH_QUEUE_SERIAL);
    });
    return s_queue;
}

+ (SCShareableContent *)_buildSnapshot {
    CGDirectDisplayID mainID = CGMainDisplayID();
    CGRect bounds = CGDisplayBounds(mainID);
    NSInteger w = (NSInteger)bounds.size.width;
    NSInteger h = (NSInteger)bounds.size.height;
    if (w <= 0 || h <= 0) {
        w = 1280;
        h = 800;
        bounds = CGRectMake(0.0, 0.0, (CGFloat)w, (CGFloat)h);
    }
    SCDisplay *mainDisplay = [[SCDisplay alloc] _initWithDisplayID:mainID
                                                             width:w
                                                            height:h
                                                             frame:bounds];
    NSBundle *mainBundle = [NSBundle mainBundle];
    NSString *bundleID = mainBundle.bundleIdentifier ?: @"org.edenos.process";
    NSString *appName =
        [NSProcessInfo processInfo].processName ?: @"process";
    SCRunningApplication *selfApp =
        [[SCRunningApplication alloc] _initWithBundleIdentifier:bundleID
                                                applicationName:appName
                                                      processID:getpid()];
    return [[SCShareableContent alloc] _initWithWindows:@[]
                                               displays:@[ mainDisplay ]
                                           applications:@[ selfApp ]];
}

+ (void)getShareableContentWithCompletionHandler:
    (void (^)(SCShareableContent *_Nullable shareableContent,
              NSError *_Nullable error))completionHandler {
    if (!completionHandler) {
        return;
    }
    dispatch_async([self _contentQueue], ^{
        SCShareableContent *content = [self _buildSnapshot];
        completionHandler(content, nil);
    });
}

+ (void)getCurrentProcessShareableContentWithCompletionHandler:
    (void (^)(SCShareableContent *_Nullable shareableContent,
              NSError *_Nullable error))completionHandler {
    [self getShareableContentWithCompletionHandler:completionHandler];
}

+ (void)getShareableContentExcludingDesktopWindows:(BOOL)excludeDesktopWindows
                               onScreenWindowsOnly:(BOOL)onScreenWindowsOnly
                                 completionHandler:
                                     (void (^)(SCShareableContent *_Nullable shareableContent,
                                               NSError *_Nullable error))completionHandler {
    (void)excludeDesktopWindows;
    (void)onScreenWindowsOnly;
    [self getShareableContentWithCompletionHandler:completionHandler];
}

+ (void)getShareableContentExcludingDesktopWindows:(BOOL)excludeDesktopWindows
                    onScreenWindowsOnlyBelowWindow:(SCWindow *)window
                                 completionHandler:
                                     (void (^)(SCShareableContent *_Nullable shareableContent,
                                               NSError *_Nullable error))completionHandler {
    (void)excludeDesktopWindows;
    (void)window;
    [self getShareableContentWithCompletionHandler:completionHandler];
}

+ (void)getShareableContentExcludingDesktopWindows:(BOOL)excludeDesktopWindows
                    onScreenWindowsOnlyAboveWindow:(SCWindow *)window
                                 completionHandler:
                                     (void (^)(SCShareableContent *_Nullable shareableContent,
                                               NSError *_Nullable error))completionHandler {
    (void)excludeDesktopWindows;
    (void)window;
    [self getShareableContentWithCompletionHandler:completionHandler];
}

+ (SCShareableContentInfo *)infoForFilter:(nonnull SCContentFilter *)filter {
    if (!filter) {
        return [[SCShareableContentInfo alloc] _initWithStyle:SCShareableContentStyleNone
                                              pointPixelScale:0.0f
                                                  contentRect:CGRectZero];
    }
    return [[SCShareableContentInfo alloc] _initWithStyle:filter.style
                                          pointPixelScale:filter.pointPixelScale
                                              contentRect:filter.contentRect];
}

@end

/* ========================================================================
 * SCContentFilter
 * ======================================================================== */

@implementation SCContentFilter {
    SCStreamType _streamType;
    SCShareableContentStyle _style;
    float _pointPixelScale;
    CGRect _contentRect;
    BOOL _includeMenuBar;
    NSArray *_includedDisplays;
    NSArray *_includedApplications;
    NSArray *_includedWindows;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _streamType = SCStreamTypeWindow;
        _style = SCShareableContentStyleNone;
        _pointPixelScale = 0.0f;
        _contentRect = CGRectZero;
        _includeMenuBar = NO;
        _includedDisplays = @[];
        _includedApplications = @[];
        _includedWindows = @[];
    }
    return self;
}

- (instancetype)initWithDesktopIndependentWindow:(SCWindow *)window {
    self = [self init];
    if (self) {
        _streamType = SCStreamTypeWindow;
        _style = SCShareableContentStyleWindow;
        _pointPixelScale = 1.0f;
        _contentRect = window ? window.frame : CGRectZero;
        _includeMenuBar = NO;
        _includedWindows = window ? @[ window ] : @[];
    }
    return self;
}

- (instancetype)initWithDisplay:(SCDisplay *)display
               excludingWindows:(NSArray *)excluded {
    (void)excluded;
    self = [self init];
    if (self) {
        _streamType = SCStreamTypeDisplay;
        _style = SCShareableContentStyleDisplay;
        _pointPixelScale = 1.0f;
        _contentRect = display ? display.frame : CGRectZero;
        _includeMenuBar = YES;
        _includedDisplays = display ? @[ display ] : @[];
    }
    return self;
}

- (instancetype)initWithDisplay:(SCDisplay *)display
               includingWindows:(NSArray *)includedWindows {
    self = [self init];
    if (self) {
        _streamType = SCStreamTypeWindow;
        _style = SCShareableContentStyleWindow;
        _pointPixelScale = 1.0f;
        _contentRect = display ? display.frame : CGRectZero;
        _includeMenuBar = NO;
        _includedDisplays = display ? @[ display ] : @[];
        _includedWindows = includedWindows ? [includedWindows copy] : @[];
    }
    return self;
}

- (instancetype)initWithDisplay:(SCDisplay *)display
          includingApplications:(NSArray *)applications
               exceptingWindows:(NSArray *)exceptingWindows {
    (void)exceptingWindows;
    self = [self init];
    if (self) {
        _streamType = SCStreamTypeDisplay;
        _style = SCShareableContentStyleApplication;
        _pointPixelScale = 1.0f;
        _contentRect = display ? display.frame : CGRectZero;
        _includeMenuBar = NO;
        _includedDisplays = display ? @[ display ] : @[];
        _includedApplications = applications ? [applications copy] : @[];
    }
    return self;
}

- (instancetype)initWithDisplay:(SCDisplay *)display
          excludingApplications:(NSArray *)applications
               exceptingWindows:(NSArray *)exceptingWindows {
    (void)applications;
    (void)exceptingWindows;
    self = [self init];
    if (self) {
        _streamType = SCStreamTypeDisplay;
        _style = SCShareableContentStyleDisplay;
        _pointPixelScale = 1.0f;
        _contentRect = display ? display.frame : CGRectZero;
        _includeMenuBar = YES;
        _includedDisplays = display ? @[ display ] : @[];
    }
    return self;
}

- (SCStreamType)streamType {
    return _streamType;
}

- (SCShareableContentStyle)style {
    return _style;
}

- (float)pointPixelScale {
    return _pointPixelScale;
}

- (CGRect)contentRect {
    return _contentRect;
}

- (BOOL)includeMenuBar {
    return _includeMenuBar;
}

- (void)setIncludeMenuBar:(BOOL)includeMenuBar {
    _includeMenuBar = includeMenuBar;
}

- (NSArray *)includedDisplays {
    return _includedDisplays;
}

- (NSArray *)includedApplications {
    return _includedApplications;
}

- (NSArray *)includedWindows {
    return _includedWindows;
}

@end

/* ========================================================================
 * SCStreamConfiguration
 * ======================================================================== */

@implementation SCStreamConfiguration {
    size_t _width;
    size_t _height;
    CMTime _minimumFrameInterval;
    OSType _pixelFormat;
    BOOL _scalesToFit;
    BOOL _preservesAspectRatio;
    NSString *_streamName;
    BOOL _showsCursor;
    BOOL _showMouseClicks;
    CGColorRef _backgroundColor;
    CGRect _sourceRect;
    CGRect _destinationRect;
    NSInteger _queueDepth;
    CFStringRef _colorMatrix;
    CFStringRef _colorSpaceName;
    BOOL _capturesAudio;
    NSInteger _sampleRate;
    NSInteger _channelCount;
    BOOL _excludesCurrentProcessAudio;
    BOOL _ignoreShadowsDisplay;
    BOOL _ignoreShadowsSingleWindow;
    SCCaptureResolutionType _captureResolution;
    BOOL _capturesShadowsOnly;
    BOOL _shouldBeOpaque;
    BOOL _ignoreGlobalClipDisplay;
    BOOL _ignoreGlobalClipSingleWindow;
    SCPresenterOverlayAlertSetting _presenterOverlayPrivacyAlertSetting;
    BOOL _includeChildWindows;
    BOOL _captureMicrophone;
    NSString *_microphoneCaptureDeviceID;
    SCCaptureDynamicRange _captureDynamicRange;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _width = 1920;
        _height = 1080;
        _minimumFrameInterval = CMTimeMake(1, 60);
        _pixelFormat = kSCPixelFormat420v;
        _scalesToFit = NO;
        _preservesAspectRatio = YES;
        _streamName = @"";
        _showsCursor = YES;
        _showMouseClicks = NO;
        _backgroundColor = NULL;
        _sourceRect = CGRectZero;
        _destinationRect = CGRectZero;
        _queueDepth = 8;
        _colorMatrix = NULL;
        _colorSpaceName = NULL;
        _capturesAudio = NO;
        _sampleRate = 48000;
        _channelCount = 2;
        _excludesCurrentProcessAudio = NO;
        _ignoreShadowsDisplay = NO;
        _ignoreShadowsSingleWindow = YES;
        _captureResolution = SCCaptureResolutionAutomatic;
        _capturesShadowsOnly = NO;
        _shouldBeOpaque = NO;
        _ignoreGlobalClipDisplay = NO;
        _ignoreGlobalClipSingleWindow = YES;
        _presenterOverlayPrivacyAlertSetting = SCPresenterOverlayAlertSettingSystem;
        _includeChildWindows = YES;
        _captureMicrophone = NO;
        _microphoneCaptureDeviceID = nil;
        _captureDynamicRange = SCCaptureDynamicRangeSDR;
    }
    return self;
}

- (void)dealloc {
    if (_backgroundColor) {
        CGColorRelease(_backgroundColor);
        _backgroundColor = NULL;
    }
    if (_colorMatrix) {
        CFRelease(_colorMatrix);
        _colorMatrix = NULL;
    }
    if (_colorSpaceName) {
        CFRelease(_colorSpaceName);
        _colorSpaceName = NULL;
    }
}

+ (instancetype)streamConfigurationWithPreset:(SCStreamConfigurationPreset)preset {
    SCStreamConfiguration *cfg = [[self alloc] init];
    switch (preset) {
    case SCStreamConfigurationPresetCaptureHDRStreamLocalDisplay:
    case SCStreamConfigurationPresetCaptureHDRScreenshotLocalDisplay:
        cfg.captureDynamicRange = SCCaptureDynamicRangeHDRLocalDisplay;
        cfg.pixelFormat = kSCPixelFormatL10r;
        break;
    case SCStreamConfigurationPresetCaptureHDRStreamCanonicalDisplay:
    case SCStreamConfigurationPresetCaptureHDRScreenshotCanonicalDisplay:
    case SCStreamConfigurationPresetCaptureHDRRecordingPreservedSDRHDR10:
        cfg.captureDynamicRange = SCCaptureDynamicRangeHDRCanonicalDisplay;
        cfg.pixelFormat = kSCPixelFormatL10r;
        break;
    default:
        break;
    }
    return cfg;
}

- (size_t)width {
    return _width;
}
- (void)setWidth:(size_t)width {
    _width = width;
}

- (size_t)height {
    return _height;
}
- (void)setHeight:(size_t)height {
    _height = height;
}

- (CMTime)minimumFrameInterval {
    return _minimumFrameInterval;
}
- (void)setMinimumFrameInterval:(CMTime)minimumFrameInterval {
    _minimumFrameInterval = minimumFrameInterval;
}

- (OSType)pixelFormat {
    return _pixelFormat;
}
- (void)setPixelFormat:(OSType)pixelFormat {
    _pixelFormat = pixelFormat;
}

- (BOOL)scalesToFit {
    return _scalesToFit;
}
- (void)setScalesToFit:(BOOL)scalesToFit {
    _scalesToFit = scalesToFit;
}

- (BOOL)preservesAspectRatio {
    return _preservesAspectRatio;
}
- (void)setPreservesAspectRatio:(BOOL)preservesAspectRatio {
    _preservesAspectRatio = preservesAspectRatio;
}

- (NSString *)streamName {
    return _streamName;
}
- (void)setStreamName:(NSString *)streamName {
    _streamName = [streamName copy];
}

- (BOOL)showsCursor {
    return _showsCursor;
}
- (void)setShowsCursor:(BOOL)showsCursor {
    _showsCursor = showsCursor;
}

- (BOOL)showMouseClicks {
    return _showMouseClicks;
}
- (void)setShowMouseClicks:(BOOL)showMouseClicks {
    _showMouseClicks = showMouseClicks;
}

- (CGColorRef)backgroundColor {
    return _backgroundColor;
}
- (void)setBackgroundColor:(CGColorRef)backgroundColor {
    if (_backgroundColor == backgroundColor) {
        return;
    }
    if (backgroundColor) {
        CGColorRetain(backgroundColor);
    }
    if (_backgroundColor) {
        CGColorRelease(_backgroundColor);
    }
    _backgroundColor = backgroundColor;
}

- (CGRect)sourceRect {
    return _sourceRect;
}
- (void)setSourceRect:(CGRect)sourceRect {
    _sourceRect = sourceRect;
}

- (CGRect)destinationRect {
    return _destinationRect;
}
- (void)setDestinationRect:(CGRect)destinationRect {
    _destinationRect = destinationRect;
}

- (NSInteger)queueDepth {
    return _queueDepth;
}
- (void)setQueueDepth:(NSInteger)queueDepth {
    _queueDepth = queueDepth;
}

- (CFStringRef)colorMatrix {
    return _colorMatrix;
}
- (void)setColorMatrix:(CFStringRef)colorMatrix {
    if (_colorMatrix == colorMatrix) {
        return;
    }
    if (colorMatrix) {
        CFRetain(colorMatrix);
    }
    if (_colorMatrix) {
        CFRelease(_colorMatrix);
    }
    _colorMatrix = colorMatrix;
}

- (CFStringRef)colorSpaceName {
    return _colorSpaceName;
}
- (void)setColorSpaceName:(CFStringRef)colorSpaceName {
    if (_colorSpaceName == colorSpaceName) {
        return;
    }
    if (colorSpaceName) {
        CFRetain(colorSpaceName);
    }
    if (_colorSpaceName) {
        CFRelease(_colorSpaceName);
    }
    _colorSpaceName = colorSpaceName;
}

- (BOOL)capturesAudio {
    return _capturesAudio;
}
- (void)setCapturesAudio:(BOOL)capturesAudio {
    _capturesAudio = capturesAudio;
}

- (NSInteger)sampleRate {
    return _sampleRate;
}
- (void)setSampleRate:(NSInteger)sampleRate {
    _sampleRate = sampleRate;
}

- (NSInteger)channelCount {
    return _channelCount;
}
- (void)setChannelCount:(NSInteger)channelCount {
    _channelCount = channelCount;
}

- (BOOL)excludesCurrentProcessAudio {
    return _excludesCurrentProcessAudio;
}
- (void)setExcludesCurrentProcessAudio:(BOOL)excludesCurrentProcessAudio {
    _excludesCurrentProcessAudio = excludesCurrentProcessAudio;
}

- (BOOL)ignoreShadowsDisplay {
    return _ignoreShadowsDisplay;
}
- (void)setIgnoreShadowsDisplay:(BOOL)ignoreShadowsDisplay {
    _ignoreShadowsDisplay = ignoreShadowsDisplay;
}

- (BOOL)ignoreShadowsSingleWindow {
    return _ignoreShadowsSingleWindow;
}
- (void)setIgnoreShadowsSingleWindow:(BOOL)ignoreShadowsSingleWindow {
    _ignoreShadowsSingleWindow = ignoreShadowsSingleWindow;
}

- (SCCaptureResolutionType)captureResolution {
    return _captureResolution;
}
- (void)setCaptureResolution:(SCCaptureResolutionType)captureResolution {
    _captureResolution = captureResolution;
}

- (BOOL)capturesShadowsOnly {
    return _capturesShadowsOnly;
}
- (void)setCapturesShadowsOnly:(BOOL)capturesShadowsOnly {
    _capturesShadowsOnly = capturesShadowsOnly;
}

- (BOOL)shouldBeOpaque {
    return _shouldBeOpaque;
}
- (void)setShouldBeOpaque:(BOOL)shouldBeOpaque {
    _shouldBeOpaque = shouldBeOpaque;
}

- (BOOL)ignoreGlobalClipDisplay {
    return _ignoreGlobalClipDisplay;
}
- (void)setIgnoreGlobalClipDisplay:(BOOL)ignoreGlobalClipDisplay {
    _ignoreGlobalClipDisplay = ignoreGlobalClipDisplay;
}

- (BOOL)ignoreGlobalClipSingleWindow {
    return _ignoreGlobalClipSingleWindow;
}
- (void)setIgnoreGlobalClipSingleWindow:(BOOL)ignoreGlobalClipSingleWindow {
    _ignoreGlobalClipSingleWindow = ignoreGlobalClipSingleWindow;
}

- (SCPresenterOverlayAlertSetting)presenterOverlayPrivacyAlertSetting {
    return _presenterOverlayPrivacyAlertSetting;
}
- (void)setPresenterOverlayPrivacyAlertSetting:(SCPresenterOverlayAlertSetting)setting {
    _presenterOverlayPrivacyAlertSetting = setting;
}

- (BOOL)includeChildWindows {
    return _includeChildWindows;
}
- (void)setIncludeChildWindows:(BOOL)includeChildWindows {
    _includeChildWindows = includeChildWindows;
}

- (BOOL)captureMicrophone {
    return _captureMicrophone;
}
- (void)setCaptureMicrophone:(BOOL)captureMicrophone {
    _captureMicrophone = captureMicrophone;
}

- (NSString *)microphoneCaptureDeviceID {
    return _microphoneCaptureDeviceID;
}
- (void)setMicrophoneCaptureDeviceID:(NSString *)deviceID {
    _microphoneCaptureDeviceID = [deviceID copy];
}

- (SCCaptureDynamicRange)captureDynamicRange {
    return _captureDynamicRange;
}
- (void)setCaptureDynamicRange:(SCCaptureDynamicRange)captureDynamicRange {
    _captureDynamicRange = captureDynamicRange;
}

@end

/* ========================================================================
 * SCStream
 * ======================================================================== */

@interface _SCStreamOutputEntry : NSObject
@property (nonatomic, strong) id<SCStreamOutput> output;
@property (nonatomic, assign) SCStreamOutputType type;
@property (nonatomic, strong, nullable) dispatch_queue_t queue;
@end

@implementation _SCStreamOutputEntry
@end

@implementation SCStream {
    pthread_mutex_t _lock;
    SCContentFilter *_filter;
    SCStreamConfiguration *_configuration;
    __weak id<SCStreamDelegate> _delegate;
    NSMutableArray *_outputs;
    dispatch_queue_t _workQueue;
    BOOL _capturing;
}

- (instancetype)initWithFilter:(SCContentFilter *)contentFilter
                 configuration:(SCStreamConfiguration *)streamConfig
                      delegate:(id<SCStreamDelegate> _Nullable)delegate {
    self = [super init];
    if (self) {
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init(&_lock, &attr);
        pthread_mutexattr_destroy(&attr);
        _filter = contentFilter;
        _configuration = streamConfig ?: [[SCStreamConfiguration alloc] init];
        _delegate = delegate;
        _outputs = [[NSMutableArray alloc] init];
        _workQueue = dispatch_queue_create("org.edenos.screencapturekit.stream",
                                           DISPATCH_QUEUE_SERIAL);
        _capturing = NO;
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    [_outputs removeAllObjects];
    _capturing = NO;
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (CMClockRef)synchronizationClock {
    return CMClockGetHostTimeClock();
}

- (BOOL)addStreamOutput:(id<SCStreamOutput>)output
                   type:(SCStreamOutputType)type
     sampleHandlerQueue:(dispatch_queue_t _Nullable)sampleHandlerQueue
                  error:(NSError **)error {
    if (!output) {
        if (error) {
            *error = sc_make_error(SCStreamErrorInvalidParameter,
                                   @"Stream output must not be nil.");
        }
        return NO;
    }
    if (type != SCStreamOutputTypeScreen && type != SCStreamOutputTypeAudio &&
        type != SCStreamOutputTypeMicrophone) {
        if (error) {
            *error = sc_make_error(SCStreamErrorInvalidParameter,
                                   @"Invalid SCStreamOutputType.");
        }
        return NO;
    }

    pthread_mutex_lock(&_lock);
    for (_SCStreamOutputEntry *entry in _outputs) {
        if (entry.output == output && entry.type == type) {
            entry.queue = sampleHandlerQueue;
            pthread_mutex_unlock(&_lock);
            return YES;
        }
    }
    _SCStreamOutputEntry *entry = [[_SCStreamOutputEntry alloc] init];
    entry.output = output;
    entry.type = type;
    entry.queue = sampleHandlerQueue;
    [_outputs addObject:entry];
    pthread_mutex_unlock(&_lock);
    return YES;
}

- (BOOL)removeStreamOutput:(id<SCStreamOutput>)output
                      type:(SCStreamOutputType)type
                     error:(NSError **)error {
    (void)error;
    if (!output) {
        return NO;
    }
    pthread_mutex_lock(&_lock);
    NSUInteger idx = NSNotFound;
    for (NSUInteger i = 0; i < _outputs.count; i++) {
        _SCStreamOutputEntry *entry = _outputs[i];
        if (entry.output == output && entry.type == type) {
            idx = i;
            break;
        }
    }
    if (idx == NSNotFound) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }
    [_outputs removeObjectAtIndex:idx];
    pthread_mutex_unlock(&_lock);
    return YES;
}

- (void)updateContentFilter:(SCContentFilter *)contentFilter
          completionHandler:(nullable void (^)(NSError *_Nullable error))completionHandler {
    dispatch_async(_workQueue, ^{
        NSError *err = nil;
        if (!contentFilter) {
            err = sc_make_error(SCStreamErrorInvalidParameter,
                                @"Content filter must not be nil.");
        } else {
            pthread_mutex_lock(&self->_lock);
            self->_filter = contentFilter;
            pthread_mutex_unlock(&self->_lock);
        }
        if (completionHandler) {
            completionHandler(err);
        }
    });
}

- (void)updateConfiguration:(SCStreamConfiguration *)streamConfig
          completionHandler:(nullable void (^)(NSError *_Nullable error))completionHandler {
    dispatch_async(_workQueue, ^{
        NSError *err = nil;
        if (!streamConfig) {
            err = sc_make_error(SCStreamErrorInvalidParameter,
                                @"Stream configuration must not be nil.");
        } else {
            pthread_mutex_lock(&self->_lock);
            self->_configuration = streamConfig;
            pthread_mutex_unlock(&self->_lock);
        }
        if (completionHandler) {
            completionHandler(err);
        }
    });
}

- (void)startCaptureWithCompletionHandler:
    (nullable void (^)(NSError *_Nullable error))completionHandler {
    dispatch_async(_workQueue, ^{
        NSError *err = nil;
        pthread_mutex_lock(&self->_lock);
        if (self->_capturing) {
            err = sc_make_error(SCStreamErrorAttemptToStartStreamState,
                                @"Stream is already capturing.");
        } else {
            self->_capturing = YES;
        }
        pthread_mutex_unlock(&self->_lock);
        if (completionHandler) {
            completionHandler(err);
        }
    });
}

- (void)stopCaptureWithCompletionHandler:
    (nullable void (^)(NSError *_Nullable error))completionHandler {
    dispatch_async(_workQueue, ^{
        NSError *err = nil;
        pthread_mutex_lock(&self->_lock);
        if (!self->_capturing) {
            err = sc_make_error(SCStreamErrorAttemptToStopStreamState,
                                @"Stream is not currently capturing.");
        } else {
            self->_capturing = NO;
        }
        pthread_mutex_unlock(&self->_lock);
        if (completionHandler) {
            completionHandler(err);
        }
    });
}

@end
