#import <Foundation/Foundation.h>
#import "probeutil.h"

int main(void) {
    @autoreleasepool {
        NSError *err = nil;
        NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"a(b+)(c)?" options:0 error:&err];
        printf("compile errNil=%d groups=%lu\n", err == nil, (unsigned long)[re numberOfCaptureGroups]);

        NSString *s = @"abbbc ab b";
        NSArray *ms = [re matchesInString:s options:0 range:NSMakeRange(0, [s length])];
        printf("matches count=%lu\n", (unsigned long)[ms count]);
        for (NSTextCheckingResult *m in ms) {
            NSRange whole = [m range];
            NSRange g1 = [m rangeAtIndex:1];
            NSRange g2 = [m rangeAtIndex:2];
            printf("m loc=%lu len=%lu g1=%lu,%lu g2NotFound=%d\n", (unsigned long)whole.location,
                (unsigned long)whole.length, (unsigned long)g1.location, (unsigned long)g1.length,
                g2.location == NSNotFound);
        }

        NSString *rep = [re stringByReplacingMatchesInString:s options:0 range:NSMakeRange(0, [s length])
            withTemplate:@"<$1|$2>"];
        printf("replace %s\n", [rep UTF8String]);

        NSRange first = [re rangeOfFirstMatchInString:s options:0 range:NSMakeRange(0, [s length])];
        printf("first loc=%lu len=%lu\n", (unsigned long)first.location, (unsigned long)first.length);

        NSMutableString *mut = [[s mutableCopy] autorelease];
        [re replaceMatchesInString:mut options:0 range:NSMakeRange(0, [mut length]) withTemplate:@"X"];
        printf("mutate %s\n", [mut UTF8String]);

        NSRegularExpression *ci = [NSRegularExpression regularExpressionWithPattern:@"abc" options:NSRegularExpressionCaseInsensitive error:NULL];
        NSRegularExpression *cs = [NSRegularExpression regularExpressionWithPattern:@"abc" options:0 error:NULL];
        printf("ci %lu cs %lu\n", (unsigned long)[ci numberOfMatchesInString:@"ABC" options:0 range:NSMakeRange(0, 3)],
            (unsigned long)[cs numberOfMatchesInString:@"ABC" options:0 range:NSMakeRange(0, 3)]);

        NSRegularExpression *dot = [NSRegularExpression regularExpressionWithPattern:@"a.b" options:NSRegularExpressionDotMatchesLineSeparators error:NULL];
        NSRegularExpression *nodot = [NSRegularExpression regularExpressionWithPattern:@"a.b" options:0 error:NULL];
        printf("dot %lu nodot %lu\n", (unsigned long)[dot numberOfMatchesInString:@"a\nb" options:0 range:NSMakeRange(0, 3)],
            (unsigned long)[nodot numberOfMatchesInString:@"a\nb" options:0 range:NSMakeRange(0, 3)]);

        NSRegularExpression *anchors = [NSRegularExpression regularExpressionWithPattern:@"^b" options:NSRegularExpressionAnchorsMatchLines error:NULL];
        NSRegularExpression *noanchors = [NSRegularExpression regularExpressionWithPattern:@"^b" options:0 error:NULL];
        printf("anchors %lu noanchors %lu\n", (unsigned long)[anchors numberOfMatchesInString:@"a\nb" options:0 range:NSMakeRange(0, 3)],
            (unsigned long)[noanchors numberOfMatchesInString:@"a\nb" options:0 range:NSMakeRange(0, 3)]);

        err = nil;
        NSRegularExpression *bad = [NSRegularExpression regularExpressionWithPattern:@"(" options:0 error:&err];
        printf("invalid nil=%d domain=%s code=%ld\n", bad == nil,
            err ? [[err domain] UTF8String] : "-", err ? (long)[err code] : -1);

        NSTextCheckingResult *tm = [re firstMatchInString:s options:0 range:NSMakeRange(0, [s length])];
        printf("textresult groups=%lu\n", (unsigned long)[tm numberOfRanges]);
    }
    return 0;
}
