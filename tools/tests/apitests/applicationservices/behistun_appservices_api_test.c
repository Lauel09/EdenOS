/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 ApplicationServices parity probe: Process Manager and
 * SpeechSynthesis channels/voices/properties. */
#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *cs(CFStringRef s) {
    static char b[16][256];
    static int k;
    char *o = b[k++ & 15];
    if (!s) return "(null)";
    if (!CFStringGetCString(s, o, 256, kCFStringEncodingUTF8)) return "(bad)";
    return o;
}

int main(void) {
    setbuf(stdout, NULL);
    ProcessSerialNumber self, self2, got, front;
    OSErr e = GetCurrentProcess(&self);
    printf("CHECK pm_getcur: e=%d high=%u low_pos=%d\n", (int)e,
           (unsigned)self.highLongOfPSN, self.lowLongOfPSN != 0);
    GetCurrentProcess(&self2);
    Boolean same = 0;
    OSErr se = SameProcess(&self, &self2, &same);
    printf("CHECK pm_same_self: e=%d same=%d\n", (int)se, same ? 1 : 0);
    pid_t pid = -1;
    e = GetProcessPID(&self, &pid);
    printf("CHECK pm_getpid_self: e=%d pid_ok=%d\n", (int)e, pid == getpid());
    ProcessSerialNumber syspsn = {0, kSystemProcess};
    pid_t sysp = -1;
    e = GetProcessPID(&syspsn, &sysp);
    printf("CHECK pm_getpid_sys: e=%d pid_pos=%d\n", (int)e, sysp > 0);
    ProcessSerialNumber curpsn = {0, kCurrentProcess};
    pid_t curp = -1;
    e = GetProcessPID(&curpsn, &curp);
    printf("CHECK pm_getpid_cur: e=%d pid_ok=%d\n", (int)e, curp == getpid());
    memset(&got, 0xaa, sizeof(got));
    e = GetProcessForPID(getpid(), &got);
    printf("CHECK pm_forpid_self: e=%d high=%u low_pos=%d\n", (int)e,
           (unsigned)got.highLongOfPSN, got.lowLongOfPSN != 0);
    same = 0;
    SameProcess(&got, &self, &same);
    printf("CHECK pm_same_forpid: %d\n", same ? 1 : 0);
    e = GetProcessForPID(-12345, &got);
    printf("CHECK pm_forpid_bad: e=%d\n", (int)e);
    pid = -1;
    ProcessSerialNumber badpsn = {0, 0xdeadbeef};
    e = GetProcessPID(&badpsn, &pid);
    printf("CHECK pm_getpid_bad: e=%d\n", (int)e);
    same = 1;
    e = SameProcess(&self, &badpsn, &same);
    printf("CHECK pm_same_bad: e=%d same=%d\n", (int)e, same ? 1 : 0);
    printf("CHECK pm_same_null: e=%d\n", (int)SameProcess(NULL, &self, &same));
    printf("CHECK pm_getcur_null: e=%d\n", (int)GetCurrentProcess(NULL));
    printf("CHECK pm_visible: self=%d bad=%d null=%d\n",
           (int)IsProcessVisible(&self), (int)IsProcessVisible(&badpsn),
           (int)IsProcessVisible(NULL));
    printf("CHECK pm_showhide_bad: e=%d\n", (int)ShowHideProcess(&badpsn, true));
    memset(&front, 0, sizeof(front));
    e = GetFrontProcess(&front);
    pid_t fpid = -1;
    OSErr fe = (e == 0) ? GetProcessPID(&front, &fpid) : -1;
    printf("CHECK pm_front: e=%d pid_ok=%d\n", (int)e, fe == 0 && fpid > 0);

    printf("CHECK sp_props: %s %s %s %s %s %s %s %s %s %s %s\n",
           cs(kSpeechStatusProperty), cs(kSpeechErrorsProperty),
           cs(kSpeechInputModeProperty), cs(kSpeechCharacterModeProperty),
           cs(kSpeechNumberModeProperty), cs(kSpeechRateProperty),
           cs(kSpeechPitchBaseProperty), cs(kSpeechPitchModProperty),
           cs(kSpeechVolumeProperty), cs(kSpeechSynthesizerInfoProperty),
           cs(kSpeechCurrentVoiceProperty));
    printf("CHECK sp_modes: %s %s %s %s %s\n", cs(kSpeechModeText),
           cs(kSpeechModeNormal), cs(kSpeechStatusOutputBusy),
           cs(kSpeechStatusOutputPaused), cs(kSpeechStatusNumberOfCharactersLeft));

    SInt16 nv = -1;
    OSErr ce = CountVoices(&nv);
    printf("CHECK sp_count: e=%d positive=%d\n", (int)ce, nv > 0);
    printf("CHECK sp_count_null: e=%d\n", (int)CountVoices(NULL));
    VoiceSpec vs;
    memset(&vs, 0, sizeof(vs));
    OSErr ve = GetIndVoice(1, &vs);
    printf("CHECK sp_getind1: e=%d nonzero=%d\n", (int)ve, vs.creator || vs.id);
    printf("CHECK sp_getind_bad: %d %d\n", (int)GetIndVoice(0, &vs),
           (int)GetIndVoice(nv + 100, &vs));
    VoiceDescription vd;
    memset(&vd, 0, sizeof(vd));
    GetIndVoice(1, &vs);
    e = GetVoiceDescription(&vs, &vd, sizeof(vd));
    printf("CHECK sp_vdesc: e=%d name_pos=%d\n", (int)e, vd.name[0] > 0);
    printf("CHECK sp_vdesc_bad: %d %d\n",
           (int)GetVoiceDescription(NULL, &vd, sizeof(vd)),
           (int)GetVoiceDescription(&vs, &vd, 4));
    printf("CHECK sp_vinfo_rate_nullvoice: %d\n",
           (int)GetVoiceInfo(NULL, soRate, &(Fixed){0}));

    SpeechChannel ch = NULL;
    e = NewSpeechChannel(NULL, &ch);
    printf("CHECK sp_newchan: e=%d nonnull=%d\n", (int)e, ch != NULL);
    VoiceSpec badv = {0x12345678, 0x9abcdef0};
    SpeechChannel ch2 = NULL;
    e = NewSpeechChannel(&badv, &ch2);
    printf("CHECK sp_newchan_badvoice: e=%d ch_null=%d\n", (int)e, ch2 == NULL);
    if (ch2) DisposeSpeechChannel(ch2);
    printf("CHECK sp_dispose_null: e=%d\n", (int)DisposeSpeechChannel(NULL));

    if (ch) {
        Fixed rate = 0, pitch = 0;
        GetSpeechRate(ch, &rate);
        GetSpeechPitch(ch, &pitch);
        printf("CHECK sp_defaults: rate=%d pitch=%d\n", (int)(rate >> 16),
               (int)(pitch >> 16));
        e = SetSpeechRate(ch, 0x00030000);
        GetSpeechRate(ch, &rate);
        printf("CHECK sp_rate_set: e=%d val=%d\n", (int)e, (int)(rate >> 16));
        e = SetSpeechPitch(ch, 0x00018000);
        GetSpeechPitch(ch, &pitch);
        printf("CHECK sp_pitch_set: e=%d val=%d\n", (int)e, (int)(pitch >> 16));
        printf("CHECK sp_getrate_null: e=%d\n", (int)GetSpeechRate(NULL, &rate));

        CFTypeRef obj = NULL;
        e = CopySpeechProperty(ch, kSpeechRateProperty, &obj);
        double d = 0.0;
        if (obj && CFGetTypeID(obj) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)obj, kCFNumberDoubleType, &d);
        printf("CHECK sp_prop_rate: e=%d val=%.3f\n", (int)e, d);
        if (obj) { CFRelease(obj); obj = NULL; }
        e = CopySpeechProperty(ch, kSpeechPitchBaseProperty, &obj);
        d = 0.0;
        if (obj && CFGetTypeID(obj) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)obj, kCFNumberDoubleType, &d);
        printf("CHECK sp_prop_pitch: e=%d val=%.3f\n", (int)e, d);
        if (obj) { CFRelease(obj); obj = NULL; }
        e = CopySpeechProperty(ch, kSpeechVolumeProperty, &obj);
        d = 0.0;
        if (obj && CFGetTypeID(obj) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)obj, kCFNumberDoubleType, &d);
        printf("CHECK sp_prop_vol: e=%d val=%.3f\n", (int)e, d);
        if (obj) { CFRelease(obj); obj = NULL; }
        e = CopySpeechProperty(ch, kSpeechStatusProperty, &obj);
        printf("CHECK sp_prop_status: e=%d busy=%d paused=%d\n", (int)e,
               obj && CFBooleanGetValue(CFDictionaryGetValue(obj, kSpeechStatusOutputBusy)),
               obj && CFBooleanGetValue(CFDictionaryGetValue(obj, kSpeechStatusOutputPaused)));
        if (obj) { CFRelease(obj); obj = NULL; }
        printf("CHECK sp_prop_unsupported: %d %d %d %d\n",
               (int)CopySpeechProperty(ch, kSpeechErrorsProperty, &obj),
               (int)CopySpeechProperty(ch, kSpeechSynthesizerInfoProperty, &obj),
               (int)CopySpeechProperty(ch, CFSTR("notAProperty"), &obj),
               (int)CopySpeechProperty(NULL, kSpeechRateProperty, &obj));
        if (obj) { CFRelease(obj); obj = NULL; }
        printf("CHECK sp_busy: %d %d\n", (int)SpeechBusy(), (int)SpeechBusySystemWide());

        CFStringRef phon = NULL;
        e = CopyPhonemesFromText(ch, CFSTR("hello"), &phon);
        printf("CHECK sp_phonemes: e=%d nonnull=%d\n", (int)e, phon != NULL);
        if (phon) CFRelease(phon);
        e = CopyPhonemesFromText(NULL, CFSTR("hello"), &phon);
        printf("CHECK sp_phonemes_nullch: e=%d\n", (int)e);

        CFStringRef empty = CFSTR("");
        CFStringRef hello = CFSTR("hi");
        printf("CHECK sp_speak: empty=%d nullch=%d nullstr=%d\n",
               (int)SpeakCFString(ch, empty, NULL),
               (int)SpeakCFString(NULL, hello, NULL),
               (int)SpeakCFString(ch, NULL, NULL));
        printf("CHECK sp_stop: stop=%d null=%d stopat=%d\n",
               (int)StopSpeech(ch), (int)StopSpeech(NULL),
               (int)StopSpeechAt(ch, 0));
        printf("CHECK sp_idle: pause=%d continue=%d\n",
               (int)PauseSpeechAt(ch, 0), (int)ContinueSpeech(ch));

        long phBytes = 0;
        Handle h = NewHandle(64);
        e = TextToPhonemes(ch, "hello", 5, h, &phBytes);
        printf("CHECK sp_text2phon: e=%d bytes_nonneg=%d\n", (int)e, phBytes >= 0);
        DisposeHandle(h);
        SpeechStatusInfo st;
        memset(&st, 0, sizeof(st));
        e = GetSpeechInfo(ch, soStatus, &st);
        printf("CHECK sp_getinfo_status: e=%d busy=%d\n", (int)e, st.outputBusy ? 1 : 0);
        e = SetSpeechProperty(ch, kSpeechRateProperty, (CFTypeRef)kCFBooleanTrue);
        printf("CHECK sp_setprop_badtype: e=%d\n", (int)e);
        DisposeSpeechChannel(ch);
    }
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-APPLICATIONSERVICES-DONE\n");
    return 0;
}
