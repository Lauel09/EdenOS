/* Host/guest probe for D1 step 2: which component does NSNib open?
 *
 * Host: build a minimal bundle, stamp every `keyedobjects*` component with an
 * old access time, call the public -initWithNibNamed:bundle:, then read atime
 * back.  The component whose atime advanced is the one Apple's NSNib opened.
 * Guest: report +componentPathForNibPath:, the path ravyn's NSNib reads.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <Foundation/NSPathUtilities.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>

#ifdef __ravynos__
@interface NSNib (D1Selection)
+ (NSString *)componentPathForNibPath:(NSString *)path;
@end
#endif

static const char *base(const char *p) {
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    int i;
    printf("D1SEL-BEGIN\n");
    for (i = 1; i < argc; i++) {
        NSString *dir = [NSString stringWithUTF8String:argv[i]];
        NSBundle *bundle = [NSBundle bundleWithPath:dir];
        NSString *nibPath = [bundle pathForResource:@"Case" ofType:@"nib"];
#ifdef __ravynos__
        NSString *chosen = [NSNib componentPathForNibPath:nibPath];
        BOOL isDir = NO;
        [[NSFileManager defaultManager] fileExistsAtPath:nibPath isDirectory:&isDir];
        if (isDir && [chosen isEqualToString:nibPath])
            printf("D1SEL %s (nil)\n", base(argv[i]));
        else {
            const char *p = [chosen fileSystemRepresentation];
            printf("D1SEL %s %s\n", base(argv[i]), p ? base(p) : "(nil)");
        }
#else
        BOOL isDir = NO;
        [[NSFileManager defaultManager] fileExistsAtPath:nibPath isDirectory:&isDir];
        NSMutableArray *paths = [NSMutableArray array];
        if (!isDir) {
            [paths addObject:nibPath];
        } else {
            NSArray *files = [[NSFileManager defaultManager]
                              contentsOfDirectoryAtPath:nibPath error:NULL];
            NSString *f;
            for (f in files) {
                if ([f hasPrefix:@"keyedobjects"])
                    [paths addObject:[nibPath stringByAppendingPathComponent:f]];
            }
        }
        NSString *f;
        for (f in paths) {
            struct timeval tv[2];
            tv[0].tv_sec = 1577836800; tv[0].tv_usec = 0;   /* old atime */
            tv[1].tv_sec = 1577836800; tv[1].tv_usec = 0;   /* old mtime */
            utimes([f fileSystemRepresentation], tv);
        }
        NSNib *nib = [[NSNib alloc] initWithNibNamed:@"Case" bundle:bundle];
        NSString *selected = @"(nil)";
        for (f in paths) {
            struct stat st;
            if (stat([f fileSystemRepresentation], &st) == 0 &&
                st.st_atimespec.tv_sec > 1577836800 + 100) {
                selected = [f lastPathComponent];
                break;
            }
        }
        printf("D1SEL %s %s\n", base(argv[i]), [selected UTF8String]);
        [nib release];
#endif
    }
    printf("D1SEL-END\n");
    [pool release];
    return 0;
}
