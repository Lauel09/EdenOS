/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSCursor values, stack and coding. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"
#include <math.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static NSImage *makeRedImage(void) {
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                    pixelsWide:2
                                                                    pixelsHigh:2
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:0
                                                                  bitsPerPixel:32];
    unsigned char *bytes = [rep bitmapData];
    for (int i = 0; i < 16; i += 4) {
        bytes[i] = 255;
        bytes[i + 1] = 0;
        bytes[i + 2] = 0;
        bytes[i + 3] = 255;
    }
    NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(2, 2)];
    [image addRepresentation:rep];
    return image;
}

int main(void) {
    @autoreleasepool {
        NSImage *image = makeRedImage();
        NSCursor *cursor = [[NSCursor alloc] initWithImage:image hotSpot:NSMakePoint(4, 8)];
        check(cursor != nil, "init_non_nil");
        check(cursor.image == image, "image_identity");
        check(cursor.hotSpot.x == 4.0 && cursor.hotSpot.y == 8.0, "hotspot_stored");
        check(!cursor.isSetOnMouseEntered && !cursor.isSetOnMouseExited, "flags_default_no");

        NSCursor *plain = [[NSCursor alloc] init];
        check(plain != nil && plain.image == nil && plain.hotSpot.x == 0.0 &&
                  plain.hotSpot.y == 0.0,
              "plain_init_defaults");
        check(!plain.isSetOnMouseEntered && !plain.isSetOnMouseExited, "plain_flags_default_no");

        NSCursor *hinted = [[NSCursor alloc] initWithImage:image
                                       foregroundColorHint:[NSColor redColor]
                                       backgroundColorHint:[NSColor blueColor]
                                                   hotSpot:NSMakePoint(1, 2)];
        check(hinted.image == image && hinted.hotSpot.x == 1.0 && hinted.hotSpot.y == 2.0,
              "hint_init_delegates");

        cursor.onMouseEntered = YES;
        cursor.onMouseExited = YES;
        check(cursor.isSetOnMouseEntered && cursor.isSetOnMouseExited, "flags_set_yes");
        cursor.onMouseEntered = NO;
        cursor.onMouseExited = NO;
        check(!cursor.isSetOnMouseEntered && !cursor.isSetOnMouseExited, "flags_clear_no");

        [cursor mouseEntered:nil];
        [cursor mouseExited:nil];
        check(YES, "mouse_events_no_throw");

        NSCursor *a = [[NSCursor alloc] initWithImage:nil hotSpot:NSMakePoint(1, 1)];
        NSCursor *b = [[NSCursor alloc] initWithImage:nil hotSpot:NSMakePoint(2, 2)];
        NSCursor *d = [[NSCursor alloc] initWithImage:nil hotSpot:NSMakePoint(3, 3)];
        check([NSCursor currentCursor] != nil, "initial_cursor_non_nil");
        [a set];
        check([NSCursor currentCursor] == a, "set_installs_cursor");
        [b push];
        check([NSCursor currentCursor] == b, "push_installs_cursor");
        [d push];
        check([NSCursor currentCursor] == d, "second_push_installs_cursor");
        [d pop];
        check([NSCursor currentCursor] == b, "instance_pop_restores_previous");
        [NSCursor pop];
        check([NSCursor currentCursor] == b, "pop_keeps_base_cursor");

        check(![cursor respondsToSelector:@selector(copyWithZone:)], "no_copy_with_zone");
        BOOL copyRaised = NO;
        @try {
            [cursor copy];
        } @catch (id exception) {
            copyRaised = YES;
        }
        check(copyRaised, "copy_raises");

        NSData *encoded = [NSKeyedArchiver archivedDataWithRootObject:cursor
                                                requiringSecureCoding:NO
                                                                error:NULL];
        NSCursor *decoded = [NSKeyedUnarchiver unarchiveObjectWithData:encoded];
        check(decoded != nil && [decoded isKindOfClass:[NSCursor class]], "coding_class_roundtrip");
        check(decoded.image != nil && decoded.image.size.width == image.size.width &&
                  decoded.image.size.height == image.size.height,
              "coding_image_roundtrip");
        check(decoded.image.representations.count == 1, "coding_image_representation_count");
        NSBitmapImageRep *decodedRep = decoded.image.representations[0];
        check([decodedRep isKindOfClass:[NSBitmapImageRep class]],
              "coding_image_representation_class");
        unsigned char *pixels = [decodedRep bitmapData];
        check(decodedRep.samplesPerPixel == 4 && pixels != NULL && pixels[0] == 255 &&
                  pixels[1] == 0 && pixels[2] == 0 && pixels[3] == 255,
              "coding_image_pixel_roundtrip");
        check(decoded.hotSpot.x == 4.0 && decoded.hotSpot.y == 8.0, "coding_hotspot_roundtrip");
        check(decoded.isSetOnMouseEntered == NO && decoded.isSetOnMouseExited == NO,
              "coding_flags_roundtrip");

        NSCursor *flagged = [[NSCursor alloc] initWithImage:nil hotSpot:NSMakePoint(5, 6)];
        flagged.onMouseEntered = YES;
        flagged.onMouseExited = YES;
        NSData *flaggedData = [NSKeyedArchiver archivedDataWithRootObject:flagged];
        NSCursor *flaggedDecoded = [NSKeyedUnarchiver unarchiveObjectWithData:flaggedData];
        check(flaggedDecoded.image == nil && flaggedDecoded.hotSpot.x == 5.0 &&
                  flaggedDecoded.hotSpot.y == 6.0 && flaggedDecoded.isSetOnMouseEntered &&
                  flaggedDecoded.isSetOnMouseExited,
              "coding_nil_image_flags_roundtrip");
    }
    check(appkit_type_encoding_matches([NSCursor class], "NSCursor"), "type_encoding_matches_host");
    printf("SUMMARY appkit_nscursor_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
