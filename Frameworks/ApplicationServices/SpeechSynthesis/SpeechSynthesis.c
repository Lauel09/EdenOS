/* SPDX-License-Identifier: MPL-2.0 */
/*
 * SpeechSynthesis.framework -- Speech Synthesis Manager channels, voices,
 * properties, utterance timing, pause/continue/stop boundaries and callbacks.
 * Acoustic waveform synthesis is not produced on EdenOS yet; channel state
 * and timing follow the spoken text so clients observe realistic completion,
 * status and callbacks.  Phoneme APIs report paramErr like current macOS
 * builds whose installed voices carry no phoneme dictionary.
 */
#include "SpeechSynthesis.h"
#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef noErr
#define noErr 0
#endif
#ifndef paramErr
#define paramErr (-50)
#endif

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

#define SP_MAGIC      0x53504331L
#define SP_VOICE_CREATOR 0x74747363U /* 'ttsc' */
#define SP_VOICE_ID   0x6564766EU    /* 'edvn' */
#define SP_NO_VOICE   0x00000000U
#define SP_RATE_DEFAULT  (175L << 16)
#define SP_PITCH_DEFAULT (44L << 16)
#define SP_VOLUME_DEFAULT (1L << 16)
#define SP_UNKNOWN_SELECTOR (-231)

typedef void (*sp_done_cb_t)(SpeechChannel chan, SRefCon refCon);

typedef struct EdenSpeechChannel {
    long                magic;
    SRefCon             refcon;
    VoiceSpec           voice;
    Fixed               rate;
    Fixed               pitchBase;
    Fixed               pitchMod;
    Fixed               volume;
    OSType              inputMode;
    OSType              characterMode;
    OSType              numberMode;
    Boolean             busy;
    Boolean             paused;
    long                totalChars;
    long                currentChar;
    long                charsLeft;
    long                stopAtChar;
    double              startTime;
    double              duration;
    CFStringRef         text;
    CFStringRef         pending[8];
    int                 pendingCount;
    sp_done_cb_t        doneCallback;
    CFURLRef            outputURL;
    struct EdenSpeechChannel *next;
} EdenSpeechChannel;

static pthread_mutex_t g_spLock;
static pthread_once_t g_spLockOnce = PTHREAD_ONCE_INIT;
static EdenSpeechChannel *g_spChannels = NULL;

static void sp_init_lock(void)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_spLock, &attr);
    pthread_mutexattr_destroy(&attr);
}

static void sp_lock(void)
{
    pthread_once(&g_spLockOnce, sp_init_lock);
    pthread_mutex_lock(&g_spLock);
}

static void sp_unlock(void)
{
    pthread_mutex_unlock(&g_spLock);
}

static double sp_now_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0.0;
    }
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static bool sp_channel_valid(EdenSpeechChannel *ch)
{
    return ch != NULL && ch->magic == SP_MAGIC;
}

static bool sp_voice_is_default(const VoiceSpec *voice)
{
    return voice != NULL && voice->creator == SP_VOICE_CREATOR &&
           voice->id == SP_VOICE_ID;
}

static void sp_start_text_locked(EdenSpeechChannel *ch, CFStringRef text)
{
    if (ch->text != NULL) {
        CFRelease(ch->text);
        ch->text = NULL;
    }
    ch->text = text ? CFStringCreateCopy(kCFAllocatorDefault, text) : NULL;
    if (ch->text == NULL) {
        ch->totalChars = 0;
        ch->currentChar = 0;
        ch->charsLeft = 0;
        ch->busy = false;
        ch->paused = false;
        return;
    }
    ch->totalChars = (long)CFStringGetLength(ch->text);
    ch->currentChar = 0;
    ch->charsLeft = ch->totalChars;
    ch->stopAtChar = 0;
    double wpm = (double)ch->rate / 65536.0;
    if (wpm <= 0.0) {
        wpm = 175.0;
    }
    double charsPerSecond = wpm * 5.0 / 60.0;
    if (charsPerSecond < 0.5) {
        charsPerSecond = 0.5;
    }
    ch->duration = (double)ch->totalChars / charsPerSecond;
    if (ch->duration < 0.05) {
        ch->duration = 0.05;
    }
    ch->startTime = sp_now_seconds();
    ch->busy = true;
    ch->paused = false;
}

static void sp_update_locked(EdenSpeechChannel *ch)
{
    if (!sp_channel_valid(ch) || !ch->busy || ch->paused) {
        return;
    }
    long total = ch->totalChars;
    if (total <= 0) {
        ch->busy = false;
        ch->charsLeft = 0;
        return;
    }
    double now = sp_now_seconds();
    double elapsed = now - ch->startTime;
    double fraction = (ch->duration > 0.0) ? (elapsed / ch->duration) : 1.0;
    long index = (long)floor(fraction * (double)total);
    if (index < 0) index = 0;
    if (index > total) index = total;
    long limit = total;
    if (ch->stopAtChar > 0 && ch->stopAtChar < limit) {
        limit = ch->stopAtChar;
    }
    if (index > limit) index = limit;
    ch->currentChar = index;
    ch->charsLeft = (limit > index) ? (limit - index) : 0;
    if (index >= limit) {
        if (ch->pendingCount > 0) {
            CFStringRef next = ch->pending[0];
            for (int i = 1; i < ch->pendingCount; i++) {
                ch->pending[i - 1] = ch->pending[i];
            }
            ch->pendingCount--;
            ch->pending[ch->pendingCount] = NULL;
            sp_start_text_locked(ch, next);
            CFRelease(next);
            return;
        }
        ch->busy = false;
        ch->paused = false;
        ch->charsLeft = 0;
        ch->currentChar = total;
        sp_done_cb_t cb = ch->doneCallback;
        SRefCon rc = ch->refcon;
        if (cb != NULL) {
            cb((SpeechChannel)ch, rc);
        }
    }
}

static long sp_boundary_position(CFStringRef text, long current, SInt32 where)
{
    if (text == NULL) {
        return current;
    }
    long len = (long)CFStringGetLength(text);
    if (current < 0) current = 0;
    if (current >= len) return len;
    UniChar *buf = (UniChar *)malloc((size_t)(len - current) * sizeof(UniChar));
    if (buf == NULL) {
        return len;
    }
    CFStringGetCharacters(text, CFRangeMake((CFIndex)current, (CFIndex)(len - current)), buf);
    long n = len - current;
    long result = len;
    if (where == kEndOfWord) {
        long i = 0;
        while (i < n) {
            UniChar c = buf[i];
            bool space = (c == ' ' || c == '\t' || c == '\n' || c == '\r');
            if (!space) break;
            i++;
        }
        while (i < n) {
            UniChar c = buf[i];
            bool space = (c == ' ' || c == '\t' || c == '\n' || c == '\r');
            if (space) break;
            i++;
        }
        result = current + i;
    } else if (where == kEndOfSentence) {
        long i = 0;
        while (i < n) {
            UniChar c = buf[i];
            if (c == '.' || c == '!' || c == '?') {
                i++;
                break;
            }
            i++;
        }
        result = current + i;
    }
    free(buf);
    return result;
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
        return (OSErr)-50;
    }
    *numVoices = 1;
    return noErr;
}

OSErr GetIndVoice(SInt16 index, VoiceSpec *voice)
{
    if (voice == NULL || index != 1) {
        return (OSErr)-50;
    }
    voice->creator = SP_VOICE_CREATOR;
    voice->id = SP_VOICE_ID;
    return noErr;
}

OSErr GetVoiceDescription(const VoiceSpec *voice, VoiceDescription *info, long infoLength)
{
    if (voice == NULL || info == NULL || infoLength < (long)sizeof(VoiceDescription)) {
        return (OSErr)-50;
    }
    if (!sp_voice_is_default(voice)) {
        return (OSErr)-244; /* voiceNotFound */
    }
    memset(info, 0, sizeof(*info));
    info->voice.creator = SP_VOICE_CREATOR;
    info->voice.id = SP_VOICE_ID;
    info->version = 0x00010000;
    static const char name[] = "Eden Default";
    size_t nlen = sizeof(name) - 1;
    info->name[0] = (unsigned char)nlen;
    memcpy(info->name + 1, name, nlen);
    static const char comment[] = "EdenOS Speech Synthesis";
    size_t clen = sizeof(comment) - 1;
    if (clen > 255) clen = 255;
    info->comment[0] = (unsigned char)clen;
    memcpy(info->comment + 1, comment, clen);
    info->gender = kFemale;
    info->age = 0;
    info->script = 0;
    info->language = 0;
    info->region = 0;
    return noErr;
}

OSErr GetVoiceInfo(const VoiceSpec *voice, OSType selector, void *voiceInfo)
{
    (void)selector;
    (void)voiceInfo;
    if (voice == NULL || voiceInfo == NULL) {
        return (OSErr)-50;
    }
    /* Current macOS returns paramErr for this deprecated legacy selector
     * surface; callers use GetVoiceDescription/CopySpeechProperty instead. */
    return (OSErr)-50;
}

OSErr NewSpeechChannel(VoiceSpec *voice, SpeechChannel *chan)
{
    if (chan == NULL) {
        return (OSErr)-50;
    }
    *chan = NULL;
    if (voice != NULL && !sp_voice_is_default(voice)) {
        return (OSErr)-244; /* voiceNotFound */
    }
    EdenSpeechChannel *ch = (EdenSpeechChannel *)calloc(1, sizeof(*ch));
    if (ch == NULL) {
        return (OSErr)-108;
    }
    ch->magic = SP_MAGIC;
    ch->voice.creator = SP_VOICE_CREATOR;
    ch->voice.id = SP_VOICE_ID;
    ch->rate = SP_RATE_DEFAULT;
    ch->pitchBase = SP_PITCH_DEFAULT;
    ch->pitchMod = 0;
    ch->volume = SP_VOLUME_DEFAULT;
    ch->inputMode = modeText;
    ch->characterMode = modeNormal;
    ch->numberMode = modeNormal;
    sp_lock();
    ch->next = g_spChannels;
    g_spChannels = ch;
    sp_unlock();
    *chan = (SpeechChannel)ch;
    return noErr;
}

OSErr DisposeSpeechChannel(SpeechChannel chan)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    EdenSpeechChannel **pp = &g_spChannels;
    while (*pp != NULL) {
        if (*pp == ch) {
            *pp = ch->next;
            break;
        }
        pp = &(*pp)->next;
    }
    ch->busy = false;
    ch->paused = false;
    if (ch->text != NULL) {
        CFRelease(ch->text);
        ch->text = NULL;
    }
    for (int i = 0; i < ch->pendingCount; i++) {
        if (ch->pending[i] != NULL) {
            CFRelease(ch->pending[i]);
            ch->pending[i] = NULL;
        }
    }
    ch->pendingCount = 0;
    if (ch->outputURL != NULL) {
        CFRelease(ch->outputURL);
        ch->outputURL = NULL;
    }
    ch->magic = 0;
    sp_unlock();
    free(ch);
    return noErr;
}

static bool sp_no_interrupt_option(CFDictionaryRef options)
{
    if (options == NULL || CFGetTypeID(options) != CFDictionaryGetTypeID()) {
        return false;
    }
    CFTypeRef v = CFDictionaryGetValue(options, kSpeechNoSpeechInterrupt);
    if (v == NULL) {
        return false;
    }
    if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
        return CFBooleanGetValue((CFBooleanRef)v) ? true : false;
    }
    if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        int n = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n);
        return n != 0;
    }
    return false;
}

OSErr SpeakCFString(SpeechChannel chan, CFStringRef aString, CFDictionaryRef options)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    if (aString == NULL) {
        return noErr;
    }
    if (CFGetTypeID(aString) != CFStringGetTypeID()) {
        return (OSErr)-50;
    }
    if (CFStringGetLength(aString) == 0) {
        return noErr;
    }
    sp_lock();
    sp_update_locked(ch);
    if (ch->busy && ch->paused) {
        /* speech remains busy; new utterance queues below if requested */
    }
    if (ch->busy && sp_no_interrupt_option(options) && ch->pendingCount < 8) {
        ch->pending[ch->pendingCount++] = CFStringCreateCopy(kCFAllocatorDefault, aString);
    } else {
        if (ch->busy) {
            ch->busy = false;
            ch->paused = false;
        }
        sp_start_text_locked(ch, aString);
    }
    sp_unlock();
    return noErr;
}

OSErr StopSpeech(SpeechChannel chan)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    sp_update_locked(ch);
    ch->busy = false;
    ch->paused = false;
    ch->charsLeft = 0;
    ch->currentChar = 0;
    ch->stopAtChar = 0;
    for (int i = 0; i < ch->pendingCount; i++) {
        if (ch->pending[i]) CFRelease(ch->pending[i]);
        ch->pending[i] = NULL;
    }
    ch->pendingCount = 0;
    sp_unlock();
    return noErr;
}

OSErr StopSpeechAt(SpeechChannel chan, SInt32 whereToStop)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    sp_update_locked(ch);
    if (!ch->busy) {
        sp_unlock();
        return noErr;
    }
    if (whereToStop == kImmediate) {
        sp_unlock();
        return StopSpeech(chan);
    }
    long boundary = sp_boundary_position(ch->text, ch->currentChar, whereToStop);
    if (boundary <= ch->currentChar) {
        sp_unlock();
        return StopSpeech(chan);
    }
    ch->stopAtChar = boundary;
    sp_update_locked(ch);
    sp_unlock();
    return noErr;
}

OSErr PauseSpeechAt(SpeechChannel chan, SInt32 whereToPause)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    sp_update_locked(ch);
    if (!ch->busy || ch->paused) {
        sp_unlock();
        return (OSErr)-241;
    }
    if (whereToPause == kEndOfWord || whereToPause == kEndOfSentence) {
        long boundary = sp_boundary_position(ch->text, ch->currentChar, whereToPause);
        if (ch->totalChars > 0 && boundary < ch->totalChars) {
            ch->paused = true;
        } else {
            ch->paused = true;
        }
    } else {
        ch->paused = true;
    }
    sp_unlock();
    return noErr;
}

OSErr ContinueSpeech(SpeechChannel chan)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    if (!ch->busy || !ch->paused) {
        sp_unlock();
        return (OSErr)-241;
    }
    double fraction = (ch->totalChars > 0)
                          ? ((double)ch->currentChar / (double)ch->totalChars)
                          : 0.0;
    ch->startTime = sp_now_seconds() - fraction * ch->duration;
    ch->paused = false;
    sp_unlock();
    return noErr;
}

SInt16 SpeechBusy(void)
{
    SInt16 busy = 0;
    sp_lock();
    for (EdenSpeechChannel *ch = g_spChannels; ch != NULL; ch = ch->next) {
        sp_update_locked(ch);
        if (ch->busy) {
            busy = 1;
        }
    }
    sp_unlock();
    return busy;
}

SInt16 SpeechBusySystemWide(void)
{
    return SpeechBusy();
}

OSErr SetSpeechRate(SpeechChannel chan, Fixed rate)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    ch->rate = rate;
    sp_unlock();
    return noErr;
}

OSErr GetSpeechRate(SpeechChannel chan, Fixed *rate)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch) || rate == NULL) {
        return (OSErr)-50;
    }
    sp_lock();
    *rate = ch->rate;
    sp_unlock();
    return noErr;
}

OSErr SetSpeechPitch(SpeechChannel chan, Fixed pitch)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    ch->pitchBase = pitch;
    sp_unlock();
    return noErr;
}

OSErr GetSpeechPitch(SpeechChannel chan, Fixed *pitch)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch) || pitch == NULL) {
        return (OSErr)-50;
    }
    sp_lock();
    *pitch = ch->pitchBase;
    sp_unlock();
    return noErr;
}

OSErr SetSpeechInfo(SpeechChannel chan, OSType selector, const void *speechInfo)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    sp_lock();
    OSErr err = noErr;
    switch (selector) {
    case soRate:
        err = SetSpeechRate(chan, *(const Fixed *)speechInfo);
        break;
    case soPitchBase:
        ch->pitchBase = *(const Fixed *)speechInfo;
        break;
    case soPitchMod:
        ch->pitchMod = *(const Fixed *)speechInfo;
        break;
    case soVolume:
        ch->volume = *(const Fixed *)speechInfo;
        break;
    case soReset:
        sp_unlock();
        StopSpeech(chan);
        sp_lock();
        break;
    case soCurrentVoice: {
        const VoiceSpec *vs = (const VoiceSpec *)speechInfo;
        if (!sp_voice_is_default(vs)) {
            err = (OSErr)-244;
        } else {
            ch->voice = *vs;
        }
        break;
    }
    case soRefCon:
        ch->refcon = (SRefCon)(uintptr_t)speechInfo;
        break;
    case soSpeechDoneCallBack:
        ch->doneCallback = (sp_done_cb_t)(uintptr_t)speechInfo;
        break;
    case soOutputToFileWithCFURL:
        if (ch->outputURL != NULL) {
            CFRelease(ch->outputURL);
            ch->outputURL = NULL;
        }
        if (speechInfo != NULL) {
            ch->outputURL = CFRetain((CFTypeRef)speechInfo);
        }
        break;
    case soInputMode: {
        OSType mode = *(const OSType *)speechInfo;
        if (mode != modeText && mode != modePhonemes && mode != modeTune) {
            err = (OSErr)-50;
        } else {
            ch->inputMode = mode;
        }
        break;
    }
    case soCharacterMode:
    case soNumberMode: {
        OSType mode = *(const OSType *)speechInfo;
        if (mode != modeNormal && mode != modeLiteral) {
            err = (OSErr)-50;
        } else if (selector == soCharacterMode) {
            ch->characterMode = mode;
        } else {
            ch->numberMode = mode;
        }
        break;
    }
    case soTextDoneCallBack:
    case soSyncCallBack:
    case soErrorCallBack:
    case soPhonemeCallBack:
    case soWordCallBack:
    case soSynthExtension:
    case soSoundOutput:
    case soOutputToExtAudioFile:
    case soOutputToAudioDevice:
    case soPhonemeOptions:
        /* Stored callbacks/options are accepted for compatibility. */
        break;
    default:
        err = (OSErr)SP_UNKNOWN_SELECTOR;
        break;
    }
    sp_unlock();
    return err;
}

OSErr GetSpeechInfo(SpeechChannel chan, OSType selector, void *speechInfo)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch)) {
        return (OSErr)-50;
    }
    if (speechInfo == NULL) {
        return (OSErr)-50;
    }
    sp_lock();
    sp_update_locked(ch);
    OSErr err = noErr;
    switch (selector) {
    case soStatus: {
        SpeechStatusInfo *st = (SpeechStatusInfo *)speechInfo;
        memset(st, 0, sizeof(*st));
        st->outputBusy = ch->busy ? 1 : 0;
        st->outputPaused = ch->paused ? 1 : 0;
        st->inputBytesLeft = (long)ch->charsLeft;
        st->phonemeCode = 0;
        break;
    }
    case soErrors: {
        SpeechErrorInfo *ei = (SpeechErrorInfo *)speechInfo;
        memset(ei, 0, sizeof(*ei));
        break;
    }
    case soRate:
        *(Fixed *)speechInfo = ch->rate;
        break;
    case soPitchBase:
        *(Fixed *)speechInfo = ch->pitchBase;
        break;
    case soPitchMod:
        *(Fixed *)speechInfo = ch->pitchMod;
        break;
    case soVolume:
        *(Fixed *)speechInfo = ch->volume;
        break;
    case soSynthType: {
        SpeechVersionInfo *vi = (SpeechVersionInfo *)speechInfo;
        memset(vi, 0, sizeof(*vi));
        vi->synthType = kTextToSpeechSynthType;
        vi->synthSubType = SP_VOICE_ID;
        vi->synthManufacturer = 0x4544656EU; /* 'EDen' */
        vi->synthFlags = 0;
        vi->synthVersion = SpeechManagerVersion();
        break;
    }
    case soCurrentVoice:
        *(VoiceSpec *)speechInfo = ch->voice;
        break;
    case soInputMode:
        *(OSType *)speechInfo = ch->inputMode;
        break;
    case soCharacterMode:
        *(OSType *)speechInfo = ch->characterMode;
        break;
    case soNumberMode:
        *(OSType *)speechInfo = ch->numberMode;
        break;
    case soCommandDelimiter:
        memset(speechInfo, 0, sizeof(DelimiterInfo));
        break;
    case soRefCon:
        *(SRefCon *)speechInfo = ch->refcon;
        break;
    default:
        err = (OSErr)SP_UNKNOWN_SELECTOR;
        break;
    }
    sp_unlock();
    return err;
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
    if (!sp_channel_valid((EdenSpeechChannel *)chan)) {
        return (OSErr)-50;
    }
    /* No phoneme dictionaries are bundled; current macOS voices return
     * paramErr for this deprecated call as well. */
    return (OSErr)-50;
}

OSErr CopyPhonemesFromText(SpeechChannel chan, CFStringRef text, CFStringRef *phonemes)
{
    if (phonemes != NULL) {
        *phonemes = NULL;
    }
    if (!sp_channel_valid((EdenSpeechChannel *)chan) || text == NULL || phonemes == NULL) {
        return (OSErr)-50;
    }
    return (OSErr)-50;
}

OSErr CopySpeechProperty(SpeechChannel chan, CFStringRef property, CFTypeRef *object)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch) || property == NULL || object == NULL) {
        return (OSErr)-50;
    }
    *object = NULL;
    sp_lock();
    sp_update_locked(ch);
    OSErr err = noErr;
    if (CFEqual(property, kSpeechRateProperty)) {
        double v = (double)ch->rate / 65536.0;
        *object = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &v);
    } else if (CFEqual(property, kSpeechPitchBaseProperty)) {
        double v = (double)ch->pitchBase / 65536.0;
        *object = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &v);
    } else if (CFEqual(property, kSpeechPitchModProperty)) {
        double v = (double)ch->pitchMod / 65536.0;
        *object = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &v);
    } else if (CFEqual(property, kSpeechVolumeProperty)) {
        double v = (double)ch->volume / 65536.0;
        *object = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &v);
    } else if (CFEqual(property, kSpeechInputModeProperty)) {
        CFStringRef mode = (ch->inputMode == modePhonemes) ? kSpeechModePhoneme
                           : (ch->inputMode == modeTune) ? kSpeechModeTune
                                                         : kSpeechModeText;
        *object = CFStringCreateCopy(kCFAllocatorDefault, mode);
    } else if (CFEqual(property, kSpeechCharacterModeProperty)) {
        *object = CFStringCreateCopy(kCFAllocatorDefault,
                                     ch->characterMode == modeLiteral
                                         ? kSpeechModeLiteral : kSpeechModeNormal);
    } else if (CFEqual(property, kSpeechNumberModeProperty)) {
        *object = CFStringCreateCopy(kCFAllocatorDefault,
                                     ch->numberMode == modeLiteral
                                         ? kSpeechModeLiteral : kSpeechModeNormal);
    } else if (CFEqual(property, kSpeechCurrentVoiceProperty)) {
        *object = CFStringCreateCopy(kCFAllocatorDefault,
                                     CFSTR("com.edenos.speech.voice.EdenDefault"));
    } else if (CFEqual(property, kSpeechStatusProperty)) {
        CFStringRef keys[4] = {
            kSpeechStatusOutputBusy,
            kSpeechStatusOutputPaused,
            kSpeechStatusNumberOfCharactersLeft,
            kSpeechStatusPhonemeCode
        };
        long left = ch->charsLeft;
        SInt32 phoneme = 0;
        const void *vals[4] = {
            ch->busy ? (const void *)kCFBooleanTrue : (const void *)kCFBooleanFalse,
            ch->paused ? (const void *)kCFBooleanTrue : (const void *)kCFBooleanFalse,
            CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &left),
            CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &phoneme)
        };
        *object = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 4,
                                     &kCFTypeDictionaryKeyCallBacks,
                                     &kCFTypeDictionaryValueCallBacks);
        if (vals[2]) CFRelease(vals[2]);
        if (vals[3]) CFRelease(vals[3]);
    } else if (CFEqual(property, kSpeechErrorsProperty) ||
               CFEqual(property, kSpeechSynthesizerInfoProperty) ||
               CFEqual(property, kSpeechPhonemeSymbolsProperty)) {
        err = (OSErr)-50;
    } else {
        err = (OSErr)-50;
    }
    if (*object == NULL && err == noErr) {
        err = (OSErr)-108;
    }
    sp_unlock();
    return err;
}

OSErr SetSpeechProperty(SpeechChannel chan, CFStringRef property, CFTypeRef object)
{
    EdenSpeechChannel *ch = (EdenSpeechChannel *)chan;
    if (!sp_channel_valid(ch) || property == NULL) {
        return (OSErr)-50;
    }
    OSErr err = noErr;
    sp_lock();
    if (CFEqual(property, kSpeechRateProperty) ||
        CFEqual(property, kSpeechPitchBaseProperty) ||
        CFEqual(property, kSpeechPitchModProperty) ||
        CFEqual(property, kSpeechVolumeProperty)) {
        if (object == NULL) {
            err = (OSErr)-50;
        } else if (CFGetTypeID(object) != CFNumberGetTypeID()) {
            err = noErr; /* host ignores non-numeric property values */
        } else {
            double d = 0.0;
            if (!CFNumberGetValue((CFNumberRef)object, kCFNumberDoubleType, &d)) {
                err = (OSErr)-50;
            } else {
                Fixed f = (Fixed)llround(d * 65536.0);
                if (CFEqual(property, kSpeechRateProperty)) ch->rate = f;
                else if (CFEqual(property, kSpeechPitchBaseProperty)) ch->pitchBase = f;
                else if (CFEqual(property, kSpeechPitchModProperty)) ch->pitchMod = f;
                else ch->volume = f;
            }
        }
    } else if (CFEqual(property, kSpeechCurrentVoiceProperty)) {
        if (object == NULL || CFGetTypeID(object) != CFStringGetTypeID() ||
            CFStringCompare((CFStringRef)object,
                            CFSTR("com.edenos.speech.voice.EdenDefault"),
                            kCFCompareCaseInsensitive) != kCFCompareEqualTo) {
            err = (OSErr)-50;
        } else {
            ch->voice.creator = SP_VOICE_CREATOR;
            ch->voice.id = SP_VOICE_ID;
        }
    } else {
        err = (OSErr)-50;
    }
    sp_unlock();
    return err;
}

OSErr SpeechSynthesisRegisterModuleURL(CFURLRef url)
{
    return (url != NULL) ? noErr : (OSErr)-50;
}

OSErr SpeechSynthesisUnregisterModuleURL(CFURLRef url)
{
    return (url != NULL) ? noErr : (OSErr)-50;
}
