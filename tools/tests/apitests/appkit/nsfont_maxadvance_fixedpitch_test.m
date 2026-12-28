// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// nsfont_maxadvance_fixedpitch_test.m -- NSFont maximumAdvancement and
// isFixedPitch must work on a small background stack with a 65,535-glyph
// font, and isFixedPitch must match macOS.

#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int gFails = 0;

static void check_cond(const char *name, BOOL cond) {
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        gFails++;
    }
}

static void append_u16(NSMutableData *d, unsigned v) {
    unsigned char b[2] = {(unsigned char)(v >> 8), (unsigned char)v};
    [d appendBytes:b length:2];
}

static void append_u32(NSMutableData *d, unsigned long v) {
    unsigned char b[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 8), (unsigned char)v};
    [d appendBytes:b length:4];
}

static void set_u16(NSMutableData *d, NSUInteger off, unsigned v) {
    unsigned char b[2] = {(unsigned char)(v >> 8), (unsigned char)v};
    [d replaceBytesInRange:NSMakeRange(off, 2) withBytes:b];
}

static void set_s16(NSMutableData *d, NSUInteger off, int v) {
    set_u16(d, off, (unsigned)(v & 0xFFFF));
}

static void set_u32(NSMutableData *d, NSUInteger off, unsigned long v) {
    unsigned char b[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 8), (unsigned char)v};
    [d replaceBytesInRange:NSMakeRange(off, 4) withBytes:b];
}

static NSData *make_name_table(NSString *family, NSString *postscript) {
    NSArray *values =
        @[ family, @"Regular", [family stringByAppendingString:@" Regular"], postscript ];
    NSArray *nameIDs = @[ @1, @2, @4, @6 ];
    NSMutableData *strings = [NSMutableData data];
    NSMutableData *records = [NSMutableData data];
    for (NSUInteger i = 0; i < [values count]; i++) {
        NSString *s = [values objectAtIndex:i];
        unsigned len = (unsigned)([s length] * 2);
        append_u16(records, 3);
        append_u16(records, 1);
        append_u16(records, 0x0409);
        append_u16(records, (unsigned)[[nameIDs objectAtIndex:i] intValue]);
        append_u16(records, len);
        append_u16(records, (unsigned)[strings length]);
        for (NSUInteger j = 0; j < [s length]; j++) {
            unichar c = [s characterAtIndex:j];
            append_u16(strings, c);
        }
    }
    NSMutableData *table = [NSMutableData data];
    append_u16(table, 0);
    append_u16(table, (unsigned)[values count]);
    append_u16(table, 6 + (unsigned)[records length]);
    [table appendData:records];
    [table appendData:strings];
    return table;
}

static NSData *make_huge_font(void) {
    const unsigned glyphs = 65535;

    NSMutableData *os2 = [NSMutableData dataWithLength:78];
    set_u16(os2, 2, 600);
    set_u16(os2, 4, 400);
    set_u16(os2, 6, 5);
    set_u16(os2, 62, 0x40);
    set_u16(os2, 64, 0x20);
    set_u16(os2, 66, 0x20);
    set_s16(os2, 68, 800);
    set_s16(os2, 70, -200);
    set_s16(os2, 72, 0);
    set_u16(os2, 74, 800);
    set_u16(os2, 76, 200);

    unsigned char cmapBytes[] = {
        0,  0, 0, 1,    0,    3,    0,    1,    0,    0,    0, 12, 0,    4,    0,
        32, 0, 0, 0,    4,    0,    4,    0,    1,    0,    0, 0,  0x20, 0xFF, 0xFF,
        0,  0, 0, 0x20, 0xFF, 0xFF, 0xFF, 0xE1, 0x00, 0x01, 0, 0,  0,    0,
    };
    NSData *cmap = [NSData dataWithBytes:cmapBytes length:sizeof(cmapBytes)];

    NSData *glyf = [NSMutableData dataWithLength:4];

    NSMutableData *head = [NSMutableData dataWithLength:54];
    set_u32(head, 0, 0x00010000);
    set_u32(head, 12, 0x5F0F3CF5);
    set_u16(head, 18, 1000);
    set_u16(head, 40, 0); /* macStyle */
    set_u16(head, 44, 8); /* lowestRecPPEM */
    set_s16(head, 46, 2); /* fontDirectionHint */
    set_s16(head, 48, 1); /* indexToLocFormat: long */
    set_s16(head, 50, 0);

    NSMutableData *hhea = [NSMutableData dataWithLength:36];
    set_u32(hhea, 0, 0x00010000);
    set_s16(hhea, 4, 800);
    set_s16(hhea, 6, -200);
    set_s16(hhea, 8, 0);
    set_u16(hhea, 10, 600);
    set_u16(hhea, 12, 0);
    set_s16(hhea, 16, 600);
    set_s16(hhea, 18, 1);
    set_u16(hhea, 32, 0);
    set_u16(hhea, 34, 1); /* numberOfHMetrics */

    NSMutableData *hmtx = [NSMutableData dataWithLength:4 + (glyphs - 1) * 2];
    set_u16(hmtx, 0, 600);

    NSMutableData *loca = [NSMutableData dataWithLength:(glyphs + 1) * 4];

    NSMutableData *maxp = [NSMutableData dataWithLength:32];
    set_u32(maxp, 0, 0x00010000);
    set_u16(maxp, 4, glyphs);
    set_u16(maxp, 14, 1);

    NSData *name = make_name_table(@"EdenHuge", @"EdenHuge-Regular");

    NSMutableData *post = [NSMutableData dataWithLength:32];
    set_u32(post, 0, 0x00030000);
    set_u32(post, 12, 1); /* isFixedPitch */

    NSArray *tags = @[
        @"OS/2", @"cmap", @"glyf", @"head", @"hhea", @"hmtx", @"loca", @"maxp", @"name", @"post"
    ];
    NSArray *tables = @[ os2, cmap, glyf, head, hhea, hmtx, loca, maxp, name, post ];

    NSMutableData *font = [NSMutableData data];
    append_u32(font, 0x00010000);
    append_u16(font, (unsigned)[tags count]);
    append_u16(font, 128);
    append_u16(font, 3);
    append_u16(font, (unsigned)([tags count] * 16 - 128));

    NSUInteger offset = 12 + [tags count] * 16;
    NSMutableArray *offsets = [NSMutableArray array];
    for (NSUInteger i = 0; i < [tags count]; i++) {
        [offsets addObject:[NSNumber numberWithUnsignedInteger:offset]];
        offset += ([[tables objectAtIndex:i] length] + 3) & ~(NSUInteger)3;
    }
    for (NSUInteger i = 0; i < [tags count]; i++) {
        NSString *tag = [tags objectAtIndex:i];
        NSData *table = [tables objectAtIndex:i];
        const char *t = [tag UTF8String];
        [font appendBytes:t length:4];
        append_u32(font, 0);
        append_u32(font, [[offsets objectAtIndex:i] unsignedIntegerValue]);
        append_u32(font, (unsigned long)[table length]);
    }
    for (NSUInteger i = 0; i < [tags count]; i++) {
        NSData *table = [tables objectAtIndex:i];
        [font appendData:table];
        NSUInteger pad = (4 - ([table length] & 3)) & 3;
        for (NSUInteger p = 0; p < pad; p++) {
            unsigned char zero = 0;
            [font appendBytes:&zero length:1];
        }
    }
    return font;
}

typedef struct {
    NSFont *font;
    NSSize maximum;
    BOOL fixed;
} ThreadResult;

static void *measure_on_small_thread(void *arg) {
    ThreadResult *result = (ThreadResult *)arg;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    result->maximum = [result->font maximumAdvancement];
    result->fixed = [result->font isFixedPitch];
    [pool drain];
    return NULL;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        NSData *fontData = make_huge_font();
        NSString *path = [NSTemporaryDirectory()
            stringByAppendingPathComponent:[NSString stringWithFormat:@"eden-huge-%d.ttf",
                                                                      (int)getpid()]];
        [fontData writeToFile:path atomically:YES];
        NSURL *url = [NSURL fileURLWithPath:path];
        BOOL registered =
            CTFontManagerRegisterFontsForURL((CFURLRef)url, kCTFontManagerScopeProcess, NULL);
        check_cond("huge_font_registered", registered);
        NSFont *huge = [NSFont fontWithName:@"EdenHuge-Regular" size:12.0];
        check_cond("huge_font_loaded", huge != nil);
        check_cond("huge_font_glyph_count", [huge numberOfGlyphs] == 65535);
        if (huge != nil) {
            ThreadResult result;
            memset(&result, 0, sizeof(result));
            result.font = huge;
            pthread_t thread;
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            pthread_attr_setstacksize(&attr, 256 * 1024);
            int started = pthread_create(&thread, &attr, measure_on_small_thread, &result);
            pthread_attr_destroy(&attr);
            if (started == 0)
                pthread_join(thread, NULL);
            check_cond("huge_thread_started", started == 0);
            check_cond("huge_maximum_width",
                       started == 0 && result.maximum.width > 7.1 && result.maximum.width < 7.3);
            check_cond("huge_maximum_height", started == 0 && result.maximum.height == 0.0);
            check_cond("huge_is_fixed_pitch", started == 0 && result.fixed);
        }

        NSArray *fonts = @[
            @"Helvetica", @"Helvetica-Bold", @"Courier", @"Courier-Bold", @"Menlo-Regular",
            @"Monaco", @"Times-Roman", @"ArialMT", @".AppleSystemUIFont", @"EdenHuge-Regular"
        ];
        NSArray *keys = @[
            @"Helvetica", @"HelveticaBold", @"Courier", @"CourierBold", @"MenloRegular", @"Monaco",
            @"TimesRoman", @"ArialMT", @"SystemUI", @"EdenHuge"
        ];
        BOOL expected[] = {NO, NO, YES, YES, YES, YES, NO, NO, NO, YES};
        for (NSUInteger i = 0; i < [fonts count]; i++) {
            NSFont *font = [NSFont fontWithName:[fonts objectAtIndex:i] size:12.0];
            char name[80];
            snprintf(name, sizeof(name), "fixed_%s", [[keys objectAtIndex:i] UTF8String]);
            check_cond(name, font != nil && [font isFixedPitch] == expected[i]);
        }

        CTFontManagerUnregisterFontsForURL((CFURLRef)url, kCTFontManagerScopeProcess, NULL);
        [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
    }
    printf("FAILS=%d\n", gFails);
    printf("APPKIT-NSFONT-MAXADVANCE-FIXEDPITCH-PROBE-DONE\n");
    return gFails == 0 ? 0 : 1;
}
