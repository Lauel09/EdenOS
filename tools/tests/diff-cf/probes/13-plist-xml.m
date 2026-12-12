#import <Foundation/Foundation.h>
#import "probeutil.h"
int main(void) {
    @autoreleasepool {
        id plist = @[@"alpha", @(42), @YES, @{@"k": @"v"}, @(3.5)];
        NSError *err = nil;
        NSData *data = [NSPropertyListSerialization dataWithPropertyList:plist format:NSPropertyListXMLFormat_v1_0 options:0 error:&err];
        NSString *xml = data ? [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease] : nil;
        printf("errNil %d lenPos %d startsXml %d doctype %d endsPlist %d\n", err == nil, [data length] > 0,
            [xml hasPrefix:@"<?xml"], [xml containsString:@"<!DOCTYPE plist"], [xml hasSuffix:@"</plist>\n"] || [xml hasSuffix:@"</plist>"]);
        id back = [NSPropertyListSerialization propertyListWithData:data options:0 format:nil error:&err];
        printf("roundtripEq %d\n", [back isEqual:plist]);
        NSData *sorted = [NSPropertyListSerialization dataWithPropertyList:@{@"b": @(2), @"a": @(1)} format:NSPropertyListXMLFormat_v1_0 options:0 error:nil];
        NSString *open = sorted ? [[[NSString alloc] initWithData:sorted encoding:NSUTF8StringEncoding] autorelease] : @"";
        NSRange ra = [open rangeOfString:@"<key>a</key>"];
        NSRange rb = [open rangeOfString:@"<key>b</key>"];
        printf("sortedKeys %d\n", ra.location != NSNotFound && rb.location != NSNotFound && ra.location < rb.location);
        NSData *d2 = [NSPropertyListSerialization dataWithPropertyList:plist format:NSPropertyListOpenStepFormat options:0 error:&err];
        printf("openstep teeth lenPos %d errNil %d\n", [d2 length] > 0, err == nil);
    }
    return 0;
}
