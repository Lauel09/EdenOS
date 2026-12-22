/* SPDX-License-Identifier: MPL-2.0 */
/* AVAssetWriter, AVAssetWriterInput, and AVAssetWriterInputPixelBufferAdaptor
 * backed by upstream FFmpeg (libavformat, libavcodec, libswscale, libavutil). */

#import <AVFoundation/AVAssetWriter.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/dict.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

AVFileType const AVFileTypeQuickTimeMovie = @"com.apple.quicktime-movie";
AVFileType const AVFileTypeMPEG4 = @"public.mpeg-4";

NSString *const AVVideoCompressionPropertiesKey = @"AVVideoCompressionPropertiesKey";
NSString *const AVVideoAverageBitRateKey = @"AverageBitRate";
NSString *const AVVideoProfileLevelKey = @"ProfileLevel";
NSString *const AVVideoProfileLevelH264BaselineAutoLevel = @"H264_Baseline_AutoLevel";
NSString *const AVVideoProfileLevelH264MainAutoLevel = @"H264_Main_AutoLevel";
NSString *const AVVideoProfileLevelH264HighAutoLevel = @"H264_High_AutoLevel";

static NSError *avw_make_error(NSInteger code, NSString *desc) {
    return [NSError errorWithDomain:AVFoundationErrorDomain
                               code:code
                           userInfo:@{NSLocalizedDescriptionKey : desc ?: @"Asset writer error"}];
}

static enum AVPixelFormat avw_cv_to_av_pixfmt(OSType cvFmt) {
    switch (cvFmt) {
        case kCVPixelFormatType_32BGRA:
            return AV_PIX_FMT_BGRA;
        case kCVPixelFormatType_32ARGB:
            return AV_PIX_FMT_ARGB;
        case kCVPixelFormatType_32RGBA:
            return AV_PIX_FMT_RGBA;
        case kCVPixelFormatType_32ABGR:
            return AV_PIX_FMT_ABGR;
        case 0x00000018: /* kCVPixelFormatType_24RGB */
            return AV_PIX_FMT_RGB24;
        case '24BG': /* kCVPixelFormatType_24BGR */
            return AV_PIX_FMT_BGR24;
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange:
        case kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
            return AV_PIX_FMT_NV12;
        case kCVPixelFormatType_420YpCbCr8Planar:
            return AV_PIX_FMT_YUV420P;
        default:
            return AV_PIX_FMT_NONE;
    }
}

static const char *avw_metadata_dict_key(AVMetadataItem *item) {
    if (!item) {
        return NULL;
    }
    AVMetadataKey ck = item.commonKey;
    if (ck) {
        if ([ck isEqualToString:AVMetadataCommonKeyTitle]) {
            return "title";
        }
        if ([ck isEqualToString:AVMetadataCommonKeyCreator]) {
            return "artist";
        }
        if ([ck isEqualToString:AVMetadataCommonKeyCreationDate]) {
            return "creation_time";
        }
        if ([ck isEqualToString:AVMetadataCommonKeySoftware]) {
            return "encoder";
        }
    }
    if ([item.key isKindOfClass:[NSString class]]) {
        return [(NSString *)item.key UTF8String];
    }
    return NULL;
}

@class AVAssetWriter;

@interface AVAssetWriter (Internal)
- (BOOL)_writePacket:(AVPacket *)pkt fromCodecTimeBase:(AVRational)codecTB stream:(AVStream *)st;
- (BOOL)_isSessionStarted;
- (CMTime)_sessionStartTime;
- (void)_failWithError:(NSError *)error;
@end

@interface AVAssetWriterInput ()
@property (nonatomic, weak) AVAssetWriter *_writer;
@property (nonatomic, weak) AVAssetWriterInputPixelBufferAdaptor *_adaptor;
- (BOOL)_configureStreamInFormatContext:(AVFormatContext *)fmtCtx
                              timeScale:(CMTimeScale)defaultScale
                                  error:(NSError **)outError;
- (BOOL)_encodePixelBuffer:(CVPixelBufferRef)pixelBuffer
      withPresentationTime:(CMTime)presentationTime;
- (BOOL)_flushEncoder;
- (void)_teardown;
- (void)_notifyReadyIfNeeded;
@end

@interface AVAssetWriterInputPixelBufferAdaptor ()
- (void)_preparePoolForInput:(AVAssetWriterInput *)input;
- (void)_releasePool;
@end

/* ========================================================================
 * AVAssetWriterInput
 * ======================================================================== */

@implementation AVAssetWriterInput {
    AVMediaType _mediaType;
    NSDictionary *_outputSettings;
    CMFormatDescriptionRef _sourceFormatHint;
    BOOL _expectsMediaDataInRealTime;
    CGAffineTransform _transform;
    CMTimeScale _mediaTimeScale;
    NSArray *_metadata;
    BOOL _marksOutputTrackAsEnabled;

    pthread_mutex_t _lock;
    BOOL _finished;
    dispatch_queue_t _requestQueue;
    void (^_requestBlock)(void);

    AVStream *_stream;
    AVCodecContext *_codecCtx;
    AVFrame *_frame;
    AVPacket *_pkt;
    struct SwsContext *_swsCtx;
    int _swsSrcW;
    int _swsSrcH;
    enum AVPixelFormat _swsSrcFmt;
    int64_t _lastPTS;
    BOOL _hasLastPTS;
}

+ (instancetype)assetWriterInputWithMediaType:(AVMediaType)mediaType
                               outputSettings:(NSDictionary *)outputSettings {
    return [[self alloc] initWithMediaType:mediaType outputSettings:outputSettings sourceFormatHint:NULL];
}

+ (instancetype)assetWriterInputWithMediaType:(AVMediaType)mediaType
                               outputSettings:(NSDictionary *)outputSettings
                             sourceFormatHint:(CMFormatDescriptionRef)sourceFormatHint {
    return [[self alloc] initWithMediaType:mediaType
                            outputSettings:outputSettings
                          sourceFormatHint:sourceFormatHint];
}

- (instancetype)initWithMediaType:(AVMediaType)mediaType
                   outputSettings:(NSDictionary *)outputSettings {
    return [self initWithMediaType:mediaType outputSettings:outputSettings sourceFormatHint:NULL];
}

- (instancetype)initWithMediaType:(AVMediaType)mediaType
                   outputSettings:(NSDictionary *)outputSettings
                 sourceFormatHint:(CMFormatDescriptionRef)sourceFormatHint {
    self = [super init];
    if (!self) {
        return nil;
    }
    _mediaType = [mediaType copy];
    _outputSettings = outputSettings ? [outputSettings copy] : nil;
    if (sourceFormatHint) {
        _sourceFormatHint = (CMFormatDescriptionRef)CFRetain(sourceFormatHint);
    }
    _transform = CGAffineTransformIdentity;
    _marksOutputTrackAsEnabled = YES;
    _metadata = @[];
    _swsSrcFmt = AV_PIX_FMT_NONE;
    pthread_mutex_init(&_lock, NULL);
    return self;
}

- (void)dealloc {
    [self _teardown];
    if (_sourceFormatHint) {
        CFRelease(_sourceFormatHint);
        _sourceFormatHint = NULL;
    }
    pthread_mutex_destroy(&_lock);
}

- (AVMediaType)mediaType {
    return _mediaType;
}

- (NSDictionary *)outputSettings {
    return _outputSettings;
}

- (CMFormatDescriptionRef)sourceFormatHint {
    return _sourceFormatHint;
}

- (BOOL)expectsMediaDataInRealTime {
    return _expectsMediaDataInRealTime;
}

- (void)setExpectsMediaDataInRealTime:(BOOL)v {
    _expectsMediaDataInRealTime = v;
}

- (CGAffineTransform)transform {
    return _transform;
}

- (void)setTransform:(CGAffineTransform)t {
    _transform = t;
}

- (CMTimeScale)mediaTimeScale {
    return _mediaTimeScale;
}

- (void)setMediaTimeScale:(CMTimeScale)ts {
    _mediaTimeScale = ts;
}

- (NSArray *)metadata {
    return _metadata;
}

- (void)setMetadata:(NSArray *)metadata {
    _metadata = metadata ? [metadata copy] : @[];
}

- (BOOL)marksOutputTrackAsEnabled {
    return _marksOutputTrackAsEnabled;
}

- (void)setMarksOutputTrackAsEnabled:(BOOL)enabled {
    _marksOutputTrackAsEnabled = enabled;
}

- (BOOL)isReadyForMoreMediaData {
    pthread_mutex_lock(&_lock);
    BOOL finished = _finished;
    pthread_mutex_unlock(&_lock);
    AVAssetWriter *w = self._writer;
    if (!w || finished) {
        return NO;
    }
    return w.status == AVAssetWriterStatusWriting;
}

- (void)requestMediaDataWhenReadyOnQueue:(dispatch_queue_t)queue usingBlock:(void (^)(void))block {
    if (!queue || !block) {
        @throw [NSException exceptionWithName:NSInvalidArgumentException
                                       reason:@"queue and block must not be nil"
                                     userInfo:nil];
    }
    pthread_mutex_lock(&_lock);
    _requestQueue = queue;
    _requestBlock = [block copy];
    pthread_mutex_unlock(&_lock);
    [self _notifyReadyIfNeeded];
}

- (void)_notifyReadyIfNeeded {
    pthread_mutex_lock(&_lock);
    dispatch_queue_t q = _requestQueue;
    void (^blk)(void) = _requestBlock;
    BOOL fin = _finished;
    pthread_mutex_unlock(&_lock);
    if (q && blk && !fin && self.isReadyForMoreMediaData) {
        dispatch_async(q, blk);
    }
}

- (void)markAsFinished {
    pthread_mutex_lock(&_lock);
    _finished = YES;
    _requestBlock = nil;
    _requestQueue = nil;
    pthread_mutex_unlock(&_lock);
}

- (BOOL)_configureStreamInFormatContext:(AVFormatContext *)fmtCtx
                              timeScale:(CMTimeScale)defaultScale
                                  error:(NSError **)outError {
    pthread_mutex_lock(&_lock);
    AVStream *st = avformat_new_stream(fmtCtx, NULL);
    if (!st) {
        pthread_mutex_unlock(&_lock);
        if (outError) {
            *outError = avw_make_error(-11800, @"Failed to allocate output stream");
        }
        return NO;
    }

    int scale = _mediaTimeScale > 0 ? (int)_mediaTimeScale : (defaultScale > 0 ? (int)defaultScale : 600);

    if ([_mediaType isEqualToString:AVMediaTypeVideo]) {
        int width = 640;
        int height = 480;
        NSNumber *wNum = _outputSettings[AVVideoWidthKey];
        NSNumber *hNum = _outputSettings[AVVideoHeightKey];
        if ([wNum isKindOfClass:[NSNumber class]] && wNum.intValue > 0) {
            width = wNum.intValue;
        }
        if ([hNum isKindOfClass:[NSNumber class]] && hNum.intValue > 0) {
            height = hNum.intValue;
        }
        /* Ensure even dimensions for YUV420P encoders (libopenh264 / mjpeg). */
        if (width < 2) {
            width = 2;
        }
        if (height < 2) {
            height = 2;
        }
        width &= ~1;
        height &= ~1;

        NSString *codecStr = _outputSettings[AVVideoCodecKey];
        const AVCodec *codec = NULL;
        BOOL wantJPEG = [codecStr isKindOfClass:[NSString class]] &&
                        [codecStr isEqualToString:AVVideoCodecTypeJPEG];
        if (wantJPEG) {
            codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
        } else {
            codec = avcodec_find_encoder_by_name("libopenh264");
            if (!codec) {
                codec = avcodec_find_encoder(AV_CODEC_ID_H264);
            }
            if (!codec) {
                codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
            }
        }
        if (!codec) {
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11829, @"No supported video encoder available");
            }
            return NO;
        }

        AVCodecContext *ctx = avcodec_alloc_context3(codec);
        if (!ctx) {
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11800, @"Failed to allocate video codec context");
            }
            return NO;
        }

        ctx->width = width;
        ctx->height = height;
        ctx->time_base = (AVRational){1, scale};
        ctx->framerate = (AVRational){30, 1};
        ctx->gop_size = 30;
        ctx->max_b_frames = 0;
        ctx->pix_fmt = (codec->id == AV_CODEC_ID_MJPEG) ? AV_PIX_FMT_YUVJ420P : AV_PIX_FMT_YUV420P;

        int64_t bitRate = 2000000;
        NSDictionary *comp = _outputSettings[AVVideoCompressionPropertiesKey];
        if ([comp isKindOfClass:[NSDictionary class]]) {
            NSNumber *br = comp[AVVideoAverageBitRateKey];
            if ([br isKindOfClass:[NSNumber class]] && br.longLongValue > 0) {
                bitRate = br.longLongValue;
            }
            NSString *prof = comp[AVVideoProfileLevelKey];
            if ([prof isKindOfClass:[NSString class]] && codec->id == AV_CODEC_ID_H264) {
                if ([prof isEqualToString:AVVideoProfileLevelH264BaselineAutoLevel]) {
                    av_opt_set(ctx->priv_data, "profile", "constrained_baseline", 0);
                } else if ([prof isEqualToString:AVVideoProfileLevelH264MainAutoLevel]) {
                    av_opt_set(ctx->priv_data, "profile", "main", 0);
                } else if ([prof isEqualToString:AVVideoProfileLevelH264HighAutoLevel]) {
                    av_opt_set(ctx->priv_data, "profile", "high", 0);
                }
            }
        }
        ctx->bit_rate = bitRate;

        if (fmtCtx->oformat && (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER)) {
            ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        }

        int openRet = avcodec_open2(ctx, codec, NULL);
        if (openRet < 0 && codec->id == AV_CODEC_ID_H264) {
            /* Retry with default profile if encoder rejected profile constraint. */
            avcodec_free_context(&ctx);
            ctx = avcodec_alloc_context3(codec);
            if (ctx) {
                ctx->width = width;
                ctx->height = height;
                ctx->time_base = (AVRational){1, scale};
                ctx->framerate = (AVRational){30, 1};
                ctx->gop_size = 30;
                ctx->max_b_frames = 0;
                ctx->pix_fmt = AV_PIX_FMT_YUV420P;
                ctx->bit_rate = bitRate;
                if (fmtCtx->oformat && (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER)) {
                    ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
                }
                openRet = avcodec_open2(ctx, codec, NULL);
            }
        }
        if (openRet < 0 || !ctx) {
            if (ctx) {
                avcodec_free_context(&ctx);
            }
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11829, @"Failed to open video encoder");
            }
            return NO;
        }

        if (avcodec_parameters_from_context(st->codecpar, ctx) < 0) {
            avcodec_free_context(&ctx);
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11800, @"Failed to copy video codec parameters");
            }
            return NO;
        }
        st->time_base = ctx->time_base;

        _frame = av_frame_alloc();
        if (!_frame) {
            avcodec_free_context(&ctx);
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11800, @"Failed to allocate video frame");
            }
            return NO;
        }
        _frame->format = ctx->pix_fmt;
        _frame->width = ctx->width;
        _frame->height = ctx->height;
        if (av_frame_get_buffer(_frame, 32) < 0) {
            av_frame_free(&_frame);
            avcodec_free_context(&ctx);
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11800, @"Failed to allocate video frame buffer");
            }
            return NO;
        }

        _pkt = av_packet_alloc();
        _codecCtx = ctx;
        _stream = st;
    } else if ([_mediaType isEqualToString:AVMediaTypeAudio]) {
        const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
        if (!codec) {
            codec = avcodec_find_encoder(AV_CODEC_ID_PCM_S16LE);
        }
        if (!codec) {
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11829, @"No supported audio encoder available");
            }
            return NO;
        }
        AVCodecContext *ctx = avcodec_alloc_context3(codec);
        if (!ctx) {
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11800, @"Failed to allocate audio codec context");
            }
            return NO;
        }
        ctx->sample_rate = 48000;
        av_channel_layout_default(&ctx->ch_layout, 2);
        ctx->sample_fmt = (codec->id == AV_CODEC_ID_AAC) ? AV_SAMPLE_FMT_FLTP : AV_SAMPLE_FMT_S16;
        ctx->bit_rate = 128000;
        ctx->time_base = (AVRational){1, ctx->sample_rate};
        if (fmtCtx->oformat && (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER)) {
            ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        }
        if (avcodec_open2(ctx, codec, NULL) < 0 ||
            avcodec_parameters_from_context(st->codecpar, ctx) < 0) {
            avcodec_free_context(&ctx);
            pthread_mutex_unlock(&_lock);
            if (outError) {
                *outError = avw_make_error(-11829, @"Failed to open audio encoder");
            }
            return NO;
        }
        st->time_base = ctx->time_base;
        _pkt = av_packet_alloc();
        _codecCtx = ctx;
        _stream = st;
    } else {
        pthread_mutex_unlock(&_lock);
        if (outError) {
            *outError = avw_make_error(-11829, @"Unsupported media type for asset writer");
        }
        return NO;
    }

    for (AVMetadataItem *m in _metadata) {
        const char *k = avw_metadata_dict_key(m);
        NSString *v = m.stringValue;
        if (k && v) {
            av_dict_set(&st->metadata, k, [v UTF8String], 0);
        }
    }

    _hasLastPTS = NO;
    _lastPTS = 0;
    pthread_mutex_unlock(&_lock);

    AVAssetWriterInputPixelBufferAdaptor *adaptor = self._adaptor;
    if (adaptor) {
        [adaptor _preparePoolForInput:self];
    }
    return YES;
}

- (BOOL)_drainPacketsLockedWithWriter:(AVAssetWriter *)writer {
    while (1) {
        int r = avcodec_receive_packet(_codecCtx, _pkt);
        if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) {
            return YES;
        }
        if (r < 0) {
            return NO;
        }
        BOOL ok = [writer _writePacket:_pkt fromCodecTimeBase:_codecCtx->time_base stream:_stream];
        av_packet_unref(_pkt);
        if (!ok) {
            return NO;
        }
    }
}

- (BOOL)_encodePixelBuffer:(CVPixelBufferRef)pixelBuffer
      withPresentationTime:(CMTime)presentationTime {
    AVAssetWriter *writer = self._writer;
    if (!writer || writer.status != AVAssetWriterStatusWriting || !pixelBuffer ||
        !CMTIME_IS_NUMERIC(presentationTime)) {
        return NO;
    }
    if (![writer _isSessionStarted]) {
        return NO;
    }

    pthread_mutex_lock(&_lock);
    if (_finished || !_codecCtx || !_frame || !_pkt || !_stream) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }

    OSType cvFmt = CVPixelBufferGetPixelFormatType(pixelBuffer);
    enum AVPixelFormat srcFmt = avw_cv_to_av_pixfmt(cvFmt);
    if (srcFmt == AV_PIX_FMT_NONE) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }

    int srcW = (int)CVPixelBufferGetWidth(pixelBuffer);
    int srcH = (int)CVPixelBufferGetHeight(pixelBuffer);
    if (srcW <= 0 || srcH <= 0) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }

    if (CVPixelBufferLockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }

    const uint8_t *srcData[4] = {NULL, NULL, NULL, NULL};
    int srcStride[4] = {0, 0, 0, 0};

    size_t planes = CVPixelBufferGetPlaneCount(pixelBuffer);
    if (planes > 0) {
        for (size_t i = 0; i < planes && i < 4; i++) {
            srcData[i] = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pixelBuffer, i);
            srcStride[i] = (int)CVPixelBufferGetBytesPerRowOfPlane(pixelBuffer, i);
        }
    } else {
        srcData[0] = (const uint8_t *)CVPixelBufferGetBaseAddress(pixelBuffer);
        srcStride[0] = (int)CVPixelBufferGetBytesPerRow(pixelBuffer);
    }

    if (!srcData[0]) {
        CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
        pthread_mutex_unlock(&_lock);
        return NO;
    }

    if (!_swsCtx || _swsSrcW != srcW || _swsSrcH != srcH || _swsSrcFmt != srcFmt) {
        _swsCtx = sws_getCachedContext(_swsCtx, srcW, srcH, srcFmt, _codecCtx->width,
                                       _codecCtx->height, _codecCtx->pix_fmt, SWS_BILINEAR, NULL,
                                       NULL, NULL);
        _swsSrcW = srcW;
        _swsSrcH = srcH;
        _swsSrcFmt = srcFmt;
    }

    if (!_swsCtx || av_frame_make_writable(_frame) < 0) {
        CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
        pthread_mutex_unlock(&_lock);
        return NO;
    }

    sws_scale(_swsCtx, srcData, srcStride, 0, srcH, _frame->data, _frame->linesize);
    CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);

    CMTime startT = [writer _sessionStartTime];
    CMTime relT = CMTIME_IS_NUMERIC(startT) ? CMTimeSubtract(presentationTime, startT) : presentationTime;
    double relSec = CMTimeGetSeconds(relT);
    if (relSec < 0.0) {
        relSec = 0.0;
    }
    int64_t pts = (int64_t)llround(relSec * (double)_codecCtx->time_base.den /
                                   (double)_codecCtx->time_base.num);
    if (_hasLastPTS && pts <= _lastPTS) {
        pts = _lastPTS + 1;
    }
    _lastPTS = pts;
    _hasLastPTS = YES;
    _frame->pts = pts;

    int sendRet = avcodec_send_frame(_codecCtx, _frame);
    BOOL ok = (sendRet >= 0) && [self _drainPacketsLockedWithWriter:writer];
    pthread_mutex_unlock(&_lock);
    if (!ok) {
        [writer _failWithError:avw_make_error(-11800, @"Video frame encoding failed")];
    }
    return ok;
}

- (BOOL)appendSampleBuffer:(CMSampleBufferRef)sampleBuffer {
    if (!sampleBuffer) {
        return NO;
    }
    CVImageBufferRef img = CMSampleBufferGetImageBuffer(sampleBuffer);
    if (img && [_mediaType isEqualToString:AVMediaTypeVideo]) {
        CMTime pts = CMSampleBufferGetPresentationTimeStamp(sampleBuffer);
        if (!CMTIME_IS_NUMERIC(pts)) {
            pts = kCMTimeZero;
        }
        return [self _encodePixelBuffer:(CVPixelBufferRef)img withPresentationTime:pts];
    }
    return NO;
}

- (BOOL)_flushEncoder {
    AVAssetWriter *writer = self._writer;
    pthread_mutex_lock(&_lock);
    BOOL ok = YES;
    if (_codecCtx && _pkt && _stream && writer) {
        int r = avcodec_send_frame(_codecCtx, NULL);
        if (r >= 0 || r == AVERROR_EOF) {
            ok = [self _drainPacketsLockedWithWriter:writer];
        } else {
            ok = NO;
        }
    }
    _finished = YES;
    pthread_mutex_unlock(&_lock);
    return ok;
}

- (void)_teardown {
    AVAssetWriterInputPixelBufferAdaptor *adaptor = self._adaptor;
    if (adaptor) {
        [adaptor _releasePool];
    }
    pthread_mutex_lock(&_lock);
    if (_swsCtx) {
        sws_freeContext(_swsCtx);
        _swsCtx = NULL;
    }
    if (_frame) {
        av_frame_free(&_frame);
    }
    if (_pkt) {
        av_packet_free(&_pkt);
    }
    if (_codecCtx) {
        avcodec_free_context(&_codecCtx);
    }
    _stream = NULL;
    _requestBlock = nil;
    _requestQueue = nil;
    pthread_mutex_unlock(&_lock);
}

@end

/* ========================================================================
 * AVAssetWriterInputPixelBufferAdaptor
 * ======================================================================== */

@implementation AVAssetWriterInputPixelBufferAdaptor {
    AVAssetWriterInput *_input;
    NSDictionary *_sourcePixelBufferAttributes;
    CVPixelBufferPoolRef _pixelBufferPool;
    pthread_mutex_t _lock;
}

+ (instancetype)assetWriterInputPixelBufferAdaptorWithAssetWriterInput:(AVAssetWriterInput *)input
                                           sourcePixelBufferAttributes:
                                               (NSDictionary *)
                                                   sourcePixelBufferAttributes {
    return [[self alloc] initWithAssetWriterInput:input
                      sourcePixelBufferAttributes:sourcePixelBufferAttributes];
}

- (instancetype)initWithAssetWriterInput:(AVAssetWriterInput *)input
             sourcePixelBufferAttributes:
                 (NSDictionary *)sourcePixelBufferAttributes {
    if (!input) {
        @throw [NSException exceptionWithName:NSInvalidArgumentException
                                       reason:@"assetWriterInput must not be nil"
                                     userInfo:nil];
    }
    self = [super init];
    if (!self) {
        return nil;
    }
    _input = input;
    _sourcePixelBufferAttributes =
        sourcePixelBufferAttributes ? [sourcePixelBufferAttributes copy] : nil;
    pthread_mutex_init(&_lock, NULL);
    input._adaptor = self;
    return self;
}

- (void)dealloc {
    [self _releasePool];
    pthread_mutex_destroy(&_lock);
}

- (AVAssetWriterInput *)assetWriterInput {
    return _input;
}

- (NSDictionary *)sourcePixelBufferAttributes {
    return _sourcePixelBufferAttributes;
}

- (CVPixelBufferPoolRef)pixelBufferPool {
    pthread_mutex_lock(&_lock);
    CVPixelBufferPoolRef p = _pixelBufferPool;
    pthread_mutex_unlock(&_lock);
    return p;
}

- (void)_preparePoolForInput:(AVAssetWriterInput *)input {
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    if (_sourcePixelBufferAttributes) {
        [attrs addEntriesFromDictionary:_sourcePixelBufferAttributes];
    }
    NSString *wKey = (__bridge NSString *)kCVPixelBufferWidthKey;
    NSString *hKey = (__bridge NSString *)kCVPixelBufferHeightKey;
    NSString *pfKey = (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey;
    if (!attrs[wKey]) {
        attrs[wKey] = input.outputSettings[AVVideoWidthKey] ?: @(640);
    }
    if (!attrs[hKey]) {
        attrs[hKey] = input.outputSettings[AVVideoHeightKey] ?: @(480);
    }
    if (!attrs[pfKey]) {
        attrs[pfKey] = @(kCVPixelFormatType_32BGRA);
    }

    CVPixelBufferPoolRef pool = NULL;
    if (CVPixelBufferPoolCreate(kCFAllocatorDefault, NULL, (__bridge CFDictionaryRef)attrs, &pool) ==
            kCVReturnSuccess &&
        pool) {
        pthread_mutex_lock(&_lock);
        if (_pixelBufferPool) {
            CVPixelBufferPoolRelease(_pixelBufferPool);
        }
        _pixelBufferPool = pool;
        pthread_mutex_unlock(&_lock);
    }
}

- (void)_releasePool {
    pthread_mutex_lock(&_lock);
    if (_pixelBufferPool) {
        CVPixelBufferPoolRelease(_pixelBufferPool);
        _pixelBufferPool = NULL;
    }
    pthread_mutex_unlock(&_lock);
}

- (BOOL)appendPixelBuffer:(CVPixelBufferRef)pixelBuffer
     withPresentationTime:(CMTime)presentationTime {
    return [_input _encodePixelBuffer:pixelBuffer withPresentationTime:presentationTime];
}

@end

/* ========================================================================
 * AVAssetWriter
 * ======================================================================== */

@implementation AVAssetWriter {
    NSURL *_outputURL;
    AVFileType _outputFileType;
    AVAssetWriterStatus _status;
    NSError *_error;
    NSArray *_metadata;
    BOOL _shouldOptimizeForNetworkUse;
    CMTime _movieFragmentInterval;
    CMTimeScale _movieTimeScale;
    NSMutableArray *_inputs;

    pthread_mutex_t _lock;
    AVFormatContext *_fmtCtx;
    BOOL _headerWritten;
    BOOL _sessionStarted;
    CMTime _sessionStartTime;
    CMTime _sessionEndTime;
}

+ (instancetype)assetWriterWithURL:(NSURL *)outputURL
                          fileType:(AVFileType)outputFileType
                             error:(NSError **)outError {
    return [[self alloc] initWithURL:outputURL fileType:outputFileType error:outError];
}

- (instancetype)initWithURL:(NSURL *)outputURL
                   fileType:(AVFileType)outputFileType
                      error:(NSError **)outError {
    self = [super init];
    if (!self) {
        return nil;
    }
    if (!outputURL || !outputURL.isFileURL || outputURL.path.length == 0) {
        if (outError) {
            *outError = avw_make_error(-11800, @"Invalid output URL for AVAssetWriter");
        }
        return nil;
    }
    if (!outputFileType || outputFileType.length == 0) {
        if (outError) {
            *outError = avw_make_error(-11829, @"Invalid output file type for AVAssetWriter");
        }
        return nil;
    }
    _outputURL = [outputURL copy];
    _outputFileType = [outputFileType copy];
    _status = AVAssetWriterStatusUnknown;
    _metadata = @[];
    _movieFragmentInterval = kCMTimeInvalid;
    _movieTimeScale = 0;
    _inputs = [[NSMutableArray alloc] init];
    _sessionStartTime = kCMTimeInvalid;
    _sessionEndTime = kCMTimeInvalid;
    pthread_mutex_init(&_lock, NULL);
    return self;
}

- (void)dealloc {
    [self _teardownAll];
    pthread_mutex_destroy(&_lock);
}

- (NSURL *)outputURL {
    return _outputURL;
}

- (AVFileType)outputFileType {
    return _outputFileType;
}

- (NSArray *)availableMediaTypes {
    return @[AVMediaTypeVideo, AVMediaTypeAudio];
}

- (AVAssetWriterStatus)status {
    pthread_mutex_lock(&_lock);
    AVAssetWriterStatus s = _status;
    pthread_mutex_unlock(&_lock);
    return s;
}

- (NSError *)error {
    pthread_mutex_lock(&_lock);
    NSError *e = _error;
    pthread_mutex_unlock(&_lock);
    return e;
}

- (NSArray *)metadata {
    return _metadata;
}

- (void)setMetadata:(NSArray *)metadata {
    _metadata = metadata ? [metadata copy] : @[];
}

- (BOOL)shouldOptimizeForNetworkUse {
    return _shouldOptimizeForNetworkUse;
}

- (void)setShouldOptimizeForNetworkUse:(BOOL)v {
    _shouldOptimizeForNetworkUse = v;
}

- (CMTime)movieFragmentInterval {
    return _movieFragmentInterval;
}

- (void)setMovieFragmentInterval:(CMTime)t {
    _movieFragmentInterval = t;
}

- (CMTimeScale)movieTimeScale {
    return _movieTimeScale;
}

- (void)setMovieTimeScale:(CMTimeScale)ts {
    _movieTimeScale = ts;
}

- (NSArray *)inputs {
    pthread_mutex_lock(&_lock);
    NSArray *copy = [_inputs copy];
    pthread_mutex_unlock(&_lock);
    return copy;
}

- (BOOL)canApplyOutputSettings:(NSDictionary *)outputSettings
                  forMediaType:(AVMediaType)mediaType {
    if (!mediaType) {
        return NO;
    }
    if (![mediaType isEqualToString:AVMediaTypeVideo] &&
        ![mediaType isEqualToString:AVMediaTypeAudio]) {
        return NO;
    }
    if (!outputSettings) {
        return YES;
    }
    if ([mediaType isEqualToString:AVMediaTypeVideo]) {
        NSNumber *w = outputSettings[AVVideoWidthKey];
        NSNumber *h = outputSettings[AVVideoHeightKey];
        if ((w && w.intValue <= 0) || (h && h.intValue <= 0)) {
            return NO;
        }
    }
    return YES;
}

- (BOOL)canAddInput:(AVAssetWriterInput *)input {
    if (!input) {
        return NO;
    }
    pthread_mutex_lock(&_lock);
    BOOL ok = (_status == AVAssetWriterStatusUnknown) && ![_inputs containsObject:input] &&
              (input._writer == nil);
    pthread_mutex_unlock(&_lock);
    return ok;
}

- (void)addInput:(AVAssetWriterInput *)input {
    if (!input) {
        @throw [NSException exceptionWithName:NSInvalidArgumentException
                                       reason:@"Cannot add nil AVAssetWriterInput"
                                     userInfo:nil];
    }
    pthread_mutex_lock(&_lock);
    if (_status != AVAssetWriterStatusUnknown) {
        pthread_mutex_unlock(&_lock);
        @throw [NSException exceptionWithName:NSInternalInconsistencyException
                                       reason:@"Cannot add input after writing has started"
                                     userInfo:nil];
    }
    if (![_inputs containsObject:input]) {
        input._writer = self;
        [_inputs addObject:input];
    }
    pthread_mutex_unlock(&_lock);
}

- (void)_teardownAll {
    NSArray *inputsCopy = nil;
    pthread_mutex_lock(&_lock);
    inputsCopy = [_inputs copy];
    pthread_mutex_unlock(&_lock);

    for (AVAssetWriterInput *inp in inputsCopy) {
        [inp _teardown];
    }

    pthread_mutex_lock(&_lock);
    if (_fmtCtx) {
        if (_fmtCtx->pb) {
            avio_closep(&_fmtCtx->pb);
        }
        avformat_free_context(_fmtCtx);
        _fmtCtx = NULL;
    }
    _headerWritten = NO;
    pthread_mutex_unlock(&_lock);
}

- (void)_failWithError:(NSError *)error {
    pthread_mutex_lock(&_lock);
    if (_status == AVAssetWriterStatusWriting || _status == AVAssetWriterStatusUnknown) {
        _error = error;
        _status = AVAssetWriterStatusFailed;
    }
    pthread_mutex_unlock(&_lock);
}

- (BOOL)_isSessionStarted {
    pthread_mutex_lock(&_lock);
    BOOL started = _sessionStarted;
    pthread_mutex_unlock(&_lock);
    return started;
}

- (CMTime)_sessionStartTime {
    pthread_mutex_lock(&_lock);
    CMTime t = _sessionStartTime;
    pthread_mutex_unlock(&_lock);
    return t;
}

- (BOOL)_writePacket:(AVPacket *)pkt fromCodecTimeBase:(AVRational)codecTB stream:(AVStream *)st {
    pthread_mutex_lock(&_lock);
    if (!_fmtCtx || !_headerWritten || _status != AVAssetWriterStatusWriting) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }
    av_packet_rescale_ts(pkt, codecTB, st->time_base);
    pkt->stream_index = st->index;
    int r = av_interleaved_write_frame(_fmtCtx, pkt);
    pthread_mutex_unlock(&_lock);
    return r >= 0;
}

- (BOOL)startWriting {
    pthread_mutex_lock(&_lock);
    if (_status != AVAssetWriterStatusUnknown) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }
    NSArray *inputsCopy = [_inputs copy];
    pthread_mutex_unlock(&_lock);

    if (inputsCopy.count == 0) {
        [self _failWithError:avw_make_error(-11800, @"Cannot start writing without inputs")];
        return NO;
    }

    const char *cpath = [_outputURL.path fileSystemRepresentation];
    if (!cpath || cpath[0] == '\0') {
        [self _failWithError:avw_make_error(-11800, @"Invalid output path")];
        return NO;
    }
    if (access(cpath, F_OK) == 0) {
        [self _failWithError:avw_make_error(-11823, @"Output file already exists")];
        return NO;
    }

    AVFormatContext *fmtCtx = NULL;
    if ([_outputFileType isEqualToString:AVFileTypeQuickTimeMovie]) {
        if (avformat_alloc_output_context2(&fmtCtx, NULL, "mov", cpath) < 0 || !fmtCtx) {
            avformat_alloc_output_context2(&fmtCtx, NULL, "mp4", cpath);
        }
    } else if ([_outputFileType isEqualToString:AVFileTypeMPEG4]) {
        avformat_alloc_output_context2(&fmtCtx, NULL, "mp4", cpath);
    } else {
        if (avformat_alloc_output_context2(&fmtCtx, NULL, NULL, cpath) < 0 || !fmtCtx) {
            avformat_alloc_output_context2(&fmtCtx, NULL, "mp4", cpath);
        }
    }
    if (!fmtCtx) {
        [self _failWithError:avw_make_error(-11829, @"Failed to allocate FFmpeg output context")];
        return NO;
    }

    for (AVMetadataItem *m in _metadata) {
        const char *k = avw_metadata_dict_key(m);
        NSString *v = m.stringValue;
        if (k && v) {
            av_dict_set(&fmtCtx->metadata, k, [v UTF8String], 0);
        }
    }

    for (AVAssetWriterInput *inp in inputsCopy) {
        NSError *err = nil;
        if (![inp _configureStreamInFormatContext:fmtCtx timeScale:_movieTimeScale error:&err]) {
            avformat_free_context(fmtCtx);
            [self _teardownAll];
            [self _failWithError:err ?: avw_make_error(-11800, @"Failed to configure input")];
            return NO;
        }
    }

    if (!(fmtCtx->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&fmtCtx->pb, cpath, AVIO_FLAG_WRITE) < 0) {
            avformat_free_context(fmtCtx);
            [self _teardownAll];
            [self _failWithError:avw_make_error(-11800, @"Failed to open output file for writing")];
            return NO;
        }
    }

    AVDictionary *muxOpts = NULL;
    if (_shouldOptimizeForNetworkUse) {
        av_dict_set(&muxOpts, "movflags", "faststart", 0);
    }
    int hdrRet = avformat_write_header(fmtCtx, &muxOpts);
    av_dict_free(&muxOpts);
    if (hdrRet < 0) {
        if (fmtCtx->pb) {
            avio_closep(&fmtCtx->pb);
        }
        avformat_free_context(fmtCtx);
        unlink(cpath);
        [self _teardownAll];
        [self _failWithError:avw_make_error(-11800, @"Failed to write media container header")];
        return NO;
    }

    pthread_mutex_lock(&_lock);
    _fmtCtx = fmtCtx;
    _headerWritten = YES;
    _status = AVAssetWriterStatusWriting;
    pthread_mutex_unlock(&_lock);

    for (AVAssetWriterInput *inp in inputsCopy) {
        [inp _notifyReadyIfNeeded];
    }
    return YES;
}

- (void)startSessionAtSourceTime:(CMTime)startTime {
    pthread_mutex_lock(&_lock);
    if (_status == AVAssetWriterStatusWriting) {
        _sessionStartTime = startTime;
        _sessionStarted = YES;
    }
    pthread_mutex_unlock(&_lock);
}

- (void)endSessionAtSourceTime:(CMTime)endTime {
    pthread_mutex_lock(&_lock);
    if (_status == AVAssetWriterStatusWriting) {
        _sessionEndTime = endTime;
    }
    pthread_mutex_unlock(&_lock);
}

- (void)cancelWriting {
    pthread_mutex_lock(&_lock);
    if (_status == AVAssetWriterStatusCompleted || _status == AVAssetWriterStatusFailed ||
        _status == AVAssetWriterStatusCancelled) {
        pthread_mutex_unlock(&_lock);
        return;
    }
    BOOL hadFile = _headerWritten;
    _status = AVAssetWriterStatusCancelled;
    pthread_mutex_unlock(&_lock);

    [self _teardownAll];
    if (hadFile && _outputURL.path.length > 0) {
        unlink([_outputURL.path fileSystemRepresentation]);
    }
}

- (BOOL)_finishWritingSync {
    pthread_mutex_lock(&_lock);
    if (_status != AVAssetWriterStatusWriting) {
        BOOL ok = (_status == AVAssetWriterStatusCompleted);
        pthread_mutex_unlock(&_lock);
        return ok;
    }
    NSArray *inputsCopy = [_inputs copy];
    pthread_mutex_unlock(&_lock);

    BOOL flushOk = YES;
    for (AVAssetWriterInput *inp in inputsCopy) {
        if (![inp _flushEncoder]) {
            flushOk = NO;
        }
    }

    pthread_mutex_lock(&_lock);
    int trailerRet = -1;
    if (_fmtCtx && _headerWritten) {
        trailerRet = av_write_trailer(_fmtCtx);
    }
    pthread_mutex_unlock(&_lock);

    [self _teardownAll];

    pthread_mutex_lock(&_lock);
    if (flushOk && trailerRet >= 0 && _status == AVAssetWriterStatusWriting) {
        _status = AVAssetWriterStatusCompleted;
    } else if (_status == AVAssetWriterStatusWriting) {
        _error = avw_make_error(-11800, @"Failed to finalize media container");
        _status = AVAssetWriterStatusFailed;
    }
    BOOL done = (_status == AVAssetWriterStatusCompleted);
    pthread_mutex_unlock(&_lock);
    return done;
}

- (BOOL)finishWriting {
    return [self _finishWritingSync];
}

- (void)finishWritingWithCompletionHandler:(void (^)(void))handler {
    void (^cb)(void) = [handler copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        [self _finishWritingSync];
        if (cb) {
            cb();
        }
    });
}

@end
