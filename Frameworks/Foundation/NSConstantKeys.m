/* ravynOS Foundation constant strings and helpers that macOS binaries
   import from Foundation; values from host probes (tools/tests/diff-cf). */
#import <Foundation/NSError.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSString.h>
#import <Foundation/NSFileManager.h>
#include <string.h>

NSString *const NSDebugDescriptionErrorKey = @"NSDebugDescription";
NSString *const NSURLErrorKey = @"NSURL";
NSString *const NSFileExtensionHidden = @"NSFileExtensionHidden";
NSString *const NSKeyedArchiveRootObjectKey = @"root";
NSString *const NSUserActivityTypeBrowsingWeb = @"NSUserActivityTypeBrowsingWeb";

const NSEdgeInsets NSEdgeInsetsZero = {0, 0, 0, 0};

NSString *NSFileTypeForHFSTypeCode(unsigned int hfsFileTypeCode) {
    char bytes[5];
    bytes[0] = (char)(hfsFileTypeCode >> 24);
    bytes[1] = (char)(hfsFileTypeCode >> 16);
    bytes[2] = (char)(hfsFileTypeCode >> 8);
    bytes[3] = (char)hfsFileTypeCode;
    bytes[4] = 0;
    NSString *content = [[[NSString alloc] initWithBytes:bytes length:strlen(bytes)
        encoding:NSMacOSRomanStringEncoding] autorelease];
    return [NSString stringWithFormat:@"'%@'", content];
}
