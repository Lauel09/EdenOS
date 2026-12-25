/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSSound values and named registry. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"
#include <math.h>

static int g_fails = 0;
static int gSoundDelegateDeallocs = 0;

@interface SliceSoundDelegate : NSObject <NSSoundDelegate>
@end
@implementation SliceSoundDelegate
- (void)dealloc {
    gSoundDelegateDeallocs++;
}
@end

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        check([[NSSound alloc] init] == nil, "plain_init_nil");
        check([[NSSound alloc] initWithData:[NSData data]] == nil, "invalid_data_nil");

        static const unsigned char aiff[] = {
            0x46, 0x4f, 0x52, 0x4d, 0x00, 0x00, 0x00, 0x36, 0x41, 0x49, 0x46, 0x46, 0x43,
            0x4f, 0x4d, 0x4d, 0x00, 0x00, 0x00, 0x12, 0x00, 0x01, 0x00, 0x00, 0x00, 0x08,
            0x00, 0x08, 0x40, 0x0b, 0xfa, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53,
            0x53, 0x4e, 0x44, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        NSData *data = [NSData dataWithBytes:aiff length:sizeof(aiff)];
        NSSound *sound = [[NSSound alloc] initWithData:data];
        check(sound != nil, "valid_data_non_nil");
        check([sound isKindOfClass:[NSSound class]], "valid_data_class");
        check(sound.volume == 1.0f, "default_volume_one");
        check(sound.loops == NO, "default_loops_no");
        check(sound.isPlaying == NO, "default_not_playing");
        check(sound.name == nil, "default_name_nil");
        check(fabs(sound.duration - 0.001) < 0.0005, "duration_parsed");

        sound.volume = 0.5f;
        check(sound.volume == 0.5f, "volume_mid");
        sound.volume = 2.0f;
        check(sound.volume == 1.0f, "volume_clamped_high");
        sound.volume = -1.0f;
        check(sound.volume == 0.0f, "volume_clamped_low");
        sound.volume = 0.3f;

        sound.loops = YES;
        check(sound.loops == YES && sound.isPlaying == NO, "loops_independent_of_playing");

        check([sound setName:@"X"], "set_name_yes");
        check([sound.name isEqualToString:@"X"], "set_name_roundtrip");
        check([NSSound soundNamed:@"X"] == sound, "named_lookup_identity");
        check([sound setName:@"X"], "set_same_name_allowed");

        NSSound *second = [[NSSound alloc] initWithData:data];
        check(![second setName:@"X"], "duplicate_name_rejected");
        check(second.name == nil, "duplicate_name_not_stored");
        check([sound setName:nil], "set_nil_name_yes");
        check(sound.name == nil && [NSSound soundNamed:@"X"] == nil, "nil_name_unregisters");
        check([second setName:@"X"], "name_available_after_clear");
        check([sound setName:@""], "set_empty_name_yes");
        check([sound.name isEqualToString:@""] && [NSSound soundNamed:@""] == sound,
              "empty_name_registered");
        check([NSSound soundNamed:@"no-such-sound"] == nil, "unknown_name_nil");

        NSSound *copy = [sound copy];
        check(copy != nil && copy != sound, "copy_distinct");
        check([copy isKindOfClass:[NSSound class]], "copy_class");
        check(copy.volume == 0.3f, "copy_volume");
        check(copy.loops == NO, "copy_loops_default_no");
        check(copy.name == nil, "copy_name_nil");
        check(fabs(copy.duration - sound.duration) < 0.0005, "copy_duration");

        NSArray *types = [NSSound soundUnfilteredFileTypes];
        check([types containsObject:@"aiff"], "types_contains_aiff");
        check([types containsObject:@"wav"], "types_contains_wav");
        check([types containsObject:@"mp3"], "types_contains_mp3");

        int soundReleasedFirst = 0;
        int delegateAliveAtSoundRelease = 0;
        {
            @autoreleasepool {
                SliceSoundDelegate *lifeDelegate = [[SliceSoundDelegate alloc] init];
                __weak NSSound *weakSound = nil;
                @autoreleasepool {
                    __attribute__((objc_precise_lifetime)) NSSound *lifeSound =
                        [[NSSound alloc] initWithData:data];
                    weakSound = lifeSound;
                    [lifeSound setDelegate:lifeDelegate];
                }
                soundReleasedFirst = (weakSound == nil);
                delegateAliveAtSoundRelease = (gSoundDelegateDeallocs == 0);
                lifeDelegate = nil;
            }
        }
        check(soundReleasedFirst && delegateAliveAtSoundRelease,
              "delegate_sound_released_before_delegate");
        check(gSoundDelegateDeallocs == 1, "delegate_freed_after_sound");
    }
    check(appkit_type_encoding_matches([NSSound class], "NSSound"), "type_encoding_matches_host");
    printf("SUMMARY appkit_nssound_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
