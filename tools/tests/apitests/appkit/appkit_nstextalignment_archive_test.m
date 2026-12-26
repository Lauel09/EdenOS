/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Host-made text field cell and paragraph style archives for all five alignments. */
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static const char *const kAlignmentNames[5] = {"left", "right", "center", "justified", "natural"};
static const NSTextAlignment kAlignments[5] = {
    NSTextAlignmentLeft,      NSTextAlignmentRight,   NSTextAlignmentCenter,
    NSTextAlignmentJustified, NSTextAlignmentNatural,
};

static NSString *fixturePath(NSString *dir, NSString *prefix, const char *alignmentName) {
    return [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%@-%s.plist", prefix,
                                                                          alignmentName]];
}

static int writeFixtures(NSString *dir) {
    NSFileManager *fm = [NSFileManager defaultManager];
    if (![fm createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL])
        return 1;
    for (int i = 0; i < 5; i++) {
        NSMutableParagraphStyle *style = [[NSMutableParagraphStyle alloc] init];
        style.alignment = kAlignments[i];
        NSError *error = nil;
        NSData *styleData = [NSKeyedArchiver archivedDataWithRootObject:style
                                                  requiringSecureCoding:NO
                                                                  error:&error];
        if (styleData == nil ||
            ![styleData writeToFile:fixturePath(dir, @"paragraph-style", kAlignmentNames[i])
                         atomically:YES])
            return 1;

        NSTextFieldCell *cell = [[NSTextFieldCell alloc] initTextCell:@"x"];
        cell.backgroundColor = nil;
        cell.textColor = nil;
        cell.alignment = kAlignments[i];
        error = nil;
        NSData *cellData = [NSKeyedArchiver archivedDataWithRootObject:cell
                                                 requiringSecureCoding:NO
                                                                 error:&error];
        if (cellData == nil ||
            ![cellData writeToFile:fixturePath(dir, @"text-field-cell", kAlignmentNames[i])
                        atomically:YES])
            return 1;
    }
    return 0;
}

static void decodeFixtures(NSString *dir) {
    for (int i = 0; i < 5; i++) {
        char name[64];
        NSData *cellData = [NSData
            dataWithContentsOfFile:fixturePath(dir, @"text-field-cell", kAlignmentNames[i])];
        id cellObj = cellData ? [NSKeyedUnarchiver unarchiveObjectWithData:cellData] : nil;
        snprintf(name, sizeof(name), "cell_archive_%s", kAlignmentNames[i]);
        int cellOk = [cellObj isKindOfClass:[NSTextFieldCell class]] &&
                     [(NSTextFieldCell *)cellObj alignment] == kAlignments[i];
        if (!cellOk)
            fprintf(
                stderr, "DEBUG %s data=%lu obj=%s align=%ld want=%ld\n", name,
                (unsigned long)cellData.length, cellObj ? class_getName([cellObj class]) : "nil",
                cellObj ? (long)[(NSTextFieldCell *)cellObj alignment] : -1L, (long)kAlignments[i]);
        check(cellOk, name);

        NSData *styleData = [NSData
            dataWithContentsOfFile:fixturePath(dir, @"paragraph-style", kAlignmentNames[i])];
        id styleObj = styleData ? [NSKeyedUnarchiver unarchiveObjectWithData:styleData] : nil;
        snprintf(name, sizeof(name), "paragraph_archive_%s", kAlignmentNames[i]);
        int styleOk = styleObj != nil && [styleObj respondsToSelector:@selector(alignment)] &&
                      [(NSParagraphStyle *)styleObj alignment] == kAlignments[i];
        if (!styleOk)
            fprintf(stderr, "DEBUG %s data=%lu obj=%s align=%ld want=%ld\n", name,
                    (unsigned long)styleData.length,
                    styleObj ? class_getName([styleObj class]) : "nil",
                    styleObj ? (long)[(NSParagraphStyle *)styleObj alignment] : -1L,
                    (long)kAlignments[i]);
        check(styleOk, name);
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc == 3 && strcmp(argv[1], "--write-fixtures") == 0) {
            NSString *dir = [NSString stringWithUTF8String:argv[2]];
            return writeFixtures(dir) == 0 ? 0 : 1;
        }
        if (argc != 2) {
            fprintf(stderr, "usage: %s <fixture-dir> | --write-fixtures <fixture-dir>\n", argv[0]);
            return 2;
        }
        decodeFixtures([NSString stringWithUTF8String:argv[1]]);
    }
    printf("SUMMARY appkit_nstextalignment_archive_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
