/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_vlc_1_test.m -- Differential parity probe for APP-VLC-1 (VLC 3.0.24):
 *   Closes all 14 missing AppKit symbols:
 *     - NSAccessibilityFullScreenButtonAttribute
 *     - NSApplicationLoad
 *     - NSCharacterEncodingDocumentOption
 *     - NSControlTintDidChangeNotification
 *     - NSGetAlertPanel / NSReleaseAlertPanel
 *     - NSImageNameComputer / NSImageNameNetwork
 *     - NSWorkspaceApplicationKey
 *     - NSWorkspaceDidActivateApplicationNotification
 *     - NSWorkspaceDidMountNotification
 *     - NSWorkspaceDidTerminateApplicationNotification
 *     - NSWorkspaceDidUnmountNotification
 *     - NSSpeechSynthesizer
 *
 * Compiles cleanly against stock macOS SDK and runs identically on host macOS
 * and EdenOS arm64 HVF via diff-oracle.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <math.h>
#include <stdio.h>

static int gFails = 0;

static void check_bool(const char *name, int cond) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        printf("FAIL: %s\n", name);
        gFails++;
    }
}

static void check_str_const(const char *name, NSString *val) {
    if (val != nil && [val length] > 0) {
        printf("CHECK %s: %s\n", name, [val UTF8String]);
    } else {
        printf("CHECK %s: FAIL_NULL\n", name);
        printf("FAIL: %s\n", name);
        gFails++;
    }
}

@interface VLC1TestSpeechDelegate : NSObject <NSSpeechSynthesizerDelegate>
@property (assign) int finishedCount;
@end

@implementation VLC1TestSpeechDelegate
- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender didFinishSpeaking:(BOOL)finishedSpeaking {
    (void)sender;
    (void)finishedSpeaking;
    self.finishedCount++;
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Exact string values of all 10 exported AppKit constants */
        check_str_const("const_ax_fullscreen_button", NSAccessibilityFullScreenButtonAttribute);
        check_str_const("const_char_encoding_doc_option", NSCharacterEncodingDocumentOption);
        check_str_const("const_control_tint_did_change", NSControlTintDidChangeNotification);
        check_str_const("const_image_computer", NSImageNameComputer);
        check_str_const("const_image_network", NSImageNameNetwork);
        check_str_const("const_ws_app_key", NSWorkspaceApplicationKey);
        check_str_const("const_ws_did_activate", NSWorkspaceDidActivateApplicationNotification);
        check_str_const("const_ws_did_mount", NSWorkspaceDidMountNotification);
        check_str_const("const_ws_did_terminate", NSWorkspaceDidTerminateApplicationNotification);
        check_str_const("const_ws_did_unmount", NSWorkspaceDidUnmountNotification);

        /* 2. NSApplicationLoad */
        BOOL loaded = NSApplicationLoad();
        check_bool("nsapplication_load", loaded == YES);
        check_bool("nsapplication_load_nsapp", NSApp != nil);

        /* 3. NSGetAlertPanel & NSReleaseAlertPanel */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        id panel = NSGetAlertPanel(@"VLC Test", @"Alert %d", @"OK", @"Cancel", nil, 1);
        check_bool("alert_panel_nonnull", panel != nil);
        check_bool("alert_panel_is_panel", [panel isKindOfClass:[NSPanel class]]);
        NSReleaseAlertPanel(panel);
        NSReleaseAlertPanel(nil);
        check_bool("alert_panel_release_ok", 1);
#pragma clang diagnostic pop

        /* 4. NSSpeechSynthesizer class & runtime behavior */
        Class synthCls = [NSSpeechSynthesizer class];
        check_bool("synth_class_nonnull", synthCls != Nil);
        const char *superName = class_getName(class_getSuperclass(synthCls));
        printf("CHECK synth_superclass: %s\n", superName ? superName : "(null)");

        NSArray *voices = [NSSpeechSynthesizer availableVoices];
        NSString *defVoice = [NSSpeechSynthesizer defaultVoice];
        check_bool("synth_available_voices_array", [voices isKindOfClass:[NSArray class]]);
        check_bool("synth_available_voices_nonempty", [voices count] > 0);
        check_bool("synth_default_voice_nonempty", defVoice != nil && [defVoice length] > 0);

        NSDictionary *attrs = [NSSpeechSynthesizer attributesForVoice:defVoice];
        check_bool("synth_attrs_default_dict", [attrs isKindOfClass:[NSDictionary class]]);
        check_bool("synth_attrs_default_nonempty", [attrs count] > 0);

        NSDictionary *badAttrs =
            [NSSpeechSynthesizer attributesForVoice:@"com.nonexistent.voice.xyz"];
        check_bool("synth_attrs_unknown_dict", [badAttrs isKindOfClass:[NSDictionary class]]);

        NSSpeechSynthesizer *synth = [[NSSpeechSynthesizer alloc] initWithVoice:nil];
        check_bool("synth_init_nonnull", synth != nil);
        check_bool("synth_initial_not_speaking", ![synth isSpeaking]);
        check_bool("synth_initial_volume_1", fabs([synth volume] - 1.0f) < 1e-3f);
        check_bool("synth_initial_rate_positive", [synth rate] > 0.0f);
        check_bool("synth_initial_delegate_nil", [synth delegate] == nil);

        [synth setVolume:0.5f];
        check_bool("synth_set_volume", fabs([synth volume] - 0.5f) < 1e-3f);
        [synth setRate:200.0f];
        check_bool("synth_set_rate", fabs([synth rate] - 200.0f) < 1e-2f);

        VLC1TestSpeechDelegate *del = [[VLC1TestSpeechDelegate alloc] init];
        [synth setDelegate:del];
        check_bool("synth_set_delegate", [synth delegate] == del);
        [synth setDelegate:nil];
        [del release];

        [synth stopSpeaking];
        check_bool("synth_stop_speaking", ![synth isSpeaking]);
        check_bool("synth_any_app_speaking_idle", ![NSSpeechSynthesizer isAnyApplicationSpeaking]);
        [synth release];
    }

    printf("FAILS=%d\n", gFails);
    printf("APP-VLC-1-PROBE-DONE\n");
    return gFails == 0 ? 0 : 1;
}
