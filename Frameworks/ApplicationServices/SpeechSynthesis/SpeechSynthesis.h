/* SPDX-License-Identifier: MPL-2.0 */
#ifndef SPEECHSYNTHESIS_H
#define SPEECHSYNTHESIS_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>

#ifndef __MACTYPES__
typedef SInt32 Fixed;
typedef unsigned char Str15[16];
typedef unsigned char Str31[32];
typedef unsigned char Str63[64];
typedef const unsigned char *ConstStr255Param;
typedef char *Ptr;
typedef Ptr *Handle;
#ifndef __EDEN_SREFCON_DEFINED
#define __EDEN_SREFCON_DEFINED
typedef void *SRefCon;
#endif
#ifndef __EDEN_NUMVERSION_DEFINED
#define __EDEN_NUMVERSION_DEFINED
struct NumVersion {
    unsigned char nonRelRev;
    unsigned char stage;
    unsigned char minorAndBugRev;
    unsigned char majorRev;
};
#endif
#endif

#pragma pack(push, 2)

enum {
    kTextToSpeechSynthType       = 'ttsc',
    kTextToSpeechVoiceType       = 'ttvd',
    kTextToSpeechVoiceFileType   = 'ttvf',
    kTextToSpeechVoiceBundleType = 'ttvb'
};

enum {
    kNoEndingProsody    = 1,
    kNoSpeechInterrupt  = 2,
    kPreflightThenPause = 4
};

enum {
    kImmediate     = 0,
    kEndOfWord     = 1,
    kEndOfSentence = 2
};

enum {
    soStatus                   = 'stat',
    soErrors                   = 'erro',
    soInputMode                = 'inpt',
    soCharacterMode            = 'char',
    soNumberMode               = 'nmbr',
    soRate                     = 'rate',
    soPitchBase                = 'pbas',
    soPitchMod                 = 'pmod',
    soVolume                   = 'volm',
    soSynthType                = 'vers',
    soRecentSync               = 'sync',
    soPhonemeSymbols           = 'phsy',
    soCurrentVoice             = 'cvox',
    soCommandDelimiter         = 'dlim',
    soReset                    = 'rset',
    soCurrentA5                = 'myA5',
    soRefCon                   = 'refc',
    soTextDoneCallBack         = 'tdcb',
    soSpeechDoneCallBack       = 'sdcb',
    soSyncCallBack             = 'sycb',
    soErrorCallBack            = 'ercb',
    soPhonemeCallBack          = 'phcb',
    soWordCallBack             = 'wdcb',
    soSynthExtension           = 'xtnd',
    soSoundOutput              = 'sndo',
    soOutputToFileWithCFURL    = 'opaf',
    soOutputToExtAudioFile     = 'opax',
    soOutputToAudioDevice      = 'opad',
    soPhonemeOptions           = 'popt'
};

enum {
    modeText     = 'TEXT',
    modePhonemes = 'PHON',
    modeTune     = 'TUNE',
    modeNormal   = 'NORM',
    modeLiteral  = 'LTRL'
};

enum {
    soVoiceDescription = 'info',
    soVoiceFile        = 'fref'
};

enum {
    kSpeechGenerateTune      = 1,
    kSpeechRelativePitch     = 2,
    kSpeechRelativeDuration  = 4,
    kSpeechShowSyllables     = 8
};

enum {
    kNeuter = 0,
    kMale   = 1,
    kFemale = 2
};

struct SpeechChannelRecord {
    long data[1];
};
typedef struct SpeechChannelRecord SpeechChannelRecord;
typedef SpeechChannelRecord *SpeechChannel;

typedef struct VoiceSpec {
    OSType creator;
    OSType id;
} VoiceSpec;
typedef VoiceSpec *VoiceSpecPtr;

typedef struct NumVersionEden {
    unsigned char nonRelRev;
    unsigned char stage;
    unsigned char minorAndBugRev;
    unsigned char majorRev;
} NumVersionEden;

struct VoiceDescription {
    SInt32      length;
    VoiceSpec   voice;
    SInt32      version;
    Str63       name;
    Str255      comment;
    SInt16      gender;
    SInt16      age;
    SInt16      script;
    SInt16      language;
    SInt16      region;
    SInt32      reserved[4];
};
typedef struct VoiceDescription VoiceDescription;

struct SpeechStatusInfo {
    Boolean outputBusy;
    Boolean outputPaused;
    long    inputBytesLeft;
    SInt16  phonemeCode;
};
typedef struct SpeechStatusInfo SpeechStatusInfo;

struct SpeechErrorInfo {
    SInt16 count;
    OSErr  oldest;
    long   oldPos;
    OSErr  newest;
    long   newPos;
};
typedef struct SpeechErrorInfo SpeechErrorInfo;

struct SpeechVersionInfo {
    OSType synthType;
    OSType synthSubType;
    OSType synthManufacturer;
    SInt32 synthFlags;
    struct NumVersion synthVersion;
};
typedef struct SpeechVersionInfo SpeechVersionInfo;

struct PhonemeInfo {
    SInt16 opcode;
    Str15  phStr;
    Str31  exampleStr;
    SInt16 hiliteStart;
    SInt16 hiliteEnd;
};
typedef struct PhonemeInfo PhonemeInfo;

struct DelimiterInfo {
    Byte startDelimiter[2];
    Byte endDelimiter[2];
};
typedef struct DelimiterInfo DelimiterInfo;

extern CFStringRef const kSpeechStatusProperty;
extern CFStringRef const kSpeechErrorsProperty;
extern CFStringRef const kSpeechInputModeProperty;
extern CFStringRef const kSpeechCharacterModeProperty;
extern CFStringRef const kSpeechNumberModeProperty;
extern CFStringRef const kSpeechRateProperty;
extern CFStringRef const kSpeechPitchBaseProperty;
extern CFStringRef const kSpeechPitchModProperty;
extern CFStringRef const kSpeechVolumeProperty;
extern CFStringRef const kSpeechSynthesizerInfoProperty;
extern CFStringRef const kSpeechRecentSyncProperty;
extern CFStringRef const kSpeechPhonemeSymbolsProperty;
extern CFStringRef const kSpeechCurrentVoiceProperty;
extern CFStringRef const kSpeechCommandDelimiterProperty;
extern CFStringRef const kSpeechResetProperty;
extern CFStringRef const kSpeechOutputToFileURLProperty;
extern CFStringRef const kSpeechOutputToExtAudioFileProperty;
extern CFStringRef const kSpeechOutputToAudioDeviceProperty;
extern CFStringRef const kSpeechOutputToFileDescriptorProperty;
extern CFStringRef const kSpeechAudioOutputFormatProperty;
extern CFStringRef const kSpeechOutputChannelMapProperty;
extern CFStringRef const kSpeechRefConProperty;
extern CFStringRef const kSpeechTextDoneCallBack;
extern CFStringRef const kSpeechSpeechDoneCallBack;
extern CFStringRef const kSpeechSyncCallBack;
extern CFStringRef const kSpeechPhonemeCallBack;
extern CFStringRef const kSpeechErrorCFCallBack;
extern CFStringRef const kSpeechWordCFCallBack;
extern CFStringRef const kSpeechPhonemeOptionsProperty;
extern CFStringRef const kSpeechAudioUnitProperty;
extern CFStringRef const kSpeechAudioGraphProperty;
extern CFStringRef const kSpeechSynthExtensionProperty;
extern CFStringRef const kSpeechModeText;
extern CFStringRef const kSpeechModePhoneme;
extern CFStringRef const kSpeechModeTune;
extern CFStringRef const kSpeechModeNormal;
extern CFStringRef const kSpeechModeLiteral;
extern CFStringRef const kSpeechNoEndingProsody;
extern CFStringRef const kSpeechNoSpeechInterrupt;
extern CFStringRef const kSpeechPreflightThenPause;
extern CFStringRef const kSpeechStatusOutputBusy;
extern CFStringRef const kSpeechStatusOutputPaused;
extern CFStringRef const kSpeechStatusNumberOfCharactersLeft;
extern CFStringRef const kSpeechStatusPhonemeCode;
extern CFStringRef const kSpeechErrorCount;
extern CFStringRef const kSpeechErrorOldest;
extern CFStringRef const kSpeechErrorOldestCharacterOffset;
extern CFStringRef const kSpeechErrorNewest;
extern CFStringRef const kSpeechErrorNewestCharacterOffset;
extern CFStringRef const kSpeechSynthesizerInfoIdentifier;
extern CFStringRef const kSpeechSynthesizerInfoManufacturer;
extern CFStringRef const kSpeechSynthesizerInfoVersion;

extern struct NumVersion SpeechManagerVersion(void);
extern OSErr MakeVoiceSpec(OSType creator, OSType id, VoiceSpec *voice);
extern OSErr CountVoices(SInt16 *numVoices);
extern OSErr GetIndVoice(SInt16 index, VoiceSpec *voice);
extern OSErr GetVoiceDescription(const VoiceSpec *voice, VoiceDescription *info, long infoLength);
extern OSErr GetVoiceInfo(const VoiceSpec *voice, OSType selector, void *voiceInfo);
extern OSErr NewSpeechChannel(VoiceSpec *voice, SpeechChannel *chan);
extern OSErr DisposeSpeechChannel(SpeechChannel chan);
extern OSErr SpeakCFString(SpeechChannel chan, CFStringRef aString, CFDictionaryRef options);
extern OSErr StopSpeech(SpeechChannel chan);
extern OSErr StopSpeechAt(SpeechChannel chan, SInt32 whereToStop);
extern OSErr PauseSpeechAt(SpeechChannel chan, SInt32 whereToPause);
extern OSErr ContinueSpeech(SpeechChannel chan);
extern SInt16 SpeechBusy(void);
extern SInt16 SpeechBusySystemWide(void);
extern OSErr SetSpeechRate(SpeechChannel chan, Fixed rate);
extern OSErr GetSpeechRate(SpeechChannel chan, Fixed *rate);
extern OSErr SetSpeechPitch(SpeechChannel chan, Fixed pitch);
extern OSErr GetSpeechPitch(SpeechChannel chan, Fixed *pitch);
extern OSErr SetSpeechInfo(SpeechChannel chan, OSType selector, const void *speechInfo);
extern OSErr GetSpeechInfo(SpeechChannel chan, OSType selector, void *speechInfo);
extern OSErr TextToPhonemes(SpeechChannel chan, const void *textBuf,
                            unsigned long textBytes, Handle phonemeBuf,
                            long *phonemeBytes);
extern OSErr CopyPhonemesFromText(SpeechChannel chan, CFStringRef text,
                                  CFStringRef *phonemes);
extern OSErr CopySpeechProperty(SpeechChannel chan, CFStringRef property,
                                CFTypeRef *object);
extern OSErr SetSpeechProperty(SpeechChannel chan, CFStringRef property,
                               CFTypeRef object);
extern OSErr SpeechSynthesisRegisterModuleURL(CFURLRef url);
extern OSErr SpeechSynthesisUnregisterModuleURL(CFURLRef url);

#pragma pack(pop)

#endif /* SPEECHSYNTHESIS_H */
