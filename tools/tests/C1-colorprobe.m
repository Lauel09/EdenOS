/* C1-colorprobe - report NSColor catalog colors and available color lists.
 *
 * Built for both the host Mac (C1-hostbuild.sh) and the guest sysroot
 * (C1-build-colorprobe.sh).  Prints one stable line per fact so a gate can
 * compare guest against host with grep.  Uses only public SDK APIs:
 * NSColorList.h (availableColorLists) and NSColor catalog colors.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

int main(void)
{
    @autoreleasepool {
        NSFileManager *fm = [NSFileManager defaultManager];
        BOOL exists = [fm fileExistsAtPath:@"/System/Library/Colors"];
        printf("C1 COLORSDIR exists=%d\n", (int)exists);
        NSArray *files = [fm contentsOfDirectoryAtPath:@"/System/Library/Colors"
                                                 error:NULL];
        printf("C1 COLORSDIR files=%lu\n", (unsigned long)[files count]);

        NSArray *lists = [NSColorList availableColorLists];
        NSMutableArray *names = [NSMutableArray arrayWithCapacity:[lists count]];
        for (NSColorList *list in lists) {
            NSString *name = [list name];
            if (name != nil)
                [names addObject:name];
        }
        printf("C1 LISTS %s\n", [[names componentsJoinedByString:@","] UTF8String]);

        NSColor *catalog = [NSColor colorWithCatalogName:@"System"
                                               colorName:@"controlColor"];
        printf("C1 controlColor class=%s\n",
               [[[catalog class] description] UTF8String]);
        NSColor *rgb = [catalog colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        printf("C1 controlColor space=%s\n", [[rgb colorSpaceName] UTF8String]);
        CGFloat r = 0, g = 0, b = 0, a = 0;
        [rgb getRed:&r green:&g blue:&b alpha:&a];
        printf("C1 controlColor r=%.6f g=%.6f b=%.6f a=%.6f\n", r, g, b, a);
        fflush(stdout);
    }
    return 0;
}
