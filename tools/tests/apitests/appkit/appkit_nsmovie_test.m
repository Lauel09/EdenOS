/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSMovie archive-only behavior. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_MOVIE_H
@interface NSMovie (OracleProperties)
@property (readonly, nullable) NSData *data;
@property (readonly, nullable) NSURL *URL;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSMovie *plain = [[NSMovie alloc] init];
        check(plain == nil, "plain_init_returns_nil");
        NSMovie *withMovie = [[NSMovie alloc] initWithMovie:nil];
        check(withMovie == nil, "init_with_movie_returns_nil");

        NSData *emptyArchive = [NSKeyedArchiver archivedDataWithRootObject:@{@"unused" : @"value"}
                                                     requiringSecureCoding:NO
                                                                     error:NULL];
        check(emptyArchive != nil, "empty_archive_created");
        NSKeyedUnarchiver *unarchiver =
            [[NSKeyedUnarchiver alloc] initForReadingFromData:emptyArchive error:NULL];
        NSMovie *movie = [[NSMovie alloc] initWithCoder:unarchiver];
        check(movie != nil, "coder_init_non_nil");
        check([movie isKindOfClass:[NSMovie class]], "coder_init_class");
        check(movie.data != nil && movie.data.length == 0, "coder_data_empty");
        check(movie.URL == nil, "coder_url_nil");
        check(movie.QTMovie == nil, "coder_qtmovie_nil");

        NSData *archive = [NSKeyedArchiver archivedDataWithRootObject:movie
                                                requiringSecureCoding:NO
                                                                error:NULL];
        check(archive != nil, "movie_archive_created");
        NSMovie *decoded = [NSKeyedUnarchiver unarchiveObjectWithData:archive];
        check(decoded != nil && [decoded isKindOfClass:[NSMovie class]], "movie_roundtrip_class");
        check(decoded.data != nil && decoded.data.length == 0, "roundtrip_data_empty");
        check(decoded.URL == nil, "roundtrip_url_nil");
    }
    printf("SUMMARY appkit_nsmovie_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
