/* w5-plistprobe.m -- compare Foundation plist parsing between host macOS and
 * the guest.  Prints one deterministic line per input; the same binary is
 * compiled against the host SDK and the ravynOS SDK and the outputs compared.
 *
 * Apple semantics: NSPropertyListSerialization +propertyListFromData:... uses
 * CFPropertyListCreateWithData (binary, XML and old-style), returning nil and
 * an error description on malformed input and never writing to stderr.
 *
 * Usage: w5-plistprobe FILE...
 */
/* Import only the headers we use: the ravynOS SDK's umbrella Foundation.h
 * pulls in CoreServices/CFNetwork headers that are not staged in the guest. */
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSException.h>
#include <stdio.h>
#include <string.h>

static void probe(NSString *path) {
    fflush(stdout);
    NSData *data = [NSData dataWithContentsOfFile:path];
    if (data == nil) { printf("PLISTPROBE %s NILDATA none\n", [path UTF8String]); return; }
    NSPropertyListFormat fmt = 0;
    NSString *err = nil;
    id obj = nil;
    @try {
        obj = [NSPropertyListSerialization propertyListFromData:data
                                              mutabilityOption:NSPropertyListImmutable
                                                        format:&fmt
                                              errorDescription:&err];
    } @catch (NSException *e) { obj = nil; }
    const char *full = [path UTF8String];
    const char *slash = strrchr(full, '/');
    const char *name = slash ? slash + 1 : full;
    const char *fmts = "none";
    switch (fmt) {
        case NSPropertyListOpenStepFormat: fmts = "openstep"; break;
        case NSPropertyListXMLFormat_v1_0: fmts = "xml"; break;
        case NSPropertyListBinaryFormat_v1_0: fmts = "binary"; break;
    }
    if (obj == nil) { printf("PLISTPROBE %s NIL %s\n", name, fmts); return; }
    if ([obj isKindOfClass:[NSDictionary class]])
        printf("PLISTPROBE %s DICT:%lu %s\n", name,
               (unsigned long)[(NSDictionary *)obj count], fmts);
    else if ([obj isKindOfClass:[NSArray class]])
        printf("PLISTPROBE %s ARRAY:%lu %s\n", name,
               (unsigned long)[(NSArray *)obj count], fmts);
    else if ([obj isKindOfClass:[NSString class]])
        printf("PLISTPROBE %s STRING:%s %s\n", name, [[obj description] UTF8String], fmts);
    else if ([obj isKindOfClass:[NSData class]])
        printf("PLISTPROBE %s DATA:%lu %s\n", name,
               (unsigned long)[(NSData *)obj length], fmts);
    else if ([obj isKindOfClass:[NSNumber class]])
        printf("PLISTPROBE %s NUMBER:%s %s\n", name, [[obj description] UTF8String], fmts);
    else if ([obj isKindOfClass:[NSDate class]])
        printf("PLISTPROBE %s DATE %s\n", name, fmts);
    else
        printf("PLISTPROBE %s OTHER:%s %s\n", name,
               [[[obj class] description] UTF8String], fmts);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    for (int i = 1; i < argc; i++)
        probe([NSString stringWithUTF8String:argv[i]]);
    [pool release];
    return 0;
}
