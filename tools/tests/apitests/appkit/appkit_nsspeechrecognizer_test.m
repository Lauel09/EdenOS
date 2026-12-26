/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSSpeechRecognizer host selector contract. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        Class cls = NSClassFromString(@"NSSpeechRecognizer");
        check(cls != Nil, "class_present");
        check([cls instancesRespondToSelector:@selector(delegate)], "delegate_getter");
        check([cls instancesRespondToSelector:@selector(setDelegate:)], "delegate_setter");
        check([cls instancesRespondToSelector:@selector(commands)], "commands_getter");
        check([cls instancesRespondToSelector:@selector(setCommands:)], "commands_setter");
        check([cls instancesRespondToSelector:@selector(displayedCommandsTitle)],
              "displayed_title_getter");
        check([cls instancesRespondToSelector:@selector(setDisplayedCommandsTitle:)],
              "displayed_title_setter");
        check([cls instancesRespondToSelector:@selector(listensInForegroundOnly)],
              "foreground_getter");
        check([cls instancesRespondToSelector:@selector(setListensInForegroundOnly:)],
              "foreground_setter");
        check([cls instancesRespondToSelector:@selector(blocksOtherRecognizers)], "blocks_getter");
        check([cls instancesRespondToSelector:@selector(setBlocksOtherRecognizers:)],
              "blocks_setter");
        check([cls instancesRespondToSelector:@selector(startListening)], "start_listening");
        check([cls instancesRespondToSelector:@selector(stopListening)], "stop_listening");
        check([cls instancesRespondToSelector:NSSelectorFromString(@"_processRecognitionResult:")],
              "process_result_selector");
    }
    printf("SUMMARY appkit_nsspeechrecognizer_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
