/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific Speech Synthesis Manager behavior (#183):
 * zero voices and noSynthFound (-240) for operations needing a synthesizer.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <SpeechSynthesis/SpeechSynthesis.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

int main(void) {
    setbuf(stdout, NULL);
    SInt16 nv = -1;
    ck("countvoices_st", CountVoices(&nv), 0);
    ck("countvoices_zero", nv, 0);
    ck("countvoices_null", CountVoices(NULL), -50);

    VoiceSpec vs;
    memset(&vs, 0, sizeof(vs));
    ck("getindvoice_1", GetIndVoice(1, &vs), -240);
    ck("getindvoice_0", GetIndVoice(0, &vs), -50);
    ck("getindvoice_null", GetIndVoice(1, NULL), -50);

    VoiceDescription vd;
    memset(&vd, 0, sizeof(vd));
    ck("voicedesc_nosynth", GetVoiceDescription(&vs, &vd, sizeof(vd)), -240);
    ck("voicedesc_nullvoice", GetVoiceDescription(NULL, &vd, sizeof(vd)), -50);
    ck("voicedesc_short", GetVoiceDescription(&vs, &vd, 4), -50);

    Fixed fixed = 0;
    ck("voiceinfo_nosynth", GetVoiceInfo(&vs, soRate, &fixed), -240);
    ck("voiceinfo_nullvoice", GetVoiceInfo(NULL, soRate, &fixed), -50);
    ck("voiceinfo_nullinfo", GetVoiceInfo(&vs, soRate, NULL), -50);

    SpeechChannel ch = NULL;
    ck("newchannel_nosynth", NewSpeechChannel(NULL, &ch), -240);
    ck("newchannel_nullout", ch == NULL ? 1 : 0, 1);
    ck("newchannel_nullptr", NewSpeechChannel(NULL, NULL), -50);

    SpeechChannel dummy = (SpeechChannel)(uintptr_t)0x1000;
    ck("dispose_null", DisposeSpeechChannel(NULL), -50);
    ck("dispose_nosynth", DisposeSpeechChannel(dummy), -240);
    ck("speak_null", SpeakCFString(NULL, CFSTR("hi"), NULL), -50);
    ck("speak_nosynth", SpeakCFString(dummy, CFSTR("hello"), NULL), -240);
    ck("speak_nulltext", SpeakCFString(dummy, NULL, NULL), -240);
    ck("stop_null", StopSpeech(NULL), -50);
    ck("stop_nosynth", StopSpeech(dummy), -240);
    ck("stopat_null", StopSpeechAt(NULL, 0), -50);
    ck("stopat_nosynth", StopSpeechAt(dummy, 0), -240);
    ck("pause_null", PauseSpeechAt(NULL, 0), -50);
    ck("pause_nosynth", PauseSpeechAt(dummy, 0), -240);
    ck("continue_null", ContinueSpeech(NULL), -50);
    ck("continue_nosynth", ContinueSpeech(dummy), -240);

    ck("getrate_nullch", GetSpeechRate(NULL, &fixed), -50);
    ck("getrate_nullout", GetSpeechRate(dummy, NULL), -50);
    ck("getrate_nosynth", GetSpeechRate(dummy, &fixed), -240);
    ck("setrate_nullch", SetSpeechRate(NULL, 0x30000), -50);
    ck("setrate_nosynth", SetSpeechRate(dummy, 0x30000), -240);
    ck("getpitch_nullch", GetSpeechPitch(NULL, &fixed), -50);
    ck("getpitch_nullout", GetSpeechPitch(dummy, NULL), -50);
    ck("getpitch_nosynth", GetSpeechPitch(dummy, &fixed), -240);
    ck("setpitch_nullch", SetSpeechPitch(NULL, 0x18000), -50);
    ck("setpitch_nosynth", SetSpeechPitch(dummy, 0x18000), -240);

    SpeechStatusInfo st;
    memset(&st, 0, sizeof(st));
    ck("getinfo_nullch", GetSpeechInfo(NULL, soStatus, &st), -50);
    ck("getinfo_nullinfo", GetSpeechInfo(dummy, soStatus, NULL), -50);
    ck("getinfo_nosynth", GetSpeechInfo(dummy, soStatus, &st), -240);
    ck("setinfo_nullch", SetSpeechInfo(NULL, soStatus, &st), -50);
    ck("setinfo_nosynth", SetSpeechInfo(dummy, soStatus, &st), -240);

    CFTypeRef obj = NULL;
    ck("copyprop_nullch", CopySpeechProperty(NULL, kSpeechRateProperty, &obj), -50);
    ck("setprop_nullch", SetSpeechProperty(NULL, kSpeechRateProperty, kCFBooleanTrue), -50);
    ck("setprop_nullprop", SetSpeechProperty(dummy, NULL, kCFBooleanTrue), -50);
    ck("copyprop_nosynth", CopySpeechProperty(dummy, kSpeechRateProperty, &obj), -240);
    ck("copyprop_null_obj", obj == NULL ? 1 : 0, 1);
    ck("copyprop_nullprop", CopySpeechProperty(dummy, NULL, &obj), -50);
    ck("copyprop_nullout", CopySpeechProperty(dummy, kSpeechRateProperty, NULL), -50);
    if (obj) CFRelease(obj);
    ck("setprop_nosynth", SetSpeechProperty(dummy, kSpeechRateProperty, kCFBooleanTrue), -240);

    CFStringRef phon = NULL;
    ck("phonemes_nullch", CopyPhonemesFromText(NULL, CFSTR("hi"), &phon), -50);
    ck("phonemes_nulltext", CopyPhonemesFromText(dummy, NULL, &phon), -50);
    ck("phonemes_nullout", CopyPhonemesFromText(dummy, CFSTR("hi"), NULL), -50);
    ck("phonemes_nosynth", CopyPhonemesFromText(dummy, CFSTR("hi"), &phon), -240);
    ck("phonemes_out_null", phon == NULL ? 1 : 0, 1);
    if (phon) CFRelease(phon);

    Handle h = (Handle)0;
    long phonBytes = -1;
    ck("text2phon_nullch", TextToPhonemes(NULL, "hi", 2, h, &phonBytes), -50);
    ck("text2phon_nosynth", TextToPhonemes(dummy, "hi", 2, h, &phonBytes), -240);
    ck("text2phon_bytes_zero", phonBytes, 0);

    ck("speechbusy", SpeechBusy(), 0);
    ck("speechbusywide", SpeechBusySystemWide(), 0);

    CFURLRef url = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp"),
                                                 kCFURLPOSIXPathStyle, true);
    ck("module_url_nonnull", url != NULL ? 1 : 0, 1);
    ck("module_register_unimp", SpeechSynthesisRegisterModuleURL(url), -4);
    ck("module_unregister_unimp", SpeechSynthesisUnregisterModuleURL(url), -4);
    ck("module_register_null", SpeechSynthesisRegisterModuleURL(NULL), -50);
    ck("module_unregister_null", SpeechSynthesisUnregisterModuleURL(NULL), -50);
    if (url) CFRelease(url);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-SPEECH-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
