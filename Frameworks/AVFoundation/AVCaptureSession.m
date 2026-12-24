/* SPDX-License-Identifier: MPL-2.0 */
/* Thread-safe AVCaptureSession, AVCaptureDeviceInput, AVCaptureAudioDataOutput,
 * and AVCaptureVideoDataOutput matching macOS AVFoundation semantics. */

#import <AVFoundation/AVCaptureSession.h>
#import <AVFoundation/AVAudioSettings.h>
#import <CoreAudio/CoreAudio.h>
#include <pthread.h>

AVCaptureSessionPreset const AVCaptureSessionPresetPhoto          = @"AVCaptureSessionPresetPhoto";
AVCaptureSessionPreset const AVCaptureSessionPresetHigh           = @"AVCaptureSessionPresetHigh";
AVCaptureSessionPreset const AVCaptureSessionPresetMedium         = @"AVCaptureSessionPresetMedium";
AVCaptureSessionPreset const AVCaptureSessionPresetLow            = @"AVCaptureSessionPresetLow";
AVCaptureSessionPreset const AVCaptureSessionPreset352x288        = @"AVCaptureSessionPreset352x288";
AVCaptureSessionPreset const AVCaptureSessionPreset640x480        = @"AVCaptureSessionPreset640x480";
AVCaptureSessionPreset const AVCaptureSessionPreset1280x720       = @"AVCaptureSessionPreset1280x720";
AVCaptureSessionPreset const AVCaptureSessionPreset1920x1080      = @"AVCaptureSessionPreset1920x1080";
AVCaptureSessionPreset const AVCaptureSessionPreset3840x2160      = @"AVCaptureSessionPreset3840x2160";
AVCaptureSessionPreset const AVCaptureSessionPresetiFrame960x540  = @"AVCaptureSessionPresetiFrame960x540";
AVCaptureSessionPreset const AVCaptureSessionPresetiFrame1280x720 = @"AVCaptureSessionPresetiFrame1280x720";

NSNotificationName const AVCaptureSessionRuntimeErrorNotification     = @"AVCaptureSessionRuntimeErrorNotification";
NSString *const AVCaptureSessionErrorKey                              = @"AVCaptureSessionErrorKey";
NSNotificationName const AVCaptureSessionDidStartRunningNotification  = @"AVCaptureSessionDidStartRunningNotification";
NSNotificationName const AVCaptureSessionDidStopRunningNotification   = @"AVCaptureSessionDidStopRunningNotification";

static const NSInteger kAVErrorDeviceNotConnected = -11814;

static NSSet *av_known_session_presets(void) {
    static NSSet *s_presets = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_presets = [NSSet setWithObjects:
            AVCaptureSessionPresetPhoto,
            AVCaptureSessionPresetHigh,
            AVCaptureSessionPresetMedium,
            AVCaptureSessionPresetLow,
            AVCaptureSessionPreset352x288,
            AVCaptureSessionPreset640x480,
            AVCaptureSessionPreset1280x720,
            AVCaptureSessionPreset1920x1080,
            AVCaptureSessionPreset3840x2160,
            AVCaptureSessionPresetiFrame960x540,
            AVCaptureSessionPresetiFrame1280x720,
            nil];
    });
    return s_presets;
}

static void av_init_recursive_mutex(pthread_mutex_t *mtx) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(mtx, &attr);
    pthread_mutexattr_destroy(&attr);
}

/* ========================================================================
 * AVCaptureInputPort
 * ======================================================================== */

@interface AVCaptureInputPort ()
- (instancetype)initWithInput:(AVCaptureInput *)input mediaType:(AVMediaType)mediaType;
@end

@implementation AVCaptureInputPort {
    __weak AVCaptureInput *_input;
    AVMediaType _mediaType;
    CMFormatDescriptionRef _formatDescription;
    BOOL _enabled;
}

- (instancetype)initWithInput:(AVCaptureInput *)input mediaType:(AVMediaType)mediaType {
    self = [super init];
    if (self) {
        _input = input;
        _mediaType = [mediaType copy];
        _formatDescription = NULL;
        _enabled = YES;
    }
    return self;
}

- (void)dealloc {
    if (_formatDescription) {
        CFRelease(_formatDescription);
        _formatDescription = NULL;
    }
}

- (AVCaptureInput *)input { return _input; }
- (AVMediaType)mediaType { return _mediaType; }
- (CMFormatDescriptionRef)formatDescription { return _formatDescription; }
- (BOOL)isEnabled { return _enabled; }
- (void)setEnabled:(BOOL)enabled { _enabled = enabled; }

@end

/* ========================================================================
 * AVCaptureInput & AVCaptureDeviceInput
 * ======================================================================== */

@interface AVCaptureInput ()
@property (nonatomic, weak) AVCaptureSession *_edenSession;
@end

@implementation AVCaptureInput

- (NSArray *)ports {
    return @[];
}

@end

@implementation AVCaptureDeviceInput {
    AVCaptureDevice *_device;
    NSArray *_ports;
}

+ (instancetype)deviceInputWithDevice:(AVCaptureDevice *)device error:(NSError **)outError {
    return [[self alloc] initWithDevice:device error:outError];
}

- (instancetype)initWithDevice:(AVCaptureDevice *)device error:(NSError **)outError {
    if (!device) {
        if (outError) {
            *outError = [NSError errorWithDomain:@"AVFoundationErrorDomain"
                                            code:kAVErrorDeviceNotConnected
                                        userInfo:@{ NSLocalizedDescriptionKey: @"No capture device specified" }];
        }
        return nil;
    }
    self = [super init];
    if (self) {
        _device = device;
        NSMutableArray *ports = [[NSMutableArray alloc] init];
        if ([device hasMediaType:AVMediaTypeVideo]) {
            [ports addObject:[[AVCaptureInputPort alloc] initWithInput:self mediaType:AVMediaTypeVideo]];
        }
        if ([device hasMediaType:AVMediaTypeAudio]) {
            [ports addObject:[[AVCaptureInputPort alloc] initWithInput:self mediaType:AVMediaTypeAudio]];
        }
        if ([device hasMediaType:AVMediaTypeMuxed]) {
            [ports addObject:[[AVCaptureInputPort alloc] initWithInput:self mediaType:AVMediaTypeMuxed]];
        }
        _ports = [ports copy];
    }
    return self;
}

- (AVCaptureDevice *)device { return _device; }
- (NSArray *)ports { return _ports ?: @[]; }

@end

/* ========================================================================
 * AVCaptureConnection
 * ======================================================================== */

@interface AVCaptureConnection ()
- (instancetype)initWithInputPorts:(NSArray *)ports output:(AVCaptureOutput *)output;
- (void)_setActive:(BOOL)active;
@end

@implementation AVCaptureConnection {
    NSArray *_inputPorts;
    __weak AVCaptureOutput *_output;
    BOOL _enabled;
    BOOL _active;
    CMTime _videoMinFrameDuration;
    CMTime _videoMaxFrameDuration;
}

- (instancetype)initWithInputPorts:(NSArray *)ports output:(AVCaptureOutput *)output {
    self = [super init];
    if (self) {
        _inputPorts = ports ? [ports copy] : @[];
        _output = output;
        _enabled = YES;
        _active = YES;
        _videoMinFrameDuration = kCMTimeInvalid;
        _videoMaxFrameDuration = kCMTimeInvalid;
    }
    return self;
}

- (NSArray *)inputPorts { return _inputPorts; }
- (AVCaptureOutput *)output { return _output; }
- (BOOL)isEnabled { return _enabled; }
- (void)setEnabled:(BOOL)enabled { _enabled = enabled; }
- (BOOL)isActive { return _active; }
- (void)_setActive:(BOOL)active { _active = active; }
- (CMTime)videoMinFrameDuration { return _videoMinFrameDuration; }
- (void)setVideoMinFrameDuration:(CMTime)d { _videoMinFrameDuration = d; }
- (CMTime)videoMaxFrameDuration { return _videoMaxFrameDuration; }
- (void)setVideoMaxFrameDuration:(CMTime)d { _videoMaxFrameDuration = d; }

@end

/* ========================================================================
 * AVCaptureOutput
 * ======================================================================== */

@interface AVCaptureOutput () {
@protected
    pthread_mutex_t _lock;
    NSMutableArray *_connections;
}
@property (nonatomic, weak) AVCaptureSession *_edenSession;
- (AVMediaType)_acceptedMediaType;
- (void)_setConnections:(NSArray *)conns;
@end

@implementation AVCaptureOutput

- (instancetype)init {
    self = [super init];
    if (self) {
        av_init_recursive_mutex(&_lock);
        _connections = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_destroy(&_lock);
}

- (AVMediaType)_acceptedMediaType {
    return nil;
}

- (void)_setConnections:(NSArray *)conns {
    pthread_mutex_lock(&_lock);
    [_connections removeAllObjects];
    if (conns) {
        [_connections addObjectsFromArray:conns];
    }
    pthread_mutex_unlock(&_lock);
}

- (NSArray *)connections {
    pthread_mutex_lock(&_lock);
    NSArray *copy = [_connections copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (AVCaptureConnection *)connectionWithMediaType:(AVMediaType)mediaType {
    if (!mediaType) return nil;
    pthread_mutex_lock(&_lock);
    AVCaptureConnection *found = nil;
    for (AVCaptureConnection *c in _connections) {
        for (AVCaptureInputPort *p in c.inputPorts) {
            if ([p.mediaType isEqualToString:mediaType]) {
                found = c;
                break;
            }
        }
        if (found) break;
    }
    pthread_mutex_unlock(&_lock);
    return found;
}

@end

/* ========================================================================
 * AVCaptureAudioDataOutput
 * ======================================================================== */

@implementation AVCaptureAudioDataOutput {
    __weak id<AVCaptureAudioDataOutputSampleBufferDelegate> _sampleBufferDelegate;
    dispatch_queue_t _sampleBufferCallbackQueue;
    NSDictionary *_audioSettings;
}

static NSDictionary *av_default_audio_output_settings(void) {
    return @{ AVFormatIDKey: @(kAudioFormatLinearPCM) };
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _audioSettings = av_default_audio_output_settings();
    }
    return self;
}

- (AVMediaType)_acceptedMediaType {
    return AVMediaTypeAudio;
}

- (void)setSampleBufferDelegate:(id<AVCaptureAudioDataOutputSampleBufferDelegate>)sampleBufferDelegate
                          queue:(dispatch_queue_t)sampleBufferCallbackQueue {
    pthread_mutex_lock(&_lock);
    _sampleBufferDelegate = sampleBufferDelegate;
    _sampleBufferCallbackQueue = sampleBufferDelegate ? sampleBufferCallbackQueue : nil;
    pthread_mutex_unlock(&_lock);
}

- (id<AVCaptureAudioDataOutputSampleBufferDelegate>)sampleBufferDelegate {
    pthread_mutex_lock(&_lock);
    id<AVCaptureAudioDataOutputSampleBufferDelegate> d = _sampleBufferDelegate;
    pthread_mutex_unlock(&_lock);
    return d;
}

- (dispatch_queue_t)sampleBufferCallbackQueue {
    pthread_mutex_lock(&_lock);
    dispatch_queue_t q = _sampleBufferCallbackQueue;
    pthread_mutex_unlock(&_lock);
    return q;
}

- (NSDictionary *)audioSettings {
    pthread_mutex_lock(&_lock);
    NSDictionary *copy = [_audioSettings copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (void)setAudioSettings:(NSDictionary *)audioSettings {
    pthread_mutex_lock(&_lock);
    if (!audioSettings) {
        _audioSettings = av_default_audio_output_settings();
    } else if (!audioSettings[AVFormatIDKey]) {
        pthread_mutex_unlock(&_lock);
        [NSException raise:NSInvalidArgumentException
                    format:@"AVAudioSettings dictionary must contain AVFormatIDKey"];
        return;
    } else {
        _audioSettings = [audioSettings copy];
    }
    pthread_mutex_unlock(&_lock);
}

- (NSDictionary *)recommendedAudioSettingsForAssetWriterWithOutputFileType:(NSString *)outputFileType {
    (void)outputFileType;
    return av_default_audio_output_settings();
}

@end

/* ========================================================================
 * AVCaptureVideoDataOutput
 * ======================================================================== */

@implementation AVCaptureVideoDataOutput {
    __weak id<AVCaptureVideoDataOutputSampleBufferDelegate> _sampleBufferDelegate;
    dispatch_queue_t _sampleBufferCallbackQueue;
    NSDictionary *_videoSettings;
    BOOL _alwaysDiscardsLateVideoFrames;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _alwaysDiscardsLateVideoFrames = YES;
        _videoSettings = nil;
    }
    return self;
}

- (AVMediaType)_acceptedMediaType {
    return AVMediaTypeVideo;
}

- (void)setSampleBufferDelegate:(id<AVCaptureVideoDataOutputSampleBufferDelegate>)sampleBufferDelegate
                          queue:(dispatch_queue_t)sampleBufferCallbackQueue {
    pthread_mutex_lock(&_lock);
    _sampleBufferDelegate = sampleBufferDelegate;
    _sampleBufferCallbackQueue = sampleBufferDelegate ? sampleBufferCallbackQueue : nil;
    pthread_mutex_unlock(&_lock);
}

- (id<AVCaptureVideoDataOutputSampleBufferDelegate>)sampleBufferDelegate {
    pthread_mutex_lock(&_lock);
    id<AVCaptureVideoDataOutputSampleBufferDelegate> d = _sampleBufferDelegate;
    pthread_mutex_unlock(&_lock);
    return d;
}

- (dispatch_queue_t)sampleBufferCallbackQueue {
    pthread_mutex_lock(&_lock);
    dispatch_queue_t q = _sampleBufferCallbackQueue;
    pthread_mutex_unlock(&_lock);
    return q;
}

- (NSDictionary *)videoSettings {
    pthread_mutex_lock(&_lock);
    NSDictionary *copy = [_videoSettings copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (void)setVideoSettings:(NSDictionary *)videoSettings {
    pthread_mutex_lock(&_lock);
    _videoSettings = videoSettings ? [videoSettings copy] : nil;
    pthread_mutex_unlock(&_lock);
}

- (BOOL)alwaysDiscardsLateVideoFrames {
    pthread_mutex_lock(&_lock);
    BOOL v = _alwaysDiscardsLateVideoFrames;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)setAlwaysDiscardsLateVideoFrames:(BOOL)alwaysDiscardsLateVideoFrames {
    pthread_mutex_lock(&_lock);
    _alwaysDiscardsLateVideoFrames = alwaysDiscardsLateVideoFrames;
    pthread_mutex_unlock(&_lock);
}

- (NSArray *)availableVideoCVPixelFormatTypes {
    static NSArray *s_formats = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_formats = @[
            @(kCVPixelFormatType_422YpCbCr8),
            @(kCVPixelFormatType_422YpCbCr8_yuvs),
            @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
            @(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange),
            @(kCVPixelFormatType_32ARGB),
            @(kCVPixelFormatType_32BGRA),
        ];
    });
    return s_formats;
}

@end

/* ========================================================================
 * AVCapturePhotoSettings
 * ======================================================================== */

static int64_t s_photoSettingsNextID = 0;

@implementation AVCapturePhotoSettings {
    int64_t _uniqueID;
    NSDictionary *_format;
    AVCaptureFlashMode _flashMode;
    BOOL _highResolutionPhotoEnabled;
}

+ (instancetype)photoSettings {
    return [[self alloc] initWithFormat:nil];
}

+ (instancetype)photoSettingsWithFormat:(NSDictionary *)format {
    return [[self alloc] initWithFormat:format];
}

+ (instancetype)photoSettingsFromPhotoSettings:(AVCapturePhotoSettings *)photoSettings {
    if (!photoSettings) {
        return [self photoSettings];
    }
    AVCapturePhotoSettings *s = [[self alloc] initWithFormat:photoSettings.format];
    s.flashMode = photoSettings.flashMode;
    s.highResolutionPhotoEnabled = photoSettings.highResolutionPhotoEnabled;
    return s;
}

- (instancetype)init {
    return [self initWithFormat:nil];
}

- (instancetype)initWithFormat:(NSDictionary *)format {
    self = [super init];
    if (self) {
        _uniqueID = __sync_add_and_fetch(&s_photoSettingsNextID, 1);
        if (format && format.count > 0) {
            _format = [format copy];
        } else {
            _format = @{ AVVideoCodecKey: AVVideoCodecTypeJPEG };
        }
        _flashMode = AVCaptureFlashModeOff;
        _highResolutionPhotoEnabled = NO;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    AVCapturePhotoSettings *copy = [[[self class] allocWithZone:zone] init];
    if (copy) {
        copy->_uniqueID = _uniqueID;
        copy->_format = [_format copy];
        copy->_flashMode = _flashMode;
        copy->_highResolutionPhotoEnabled = _highResolutionPhotoEnabled;
    }
    return copy;
}

- (int64_t)uniqueID { return _uniqueID; }
- (NSDictionary *)format { return _format; }
- (AVCaptureFlashMode)flashMode { return _flashMode; }
- (void)setFlashMode:(AVCaptureFlashMode)flashMode { _flashMode = flashMode; }
- (BOOL)isHighResolutionPhotoEnabled { return _highResolutionPhotoEnabled; }
- (void)setHighResolutionPhotoEnabled:(BOOL)v { _highResolutionPhotoEnabled = v; }

- (NSArray *)availablePreviewPhotoPixelFormatTypes {
    return @[
        @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        @(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange),
        @(kCVPixelFormatType_32BGRA),
    ];
}

@end

/* ========================================================================
 * AVCapturePhotoOutput
 * ======================================================================== */

@implementation AVCapturePhotoOutput {
    BOOL _highResolutionCaptureEnabled;
    int64_t _lastCapturedUniqueID;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _highResolutionCaptureEnabled = NO;
        _lastCapturedUniqueID = 0;
    }
    return self;
}

- (AVMediaType)_acceptedMediaType {
    return AVMediaTypeVideo;
}

- (NSArray *)availablePhotoCodecTypes {
    AVCaptureConnection *conn = [self connectionWithMediaType:AVMediaTypeVideo];
    if (!conn) return @[];
    return @[ AVVideoCodecTypeJPEG ];
}

- (NSArray *)availablePhotoPixelFormatTypes {
    static NSArray *s_formats = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_formats = @[
            @(kCVPixelFormatType_422YpCbCr8),
            @(kCVPixelFormatType_422YpCbCr8_yuvs),
            @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
            @(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange),
            @(kCVPixelFormatType_32ARGB),
            @(kCVPixelFormatType_32BGRA),
        ];
    });
    return s_formats;
}

- (NSArray *)supportedFlashModes {
    return @[ @(AVCaptureFlashModeOff) ];
}

- (BOOL)isHighResolutionCaptureEnabled {
    pthread_mutex_lock(&_lock);
    BOOL v = _highResolutionCaptureEnabled;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)setHighResolutionCaptureEnabled:(BOOL)v {
    pthread_mutex_lock(&_lock);
    _highResolutionCaptureEnabled = v;
    pthread_mutex_unlock(&_lock);
}

- (BOOL)isStillImageStabilizationSupported {
    return NO;
}

- (void)capturePhotoWithSettings:(AVCapturePhotoSettings *)settings
                        delegate:(id<AVCapturePhotoCaptureDelegate>)delegate {
    if (!settings) {
        [NSException raise:NSInvalidArgumentException
                    format:@"AVCapturePhotoOutput capturePhotoWithSettings: requires non-nil settings"];
        return;
    }
    if (!delegate) {
        [NSException raise:NSInvalidArgumentException
                    format:@"AVCapturePhotoOutput capturePhotoWithSettings: requires non-nil delegate"];
        return;
    }
    pthread_mutex_lock(&_lock);
    if (settings.uniqueID == _lastCapturedUniqueID) {
        pthread_mutex_unlock(&_lock);
        [NSException raise:NSInvalidArgumentException
                    format:@"AVCapturePhotoSettings instance cannot be reused for multiple captures"];
        return;
    }
    _lastCapturedUniqueID = settings.uniqueID;
    pthread_mutex_unlock(&_lock);

    NSError *err = [NSError errorWithDomain:AVFoundationErrorDomain
                                       code:kAVErrorDeviceNotConnected
                                   userInfo:@{ NSLocalizedDescriptionKey: @"No active video capture connection" }];
    dispatch_async(dispatch_get_main_queue(), ^{
        if ([delegate respondsToSelector:@selector(captureOutput:didFinishCaptureForResolvedSettings:error:)]) {
            [delegate captureOutput:self didFinishCaptureForResolvedSettings:settings error:err];
        }
    });
}

@end

/* ========================================================================
 * AVCaptureSession
 * ======================================================================== */

@implementation AVCaptureSession {
    pthread_mutex_t _lock;
    AVCaptureSessionPreset _sessionPreset;
    NSMutableArray *_inputs;
    NSMutableArray *_outputs;
    NSUInteger _configDepth;
    BOOL _running;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        av_init_recursive_mutex(&_lock);
        _sessionPreset = AVCaptureSessionPresetHigh;
        _inputs = [[NSMutableArray alloc] init];
        _outputs = [[NSMutableArray alloc] init];
        _configDepth = 0;
        _running = NO;
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    for (AVCaptureInput *inp in _inputs) {
        inp._edenSession = nil;
    }
    for (AVCaptureOutput *out in _outputs) {
        out._edenSession = nil;
        [out _setConnections:@[]];
    }
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (void)_rebuildConnectionsLocked {
    for (AVCaptureOutput *out in _outputs) {
        AVMediaType want = [out _acceptedMediaType];
        NSMutableArray *matched = [[NSMutableArray alloc] init];
        if (want) {
            for (AVCaptureInput *inp in _inputs) {
                for (AVCaptureInputPort *port in inp.ports) {
                    if ([port.mediaType isEqualToString:want] ||
                        [port.mediaType isEqualToString:AVMediaTypeMuxed]) {
                        [matched addObject:port];
                    }
                }
            }
        }
        if (matched.count > 0) {
            AVCaptureConnection *conn = [[AVCaptureConnection alloc] initWithInputPorts:matched
                                                                                 output:out];
            [conn _setActive:_running];
            [out _setConnections:@[conn]];
        } else {
            [out _setConnections:@[]];
        }
    }
}

- (AVCaptureSessionPreset)sessionPreset {
    pthread_mutex_lock(&_lock);
    AVCaptureSessionPreset p = _sessionPreset;
    pthread_mutex_unlock(&_lock);
    return p;
}

- (BOOL)canSetSessionPreset:(AVCaptureSessionPreset)preset {
    if (!preset) return NO;
    return [av_known_session_presets() containsObject:preset];
}

- (void)setSessionPreset:(AVCaptureSessionPreset)sessionPreset {
    if (![self canSetSessionPreset:sessionPreset]) {
        [NSException raise:NSInvalidArgumentException
                    format:@"Unsupported AVCaptureSessionPreset: %@", sessionPreset];
        return;
    }
    pthread_mutex_lock(&_lock);
    _sessionPreset = [sessionPreset copy];
    pthread_mutex_unlock(&_lock);
}

- (NSArray *)inputs {
    pthread_mutex_lock(&_lock);
    NSArray *copy = [_inputs copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (NSArray *)outputs {
    pthread_mutex_lock(&_lock);
    NSArray *copy = [_outputs copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (BOOL)canAddInput:(AVCaptureInput *)input {
    if (!input) return NO;
    pthread_mutex_lock(&_lock);
    BOOL ok = ![_inputs containsObject:input] &&
              (input._edenSession == nil || input._edenSession == self);
    pthread_mutex_unlock(&_lock);
    return ok;
}

- (void)addInput:(AVCaptureInput *)input {
    if (!input) return;
    pthread_mutex_lock(&_lock);
    if (![_inputs containsObject:input] &&
        (input._edenSession == nil || input._edenSession == self)) {
        input._edenSession = self;
        [_inputs addObject:input];
        if (_configDepth == 0) {
            [self _rebuildConnectionsLocked];
        }
    }
    pthread_mutex_unlock(&_lock);
}

- (void)removeInput:(AVCaptureInput *)input {
    if (!input) return;
    pthread_mutex_lock(&_lock);
    if ([_inputs containsObject:input]) {
        [_inputs removeObject:input];
        if (input._edenSession == self) {
            input._edenSession = nil;
        }
        if (_configDepth == 0) {
            [self _rebuildConnectionsLocked];
        }
    }
    pthread_mutex_unlock(&_lock);
}

- (BOOL)canAddOutput:(AVCaptureOutput *)output {
    if (!output) return NO;
    pthread_mutex_lock(&_lock);
    BOOL ok = ![_outputs containsObject:output] &&
              (output._edenSession == nil || output._edenSession == self);
    pthread_mutex_unlock(&_lock);
    return ok;
}

- (void)addOutput:(AVCaptureOutput *)output {
    if (!output) return;
    pthread_mutex_lock(&_lock);
    if (![_outputs containsObject:output] &&
        (output._edenSession == nil || output._edenSession == self)) {
        output._edenSession = self;
        [_outputs addObject:output];
        if (_configDepth == 0) {
            [self _rebuildConnectionsLocked];
        }
    }
    pthread_mutex_unlock(&_lock);
}

- (void)removeOutput:(AVCaptureOutput *)output {
    if (!output) return;
    pthread_mutex_lock(&_lock);
    if ([_outputs containsObject:output]) {
        [_outputs removeObject:output];
        if (output._edenSession == self) {
            output._edenSession = nil;
        }
        [output _setConnections:@[]];
        if (_configDepth == 0) {
            [self _rebuildConnectionsLocked];
        }
    }
    pthread_mutex_unlock(&_lock);
}

- (void)beginConfiguration {
    pthread_mutex_lock(&_lock);
    _configDepth++;
    pthread_mutex_unlock(&_lock);
}

- (void)commitConfiguration {
    pthread_mutex_lock(&_lock);
    if (_configDepth > 0) {
        _configDepth--;
        if (_configDepth == 0) {
            [self _rebuildConnectionsLocked];
        }
    }
    pthread_mutex_unlock(&_lock);
}

- (void)startRunning {
    BOOL didStart = NO;
    pthread_mutex_lock(&_lock);
    if (!_running) {
        _running = YES;
        didStart = YES;
        for (AVCaptureOutput *out in _outputs) {
            for (AVCaptureConnection *conn in out.connections) {
                [conn _setActive:YES];
            }
        }
    }
    pthread_mutex_unlock(&_lock);
    if (didStart) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [[NSNotificationCenter defaultCenter]
                postNotificationName:AVCaptureSessionDidStartRunningNotification
                              object:self];
        });
    }
}

- (void)stopRunning {
    BOOL didStop = NO;
    pthread_mutex_lock(&_lock);
    if (_running) {
        _running = NO;
        didStop = YES;
        for (AVCaptureOutput *out in _outputs) {
            for (AVCaptureConnection *conn in out.connections) {
                [conn _setActive:NO];
            }
        }
    }
    pthread_mutex_unlock(&_lock);
    if (didStop) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [[NSNotificationCenter defaultCenter]
                postNotificationName:AVCaptureSessionDidStopRunningNotification
                              object:self];
        });
    }
}

- (BOOL)isRunning {
    pthread_mutex_lock(&_lock);
    BOOL r = _running;
    pthread_mutex_unlock(&_lock);
    return r;
}

@end
