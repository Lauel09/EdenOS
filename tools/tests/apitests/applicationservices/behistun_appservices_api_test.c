/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 ApplicationServices parity probe: Process Manager and
 * SpeechSynthesis symbols/constants plus argument-error parity. */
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

    /* Host-parity argument validation only; EdenOS speech capability behavior
     * (zero voices, noSynthFound, module registration errors) is covered by the
     * Eden-only unit test tools/tests/unittests/behistun/speech_test.c. */
    printf("CHECK sp_count_null: e=%d\n", (int)CountVoices(NULL));
    VoiceSpec vs;
    memset(&vs, 0, sizeof(vs));
    printf("CHECK sp_getind_null: e=%d\n", (int)GetIndVoice(1, NULL));
    printf("CHECK sp_getind_zero: e=%d\n", (int)GetIndVoice(0, &vs));
    VoiceDescription vd;
    memset(&vd, 0, sizeof(vd));
    printf("CHECK sp_vdesc_bad: %d %d\n",
           (int)GetVoiceDescription(NULL, &vd, sizeof(vd)),
           (int)GetVoiceDescription(&vs, &vd, 4));
    printf("CHECK sp_vinfo_rate_nullvoice: %d\n",
           (int)GetVoiceInfo(NULL, soRate, &(Fixed){0}));
    printf("CHECK sp_dispose_null: e=%d\n", (int)DisposeSpeechChannel(NULL));
    Fixed fixed = 0;
    printf("CHECK sp_getrate_null: e=%d\n", (int)GetSpeechRate(NULL, &fixed));
    printf("CHECK sp_getpitch_null: e=%d\n", (int)GetSpeechPitch(NULL, &fixed));
    CFTypeRef obj = NULL;
    printf("CHECK sp_copyprop_null: e=%d\n",
           (int)CopySpeechProperty(NULL, kSpeechRateProperty, &obj));
    if (obj) CFRelease(obj);
    printf("CHECK sp_setprop_null: e=%d\n",
           (int)SetSpeechProperty(NULL, kSpeechRateProperty, kCFBooleanTrue));
    CFStringRef phon = NULL;
    printf("CHECK sp_phonemes_nullch: e=%d\n",
           (int)CopyPhonemesFromText(NULL, CFSTR("hello"), &phon));
    if (phon) CFRelease(phon);
    printf("CHECK sp_speak_nullch: e=%d\n",
           (int)SpeakCFString(NULL, CFSTR("hi"), NULL));
    printf("CHECK sp_stop_null: e=%d\n", (int)StopSpeech(NULL));
    printf("CHECK sp_busy: %d %d\n", (int)SpeechBusy(), (int)SpeechBusySystemWide());

    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-APPLICATIONSERVICES-DONE\n");
    return 0;
}
