/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioToolbox.h -- Clean-room AudioToolbox public interface.
 *
 * Covers AudioFile (WAV/CAF), AudioConverter (LPCM/Resampler/ALAC),
 * ExtAudioFile, AudioComponent, and AudioUnit (HALOutput/DefaultOutput/
 * SystemOutput/MultiChannelMixer). Constants, error codes, and struct
 * layouts match the macOS SDK (AudioToolbox.framework/Headers).
 */

#ifndef EDEN_AUDIOTOOLBOX_H
#define EDEN_AUDIOTOOLBOX_H

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

#ifndef AT_EXTERN
#define AT_EXTERN extern __attribute__((visibility("default")))
#endif

#ifndef __MACTYPES__
typedef int64_t  SInt64;
typedef uint32_t OSType;
#endif

#ifndef noErr
#define noErr ((OSStatus)0)
#endif

/* ---- Additional CoreAudio Base Types ---- */

#if !defined(CoreAudioTypes_CoreAudioBaseTypes_h)
enum {
    kAudioFormatMPEG4AAC      = 'aac ',
    kAudioFormatMPEGLayer1    = '.mp1',
    kAudioFormatMPEGLayer2    = '.mp2',
    kAudioFormatMPEGLayer3    = '.mp3',
    kAudioFormatAppleLossless = 'alac',
    kAudioFormatFLAC          = 'flac',
    kAudioFormatOpus          = 'opus'
};

enum {
    kAppleLosslessFormatFlag_16BitSourceData = 1,
    kAppleLosslessFormatFlag_20BitSourceData = 2,
    kAppleLosslessFormatFlag_24BitSourceData = 3,
    kAppleLosslessFormatFlag_32BitSourceData = 4
};

typedef struct AudioStreamPacketDescription {
    SInt64 mStartOffset;
    UInt32 mVariableFramesInPacket;
    UInt32 mDataByteSize;
} AudioStreamPacketDescription;
#endif

/* ========================================================================
 * 1. AudioFile API (SDK: AudioToolbox/AudioFile.h)
 * ======================================================================== */

typedef struct OpaqueAudioFileID *AudioFileID;
typedef UInt32 AudioFileTypeID;
typedef UInt32 AudioFilePropertyID;
typedef SInt8  AudioFilePermissions;
typedef UInt32 AudioFileFlags;

enum {
    kAudioFileAIFFType     = 'AIFF',
    kAudioFileAIFCType     = 'AIFC',
    kAudioFileWAVEType     = 'WAVE',
    kAudioFileCAFType      = 'caff',
    kAudioFileMP3Type      = 'MPG3',
    kAudioFileMP2Type      = 'MPG2',
    kAudioFileMP1Type      = 'MPG1',
    kAudioFileM4AType      = 'm4af',
    kAudioFileMPEG4Type    = 'mp4f',
    kAudioFileAAC_ADTSType = 'adts',
    kAudioFileFLACType     = 'flac'
};

enum {
    kAudioFileReadPermission      = 0x01,
    kAudioFileWritePermission     = 0x02,
    kAudioFileReadWritePermission = 0x03
};

enum {
    kAudioFileFlags_EraseFile              = 1,
    kAudioFileFlags_DontPageAlignAudioData = 2
};

enum {
    kAudioFileUnspecifiedError                = 'wht?',
    kAudioFileUnsupportedFileTypeError        = 'typ?',
    kAudioFileUnsupportedDataFormatError      = 'fmt?',
    kAudioFileUnsupportedPropertyError        = 'pty?',
    kAudioFileBadPropertySizeError            = '!siz',
    kAudioFilePermissionsError                = 'prm?',
    kAudioFileNotOptimizedError               = 'optm',
    kAudioFileInvalidChunkError               = 'chk?',
    kAudioFileDoesNotAllow64BitDataSizeError  = 'off?',
    kAudioFileInvalidPacketOffsetError        = 'pck?',
    kAudioFileInvalidFileError                = 'dta?',
    kAudioFileOperationNotSupportedError      = 0x6F703F3F,
    kAudioFileEndOfFileError                  = -39,
    kAudioFilePositionError                   = -40,
    kAudioFileFileNotFoundError               = -43
};

enum {
    kAudioFilePropertyFileFormat           = 'ffmt',
    kAudioFilePropertyDataFormat           = 'dfmt',
    kAudioFilePropertyIsOptimized          = 'optm',
    kAudioFilePropertyMagicCookieData      = 'mgic',
    kAudioFilePropertyAudioDataByteCount   = 'bcnt',
    kAudioFilePropertyAudioDataPacketCount = 'pcnt',
    kAudioFilePropertyMaximumPacketSize    = 'psze',
    kAudioFilePropertyDataOffset           = 'doff',
    kAudioFilePropertyChannelLayout        = 'cmap',
    kAudioFilePropertyDeferSizeUpdates     = 'dszu',
    kAudioFilePropertyDataFormatName       = 'fnme',
    kAudioFilePropertyPacketTableInfo      = 'pnfo',
    kAudioFilePropertyFormatList           = 'flst',
    kAudioFilePropertyPacketSizeUpperBound = 'pkub',
    kAudioFilePropertyBitRate              = 'brat'
};

typedef struct AudioFilePacketTableInfo {
    SInt64 mNumberValidFrames;
    SInt32 mPrimingFrames;
    SInt32 mRemainderFrames;
} AudioFilePacketTableInfo;

typedef OSStatus (*AudioFile_ReadProc)(
    void   *inClientData,
    SInt64  inPosition,
    UInt32  requestCount,
    void   *buffer,
    UInt32 *actualCount);

typedef OSStatus (*AudioFile_WriteProc)(
    void       *inClientData,
    SInt64      inPosition,
    UInt32      requestCount,
    const void *buffer,
    UInt32     *actualCount);

typedef SInt64 (*AudioFile_GetSizeProc)(void *inClientData);

typedef OSStatus (*AudioFile_SetSizeProc)(void *inClientData, SInt64 inSize);

AT_EXTERN OSStatus AudioFileCreateWithURL(
    CFURLRef                           inFileRef,
    AudioFileTypeID                    inFileType,
    const AudioStreamBasicDescription *inFormat,
    AudioFileFlags                     inFlags,
    AudioFileID                       *outAudioFile);

AT_EXTERN OSStatus AudioFileInitializeWithCallbacks(
    void                              *inClientData,
    AudioFile_ReadProc                 inReadFunc,
    AudioFile_WriteProc                inWriteFunc,
    AudioFile_GetSizeProc              inGetSizeFunc,
    AudioFile_SetSizeProc              inSetSizeFunc,
    AudioFileTypeID                    inFileType,
    const AudioStreamBasicDescription *inFormat,
    AudioFileFlags                     inFlags,
    AudioFileID                       *outAudioFile);

AT_EXTERN OSStatus AudioFileOpenURL(
    CFURLRef             inFileRef,
    AudioFilePermissions inPermissions,
    AudioFileTypeID      inFileTypeHint,
    AudioFileID         *outAudioFile);

AT_EXTERN OSStatus AudioFileOpenWithCallbacks(
    void                 *inClientData,
    AudioFile_ReadProc    inReadFunc,
    AudioFile_WriteProc   inWriteFunc,
    AudioFile_GetSizeProc inGetSizeFunc,
    AudioFile_SetSizeProc inSetSizeFunc,
    AudioFileTypeID       inFileTypeHint,
    AudioFileID          *outAudioFile);

AT_EXTERN OSStatus AudioFileClose(AudioFileID inAudioFile);

AT_EXTERN OSStatus AudioFileGetPropertyInfo(
    AudioFileID         inAudioFile,
    AudioFilePropertyID inPropertyID,
    UInt32             *outDataSize,
    UInt32             *isWritable);

AT_EXTERN OSStatus AudioFileGetProperty(
    AudioFileID         inAudioFile,
    AudioFilePropertyID inPropertyID,
    UInt32             *ioDataSize,
    void               *outPropertyData);

AT_EXTERN OSStatus AudioFileSetProperty(
    AudioFileID         inAudioFile,
    AudioFilePropertyID inPropertyID,
    UInt32              inDataSize,
    const void         *inPropertyData);

AT_EXTERN OSStatus AudioFileReadBytes(
    AudioFileID inAudioFile,
    Boolean     inUseCache,
    SInt64      inStartingByte,
    UInt32     *ioNumBytes,
    void       *outBuffer);

AT_EXTERN OSStatus AudioFileWriteBytes(
    AudioFileID inAudioFile,
    Boolean     inUseCache,
    SInt64      inStartingByte,
    UInt32     *ioNumBytes,
    const void *inBuffer);

AT_EXTERN OSStatus AudioFileReadPacketData(
    AudioFileID                   inAudioFile,
    Boolean                       inUseCache,
    UInt32                       *ioNumBytes,
    AudioStreamPacketDescription *outPacketDescriptions,
    SInt64                        inStartingPacket,
    UInt32                       *ioNumPackets,
    void                         *outBuffer);

AT_EXTERN OSStatus AudioFileReadPackets(
    AudioFileID                   inAudioFile,
    Boolean                       inUseCache,
    UInt32                       *outNumBytes,
    AudioStreamPacketDescription *outPacketDescriptions,
    SInt64                        inStartingPacket,
    UInt32                       *ioNumPackets,
    void                         *outBuffer);

AT_EXTERN OSStatus AudioFileWritePackets(
    AudioFileID                         inAudioFile,
    Boolean                             inUseCache,
    UInt32                              inNumBytes,
    const AudioStreamPacketDescription *inPacketDescriptions,
    SInt64                              inStartingPacket,
    UInt32                             *ioNumPackets,
    const void                         *inBuffer);

/* ========================================================================
 * 2. AudioConverter API (SDK: AudioToolbox/AudioConverter.h)
 * ======================================================================== */

typedef struct OpaqueAudioConverter *AudioConverterRef;
typedef UInt32 AudioConverterPropertyID;

enum {
    kAudioConverterPropertyMaximumOutputPacketSize    = 'xops',
    kAudioConverterPropertyCalculateInputBufferSize   = 'cibs',
    kAudioConverterPropertyCalculateOutputBufferSize  = 'cobs',
    kAudioConverterDecompressionMagicCookie           = 'dmgc',
    kAudioConverterCompressionMagicCookie             = 'cmgc',
    kAudioConverterChannelMap                         = 'chmp',
    kAudioConverterSampleRateConverterQuality         = 'srcq',
    kAudioConverterSampleRateConverterComplexity      = 'srca',
    kAudioConverterEncodeBitRate                      = 'brat',
    kAudioConverterPrimeInfo                          = 'prim',
    kAudioConverterCurrentInputStreamDescription      = 'acid',
    kAudioConverterCurrentOutputStreamDescription     = 'acod'
};

enum {
    kAudioConverterSampleRateConverterComplexity_Linear    = 'line',
    kAudioConverterSampleRateConverterComplexity_Normal    = 'norm',
    kAudioConverterSampleRateConverterComplexity_Mastering = 'bats'
};

enum {
    kAudioConverterQuality_Max    = 0x7F,
    kAudioConverterQuality_High   = 0x60,
    kAudioConverterQuality_Medium = 0x40,
    kAudioConverterQuality_Low    = 0x20,
    kAudioConverterQuality_Min    = 0
};

enum {
    kAudioConverterErr_FormatNotSupported             = 'fmt?',
    kAudioConverterErr_OperationNotSupported          = 0x6F703F3F,
    kAudioConverterErr_PropertyNotSupported           = 'prop',
    kAudioConverterErr_InvalidInputSize               = 'insz',
    kAudioConverterErr_InvalidOutputSize              = 'otsz',
    kAudioConverterErr_UnspecifiedError               = 'what',
    kAudioConverterErr_BadPropertySizeError           = '!siz',
    kAudioConverterErr_RequiresPacketDescriptionsError = '!pkd',
    kAudioConverterErr_InputSampleRateOutOfRange      = '!isr',
    kAudioConverterErr_OutputSampleRateOutOfRange     = '!osr'
};

typedef struct AudioConverterPrimeInfo {
    UInt32 leadingFrames;
    UInt32 trailingFrames;
} AudioConverterPrimeInfo;

typedef OSStatus (*AudioConverterComplexInputDataProc)(
    AudioConverterRef              inAudioConverter,
    UInt32                        *ioNumberDataPackets,
    AudioBufferList               *ioData,
    AudioStreamPacketDescription **outDataPacketDescription,
    void                          *inUserData);

AT_EXTERN OSStatus AudioConverterNew(
    const AudioStreamBasicDescription *inSourceFormat,
    const AudioStreamBasicDescription *inDestinationFormat,
    AudioConverterRef                 *outAudioConverter);

AT_EXTERN OSStatus AudioConverterDispose(AudioConverterRef inAudioConverter);

AT_EXTERN OSStatus AudioConverterReset(AudioConverterRef inAudioConverter);

AT_EXTERN OSStatus AudioConverterGetPropertyInfo(
    AudioConverterRef        inAudioConverter,
    AudioConverterPropertyID inPropertyID,
    UInt32                  *outSize,
    Boolean                 *outWritable);

AT_EXTERN OSStatus AudioConverterGetProperty(
    AudioConverterRef        inAudioConverter,
    AudioConverterPropertyID inPropertyID,
    UInt32                  *ioPropertyDataSize,
    void                    *outPropertyData);

AT_EXTERN OSStatus AudioConverterSetProperty(
    AudioConverterRef        inAudioConverter,
    AudioConverterPropertyID inPropertyID,
    UInt32                   inPropertyDataSize,
    const void              *inPropertyData);

AT_EXTERN OSStatus AudioConverterConvertBuffer(
    AudioConverterRef inAudioConverter,
    UInt32            inInputDataSize,
    const void       *inInputData,
    UInt32           *ioOutputDataSize,
    void             *outOutputData);

AT_EXTERN OSStatus AudioConverterFillComplexBuffer(
    AudioConverterRef                  inAudioConverter,
    AudioConverterComplexInputDataProc inInputDataProc,
    void                              *inInputDataProcUserData,
    UInt32                            *ioOutputDataPacketSize,
    AudioBufferList                   *outOutputData,
    AudioStreamPacketDescription      *outPacketDescription);

/* ========================================================================
 * 3. ExtAudioFile API (SDK: AudioToolbox/ExtendedAudioFile.h)
 * ======================================================================== */

typedef struct OpaqueExtAudioFile *ExtAudioFileRef;
typedef UInt32 ExtAudioFilePropertyID;

enum {
    kExtAudioFileProperty_FileDataFormat      = 'ffmt',
    kExtAudioFileProperty_FileChannelLayout   = 'fclo',
    kExtAudioFileProperty_ClientDataFormat    = 'cfmt',
    kExtAudioFileProperty_ClientChannelLayout = 'cclo',
    kExtAudioFileProperty_AudioConverter      = 'acnv',
    kExtAudioFileProperty_AudioFile           = 'afil',
    kExtAudioFileProperty_FileMaxPacketSize   = 'fmps',
    kExtAudioFileProperty_ClientMaxPacketSize = 'cmps',
    kExtAudioFileProperty_FileLengthFrames    = '#frm',
    kExtAudioFileProperty_ConverterConfig     = 'accf'
};

enum {
    kExtAudioFileError_InvalidProperty          = -66561,
    kExtAudioFileError_InvalidPropertySize      = -66562,
    kExtAudioFileError_NonPCMClientFormat       = -66563,
    kExtAudioFileError_InvalidChannelMap        = -66564,
    kExtAudioFileError_InvalidOperationOrder    = -66565,
    kExtAudioFileError_InvalidDataFormat        = -66566,
    kExtAudioFileError_MaxPacketSizeUnknown     = -66567,
    kExtAudioFileError_InvalidSeek              = -66568,
    kExtAudioFileError_AsyncWriteTooLarge       = -66569,
    kExtAudioFileError_AsyncWriteBufferOverflow = -66570
};

AT_EXTERN OSStatus ExtAudioFileOpenURL(
    CFURLRef         inURL,
    ExtAudioFileRef *outExtAudioFile);

AT_EXTERN OSStatus ExtAudioFileWrapAudioFileID(
    AudioFileID      inFileID,
    Boolean          inForWriting,
    ExtAudioFileRef *outExtAudioFile);

AT_EXTERN OSStatus ExtAudioFileCreateWithURL(
    CFURLRef                           inURL,
    AudioFileTypeID                    inFileType,
    const AudioStreamBasicDescription *inStreamDesc,
    const AudioChannelLayout          *inChannelLayout,
    UInt32                             inFlags,
    ExtAudioFileRef                   *outExtAudioFile);

AT_EXTERN OSStatus ExtAudioFileDispose(ExtAudioFileRef inExtAudioFile);

AT_EXTERN OSStatus ExtAudioFileRead(
    ExtAudioFileRef  inExtAudioFile,
    UInt32          *ioNumberFrames,
    AudioBufferList *ioData);

AT_EXTERN OSStatus ExtAudioFileWrite(
    ExtAudioFileRef        inExtAudioFile,
    UInt32                 inNumberFrames,
    const AudioBufferList *ioData);

AT_EXTERN OSStatus ExtAudioFileSeek(
    ExtAudioFileRef inExtAudioFile,
    SInt64          inFrameOffset);

AT_EXTERN OSStatus ExtAudioFileTell(
    ExtAudioFileRef inExtAudioFile,
    SInt64         *outFrameOffset);

AT_EXTERN OSStatus ExtAudioFileGetPropertyInfo(
    ExtAudioFileRef        inExtAudioFile,
    ExtAudioFilePropertyID inPropertyID,
    UInt32                *outSize,
    Boolean               *outWritable);

AT_EXTERN OSStatus ExtAudioFileGetProperty(
    ExtAudioFileRef        inExtAudioFile,
    ExtAudioFilePropertyID inPropertyID,
    UInt32                *ioPropertyDataSize,
    void                  *outPropertyData);

AT_EXTERN OSStatus ExtAudioFileSetProperty(
    ExtAudioFileRef        inExtAudioFile,
    ExtAudioFilePropertyID inPropertyID,
    UInt32                 inPropertyDataSize,
    const void            *inPropertyData);

/* ========================================================================
 * 4. AudioComponent & AudioUnit API (SDK: AudioComponent.h, AUComponent.h)
 * ======================================================================== */

typedef struct OpaqueAudioComponent *AudioComponent;
typedef struct ComponentInstanceRecord *AudioComponentInstance;
typedef AudioComponentInstance AudioUnit;

typedef UInt32  AudioUnitPropertyID;
typedef UInt32  AudioUnitScope;
typedef UInt32  AudioUnitElement;
typedef UInt32  AudioUnitParameterID;
typedef Float32 AudioUnitParameterValue;
typedef UInt32  AudioUnitRenderActionFlags;

typedef struct AudioComponentDescription {
    OSType componentType;
    OSType componentSubType;
    OSType componentManufacturer;
    UInt32 componentFlags;
    UInt32 componentFlagsMask;
} AudioComponentDescription;

enum {
    kAudioUnitType_Output          = 'auou',
    kAudioUnitType_FormatConverter = 'aufc',
    kAudioUnitType_Mixer           = 'aumx'
};

enum {
    kAudioUnitManufacturer_Apple = 'appl'
};

enum {
    kAudioUnitSubType_GenericOutput     = 'genr',
    kAudioUnitSubType_HALOutput         = 'ahal',
    kAudioUnitSubType_DefaultOutput     = 'def ',
    kAudioUnitSubType_SystemOutput      = 'sys ',
    kAudioUnitSubType_AUConverter       = 'conv',
    kAudioUnitSubType_Varispeed         = 'vari',
    kAudioUnitSubType_MultiChannelMixer = 'mcmx'
};

enum {
    kVarispeedParam_PlaybackRate  = 0,
    kVarispeedParam_PlaybackCents = 1
};

enum {
    kAudioUnitScope_Global = 0,
    kAudioUnitScope_Input  = 1,
    kAudioUnitScope_Output = 2,
    kAudioUnitScope_Group  = 3,
    kAudioUnitScope_Part   = 4
};

enum {
    kAudioUnitRenderAction_PreRender       = (1U << 2),
    kAudioUnitRenderAction_PostRender      = (1U << 3),
    kAudioUnitRenderAction_OutputIsSilence = (1U << 4)
};

enum {
    kAudioUnitErr_InvalidProperty       = -10879,
    kAudioUnitErr_InvalidParameter      = -10878,
    kAudioUnitErr_InvalidElement        = -10877,
    kAudioUnitErr_NoConnection          = -10876,
    kAudioUnitErr_FailedInitialization  = -10875,
    kAudioUnitErr_TooManyFramesToProcess = -10874,
    kAudioUnitErr_InvalidFile           = -10871,
    kAudioUnitErr_FormatNotSupported    = -10868,
    kAudioUnitErr_Uninitialized         = -10867,
    kAudioUnitErr_InvalidScope          = -10866,
    kAudioUnitErr_PropertyNotWritable   = -10865,
    kAudioUnitErr_InvalidPropertyValue  = -10851
};

enum {
    kAudioUnitProperty_MakeConnection         = 1,
    kAudioUnitProperty_SampleRate             = 2,
    kAudioUnitProperty_StreamFormat           = 8,
    kAudioUnitProperty_ElementCount           = 11,
    kAudioUnitProperty_Latency                = 12,
    kAudioUnitProperty_SupportedNumChannels   = 13,
    kAudioUnitProperty_MaximumFramesPerSlice  = 14,
    kAudioUnitProperty_AudioChannelLayout     = 19,
    kAudioUnitProperty_SetRenderCallback      = 23,
    kAudioOutputUnitProperty_CurrentDevice    = 2000,
    kAudioOutputUnitProperty_ChannelMap       = 2002,
    kAudioOutputUnitProperty_EnableIO         = 2003,
    kAudioOutputUnitProperty_SetInputCallback = 2005,
    kAudioOutputUnitProperty_HasIO            = 2006
};

enum {
    kMultiChannelMixerParam_Volume = 0,
    kMultiChannelMixerParam_Enable = 1,
    kMultiChannelMixerParam_Pan    = 2,
    kHALOutputParam_Volume         = 14
};

typedef OSStatus (*AURenderCallback)(
    void                       *inRefCon,
    AudioUnitRenderActionFlags *ioActionFlags,
    const AudioTimeStamp       *inTimeStamp,
    UInt32                      inBusNumber,
    UInt32                      inNumberFrames,
    AudioBufferList            *ioData);

typedef struct AURenderCallbackStruct {
    AURenderCallback inputProc;
    void            *inputProcRefCon;
} AURenderCallbackStruct;

typedef struct AudioUnitConnection {
    AudioUnit sourceAudioUnit;
    UInt32    sourceOutputNumber;
    UInt32    destInputNumber;
} AudioUnitConnection;

AT_EXTERN AudioComponent AudioComponentFindNext(
    AudioComponent                   inComponent,
    const AudioComponentDescription *inDesc);

AT_EXTERN UInt32 AudioComponentCount(const AudioComponentDescription *inDesc);

AT_EXTERN OSStatus AudioComponentCopyName(
    AudioComponent inComponent,
    CFStringRef   *outName);

AT_EXTERN OSStatus AudioComponentGetDescription(
    AudioComponent             inComponent,
    AudioComponentDescription *outDesc);

AT_EXTERN OSStatus AudioComponentGetVersion(
    AudioComponent inComponent,
    UInt32        *outVersion);

AT_EXTERN OSStatus AudioComponentInstanceNew(
    AudioComponent          inComponent,
    AudioComponentInstance *outInstance);

AT_EXTERN OSStatus AudioComponentInstanceDispose(AudioComponentInstance inInstance);

AT_EXTERN AudioComponent AudioComponentInstanceGetComponent(AudioComponentInstance inInstance);

AT_EXTERN OSStatus AudioUnitInitialize(AudioUnit inUnit);
AT_EXTERN OSStatus AudioUnitUninitialize(AudioUnit inUnit);
AT_EXTERN OSStatus AudioUnitReset(
    AudioUnit        inUnit,
    AudioUnitScope   inScope,
    AudioUnitElement inElement);

AT_EXTERN OSStatus AudioUnitGetPropertyInfo(
    AudioUnit           inUnit,
    AudioUnitPropertyID inID,
    AudioUnitScope      inScope,
    AudioUnitElement    inElement,
    UInt32             *outDataSize,
    Boolean            *outWritable);

AT_EXTERN OSStatus AudioUnitGetProperty(
    AudioUnit           inUnit,
    AudioUnitPropertyID inID,
    AudioUnitScope      inScope,
    AudioUnitElement    inElement,
    void               *outData,
    UInt32             *ioDataSize);

AT_EXTERN OSStatus AudioUnitSetProperty(
    AudioUnit           inUnit,
    AudioUnitPropertyID inID,
    AudioUnitScope      inScope,
    AudioUnitElement    inElement,
    const void         *inData,
    UInt32              inDataSize);

AT_EXTERN OSStatus AudioUnitGetParameter(
    AudioUnit                inUnit,
    AudioUnitParameterID     inID,
    AudioUnitScope           inScope,
    AudioUnitElement         inElement,
    AudioUnitParameterValue *outValue);

AT_EXTERN OSStatus AudioUnitSetParameter(
    AudioUnit               inUnit,
    AudioUnitParameterID    inID,
    AudioUnitScope          inScope,
    AudioUnitElement        inElement,
    AudioUnitParameterValue inValue,
    UInt32                  inBufferOffsetInFrames);

AT_EXTERN OSStatus AudioUnitRender(
    AudioUnit                   inUnit,
    AudioUnitRenderActionFlags *ioActionFlags,
    const AudioTimeStamp       *inTimeStamp,
    UInt32                      inOutputBusNumber,
    UInt32                      inNumberFrames,
    AudioBufferList            *ioData);

AT_EXTERN OSStatus AudioOutputUnitStart(AudioUnit ci);
AT_EXTERN OSStatus AudioOutputUnitStop(AudioUnit ci);

AT_EXTERN OSStatus AudioUnitAddRenderNotify(
    AudioUnit        inUnit,
    AURenderCallback inProc,
    void            *inProcUserData);

AT_EXTERN OSStatus AudioUnitRemoveRenderNotify(
    AudioUnit        inUnit,
    AURenderCallback inProc,
    void            *inProcUserData);

typedef void (*AudioUnitPropertyListenerProc)(
    void               *inRefCon,
    AudioUnit           inUnit,
    AudioUnitPropertyID inID,
    AudioUnitScope      inScope,
    AudioUnitElement    inElement);

AT_EXTERN OSStatus AudioUnitAddPropertyListener(
    AudioUnit                     inUnit,
    AudioUnitPropertyID           inID,
    AudioUnitPropertyListenerProc inProc,
    void                         *inProcUserData);

AT_EXTERN OSStatus AudioUnitRemovePropertyListenerWithUserData(
    AudioUnit                     inUnit,
    AudioUnitPropertyID           inID,
    AudioUnitPropertyListenerProc inProc,
    void                         *inProcUserData);

/* ========================================================================
 * 5. AUGraph API (SDK: AudioToolbox/AUGraph.h)
 * ======================================================================== */

typedef struct OpaqueAUGraph *AUGraph;
typedef SInt32 AUNode;

enum {
    kAUGraphErr_NodeNotFound             = -10860,
    kAUGraphErr_InvalidConnection        = -10861,
    kAUGraphErr_OutputNodeErr            = -10862,
    kAUGraphErr_CannotDoInCurrentContext = -10863,
    kAUGraphErr_InvalidAudioUnit         = -10864
};

AT_EXTERN OSStatus NewAUGraph(AUGraph *outGraph);
AT_EXTERN OSStatus DisposeAUGraph(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphAddNode(
    AUGraph                          inGraph,
    const AudioComponentDescription *inDescription,
    AUNode                          *outNode);
AT_EXTERN OSStatus AUGraphRemoveNode(AUGraph inGraph, AUNode inNode);
AT_EXTERN OSStatus AUGraphGetNodeCount(AUGraph inGraph, UInt32 *outNumberOfNodes);
AT_EXTERN OSStatus AUGraphGetIndNode(AUGraph inGraph, UInt32 inIndex, AUNode *outNode);
AT_EXTERN OSStatus AUGraphNodeInfo(
    AUGraph                    inGraph,
    AUNode                     inNode,
    AudioComponentDescription *outDescription,
    AudioUnit                 *outAudioUnit);
AT_EXTERN OSStatus AUGraphConnectNodeInput(
    AUGraph inGraph,
    AUNode  inSourceNode,
    UInt32  inSourceOutputNumber,
    AUNode  inDestNode,
    UInt32  inDestInputNumber);
AT_EXTERN OSStatus AUGraphDisconnectNodeInput(
    AUGraph inGraph,
    AUNode  inDestNode,
    UInt32  inDestInputNumber);
AT_EXTERN OSStatus AUGraphClearConnections(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphSetNodeInputCallback(
    AUGraph                       inGraph,
    AUNode                        inDestNode,
    UInt32                        inDestInputNumber,
    const AURenderCallbackStruct *inInputCallback);
AT_EXTERN OSStatus AUGraphOpen(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphClose(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphInitialize(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphUninitialize(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphStart(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphStop(AUGraph inGraph);
AT_EXTERN OSStatus AUGraphUpdate(AUGraph inGraph, Boolean *outIsUpdated);
AT_EXTERN OSStatus AUGraphIsOpen(AUGraph inGraph, Boolean *outIsOpen);
AT_EXTERN OSStatus AUGraphIsInitialized(AUGraph inGraph, Boolean *outIsInitialized);
AT_EXTERN OSStatus AUGraphIsRunning(AUGraph inGraph, Boolean *outIsRunning);

/* ========================================================================
 * 6. AudioFormat API (SDK: AudioToolbox/AudioFormat.h)
 * ======================================================================== */

typedef UInt32 AudioFormatPropertyID;

#if !defined(CoreAudioTypes_CoreAudioBaseTypes_h) && !defined(__CoreAudioTypes_h__)
enum {
    kAudio_ParamError = -50
};
#endif

enum {
    kAudioFormatProperty_FormatInfo                = 'fmti',
    kAudioFormatProperty_FormatName                = 'fnam',
    kAudioFormatProperty_FormatIsVBR               = 'fvbr',
    kAudioFormatProperty_FormatIsExternallyFramed  = 'fexf',
    kAudioFormatProperty_FormatIsEncrypted         = 'cryp',
    kAudioFormatProperty_BitmapForLayoutTag        = 'bmtg',
    kAudioFormatProperty_NumberOfChannelsForLayout = 'nchm',
    kAudioFormatProperty_ChannelLayoutForTag       = 'cmpl',
    kAudioFormatProperty_TagForChannelLayout       = 'cmpt',
    kAudioFormatProperty_ChannelLayoutName         = 'lonm'
};

enum {
    kAudioFormatUnspecifiedError           = 'what',
    kAudioFormatUnsupportedPropertyError   = 'prop',
    kAudioFormatBadPropertySizeError       = '!siz',
    kAudioFormatBadSpecifierSizeError      = '!spc',
    kAudioFormatUnsupportedDataFormatError = 'fmt?',
    kAudioFormatUnknownFormatError         = '!fmt'
};

#if !defined(CoreAudioTypes_CoreAudioBaseTypes_h) && !defined(__CoreAudioTypes_h__)
enum {
    kAudioChannelLayoutTag_UseChannelDescriptions = (0U << 16) | 0U,
    kAudioChannelLayoutTag_UseChannelBitmap       = (1U << 16) | 0U,
    kAudioChannelLayoutTag_StereoHeadphones       = (102U << 16) | 2U,
    kAudioChannelLayoutTag_Quadraphonic           = (108U << 16) | 4U,
    kAudioChannelLayoutTag_MPEG_1_0               = kAudioChannelLayoutTag_Mono,
    kAudioChannelLayoutTag_MPEG_2_0               = kAudioChannelLayoutTag_Stereo,
    kAudioChannelLayoutTag_MPEG_3_0_A             = (113U << 16) | 3U,
    kAudioChannelLayoutTag_MPEG_5_1_A             = (121U << 16) | 6U,
    kAudioChannelLayoutTag_MPEG_5_1_B             = (122U << 16) | 6U,
    kAudioChannelLayoutTag_MPEG_5_1_C             = (123U << 16) | 6U,
    kAudioChannelLayoutTag_MPEG_5_1_D             = (124U << 16) | 6U,
    kAudioChannelLayoutTag_MPEG_7_1_A             = (126U << 16) | 8U,
    kAudioChannelLayoutTag_MPEG_7_1_C             = (128U << 16) | 8U,
    kAudioChannelLayoutTag_AudioUnit_5_1          = kAudioChannelLayoutTag_MPEG_5_1_A,
    kAudioChannelLayoutTag_AudioUnit_7_1          = kAudioChannelLayoutTag_MPEG_7_1_C,
    kAudioChannelLayoutTag_Unknown                = 0xFFFF0000U
};

enum {
    kAudioChannelLabel_Unknown             = 0xFFFFFFFFU,
    kAudioChannelLabel_Left                = 1,
    kAudioChannelLabel_Right               = 2,
    kAudioChannelLabel_Center              = 3,
    kAudioChannelLabel_LFEScreen           = 4,
    kAudioChannelLabel_LeftSurround        = 5,
    kAudioChannelLabel_RightSurround       = 6,
    kAudioChannelLabel_LeftCenter          = 7,
    kAudioChannelLabel_RightCenter         = 8,
    kAudioChannelLabel_CenterSurround      = 9,
    kAudioChannelLabel_LeftSurroundDirect  = 10,
    kAudioChannelLabel_RightSurroundDirect = 11,
    kAudioChannelLabel_Mono                = 42
};

enum {
    kAudioChannelBit_Left                = (1U << 0),
    kAudioChannelBit_Right               = (1U << 1),
    kAudioChannelBit_Center              = (1U << 2),
    kAudioChannelBit_LFEScreen           = (1U << 3),
    kAudioChannelBit_LeftSurround        = (1U << 4),
    kAudioChannelBit_RightSurround       = (1U << 5),
    kAudioChannelBit_LeftCenter          = (1U << 6),
    kAudioChannelBit_RightCenter         = (1U << 7),
    kAudioChannelBit_CenterSurround      = (1U << 8),
    kAudioChannelBit_LeftSurroundDirect  = (1U << 9),
    kAudioChannelBit_RightSurroundDirect = (1U << 10)
};
#endif

AT_EXTERN OSStatus AudioFormatGetPropertyInfo(
    AudioFormatPropertyID inPropertyID,
    UInt32                inSpecifierSize,
    const void           *inSpecifier,
    UInt32               *outPropertyDataSize);

AT_EXTERN OSStatus AudioFormatGetProperty(
    AudioFormatPropertyID inPropertyID,
    UInt32                inSpecifierSize,
    const void           *inSpecifier,
    UInt32               *ioPropertyDataSize,
    void                 *outPropertyData);

/* ========================================================================
 * 7. MusicDevice API (SDK: AudioToolbox/MusicDevice.h)
 * ======================================================================== */

typedef AudioComponentInstance MusicDeviceComponent;

AT_EXTERN OSStatus MusicDeviceMIDIEvent(
    MusicDeviceComponent inUnit,
    UInt32               inStatus,
    UInt32               inData1,
    UInt32               inData2,
    UInt32               inOffsetSampleFrame);

/* ========================================================================
 * 8. AudioFileStream API (SDK: AudioToolbox/AudioFileStream.h)
 * ======================================================================== */

typedef UInt32 AudioFileStreamPropertyID;
typedef struct OpaqueAudioFileStreamID *AudioFileStreamID;
typedef UInt32 AudioFileStreamPropertyFlags;
typedef UInt32 AudioFileStreamParseFlags;
typedef UInt32 AudioFileStreamSeekFlags;

enum {
    kAudioFileStreamPropertyFlag_PropertyIsCached = 1,
    kAudioFileStreamPropertyFlag_CacheProperty    = 2
};

enum {
    kAudioFileStreamParseFlag_Discontinuity = 1
};

enum {
    kAudioFileStreamSeekFlag_OffsetIsEstimated = 1
};

typedef void (*AudioFileStream_PropertyListenerProc)(
    void                         *inClientData,
    AudioFileStreamID             inAudioFileStream,
    AudioFileStreamPropertyID     inPropertyID,
    AudioFileStreamPropertyFlags *ioFlags);

typedef void (*AudioFileStream_PacketsProc)(
    void                         *inClientData,
    UInt32                        inNumberBytes,
    UInt32                        inNumberPackets,
    const void                   *inInputData,
    AudioStreamPacketDescription *inPacketDescriptions);

enum {
    kAudioFileStreamError_UnsupportedFileType      = 'typ?',
    kAudioFileStreamError_UnsupportedDataFormat    = 'fmt?',
    kAudioFileStreamError_UnsupportedProperty      = 'pty?',
    kAudioFileStreamError_BadPropertySize          = '!siz',
    kAudioFileStreamError_NotOptimized             = 'optm',
    kAudioFileStreamError_InvalidPacketOffset      = 'pck?',
    kAudioFileStreamError_InvalidFile              = 'dta?',
    kAudioFileStreamError_ValueUnknown             = 'unk?',
    kAudioFileStreamError_DataUnavailable          = 'more',
    kAudioFileStreamError_IllegalOperation         = 'nope',
    kAudioFileStreamError_UnspecifiedError         = 'wht?',
    kAudioFileStreamError_DiscontinuityCantRecover = 'dsc!'
};

enum {
    kAudioFileStreamProperty_ReadyToProducePackets     = 'redy',
    kAudioFileStreamProperty_FileFormat                = 'ffmt',
    kAudioFileStreamProperty_DataFormat                = 'dfmt',
    kAudioFileStreamProperty_FormatList                = 'flst',
    kAudioFileStreamProperty_MagicCookieData           = 'mgic',
    kAudioFileStreamProperty_AudioDataByteCount        = 'bcnt',
    kAudioFileStreamProperty_AudioDataPacketCount      = 'pcnt',
    kAudioFileStreamProperty_MaximumPacketSize         = 'psze',
    kAudioFileStreamProperty_DataOffset                = 'doff',
    kAudioFileStreamProperty_ChannelLayout             = 'cmap',
    kAudioFileStreamProperty_PacketToFrame             = 'pkfr',
    kAudioFileStreamProperty_FrameToPacket             = 'frpk',
    kAudioFileStreamProperty_RestrictsRandomAccess     = 'rrap',
    kAudioFileStreamProperty_PacketToRollDistance      = 'pkrl',
    kAudioFileStreamProperty_PreviousIndependentPacket = 'pind',
    kAudioFileStreamProperty_NextIndependentPacket     = 'nind',
    kAudioFileStreamProperty_PacketToDependencyInfo    = 'pkdp',
    kAudioFileStreamProperty_PacketToByte              = 'pkby',
    kAudioFileStreamProperty_ByteToPacket              = 'bypk',
    kAudioFileStreamProperty_PacketTableInfo           = 'pnfo',
    kAudioFileStreamProperty_PacketSizeUpperBound      = 'pkub',
    kAudioFileStreamProperty_AverageBytesPerPacket     = 'abpp',
    kAudioFileStreamProperty_BitRate                   = 'brat',
    kAudioFileStreamProperty_InfoDictionary            = 'info'
};

AT_EXTERN OSStatus AudioFileStreamOpen(
    void                                *inClientData,
    AudioFileStream_PropertyListenerProc inPropertyListenerProc,
    AudioFileStream_PacketsProc          inPacketsProc,
    AudioFileTypeID                      inFileTypeHint,
    AudioFileStreamID                   *outAudioFileStream);

AT_EXTERN OSStatus AudioFileStreamParseBytes(
    AudioFileStreamID         inAudioFileStream,
    UInt32                    inDataByteSize,
    const void               *inData,
    AudioFileStreamParseFlags inFlags);

AT_EXTERN OSStatus AudioFileStreamGetPropertyInfo(
    AudioFileStreamID         inAudioFileStream,
    AudioFileStreamPropertyID inPropertyID,
    UInt32                   *outPropertyDataSize,
    Boolean                  *outWritable);

AT_EXTERN OSStatus AudioFileStreamGetProperty(
    AudioFileStreamID         inAudioFileStream,
    AudioFileStreamPropertyID inPropertyID,
    UInt32                   *ioPropertyDataSize,
    void                     *outPropertyData);

AT_EXTERN OSStatus AudioFileStreamClose(AudioFileStreamID inAudioFileStream);

/* ========================================================================
 * 9. AudioServices API (SDK: AudioToolbox/AudioServices.h)
 * ======================================================================== */

typedef UInt32 SystemSoundID;
typedef UInt32 AudioServicesPropertyID;

enum {
    kAudioServicesNoError                                 = 0,
    kAudioServicesUnsupportedPropertyError                = 'pty?',
    kAudioServicesBadPropertySizeError                    = '!siz',
    kAudioServicesBadSpecifierSizeError                   = '!spc',
    kAudioServicesSystemSoundUnspecifiedError             = -1500,
    kAudioServicesSystemSoundClientTimedOutError          = -1501,
    kAudioServicesSystemSoundExceededMaximumDurationError = -1502
};

enum {
    kSystemSoundID_UserPreferredAlert = 0x00001000,
    kSystemSoundID_FlashScreen        = 0x00000FFE,
    kUserPreferredAlert               = kSystemSoundID_UserPreferredAlert
};

enum {
    kAudioServicesPropertyIsUISound                 = 'isui',
    kAudioServicesPropertyCompletePlaybackIfAppDies = 'ifdi'
};

AT_EXTERN OSStatus AudioServicesCreateSystemSoundID(
    CFURLRef       inFileURL,
    SystemSoundID *outSystemSoundID);

AT_EXTERN OSStatus AudioServicesDisposeSystemSoundID(SystemSoundID inSystemSoundID);

AT_EXTERN void AudioServicesPlayAlertSound(SystemSoundID inSystemSoundID);

AT_EXTERN void AudioServicesPlaySystemSound(SystemSoundID inSystemSoundID);

AT_EXTERN OSStatus AudioServicesGetPropertyInfo(
    AudioServicesPropertyID inPropertyID,
    UInt32 inSpecifierSize,
    const void *inSpecifier,
    UInt32 *outPropertyDataSize,
    Boolean *outWritable);

AT_EXTERN OSStatus AudioServicesGetProperty(
    AudioServicesPropertyID inPropertyID,
    UInt32 inSpecifierSize,
    const void *inSpecifier,
    UInt32 *ioPropertyDataSize,
    void *outPropertyData);

AT_EXTERN OSStatus AudioServicesSetProperty(
    AudioServicesPropertyID inPropertyID,
    UInt32 inSpecifierSize,
    const void *inSpecifier,
    UInt32 inPropertyDataSize,
    const void *inPropertyData);

#if defined(__cplusplus)
}
#endif

#include "AudioQueue.h"

#endif /* EDEN_AUDIOTOOLBOX_H */
