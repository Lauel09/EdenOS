/* SPDX-License-Identifier: MPL-2.0 */
#import <AVFoundation/AVAudioFormat.h>
#import <AVFoundation/AVAudioBuffer.h>
#import <AVFoundation/AVAudioFile.h>
#import <AVFoundation/AVAudioPlayer.h>
#import <AVFoundation/AVAudioEngine.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudio/CoreAudio.h>
#include <mach/mach_time.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static NSError *av_make_error(OSStatus st, NSString *desc) {
    return [NSError errorWithDomain:NSOSStatusErrorDomain
                               code:(NSInteger)st
                           userInfo:desc ? @{ NSLocalizedDescriptionKey: desc } : nil];
}

static double av_monotonic_seconds(void) {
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
        @"AVFormatIDKey": @(_asbd.mFormatID),
        @"AVSampleRateKey": @(_asbd.mSampleRate),
        @"AVNumberOfChannelsKey": @(_asbd.mChannelsPerFrame),
        @"AVLinearPCMBitDepthKey": @(_asbd.mBitsPerChannel),
        @"AVLinearPCMIsFloatKey": @((_asbd.mFormatFlags & kAudioFormatFlagIsFloat) != 0),
        @"AVLinearPCMIsNonInterleaved": @((_asbd.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0),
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
 * AVAudioPlayer
 * ======================================================================== */

@implementation AVAudioPlayer {
    NSURL *_url;
    NSData *_data;
    AVAudioFormat *_format;
    AVAudioPCMBuffer *_pcmBuffer;
    NSTimeInterval _duration;
    NSTimeInterval _currentTime;
    double _playStartWall;
    NSTimeInterval _playStartOffset;
    BOOL _playing;
    BOOL _prepared;
    float _volume;
    float _pan;
    float _rate;
    BOOL _enableRate;
    NSInteger _numberOfLoops;
    AudioUnit _outputUnit;
    AVAudioFrameCount _renderCursor;
}

static OSStatus av_player_render_cb(
    void *inRefCon,
    AudioUnitRenderActionFlags *ioActionFlags,
    const AudioTimeStamp *inTimeStamp,
    UInt32 inBusNumber,
    UInt32 inNumberFrames,
    AudioBufferList *ioData)
{
    (void)ioActionFlags; (void)inTimeStamp; (void)inBusNumber;
    AVAudioPlayer *player = (__bridge AVAudioPlayer *)inRefCon;
    if (!player || !ioData) return noErr;
    for (UInt32 b = 0; b < ioData->mNumberBuffers; b++) {
        if (ioData->mBuffers[b].mData) {
            memset(ioData->mBuffers[b].mData, 0, ioData->mBuffers[b].mDataByteSize);
        }
    }
    return noErr;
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
    _format = file.processingFormat;
    _volume = 1.0f;
    _pan = 0.0f;
    _rate = 1.0f;
    _duration = (_format.sampleRate > 0.0) ? ((double)file.length / _format.sampleRate) : 0.0;

    AVAudioFrameCount cap = (AVAudioFrameCount)(file.length > 0 ? file.length : 1);
    _pcmBuffer = [[AVAudioPCMBuffer alloc] initWithPCMFormat:_format frameCapacity:cap];
    if (_pcmBuffer && file.length > 0) {
        [file readIntoBuffer:_pcmBuffer error:nil];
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
    [[NSFileManager defaultManager] removeItemAtURL:tmpURL error:nil];
    if (self) {
        _data = [data copy];
        _url = nil;
    }
    return self;
}

- (void)dealloc {
    [self stop];
    if (_outputUnit) {
        AudioUnitUninitialize(_outputUnit);
        AudioComponentInstanceDispose(_outputUnit);
        _outputUnit = NULL;
    }
}

- (BOOL)prepareToPlay {
    if (_prepared) return YES;
    AudioComponentDescription desc;
    memset(&desc, 0, sizeof(desc));
    desc.componentType = kAudioUnitType_Output;
    desc.componentSubType = kAudioUnitSubType_DefaultOutput;
    desc.componentManufacturer = kAudioUnitManufacturer_Apple;
    AudioComponent comp = AudioComponentFindNext(NULL, &desc);
    if (comp) {
        AudioUnit au = NULL;
        if (AudioComponentInstanceNew(comp, &au) == noErr && au != NULL) {
            AURenderCallbackStruct cb = { av_player_render_cb, (__bridge void *)self };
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
    _playStartWall = av_monotonic_seconds();
    _playStartOffset = _currentTime;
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
    if (_outputUnit) {
        AudioOutputUnitStop(_outputUnit);
    }
}

- (void)stop {
    if (_playing) {
        _playing = NO;
        if (_outputUnit) {
            AudioOutputUnitStop(_outputUnit);
        }
    }
    _currentTime = 0.0;
    _renderCursor = 0;
}

- (BOOL)isPlaying {
    if (_playing && _duration > 0.0) {
        double elapsed = _playStartOffset + (av_monotonic_seconds() - _playStartWall) * (_enableRate ? _rate : 1.0);
        if (_numberOfLoops == 0 && elapsed >= _duration) {
            _playing = NO;
            _currentTime = 0.0;
            if (_outputUnit) AudioOutputUnitStop(_outputUnit);
        }
    }
    return _playing;
}

- (NSTimeInterval)currentTime {
    if (!_playing) return _currentTime;
    double elapsed = _playStartOffset + (av_monotonic_seconds() - _playStartWall) * (_enableRate ? _rate : 1.0);
    if (_duration > 0.0 && elapsed >= _duration) {
        if (_numberOfLoops == 0) {
            return _duration;
        }
        return fmod(elapsed, _duration);
    }
    return elapsed;
}

- (void)setCurrentTime:(NSTimeInterval)currentTime {
    if (currentTime < 0.0) currentTime = 0.0;
    if (_duration > 0.0 && currentTime > _duration) currentTime = _duration;
    _currentTime = currentTime;
    _playStartOffset = currentTime;
    _playStartWall = av_monotonic_seconds();
}

- (NSUInteger)numberOfChannels { return (NSUInteger)_format.channelCount; }
- (NSTimeInterval)duration { return _duration; }
- (NSURL *)url { return _url; }
- (NSData *)data { return _data; }
- (float)volume { return _volume; }
- (void)setVolume:(float)volume { _volume = volume; }
- (float)pan { return _pan; }
- (void)setPan:(float)pan { _pan = pan; }
- (BOOL)enableRate { return _enableRate; }
- (void)setEnableRate:(BOOL)enableRate { _enableRate = enableRate; }
- (float)rate { return _rate; }
- (void)setRate:(float)rate { _rate = rate > 0.0f ? rate : 1.0f; }
- (NSInteger)numberOfLoops { return _numberOfLoops; }
- (void)setNumberOfLoops:(NSInteger)numberOfLoops { _numberOfLoops = numberOfLoops; }
- (NSDictionary *)settings { return _format.settings; }
- (AVAudioFormat *)format { return _format; }

@end

/* ========================================================================
 * AVAudioNode / AVAudioMixerNode / AVAudioPlayerNode / AVAudioEngine
 * ======================================================================== */

@interface AVAudioNode ()
@property (nonatomic, readwrite, weak) AVAudioEngine *engine;
@property (nonatomic, strong) NSMutableDictionary *inputFormats;
@property (nonatomic, strong) NSMutableDictionary *outputFormats;
@end

@implementation AVAudioNode

- (instancetype)init {
    self = [super init];
    if (self) {
        _inputFormats = [[NSMutableDictionary alloc] init];
        _outputFormats = [[NSMutableDictionary alloc] init];
        AVAudioFormat *def = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:44100.0 channels:2];
        _outputFormats[@0] = def;
        _inputFormats[@0] = def;
    }
    return self;
}

- (NSUInteger)numberOfInputs { return 1; }
- (NSUInteger)numberOfOutputs { return 1; }

- (AVAudioFormat *)outputFormatForBus:(AVAudioNodeBus)bus {
    return _outputFormats[@(bus)] ?: _outputFormats[@0];
}

- (AVAudioFormat *)inputFormatForBus:(AVAudioNodeBus)bus {
    return _inputFormats[@(bus)] ?: _inputFormats[@0];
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

@implementation AVAudioMixerNode {
    float _outputVolume;
    AVAudioNodeBus _nextBus;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _outputVolume = 1.0f;
        _nextBus = 0;
    }
    return self;
}

- (float)outputVolume { return _outputVolume; }
- (void)setOutputVolume:(float)outputVolume { _outputVolume = outputVolume; }
- (AVAudioNodeBus)nextAvailableInputBus { return _nextBus++; }

@end

@implementation AVAudioPlayerNode {
    BOOL _playing;
    float _volume;
    NSMutableArray *_scheduledBuffers;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _volume = 1.0f;
        _scheduledBuffers = [[NSMutableArray alloc] init];
    }
    return self;
}

- (NSUInteger)numberOfInputs { return 0; }
- (NSUInteger)numberOfOutputs { return 1; }

- (void)scheduleBuffer:(AVAudioPCMBuffer *)buffer completionHandler:(void (^)(void))completionHandler {
    [self scheduleBuffer:buffer atTime:nil options:0 completionHandler:completionHandler];
}

- (void)scheduleBuffer:(AVAudioPCMBuffer *)buffer
                atTime:(AVAudioTime *)when
               options:(AVAudioPlayerNodeBufferOptions)options
     completionHandler:(void (^)(void))completionHandler {
    (void)when; (void)options;
    if (buffer) {
        [_scheduledBuffers addObject:buffer];
    }
    if (completionHandler) {
        completionHandler();
    }
}

- (void)scheduleFile:(AVAudioFile *)file
              atTime:(AVAudioTime *)when
   completionHandler:(void (^)(void))completionHandler {
    (void)when;
    if (file && file.length > 0) {
        AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:file.processingFormat
                                                              frameCapacity:(AVAudioFrameCount)file.length];
        if (buf && [file readIntoBuffer:buf error:nil]) {
            [_scheduledBuffers addObject:buf];
        }
    }
    if (completionHandler) {
        completionHandler();
    }
}

- (void)play { _playing = YES; }
- (void)pause { _playing = NO; }
- (void)stop {
    _playing = NO;
    [_scheduledBuffers removeAllObjects];
}
- (BOOL)isPlaying { return _playing; }
- (float)volume { return _volume; }
- (void)setVolume:(float)volume { _volume = volume; }

@end

@implementation AVAudioEngine {
    NSMutableSet *_nodes;
    AVAudioOutputNode *_outputNode;
    AVAudioMixerNode *_mainMixerNode;
    BOOL _running;
    BOOL _prepared;
    AudioUnit _mixerUnit;
    AudioUnit _outputUnit;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _nodes = [[NSMutableSet alloc] init];
        _outputNode = [[AVAudioOutputNode alloc] init];
        _outputNode.engine = self;
        _mainMixerNode = [[AVAudioMixerNode alloc] init];
        _mainMixerNode.engine = self;
        [_nodes addObject:_outputNode];
        [_nodes addObject:_mainMixerNode];
    }
    return self;
}

- (void)dealloc {
    [self stop];
    if (_outputUnit) {
        AudioUnitUninitialize(_outputUnit);
        AudioComponentInstanceDispose(_outputUnit);
    }
    if (_mixerUnit) {
        AudioUnitUninitialize(_mixerUnit);
        AudioComponentInstanceDispose(_mixerUnit);
    }
}

- (AVAudioOutputNode *)outputNode { return _outputNode; }
- (AVAudioMixerNode *)mainMixerNode { return _mainMixerNode; }
- (BOOL)isRunning { return _running; }
- (NSSet *)attachedNodes { return [_nodes copy]; }

- (void)attachNode:(AVAudioNode *)node {
    if (!node) return;
    node.engine = self;
    [_nodes addObject:node];
}

- (void)detachNode:(AVAudioNode *)node {
    if (!node || node == _outputNode || node == _mainMixerNode) return;
    node.engine = nil;
    [_nodes removeObject:node];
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
    AudioComponentDescription mdesc;
    memset(&mdesc, 0, sizeof(mdesc));
    mdesc.componentType = kAudioUnitType_Mixer;
    mdesc.componentSubType = kAudioUnitSubType_MultiChannelMixer;
    mdesc.componentManufacturer = kAudioUnitManufacturer_Apple;
    AudioComponent mcomp = AudioComponentFindNext(NULL, &mdesc);
    if (mcomp && AudioComponentInstanceNew(mcomp, &_mixerUnit) == noErr && _mixerUnit) {
        AudioUnitInitialize(_mixerUnit);
    }

    AudioComponentDescription odesc;
    memset(&odesc, 0, sizeof(odesc));
    odesc.componentType = kAudioUnitType_Output;
    odesc.componentSubType = kAudioUnitSubType_DefaultOutput;
    odesc.componentManufacturer = kAudioUnitManufacturer_Apple;
    AudioComponent ocomp = AudioComponentFindNext(NULL, &odesc);
    if (ocomp && AudioComponentInstanceNew(ocomp, &_outputUnit) == noErr && _outputUnit) {
        AudioUnitInitialize(_outputUnit);
    }
    _prepared = YES;
}

- (BOOL)startAndReturnError:(NSError **)outError {
    (void)outError;
    if (!_prepared) [self prepare];
    if (_outputUnit) {
        AudioOutputUnitStart(_outputUnit);
    }
    _running = YES;
    return YES;
}

- (void)pause {
    if (!_running) return;
    if (_outputUnit) AudioOutputUnitStop(_outputUnit);
    _running = NO;
}

- (void)stop {
    if (_outputUnit) AudioOutputUnitStop(_outputUnit);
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
