/* SPDX-License-Identifier: MPL-2.0 */
#import <AVFoundation/AVAudioSettings.h>
#import <AVFoundation/AVAudioFormat.h>

NSString *const AVSampleRateKey             = @"AVSampleRateKey";
NSString *const AVNumberOfChannelsKey       = @"AVNumberOfChannelsKey";
NSString *const AVLinearPCMBitDepthKey      = @"AVLinearPCMBitDepthKey";
NSString *const AVLinearPCMIsBigEndianKey   = @"AVLinearPCMIsBigEndianKey";
NSString *const AVLinearPCMIsFloatKey       = @"AVLinearPCMIsFloatKey";
NSString *const AVLinearPCMIsNonInterleaved = @"AVLinearPCMIsNonInterleaved";
#import <AVFoundation/AVAudioBuffer.h>
#import <AVFoundation/AVAudioFile.h>
#import <AVFoundation/AVAudioPlayer.h>
#import <AVFoundation/AVAudioEngine.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudio/CoreAudio.h>
#include <mach/mach_time.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static NSError *av_make_error(OSStatus st, NSString *desc) {
    return [NSError errorWithDomain:NSOSStatusErrorDomain
                               code:(NSInteger)st
                           userInfo:desc ? @{ NSLocalizedDescriptionKey: desc } : nil];
}

static double __attribute__((unused)) av_monotonic_seconds(void) {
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

/* ---- Lightweight AIFF PCM fallback reader (when ExtAudioFile doesn't parse AIFF) ---- */

static uint16_t rd_be16(const uint8_t *p) { return ((uint16_t)p[0] << 8) | p[1]; }
static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static double rd_ext80(const uint8_t *p) {
    int sign = (p[0] & 0x80) ? -1 : 1;
    int exp = ((p[0] & 0x7F) << 8) | p[1];
    uint64_t mant = 0;
    for (int i = 2; i < 10; i++) mant = (mant << 8) | p[i];
    if (exp == 0 && mant == 0) return 0.0;
    double v = ldexp((double)mant, exp - 16383 - 63);
    return sign * v;
}

typedef struct {
    bool     valid;
    uint16_t channels;
    uint32_t num_frames;
    uint16_t sample_bits;
    double   sample_rate;
    size_t   data_offset;
    size_t   data_size;
} AVAiffInfo;

static bool av_parse_aiff(NSData *data, AVAiffInfo *out) {
    memset(out, 0, sizeof(*out));
    if (!data || data.length < 12) return false;
    const uint8_t *b = (const uint8_t *)data.bytes;
    size_t len = data.length;
    if (memcmp(b, "FORM", 4) != 0 || memcmp(b + 8, "AIFF", 4) != 0) return false;

    bool got_comm = false, got_ssnd = false;
    size_t pos = 12;
    while (pos + 8 <= len) {
        uint32_t csz = rd_be32(b + pos + 4);
        size_t cdata = pos + 8;
        if (cdata + csz > len) break;
        if (memcmp(b + pos, "COMM", 4) == 0 && csz >= 18) {
            out->channels    = rd_be16(b + cdata);
            out->num_frames  = rd_be32(b + cdata + 2);
            out->sample_bits = rd_be16(b + cdata + 6);
            out->sample_rate = rd_ext80(b + cdata + 8);
            got_comm = (out->channels > 0 && out->sample_rate > 0 &&
                        (out->sample_bits == 16 || out->sample_bits == 24 || out->sample_bits == 32));
        } else if (memcmp(b + pos, "SSND", 4) == 0 && csz >= 8) {
            uint32_t ssnd_off = rd_be32(b + cdata);
            out->data_offset = cdata + 8 + ssnd_off;
            out->data_size   = (csz >= 8 + ssnd_off) ? (csz - 8 - ssnd_off) : 0;
            got_ssnd = (out->data_offset <= len);
        }
        pos = cdata + csz + (csz & 1);
    }
    out->valid = got_comm && got_ssnd;
    return out->valid;
}

/* ========================================================================
 * AVAudioFormat
 * ======================================================================== */

@implementation AVAudioFormat {
    AudioStreamBasicDescription _asbd;
    AVAudioCommonFormat _commonFormat;
}

static AudioStreamBasicDescription av_make_asbd(AVAudioCommonFormat fmt, double sr, AVAudioChannelCount ch, BOOL interleaved) {
    AudioStreamBasicDescription d;
    memset(&d, 0, sizeof(d));
    d.mSampleRate = sr;
    d.mFormatID = kAudioFormatLinearPCM;
    d.mChannelsPerFrame = ch;
    d.mFramesPerPacket = 1;

    uint32_t bytes_per_sample = 4;
    uint32_t flags = kAudioFormatFlagIsPacked;
    switch (fmt) {
        case AVAudioPCMFormatFloat64:
            bytes_per_sample = 8;
            flags |= kAudioFormatFlagIsFloat;
            break;
        case AVAudioPCMFormatInt16:
            bytes_per_sample = 2;
            flags |= kAudioFormatFlagIsSignedInteger;
            break;
        case AVAudioPCMFormatInt32:
            bytes_per_sample = 4;
            flags |= kAudioFormatFlagIsSignedInteger;
            break;
        case AVAudioPCMFormatFloat32:
        default:
            bytes_per_sample = 4;
            flags |= kAudioFormatFlagIsFloat;
            break;
    }
    if (!interleaved) {
        flags |= kAudioFormatFlagIsNonInterleaved;
        d.mBytesPerFrame = bytes_per_sample;
        d.mBytesPerPacket = bytes_per_sample;
    } else {
        d.mBytesPerFrame = bytes_per_sample * ch;
        d.mBytesPerPacket = bytes_per_sample * ch;
    }
    d.mBitsPerChannel = bytes_per_sample * 8;
    d.mFormatFlags = flags;
    return d;
}

static AVAudioCommonFormat av_detect_common_format(const AudioStreamBasicDescription *asbd) {
    if (!asbd || asbd->mFormatID != kAudioFormatLinearPCM) return AVAudioOtherFormat;
    if (asbd->mFormatFlags & kAudioFormatFlagIsFloat) {
        if (asbd->mBitsPerChannel == 32) return AVAudioPCMFormatFloat32;
        if (asbd->mBitsPerChannel == 64) return AVAudioPCMFormatFloat64;
    } else if (asbd->mFormatFlags & kAudioFormatFlagIsSignedInteger) {
        if (asbd->mBitsPerChannel == 16) return AVAudioPCMFormatInt16;
        if (asbd->mBitsPerChannel == 32) return AVAudioPCMFormatInt32;
    }
    return AVAudioOtherFormat;
}

- (instancetype)initWithStreamDescription:(const AudioStreamBasicDescription *)asbd {
    if (!asbd) return nil;
    self = [super init];
    if (self) {
        _asbd = *asbd;
        _commonFormat = av_detect_common_format(asbd);
    }
    return self;
}

- (instancetype)initStandardFormatWithSampleRate:(double)sampleRate channels:(AVAudioChannelCount)channels {
    return [self initWithCommonFormat:AVAudioPCMFormatFloat32
                           sampleRate:sampleRate
                             channels:channels
                          interleaved:NO];
}

- (instancetype)initWithCommonFormat:(AVAudioCommonFormat)format
                          sampleRate:(double)sampleRate
                            channels:(AVAudioChannelCount)channels
                         interleaved:(BOOL)interleaved {
    if (sampleRate <= 0.0 || channels == 0) return nil;
    AudioStreamBasicDescription d = av_make_asbd(format, sampleRate, channels, interleaved);
    self = [super init];
    if (self) {
        _asbd = d;
        _commonFormat = format;
    }
    return self;
}

- (BOOL)isStandard {
    return (_commonFormat == AVAudioPCMFormatFloat32) && !self.isInterleaved;
}

- (AVAudioCommonFormat)commonFormat { return _commonFormat; }
- (AVAudioChannelCount)channelCount { return _asbd.mChannelsPerFrame; }
- (double)sampleRate { return _asbd.mSampleRate; }
- (BOOL)isInterleaved { return (_asbd.mFormatFlags & kAudioFormatFlagIsNonInterleaved) == 0; }
- (const AudioStreamBasicDescription *)streamDescription { return &_asbd; }

- (NSDictionary *)settings {
    return @{
        AVFormatIDKey: @(_asbd.mFormatID),
        AVSampleRateKey: @(_asbd.mSampleRate),
        AVNumberOfChannelsKey: @(_asbd.mChannelsPerFrame),
        AVLinearPCMBitDepthKey: @(_asbd.mBitsPerChannel),
        AVLinearPCMIsBigEndianKey: @((_asbd.mFormatFlags & kAudioFormatFlagIsBigEndian) != 0),
        AVLinearPCMIsFloatKey: @((_asbd.mFormatFlags & kAudioFormatFlagIsFloat) != 0),
        AVLinearPCMIsNonInterleaved: @((_asbd.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0),
    };
}

- (BOOL)isEqual:(id)object {
    if (object == self) return YES;
    if (![object isKindOfClass:[AVAudioFormat class]]) return NO;
    AVAudioFormat *other = (AVAudioFormat *)object;
    return memcmp(&_asbd, other.streamDescription, sizeof(_asbd)) == 0;
}

@end

/* ========================================================================
 * AVAudioBuffer & AVAudioPCMBuffer
 * ======================================================================== */

@implementation AVAudioBuffer {
@protected
    AVAudioFormat *_format;
    AudioBufferList *_abl;
    void *_backing;
    uint32_t _numBuffers;
}

- (AVAudioFormat *)format { return _format; }
- (const AudioBufferList *)audioBufferList { return _abl; }
- (AudioBufferList *)mutableAudioBufferList { return _abl; }

- (void)dealloc {
    free(_backing);
    free(_abl);
}

@end

@implementation AVAudioPCMBuffer {
    AVAudioFrameCount _frameCapacity;
    AVAudioFrameCount _frameLength;
    void **_channelPtrs;
}

- (instancetype)initWithPCMFormat:(AVAudioFormat *)format frameCapacity:(AVAudioFrameCount)frameCapacity {
    if (!format) return nil;
    self = [super init];
    if (!self) return nil;

    _format = format;
    _frameCapacity = frameCapacity;
    _frameLength = 0;

    const AudioStreamBasicDescription *asbd = format.streamDescription;
    uint32_t ch = asbd->mChannelsPerFrame ? asbd->mChannelsPerFrame : 1;
    BOOL nonInter = (asbd->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    _numBuffers = nonInter ? ch : 1;

    size_t abl_size = offsetof(AudioBufferList, mBuffers) + sizeof(AudioBuffer) * _numBuffers;
    _abl = (AudioBufferList *)calloc(1, abl_size);
    if (!_abl) return nil;
    _abl->mNumberBuffers = _numBuffers;

    size_t bytes_per_buf = (size_t)frameCapacity * (size_t)asbd->mBytesPerFrame;
    size_t total_bytes = bytes_per_buf * _numBuffers;
    _backing = calloc(1, total_bytes ? total_bytes : 16);
    if (!_backing) return nil;

    _channelPtrs = (void **)calloc(_numBuffers, sizeof(void *));
    if (!_channelPtrs) return nil;

    uint8_t *base = (uint8_t *)_backing;
    for (uint32_t i = 0; i < _numBuffers; i++) {
        uint8_t *ptr = base + i * bytes_per_buf;
        _abl->mBuffers[i].mNumberChannels = nonInter ? 1 : ch;
        _abl->mBuffers[i].mDataByteSize = (uint32_t)bytes_per_buf;
        _abl->mBuffers[i].mData = ptr;
        _channelPtrs[i] = ptr;
    }
    return self;
}

- (void)dealloc {
    free(_channelPtrs);
}

- (AVAudioFrameCount)frameCapacity { return _frameCapacity; }

- (AVAudioFrameCount)frameLength { return _frameLength; }

- (void)setFrameLength:(AVAudioFrameCount)frameLength {
    if (frameLength > _frameCapacity) frameLength = _frameCapacity;
    _frameLength = frameLength;
    const AudioStreamBasicDescription *asbd = _format.streamDescription;
    uint32_t byte_len = frameLength * asbd->mBytesPerFrame;
    for (uint32_t i = 0; i < _numBuffers; i++) {
        _abl->mBuffers[i].mDataByteSize = byte_len;
    }
}

- (NSUInteger)stride {
    return _format.isInterleaved ? (NSUInteger)_format.channelCount : 1;
}

- (float * const *)floatChannelData {
    if (_format.commonFormat != AVAudioPCMFormatFloat32) return NULL;
    return (float * const *)_channelPtrs;
}

- (int16_t * const *)int16ChannelData {
    if (_format.commonFormat != AVAudioPCMFormatInt16) return NULL;
    return (int16_t * const *)_channelPtrs;
}

- (int32_t * const *)int32ChannelData {
    if (_format.commonFormat != AVAudioPCMFormatInt32) return NULL;
    return (int32_t * const *)_channelPtrs;
}

@end

/* ========================================================================
 * AVAudioFile
 * ======================================================================== */

@implementation AVAudioFile {
    NSURL *_url;
    AVAudioFormat *_fileFormat;
    AVAudioFormat *_processingFormat;
    AVAudioFramePosition _length;
    AVAudioFramePosition _framePosition;
    ExtAudioFileRef _extFile;
    /* Fallback AIFF backing */
    NSData *_aiffData;
    AVAiffInfo _aiff;
}

- (instancetype)initForReading:(NSURL *)fileURL error:(NSError **)outError {
    return [self initForReading:fileURL
                   commonFormat:AVAudioPCMFormatFloat32
                    interleaved:NO
                          error:outError];
}

- (instancetype)initForReading:(NSURL *)fileURL
                  commonFormat:(AVAudioCommonFormat)format
                   interleaved:(BOOL)interleaved
                         error:(NSError **)outError {
    if (!fileURL) {
        if (outError) *outError = av_make_error(kAudioFileFileNotFoundError, @"Nil file URL");
        return nil;
    }
    self = [super init];
    if (!self) return nil;

    _url = [fileURL copy];
    _framePosition = 0;

    OSStatus st = kAudioFileFileNotFoundError;
    NSString *fsPath = fileURL.path;
    if (fsPath && fsPath.length > 0) {
        const char *cpath = [fsPath fileSystemRepresentation];
        CFURLRef cfURL = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)cpath, (CFIndex)strlen(cpath), false);
        if (cfURL) {
            st = ExtAudioFileOpenURL(cfURL, &_extFile);
            CFRelease(cfURL);
        }
    }
    if (st == noErr && _extFile != NULL) {
        AudioStreamBasicDescription fileAsbd;
        UInt32 sz = sizeof(fileAsbd);
        st = ExtAudioFileGetProperty(_extFile, kExtAudioFileProperty_FileDataFormat, &sz, &fileAsbd);
        if (st != noErr) {
            ExtAudioFileDispose(_extFile);
            _extFile = NULL;
            if (outError) *outError = av_make_error(st, @"Failed to query file data format");
            return nil;
        }
        SInt64 frames = 0;
        sz = sizeof(frames);
        ExtAudioFileGetProperty(_extFile, kExtAudioFileProperty_FileLengthFrames, &sz, &frames);
        _length = frames;
        _fileFormat = [[AVAudioFormat alloc] initWithStreamDescription:&fileAsbd];
        _processingFormat = [[AVAudioFormat alloc] initWithCommonFormat:format
                                                             sampleRate:fileAsbd.mSampleRate
                                                               channels:fileAsbd.mChannelsPerFrame
                                                            interleaved:interleaved];
        st = ExtAudioFileSetProperty(_extFile, kExtAudioFileProperty_ClientDataFormat,
                                     sizeof(AudioStreamBasicDescription),
                                     _processingFormat.streamDescription);
        if (st != noErr) {
            ExtAudioFileDispose(_extFile);
            _extFile = NULL;
            if (outError) *outError = av_make_error(st, @"Failed to set client processing format");
            return nil;
        }
        return self;
    }

    /* Fallback: parse AIFF PCM directly */
    NSData *raw = [NSData dataWithContentsOfURL:fileURL];
    if (av_parse_aiff(raw, &_aiff)) {
        _aiffData = raw;
        AudioStreamBasicDescription asbd;
        memset(&asbd, 0, sizeof(asbd));
        asbd.mSampleRate = _aiff.sample_rate;
        asbd.mFormatID = kAudioFormatLinearPCM;
        asbd.mFormatFlags = kAudioFormatFlagIsBigEndian | kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
        asbd.mBitsPerChannel = _aiff.sample_bits;
        asbd.mChannelsPerFrame = _aiff.channels;
        asbd.mFramesPerPacket = 1;
        asbd.mBytesPerFrame = (_aiff.sample_bits / 8) * _aiff.channels;
        asbd.mBytesPerPacket = asbd.mBytesPerFrame;
        _length = (AVAudioFramePosition)_aiff.num_frames;
        _fileFormat = [[AVAudioFormat alloc] initWithStreamDescription:&asbd];
        _processingFormat = [[AVAudioFormat alloc] initWithCommonFormat:format
                                                             sampleRate:asbd.mSampleRate
                                                               channels:asbd.mChannelsPerFrame
                                                            interleaved:interleaved];
        return self;
    }

    if (outError) *outError = av_make_error(st != noErr ? st : kAudioFileInvalidFileError, @"Unable to open audio file");
    return nil;
}

- (void)dealloc {
    if (_extFile) {
        ExtAudioFileDispose(_extFile);
        _extFile = NULL;
    }
}

- (NSURL *)url { return _url; }
- (AVAudioFormat *)fileFormat { return _fileFormat; }
- (AVAudioFormat *)processingFormat { return _processingFormat; }
- (AVAudioFramePosition)length { return _length; }

- (AVAudioFramePosition)framePosition {
    if (_extFile) {
        SInt64 pos = _framePosition;
        if (ExtAudioFileTell(_extFile, &pos) == noErr) {
            _framePosition = pos;
        }
    }
    return _framePosition;
}

- (void)setFramePosition:(AVAudioFramePosition)framePosition {
    if (framePosition < 0) framePosition = 0;
    if (framePosition > _length) framePosition = _length;
    _framePosition = framePosition;
    if (_extFile) {
        ExtAudioFileSeek(_extFile, (SInt64)framePosition);
    }
}

- (BOOL)readIntoBuffer:(AVAudioPCMBuffer *)buffer error:(NSError **)outError {
    if (!buffer) {
        if (outError) *outError = av_make_error(-50, @"Nil buffer");
        return NO;
    }
    return [self readIntoBuffer:buffer frameCount:buffer.frameCapacity error:outError];
}

- (BOOL)readIntoBuffer:(AVAudioPCMBuffer *)buffer
            frameCount:(AVAudioFrameCount)frames
                 error:(NSError **)outError {
    if (!buffer) {
        if (outError) *outError = av_make_error(-50, @"Nil buffer");
        return NO;
    }
    if (frames > buffer.frameCapacity) frames = buffer.frameCapacity;

    if (_extFile) {
        /* Reset buffer byte sizes to full capacity for ExtAudioFileRead */
        buffer.frameLength = frames;
        UInt32 ioFrames = frames;
        OSStatus st = ExtAudioFileRead(_extFile, &ioFrames, buffer.mutableAudioBufferList);
        if (st != noErr) {
            buffer.frameLength = 0;
            if (outError) *outError = av_make_error(st, @"ExtAudioFileRead failed");
            return NO;
        }
        buffer.frameLength = ioFrames;
        _framePosition += ioFrames;
        return YES;
    }

    if (_aiff.valid && _aiffData) {
        AVAudioFramePosition rem = _length - _framePosition;
        if (rem < 0) rem = 0;
        AVAudioFrameCount toRead = (frames < (AVAudioFrameCount)rem) ? frames : (AVAudioFrameCount)rem;
        const uint8_t *src = (const uint8_t *)_aiffData.bytes + _aiff.data_offset;
        size_t bps = _aiff.sample_bits / 8;
        size_t frame_bytes = bps * _aiff.channels;
        float * const *fch = buffer.floatChannelData;
        for (AVAudioFrameCount f = 0; f < toRead; f++) {
            size_t foff = (size_t)(_framePosition + f) * frame_bytes;
            if (foff + frame_bytes > _aiff.data_size) { toRead = f; break; }
            for (uint16_t c = 0; c < _aiff.channels; c++) {
                const uint8_t *sp = src + foff + c * bps;
                float val = 0.0f;
                if (_aiff.sample_bits == 16) {
                    int16_t s16 = (int16_t)(((uint16_t)sp[0] << 8) | sp[1]);
                    val = (float)s16 / 32768.0f;
                } else if (_aiff.sample_bits == 24) {
                    int32_t s24 = ((int32_t)(int8_t)sp[0] << 16) | ((int32_t)sp[1] << 8) | sp[2];
                    val = (float)s24 / 8388608.0f;
                } else if (_aiff.sample_bits == 32) {
                    int32_t s32 = (int32_t)rd_be32(sp);
                    val = (float)((double)s32 / 2147483648.0);
                }
                if (fch) {
                    if (buffer.format.isInterleaved) {
                        fch[0][f * _aiff.channels + c] = val;
                    } else {
                        fch[c][f] = val;
                    }
                }
            }
        }
        buffer.frameLength = toRead;
        _framePosition += toRead;
        return YES;
    }

    if (outError) *outError = av_make_error(kAudioFileInvalidFileError, @"Audio file not open");
    return NO;
}

@end

/* ========================================================================
 * Lock-Free SPSC PCM Ring (used by AVAudioPlayer & AVAudioNode taps)
 * ======================================================================== */

#define AV_RING_FRAMES 16384U
#define AV_RING_MASK   (AV_RING_FRAMES - 1U)
#define AV_MAX_CH      8U

typedef struct {
    float         *samples; /* interleaved [AV_RING_FRAMES * channels] */
    uint32_t       channels;
    double         sample_rate;
    _Atomic uint64_t write_pos;
    _Atomic uint64_t read_pos;
    _Atomic uint32_t eof_reached;
    _Atomic uint32_t active;
    _Atomic float    volume;
    _Atomic float    pan;
    _Atomic uint64_t rendered_frames;
    _Atomic uint32_t finished_flag;
    _Atomic uint64_t seek_gen;
    _Atomic uint64_t last_host_time;
} AVStreamingRing;

static AVStreamingRing *av_ring_create(uint32_t channels, double sample_rate) {
    if (channels == 0) channels = 2;
    if (channels > AV_MAX_CH) channels = AV_MAX_CH;
    AVStreamingRing *r = (AVStreamingRing *)calloc(1, sizeof(AVStreamingRing));
    if (!r) return NULL;
    r->samples = (float *)calloc((size_t)AV_RING_FRAMES * channels, sizeof(float));
    if (!r->samples) { free(r); return NULL; }
    r->channels = channels;
    r->sample_rate = sample_rate > 0.0 ? sample_rate : 48000.0;
    atomic_init(&r->write_pos, 0);
    atomic_init(&r->read_pos, 0);
    atomic_init(&r->eof_reached, 0);
    atomic_init(&r->active, 0);
    atomic_init(&r->volume, 1.0f);
    atomic_init(&r->pan, 0.0f);
    atomic_init(&r->rendered_frames, 0);
    atomic_init(&r->finished_flag, 0);
    atomic_init(&r->seek_gen, 0);
    atomic_init(&r->last_host_time, 0);
    return r;
}

static void av_ring_destroy(AVStreamingRing *r) {
    if (!r) return;
    free(r->samples);
    free(r);
}

static uint32_t av_ring_push_interleaved(AVStreamingRing *r, const float *src, uint32_t frames) {
    if (!r || !src || frames == 0) return 0;
    uint64_t w = atomic_load_explicit(&r->write_pos, memory_order_relaxed);
    uint64_t rd = atomic_load_explicit(&r->read_pos, memory_order_acquire);
    uint64_t used = w - rd;
    if (used >= AV_RING_FRAMES) return 0;
    uint32_t avail = (uint32_t)(AV_RING_FRAMES - used);
    uint32_t n = frames < avail ? frames : avail;
    uint32_t ch = r->channels;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t idx = (uint32_t)((w + i) & AV_RING_MASK);
        memcpy(&r->samples[(size_t)idx * ch], &src[(size_t)i * ch], ch * sizeof(float));
    }
    atomic_store_explicit(&r->write_pos, w + n, memory_order_release);
    return n;
}

static uint32_t av_ring_push_abl(AVStreamingRing *r, const AudioBufferList *abl, uint32_t frames) {
    if (!r || !abl || frames == 0 || abl->mNumberBuffers == 0) return 0;
    uint64_t w = atomic_load_explicit(&r->write_pos, memory_order_relaxed);
    uint64_t rd = atomic_load_explicit(&r->read_pos, memory_order_acquire);
    uint64_t used = w - rd;
    if (used >= AV_RING_FRAMES) return 0;
    uint32_t avail = (uint32_t)(AV_RING_FRAMES - used);
    uint32_t n = frames < avail ? frames : avail;
    uint32_t ch = r->channels;
    if (abl->mNumberBuffers == 1) {
        const float *src = (const float *)abl->mBuffers[0].mData;
        uint32_t src_ch = abl->mBuffers[0].mNumberChannels;
        if (!src || src_ch == 0) return 0;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t idx = (uint32_t)((w + i) & AV_RING_MASK);
            float *dst = &r->samples[(size_t)idx * ch];
            for (uint32_t c = 0; c < ch; c++) {
                dst[c] = src[(size_t)i * src_ch + (c < src_ch ? c : src_ch - 1)];
            }
        }
    } else {
        for (uint32_t i = 0; i < n; i++) {
            uint32_t idx = (uint32_t)((w + i) & AV_RING_MASK);
            float *dst = &r->samples[(size_t)idx * ch];
            for (uint32_t c = 0; c < ch; c++) {
                uint32_t b = c < abl->mNumberBuffers ? c : abl->mNumberBuffers - 1;
                const float *src = (const float *)abl->mBuffers[b].mData;
                dst[c] = src ? src[i] : 0.0f;
            }
        }
    }
    atomic_store_explicit(&r->write_pos, w + n, memory_order_release);
    return n;
}

/* ========================================================================
 * AVAudioPlayer (real streaming SPSC ring via ExtAudioFile -> AudioUnit)
 * ======================================================================== */

@implementation AVAudioPlayer {
    NSURL *_url;
    NSData *_data;
    NSURL *_tempFileURL;
    AVAudioFile *_file;
    AVAudioFormat *_format;
    NSTimeInterval _duration;
    NSTimeInterval _currentTime;
    BOOL _playing;
    BOOL _prepared;
    float _volume;
    float _pan;
    float _rate;
    BOOL _enableRate;
    NSInteger _numberOfLoops;
    __weak id<AVAudioPlayerDelegate> _delegate;
    AudioUnit _outputUnit;
    AVStreamingRing *_ring;
    pthread_t _refillThread;
    BOOL _refillRunning;
    _Atomic uint32_t _refillStop;
    _Atomic int64_t _pendingSeekFrame;
    _Atomic int64_t _loopsRemaining;
}

/* Strictly lock-free, allocation-free RT render callback */
static OSStatus av_player_render_cb(
    void *inRefCon,
    AudioUnitRenderActionFlags *ioActionFlags,
    const AudioTimeStamp *inTimeStamp,
    UInt32 inBusNumber,
    UInt32 inNumberFrames,
    AudioBufferList *ioData)
{
    (void)ioActionFlags; (void)inTimeStamp; (void)inBusNumber;
    AVStreamingRing *r = (AVStreamingRing *)inRefCon;
    if (!r || !ioData || ioData->mNumberBuffers == 0) return noErr;

    uint32_t active = atomic_load_explicit(&r->active, memory_order_acquire);
    if (!active) {
        for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
            if (ioData->mBuffers[b].mData) {
                memset(ioData->mBuffers[b].mData, 0, ioData->mBuffers[b].mDataByteSize);
            }
        }
        return noErr;
    }

    float vol = atomic_load_explicit(&r->volume, memory_order_relaxed);
    float pan = atomic_load_explicit(&r->pan, memory_order_relaxed);
    if (pan < -1.0f) pan = -1.0f;
    if (pan >  1.0f) pan =  1.0f;
    float gainL = vol * (pan <= 0.0f ? 1.0f : (1.0f - pan));
    float gainR = vol * (pan >= 0.0f ? 1.0f : (1.0f + pan));

    uint64_t rd = atomic_load_explicit(&r->read_pos, memory_order_relaxed);
    uint64_t w  = atomic_load_explicit(&r->write_pos, memory_order_acquire);
    uint64_t avail = (w >= rd) ? (w - rd) : 0;
    uint32_t toRead = (inNumberFrames < avail) ? inNumberFrames : (uint32_t)avail;
    uint32_t ch = r->channels;

    if (ioData->mNumberBuffers == 1) {
        float *dst = (float *)ioData->mBuffers[0].mData;
        uint32_t dch = ioData->mBuffers[0].mNumberChannels;
        if (dst && dch > 0) {
            for (uint32_t i = 0; i < toRead; i++) {
                uint32_t idx = (uint32_t)((rd + i) & AV_RING_MASK);
                const float *src = &r->samples[(size_t)idx * ch];
                for (uint32_t c = 0; c < dch; c++) {
                    float s = src[c < ch ? c : ch - 1];
                    float g = (dch >= 2 && c == 0) ? gainL : ((dch >= 2 && c == 1) ? gainR : vol);
                    dst[(size_t)i * dch + c] = s * g;
                }
            }
            if (toRead < inNumberFrames) {
                memset(&dst[(size_t)toRead * dch], 0,
                       (size_t)(inNumberFrames - toRead) * dch * sizeof(float));
            }
        }
    } else {
        for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
            float *dst = (float *)ioData->mBuffers[b].mData;
            if (!dst) continue;
            float g = (ioData->mNumberBuffers >= 2 && b == 0) ? gainL :
                      ((ioData->mNumberBuffers >= 2 && b == 1) ? gainR : vol);
            uint32_t sc = b < ch ? b : ch - 1;
            for (uint32_t i = 0; i < toRead; i++) {
                uint32_t idx = (uint32_t)((rd + i) & AV_RING_MASK);
                dst[i] = r->samples[(size_t)idx * ch + sc] * g;
            }
            if (toRead < inNumberFrames) {
                memset(&dst[toRead], 0, (size_t)(inNumberFrames - toRead) * sizeof(float));
            }
        }
    }

    if (toRead > 0) {
        atomic_store_explicit(&r->read_pos, rd + toRead, memory_order_release);
        atomic_fetch_add_explicit(&r->rendered_frames, toRead, memory_order_relaxed);
    }
    if (toRead < inNumberFrames && atomic_load_explicit(&r->eof_reached, memory_order_acquire)) {
        atomic_store_explicit(&r->active, 0, memory_order_release);
        atomic_store_explicit(&r->finished_flag, 1, memory_order_release);
    }
    return noErr;
}

- (void)_refillLoop {
    @autoreleasepool {
        AVAudioPCMBuffer *chunk = [[AVAudioPCMBuffer alloc] initWithPCMFormat:_format frameCapacity:2048];
        float *interScratch = (float *)calloc(2048 * _ring->channels, sizeof(float));

        while (!atomic_load_explicit(&_refillStop, memory_order_acquire)) {
            int64_t seekFrame = atomic_exchange_explicit(&_pendingSeekFrame, -1, memory_order_acq_rel);
            if (seekFrame >= 0) {
                _file.framePosition = seekFrame;
                atomic_store_explicit(&_ring->read_pos, 0, memory_order_release);
                atomic_store_explicit(&_ring->write_pos, 0, memory_order_release);
                atomic_store_explicit(&_ring->eof_reached, 0, memory_order_release);
                atomic_store_explicit(&_ring->finished_flag, 0, memory_order_release);
                atomic_store_explicit(&_ring->rendered_frames, (uint64_t)seekFrame, memory_order_release);
            }

            if (atomic_load_explicit(&_ring->finished_flag, memory_order_acquire)) {
                if (_outputUnit) AudioOutputUnitStop(_outputUnit);
                _playing = NO;
                atomic_store_explicit(&_ring->finished_flag, 0, memory_order_release);
                id<AVAudioPlayerDelegate> del = _delegate;
                if (del && [del respondsToSelector:@selector(audioPlayerDidFinishPlaying:successfully:)]) {
                    [del audioPlayerDidFinishPlaying:self successfully:YES];
                }
            }

            uint64_t w = atomic_load_explicit(&_ring->write_pos, memory_order_relaxed);
            uint64_t rd = atomic_load_explicit(&_ring->read_pos, memory_order_acquire);
            uint64_t freeFrames = (AV_RING_FRAMES > (w - rd)) ? (AV_RING_FRAMES - (w - rd)) : 0;

            if (freeFrames >= 2048 && !atomic_load_explicit(&_ring->eof_reached, memory_order_acquire)) {
                NSError *rerr = nil;
                chunk.frameLength = 0;
                if ([_file readIntoBuffer:chunk frameCount:2048 error:&rerr] && chunk.frameLength > 0) {
                    uint32_t n = chunk.frameLength;
                    uint32_t ch = _ring->channels;
                    float * const *fch = chunk.floatChannelData;
                    if (fch) {
                        if (_format.isInterleaved) {
                            memcpy(interScratch, fch[0], (size_t)n * ch * sizeof(float));
                        } else {
                            for (uint32_t i = 0; i < n; i++) {
                                for (uint32_t c = 0; c < ch; c++) {
                                    interScratch[(size_t)i * ch + c] = fch[c][i];
                                }
                            }
                        }
                        av_ring_push_interleaved(_ring, interScratch, n);
                    }
                } else {
                    int64_t loops = atomic_load_explicit(&_loopsRemaining, memory_order_relaxed);
                    if (loops < 0 || loops > 0) {
                        if (loops > 0) atomic_fetch_sub_explicit(&_loopsRemaining, 1, memory_order_relaxed);
                        _file.framePosition = 0;
                    } else {
                        atomic_store_explicit(&_ring->eof_reached, 1, memory_order_release);
                    }
                }
            } else {
                usleep(4000);
            }
        }
        free(interScratch);
    }
}

static void *av_player_refill_thread(void *arg) {
    AVAudioPlayer *self = (__bridge AVAudioPlayer *)arg;
    [self _refillLoop];
    return NULL;
}

- (instancetype)initWithContentsOfURL:(NSURL *)url error:(NSError **)outError {
    if (!url) {
        if (outError) *outError = av_make_error(kAudioFileFileNotFoundError, @"Nil URL");
        return nil;
    }
    NSError *err = nil;
    AVAudioFile *file = [[AVAudioFile alloc] initForReading:url error:&err];
    if (!file) {
        if (outError) *outError = err;
        return nil;
    }
    self = [super init];
    if (!self) return nil;

    _url = [url copy];
    _file = file;
    _format = file.processingFormat;
    _volume = 1.0f;
    _pan = 0.0f;
    _rate = 1.0f;
    _duration = (_format.sampleRate > 0.0) ? ((double)file.length / _format.sampleRate) : 0.0;
    _ring = av_ring_create(_format.channelCount, _format.sampleRate);
    atomic_init(&_refillStop, 0);
    atomic_init(&_pendingSeekFrame, -1);
    atomic_init(&_loopsRemaining, 0);
    if (!_ring) {
        if (outError) *outError = av_make_error(-108, @"Out of memory");
        return nil;
    }
    return self;
}

- (instancetype)initWithData:(NSData *)data error:(NSError **)outError {
    if (!data || data.length == 0) {
        if (outError) *outError = av_make_error(kAudioFileInvalidFileError, @"Empty audio data");
        return nil;
    }
    NSString *tmpPath = [NSTemporaryDirectory() stringByAppendingPathComponent:
                         [NSString stringWithFormat:@"avplayer-%u-%p.dat", getpid(), (__bridge void *)data]];
    NSURL *tmpURL = [NSURL fileURLWithPath:tmpPath];
    if (![data writeToURL:tmpURL atomically:YES]) {
        if (outError) *outError = av_make_error(-36, @"Failed to stage audio data");
        return nil;
    }
    self = [self initWithContentsOfURL:tmpURL error:outError];
    if (self) {
        _tempFileURL = tmpURL;
        _data = [data copy];
        _url = nil;
    } else {
        [[NSFileManager defaultManager] removeItemAtURL:tmpURL error:nil];
    }
    return self;
}

- (void)dealloc {
    [self stop];
    if (_refillRunning) {
        atomic_store_explicit(&_refillStop, 1, memory_order_release);
        pthread_join(_refillThread, NULL);
        _refillRunning = NO;
    }
    if (_outputUnit) {
        AudioUnitUninitialize(_outputUnit);
        AudioComponentInstanceDispose(_outputUnit);
        _outputUnit = NULL;
    }
    av_ring_destroy(_ring);
    _ring = NULL;
    if (_tempFileURL) {
        [[NSFileManager defaultManager] removeItemAtURL:_tempFileURL error:nil];
    }
}

- (BOOL)prepareToPlay {
    if (_prepared) return YES;
    if (!_refillRunning) {
        atomic_store_explicit(&_refillStop, 0, memory_order_release);
        atomic_store_explicit(&_loopsRemaining, (int64_t)_numberOfLoops, memory_order_relaxed);
        if (pthread_create(&_refillThread, NULL, av_player_refill_thread, (__bridge void *)self) == 0) {
            _refillRunning = YES;
            for (int i = 0; i < 20; i++) {
                uint64_t w = atomic_load_explicit(&_ring->write_pos, memory_order_acquire);
                if (w >= 2048 || atomic_load_explicit(&_ring->eof_reached, memory_order_acquire)) break;
                usleep(2000);
            }
        }
    }
    AudioComponentDescription desc;
    memset(&desc, 0, sizeof(desc));
    desc.componentType = kAudioUnitType_Output;
    desc.componentSubType = kAudioUnitSubType_DefaultOutput;
    desc.componentManufacturer = kAudioUnitManufacturer_Apple;
    AudioComponent comp = AudioComponentFindNext(NULL, &desc);
    if (comp) {
        AudioUnit au = NULL;
        if (AudioComponentInstanceNew(comp, &au) == noErr && au != NULL) {
            AURenderCallbackStruct cb = { av_player_render_cb, _ring };
            AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback,
                                 kAudioUnitScope_Input, 0, &cb, sizeof(cb));
            AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat,
                                 kAudioUnitScope_Input, 0, _format.streamDescription,
                                 sizeof(AudioStreamBasicDescription));
            if (AudioUnitInitialize(au) == noErr) {
                _outputUnit = au;
            } else {
                AudioComponentInstanceDispose(au);
            }
        }
    }
    _prepared = YES;
    return YES;
}

- (BOOL)play {
    if (!_prepared) [self prepareToPlay];
    if (_playing) return YES;
    atomic_store_explicit(&_loopsRemaining, (int64_t)_numberOfLoops, memory_order_relaxed);
    atomic_store_explicit(&_ring->volume, _volume, memory_order_relaxed);
    atomic_store_explicit(&_ring->pan, _pan, memory_order_relaxed);
    atomic_store_explicit(&_ring->active, 1, memory_order_release);
    _playing = YES;
    if (_outputUnit) {
        AudioOutputUnitStart(_outputUnit);
    }
    return YES;
}

- (void)pause {
    if (!_playing) return;
    _currentTime = self.currentTime;
    _playing = NO;
    atomic_store_explicit(&_ring->active, 0, memory_order_release);
    if (_outputUnit) {
        AudioOutputUnitStop(_outputUnit);
    }
}

- (void)stop {
    if (_playing) {
        _playing = NO;
        atomic_store_explicit(&_ring->active, 0, memory_order_release);
        if (_outputUnit) {
            AudioOutputUnitStop(_outputUnit);
        }
    }
    _currentTime = 0.0;
    atomic_store_explicit(&_pendingSeekFrame, 0, memory_order_release);
}

- (BOOL)isPlaying {
    if (_playing && atomic_load_explicit(&_ring->active, memory_order_acquire) == 0 &&
        atomic_load_explicit(&_ring->eof_reached, memory_order_acquire) != 0) {
        _playing = NO;
    }
    return _playing;
}

- (NSTimeInterval)currentTime {
    if (_ring && _format.sampleRate > 0.0) {
        uint64_t f = atomic_load_explicit(&_ring->rendered_frames, memory_order_relaxed);
        double t = (double)f / _format.sampleRate;
        if (_duration > 0.0 && t > _duration) {
            t = (_numberOfLoops == 0) ? _duration : fmod(t, _duration);
        }
        return t;
    }
    return _currentTime;
}

- (void)setCurrentTime:(NSTimeInterval)currentTime {
    if (currentTime < 0.0) currentTime = 0.0;
    if (_duration > 0.0 && currentTime > _duration) currentTime = _duration;
    _currentTime = currentTime;
    if (_format.sampleRate > 0.0) {
        int64_t frame = (int64_t)(currentTime * _format.sampleRate);
        atomic_store_explicit(&_pendingSeekFrame, frame, memory_order_release);
    }
}

- (id<AVAudioPlayerDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<AVAudioPlayerDelegate>)delegate { _delegate = delegate; }
- (NSUInteger)numberOfChannels { return (NSUInteger)_format.channelCount; }
- (NSTimeInterval)duration { return _duration; }
- (NSURL *)url { return _url; }
- (NSData *)data { return _data; }
- (float)volume { return _volume; }
- (void)setVolume:(float)volume {
    _volume = volume;
    if (_ring) atomic_store_explicit(&_ring->volume, volume, memory_order_relaxed);
}
- (float)pan { return _pan; }
- (void)setPan:(float)pan {
    _pan = pan;
    if (_ring) atomic_store_explicit(&_ring->pan, pan, memory_order_relaxed);
}
- (BOOL)enableRate { return _enableRate; }
- (void)setEnableRate:(BOOL)enableRate { _enableRate = enableRate; }
- (float)rate { return _rate; }
- (void)setRate:(float)rate { _rate = rate > 0.0f ? rate : 1.0f; }
- (NSInteger)numberOfLoops { return _numberOfLoops; }
- (void)setNumberOfLoops:(NSInteger)numberOfLoops {
    _numberOfLoops = numberOfLoops;
    atomic_store_explicit(&_loopsRemaining, (int64_t)numberOfLoops, memory_order_relaxed);
}
- (NSDictionary *)settings { return _format.settings; }
- (AVAudioFormat *)format { return _format; }

@end

/* ========================================================================
 * AVAudioTime
 * ======================================================================== */

@implementation AVAudioTime {
    uint64_t _hostTime;
    int64_t _sampleTime;
    double _sampleRate;
    BOOL _hostTimeValid;
    BOOL _sampleTimeValid;
}

+ (instancetype)timeWithSampleTime:(int64_t)sampleTime atRate:(double)sampleRate {
    return [[self alloc] initWithSampleTime:sampleTime atRate:sampleRate];
}

+ (instancetype)timeWithHostTime:(uint64_t)hostTime {
    return [[self alloc] initWithHostTime:hostTime];
}

- (instancetype)initWithSampleTime:(int64_t)sampleTime atRate:(double)sampleRate {
    self = [super init];
    if (self) {
        _sampleTime = sampleTime;
        _sampleRate = sampleRate;
        _sampleTimeValid = YES;
        _hostTime = mach_absolute_time();
        _hostTimeValid = YES;
    }
    return self;
}

- (instancetype)initWithHostTime:(uint64_t)hostTime {
    self = [super init];
    if (self) {
        _hostTime = hostTime;
        _hostTimeValid = YES;
    }
    return self;
}

- (uint64_t)hostTime { return _hostTime; }
- (int64_t)sampleTime { return _sampleTime; }
- (double)sampleRate { return _sampleRate; }
- (BOOL)isHostTimeValid { return _hostTimeValid; }
- (BOOL)isSampleTimeValid { return _sampleTimeValid; }

@end

/* ========================================================================
 * AVAudioNode / AVAudioMixerNode / AVAudioPlayerNode / AVAudioEngine
 * ======================================================================== */

#define AV_SCHED_SLOTS 64U
#define AV_SCHED_MASK  (AV_SCHED_SLOTS - 1U)

typedef struct {
    const float *ch_ptrs[AV_MAX_CH];
    uint32_t     num_channels;
    uint32_t     frame_length;
    uint32_t     read_offset;
    bool         interleaved;
    bool         loops;
    _Atomic uint32_t state; /* 0=free, 1=ready, 2=done */
} AVScheduledSlotRT;

typedef struct {
    AVScheduledSlotRT slots[AV_SCHED_SLOTS];
    _Atomic uint32_t  head; /* RT consumer */
    _Atomic uint32_t  tail; /* non-RT producer */
    _Atomic uint32_t  playing;
    _Atomic float     volume;
    _Atomic uint32_t  flush_req;
    AVStreamingRing  *tap_ring; /* optional node tap */
} AVPlayerNodeRTState;

@interface AVAudioNode () {
@protected
    AVStreamingRing *_tapRing;
    AVAudioNodeTapBlock _tapBlock;
    AVAudioFormat *_tapFormat;
    AVAudioFrameCount _tapBufferSize;
    AVAudioNodeBus _tapBus;
    AudioUnit _tapAttachedAU;
    uint64_t _tapSampleCursor;
}
@property (nonatomic, readwrite, weak) AVAudioEngine *engine;
@property (nonatomic, strong) NSMutableDictionary *inputFormats;
@property (nonatomic, strong) NSMutableDictionary *outputFormats;
- (void)_drainTap;
- (void)_attachTapToUnit:(AudioUnit)au;
- (void)_detachTapFromUnit;
@end

static OSStatus av_node_tap_render_notify(
    void *inRefCon,
    AudioUnitRenderActionFlags *ioActionFlags,
    const AudioTimeStamp *inTimeStamp,
    UInt32 inBusNumber,
    UInt32 inNumberFrames,
    AudioBufferList *ioData)
{
    (void)inBusNumber;
    if (!ioActionFlags || !(*ioActionFlags & kAudioUnitRenderAction_PostRender)) return noErr;
    AVStreamingRing *r = (AVStreamingRing *)inRefCon;
    if (!r || !ioData || inNumberFrames == 0) return noErr;
    if (inTimeStamp) {
        atomic_store_explicit(&r->last_host_time, inTimeStamp->mHostTime, memory_order_relaxed);
    }
    av_ring_push_abl(r, ioData, inNumberFrames);
    return noErr;
}

@implementation AVAudioNode

- (instancetype)init {
    self = [super init];
    if (self) {
        _inputFormats = [[NSMutableDictionary alloc] init];
        _outputFormats = [[NSMutableDictionary alloc] init];
        AVAudioFormat *def = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000.0 channels:2];
        _outputFormats[@0] = def;
        _inputFormats[@0] = def;
    }
    return self;
}

- (void)dealloc {
    [self _detachTapFromUnit];
    av_ring_destroy(_tapRing);
    _tapRing = NULL;
}

- (NSUInteger)numberOfInputs { return 1; }
- (NSUInteger)numberOfOutputs { return 1; }

- (AVAudioFormat *)outputFormatForBus:(AVAudioNodeBus)bus {
    return _outputFormats[@(bus)] ?: _outputFormats[@0];
}

- (AVAudioFormat *)inputFormatForBus:(AVAudioNodeBus)bus {
    return _inputFormats[@(bus)] ?: _inputFormats[@0];
}

- (void)_attachTapToUnit:(AudioUnit)au {
    if (_tapAttachedAU == au) return;
    if (_tapAttachedAU && _tapRing) {
        AudioUnitRemoveRenderNotify(_tapAttachedAU, av_node_tap_render_notify, _tapRing);
    }
    _tapAttachedAU = au;
    if (_tapAttachedAU && _tapRing) {
        AudioUnitAddRenderNotify(_tapAttachedAU, av_node_tap_render_notify, _tapRing);
    }
}

- (void)_detachTapFromUnit {
    if (_tapAttachedAU && _tapRing) {
        AudioUnitRemoveRenderNotify(_tapAttachedAU, av_node_tap_render_notify, _tapRing);
    }
    _tapAttachedAU = NULL;
}

- (void)installTapOnBus:(AVAudioNodeBus)bus
             bufferSize:(AVAudioFrameCount)bufferSize
                 format:(AVAudioFormat *)format
                  block:(AVAudioNodeTapBlock)tapBlock {
    [self removeTapOnBus:bus];
    if (!tapBlock) return;
    AVAudioFormat *fmt = format ?: [self outputFormatForBus:bus];
    if (!fmt) fmt = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000.0 channels:2];
    _tapBus = bus;
    _tapFormat = fmt;
    _tapBufferSize = (bufferSize > 0 && bufferSize <= 8192) ? bufferSize : 1024;
    _tapBlock = [tapBlock copy];
    _tapSampleCursor = 0;
    _tapRing = av_ring_create(fmt.channelCount, fmt.sampleRate);
    if (_tapAttachedAU && _tapRing) {
        AudioUnitAddRenderNotify(_tapAttachedAU, av_node_tap_render_notify, _tapRing);
    }
}

- (void)removeTapOnBus:(AVAudioNodeBus)bus {
    (void)bus;
    [self _detachTapFromUnit];
    _tapBlock = nil;
    _tapFormat = nil;
    if (_tapRing) {
        av_ring_destroy(_tapRing);
        _tapRing = NULL;
    }
}

- (void)_drainTap {
    AVStreamingRing *r = _tapRing;
    AVAudioNodeTapBlock block = _tapBlock;
    AVAudioFormat *fmt = _tapFormat;
    if (!r || !block || !fmt) return;

    uint32_t want = _tapBufferSize > 0 ? _tapBufferSize : 1024;
    for (;;) {
        uint64_t rd = atomic_load_explicit(&r->read_pos, memory_order_relaxed);
        uint64_t w  = atomic_load_explicit(&r->write_pos, memory_order_acquire);
        if (w < rd || (w - rd) < want) break;

        AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:fmt frameCapacity:want];
        if (!buf) break;
        buf.frameLength = want;
        uint32_t ch = r->channels;
        float * const *fch = buf.floatChannelData;
        if (fch) {
            if (fmt.isInterleaved) {
                float *dst = fch[0];
                for (uint32_t i = 0; i < want; i++) {
                    uint32_t idx = (uint32_t)((rd + i) & AV_RING_MASK);
                    memcpy(&dst[(size_t)i * ch], &r->samples[(size_t)idx * ch], ch * sizeof(float));
                }
            } else {
                for (uint32_t i = 0; i < want; i++) {
                    uint32_t idx = (uint32_t)((rd + i) & AV_RING_MASK);
                    const float *src = &r->samples[(size_t)idx * ch];
                    for (uint32_t c = 0; c < ch; c++) {
                        fch[c][i] = src[c];
                    }
                }
            }
        }
        atomic_store_explicit(&r->read_pos, rd + want, memory_order_release);
        AVAudioTime *when = [AVAudioTime timeWithSampleTime:(int64_t)_tapSampleCursor atRate:fmt.sampleRate];
        _tapSampleCursor += want;
        block(buf, when);
    }
}

- (void)reset {}

@end

@implementation AVAudioIONode
- (NSTimeInterval)presentationLatency { return 0.005; }
@end

@implementation AVAudioOutputNode
- (NSUInteger)numberOfInputs { return 1; }
- (NSUInteger)numberOfOutputs { return 0; }
@end

@implementation AVAudioInputNode {
    AudioQueueRef _inQueue;
    AudioQueueBufferRef _inBufs[3];
    BOOL _capturing;
}

static void av_input_node_aq_cb(
    void *inUserData,
    AudioQueueRef inAQ,
    AudioQueueBufferRef inBuffer,
    const AudioTimeStamp *inStartTime,
    UInt32 inNumberPacketDescriptions,
    const AudioStreamPacketDescription *inPacketDescs)
{
    (void)inStartTime; (void)inNumberPacketDescriptions; (void)inPacketDescs;
    AVStreamingRing *r = (AVStreamingRing *)inUserData;
    if (r && inBuffer && inBuffer->mAudioData && inBuffer->mAudioDataByteSize > 0) {
        uint32_t frames = inBuffer->mAudioDataByteSize / (r->channels * sizeof(float));
        av_ring_push_interleaved(r, (const float *)inBuffer->mAudioData, frames);
    }
    if (inAQ && inBuffer) {
        AudioQueueEnqueueBuffer(inAQ, inBuffer, 0, NULL);
    }
}

- (NSUInteger)numberOfInputs { return 0; }
- (NSUInteger)numberOfOutputs { return 1; }

- (void)_startCaptureIfTapped {
    if (_capturing || !_tapRing) return;
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate = _tapRing->sample_rate;
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    asbd.mChannelsPerFrame = _tapRing->channels;
    asbd.mBitsPerChannel = 32;
    asbd.mFramesPerPacket = 1;
    asbd.mBytesPerFrame = _tapRing->channels * sizeof(float);
    asbd.mBytesPerPacket = asbd.mBytesPerFrame;
    if (AudioQueueNewInput(&asbd, av_input_node_aq_cb, _tapRing, NULL, NULL, 0, &_inQueue) == noErr && _inQueue) {
        uint32_t bsz = 1024 * asbd.mBytesPerFrame;
        for (int i = 0; i < 3; i++) {
            if (AudioQueueAllocateBuffer(_inQueue, bsz, &_inBufs[i]) == noErr) {
                AudioQueueEnqueueBuffer(_inQueue, _inBufs[i], 0, NULL);
            }
        }
        AudioQueueStart(_inQueue, NULL);
        _capturing = YES;
    }
}

- (void)_stopCapture {
    if (!_capturing) return;
    if (_inQueue) {
        AudioQueueStop(_inQueue, true);
        AudioQueueDispose(_inQueue, true);
        _inQueue = NULL;
    }
    _capturing = NO;
}

- (void)dealloc {
    [self _stopCapture];
}

@end

@implementation AVAudioMixerNode {
    float _outputVolume;
    AVAudioNodeBus _nextBus;
    AudioUnit _mixerAU;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _outputVolume = 1.0f;
        _nextBus = 0;
    }
    return self;
}

- (void)_setMixerAU:(AudioUnit)au {
    _mixerAU = au;
    if (au) {
        AudioUnitSetParameter(au, kMultiChannelMixerParam_Volume,
                              kAudioUnitScope_Output, 0, _outputVolume, 0);
    }
}

- (float)outputVolume { return _outputVolume; }
- (void)setOutputVolume:(float)outputVolume {
    _outputVolume = outputVolume;
    if (_mixerAU) {
        AudioUnitSetParameter(_mixerAU, kMultiChannelMixerParam_Volume,
                              kAudioUnitScope_Output, 0, outputVolume, 0);
    }
}
- (AVAudioNodeBus)nextAvailableInputBus { return _nextBus++; }

@end

@implementation AVAudioPlayerNode {
    BOOL _playing;
    float _volume;
    AVPlayerNodeRTState *_rt;
    NSMutableArray *_slotBuffers;
    NSMutableArray *_slotCompletions;
    pthread_mutex_t _schedLock;
}

/* Strictly lock-free, allocation-free, zero-ObjC RT render callback */
static OSStatus av_player_node_render_cb(
    void *inRefCon,
    AudioUnitRenderActionFlags *ioActionFlags,
    const AudioTimeStamp *inTimeStamp,
    UInt32 inBusNumber,
    UInt32 inNumberFrames,
    AudioBufferList *ioData)
{
    (void)ioActionFlags; (void)inTimeStamp; (void)inBusNumber;
    AVPlayerNodeRTState *rt = (AVPlayerNodeRTState *)inRefCon;
    if (!rt || !ioData || ioData->mNumberBuffers == 0) return noErr;

    for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
        if (ioData->mBuffers[b].mData) {
            memset(ioData->mBuffers[b].mData, 0, ioData->mBuffers[b].mDataByteSize);
        }
    }

    if (atomic_exchange_explicit(&rt->flush_req, 0, memory_order_acq_rel)) {
        uint32_t h = atomic_load_explicit(&rt->head, memory_order_relaxed);
        uint32_t t = atomic_load_explicit(&rt->tail, memory_order_acquire);
        while (h != t) {
            AVScheduledSlotRT *s = &rt->slots[h & AV_SCHED_MASK];
            atomic_store_explicit(&s->state, 2, memory_order_release);
            h++;
        }
        atomic_store_explicit(&rt->head, h, memory_order_release);
    }

    if (!atomic_load_explicit(&rt->playing, memory_order_acquire)) {
        return noErr;
    }

    float vol = atomic_load_explicit(&rt->volume, memory_order_relaxed);
    uint32_t framesWritten = 0;

    while (framesWritten < inNumberFrames) {
        uint32_t h = atomic_load_explicit(&rt->head, memory_order_relaxed);
        uint32_t t = atomic_load_explicit(&rt->tail, memory_order_acquire);
        if (h == t) break;

        AVScheduledSlotRT *s = &rt->slots[h & AV_SCHED_MASK];
        if (atomic_load_explicit(&s->state, memory_order_acquire) != 1) break;

        uint32_t rem = (s->frame_length > s->read_offset) ? (s->frame_length - s->read_offset) : 0;
        uint32_t n = (inNumberFrames - framesWritten < rem) ? (inNumberFrames - framesWritten) : rem;

        if (n > 0) {
            uint32_t sch = s->num_channels ? s->num_channels : 1;
            if (ioData->mNumberBuffers == 1) {
                float *dst = (float *)ioData->mBuffers[0].mData;
                uint32_t dch = ioData->mBuffers[0].mNumberChannels;
                if (dst && dch > 0) {
                    for (uint32_t i = 0; i < n; i++) {
                        uint32_t si = s->read_offset + i;
                        uint32_t di = framesWritten + i;
                        for (uint32_t c = 0; c < dch; c++) {
                            uint32_t sc = c < sch ? c : sch - 1;
                            float val = s->interleaved
                                ? s->ch_ptrs[0][(size_t)si * sch + sc]
                                : s->ch_ptrs[sc][si];
                            dst[(size_t)di * dch + c] = val * vol;
                        }
                    }
                }
            } else {
                for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
                    float *dst = (float *)ioData->mBuffers[b].mData;
                    if (!dst) continue;
                    uint32_t sc = b < sch ? b : sch - 1;
                    if (s->interleaved) {
                        const float *src = s->ch_ptrs[0];
                        for (uint32_t i = 0; i < n; i++) {
                            dst[framesWritten + i] = src[(size_t)(s->read_offset + i) * sch + sc] * vol;
                        }
                    } else {
                        const float *src = s->ch_ptrs[sc];
                        if (src) {
                            for (uint32_t i = 0; i < n; i++) {
                                dst[framesWritten + i] = src[s->read_offset + i] * vol;
                            }
                        }
                    }
                }
            }
            s->read_offset += n;
            framesWritten += n;
        }

        if (s->read_offset >= s->frame_length) {
            if (s->loops && s->frame_length > 0) {
                s->read_offset = 0;
            } else {
                atomic_store_explicit(&s->state, 2, memory_order_release);
                atomic_store_explicit(&rt->head, h + 1, memory_order_release);
            }
        }
    }

    if (rt->tap_ring && framesWritten > 0) {
        av_ring_push_abl(rt->tap_ring, ioData, inNumberFrames);
    }
    return noErr;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _volume = 1.0f;
        _rt = (AVPlayerNodeRTState *)calloc(1, sizeof(AVPlayerNodeRTState));
        atomic_init(&_rt->head, 0);
        atomic_init(&_rt->tail, 0);
        atomic_init(&_rt->playing, 0);
        atomic_init(&_rt->volume, 1.0f);
        atomic_init(&_rt->flush_req, 0);
        _slotBuffers = [[NSMutableArray alloc] initWithCapacity:AV_SCHED_SLOTS];
        _slotCompletions = [[NSMutableArray alloc] initWithCapacity:AV_SCHED_SLOTS];
        for (uint32_t i = 0; i < AV_SCHED_SLOTS; i++) {
            [_slotBuffers addObject:[NSNull null]];
            [_slotCompletions addObject:[NSNull null]];
            atomic_init(&_rt->slots[i].state, 0);
        }
        pthread_mutex_init(&_schedLock, NULL);
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_destroy(&_schedLock);
    free(_rt);
    _rt = NULL;
}

- (AVPlayerNodeRTState *)_rtState { return _rt; }

- (void)installTapOnBus:(AVAudioNodeBus)bus
             bufferSize:(AVAudioFrameCount)bufferSize
                 format:(AVAudioFormat *)format
                  block:(AVAudioNodeTapBlock)tapBlock {
    [super installTapOnBus:bus bufferSize:bufferSize format:format block:tapBlock];
    if (_rt) _rt->tap_ring = _tapRing;
}

- (void)removeTapOnBus:(AVAudioNodeBus)bus {
    if (_rt) _rt->tap_ring = NULL;
    [super removeTapOnBus:bus];
}

- (NSUInteger)numberOfInputs { return 0; }
- (NSUInteger)numberOfOutputs { return 1; }

- (void)_drainCompletions {
    NSMutableArray *toInvoke = nil;
    pthread_mutex_lock(&_schedLock);
    for (uint32_t i = 0; i < AV_SCHED_SLOTS; i++) {
        if (atomic_load_explicit(&_rt->slots[i].state, memory_order_acquire) == 2) {
            id comp = _slotCompletions[i];
            if (comp && comp != [NSNull null]) {
                if (!toInvoke) toInvoke = [[NSMutableArray alloc] init];
                [toInvoke addObject:comp];
            }
            _slotBuffers[i] = [NSNull null];
            _slotCompletions[i] = [NSNull null];
            atomic_store_explicit(&_rt->slots[i].state, 0, memory_order_release);
        }
    }
    pthread_mutex_unlock(&_schedLock);
    for (void (^cb)(void) in toInvoke) {
        cb();
    }
}

- (void)scheduleBuffer:(AVAudioPCMBuffer *)buffer completionHandler:(void (^)(void))completionHandler {
    [self scheduleBuffer:buffer atTime:nil options:0 completionHandler:completionHandler];
}

- (void)scheduleBuffer:(AVAudioPCMBuffer *)buffer
                atTime:(AVAudioTime *)when
               options:(AVAudioPlayerNodeBufferOptions)options
     completionHandler:(void (^)(void))completionHandler {
    (void)when;
    if (!buffer || buffer.frameLength == 0 || !buffer.floatChannelData) {
        if (completionHandler) completionHandler();
        return;
    }
    [self _drainCompletions];

    pthread_mutex_lock(&_schedLock);
    uint32_t t = atomic_load_explicit(&_rt->tail, memory_order_relaxed);
    uint32_t h = atomic_load_explicit(&_rt->head, memory_order_acquire);
    if ((t - h) >= AV_SCHED_SLOTS) {
        pthread_mutex_unlock(&_schedLock);
        if (completionHandler) completionHandler();
        return;
    }
    uint32_t idx = t & AV_SCHED_MASK;
    AVScheduledSlotRT *s = &_rt->slots[idx];
    uint32_t ch = buffer.format.channelCount;
    if (ch > AV_MAX_CH) ch = AV_MAX_CH;
    float * const *fch = buffer.floatChannelData;
    bool inter = buffer.format.isInterleaved;
    if (inter) {
        s->ch_ptrs[0] = fch[0];
    } else {
        for (uint32_t c = 0; c < ch; c++) s->ch_ptrs[c] = fch[c];
    }
    s->num_channels = ch;
    s->frame_length = buffer.frameLength;
    s->read_offset = 0;
    s->interleaved = inter;
    s->loops = (options & AVAudioPlayerNodeBufferLoops) != 0;

    _slotBuffers[idx] = buffer;
    _slotCompletions[idx] = completionHandler ? [completionHandler copy] : [NSNull null];

    atomic_store_explicit(&s->state, 1, memory_order_release);
    atomic_store_explicit(&_rt->tail, t + 1, memory_order_release);
    pthread_mutex_unlock(&_schedLock);
}

- (void)scheduleFile:(AVAudioFile *)file
              atTime:(AVAudioTime *)when
   completionHandler:(void (^)(void))completionHandler {
    if (!file || file.length <= 0) {
        if (completionHandler) completionHandler();
        return;
    }
    AVAudioFrameCount cap = (AVAudioFrameCount)file.length;
    AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:file.processingFormat
                                                          frameCapacity:cap];
    if (buf && [file readIntoBuffer:buf error:nil] && buf.frameLength > 0) {
        [self scheduleBuffer:buf atTime:when options:0 completionHandler:completionHandler];
    } else if (completionHandler) {
        completionHandler();
    }
}

- (void)play {
    _playing = YES;
    if (_rt) atomic_store_explicit(&_rt->playing, 1, memory_order_release);
}

- (void)pause {
    _playing = NO;
    if (_rt) atomic_store_explicit(&_rt->playing, 0, memory_order_release);
}

- (void)stop {
    _playing = NO;
    if (_rt) {
        atomic_store_explicit(&_rt->playing, 0, memory_order_release);
        atomic_store_explicit(&_rt->flush_req, 1, memory_order_release);
    }
    [self _drainCompletions];
}

- (BOOL)isPlaying { return _playing; }
- (float)volume { return _volume; }
- (void)setVolume:(float)volume {
    _volume = volume;
    if (_rt) atomic_store_explicit(&_rt->volume, volume, memory_order_relaxed);
}

@end

@implementation AVAudioEngine {
    NSMutableSet *_nodes;
    NSMutableArray *_connections;
    AVAudioOutputNode *_outputNode;
    AVAudioInputNode *_inputNode;
    AVAudioMixerNode *_mainMixerNode;
    BOOL _running;
    BOOL _prepared;
    AUGraph _graph;
    AUNode _mixerNodeAU;
    AUNode _outputNodeAU;
    AudioUnit _mixerUnit;
    AudioUnit _outputUnit;
    pthread_t _eventThread;
    BOOL _eventThreadRunning;
    _Atomic uint32_t _eventStop;
}

- (void)_eventLoop {
    @autoreleasepool {
        while (!atomic_load_explicit(&_eventStop, memory_order_acquire)) {
            NSSet *snapshot = [_nodes copy];
            for (AVAudioNode *node in snapshot) {
                if ([node isKindOfClass:[AVAudioPlayerNode class]]) {
                    [(AVAudioPlayerNode *)node _drainCompletions];
                }
                [node _drainTap];
            }
            usleep(4000);
        }
    }
}

static void *av_engine_event_thread(void *arg) {
    AVAudioEngine *self = (__bridge AVAudioEngine *)arg;
    [self _eventLoop];
    return NULL;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _nodes = [[NSMutableSet alloc] init];
        _connections = [[NSMutableArray alloc] init];
        _outputNode = [[AVAudioOutputNode alloc] init];
        _outputNode.engine = self;
        _mainMixerNode = [[AVAudioMixerNode alloc] init];
        _mainMixerNode.engine = self;
        [_nodes addObject:_outputNode];
        [_nodes addObject:_mainMixerNode];
        atomic_init(&_eventStop, 0);
    }
    return self;
}

- (void)dealloc {
    [self stop];
    [_mainMixerNode _detachTapFromUnit];
    [_outputNode _detachTapFromUnit];
    if (_graph) {
        AUGraphUninitialize(_graph);
        AUGraphClose(_graph);
        DisposeAUGraph(_graph);
        _graph = NULL;
    }
}

- (AVAudioOutputNode *)outputNode { return _outputNode; }
- (AVAudioInputNode *)inputNode {
    if (!_inputNode) {
        _inputNode = [[AVAudioInputNode alloc] init];
        _inputNode.engine = self;
        [_nodes addObject:_inputNode];
    }
    return _inputNode;
}
- (AVAudioMixerNode *)mainMixerNode { return _mainMixerNode; }
- (BOOL)isRunning { return _running; }
- (NSSet *)attachedNodes { return [_nodes copy]; }

- (void)attachNode:(AVAudioNode *)node {
    if (!node) return;
    node.engine = self;
    [_nodes addObject:node];
}

- (void)detachNode:(AVAudioNode *)node {
    if (!node || node == _outputNode || node == _mainMixerNode || node == _inputNode) return;
    node.engine = nil;
    [_nodes removeObject:node];
}

- (void)_wireGraphConnection:(AVAudioNode *)node1
                          to:(AVAudioNode *)node2
                     fromBus:(AVAudioNodeBus)bus1
                       toBus:(AVAudioNodeBus)bus2
                      format:(AVAudioFormat *)fmt {
    (void)bus1;
    if (!_graph || !_mixerUnit) return;
    if ([node1 isKindOfClass:[AVAudioPlayerNode class]] && node2 == _mainMixerNode) {
        AVPlayerNodeRTState *rt = [(AVAudioPlayerNode *)node1 _rtState];
        AURenderCallbackStruct cb = { av_player_node_render_cb, rt };
        AUGraphSetNodeInputCallback(_graph, _mixerNodeAU, (UInt32)bus2, &cb);
        if (fmt) {
            AudioUnitSetProperty(_mixerUnit, kAudioUnitProperty_StreamFormat,
                                 kAudioUnitScope_Input, (UInt32)bus2,
                                 fmt.streamDescription, sizeof(AudioStreamBasicDescription));
        }
    }
}

- (void)connect:(AVAudioNode *)node1
             to:(AVAudioNode *)node2
        fromBus:(AVAudioNodeBus)bus1
          toBus:(AVAudioNodeBus)bus2
         format:(AVAudioFormat *)format {
    if (!node1 || !node2) return;
    AVAudioFormat *fmt = format ?: [node1 outputFormatForBus:bus1];
    if (fmt) {
        node1.outputFormats[@(bus1)] = fmt;
        node2.inputFormats[@(bus2)] = fmt;
    }
    [_connections addObject:@{
        @"src": node1, @"dst": node2,
        @"sbus": @(bus1), @"dbus": @(bus2),
        @"fmt": fmt ?: [NSNull null]
    }];
    if (_prepared) {
        [self _wireGraphConnection:node1 to:node2 fromBus:bus1 toBus:bus2 format:fmt];
    }
}

- (void)connect:(AVAudioNode *)node1
             to:(AVAudioNode *)node2
         format:(AVAudioFormat *)format {
    AVAudioNodeBus dstBus = 0;
    if ([node2 isKindOfClass:[AVAudioMixerNode class]]) {
        dstBus = [(AVAudioMixerNode *)node2 nextAvailableInputBus];
    }
    [self connect:node1 to:node2 fromBus:0 toBus:dstBus format:format];
}

- (void)disconnectNodeInput:(AVAudioNode *)node bus:(AVAudioNodeBus)bus {
    (void)node; (void)bus;
}
- (void)disconnectNodeInput:(AVAudioNode *)node { (void)node; }
- (void)disconnectNodeOutput:(AVAudioNode *)node bus:(AVAudioNodeBus)bus {
    (void)node; (void)bus;
}
- (void)disconnectNodeOutput:(AVAudioNode *)node { (void)node; }

- (void)prepare {
    if (_prepared) return;
    if (NewAUGraph(&_graph) != noErr || !_graph) return;

    AudioComponentDescription mdesc;
    memset(&mdesc, 0, sizeof(mdesc));
    mdesc.componentType = kAudioUnitType_Mixer;
    mdesc.componentSubType = kAudioUnitSubType_MultiChannelMixer;
    mdesc.componentManufacturer = kAudioUnitManufacturer_Apple;
    AUGraphAddNode(_graph, &mdesc, &_mixerNodeAU);

    AudioComponentDescription odesc;
    memset(&odesc, 0, sizeof(odesc));
    odesc.componentType = kAudioUnitType_Output;
    odesc.componentSubType = kAudioUnitSubType_DefaultOutput;
    odesc.componentManufacturer = kAudioUnitManufacturer_Apple;
    AUGraphAddNode(_graph, &odesc, &_outputNodeAU);

    AUGraphOpen(_graph);
    AUGraphNodeInfo(_graph, _mixerNodeAU, NULL, &_mixerUnit);
    AUGraphNodeInfo(_graph, _outputNodeAU, NULL, &_outputUnit);
    AUGraphConnectNodeInput(_graph, _mixerNodeAU, 0, _outputNodeAU, 0);

    if (_mixerUnit) {
        UInt32 busCount = 8;
        AudioUnitSetProperty(_mixerUnit, kAudioUnitProperty_ElementCount,
                             kAudioUnitScope_Input, 0, &busCount, sizeof(busCount));
        [_mainMixerNode _setMixerAU:_mixerUnit];
        [_mainMixerNode _attachTapToUnit:_mixerUnit];
    }
    if (_outputUnit) {
        [_outputNode _attachTapToUnit:_outputUnit];
    }

    for (NSDictionary *conn in _connections) {
        AVAudioNode *n1 = conn[@"src"];
        AVAudioNode *n2 = conn[@"dst"];
        AVAudioNodeBus b1 = [conn[@"sbus"] unsignedIntegerValue];
        AVAudioNodeBus b2 = [conn[@"dbus"] unsignedIntegerValue];
        id f = conn[@"fmt"];
        AVAudioFormat *fmt = (f != [NSNull null]) ? (AVAudioFormat *)f : nil;
        [self _wireGraphConnection:n1 to:n2 fromBus:b1 toBus:b2 format:fmt];
    }

    AUGraphInitialize(_graph);
    _prepared = YES;
}

- (BOOL)startAndReturnError:(NSError **)outError {
    if (!_prepared) [self prepare];
    if (!_graph) {
        if (outError) *outError = av_make_error(-10875, @"Failed to initialize AUGraph");
        return NO;
    }
    if (_mixerUnit) [_mainMixerNode _attachTapToUnit:_mixerUnit];
    if (_outputUnit) [_outputNode _attachTapToUnit:_outputUnit];
    if (_inputNode) [_inputNode _startCaptureIfTapped];

    OSStatus st = AUGraphStart(_graph);
    if (st != noErr) {
        if (outError) *outError = av_make_error(st, @"AUGraphStart failed");
        return NO;
    }
    if (!_eventThreadRunning) {
        atomic_store_explicit(&_eventStop, 0, memory_order_release);
        if (pthread_create(&_eventThread, NULL, av_engine_event_thread, (__bridge void *)self) == 0) {
            _eventThreadRunning = YES;
        }
    }
    _running = YES;
    return YES;
}

- (void)pause {
    if (!_running) return;
    if (_graph) AUGraphStop(_graph);
    if (_inputNode) [_inputNode _stopCapture];
    _running = NO;
}

- (void)stop {
    if (_graph) AUGraphStop(_graph);
    if (_inputNode) [_inputNode _stopCapture];
    if (_eventThreadRunning) {
        atomic_store_explicit(&_eventStop, 1, memory_order_release);
        pthread_join(_eventThread, NULL);
        _eventThreadRunning = NO;
    }
    for (AVAudioNode *n in _nodes) {
        if ([n isKindOfClass:[AVAudioPlayerNode class]]) {
            [(AVAudioPlayerNode *)n stop];
        }
    }
    _running = NO;
}

- (void)reset {
    for (AVAudioNode *n in _nodes) {
        [n reset];
    }
}

@end
