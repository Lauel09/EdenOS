/* SPDX-License-Identifier: MPL-2.0 */
/* AVAsset, AVURLAsset, AVPlayerItem, AVPlayerItemVideoOutput, AVPlayer,
 * and AVCaptureDevice wired to streaming libavformat, VideoToolbox,
 * CoreMedia (CMAudioClock + CMTimebase), CoreVideo (CVDisplayLink +
 * IOSurface-backed CVPixelBuffer), and AVPlayerLayer. */

#import <AVFoundation/AVMediaFormat.h>
#import <AVFoundation/AVAsset.h>
#import <AVFoundation/AVPlayer.h>
#import <AVFoundation/AVPlayerLayer.h>
#import <AVFoundation/AVCaptureDevice.h>
#import <AVFoundation/AVAudioFile.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <AudioToolbox/AudioToolbox.h>
#import <VideoToolbox/VideoToolbox.h>

#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>

#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

NSString *const AVFoundationErrorDomain      = @"AVFoundationErrorDomain";

AVMediaType const AVMediaTypeVideo           = @"vide";
AVMediaType const AVMediaTypeAudio           = @"soun";
AVMediaType const AVMediaTypeText            = @"text";
AVMediaType const AVMediaTypeClosedCaption   = @"clcp";
AVMediaType const AVMediaTypeSubtitle        = @"sbtl";
AVMediaType const AVMediaTypeTimecode        = @"tmcd";
AVMediaType const AVMediaTypeMetadata        = @"meta";
AVMediaType const AVMediaTypeMuxed           = @"muxx";

NSString *const AVVideoCodecKey                     = @"AVVideoCodecKey";
AVVideoCodecType const AVVideoCodecTypeJPEG         = @"jpeg";
AVVideoCodecType const AVVideoCodecTypeH264         = @"avc1";
AVVideoCodecType const AVVideoCodecTypeHEVC         = @"hvc1";
NSString *const AVVideoWidthKey                     = @"AVVideoWidthKey";
NSString *const AVVideoHeightKey                    = @"AVVideoHeightKey";
NSString *const AVVideoScalingModeKey               = @"AVVideoScalingModeKey";
NSString *const AVVideoScalingModeFit               = @"AVVideoScalingModeFit";
NSString *const AVVideoScalingModeResize            = @"AVVideoScalingModeResize";
NSString *const AVVideoScalingModeResizeAspect      = @"AVVideoScalingModeResizeAspect";
NSString *const AVVideoScalingModeResizeAspectFill  = @"AVVideoScalingModeResizeAspectFill";

AVCaptureDeviceType const AVCaptureDeviceTypeBuiltInWideAngleCamera = @"AVCaptureDeviceTypeBuiltInWideAngleCamera";
AVCaptureDeviceType const AVCaptureDeviceTypeBuiltInMicrophone      = @"AVCaptureDeviceTypeMicrophone";
AVCaptureDeviceType const AVCaptureDeviceTypeExternalUnknown        = @"AVCaptureDeviceTypeExternal";
AVCaptureDeviceType const AVCaptureDeviceTypeExternal               = @"AVCaptureDeviceTypeExternal";

NSNotificationName const AVCaptureDeviceWasConnectedNotification    = @"AVCaptureDeviceWasConnectedNotification";
NSNotificationName const AVCaptureDeviceWasDisconnectedNotification = @"AVCaptureDeviceWasDisconnectedNotification";

static FourCharCode avp_fourcc_for_video_codec(enum AVCodecID cid) {
    switch (cid) {
        case AV_CODEC_ID_H264:   return 'avc1';
        case AV_CODEC_ID_HEVC:   return 'hvc1';
        case AV_CODEC_ID_VP8:    return 'vp08';
        case AV_CODEC_ID_VP9:    return 'vp09';
        case AV_CODEC_ID_AV1:    return 'av01';
        case AV_CODEC_ID_MJPEG:  return 'jpeg';
        case AV_CODEC_ID_PRORES: return 'apcn';
        default:                 return 0;
    }
}

static CFStringRef avp_atom_key_for_fourcc(FourCharCode cc) {
    switch (cc) {
        case 'avc1': return CFSTR("avcC");
        case 'hvc1':
        case 'hev1': return CFSTR("hvcC");
        case 'vp09':
        case 'vp08': return CFSTR("vpcC");
        case 'av01': return CFSTR("av1C");
        default:     return CFSTR("avcC");
    }
}

static void avp_register_cm_cf_bridge(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        extern int _CFRuntimeRegisterObjCClass(CFTypeID typeID, uintptr_t cls) __attribute__((weak_import));
        Class nscfType = NSClassFromString(@"__NSCFType");
        if (_CFRuntimeRegisterObjCClass && nscfType) {
            _CFRuntimeRegisterObjCClass(CMFormatDescriptionGetTypeID(), (uintptr_t)nscfType);
        }
    });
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
            estimatedDataRate:(float)estimatedDataRate
                  naturalSize:(CGSize)naturalSize;
@end

@implementation AVAssetTrack {
    __weak AVAsset *_asset;
    CMPersistentTrackID _trackID;
    AVMediaType _mediaType;
    CMTimeRange _timeRange;
    CMTimeScale _naturalTimeScale;
    NSArray *_formatDescriptions;
    float _estimatedDataRate;
    CGSize _naturalSize;
    CGAffineTransform _preferredTransform;
}

- (instancetype)initWithAsset:(AVAsset *)asset
                      trackID:(CMPersistentTrackID)trackID
                    mediaType:(AVMediaType)mediaType
                    timeRange:(CMTimeRange)timeRange
             naturalTimeScale:(CMTimeScale)naturalTimeScale
           formatDescriptions:(NSArray *)formatDescriptions
            estimatedDataRate:(float)estimatedDataRate
                  naturalSize:(CGSize)naturalSize {
    self = [super init];
    if (self) {
        _asset = asset;
        _trackID = trackID;
        _mediaType = [mediaType copy];
        _timeRange = timeRange;
        _naturalTimeScale = naturalTimeScale;
        _formatDescriptions = formatDescriptions ?: @[];
        _estimatedDataRate = estimatedDataRate;
        _naturalSize = naturalSize;
        _preferredTransform = CGAffineTransformIdentity;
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
- (CGSize)naturalSize { return _naturalSize; }
- (CGAffineTransform)preferredTransform { return _preferredTransform; }

- (AVKeyValueStatus)statusOfValueForKey:(NSString *)key error:(NSError **)outError {
    (void)key;
    if (outError) *outError = nil;
    return AVKeyValueStatusLoaded;
}

- (void)loadValuesAsynchronouslyForKeys:(NSArray *)keys completionHandler:(void (^)(void))handler {
    (void)keys;
    if (handler) handler();
}

@end

/* ========================================================================
 * AVAsset & AVURLAsset (Multi-track streaming libavformat + AVAudioFile fallback)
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

- (AVKeyValueStatus)statusOfValueForKey:(NSString *)key error:(NSError **)outError {
    (void)key;
    if (outError) *outError = nil;
    return AVKeyValueStatusLoaded;
}

- (void)loadValuesAsynchronouslyForKeys:(NSArray *)keys completionHandler:(void (^)(void))handler {
    (void)keys;
    if (handler) handler();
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

    if (!URL || !URL.path) return self;
    avp_register_cm_cf_bridge();

    AVFormatContext *fmt = NULL;
    const char *cpath = [URL.path fileSystemRepresentation];
    if (cpath && avformat_open_input(&fmt, cpath, NULL, NULL) == 0) {
        if (avformat_find_stream_info(fmt, NULL) >= 0) {
            double durSec = 0.0;
            if (fmt->duration != AV_NOPTS_VALUE && fmt->duration > 0) {
                durSec = (double)fmt->duration / (double)AV_TIME_BASE;
            }
            NSMutableArray *tracks = [[NSMutableArray alloc] init];

            for (unsigned i = 0; i < fmt->nb_streams; i++) {
                AVStream *st = fmt->streams[i];
                AVCodecParameters *par = st->codecpar;
                if (!par) continue;

                double stDur = durSec;
                if (st->duration != AV_NOPTS_VALUE && st->duration > 0 && st->time_base.den > 0) {
                    stDur = (double)st->duration * (double)st->time_base.num / (double)st->time_base.den;
                    if (stDur > durSec) durSec = stDur;
                }
                CMTimeScale scale = (st->time_base.den > 0 && st->time_base.den <= 1000000)
                    ? (CMTimeScale)st->time_base.den : 600;
                CMTime tDur = (stDur > 0.0) ? CMTimeMakeWithSeconds(stDur, scale) : kCMTimeZero;
                CMTimeRange range = CMTimeRangeMake(kCMTimeZero, tDur);
                float bitRate = (par->bit_rate > 0) ? (float)par->bit_rate : 0.0f;

                if (par->codec_type == AVMEDIA_TYPE_VIDEO && par->width > 0 && par->height > 0) {
                    FourCharCode fcc = avp_fourcc_for_video_codec(par->codec_id);
                    if (fcc == 0) fcc = 'avc1';

                    CFMutableDictionaryRef ext = NULL;
                    if (par->extradata && par->extradata_size > 0) {
                        CFDataRef ed = CFDataCreate(kCFAllocatorDefault, par->extradata, par->extradata_size);
                        if (ed) {
                            CFMutableDictionaryRef atoms = CFDictionaryCreateMutable(
                                kCFAllocatorDefault, 1,
                                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                            CFDictionarySetValue(atoms, avp_atom_key_for_fourcc(fcc), ed);
                            CFRelease(ed);
                            ext = CFDictionaryCreateMutable(
                                kCFAllocatorDefault, 1,
                                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                            CFDictionarySetValue(ext, CFSTR("SampleDescriptionExtensionAtoms"), atoms);
                            CFRelease(atoms);
                        }
                    }
                    CMVideoFormatDescriptionRef vfd = NULL;
                    NSArray *fds = @[];
                    if (CMVideoFormatDescriptionCreate(kCFAllocatorDefault, fcc,
                                                       par->width, par->height, ext, &vfd) == noErr && vfd) {
                        id obj = CFBridgingRelease(vfd);
                        if (obj) fds = @[obj];
                    }
                    if (ext) CFRelease(ext);

                    AVAssetTrack *t = [[AVAssetTrack alloc] initWithAsset:self
                                                                  trackID:(CMPersistentTrackID)(i + 1)
                                                                mediaType:AVMediaTypeVideo
                                                                timeRange:range
                                                         naturalTimeScale:scale
                                                       formatDescriptions:fds
                                                        estimatedDataRate:bitRate
                                                              naturalSize:CGSizeMake((CGFloat)par->width, (CGFloat)par->height)];
                    [tracks addObject:t];
                } else if (par->codec_type == AVMEDIA_TYPE_AUDIO) {
                    AudioStreamBasicDescription asbd;
                    memset(&asbd, 0, sizeof(asbd));
                    asbd.mSampleRate = par->sample_rate > 0 ? (double)par->sample_rate : 48000.0;
                    asbd.mChannelsPerFrame = par->ch_layout.nb_channels > 0 ? (UInt32)par->ch_layout.nb_channels : 2;
                    if (par->codec_id == AV_CODEC_ID_AAC) asbd.mFormatID = kAudioFormatMPEG4AAC;
                    else if (par->codec_id == AV_CODEC_ID_OPUS) asbd.mFormatID = 'opus';
                    else asbd.mFormatID = kAudioFormatLinearPCM;
                    if (par->sample_rate > 0) scale = (CMTimeScale)par->sample_rate;

                    CMAudioFormatDescriptionRef afd = NULL;
                    NSArray *fds = @[];
                    if (CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &asbd, 0, NULL, 0, NULL, NULL, &afd) == noErr && afd) {
                        id obj = CFBridgingRelease(afd);
                        if (obj) fds = @[obj];
                    }
                    AVAssetTrack *t = [[AVAssetTrack alloc] initWithAsset:self
                                                                  trackID:(CMPersistentTrackID)(i + 1)
                                                                mediaType:AVMediaTypeAudio
                                                                timeRange:range
                                                         naturalTimeScale:scale
                                                       formatDescriptions:fds
                                                        estimatedDataRate:bitRate
                                                              naturalSize:CGSizeZero];
                    [tracks addObject:t];
                }
            }

            if (tracks.count > 0) {
                _tracks = [tracks copy];
                _duration = (durSec > 0.0) ? CMTimeMakeWithSeconds(durSec, 600) : kCMTimeZero;
                _playable = YES;
                _readable = YES;
            }
        }
        avformat_close_input(&fmt);
    }

    if (!_playable) {
        /* Fallback to AVAudioFile for raw/audio-only formats */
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
                id obj = CFBridgingRelease(fmtDesc);
                if (obj) fmtDescs = @[obj];
            }
            float bitRate = (float)(asbd->mSampleRate * asbd->mBitsPerChannel * asbd->mChannelsPerFrame);
            AVAssetTrack *track = [[AVAssetTrack alloc] initWithAsset:self
                                                              trackID:1
                                                            mediaType:AVMediaTypeAudio
                                                            timeRange:range
                                                     naturalTimeScale:scale
                                                   formatDescriptions:fmtDescs
                                                    estimatedDataRate:bitRate
                                                          naturalSize:CGSizeZero];
            _tracks = @[track];
            _playable = YES;
            _readable = YES;
        }
    }
    return self;
}

- (NSURL *)URL { return _URL; }
- (CMTime)duration { return _duration; }
- (NSArray *)tracks { return _tracks; }
- (BOOL)isPlayable { return _playable; }
- (BOOL)isReadable { return _readable; }

- (AVKeyValueStatus)statusOfValueForKey:(NSString *)key error:(NSError **)outError {
    (void)key;
    if (_playable) {
        if (outError) *outError = nil;
        return AVKeyValueStatusLoaded;
    }
    if (outError) {
        *outError = [NSError errorWithDomain:AVFoundationErrorDomain
                                        code:-11800
                                    userInfo:@{ NSLocalizedDescriptionKey: @"Media asset not playable" }];
    }
    return AVKeyValueStatusFailed;
}

@end

/* ========================================================================
 * AVPlayerItemOutput & AVPlayerItemVideoOutput
 * ======================================================================== */

@interface AVPlayerItem (AVPlayerOutputSync)
- (void)_advancePresentationToTime:(CMTime)t;
@end

@interface AVPlayerItemOutput ()
- (void)_attachToItem:(AVPlayerItem *)item;
- (AVPlayerItem *)_attachedItem;
@end

@implementation AVPlayerItemOutput {
    __weak AVPlayerItem *_item;
    BOOL _suppressesPlayerRendering;
}

- (void)_attachToItem:(AVPlayerItem *)item {
    _item = item;
}

- (AVPlayerItem *)_attachedItem {
    return _item;
}

- (BOOL)suppressesPlayerRendering { return _suppressesPlayerRendering; }
- (void)setSuppressesPlayerRendering:(BOOL)v { _suppressesPlayerRendering = v; }

- (CMTime)itemTimeForHostTime:(CFTimeInterval)hostTimeInSeconds {
    AVPlayerItem *it = _item;
    if (!it) return kCMTimeInvalid;
    CMTimebaseRef tb = it.timebase;
    if (tb) {
        CMTime hostT = CMTimeMakeWithSeconds(hostTimeInSeconds, 1000000000);
        CMTime conv = CMSyncConvertTime(hostT, CMClockGetHostTimeClock(), tb);
        if (CMTIME_IS_NUMERIC(conv)) return conv;
        return CMTimebaseGetTime(tb);
    }
    return it.currentTime;
}

- (CMTime)itemTimeForMachAbsoluteTime:(int64_t)machAbsoluteTime {
    AVPlayerItem *it = _item;
    if (!it) return kCMTimeInvalid;
    CMTimebaseRef tb = it.timebase;
    if (tb) {
        CMTime hostT = CMClockMakeHostTimeFromSystemUnits((uint64_t)machAbsoluteTime);
        CMTime conv = CMSyncConvertTime(hostT, CMClockGetHostTimeClock(), tb);
        if (CMTIME_IS_NUMERIC(conv)) return conv;
        return CMTimebaseGetTime(tb);
    }
    return it.currentTime;
}

@end

@interface AVPlayerItemVideoOutput ()
- (void)_updatePixelBuffer:(CVPixelBufferRef)pb pts:(CMTime)pts;
@end

@implementation AVPlayerItemVideoOutput {
    NSDictionary *_pixelBufferAttributes;
    pthread_mutex_t _lock;
    CVPixelBufferRef _latestPB;
    CMTime _latestPTS;
    uint64_t _frameSeq;
    uint64_t _lastCopiedSeq;
}

- (instancetype)initWithPixelBufferAttributes:(NSDictionary *)pixelBufferAttributes {
    self = [super init];
    if (self) {
        _pixelBufferAttributes = pixelBufferAttributes ? [pixelBufferAttributes copy] : nil;
        pthread_mutex_init(&_lock, NULL);
        _latestPB = NULL;
        _latestPTS = kCMTimeInvalid;
        _frameSeq = 0;
        _lastCopiedSeq = 0;
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    if (_latestPB) {
        CVPixelBufferRelease(_latestPB);
        _latestPB = NULL;
    }
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (void)_updatePixelBuffer:(CVPixelBufferRef)pb pts:(CMTime)pts {
    if (!pb) return;
    pthread_mutex_lock(&_lock);
    CVPixelBufferRetain(pb);
    if (_latestPB) CVPixelBufferRelease(_latestPB);
    _latestPB = pb;
    _latestPTS = pts;
    _frameSeq++;
    pthread_mutex_unlock(&_lock);
}

- (BOOL)hasNewPixelBufferForItemTime:(CMTime)itemTime {
    AVPlayerItem *it = [self _attachedItem];
    if (it && CMTIME_IS_NUMERIC(itemTime)) {
        [it _advancePresentationToTime:itemTime];
    }
    pthread_mutex_lock(&_lock);
    BOOL hasNew = (_latestPB != NULL && _frameSeq > _lastCopiedSeq);
    pthread_mutex_unlock(&_lock);
    return hasNew;
}

- (CVPixelBufferRef)copyPixelBufferForItemTime:(CMTime)itemTime
                            itemTimeForDisplay:(CMTime *)outItemTimeForDisplay {
    AVPlayerItem *it = [self _attachedItem];
    if (it && CMTIME_IS_NUMERIC(itemTime)) {
        [it _advancePresentationToTime:itemTime];
    }
    pthread_mutex_lock(&_lock);
    CVPixelBufferRef out = NULL;
    if (_latestPB) {
        out = CVPixelBufferRetain(_latestPB);
        if (outItemTimeForDisplay) *outItemTimeForDisplay = _latestPTS;
        _lastCopiedSeq = _frameSeq;
    }
    pthread_mutex_unlock(&_lock);
    return out;
}

@end

/* ========================================================================
 * AVPlayerItem
 * ======================================================================== */

@interface AVPlayer (AVPlayerItemSync)
- (void)_presentUpToTime:(CMTime)curT;
@end

@interface AVPlayerItem ()
- (void)_setPositionTime:(CMTime)t;
- (void)_setTimebase:(CMTimebaseRef)tb;
- (void)_setPlayer:(AVPlayer *)player;
- (void)_notifyOutputsWithPixelBuffer:(CVPixelBufferRef)pb pts:(CMTime)pts;
@end

@implementation AVPlayerItem {
    AVAsset *_asset;
    AVPlayerItemStatus _status;
    NSError *_error;
    CMTime _currentTime;
    CMTimebaseRef _timebase;
    __weak AVPlayer *_player;
    NSMutableArray *_outputs;
    pthread_mutex_t _outLock;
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
    _outputs = [[NSMutableArray alloc] init];
    pthread_mutex_init(&_outLock, NULL);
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

- (void)dealloc {
    if (_timebase) {
        CFRelease(_timebase);
        _timebase = NULL;
    }
    pthread_mutex_destroy(&_outLock);
}

- (AVAsset *)asset { return _asset; }
- (AVPlayerItemStatus)status { return _status; }
- (NSError *)error { return _error; }
- (CMTime)duration { return _asset ? _asset.duration : kCMTimeIndefinite; }
- (CMTimebaseRef)timebase { return _timebase; }

- (CMTime)currentTime {
    if (_timebase) {
        CMTime t = CMTimebaseGetTime(_timebase);
        if (CMTIME_IS_NUMERIC(t)) {
            if (CMTimeCompare(t, kCMTimeZero) < 0) t = kCMTimeZero;
            CMTime dur = self.duration;
            if (CMTIME_IS_NUMERIC(dur) && CMTimeCompare(dur, kCMTimeZero) > 0 && CMTimeCompare(t, dur) > 0) {
                t = dur;
            }
            return t;
        }
    }
    return _currentTime;
}

- (void)_setTimebase:(CMTimebaseRef)tb {
    if (_timebase == tb) return;
    if (_timebase) CFRelease(_timebase);
    _timebase = tb ? (CMTimebaseRef)CFRetain(tb) : NULL;
}

- (void)_setPlayer:(AVPlayer *)player {
    _player = player;
}

- (void)_advancePresentationToTime:(CMTime)t {
    AVPlayer *p = _player;
    if (p) [p _presentUpToTime:t];
}

- (void)_setPositionTime:(CMTime)t {
    if (CMTIME_IS_INVALID(t)) return;
    if (CMTimeCompare(t, kCMTimeZero) < 0) t = kCMTimeZero;
    CMTime dur = self.duration;
    if (CMTIME_IS_NUMERIC(dur) && CMTimeCompare(dur, kCMTimeZero) > 0 && CMTimeCompare(t, dur) > 0) {
        t = dur;
    }
    _currentTime = t;
}

- (NSArray *)outputs {
    pthread_mutex_lock(&_outLock);
    NSArray *copy = [_outputs copy];
    pthread_mutex_unlock(&_outLock);
    return copy;
}

- (void)addOutput:(AVPlayerItemOutput *)output {
    if (!output) return;
    pthread_mutex_lock(&_outLock);
    if (![_outputs containsObject:output]) {
        [_outputs addObject:output];
        [output _attachToItem:self];
    }
    pthread_mutex_unlock(&_outLock);
}

- (void)removeOutput:(AVPlayerItemOutput *)output {
    if (!output) return;
    pthread_mutex_lock(&_outLock);
    [_outputs removeObject:output];
    [output _attachToItem:nil];
    pthread_mutex_unlock(&_outLock);
}

- (void)_notifyOutputsWithPixelBuffer:(CVPixelBufferRef)pb pts:(CMTime)pts {
    if (!pb) return;
    pthread_mutex_lock(&_outLock);
    NSArray *outs = [_outputs copy];
    pthread_mutex_unlock(&_outLock);
    for (AVPlayerItemOutput *o in outs) {
        if ([o isKindOfClass:[AVPlayerItemVideoOutput class]]) {
            [(AVPlayerItemVideoOutput *)o _updatePixelBuffer:pb pts:pts];
        }
    }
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

/* ========================================================================
 * AVPlayer (Master CMAudioClock + CMTimebase + CVDisplayLink + VideoToolbox)
 * ======================================================================== */

@interface AVPlayerLayer (AVPlayerInternal)
- (void)_presentPixelBuffer:(CVPixelBufferRef)pb pts:(CMTime)pts;
@end

#define AVP_FRAME_QUEUE_CAP 32

typedef struct {
    CVPixelBufferRef pb;
    CMTime pts;
    double ptsSec;
} AVPQueuedFrame;

@implementation AVPlayer {
    AVPlayerItem *_currentItem;
    AVPlayerStatus _status;
    NSError *_error;
    float _rate;
    float _volume;
    BOOL _muted;

    CMClockRef _audioClock;
    CMTimebaseRef _timebase;
    CVDisplayLinkRef _displayLink;

    /* Video demux & VideoToolbox decode pipeline */
    pthread_mutex_t _demuxLock;
    pthread_mutex_t _pipeLock;
    pthread_cond_t _pipeCond;
    pthread_t _decodeThread;
    BOOL _decodeThreadRunning;
    BOOL _stopDecode;
    BOOL _seeking;

    AVFormatContext *_fmtCtx;
    int _videoStreamIdx;
    AVPacket *_pkt;
    CMVideoFormatDescriptionRef _videoFmtDesc;
    VTDecompressionSessionRef _vtSession;

    AVPQueuedFrame _frameQ[AVP_FRAME_QUEUE_CAP];
    int _qHead;
    int _qCount;

    CVPixelBufferRef _presentedPB;
    CMTime _presentedPTS;
    NSMutableArray *_layers;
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
        _videoStreamIdx = -1;
        _presentedPTS = kCMTimeInvalid;
        _layers = [[NSMutableArray alloc] init];
        pthread_mutex_init(&_demuxLock, NULL);
        pthread_mutex_init(&_pipeLock, NULL);
        pthread_cond_init(&_pipeCond, NULL);

        if (CMAudioClockCreate(kCFAllocatorDefault, &_audioClock) != noErr || !_audioClock) {
            _audioClock = (CMClockRef)CFRetain(CMClockGetHostTimeClock());
        }
        CMTimebaseCreateWithMasterClock(kCFAllocatorDefault, _audioClock, &_timebase);
        if (_timebase) {
            CMTimebaseSetRateAndAnchorTime(_timebase, 0.0, kCMTimeZero, CMClockGetTime(_audioClock));
        }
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

- (void)dealloc {
    [self _stopPipeline];
    if (_displayLink) {
        CVDisplayLinkStop(_displayLink);
        CVDisplayLinkRelease(_displayLink);
        _displayLink = NULL;
    }
    if (_timebase) { CFRelease(_timebase); _timebase = NULL; }
    if (_audioClock) { CFRelease(_audioClock); _audioClock = NULL; }
    pthread_cond_destroy(&_pipeCond);
    pthread_mutex_destroy(&_pipeLock);
    pthread_mutex_destroy(&_demuxLock);
}

- (AVPlayerStatus)status { return _status; }
- (NSError *)error { return _error; }
- (AVPlayerItem *)currentItem { return _currentItem; }
- (float)volume { return _volume; }
- (void)setVolume:(float)volume { _volume = volume; }
- (BOOL)isMuted { return _muted; }
- (void)setMuted:(BOOL)muted { _muted = muted; }
- (float)rate { return _rate; }

- (void)_clearFrameQueueLocked {
    for (int i = 0; i < _qCount; i++) {
        int idx = (_qHead + i) % AVP_FRAME_QUEUE_CAP;
        if (_frameQ[idx].pb) {
            CVPixelBufferRelease(_frameQ[idx].pb);
            _frameQ[idx].pb = NULL;
        }
    }
    _qHead = 0;
    _qCount = 0;
}

- (void)_pushDecodedFrameLocked:(CVPixelBufferRef)pb pts:(CMTime)pts {
    if (!pb) return;
    if (_qCount >= AVP_FRAME_QUEUE_CAP) {
        /* Drop oldest frame if full */
        int oldIdx = _qHead;
        if (_frameQ[oldIdx].pb) CVPixelBufferRelease(_frameQ[oldIdx].pb);
        _qHead = (_qHead + 1) % AVP_FRAME_QUEUE_CAP;
        _qCount--;
    }
    int tail = (_qHead + _qCount) % AVP_FRAME_QUEUE_CAP;
    _frameQ[tail].pb = CVPixelBufferRetain(pb);
    _frameQ[tail].pts = pts;
    _frameQ[tail].ptsSec = CMTIME_IS_NUMERIC(pts) ? CMTimeGetSeconds(pts) : 0.0;
    _qCount++;
}

- (void)_deliverPresentedFrame:(CVPixelBufferRef)pb pts:(CMTime)pts {
    if (!pb) return;
    pthread_mutex_lock(&_pipeLock);
    CVPixelBufferRetain(pb);
    if (_presentedPB) CVPixelBufferRelease(_presentedPB);
    _presentedPB = pb;
    _presentedPTS = pts;
    NSArray *layersCopy = [_layers copy];
    AVPlayerItem *item = _currentItem;
    pthread_mutex_unlock(&_pipeLock);

    if (item) [item _notifyOutputsWithPixelBuffer:pb pts:pts];
    for (AVPlayerLayer *layer in layersCopy) {
        [layer _presentPixelBuffer:pb pts:pts];
    }
}

/* Decode one packet from _fmtCtx via _vtSession into _frameQ (caller holds _demuxLock,
 * NEVER _pipeLock so presentation / display-link never stalls on decode).
 * Returns 1 if a frame was produced, 0 if packet consumed without frame yet, -1 on EOF. */
- (int)_decodeOnePacketWithDemuxLock {
    if (!_fmtCtx || !_vtSession || !_pkt || _videoStreamIdx < 0) return -1;
    AVStream *st = _fmtCtx->streams[_videoStreamIdx];
    while (1) {
        av_packet_unref(_pkt);
        int rr = av_read_frame(_fmtCtx, _pkt);
        if (rr < 0) return -1;
        if (_pkt->stream_index != _videoStreamIdx) continue;
        if (_pkt->size <= 0) continue;

        int64_t rawTS = (_pkt->pts != AV_NOPTS_VALUE) ? _pkt->pts : _pkt->dts;
        double ptsSec = (rawTS != AV_NOPTS_VALUE && st->time_base.den > 0)
            ? ((double)rawTS * (double)st->time_base.num / (double)st->time_base.den) : 0.0;
        double durSec = (_pkt->duration > 0 && st->time_base.den > 0)
            ? ((double)_pkt->duration * (double)st->time_base.num / (double)st->time_base.den) : (1.0 / 30.0);
        CMTime pts = CMTimeMakeWithSeconds(ptsSec, 60000);
        CMTime dur = CMTimeMakeWithSeconds(durSec, 60000);

        CMBlockBufferRef bb = NULL;
        size_t len = (size_t)_pkt->size;
        if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, len,
                                               kCFAllocatorDefault, NULL, 0, len, 0, &bb) != noErr || !bb) {
            continue;
        }
        CMBlockBufferReplaceDataBytes(_pkt->data, bb, 0, len);
        CMSampleTimingInfo timing = { dur, pts, pts };
        CMSampleBufferRef sb = NULL;
        CMSampleBufferCreateReady(kCFAllocatorDefault, bb, _videoFmtDesc, 1, 1, &timing, 1, &len, &sb);
        CFRelease(bb);
        if (!sb) continue;

        __block int produced = 0;
        VTDecompressionSessionDecodeFrameWithOutputHandler(
            _vtSession, sb, 0, NULL,
            ^(OSStatus status, VTDecodeInfoFlags infoFlags, CVImageBufferRef imageBuffer,
              CMTime presentationTimeStamp, CMTime presentationDuration) {
                (void)infoFlags; (void)presentationDuration;
                if (status == noErr && imageBuffer) {
                    pthread_mutex_lock(&self->_pipeLock);
                    [self _pushDecodedFrameLocked:(CVPixelBufferRef)imageBuffer pts:presentationTimeStamp];
                    pthread_mutex_unlock(&self->_pipeLock);
                    produced = 1;
                }
            });
        CFRelease(sb);
        return produced;
    }
}

static void *avp_decode_thread_main(void *arg) {
    AVPlayer *player = (__bridge AVPlayer *)arg;
    for (;;) {
        pthread_mutex_lock(&player->_pipeLock);
        if (player->_stopDecode) {
            pthread_mutex_unlock(&player->_pipeLock);
            break;
        }
        if (player->_qCount >= AVP_FRAME_QUEUE_CAP - 4) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 10000000L; /* 10 ms */
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec += 1; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&player->_pipeCond, &player->_pipeLock, &ts);
            pthread_mutex_unlock(&player->_pipeLock);
            continue;
        }
        pthread_mutex_unlock(&player->_pipeLock);

        pthread_mutex_lock(&player->_demuxLock);
        int res = [player _decodeOnePacketWithDemuxLock];
        pthread_mutex_unlock(&player->_demuxLock);

        if (res < 0) {
            /* EOF: wait for seek or stop */
            pthread_mutex_lock(&player->_pipeLock);
            if (!player->_stopDecode) {
                struct timespec ts;
                clock_gettime(CLOCK_REALTIME, &ts);
                ts.tv_nsec += 25000000L;
                if (ts.tv_nsec >= 1000000000L) { ts.tv_sec += 1; ts.tv_nsec -= 1000000000L; }
                pthread_cond_timedwait(&player->_pipeCond, &player->_pipeLock, &ts);
            }
            pthread_mutex_unlock(&player->_pipeLock);
        }
    }
    return NULL;
}

- (void)_presentUpToTime:(CMTime)curT {
    if (!CMTIME_IS_NUMERIC(curT)) return;
    double curSec = CMTimeGetSeconds(curT);

    CVPixelBufferRef toPresent = NULL;
    CMTime presentPTS = kCMTimeInvalid;

    pthread_mutex_lock(&_pipeLock);
    if (_seeking) {
        pthread_mutex_unlock(&_pipeLock);
        return;
    }
    /* Midpoint/nearest-vsync presentation: advance to the frame closest to curSec
     * (+17 ms ≈ half a 30 fps frame) so |video_present_time - audio_clock_time| < 20 ms. */
    while (_qCount > 0) {
        AVPQueuedFrame *head = &_frameQ[_qHead];
        if (head->ptsSec <= curSec + 0.017) {
            if (toPresent) CVPixelBufferRelease(toPresent);
            toPresent = head->pb; /* takes ownership */
            presentPTS = head->pts;
            head->pb = NULL;
            _qHead = (_qHead + 1) % AVP_FRAME_QUEUE_CAP;
            _qCount--;
        } else {
            break;
        }
    }
    if (_qCount < AVP_FRAME_QUEUE_CAP - 4) {
        pthread_cond_signal(&_pipeCond);
    }
    pthread_mutex_unlock(&_pipeLock);

    if (toPresent) {
        [self _deliverPresentedFrame:toPresent pts:presentPTS];
        CVPixelBufferRelease(toPresent);
    }
}

static CVReturn avp_display_link_cb(
    CVDisplayLinkRef displayLink,
    const CVTimeStamp *inNow,
    const CVTimeStamp *inOutputTime,
    CVOptionFlags flagsIn,
    CVOptionFlags *flagsOut,
    void *displayLinkContext)
{
    (void)displayLink; (void)inNow; (void)inOutputTime; (void)flagsIn; (void)flagsOut;
    AVPlayer *player = (__bridge AVPlayer *)displayLinkContext;
    if (!player || player->_rate == 0.0f) return kCVReturnSuccess;

    CMTime curT = CMTimebaseGetTime(player->_timebase);
    [player _presentUpToTime:curT];
    return kCVReturnSuccess;
}

- (void)_stopPipeline {
    if (_displayLink && CVDisplayLinkIsRunning(_displayLink)) {
        CVDisplayLinkStop(_displayLink);
    }
    pthread_mutex_lock(&_pipeLock);
    _stopDecode = YES;
    pthread_cond_broadcast(&_pipeCond);
    BOOL join = _decodeThreadRunning;
    _decodeThreadRunning = NO;
    pthread_mutex_unlock(&_pipeLock);

    if (join) {
        pthread_join(_decodeThread, NULL);
    }

    pthread_mutex_lock(&_demuxLock);
    pthread_mutex_lock(&_pipeLock);
    [self _clearFrameQueueLocked];
    if (_presentedPB) { CVPixelBufferRelease(_presentedPB); _presentedPB = NULL; }
    _presentedPTS = kCMTimeInvalid;
    if (_vtSession) {
        VTDecompressionSessionInvalidate(_vtSession);
        CFRelease(_vtSession);
        _vtSession = NULL;
    }
    if (_videoFmtDesc) { CFRelease(_videoFmtDesc); _videoFmtDesc = NULL; }
    if (_pkt) { av_packet_free(&_pkt); }
    if (_fmtCtx) { avformat_close_input(&_fmtCtx); }
    _videoStreamIdx = -1;
    pthread_mutex_unlock(&_pipeLock);
    pthread_mutex_unlock(&_demuxLock);
}

- (void)_startPipelineForItem:(AVPlayerItem *)item {
    if (!item || !item.asset || ![item.asset isKindOfClass:[AVURLAsset class]]) return;
    NSURL *url = ((AVURLAsset *)item.asset).URL;
    if (!url || !url.path) return;

    NSArray *vtracks = [item.asset tracksWithMediaType:AVMediaTypeVideo];
    if (vtracks.count == 0) return;
    AVAssetTrack *vt = vtracks[0];
    if (vt.formatDescriptions.count == 0) return;

    AVFormatContext *fmt = NULL;
    const char *cpath = [url.path fileSystemRepresentation];
    if (avformat_open_input(&fmt, cpath, NULL, NULL) < 0 ||
        avformat_find_stream_info(fmt, NULL) < 0) {
        if (fmt) avformat_close_input(&fmt);
        return;
    }
    int vidx = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (vidx < 0) {
        avformat_close_input(&fmt);
        return;
    }

    CMVideoFormatDescriptionRef vfd = (CMVideoFormatDescriptionRef)CFRetain((__bridge CFTypeRef)vt.formatDescriptions[0]);
    NSDictionary *dstAttrs = @{
        (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{}
    };
    VTDecompressionSessionRef sess = NULL;
    if (VTDecompressionSessionCreate(kCFAllocatorDefault, vfd, NULL,
                                     (__bridge CFDictionaryRef)dstAttrs, NULL, &sess) != noErr || !sess) {
        CFRelease(vfd);
        avformat_close_input(&fmt);
        return;
    }

    pthread_mutex_lock(&_demuxLock);
    pthread_mutex_lock(&_pipeLock);
    _fmtCtx = fmt;
    _videoStreamIdx = vidx;
    _pkt = av_packet_alloc();
    _videoFmtDesc = vfd;
    _vtSession = sess;
    _stopDecode = NO;
    pthread_mutex_unlock(&_pipeLock);

    /* Pre-decode initial cushion (up to 16 frames) so presentation stays within <20ms
     * of the master audio clock even under software TCG emulation. */
    for (int tries = 0; tries < 48; tries++) {
        pthread_mutex_lock(&_pipeLock);
        int qn = _qCount;
        pthread_mutex_unlock(&_pipeLock);
        if (qn >= 16) break;
        if ([self _decodeOnePacketWithDemuxLock] < 0) break;
    }
    pthread_mutex_unlock(&_demuxLock);

    pthread_mutex_lock(&_pipeLock);
    CVPixelBufferRef firstPB = NULL;
    CMTime firstPTS = kCMTimeZero;
    if (_qCount > 0) {
        firstPB = CVPixelBufferRetain(_frameQ[_qHead].pb);
        firstPTS = _frameQ[_qHead].pts;
    }
    if (pthread_create(&_decodeThread, NULL, avp_decode_thread_main, (__bridge void *)self) == 0) {
        _decodeThreadRunning = YES;
    }
    pthread_mutex_unlock(&_pipeLock);

    if (firstPB) {
        [self _deliverPresentedFrame:firstPB pts:firstPTS];
        CVPixelBufferRelease(firstPB);
    }

    if (!_displayLink) {
        if (CVDisplayLinkCreateWithActiveCGDisplays(&_displayLink) == kCVReturnSuccess && _displayLink) {
            CVDisplayLinkSetOutputCallback(_displayLink, avp_display_link_cb, (__bridge void *)self);
        }
    }
}

- (void)_attachPlayerLayer:(AVPlayerLayer *)layer {
    if (!layer) return;
    pthread_mutex_lock(&_pipeLock);
    if (![_layers containsObject:layer]) [_layers addObject:layer];
    CVPixelBufferRef pb = _presentedPB ? CVPixelBufferRetain(_presentedPB) : NULL;
    CMTime pts = _presentedPTS;
    pthread_mutex_unlock(&_pipeLock);
    if (pb) {
        [layer _presentPixelBuffer:pb pts:pts];
        CVPixelBufferRelease(pb);
    }
}

- (void)_detachPlayerLayer:(AVPlayerLayer *)layer {
    if (!layer) return;
    pthread_mutex_lock(&_pipeLock);
    [_layers removeObject:layer];
    pthread_mutex_unlock(&_pipeLock);
}

- (void)setRate:(float)rate {
    CMTime now = [self currentTime];
    _rate = rate;
    if (_timebase && _audioClock) {
        CMTimebaseSetRateAndAnchorTime(_timebase, (Float64)rate, now, CMClockGetTime(_audioClock));
    }
    if (_currentItem) [_currentItem _setPositionTime:now];
    if (_displayLink) {
        if (rate != 0.0f && !CVDisplayLinkIsRunning(_displayLink)) {
            CVDisplayLinkStart(_displayLink);
        } else if (rate == 0.0f && CVDisplayLinkIsRunning(_displayLink)) {
            CVDisplayLinkStop(_displayLink);
        }
    }
}

- (CMTime)currentTime {
    if (!_currentItem) return kCMTimeZero;
    if (_timebase) {
        CMTime cur = CMTimebaseGetTime(_timebase);
        if (CMTIME_IS_NUMERIC(cur)) {
            CMTime dur = _currentItem.duration;
            if (CMTIME_IS_NUMERIC(dur) && CMTimeCompare(dur, kCMTimeZero) > 0 && CMTimeCompare(cur, dur) > 0) {
                cur = dur;
            }
            if (CMTimeCompare(cur, kCMTimeZero) < 0) cur = kCMTimeZero;
            return cur;
        }
    }
    return _currentItem.currentTime;
}

- (void)play {
    self.rate = 1.0f;
}

- (void)pause {
    self.rate = 0.0f;
}

- (void)replaceCurrentItemWithPlayerItem:(AVPlayerItem *)item {
    [self _stopPipeline];
    if (_currentItem) {
        [_currentItem _setTimebase:NULL];
        [_currentItem _setPlayer:nil];
    }
    _currentItem = item;
    _rate = 0.0f;
    if (_timebase && _audioClock) {
        CMTime startT = item ? item.currentTime : kCMTimeZero;
        CMTimebaseSetRateAndAnchorTime(_timebase, 0.0, startT, CMClockGetTime(_audioClock));
    }
    if (item) {
        [item _setTimebase:_timebase];
        [item _setPlayer:self];
    }
    if (!item || item.status == AVPlayerItemStatusReadyToPlay) {
        _status = AVPlayerStatusReadyToPlay;
        _error = nil;
        if (item) [self _startPipelineForItem:item];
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
    (void)toleranceBefore; (void)toleranceAfter;
    if (!_currentItem || CMTIME_IS_INVALID(time)) {
        if (completionHandler) completionHandler(NO);
        return;
    }

    CMTime clamped = time;
    if (CMTimeCompare(clamped, kCMTimeZero) < 0) clamped = kCMTimeZero;
    CMTime dur = _currentItem.duration;
    if (CMTIME_IS_NUMERIC(dur) && CMTimeCompare(dur, kCMTimeZero) > 0 && CMTimeCompare(clamped, dur) > 0) {
        clamped = dur;
    }
    double targetSec = CMTimeGetSeconds(clamped);

    CVPixelBufferRef seekPB = NULL;
    CMTime seekPTS = clamped;

    pthread_mutex_lock(&_pipeLock);
    _seeking = YES;
    pthread_mutex_unlock(&_pipeLock);

    pthread_mutex_lock(&_demuxLock);
    if (_fmtCtx && _vtSession && _videoStreamIdx >= 0) {
        AVStream *st = _fmtCtx->streams[_videoStreamIdx];
        int64_t seekTS = (st->time_base.num > 0)
            ? (int64_t)llround(targetSec * (double)st->time_base.den / (double)st->time_base.num)
            : (int64_t)llround(targetSec * (double)AV_TIME_BASE);
        av_seek_frame(_fmtCtx, _videoStreamIdx, seekTS, AVSEEK_FLAG_BACKWARD);
        VTDecompressionSessionFinishDelayedFrames(_vtSession);
        pthread_mutex_lock(&_pipeLock);
        [self _clearFrameQueueLocked];
        pthread_mutex_unlock(&_pipeLock);

        /* Decode forward until we reach targetSec (bounded to 180 frames) */
        for (int tries = 0; tries < 180; tries++) {
            int res = [self _decodeOnePacketWithDemuxLock];
            if (res < 0) break;
            int reached = 0;
            pthread_mutex_lock(&_pipeLock);
            if (_qCount > 0) {
                int lastIdx = (_qHead + _qCount - 1) % AVP_FRAME_QUEUE_CAP;
                if (_frameQ[lastIdx].ptsSec >= targetSec - 0.020) {
                    /* Discard earlier pre-roll frames, keep the target frame */
                    while (_qCount > 1) {
                        if (_frameQ[_qHead].pb) CVPixelBufferRelease(_frameQ[_qHead].pb);
                        _qHead = (_qHead + 1) % AVP_FRAME_QUEUE_CAP;
                        _qCount--;
                    }
                    reached = 1;
                }
            }
            pthread_mutex_unlock(&_pipeLock);
            if (reached) break;
        }
        /* Pre-decode 12 frames ahead after the seek target before resuming the clock */
        for (int tries = 0; tries < 24; tries++) {
            pthread_mutex_lock(&_pipeLock);
            int qn = _qCount;
            pthread_mutex_unlock(&_pipeLock);
            if (qn >= 12) break;
            if ([self _decodeOnePacketWithDemuxLock] < 0) break;
        }
        pthread_mutex_lock(&_pipeLock);
        if (_qCount > 0) {
            seekPB = CVPixelBufferRetain(_frameQ[_qHead].pb);
            seekPTS = _frameQ[_qHead].pts;
        }
        pthread_cond_signal(&_pipeCond);
        pthread_mutex_unlock(&_pipeLock);
    }
    pthread_mutex_unlock(&_demuxLock);

    [_currentItem _setPositionTime:clamped];
    if (_timebase && _audioClock) {
        CMTimebaseSetRateAndAnchorTime(_timebase, (Float64)_rate, clamped, CMClockGetTime(_audioClock));
    }
    pthread_mutex_lock(&_pipeLock);
    _seeking = NO;
    pthread_mutex_unlock(&_pipeLock);
    if (seekPB) {
        [self _deliverPresentedFrame:seekPB pts:seekPTS];
        CVPixelBufferRelease(seekPB);
    }
    if (completionHandler) completionHandler(YES);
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
    AVCaptureDeviceType _deviceType;
    AVCaptureDevicePosition _position;
}

- (instancetype)initWithUniqueID:(NSString *)uid
                         modelID:(NSString *)mid
                   localizedName:(NSString *)name
                       mediaType:(AVMediaType)mt
                      deviceType:(AVCaptureDeviceType)dt
                        position:(AVCaptureDevicePosition)pos {
    self = [super init];
    if (self) {
        _uniqueID = [uid copy];
        _modelID = [mid copy];
        _localizedName = [name copy];
        _mediaType = [mt copy];
        _deviceType = [dt copy];
        _position = pos;
    }
    return self;
}

+ (NSArray *)devices {
    static NSArray *s_devices = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        AVCaptureDevice *audio = [[AVCaptureDevice alloc] initWithUniqueID:@"eden-default-audio-in"
                                                                   modelID:@"EdenAudioVirtualInput"
                                                             localizedName:@"EdenOS Audio Input"
                                                                 mediaType:AVMediaTypeAudio
                                                                deviceType:AVCaptureDeviceTypeBuiltInMicrophone
                                                                  position:AVCaptureDevicePositionUnspecified];
        s_devices = @[audio];
    });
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

+ (AVCaptureDevice *)deviceWithUniqueID:(NSString *)deviceUniqueID {
    if (!deviceUniqueID) return nil;
    for (AVCaptureDevice *d in [self devices]) {
        if ([d.uniqueID isEqualToString:deviceUniqueID]) return d;
    }
    return nil;
}

+ (AVCaptureDevice *)defaultDeviceWithDeviceType:(AVCaptureDeviceType)deviceType
                                       mediaType:(AVMediaType)mediaType
                                        position:(AVCaptureDevicePosition)position {
    NSArray *types = deviceType ? @[deviceType] : @[];
    AVCaptureDeviceDiscoverySession *s =
        [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes:types
                                                               mediaType:mediaType
                                                                position:position];
    return s.devices.count > 0 ? s.devices[0] : nil;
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
- (AVCaptureDeviceType)deviceType { return _deviceType; }
- (AVCaptureDevicePosition)position { return _position; }
- (BOOL)isConnected { return YES; }

- (BOOL)hasMediaType:(AVMediaType)mediaType {
    return mediaType && [_mediaType isEqualToString:mediaType];
}

@end

/* ========================================================================
 * AVCaptureDeviceDiscoverySession
 * ======================================================================== */

@implementation AVCaptureDeviceDiscoverySession {
    NSArray *_deviceTypes;
    AVMediaType _mediaType;
    AVCaptureDevicePosition _position;
}

+ (instancetype)discoverySessionWithDeviceTypes:(NSArray *)deviceTypes
                                      mediaType:(AVMediaType)mediaType
                                       position:(AVCaptureDevicePosition)position {
    return [[self alloc] initWithDeviceTypes:deviceTypes mediaType:mediaType position:position];
}

- (instancetype)initWithDeviceTypes:(NSArray *)deviceTypes
                          mediaType:(AVMediaType)mediaType
                           position:(AVCaptureDevicePosition)position {
    self = [super init];
    if (self) {
        _deviceTypes = deviceTypes ? [deviceTypes copy] : @[];
        _mediaType = [mediaType copy];
        _position = position;
    }
    return self;
}

- (NSArray *)devices {
    NSMutableArray *matched = [[NSMutableArray alloc] init];
    for (AVCaptureDevice *d in [AVCaptureDevice devices]) {
        if (_deviceTypes.count > 0 && (!d.deviceType || ![_deviceTypes containsObject:d.deviceType])) {
            continue;
        }
        if (_mediaType && ![d hasMediaType:_mediaType]) {
            continue;
        }
        if (_position != AVCaptureDevicePositionUnspecified && d.position != _position) {
            continue;
        }
        [matched addObject:d];
    }
    return [matched copy];
}

- (NSArray *)supportedMultiCamDeviceSets {
    return @[];
}

@end

@implementation NSValue (AVFoundationExtensions)

+ (NSValue *)valueWithCMTime:(CMTime)time {
    return [NSValue valueWithBytes:&time objCType:@encode(CMTime)];
}

- (CMTime)CMTimeValue {
    CMTime t = kCMTimeInvalid;
    [self getValue:&t];
    return t;
}

+ (NSValue *)valueWithCMTimeRange:(CMTimeRange)timeRange {
    return [NSValue valueWithBytes:&timeRange objCType:@encode(CMTimeRange)];
}

- (CMTimeRange)CMTimeRangeValue {
    CMTimeRange r = kCMTimeRangeInvalid;
    [self getValue:&r];
    return r;
}

+ (NSValue *)valueWithCMTimeMapping:(CMTimeMapping)timeMapping {
    return [NSValue valueWithBytes:&timeMapping objCType:@encode(CMTimeMapping)];
}

- (CMTimeMapping)CMTimeMappingValue {
    CMTimeMapping m = kCMTimeMappingInvalid;
    [self getValue:&m];
    return m;
}

@end
