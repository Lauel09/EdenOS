/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ExtAudioFile.c -- Clean-room ExtAudioFile implementation piping
 * AudioFile -> AudioConverter with exact packet seeking and priming-frame skip.
 */

#include "AudioToolbox.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define EAF_MAX_CHANNELS 8U
#define EAF_PKT_BATCH    64U

struct OpaqueExtAudioFile {
    AudioFileID                 af;
    bool                        owns_af;
    bool                        for_writing;

    AudioStreamBasicDescription file_asbd;
    AudioStreamBasicDescription client_asbd;
    bool                        has_client_asbd;

    AudioConverterRef           converter;

    UInt64                      packet_count;
    UInt32                      max_packet_size;
    SInt64                      file_length_frames;
    SInt32                      priming_frames;

    uint8_t                    *magic_cookie;
    UInt32                      magic_cookie_size;

    /* Read cursor state */
    SInt64                      current_file_frame;
    SInt64                      next_packet;
    UInt32                      skip_file_frames;

    /* Staging buffer for AudioConverter input callback */
    uint8_t                    *io_buf;
    UInt32                      io_buf_cap;
    AudioStreamPacketDescription pkt_descs[EAF_PKT_BATCH];

    /* Write cursor */
    SInt64                      write_packet;
};

static OSStatus eaf_ensure_converter(struct OpaqueExtAudioFile *ef) {
    if (ef->converter) return noErr;
    if (ef->for_writing) {
        if (!ef->has_client_asbd) ef->client_asbd = ef->file_asbd;
        return AudioConverterNew(&ef->client_asbd, &ef->file_asbd, &ef->converter);
    }

    if (!ef->has_client_asbd) {
        if (ef->file_asbd.mFormatID == kAudioFormatLinearPCM) {
            ef->client_asbd = ef->file_asbd;
        } else {
            memset(&ef->client_asbd, 0, sizeof(ef->client_asbd));
            ef->client_asbd.mSampleRate       = ef->file_asbd.mSampleRate;
            ef->client_asbd.mFormatID         = kAudioFormatLinearPCM;
            ef->client_asbd.mFormatFlags      = kAudioFormatFlagsNativeFloatPacked;
            ef->client_asbd.mFramesPerPacket  = 1;
            ef->client_asbd.mChannelsPerFrame = ef->file_asbd.mChannelsPerFrame;
            ef->client_asbd.mBitsPerChannel   = 32;
            ef->client_asbd.mBytesPerFrame    = ef->file_asbd.mChannelsPerFrame * 4U;
            ef->client_asbd.mBytesPerPacket   = ef->client_asbd.mBytesPerFrame;
        }
        ef->has_client_asbd = true;
    }

    OSStatus st = AudioConverterNew(&ef->file_asbd, &ef->client_asbd, &ef->converter);
    if (st != noErr) return st;

    if (ef->magic_cookie && ef->magic_cookie_size > 0) {
        st = AudioConverterSetProperty(ef->converter,
                                       kAudioConverterDecompressionMagicCookie,
                                       ef->magic_cookie_size,
                                       ef->magic_cookie);
        if (st != noErr) {
            AudioConverterDispose(ef->converter);
            ef->converter = NULL;
            return st;
        }
    }
    return noErr;
}

static OSStatus eaf_converter_input_proc(AudioConverterRef ac,
                                         UInt32 *ioNumberDataPackets,
                                         AudioBufferList *ioData,
                                         AudioStreamPacketDescription **outDataPacketDescription,
                                         void *inUserData) {
    (void)ac;
    struct OpaqueExtAudioFile *ef = (struct OpaqueExtAudioFile *)inUserData;
    if (!ef || (UInt64)ef->next_packet >= ef->packet_count) {
        *ioNumberDataPackets = 0;
        if (ioData && ioData->mNumberBuffers >= 1) {
            ioData->mBuffers[0].mData = NULL;
            ioData->mBuffers[0].mDataByteSize = 0;
        }
        return noErr;
    }

    UInt32 req_pkts = *ioNumberDataPackets;
    if (ef->file_asbd.mFormatID == kAudioFormatLinearPCM) {
        if (req_pkts > 2048U) req_pkts = 2048U;
    } else {
        if (req_pkts > EAF_PKT_BATCH) req_pkts = EAF_PKT_BATCH;
    }

    UInt32 max_psz = ef->max_packet_size ? ef->max_packet_size : 4096U;
    UInt32 need_bytes = req_pkts * max_psz;
    if (need_bytes > ef->io_buf_cap) {
        uint8_t *nb = (uint8_t *)realloc(ef->io_buf, need_bytes);
        if (!nb) return kAudioFileUnspecifiedError;
        ef->io_buf = nb;
        ef->io_buf_cap = need_bytes;
    }

    UInt32 got_bytes = ef->io_buf_cap;
    UInt32 got_pkts  = req_pkts;
    AudioStreamPacketDescription *descs = (ef->file_asbd.mFormatID == kAudioFormatLinearPCM)
                                          ? NULL : ef->pkt_descs;

    OSStatus st = AudioFileReadPacketData(ef->af, false, &got_bytes, descs,
                                          ef->next_packet, &got_pkts, ef->io_buf);
    if (st != noErr && st != kAudioFileEndOfFileError) {
        *ioNumberDataPackets = 0;
        return st;
    }

    ef->next_packet += got_pkts;
    *ioNumberDataPackets = got_pkts;
    ioData->mBuffers[0].mData = ef->io_buf;
    ioData->mBuffers[0].mDataByteSize = got_bytes;
    if (outDataPacketDescription) {
        *outDataPacketDescription = descs;
    }
    return noErr;
}

static OSStatus eaf_discard_client_frames(struct OpaqueExtAudioFile *ef, UInt32 nframes) {
    if (nframes == 0) return noErr;
    UInt32 ch = ef->client_asbd.mChannelsPerFrame;
    bool non_inter = (ef->client_asbd.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 stride = ef->client_asbd.mBytesPerFrame
                    ? (non_inter ? ef->client_asbd.mBytesPerFrame : ef->client_asbd.mBytesPerFrame / ch)
                    : ((ef->client_asbd.mBitsPerChannel + 7U) / 8U);

    UInt32 chunk = 512U;
    size_t buf_bytes = (size_t)chunk * stride * (non_inter ? 1U : ch);
    uint8_t *scratch = (uint8_t *)calloc(non_inter ? ch : 1U, buf_bytes);
    if (!scratch) return kAudioFileUnspecifiedError;

    uint8_t abl_mem[sizeof(AudioBufferList) + EAF_MAX_CHANNELS * sizeof(AudioBuffer)];
    AudioBufferList *abl = (AudioBufferList *)abl_mem;

    UInt32 rem = nframes;
    OSStatus st = noErr;
    while (rem > 0) {
        UInt32 step = (rem > chunk) ? chunk : rem;
        abl->mNumberBuffers = non_inter ? ch : 1U;
        for (UInt32 b = 0; b < abl->mNumberBuffers; b++) {
            abl->mBuffers[b].mNumberChannels = non_inter ? 1U : ch;
            abl->mBuffers[b].mDataByteSize   = (UInt32)(step * stride * (non_inter ? 1U : ch));
            abl->mBuffers[b].mData           = scratch + b * buf_bytes;
        }
        UInt32 got = step;
        st = AudioConverterFillComplexBuffer(ef->converter, eaf_converter_input_proc, ef,
                                             &got, abl, NULL);
        if (st != noErr || got == 0) break;
        rem -= got;
    }
    free(scratch);
    return st;
}

static OSStatus eaf_init_from_audiofile(AudioFileID af, bool owns_af, bool for_writing,
                                        ExtAudioFileRef *outExtAudioFile) {
    struct OpaqueExtAudioFile *ef = (struct OpaqueExtAudioFile *)calloc(1, sizeof(*ef));
    if (!ef) return kAudioFileUnspecifiedError;

    ef->af          = af;
    ef->owns_af     = owns_af;
    ef->for_writing = for_writing;

    UInt32 sz = sizeof(ef->file_asbd);
    OSStatus st = AudioFileGetProperty(af, kAudioFilePropertyDataFormat, &sz, &ef->file_asbd);
    if (st != noErr) { free(ef); return st; }

    sz = sizeof(ef->packet_count);
    AudioFileGetProperty(af, kAudioFilePropertyAudioDataPacketCount, &sz, &ef->packet_count);
    sz = sizeof(ef->max_packet_size);
    AudioFileGetProperty(af, kAudioFilePropertyMaximumPacketSize, &sz, &ef->max_packet_size);

    UInt32 kuki_sz = 0;
    if (AudioFileGetPropertyInfo(af, kAudioFilePropertyMagicCookieData, &kuki_sz, NULL) == noErr && kuki_sz > 0) {
        ef->magic_cookie = (uint8_t *)malloc(kuki_sz);
        if (ef->magic_cookie) {
            if (AudioFileGetProperty(af, kAudioFilePropertyMagicCookieData, &kuki_sz, ef->magic_cookie) == noErr) {
                ef->magic_cookie_size = kuki_sz;
            }
        }
    }

    AudioFilePacketTableInfo pti;
    sz = sizeof(pti);
    if (AudioFileGetProperty(af, kAudioFilePropertyPacketTableInfo, &sz, &pti) == noErr) {
        ef->priming_frames     = pti.mPrimingFrames;
        ef->file_length_frames = pti.mNumberValidFrames;
    } else {
        UInt32 fpp = ef->file_asbd.mFramesPerPacket ? ef->file_asbd.mFramesPerPacket : 1U;
        ef->priming_frames     = 0;
        ef->file_length_frames = (SInt64)(ef->packet_count * fpp);
    }

    if (!for_writing && ef->priming_frames > 0) {
        UInt32 fpp = ef->file_asbd.mFramesPerPacket ? ef->file_asbd.mFramesPerPacket : 1U;
        ef->next_packet      = ef->priming_frames / (SInt64)fpp;
        ef->skip_file_frames = (UInt32)(ef->priming_frames % (SInt64)fpp);
    }

    *outExtAudioFile = ef;
    return noErr;
}

/* ---- Public ExtAudioFile API ---- */

OSStatus ExtAudioFileOpenURL(CFURLRef inURL, ExtAudioFileRef *outExtAudioFile) {
    if (!inURL || !outExtAudioFile) return kExtAudioFileError_InvalidDataFormat;
    *outExtAudioFile = NULL;
    AudioFileID af = NULL;
    OSStatus st = AudioFileOpenURL(inURL, kAudioFileReadPermission, 0, &af);
    if (st != noErr) return st;
    st = eaf_init_from_audiofile(af, true, false, outExtAudioFile);
    if (st != noErr) AudioFileClose(af);
    return st;
}

OSStatus ExtAudioFileWrapAudioFileID(AudioFileID inFileID,
                                     Boolean inForWriting,
                                     ExtAudioFileRef *outExtAudioFile) {
    if (!inFileID || !outExtAudioFile) return kExtAudioFileError_InvalidDataFormat;
    *outExtAudioFile = NULL;
    return eaf_init_from_audiofile(inFileID, false, inForWriting != 0, outExtAudioFile);
}

OSStatus ExtAudioFileCreateWithURL(CFURLRef inURL,
                                   AudioFileTypeID inFileType,
                                   const AudioStreamBasicDescription *inStreamDesc,
                                   const AudioChannelLayout *inChannelLayout,
                                   UInt32 inFlags,
                                   ExtAudioFileRef *outExtAudioFile) {
    (void)inChannelLayout;
    if (!inURL || !inStreamDesc || !outExtAudioFile) return kExtAudioFileError_InvalidDataFormat;
    *outExtAudioFile = NULL;
    AudioFileID af = NULL;
    OSStatus st = AudioFileCreateWithURL(inURL, inFileType, inStreamDesc, inFlags, &af);
    if (st != noErr) return st;
    st = eaf_init_from_audiofile(af, true, true, outExtAudioFile);
    if (st != noErr) AudioFileClose(af);
    return st;
}

OSStatus ExtAudioFileDispose(ExtAudioFileRef inExtAudioFile) {
    if (!inExtAudioFile) return noErr;
    struct OpaqueExtAudioFile *ef = inExtAudioFile;
    if (ef->converter) AudioConverterDispose(ef->converter);
    if (ef->owns_af && ef->af) AudioFileClose(ef->af);
    free(ef->magic_cookie);
    free(ef->io_buf);
    free(ef);
    return noErr;
}

OSStatus ExtAudioFileGetPropertyInfo(ExtAudioFileRef inExtAudioFile,
                                     ExtAudioFilePropertyID inPropertyID,
                                     UInt32 *outSize,
                                     Boolean *outWritable) {
    if (!inExtAudioFile) return kExtAudioFileError_InvalidProperty;
    UInt32 sz = 0;
    Boolean wr = 0;
    switch (inPropertyID) {
        case kExtAudioFileProperty_FileDataFormat:
            sz = sizeof(AudioStreamBasicDescription); break;
        case kExtAudioFileProperty_ClientDataFormat:
            sz = sizeof(AudioStreamBasicDescription); wr = 1; break;
        case kExtAudioFileProperty_FileLengthFrames:
            sz = sizeof(SInt64); break;
        case kExtAudioFileProperty_AudioFile:
            sz = sizeof(AudioFileID); break;
        case kExtAudioFileProperty_AudioConverter:
            sz = sizeof(AudioConverterRef); break;
        case kExtAudioFileProperty_FileMaxPacketSize:
        case kExtAudioFileProperty_ClientMaxPacketSize:
            sz = sizeof(UInt32); break;
        default:
            return kExtAudioFileError_InvalidProperty;
    }
    if (outSize) *outSize = sz;
    if (outWritable) *outWritable = wr;
    return noErr;
}

OSStatus ExtAudioFileGetProperty(ExtAudioFileRef inExtAudioFile,
                                 ExtAudioFilePropertyID inPropertyID,
                                 UInt32 *ioPropertyDataSize,
                                 void *outPropertyData) {
    if (!inExtAudioFile || !ioPropertyDataSize || !outPropertyData) {
        return kExtAudioFileError_InvalidProperty;
    }
    struct OpaqueExtAudioFile *ef = inExtAudioFile;
    UInt32 need = 0;
    OSStatus st = ExtAudioFileGetPropertyInfo(ef, inPropertyID, &need, NULL);
    if (st != noErr) return st;
    if (*ioPropertyDataSize < need) return kExtAudioFileError_InvalidPropertySize;

    switch (inPropertyID) {
        case kExtAudioFileProperty_FileDataFormat:
            *(AudioStreamBasicDescription *)outPropertyData = ef->file_asbd;
            break;
        case kExtAudioFileProperty_ClientDataFormat:
            if (!ef->has_client_asbd) eaf_ensure_converter(ef);
            *(AudioStreamBasicDescription *)outPropertyData = ef->client_asbd;
            break;
        case kExtAudioFileProperty_FileLengthFrames:
            *(SInt64 *)outPropertyData = ef->file_length_frames;
            break;
        case kExtAudioFileProperty_AudioFile:
            *(AudioFileID *)outPropertyData = ef->af;
            break;
        case kExtAudioFileProperty_AudioConverter:
            eaf_ensure_converter(ef);
            *(AudioConverterRef *)outPropertyData = ef->converter;
            break;
        case kExtAudioFileProperty_FileMaxPacketSize:
            *(UInt32 *)outPropertyData = ef->max_packet_size;
            break;
        case kExtAudioFileProperty_ClientMaxPacketSize:
            if (!ef->has_client_asbd) eaf_ensure_converter(ef);
            *(UInt32 *)outPropertyData = ef->client_asbd.mBytesPerPacket
                ? ef->client_asbd.mBytesPerPacket
                : (ef->client_asbd.mChannelsPerFrame * ((ef->client_asbd.mBitsPerChannel + 7U) / 8U));
            break;
        default:
            return kExtAudioFileError_InvalidProperty;
    }
    *ioPropertyDataSize = need;
    return noErr;
}

OSStatus ExtAudioFileSetProperty(ExtAudioFileRef inExtAudioFile,
                                 ExtAudioFilePropertyID inPropertyID,
                                 UInt32 inPropertyDataSize,
                                 const void *inPropertyData) {
    if (!inExtAudioFile || !inPropertyData) return kExtAudioFileError_InvalidProperty;
    struct OpaqueExtAudioFile *ef = inExtAudioFile;

    if (inPropertyID == kExtAudioFileProperty_ClientDataFormat) {
        if (inPropertyDataSize < sizeof(AudioStreamBasicDescription)) {
            return kExtAudioFileError_InvalidPropertySize;
        }
        const AudioStreamBasicDescription *cfmt = (const AudioStreamBasicDescription *)inPropertyData;
        if (cfmt->mFormatID != kAudioFormatLinearPCM) {
            return kExtAudioFileError_NonPCMClientFormat;
        }
        ef->client_asbd     = *cfmt;
        ef->has_client_asbd = true;
        if (ef->converter) {
            AudioConverterDispose(ef->converter);
            ef->converter = NULL;
        }
        return eaf_ensure_converter(ef);
    }
    if (inPropertyID == kExtAudioFileProperty_ClientChannelLayout ||
        inPropertyID == kExtAudioFileProperty_ConverterConfig) {
        return noErr;
    }
    return kExtAudioFileError_InvalidProperty;
}

OSStatus ExtAudioFileSeek(ExtAudioFileRef inExtAudioFile, SInt64 inFrameOffset) {
    if (!inExtAudioFile) return kExtAudioFileError_InvalidSeek;
    struct OpaqueExtAudioFile *ef = inExtAudioFile;
    if (ef->for_writing) return kExtAudioFileError_InvalidOperationOrder;
    if (inFrameOffset < 0 || inFrameOffset > ef->file_length_frames) {
        return kExtAudioFileError_InvalidSeek;
    }

    UInt32 fpp = ef->file_asbd.mFramesPerPacket ? ef->file_asbd.mFramesPerPacket : 1U;
    SInt64 raw_frame = inFrameOffset + ef->priming_frames;
    ef->next_packet        = raw_frame / (SInt64)fpp;
    ef->skip_file_frames   = (UInt32)(raw_frame % (SInt64)fpp);
    ef->current_file_frame = inFrameOffset;

    if (ef->converter) {
        AudioConverterReset(ef->converter);
    }
    return noErr;
}

OSStatus ExtAudioFileTell(ExtAudioFileRef inExtAudioFile, SInt64 *outFrameOffset) {
    if (!inExtAudioFile || !outFrameOffset) return kExtAudioFileError_InvalidProperty;
    *outFrameOffset = inExtAudioFile->current_file_frame;
    return noErr;
}

OSStatus ExtAudioFileRead(ExtAudioFileRef inExtAudioFile,
                          UInt32 *ioNumberFrames,
                          AudioBufferList *ioData) {
    if (!inExtAudioFile || !ioNumberFrames || !ioData) return kExtAudioFileError_InvalidDataFormat;
    struct OpaqueExtAudioFile *ef = inExtAudioFile;
    if (ef->for_writing) return kExtAudioFileError_InvalidOperationOrder;

    OSStatus st = eaf_ensure_converter(ef);
    if (st != noErr) { *ioNumberFrames = 0; return st; }

    if (ef->current_file_frame >= ef->file_length_frames) {
        *ioNumberFrames = 0;
        return noErr;
    }

    double rate_ratio = ef->client_asbd.mSampleRate / ef->file_asbd.mSampleRate;
    if (ef->skip_file_frames > 0) {
        UInt32 skip_client = (UInt32)llround((double)ef->skip_file_frames * rate_ratio);
        ef->skip_file_frames = 0;
        st = eaf_discard_client_frames(ef, skip_client);
        if (st != noErr) { *ioNumberFrames = 0; return st; }
    }

    /* Clamp requested client frames to remaining valid file frames */
    SInt64 rem_file = ef->file_length_frames - ef->current_file_frame;
    SInt64 max_client = (SInt64)llround((double)rem_file * rate_ratio);
    if (max_client <= 0) {
        *ioNumberFrames = 0;
        return noErr;
    }

    UInt32 req = *ioNumberFrames;
    if ((SInt64)req > max_client) req = (UInt32)max_client;

    UInt32 got = req;
    st = AudioConverterFillComplexBuffer(ef->converter, eaf_converter_input_proc, ef,
                                         &got, ioData, NULL);
    if (st != noErr) {
        *ioNumberFrames = 0;
        return st;
    }

    SInt64 adv_file = (SInt64)llround((double)got / rate_ratio);
    ef->current_file_frame += adv_file;
    if (ef->current_file_frame > ef->file_length_frames) {
        ef->current_file_frame = ef->file_length_frames;
    }
    *ioNumberFrames = got;
    return noErr;
}

OSStatus ExtAudioFileWrite(ExtAudioFileRef inExtAudioFile,
                           UInt32 inNumberFrames,
                           const AudioBufferList *ioData) {
    if (!inExtAudioFile || !ioData) return kExtAudioFileError_InvalidDataFormat;
    struct OpaqueExtAudioFile *ef = inExtAudioFile;
    if (!ef->for_writing) return kExtAudioFileError_InvalidOperationOrder;
    if (inNumberFrames == 0) return noErr;

    OSStatus st = eaf_ensure_converter(ef);
    if (st != noErr) return st;

    /* Fast path when client format matches file LPCM format */
    if (ef->file_asbd.mFormatID == kAudioFormatLinearPCM &&
        memcmp(&ef->file_asbd, &ef->client_asbd, sizeof(AudioStreamBasicDescription)) == 0 &&
        ioData->mNumberBuffers >= 1 && ioData->mBuffers[0].mData) {
        UInt32 nbytes = inNumberFrames * ef->file_asbd.mBytesPerFrame;
        UInt32 npkts  = inNumberFrames;
        st = AudioFileWritePackets(ef->af, false, nbytes, NULL, ef->write_packet,
                                   &npkts, ioData->mBuffers[0].mData);
        if (st == noErr) {
            ef->write_packet       += npkts;
            ef->file_length_frames += npkts;
            ef->current_file_frame += npkts;
        }
        return st;
    }

    /* Convert client -> file format */
    UInt32 out_bpf = ef->file_asbd.mBytesPerFrame ? ef->file_asbd.mBytesPerFrame : 8U;
    double ratio = ef->file_asbd.mSampleRate / ef->client_asbd.mSampleRate;
    UInt32 est_out = (UInt32)ceil((double)inNumberFrames * ratio) + 16U;
    UInt32 out_bytes = est_out * out_bpf;
    uint8_t *out_buf = (uint8_t *)malloc(out_bytes);
    if (!out_buf) return kAudioFileUnspecifiedError;

    UInt32 conv_bytes = out_bytes;
    st = AudioConverterConvertBuffer(ef->converter, ioData->mBuffers[0].mDataByteSize,
                                     ioData->mBuffers[0].mData, &conv_bytes, out_buf);
    if (st == noErr && conv_bytes > 0) {
        UInt32 npkts = conv_bytes / out_bpf;
        st = AudioFileWritePackets(ef->af, false, conv_bytes, NULL, ef->write_packet,
                                   &npkts, out_buf);
        if (st == noErr) {
            ef->write_packet       += npkts;
            ef->file_length_frames += npkts;
            ef->current_file_frame += npkts;
        }
    }
    free(out_buf);
    return st;
}
