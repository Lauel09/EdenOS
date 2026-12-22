// SPDX-License-Identifier: MPL-2.0
// F118: NSString C-interop, line, path and percent-encoding breadth.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void emit(NSString *label, NSString *value) {
    printf("%s: %s\n", [label UTF8String], [value UTF8String]);
}

static NSString *esc(NSString *s) {
    NSMutableString *r = [NSMutableString stringWithString:@"["];
    NSUInteger i, n = [s length];
    for (i = 0; i < n; i++) {
        unichar c = [s characterAtIndex:i];
        if (c == '\n') [r appendString:@"\\n"];
        else if (c == '\r') [r appendString:@"\\r"];
        else if (c == 0x2028) [r appendString:@"\\u2028"];
        else if (c == 0x2029) [r appendString:@"\\u2029"];
        else if (c == 0x0085) [r appendString:@"\\u0085"];
        else [r appendString:[NSString stringWithCharacters:&c length:1]];
    }
    [r appendString:@"]"];
    return r;
}

static NSString *hexs(const unsigned char *b, NSUInteger n) {
    NSMutableString *r = [NSMutableString string];
    NSUInteger i;
    for (i = 0; i < n; i++)
        [r appendFormat:@"%02x", (unsigned)b[i]];
    return r;
}

static NSString *list(NSArray *a) {
    return [a componentsJoinedByString:@" "];
}

static NSString *u(unichar c) {
    return [NSString stringWithCharacters:&c length:1];
}

static void lineCheck(NSString *label, NSString *s) {
    NSMutableArray *lines = [NSMutableArray array];
    [s enumerateLinesUsingBlock:^(NSString *line, BOOL *stop) {
        [lines addObject:esc(line)];
    }];
    emit(label, list(lines));
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        lineCheck(@"L1 empty", @"");
        lineCheck(@"L2 abc", @"abc");
        lineCheck(@"L3 ab_n_cd", @"ab\ncd");
        lineCheck(@"L4 trailing_nl", @"ab\ncd\n");
        lineCheck(@"L5 blank_mid", @"a\n\nb");
        lineCheck(@"L6 crlf_cr", @"a\r\nb\rc\n");
        lineCheck(@"L7 only_nl", @"\n");
        lineCheck(@"L8 ls_ps", @"a\u2028b\u2029c");
        lineCheck(@"L9 nel", [@"a" stringByAppendingString:[u(0x0085) stringByAppendingString:@"b"]]);
        lineCheck(@"L10 trailing_cr", @"a\r");
        lineCheck(@"L14 only_crlf", @"\r\n");
        lineCheck(@"L15 crlf_ab", @"a\r\nb");

        {
            char buf[256];
            BOOL ok = [@"abc" getFileSystemRepresentation:buf maxLength:0];
            printf("F8 max0 ok=%d\n", ok);
        }

        {
            const char *p = [@"abc" fileSystemRepresentation];
            printf("R1 abc fsr=%s\n", p ? p : "(null)");
        }
        {
            const char *p = [@"caf\u00e9" fileSystemRepresentation];
            if (p) printf("R2 cafe fsr hex=%s\n", [[hexs((const unsigned char *)p, strlen(p)) description] UTF8String]);
            else printf("R2 cafe fsr=(null)\n");
        }

        {
            NSMutableString *m = [NSMutableString stringWithString:@"cafe"];
            [m appendString:u(0x0301)];
            NSData *d = [[m precomposedStringWithCanonicalMapping] dataUsingEncoding:NSUTF8StringEncoding];
            printf("N1 nfc hex=%s\n", [[hexs([d bytes], [d length]) description] UTF8String]);
        }
        {
            NSData *d = [[@"caf\u00e9" decomposedStringWithCanonicalMapping] dataUsingEncoding:NSUTF8StringEncoding];
            printf("N2 nfd hex=%s\n", [[hexs([d bytes], [d length]) description] UTF8String]);
        }
        {
            NSData *d = [[@"\ufb01" precomposedStringWithCompatibilityMapping] dataUsingEncoding:NSUTF8StringEncoding];
            printf("N3 nfkc hex=%s\n", [[hexs([d bytes], [d length]) description] UTF8String]);
        }
        {
            NSData *d = [[@"\ufb01" decomposedStringWithCompatibilityMapping] dataUsingEncoding:NSUTF8StringEncoding];
            printf("N4 nfkd hex=%s\n", [[hexs([d bytes], [d length]) description] UTF8String]);
        }
        {
            NSMutableString *m = [NSMutableString string];
            [m appendString:u(0x1100)];
            [m appendString:u(0x1161)];
            NSData *d = [[m precomposedStringWithCanonicalMapping] dataUsingEncoding:NSUTF8StringEncoding];
            printf("N5 hangul_nfc hex=%s\n", [[hexs([d bytes], [d length]) description] UTF8String]);
        }
        {
            NSData *d = [[@"\ud55c" decomposedStringWithCanonicalMapping] dataUsingEncoding:NSUTF8StringEncoding];
            printf("N6 hangul_nfd hex=%s\n", [[hexs([d bytes], [d length]) description] UTF8String]);
        }
        {
            NSData *d = [[@"" decomposedStringWithCanonicalMapping] dataUsingEncoding:NSUTF8StringEncoding];
            printf("N7 empty nfd len=%lu\n", (unsigned long)[d length]);
        }
        lineCheck(@"L11 crlf_pair", @"a\r\n\r\nb");
        lineCheck(@"L12 stop", @"a\nb\nc");

        {
            NSMutableArray *lines = [NSMutableArray array];
            [@"a\nb\nc" enumerateLinesUsingBlock:^(NSString *line, BOOL *stop) {
                [lines addObject:esc(line)];
                if ([lines count] == 1) *stop = YES;
            }];
            emit(@"L13 stop_after_first", list(lines));
        }

        {
            char buf[256];
            memset(buf, 0x7f, sizeof(buf));
            BOOL ok = [@"abc" getFileSystemRepresentation:buf maxLength:sizeof(buf)];
            printf("F1 abc ok=%d hex=%s\n", ok, [[hexs((unsigned char *)buf, 4) description] UTF8String]);
        }
        {
            char buf[256];
            memset(buf, 0x7f, sizeof(buf));
            BOOL ok = [@"caf\u00e9" getFileSystemRepresentation:buf maxLength:sizeof(buf)];
            NSUInteger n = ok ? strlen(buf) + 1 : 0;
            printf("F2 cafe ok=%d hex=%s\n", ok, [[hexs((unsigned char *)buf, n) description] UTF8String]);
        }
        {
            char buf[256];
            memset(buf, 0x7f, sizeof(buf));
            BOOL ok = [@"cafe\u0301" getFileSystemRepresentation:buf maxLength:sizeof(buf)];
            NSUInteger n = ok ? strlen(buf) + 1 : 0;
            printf("F3 cafe_nfd ok=%d hex=%s\n", ok, [[hexs((unsigned char *)buf, n) description] UTF8String]);
        }
        {
            char buf[256];
            memset(buf, 0x7f, sizeof(buf));
            BOOL ok = [@"\U0001F600x" getFileSystemRepresentation:buf maxLength:sizeof(buf)];
            NSUInteger n = ok ? strlen(buf) + 1 : 0;
            printf("F4 emoji ok=%d hex=%s\n", ok, [[hexs((unsigned char *)buf, n) description] UTF8String]);
        }
        {
            char buf[256];
            memset(buf, 0x7f, sizeof(buf));
            BOOL ok = [@"abc" getFileSystemRepresentation:buf maxLength:3];
            printf("F5 max3 ok=%d\n", ok);
        }
        {
            char buf[256];
            memset(buf, 0x7f, sizeof(buf));
            BOOL ok = [@"abc" getFileSystemRepresentation:buf maxLength:4];
            printf("F6 max4 ok=%d hex=%s\n", ok, [[hexs((unsigned char *)buf, 4) description] UTF8String]);
        }
        {
            char buf[256];
            memset(buf, 0x7f, sizeof(buf));
            BOOL ok = [@"" getFileSystemRepresentation:buf maxLength:sizeof(buf)];
            NSUInteger n = ok ? strlen(buf) + 1 : 0;
            printf("F7 empty ok=%d hex=%s\n", ok, [[hexs((unsigned char *)buf, n) description] UTF8String]);
        }

        {
            NSCharacterSet *allowed = [NSCharacterSet characterSetWithCharactersInString:@"abc-._~"];
            emit(@"P1 basic", [@"a b/c?d=\u00e9\U0001F600" stringByAddingPercentEncodingWithAllowedCharacters:allowed]);
            emit(@"P2 empty", [@"" stringByAddingPercentEncodingWithAllowedCharacters:allowed]);
            emit(@"P3 all_allowed", [@"abc-._~" stringByAddingPercentEncodingWithAllowedCharacters:allowed]);
            emit(@"P7 nonascii_allowed", [@"a\u00e9b" stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet characterSetWithCharactersInString:@"a\u00e9b"]]);
            emit(@"P8 reserved_allowed", [@"a%20b" stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet characterSetWithCharactersInString:@"%"] ]);
            {
                unichar nb[3] = {'a', 0, 'b'};
                NSString *withNul = [NSString stringWithCharacters:nb length:3];
                NSString *enc = [withNul stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet characterSetWithCharactersInString:@"ab"]];
                NSData *d = [enc dataUsingEncoding:NSUTF8StringEncoding];
                printf("P9 nul hex=%s len=%lu\n", [[hexs((const unsigned char *)[d bytes], [d length]) description] UTF8String], (unsigned long)[d length]);
            }
            emit(@"P10 space_allowed", [@"a b" stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet characterSetWithCharactersInString:@" "]]);
        }

        emit(@"S1 empty", list([@"dir" stringsByAppendingPaths:[NSArray array]]));
        emit(@"S2 tmp_x", list([@"dir" stringsByAppendingPaths:[NSArray arrayWithObjects:@"/tmp", @"x", nil]]));
        emit(@"S3 trailing", list([@"a/" stringsByAppendingPaths:[NSArray arrayWithObjects:@"b", @"", nil]]));
        emit(@"S4 abs", list([@"a" stringsByAppendingPaths:[NSArray arrayWithObject:@"/b"]]));
        emit(@"S5 dbl_slash", [@"a//" stringByAppendingPathComponent:@"b"]);
        emit(@"S6 root_x", [@"/" stringByAppendingPathComponent:@"x"]);
        emit(@"S7 root_empty", [@"/" stringByAppendingPathComponent:@""]);
        emit(@"S8 empty_abs", [@"" stringByAppendingPathComponent:@"/x"]);
        emit(@"S9 other_trail", [@"a" stringByAppendingPathComponent:@"b/"]);
        emit(@"S10 other_slash", [@"a" stringByAppendingPathComponent:@"/"]);
        emit(@"S11 other_dbl", [@"a" stringByAppendingPathComponent:@"//b"]);

        {
            NSString *root = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F118-complete"];
            NSFileManager *fm = [NSFileManager defaultManager];
            [fm createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:NULL];
            [fm createDirectoryAtPath:[root stringByAppendingPathComponent:@"adir"] withIntermediateDirectories:YES attributes:nil error:NULL];
            [fm createDirectoryAtPath:[root stringByAppendingPathComponent:@"sub"] withIntermediateDirectories:YES attributes:nil error:NULL];
            [@"x" writeToFile:[root stringByAppendingPathComponent:@"alpha.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
            [@"x" writeToFile:[root stringByAppendingPathComponent:@"alphabet.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
            [@"x" writeToFile:[root stringByAppendingPathComponent:@"Alpha2.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
            [@"x" writeToFile:[root stringByAppendingPathComponent:@"bravo.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
            [@"x" writeToFile:[root stringByAppendingPathComponent:@"bravo2.dat"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
            [@"x" writeToFile:[root stringByAppendingPathComponent:@"adir/x.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
            [@"x" writeToFile:[root stringByAppendingPathComponent:@"sub/beta.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];

            NSString *prefix = [root stringByAppendingPathComponent:@"al"];
            NSString *outName = nil;
            NSArray *matches = nil;
            NSUInteger n = [prefix completePathIntoString:&outName caseSensitive:YES matchesIntoArray:&matches filterTypes:nil];
            NSMutableArray *norm = [NSMutableArray array];
            NSUInteger i;
            for (i = 0; i < [matches count]; i++)
                [norm addObject:[[matches objectAtIndex:i] stringByReplacingOccurrencesOfString:root withString:@"<TMP>"]];
            [norm sortUsingSelector:@selector(compare:)];
            printf("K1 n=%lu out=%s matches=%s\n", (unsigned long)n,
                   outName ? [[outName stringByReplacingOccurrencesOfString:root withString:@"<TMP>"] UTF8String] : "(nil)",
                   [[norm componentsJoinedByString:@" "] UTF8String]);

            outName = nil; matches = nil;
            n = [[root stringByAppendingPathComponent:@"BR"] completePathIntoString:&outName caseSensitive:NO matchesIntoArray:&matches filterTypes:[NSArray arrayWithObject:@"txt"]];
            norm = [NSMutableArray array];
            for (i = 0; i < [matches count]; i++)
                [norm addObject:[[matches objectAtIndex:i] stringByReplacingOccurrencesOfString:root withString:@"<TMP>"]];
            [norm sortUsingSelector:@selector(compare:)];
            printf("K2 n=%lu out=%s matches=%s\n", (unsigned long)n,
                   outName ? [[outName stringByReplacingOccurrencesOfString:root withString:@"<TMP>"] UTF8String] : "(nil)",
                   [[norm componentsJoinedByString:@" "] UTF8String]);

            outName = nil; matches = nil;
            n = [[root stringByAppendingString:@"/"] completePathIntoString:&outName caseSensitive:YES matchesIntoArray:&matches filterTypes:nil];
            norm = [NSMutableArray array];
            for (i = 0; i < [matches count]; i++)
                [norm addObject:[[matches objectAtIndex:i] stringByReplacingOccurrencesOfString:root withString:@"<TMP>"]];
            [norm sortUsingSelector:@selector(compare:)];
            printf("K3 n=%lu out=%s matches=%s\n", (unsigned long)n,
                   outName ? [[outName stringByReplacingOccurrencesOfString:root withString:@"<TMP>"] UTF8String] : "(nil)",
                   [[norm componentsJoinedByString:@" "] UTF8String]);

            outName = nil; matches = nil;
            n = [[root stringByAppendingPathComponent:@"zzz"] completePathIntoString:&outName caseSensitive:YES matchesIntoArray:&matches filterTypes:nil];
            printf("K4 n=%lu out=%s count=%lu\n", (unsigned long)n,
                   outName ? [outName UTF8String] : "(nil)", (unsigned long)[matches count]);

            [fm removeItemAtPath:root error:NULL];
        }

        {
            NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F118-probe-io.txt"];
            NSError *err = nil;
            BOOL w = [@"line1\nline2\n" writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:&err];
            printf("I1 write=%d\n", w);
            NSString *back = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:&err];
            emit(@"I2 readback", back ? esc(back) : @"nil");
            [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
        }
    }
    return 0;
}
