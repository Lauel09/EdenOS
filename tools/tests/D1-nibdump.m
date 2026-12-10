/* Guest probe for D1 step 1: dump (or digest) the decoded NIBArchive tree
 * through the in-guest AppKit NSNibArchiveDecoder.  Mirrors D1-nibdump.c. */
#import <Foundation/Foundation.h>
#import "NSNibArchiveDecoder.h"
#include <stdio.h>
#include <string.h>

static const char *base(const char *p) {
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    int digest = (argc > 1 && strcmp(argv[1], "--digest") == 0);
    int i = digest ? 2 : 1;
    printf("D1NIB-BEGIN\n");
    for (; i < argc; i++) {
        NSData *data = [NSData dataWithContentsOfFile:
                        [NSString stringWithUTF8String:argv[i]]];
        if (data == nil) { printf("D1NIB %s OPEN-FAIL\n", base(argv[i])); continue; }
        NSNibArchiveDecoder *decoder = [[NSNibArchiveDecoder alloc] initWithData:data];
        if (decoder == nil) { printf("D1NIB %s OPEN-FAIL\n", base(argv[i])); continue; }
        if (digest) {
            uint64_t h; uint32_t lines;
            d1_archive_digest((const unsigned char *)[data bytes],
                              (uint32_t)[data length], &h, &lines);
            printf("D1NIB %s %016llx %u\n", base(argv[i]),
                   (unsigned long long)h, lines);
        } else {
            printf("=== %s ===\n", base(argv[i]));
            [decoder dumpToStdout];
        }
        [decoder release];
    }
    printf("D1NIB-END\n");
    [pool release];
    return 0;
}
