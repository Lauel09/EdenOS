#import <Foundation/Foundation.h>
int main(void) {
    @autoreleasepool {
        NSProcessInfo *pi = [NSProcessInfo processInfo];
        printf("processName %s\n", [[pi processName] UTF8String]);
        printf("arg0base %s argc %lu\n", [[[pi arguments] objectAtIndex:0] lastPathComponent] ? [[[[pi arguments] objectAtIndex:0] lastPathComponent] UTF8String] : "(null)", (unsigned long)[[pi arguments] count]);
        printf("osverSel %d atLeastSel %d\n", [pi respondsToSelector:NSSelectorFromString(@"operatingSystemVersion")], [pi respondsToSelector:NSSelectorFromString(@"isOperatingSystemAtLeastVersion:")]);
        printf("uptimePos %d pidPos %d ppidPos %d\n", [pi systemUptime] > 0, [pi processIdentifier] > 0, [pi processIdentifier] >= 0);
        printf("envCountPos %d hostNonEmpty %d cpuPos %d memPos %d\n", [[pi environment] count] > 0, [[pi hostName] length] > 0, [pi processorCount] > 0, [pi physicalMemory] > 0);
        printf("globallyUniqueFmt %d\n", [[pi globallyUniqueString] length] >= 8);
        printf("envHomeBool %d\n", [[pi environment] objectForKey:@"HOME"] != nil);
    }
    return 0;
}
