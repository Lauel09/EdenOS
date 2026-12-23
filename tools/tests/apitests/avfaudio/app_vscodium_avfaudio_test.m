/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity test for APP-VSCODIUM-AVFAUDIO-1:
 * Verifies AVFAudio.framework speech synthesis symbols, constants, enums,
 * voice lookup, utterance properties/copy/coding, and synthesizer state
 * against host macOS. */

#import <AVFAudio/AVFAudio.h>
#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
}

static int float_eq(float a, float b) {
    return fabsf(a - b) < 1e-5f;
}

static int double_eq(double a, double b) {
    return fabs(a - b) < 1e-5;
}

@interface TestSpeechDelegate : NSObject <AVSpeechSynthesizerDelegate>
@end

@implementation TestSpeechDelegate
@end

int main(void) {
    @autoreleasepool {
        /* 1. Constants (including VSCodium Electron symbols) */
        check_bool("const_min_rate", float_eq(AVSpeechUtteranceMinimumSpeechRate, 0.0f));
        check_bool("const_max_rate", float_eq(AVSpeechUtteranceMaximumSpeechRate, 1.0f));
        check_bool("const_def_rate", float_eq(AVSpeechUtteranceDefaultSpeechRate, 0.5f));
        check_bool("const_alex_id", [AVSpeechSynthesisVoiceIdentifierAlex
                                        isEqualToString:@"com.apple.speech.synthesis.voice.Alex"]);

        /* 2. Enums */
        check_bool("enum_boundary", AVSpeechBoundaryImmediate == 0 && AVSpeechBoundaryWord == 1);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
        check_bool("enum_quality", AVSpeechSynthesisVoiceQualityDefault == 1 &&
                                       AVSpeechSynthesisVoiceQualityEnhanced == 2 &&
                                       AVSpeechSynthesisVoiceQualityPremium == 3);
#pragma clang diagnostic pop
        check_bool("enum_gender", AVSpeechSynthesisVoiceGenderUnspecified == 0 &&
                                      AVSpeechSynthesisVoiceGenderMale == 1 &&
                                      AVSpeechSynthesisVoiceGenderFemale == 2);

        /* 3. Class identity (single ObjC class definition) */
        check_bool("class_voice",
                   NSClassFromString(@"AVSpeechSynthesisVoice") == [AVSpeechSynthesisVoice class]);
        check_bool("class_utterance",
                   NSClassFromString(@"AVSpeechUtterance") == [AVSpeechUtterance class]);
        check_bool("class_synthesizer",
                   NSClassFromString(@"AVSpeechSynthesizer") == [AVSpeechSynthesizer class]);

        /* 4. AVSpeechSynthesisVoice */
        NSArray *voices = [AVSpeechSynthesisVoice speechVoices];
        check_bool("voices_nonempty", voices != nil && voices.count > 0);

        NSString *curLang = [AVSpeechSynthesisVoice currentLanguageCode];
        check_bool("current_lang_nonempty", curLang != nil && curLang.length > 0);

        AVSpeechSynthesisVoice *vNil = [AVSpeechSynthesisVoice voiceWithLanguage:nil];
        AVSpeechSynthesisVoice *vEmpty = [AVSpeechSynthesisVoice voiceWithLanguage:@""];
        AVSpeechSynthesisVoice *vEnUs = [AVSpeechSynthesisVoice voiceWithLanguage:@"en-US"];
        AVSpeechSynthesisVoice *vEn = [AVSpeechSynthesisVoice voiceWithLanguage:@"en"];
        AVSpeechSynthesisVoice *vEnUnder = [AVSpeechSynthesisVoice voiceWithLanguage:@"en_US"];
        AVSpeechSynthesisVoice *vBad = [AVSpeechSynthesisVoice voiceWithLanguage:@"xx-INVALID"];

        check_bool("voice_lang_nil", vNil != nil);
        check_bool("voice_lang_empty", vEmpty == nil);
        check_bool("voice_lang_en_us",
                   vEnUs != nil && [[vEnUs.language lowercaseString] hasPrefix:@"en"]);
        check_bool("voice_lang_en_prefix", vEn != nil);
        check_bool("voice_lang_underscore", vEnUnder != nil);
        check_bool("voice_lang_invalid", vBad == nil);

        AVSpeechSynthesisVoice *vById =
            [AVSpeechSynthesisVoice voiceWithIdentifier:vEnUs.identifier];
        check_bool("voice_by_id_valid",
                   vById != nil && [vById.identifier isEqualToString:vEnUs.identifier]);
        check_bool("voice_by_id_invalid",
                   [AVSpeechSynthesisVoice voiceWithIdentifier:@"com.invalid.voice.identifier"] ==
                       nil);
        check_bool("voice_props", vEnUs.name.length > 0 && vEnUs.identifier.length > 0 &&
                                      vEnUs.language.length > 0);
        check_bool("voice_secure_coding", [AVSpeechSynthesisVoice supportsSecureCoding] == YES);

        NSError *err = nil;
        NSData *vData = [NSKeyedArchiver archivedDataWithRootObject:vEnUs
                                              requiringSecureCoding:YES
                                                              error:&err];
        AVSpeechSynthesisVoice *vDec =
            [NSKeyedUnarchiver unarchivedObjectOfClass:[AVSpeechSynthesisVoice class]
                                              fromData:vData
                                                 error:&err];
        check_bool("voice_archive_roundtrip",
                   vDec != nil && [vDec.language isEqualToString:vEnUs.language] &&
                       [vDec.identifier isEqualToString:vEnUs.identifier]);

        /* 5. AVSpeechUtterance */
        AVSpeechUtterance *u = [AVSpeechUtterance speechUtteranceWithString:@"Hello VSCodium"];
        check_bool("utt_string", [u.speechString isEqualToString:@"Hello VSCodium"]);
        check_bool("utt_attr_nil_for_plain", u.attributedSpeechString == nil);
        check_bool("utt_defaults", float_eq(u.rate, AVSpeechUtteranceDefaultSpeechRate) &&
                                       float_eq(u.pitchMultiplier, 1.0f) &&
                                       float_eq(u.volume, 1.0f) &&
                                       double_eq(u.preUtteranceDelay, 0.0) &&
                                       double_eq(u.postUtteranceDelay, 0.0) && u.voice == nil);

        u.rate = -1.0f;
        check_bool("utt_rate_clamp_low", float_eq(u.rate, 0.0f));
        u.rate = 5.0f;
        check_bool("utt_rate_high_passthrough", float_eq(u.rate, 5.0f));

        u.pitchMultiplier = 0.1f;
        check_bool("utt_pitch_clamp_low", float_eq(u.pitchMultiplier, 0.5f));
        u.pitchMultiplier = 5.0f;
        check_bool("utt_pitch_high_passthrough", float_eq(u.pitchMultiplier, 5.0f));

        u.volume = -1.0f;
        check_bool("utt_vol_clamp_low", float_eq(u.volume, 0.0f));
        u.volume = 5.0f;
        check_bool("utt_vol_high_passthrough", float_eq(u.volume, 5.0f));

        u.preUtteranceDelay = -2.0;
        u.postUtteranceDelay = -2.0;
        check_bool("utt_delays_passthrough",
                   double_eq(u.preUtteranceDelay, -2.0) && double_eq(u.postUtteranceDelay, -2.0));

        u.rate = 0.75f;
        u.pitchMultiplier = 1.25f;
        u.volume = 0.5f;
        u.preUtteranceDelay = 0.25;
        u.postUtteranceDelay = 0.5;
        u.voice = vEnUs;

        AVSpeechUtterance *uCopy = [u copy];
        check_bool("utt_copy",
                   uCopy != nil && [uCopy.speechString isEqualToString:@"Hello VSCodium"] &&
                       uCopy.attributedSpeechString == nil && float_eq(uCopy.rate, 0.75f) &&
                       float_eq(uCopy.pitchMultiplier, 1.25f) && float_eq(uCopy.volume, 0.5f) &&
                       double_eq(uCopy.preUtteranceDelay, 0.25) &&
                       double_eq(uCopy.postUtteranceDelay, 0.5) && uCopy.voice != nil);

        NSAttributedString *as = [[NSAttributedString alloc] initWithString:@"AttrHello"];
        AVSpeechUtterance *ua = [AVSpeechUtterance speechUtteranceWithAttributedString:as];
        AVSpeechUtterance *uaCopy = [ua copy];
        check_bool("utt_attr_init_and_copy",
                   [ua.speechString isEqualToString:@"AttrHello"] &&
                       [ua.attributedSpeechString.string isEqualToString:@"AttrHello"] &&
                       [uaCopy.speechString isEqualToString:@"AttrHello"] &&
                       [uaCopy.attributedSpeechString.string isEqualToString:@"AttrHello"]);

        check_bool("utt_secure_coding", [AVSpeechUtterance supportsSecureCoding] == YES);
        NSData *uData = [NSKeyedArchiver archivedDataWithRootObject:u
                                              requiringSecureCoding:YES
                                                              error:&err];
        AVSpeechUtterance *uDec =
            [NSKeyedUnarchiver unarchivedObjectOfClass:[AVSpeechUtterance class]
                                              fromData:uData
                                                 error:&err];
        check_bool("utt_archive_roundtrip",
                   uDec != nil && float_eq(uDec.rate, 0.75f) &&
                       float_eq(uDec.pitchMultiplier, 1.25f) && float_eq(uDec.volume, 0.5f) &&
                       double_eq(uDec.preUtteranceDelay, 0.25) &&
                       double_eq(uDec.postUtteranceDelay, 0.5) && uDec.voice != nil);

        /* 6. AVSpeechSynthesizer */
        AVSpeechSynthesizer *synth = [[AVSpeechSynthesizer alloc] init];
        TestSpeechDelegate *del = [[TestSpeechDelegate alloc] init];
        synth.delegate = del;
        check_bool("synth_init",
                   synth != nil && synth.delegate == del && !synth.isSpeaking && !synth.isPaused);
        check_bool("synth_idle_controls",
                   ![synth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate] &&
                       ![synth pauseSpeakingAtBoundary:AVSpeechBoundaryWord] &&
                       ![synth continueSpeaking]);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VSCODIUM-AVFAUDIO-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
