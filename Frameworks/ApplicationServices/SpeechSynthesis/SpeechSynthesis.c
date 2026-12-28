/* SPDX-License-Identifier: MPL-2.0 */
/*
 * SpeechSynthesis.framework -- Speech Synthesis Manager compatibility layer.
 *
 * EdenOS does not currently ship a speech synthesizer or installed voices.
 * CountVoices therefore truthfully reports zero voices (noErr, count 0) while
 * every API that requires a synthesizer or speech channel fails with the
 * documented Speech Manager error noSynthFound (-240) instead of fabricating
 * voice state, timing, callbacks, or output files.
 */
#include "SpeechSynthesis.h"
#include <stddef.h>

#ifndef noErr
#define noErr 0
#endif
#ifndef paramErr
#define paramErr (-50)
#endif
#define noSynthFound (-240)
#define unimpErr     (-4)

struct NumVersion SpeechManagerVersion(void)
{
    struct NumVersion v = {0, 0, 0, 0};
    return v;
}

const CFStringRef kSpeechStatusProperty = CFSTR("stat");
const CFStringRef kSpeechErrorsProperty = CFSTR("erro");
const CFStringRef kSpeechInputModeProperty = CFSTR("inpt");
const CFStringRef kSpeechCharacterModeProperty = CFSTR("char");
const CFStringRef kSpeechNumberModeProperty = CFSTR("nmbr");
const CFStringRef kSpeechRateProperty = CFSTR("rate");
const CFStringRef kSpeechPitchBaseProperty = CFSTR("pbas");
const CFStringRef kSpeechPitchModProperty = CFSTR("pmod");
const CFStringRef kSpeechVolumeProperty = CFSTR("volm");
const CFStringRef kSpeechSynthesizerInfoProperty = CFSTR("vers");
const CFStringRef kSpeechRecentSyncProperty = CFSTR("sync");
const CFStringRef kSpeechPhonemeSymbolsProperty = CFSTR("phsy");
const CFStringRef kSpeechCurrentVoiceProperty = CFSTR("cvox");
const CFStringRef kSpeechCommandDelimiterProperty = CFSTR("dlim");
const CFStringRef kSpeechResetProperty = CFSTR("rset");
const CFStringRef kSpeechOutputToFileURLProperty = CFSTR("opaf");
const CFStringRef kSpeechOutputToExtAudioFileProperty = CFSTR("opax");
const CFStringRef kSpeechOutputToAudioDeviceProperty = CFSTR("opad");
const CFStringRef kSpeechOutputToFileDescriptorProperty = CFSTR("opfd");
const CFStringRef kSpeechAudioOutputFormatProperty = CFSTR("oprf");
const CFStringRef kSpeechOutputChannelMapProperty = CFSTR("ochm");
const CFStringRef kSpeechRefConProperty = CFSTR("refc");
const CFStringRef kSpeechTextDoneCallBack = CFSTR("tdcb");
const CFStringRef kSpeechSpeechDoneCallBack = CFSTR("sdcb");
const CFStringRef kSpeechSyncCallBack = CFSTR("sycb");
const CFStringRef kSpeechPhonemeCallBack = CFSTR("phcb");
const CFStringRef kSpeechErrorCFCallBack = CFSTR("ercb");
const CFStringRef kSpeechWordCFCallBack = CFSTR("wdcb");
const CFStringRef kSpeechPhonemeOptionsProperty = CFSTR("popt");
const CFStringRef kSpeechAudioUnitProperty = CFSTR("ttsp");
const CFStringRef kSpeechAudioGraphProperty = CFSTR("ttgr");
const CFStringRef kSpeechSynthExtensionProperty = CFSTR("xtnd");
const CFStringRef kSpeechModeText = CFSTR("TEXT");
const CFStringRef kSpeechModePhoneme = CFSTR("PHON");
const CFStringRef kSpeechModeTune = CFSTR("TUNE");
const CFStringRef kSpeechModeNormal = CFSTR("NORM");
const CFStringRef kSpeechModeLiteral = CFSTR("LTRL");
const CFStringRef kSpeechNoEndingProsody = CFSTR("nepr");
const CFStringRef kSpeechNoSpeechInterrupt = CFSTR("nsin");
const CFStringRef kSpeechPreflightThenPause = CFSTR("ppau");
const CFStringRef kSpeechStatusOutputBusy = CFSTR("OutputBusy");
const CFStringRef kSpeechStatusOutputPaused = CFSTR("OutputPaused");
const CFStringRef kSpeechStatusNumberOfCharactersLeft = CFSTR("NumberOfCharactersLeft");
const CFStringRef kSpeechStatusPhonemeCode = CFSTR("PhonemeCode");
const CFStringRef kSpeechErrorCount = CFSTR("ErrorCount");
const CFStringRef kSpeechErrorOldest = CFSTR("ErrorOldest");
const CFStringRef kSpeechErrorOldestCharacterOffset = CFSTR("ErrorOldestCharacterOffset");
const CFStringRef kSpeechErrorNewest = CFSTR("ErrorNewest");
const CFStringRef kSpeechErrorNewestCharacterOffset = CFSTR("ErrorNewestCharacterOffset");
const CFStringRef kSpeechSynthesizerInfoIdentifier = CFSTR("Identifier");
const CFStringRef kSpeechSynthesizerInfoManufacturer = CFSTR("Manufacturer");
const CFStringRef kSpeechSynthesizerInfoVersion = CFSTR("Version");

static OSErr sp_channel_unavailable(SpeechChannel chan)
{
    return (chan == NULL) ? (OSErr)paramErr : (OSErr)noSynthFound;
}

OSErr MakeVoiceSpec(OSType creator, OSType id, VoiceSpec *voice)
{
    if (voice == NULL) {
        return (OSErr)paramErr;
    }
    voice->creator = creator;
    voice->id = id;
    return noErr;
}

OSErr CountVoices(SInt16 *numVoices)
{
    if (numVoices == NULL) {
        return (OSErr)paramErr;
    }
    *numVoices = 0;
    return noErr;
}

OSErr GetIndVoice(SInt16 index, VoiceSpec *voice)
{
    if (voice == NULL) {
        return (OSErr)paramErr;
    }
    if (index < 1) {
        return (OSErr)paramErr;
    }
    return (OSErr)noSynthFound;
}

OSErr GetVoiceDescription(const VoiceSpec *voice, VoiceDescription *info, long infoLength)
{
    if (voice == NULL || info == NULL || infoLength < (long)sizeof(VoiceDescription)) {
        return (OSErr)paramErr;
    }
    return (OSErr)noSynthFound;
}

OSErr GetVoiceInfo(const VoiceSpec *voice, OSType selector, void *voiceInfo)
{
    (void)selector;
    if (voice == NULL || voiceInfo == NULL) {
        return (OSErr)paramErr;
    }
    return (OSErr)noSynthFound;
}

OSErr NewSpeechChannel(VoiceSpec *voice, SpeechChannel *chan)
{
    (void)voice;
    if (chan == NULL) {
        return (OSErr)paramErr;
    }
    *chan = NULL;
    return (OSErr)noSynthFound;
}

OSErr DisposeSpeechChannel(SpeechChannel chan)
{
    return sp_channel_unavailable(chan);
}

OSErr SpeakCFString(SpeechChannel chan, CFStringRef aString, CFDictionaryRef options)
{
    (void)aString;
    (void)options;
    return sp_channel_unavailable(chan);
}

OSErr StopSpeech(SpeechChannel chan)
{
    return sp_channel_unavailable(chan);
}

OSErr StopSpeechAt(SpeechChannel chan, SInt32 whereToStop)
{
    (void)whereToStop;
    return sp_channel_unavailable(chan);
}

OSErr PauseSpeechAt(SpeechChannel chan, SInt32 whereToPause)
{
    (void)whereToPause;
    return sp_channel_unavailable(chan);
}

OSErr ContinueSpeech(SpeechChannel chan)
{
    return sp_channel_unavailable(chan);
}

SInt16 SpeechBusy(void)
{
    return 0;
}

SInt16 SpeechBusySystemWide(void)
{
    return 0;
}

OSErr SetSpeechRate(SpeechChannel chan, Fixed rate)
{
    (void)rate;
    return sp_channel_unavailable(chan);
}

OSErr GetSpeechRate(SpeechChannel chan, Fixed *rate)
{
    if (rate == NULL) {
        return (OSErr)paramErr;
    }
    return sp_channel_unavailable(chan);
}

OSErr SetSpeechPitch(SpeechChannel chan, Fixed pitch)
{
    (void)pitch;
    return sp_channel_unavailable(chan);
}

OSErr GetSpeechPitch(SpeechChannel chan, Fixed *pitch)
{
    if (pitch == NULL) {
        return (OSErr)paramErr;
    }
    return sp_channel_unavailable(chan);
}

OSErr SetSpeechInfo(SpeechChannel chan, OSType selector, const void *speechInfo)
{
    (void)selector;
    (void)speechInfo;
    return sp_channel_unavailable(chan);
}

OSErr GetSpeechInfo(SpeechChannel chan, OSType selector, void *speechInfo)
{
    (void)selector;
    if (speechInfo == NULL) {
        return (OSErr)paramErr;
    }
    return sp_channel_unavailable(chan);
}

OSErr TextToPhonemes(SpeechChannel chan, const void *textBuf,
                     unsigned long textBytes, Handle phonemeBuf,
                     long *phonemeBytes)
{
    (void)textBuf;
    (void)textBytes;
    (void)phonemeBuf;
    if (phonemeBytes != NULL) {
        *phonemeBytes = 0;
    }
    return sp_channel_unavailable(chan);
}

OSErr CopyPhonemesFromText(SpeechChannel chan, CFStringRef text, CFStringRef *phonemes)
{
    if (phonemes != NULL) {
        *phonemes = NULL;
    }
    if (chan == NULL || text == NULL || phonemes == NULL) {
        return (OSErr)paramErr;
    }
    return (OSErr)noSynthFound;
}

OSErr CopySpeechProperty(SpeechChannel chan, CFStringRef property, CFTypeRef *object)
{
    if (object != NULL) {
        *object = NULL;
    }
    if (chan == NULL || property == NULL || object == NULL) {
        return (OSErr)paramErr;
    }
    return (OSErr)noSynthFound;
}

OSErr SetSpeechProperty(SpeechChannel chan, CFStringRef property, CFTypeRef object)
{
    (void)object;
    if (chan == NULL || property == NULL) {
        return (OSErr)paramErr;
    }
    return (OSErr)noSynthFound;
}

OSErr SpeechSynthesisRegisterModuleURL(CFURLRef url)
{
    return (url != NULL) ? (OSErr)unimpErr : (OSErr)paramErr;
}

OSErr SpeechSynthesisUnregisterModuleURL(CFURLRef url)
{
    return (url != NULL) ? (OSErr)unimpErr : (OSErr)paramErr;
}
