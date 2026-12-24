/* SPDX-License-Identifier: MPL-2.0 */
/* AVAssetReader & AVAssetReaderTrackOutput backed by streaming libavformat,
 * VideoToolbox (video decode into IOSurface-backed CVPixelBuffers), and
 * libavcodec + libswresample (audio decode into PCM CMSampleBuffers). */

#import <AVFoundation/AVAssetReader.h>
#import <AVFoundation/AVAsset.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <VideoToolbox/VideoToolbox.h>

#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

NSString *const AVFormatIDKey = @"AVFormatIDKey";

@interface AVAssetReaderOutput ()
- (BOOL)_startWithURL:(NSURL *)url timeRange:(CMTimeRange)range error:(NSError **)outError;
- (void)_cancel;
- (BOOL)_isEOF;
@end

@implementation AVAssetReaderOutput {
    BOOL _alwaysCopiesSampleData;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _alwaysCopiesSampleData = YES;
    }
    return self;
}

- (AVMediaType)mediaType { return AVMediaTypeVideo; }
- (BOOL)alwaysCopiesSampleData { return _alwaysCopiesSampleData; }
- (void)setAlwaysCopiesSampleData:(BOOL)v { _alwaysCopiesSampleData = v; }
- (CMSampleBufferRef)copyNextSampleBuffer { return NULL; }
- (BOOL)_startWithURL:(NSURL *)url timeRange:(CMTimeRange)range error:(NSError **)outError {
    (void)url; (void)range; (void)outError;
    return NO;
}
- (void)_cancel {}
- (BOOL)_isEOF { return NO; }

@end

@implementation AVAssetReaderTrackOutput {
    AVAssetTrack *_track;
    NSDictionary *_outputSettings;
    pthread_mutex_t _lock;
    BOOL _started;
    BOOL _eof;
    BOOL _cancelled;

    AVFormatContext *_fmtCtx;
    int _streamIndex;
    AVPacket *_pkt;
    CMFormatDescriptionRef _trackFmtDesc;

    /* Video decode via VideoToolbox */
    VTDecompressionSessionRef _vtSession;
    CVPixelBufferRef _decodedQueue[16];
    CMTime _decodedPTS[16];
    CMTime _decodedDur[16];
    int _qHead;
    int _qCount;

    /* Audio decode via libavcodec + libswresample */
    AVCodecContext *_audCtx;
    AVFrame *_audFrame;
    SwrContext *_swr;
    AudioStreamBasicDescription _outASBD;
    CMAudioFormatDescriptionRef _outAudioFmtDesc;
}

+ (instancetype)assetReaderTrackOutputWithTrack:(AVAssetTrack *)track
                                 outputSettings:(NSDictionary *)outputSettings {
    return [[self alloc] initWithTrack:track outputSettings:outputSettings];
}

- (instancetype)initWithTrack:(AVAssetTrack *)track
               outputSettings:(NSDictionary *)outputSettings {
    self = [super init];
    if (self) {
        _track = track;
        _outputSettings = outputSettings ? [outputSettings copy] : nil;
        _streamIndex = -1;
        pthread_mutex_init(&_lock, NULL);
    }
    return self;
}

- (void)dealloc {
    [self _teardown];
    pthread_mutex_destroy(&_lock);
}

- (AVAssetTrack *)track { return _track; }
- (NSDictionary *)outputSettings { return _outputSettings; }
- (AVMediaType)mediaType { return _track ? _track.mediaType : AVMediaTypeVideo; }

- (void)_teardown {
    for (int i = 0; i < _qCount; i++) {
        int idx = (_qHead + i) % 16;
        if (_decodedQueue[idx]) {
            CVPixelBufferRelease(_decodedQueue[idx]);
            _decodedQueue[idx] = NULL;
        }
    }
    _qHead = 0;
    _qCount = 0;
    if (_vtSession) {
        VTDecompressionSessionInvalidate(_vtSession);
        CFRelease(_vtSession);
        _vtSession = NULL;
    }
    if (_swr) { swr_free(&_swr); }
    if (_audFrame) { av_frame_free(&_audFrame); }
    if (_audCtx) { avcodec_free_context(&_audCtx); }
    if (_outAudioFmtDesc) { CFRelease(_outAudioFmtDesc); _outAudioFmtDesc = NULL; }
    if (_trackFmtDesc) { CFRelease(_trackFmtDesc); _trackFmtDesc = NULL; }
    if (_pkt) { av_packet_free(&_pkt); }
    if (_fmtCtx) { avformat_close_input(&_fmtCtx); }
}

- (BOOL)_startWithURL:(NSURL *)url timeRange:(CMTimeRange)range error:(NSError **)outError {
    (void)range;
    if (!url || !url.path || !_track) {
        if (outError) {
            *outError = [NSError errorWithDomain:@"AVFoundationErrorDomain"
                                            code:-11800
                                        userInfo:@{ NSLocalizedDescriptionKey: @"Invalid asset URL or track" }];
        }
        return NO;
    }

    const char *cpath = [url.path fileSystemRepresentation];
    if (avformat_open_input(&_fmtCtx, cpath, NULL, NULL) < 0 ||
        avformat_find_stream_info(_fmtCtx, NULL) < 0) {
        [self _teardown];
        if (outError) {
            *outError = [NSError errorWithDomain:@"AVFoundationErrorDomain"
                                            code:-11828
                                        userInfo:@{ NSLocalizedDescriptionKey: @"Failed to open media container" }];
        }
        return NO;
    }

    int targetIdx = (int)_track.trackID - 1;
    if (targetIdx < 0 || targetIdx >= (int)_fmtCtx->nb_streams) {
        enum AVMediaType want = [_track.mediaType isEqualToString:AVMediaTypeVideo]
            ? AVMEDIA_TYPE_VIDEO : AVMEDIA_TYPE_AUDIO;
        targetIdx = av_find_best_stream(_fmtCtx, want, -1, -1, NULL, 0);
    }
    if (targetIdx < 0 || targetIdx >= (int)_fmtCtx->nb_streams) {
        [self _teardown];
        return NO;
    }
    _streamIndex = targetIdx;
    _pkt = av_packet_alloc();

    if (_track.formatDescriptions.count > 0) {
        _trackFmtDesc = (CMFormatDescriptionRef)CFRetain((__bridge CFTypeRef)_track.formatDescriptions[0]);
    }

    AVStream *st = _fmtCtx->streams[_streamIndex];
    if ([_track.mediaType isEqualToString:AVMediaTypeVideo]) {
        if (_outputSettings != nil && _trackFmtDesc != NULL) {
            NSMutableDictionary *dstAttrs = [NSMutableDictionary dictionary];
            id pf = _outputSettings[(__bridge NSString *)kCVPixelBufferPixelFormatTypeKey];
            dstAttrs[(__bridge NSString *)kCVPixelBufferPixelFormatTypeKey] =
                pf ?: @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange);
            dstAttrs[(__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey] = @{};
            OSStatus vtr = VTDecompressionSessionCreate(
                kCFAllocatorDefault, (CMVideoFormatDescriptionRef)_trackFmtDesc,
                NULL, (__bridge CFDictionaryRef)dstAttrs, NULL, &_vtSession);
            if (vtr != noErr) {
                [self _teardown];
                return NO;
            }
        }
    } else if ([_track.mediaType isEqualToString:AVMediaTypeAudio]) {
        if (_outputSettings != nil) {
            const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
            if (!codec) { [self _teardown]; return NO; }
            _audCtx = avcodec_alloc_context3(codec);
            if (!_audCtx || avcodec_parameters_to_context(_audCtx, st->codecpar) < 0 ||
                avcodec_open2(_audCtx, codec, NULL) < 0) {
                [self _teardown];
                return NO;
            }
            _audFrame = av_frame_alloc();

            int outRate = _audCtx->sample_rate > 0 ? _audCtx->sample_rate : 48000;
            int outCh = _audCtx->ch_layout.nb_channels > 0 ? _audCtx->ch_layout.nb_channels : 2;
            if (outCh > 2) outCh = 2;

            AVChannelLayout outLayout;
            av_channel_layout_default(&outLayout, outCh);
            if (swr_alloc_set_opts2(&_swr, &outLayout, AV_SAMPLE_FMT_S16, outRate,
                                    &_audCtx->ch_layout, _audCtx->sample_fmt, _audCtx->sample_rate,
                                    0, NULL) < 0 || swr_init(_swr) < 0) {
                av_channel_layout_uninit(&outLayout);
                [self _teardown];
                return NO;
            }
            av_channel_layout_uninit(&outLayout);

            memset(&_outASBD, 0, sizeof(_outASBD));
            _outASBD.mSampleRate = (double)outRate;
            _outASBD.mFormatID = kAudioFormatLinearPCM;
            _outASBD.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
            _outASBD.mBitsPerChannel = 16;
            _outASBD.mChannelsPerFrame = (UInt32)outCh;
            _outASBD.mFramesPerPacket = 1;
            _outASBD.mBytesPerFrame = (UInt32)(outCh * 2);
            _outASBD.mBytesPerPacket = _outASBD.mBytesPerFrame;
            CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &_outASBD, 0, NULL, 0, NULL, NULL, &_outAudioFmtDesc);
        }
    }

    _started = YES;
    _eof = NO;
    _cancelled = NO;
    return YES;
}

- (void)_cancel {
    pthread_mutex_lock(&_lock);
    _cancelled = YES;
    [self _teardown];
    pthread_mutex_unlock(&_lock);
}

- (BOOL)_isEOF {
    pthread_mutex_lock(&_lock);
    BOOL e = _eof;
    pthread_mutex_unlock(&_lock);
    return e;
}

static CMTime ar_avtime_to_cmtime(int64_t ts, AVRational tb) {
    if (ts == AV_NOPTS_VALUE || tb.den <= 0) return kCMTimeInvalid;
    double sec = (double)ts * (double)tb.num / (double)tb.den;
    return CMTimeMakeWithSeconds(sec, 60000);
}

- (CMSampleBufferRef)_popDecodedVideoLocked {
    if (_qCount <= 0) return NULL;
    int idx = _qHead;
    CVPixelBufferRef pb = _decodedQueue[idx];
    CMTime pts = _decodedPTS[idx];
    CMTime dur = _decodedDur[idx];
    _decodedQueue[idx] = NULL;
    _qHead = (_qHead + 1) % 16;
    _qCount--;

    CMVideoFormatDescriptionRef imgFmt = NULL;
    CMVideoFormatDescriptionCreateForImageBuffer(kCFAllocatorDefault, pb, &imgFmt);
    CMSampleTimingInfo timing = { dur, pts, pts };
    CMSampleBufferRef sb = NULL;
    CMSampleBufferCreateForImageBuffer(kCFAllocatorDefault, pb, true, NULL, NULL, imgFmt, &timing, &sb);
    if (imgFmt) CFRelease(imgFmt);
    CVPixelBufferRelease(pb);
    return sb;
}

- (CMSampleBufferRef)copyNextSampleBuffer {
    pthread_mutex_lock(&_lock);
    if (!_started || _cancelled || _eof || !_fmtCtx || !_pkt) {
        pthread_mutex_unlock(&_lock);
        return NULL;
    }

    AVStream *st = _fmtCtx->streams[_streamIndex];
    BOOL isVideo = [_track.mediaType isEqualToString:AVMediaTypeVideo];

    if (isVideo && _vtSession) {
        CMSampleBufferRef cached = [self _popDecodedVideoLocked];
        if (cached) {
            pthread_mutex_unlock(&_lock);
            return cached;
        }
    }

    while (1) {
        av_packet_unref(_pkt);
        int rr = av_read_frame(_fmtCtx, _pkt);
        if (rr < 0) {
            _eof = YES;
            pthread_mutex_unlock(&_lock);
            return NULL;
        }
        if (_pkt->stream_index != _streamIndex) continue;

        CMTime pts = ar_avtime_to_cmtime(_pkt->pts != AV_NOPTS_VALUE ? _pkt->pts : _pkt->dts, st->time_base);
        CMTime dur = (_pkt->duration > 0) ? ar_avtime_to_cmtime(_pkt->duration, st->time_base) : CMTimeMake(1, 30);

        if (isVideo && _vtSession) {
            CMBlockBufferRef bb = NULL;
            size_t len = (size_t)_pkt->size;
            if (len == 0) continue;
            if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, len,
                                                   kCFAllocatorDefault, NULL, 0, len, 0, &bb) != noErr || !bb) {
                continue;
            }
            CMBlockBufferReplaceDataBytes(_pkt->data, bb, 0, len);
            CMSampleTimingInfo timing = { dur, pts, pts };
            CMSampleBufferRef inSB = NULL;
            CMSampleBufferCreateReady(kCFAllocatorDefault, bb, _trackFmtDesc, 1, 1, &timing, 1, &len, &inSB);
            CFRelease(bb);
            if (!inSB) continue;

            VTDecompressionSessionDecodeFrameWithOutputHandler(
                _vtSession, inSB, 0, NULL,
                ^(OSStatus status, VTDecodeInfoFlags infoFlags, CVImageBufferRef imageBuffer,
                  CMTime presentationTimeStamp, CMTime presentationDuration) {
                    (void)infoFlags;
                    if (status == noErr && imageBuffer && self->_qCount < 16) {
                        int tail = (self->_qHead + self->_qCount) % 16;
                        self->_decodedQueue[tail] = CVPixelBufferRetain((CVPixelBufferRef)imageBuffer);
                        self->_decodedPTS[tail] = presentationTimeStamp;
                        self->_decodedDur[tail] = presentationDuration;
                        self->_qCount++;
                    }
                });
            CFRelease(inSB);

            CMSampleBufferRef outSB = [self _popDecodedVideoLocked];
            if (outSB) {
                pthread_mutex_unlock(&_lock);
                return outSB;
            }
        } else if (!isVideo && _audCtx && _swr) {
            if (avcodec_send_packet(_audCtx, _pkt) < 0) continue;
            if (avcodec_receive_frame(_audCtx, _audFrame) == 0) {
                int outCh = (int)_outASBD.mChannelsPerFrame;
                int maxOut = (int)av_rescale_rnd(
                    swr_get_delay(_swr, _audCtx->sample_rate) + _audFrame->nb_samples,
                    (int64_t)_outASBD.mSampleRate, _audCtx->sample_rate, AV_ROUND_UP);
                size_t outBytes = (size_t)maxOut * (size_t)outCh * 2;
                uint8_t *pcm = (uint8_t *)malloc(outBytes > 0 ? outBytes : 4);
                if (!pcm) { av_frame_unref(_audFrame); continue; }
                uint8_t *dstArr[1] = { pcm };
                int convSamples = swr_convert(_swr, dstArr, maxOut,
                                              (const uint8_t **)_audFrame->extended_data, _audFrame->nb_samples);
                av_frame_unref(_audFrame);
                if (convSamples > 0) {
                    size_t usedBytes = (size_t)convSamples * (size_t)outCh * 2;
                    CMBlockBufferRef bb = NULL;
                    if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, usedBytes,
                                                           kCFAllocatorDefault, NULL, 0, usedBytes, 0, &bb) == noErr && bb) {
                        CMBlockBufferReplaceDataBytes(pcm, bb, 0, usedBytes);
                        free(pcm);
                        CMSampleTimingInfo timing = {
                            CMTimeMake(convSamples, (int32_t)_outASBD.mSampleRate),
                            pts, pts
                        };
                        size_t sampleSize = _outASBD.mBytesPerFrame;
                        CMSampleBufferRef sb = NULL;
                        CMSampleBufferCreateReady(kCFAllocatorDefault, bb, _outAudioFmtDesc,
                                                  convSamples, 1, &timing, 1, &sampleSize, &sb);
                        CFRelease(bb);
                        if (sb) {
                            pthread_mutex_unlock(&_lock);
                            return sb;
                        }
                    } else {
                        free(pcm);
                    }
                } else {
                    free(pcm);
                }
            }
        } else {
            /* Passthrough compressed packet */
            size_t len = (size_t)_pkt->size;
            if (len == 0) continue;
            CMBlockBufferRef bb = NULL;
            if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, len,
                                                   kCFAllocatorDefault, NULL, 0, len, 0, &bb) == noErr && bb) {
                CMBlockBufferReplaceDataBytes(_pkt->data, bb, 0, len);
                CMSampleTimingInfo timing = { dur, pts, pts };
                CMSampleBufferRef sb = NULL;
                CMSampleBufferCreateReady(kCFAllocatorDefault, bb, _trackFmtDesc, 1, 1, &timing, 1, &len, &sb);
                CFRelease(bb);
                if (sb) {
                    pthread_mutex_unlock(&_lock);
                    return sb;
                }
            }
        }
    }
}

@end

@implementation AVAssetReader {
    AVAsset *_asset;
    AVAssetReaderStatus _status;
    NSError *_error;
    CMTimeRange _timeRange;
    NSMutableArray *_outputs;
}

+ (instancetype)assetReaderWithAsset:(AVAsset *)asset error:(NSError **)outError {
    return [[self alloc] initWithAsset:asset error:outError];
}

- (instancetype)initWithAsset:(AVAsset *)asset error:(NSError **)outError {
    self = [super init];
    if (!self) return nil;
    if (!asset || !asset.isReadable) {
        if (outError) {
            *outError = [NSError errorWithDomain:@"AVFoundationErrorDomain"
                                            code:-11800
                                        userInfo:@{ NSLocalizedDescriptionKey: @"Asset is not readable" }];
        }
        return nil;
    }
    _asset = asset;
    _status = AVAssetReaderStatusUnknown;
    _timeRange = CMTimeRangeMake(kCMTimeZero, kCMTimePositiveInfinity);
    _outputs = [[NSMutableArray alloc] init];
    return self;
}

- (AVAsset *)asset { return _asset; }
- (AVAssetReaderStatus)status {
    if (_status == AVAssetReaderStatusReading && _outputs.count > 0) {
        BOOL allEOF = YES;
        for (AVAssetReaderOutput *out in _outputs) {
            if (![out _isEOF]) {
                allEOF = NO;
                break;
            }
        }
        if (allEOF) {
            _status = AVAssetReaderStatusCompleted;
        }
    }
    return _status;
}
- (NSError *)error { return _error; }
- (CMTimeRange)timeRange { return _timeRange; }
- (void)setTimeRange:(CMTimeRange)timeRange { _timeRange = timeRange; }
- (NSArray *)outputs { return [_outputs copy]; }

- (BOOL)canAddOutput:(AVAssetReaderOutput *)output {
    if (!output || _status != AVAssetReaderStatusUnknown) return NO;
    return ![_outputs containsObject:output];
}

- (void)addOutput:(AVAssetReaderOutput *)output {
    if ([self canAddOutput:output]) {
        [_outputs addObject:output];
    }
}

- (BOOL)startReading {
    if (_status != AVAssetReaderStatusUnknown || _outputs.count == 0) return NO;
    NSURL *url = [_asset isKindOfClass:[AVURLAsset class]] ? ((AVURLAsset *)_asset).URL : nil;
    if (!url) {
        _status = AVAssetReaderStatusFailed;
        return NO;
    }
    for (AVAssetReaderOutput *out in _outputs) {
        NSError *err = nil;
        if (![out _startWithURL:url timeRange:_timeRange error:&err]) {
            _error = err;
            _status = AVAssetReaderStatusFailed;
            return NO;
        }
    }
    _status = AVAssetReaderStatusReading;
    return YES;
}

- (void)cancelReading {
    for (AVAssetReaderOutput *out in _outputs) {
        [out _cancel];
    }
    _status = AVAssetReaderStatusCancelled;
}

@end
