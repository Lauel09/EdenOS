/* SPDX-License-Identifier: MPL-2.0 */
#import <AVFoundation/AVMediaFormat.h>
#import <AVFoundation/AVAsset.h>
#import <AVFoundation/AVPlayer.h>
#import <AVFoundation/AVCaptureDevice.h>
#import <AVFoundation/AVAudioFile.h>
#import <CoreMedia/CoreMedia.h>
#import <AudioToolbox/AudioToolbox.h>
#include <mach/mach_time.h>

AVMediaType const AVMediaTypeVideo         = @"vide";
AVMediaType const AVMediaTypeAudio         = @"soun";
AVMediaType const AVMediaTypeText          = @"text";
AVMediaType const AVMediaTypeClosedCaption = @"clcp";
AVMediaType const AVMediaTypeSubtitle      = @"sbtl";
AVMediaType const AVMediaTypeTimecode      = @"tmcd";
AVMediaType const AVMediaTypeMetadata      = @"meta";
AVMediaType const AVMediaTypeMuxed         = @"muxx";

static double avp_monotonic_seconds(void) {
    static mach_timebase_info_data_t tb = { 0, 0 };
    if (tb.denom == 0) {
        if (mach_timebase_info(&tb) != KERN_SUCCESS || tb.denom == 0) {
            tb.numer = 1;
            tb.denom = 1;
        }
    }
    uint64_t t = mach_absolute_time();
    return ((double)t * (double)tb.numer) / ((double)tb.denom * 1e9);
}

/* ========================================================================
 * AVAssetTrack
 * ======================================================================== */

@interface AVAssetTrack ()
- (instancetype)initWithAsset:(AVAsset *)asset
                      trackID:(CMPersistentTrackID)trackID
                    mediaType:(AVMediaType)mediaType
                    timeRange:(CMTimeRange)timeRange
             naturalTimeScale:(CMTimeScale)naturalTimeScale
           formatDescriptions:(NSArray *)formatDescriptions
            estimatedDataRate:(float)estimatedDataRate;
@end

@implementation AVAssetTrack {
    __weak AVAsset *_asset;
    CMPersistentTrackID _trackID;
    AVMediaType _mediaType;
    CMTimeRange _timeRange;
    CMTimeScale _naturalTimeScale;
    NSArray *_formatDescriptions;
    float _estimatedDataRate;
}

- (instancetype)initWithAsset:(AVAsset *)asset
                      trackID:(CMPersistentTrackID)trackID
                    mediaType:(AVMediaType)mediaType
                    timeRange:(CMTimeRange)timeRange
             naturalTimeScale:(CMTimeScale)naturalTimeScale
           formatDescriptions:(NSArray *)formatDescriptions
            estimatedDataRate:(float)estimatedDataRate {
    self = [super init];
    if (self) {
        _asset = asset;
        _trackID = trackID;
        _mediaType = [mediaType copy];
        _timeRange = timeRange;
        _naturalTimeScale = naturalTimeScale;
        _formatDescriptions = formatDescriptions ?: @[];
        _estimatedDataRate = estimatedDataRate;
    }
    return self;
}

- (AVAsset *)asset { return _asset; }
- (CMPersistentTrackID)trackID { return _trackID; }
- (AVMediaType)mediaType { return _mediaType; }
- (CMTimeRange)timeRange { return _timeRange; }
- (CMTimeScale)naturalTimeScale { return _naturalTimeScale; }
- (NSArray *)formatDescriptions { return _formatDescriptions; }
- (BOOL)isPlayable { return YES; }
- (BOOL)isEnabled { return YES; }
- (float)estimatedDataRate { return _estimatedDataRate; }

@end

/* ========================================================================
 * AVAsset & AVURLAsset
 * ======================================================================== */

@implementation AVAsset

+ (instancetype)assetWithURL:(NSURL *)URL {
    return [[AVURLAsset alloc] initWithURL:URL options:nil];
}

- (CMTime)duration { return kCMTimeZero; }
- (NSArray *)tracks { return @[]; }
- (BOOL)isPlayable { return NO; }
- (BOOL)isReadable { return NO; }
- (BOOL)hasProtectedContent { return NO; }

- (NSArray *)tracksWithMediaType:(AVMediaType)mediaType {
    if (!mediaType) return @[];
    NSMutableArray *out = [[NSMutableArray alloc] init];
    for (AVAssetTrack *t in self.tracks) {
        if ([t.mediaType isEqualToString:mediaType]) {
            [out addObject:t];
        }
    }
    return out;
}

- (AVAssetTrack *)trackWithTrackID:(CMPersistentTrackID)trackID {
    for (AVAssetTrack *t in self.tracks) {
        if (t.trackID == trackID) return t;
    }
    return nil;
}

@end

@implementation AVURLAsset {
    NSURL *_URL;
    CMTime _duration;
    NSArray *_tracks;
    BOOL _playable;
    BOOL _readable;
}

+ (instancetype)URLAssetWithURL:(NSURL *)URL options:(NSDictionary *)options {
    return [[self alloc] initWithURL:URL options:options];
}

- (instancetype)initWithURL:(NSURL *)URL options:(NSDictionary *)options {
    (void)options;
    self = [super init];
    if (!self) return nil;

    _URL = [URL copy];
    _duration = kCMTimeZero;
    _tracks = @[];
    _playable = NO;
    _readable = NO;

    if (!URL) return self;

    NSError *err = nil;
    AVAudioFile *af = [[AVAudioFile alloc] initForReading:URL error:&err];
    if (af) {
        const AudioStreamBasicDescription *asbd = af.fileFormat.streamDescription;
        CMTimeScale scale = (CMTimeScale)(asbd->mSampleRate > 0.0 ? (int32_t)asbd->mSampleRate : 44100);
        _duration = CMTimeMake((int64_t)af.length, scale);
        CMTimeRange range = CMTimeRangeMake(kCMTimeZero, _duration);

        CMAudioFormatDescriptionRef fmtDesc = NULL;
        NSArray *fmtDescs = @[];
        if (CMAudioFormatDescriptionCreate(kCFAllocatorDefault, asbd, 0, NULL, 0, NULL, NULL, &fmtDesc) == noErr && fmtDesc) {
            extern int _CFRuntimeRegisterObjCClass(CFTypeID typeID, uintptr_t cls) __attribute__((weak_import));
            Class nscfType = NSClassFromString(@"__NSCFType");
            if (_CFRuntimeRegisterObjCClass && nscfType) {
                _CFRuntimeRegisterObjCClass(CMFormatDescriptionGetTypeID(), (uintptr_t)nscfType);
            }
            id obj = CFBridgingRelease(fmtDesc);
            if (obj) fmtDescs = @[obj];
        }
        float bitRate = (float)(asbd->mSampleRate * asbd->mBitsPerChannel * asbd->mChannelsPerFrame);
        if (bitRate <= 0.0f && URL.path.length > 0) {
            double durSec = CMTimeGetSeconds(_duration);
            if (durSec > 0.0) {
                NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:URL.path error:nil];
                unsigned long long fsz = [attrs fileSize];
                if (fsz > 0) {
                    bitRate = (float)(((double)fsz * 8.0) / durSec);
                }
            }
        }
        AVAssetTrack *track = [[AVAssetTrack alloc] initWithAsset:self
                                                          trackID:1
                                                        mediaType:AVMediaTypeAudio
                                                        timeRange:range
                                                 naturalTimeScale:scale
                                               formatDescriptions:fmtDescs
                                                estimatedDataRate:bitRate];
        _tracks = @[track];
        _playable = YES;
        _readable = YES;
    }
    return self;
}

- (NSURL *)URL { return _URL; }
- (CMTime)duration { return _duration; }
- (NSArray *)tracks { return _tracks; }
- (BOOL)isPlayable { return _playable; }
- (BOOL)isReadable { return _readable; }

@end

/* ========================================================================
 * AVPlayerItem & AVPlayer
 * ======================================================================== */

@interface AVPlayerItem ()
- (void)_setPositionTime:(CMTime)t;
@end

@implementation AVPlayerItem {
    AVAsset *_asset;
    AVPlayerItemStatus _status;
    NSError *_error;
    CMTime _currentTime;
}

+ (instancetype)playerItemWithURL:(NSURL *)URL {
    return [[self alloc] initWithURL:URL];
}

+ (instancetype)playerItemWithAsset:(AVAsset *)asset {
    return [[self alloc] initWithAsset:asset];
}

- (instancetype)initWithURL:(NSURL *)URL {
    AVAsset *asset = [AVURLAsset URLAssetWithURL:URL options:nil];
    return [self initWithAsset:asset];
}

- (instancetype)initWithAsset:(AVAsset *)asset {
    self = [super init];
    if (!self) return nil;
    _asset = asset;
    _currentTime = kCMTimeZero;
    if (asset && asset.isPlayable) {
        _status = AVPlayerItemStatusReadyToPlay;
        _error = nil;
    } else {
        _status = AVPlayerItemStatusFailed;
        _error = [NSError errorWithDomain:@"AVFoundationErrorDomain"
                                     code:-11800
                                 userInfo:@{ NSLocalizedDescriptionKey: @"Media asset not playable" }];
    }
    return self;
}

- (AVAsset *)asset { return _asset; }
- (AVPlayerItemStatus)status { return _status; }
- (NSError *)error { return _error; }
- (CMTime)duration { return _asset ? _asset.duration : kCMTimeIndefinite; }
- (CMTime)currentTime { return _currentTime; }

- (void)_setPositionTime:(CMTime)t {
    if (CMTIME_IS_INVALID(t)) return;
    if (CMTimeCompare(t, kCMTimeZero) < 0) t = kCMTimeZero;
    CMTime dur = self.duration;
    if (CMTIME_IS_NUMERIC(dur) && CMTimeCompare(t, dur) > 0) {
        t = dur;
    }
    _currentTime = t;
}

- (void)seekToTime:(CMTime)time completionHandler:(void (^)(BOOL finished))completionHandler {
    [self seekToTime:time toleranceBefore:kCMTimePositiveInfinity toleranceAfter:kCMTimePositiveInfinity completionHandler:completionHandler];
}

- (void)seekToTime:(CMTime)time
   toleranceBefore:(CMTime)toleranceBefore
    toleranceAfter:(CMTime)toleranceAfter
 completionHandler:(void (^)(BOOL finished))completionHandler {
    (void)toleranceBefore; (void)toleranceAfter;
    if (CMTIME_IS_INVALID(time)) {
        if (completionHandler) completionHandler(NO);
        return;
    }
    [self _setPositionTime:time];
    if (completionHandler) completionHandler(YES);
}

@end

@implementation AVPlayer {
    AVPlayerItem *_currentItem;
    AVPlayerStatus _status;
    NSError *_error;
    float _rate;
    float _volume;
    BOOL _muted;
    double _playAnchorWall;
    CMTime _playAnchorMedia;
}

+ (instancetype)playerWithURL:(NSURL *)URL {
    return [[self alloc] initWithURL:URL];
}

+ (instancetype)playerWithPlayerItem:(AVPlayerItem *)item {
    return [[self alloc] initWithPlayerItem:item];
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _status = AVPlayerStatusReadyToPlay;
        _rate = 0.0f;
        _volume = 1.0f;
        _muted = NO;
        _playAnchorMedia = kCMTimeZero;
    }
    return self;
}

- (instancetype)initWithURL:(NSURL *)URL {
    return [self initWithPlayerItem:[AVPlayerItem playerItemWithURL:URL]];
}

- (instancetype)initWithPlayerItem:(AVPlayerItem *)item {
    self = [self init];
    if (self) {
        [self replaceCurrentItemWithPlayerItem:item];
    }
    return self;
}

- (AVPlayerStatus)status { return _status; }
- (NSError *)error { return _error; }
- (AVPlayerItem *)currentItem { return _currentItem; }
- (float)volume { return _volume; }
- (void)setVolume:(float)volume { _volume = volume; }
- (BOOL)isMuted { return _muted; }
- (void)setMuted:(BOOL)muted { _muted = muted; }

- (float)rate { return _rate; }

- (void)setRate:(float)rate {
    CMTime now = [self currentTime];
    _playAnchorMedia = now;
    _playAnchorWall = avp_monotonic_seconds();
    _rate = rate;
    if (_currentItem) [_currentItem _setPositionTime:now];
}

- (CMTime)currentTime {
    if (!_currentItem) return kCMTimeZero;
    if (_rate == 0.0f) return _currentItem.currentTime;
    double dt = (avp_monotonic_seconds() - _playAnchorWall) * (double)_rate;
    CMTimeScale scale = _playAnchorMedia.timescale > 0 ? _playAnchorMedia.timescale : 600;
    CMTime delta = CMTimeMakeWithSeconds(dt, scale);
    CMTime cur = CMTimeAdd(_playAnchorMedia, delta);
    CMTime dur = _currentItem.duration;
    if (CMTIME_IS_NUMERIC(dur) && CMTimeCompare(cur, dur) > 0) cur = dur;
    if (CMTimeCompare(cur, kCMTimeZero) < 0) cur = kCMTimeZero;
    return cur;
}

- (void)play {
    self.rate = 1.0f;
}

- (void)pause {
    self.rate = 0.0f;
}

- (void)replaceCurrentItemWithPlayerItem:(AVPlayerItem *)item {
    _currentItem = item;
    _rate = 0.0f;
    _playAnchorMedia = item ? item.currentTime : kCMTimeZero;
    _playAnchorWall = avp_monotonic_seconds();
    if (!item || item.status == AVPlayerItemStatusReadyToPlay) {
        _status = AVPlayerStatusReadyToPlay;
        _error = nil;
    } else if (item.status == AVPlayerItemStatusFailed) {
        _status = AVPlayerStatusFailed;
        _error = item.error;
    } else {
        _status = AVPlayerStatusUnknown;
        _error = nil;
    }
}

- (void)seekToTime:(CMTime)time {
    [self seekToTime:time completionHandler:nil];
}

- (void)seekToTime:(CMTime)time completionHandler:(void (^)(BOOL finished))completionHandler {
    [self seekToTime:time
     toleranceBefore:kCMTimePositiveInfinity
      toleranceAfter:kCMTimePositiveInfinity
   completionHandler:completionHandler];
}

- (void)seekToTime:(CMTime)time
   toleranceBefore:(CMTime)toleranceBefore
    toleranceAfter:(CMTime)toleranceAfter
 completionHandler:(void (^)(BOOL finished))completionHandler {
    if (!_currentItem) {
        if (completionHandler) completionHandler(NO);
        return;
    }
    __weak AVPlayer *weakSelf = self;
    [_currentItem seekToTime:time
             toleranceBefore:toleranceBefore
              toleranceAfter:toleranceAfter
           completionHandler:^(BOOL finished) {
        AVPlayer *strongSelf = weakSelf;
        if (strongSelf && finished) {
            strongSelf->_playAnchorMedia = strongSelf->_currentItem.currentTime;
            strongSelf->_playAnchorWall = avp_monotonic_seconds();
        }
        if (completionHandler) completionHandler(finished);
    }];
}

@end

/* ========================================================================
 * AVCaptureDevice (EdenOS FREEDOM policy: always authorized, never TCC-blocking)
 * ======================================================================== */

@implementation AVCaptureDevice {
    NSString *_uniqueID;
    NSString *_modelID;
    NSString *_localizedName;
    AVMediaType _mediaType;
}

- (instancetype)initWithUniqueID:(NSString *)uid
                         modelID:(NSString *)mid
                   localizedName:(NSString *)name
                       mediaType:(AVMediaType)mt {
    self = [super init];
    if (self) {
        _uniqueID = [uid copy];
        _modelID = [mid copy];
        _localizedName = [name copy];
        _mediaType = [mt copy];
    }
    return self;
}

+ (NSArray *)devices {
    static NSArray *s_devices = nil;
    if (!s_devices) {
        AVCaptureDevice *audio = [[AVCaptureDevice alloc] initWithUniqueID:@"eden-default-audio-in"
                                                                   modelID:@"EdenAudioVirtualInput"
                                                             localizedName:@"EdenOS Audio Input"
                                                                 mediaType:AVMediaTypeAudio];
        s_devices = @[audio];
    }
    return s_devices;
}

+ (NSArray *)devicesWithMediaType:(AVMediaType)mediaType {
    if (!mediaType) return @[];
    NSMutableArray *res = [[NSMutableArray alloc] init];
    for (AVCaptureDevice *d in [self devices]) {
        if ([d hasMediaType:mediaType]) [res addObject:d];
    }
    return res;
}

+ (AVCaptureDevice *)defaultDeviceWithMediaType:(AVMediaType)mediaType {
    NSArray *list = [self devicesWithMediaType:mediaType];
    return list.count > 0 ? list[0] : nil;
}

+ (AVAuthorizationStatus)authorizationStatusForMediaType:(AVMediaType)mediaType {
    (void)mediaType;
    return AVAuthorizationStatusAuthorized;
}

+ (void)requestAccessForMediaType:(AVMediaType)mediaType completionHandler:(void (^)(BOOL granted))handler {
    (void)mediaType;
    if (handler) handler(YES);
}

- (NSString *)uniqueID { return _uniqueID; }
- (NSString *)modelID { return _modelID; }
- (NSString *)localizedName { return _localizedName; }
- (BOOL)isConnected { return YES; }

- (BOOL)hasMediaType:(AVMediaType)mediaType {
    return mediaType && [_mediaType isEqualToString:mediaType];
}

@end
