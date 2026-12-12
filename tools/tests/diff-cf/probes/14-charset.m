#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
static void show(NSString *name, NSCharacterSet *cs) {
    CFCharacterSetRef cfset = (CFCharacterSetRef)cs;
    NSUInteger count = 0; unichar first = 0xFFFF, last = 0; BOOL have = NO;
    for (unsigned int c = 0; c < 0x10000; c++) {
        if (CFCharacterSetIsCharacterMember(cfset, c)) { count++; if (!have) { first = c; have = YES; } last = c; }
    }
    printf("%s count=%lu first=%u last=%u\n", [name UTF8String], (unsigned long)count, first, last);
    printf("%s cfMember %d %d cfCountSample %d\n", [name UTF8String],
        CFCharacterSetIsCharacterMember(cfset, 'a'), CFCharacterSetIsCharacterMember(cfset, ' '),
        CFCharacterSetIsCharacterMember(cfset, 0x4E2D));
}
int main(void) {
    @autoreleasepool {
        show(@"control", [NSCharacterSet controlCharacterSet]);
        show(@"whitespace", [NSCharacterSet whitespaceCharacterSet]);
        show(@"wsNL", [NSCharacterSet whitespaceAndNewlineCharacterSet]);
        show(@"digit", [NSCharacterSet decimalDigitCharacterSet]);
        show(@"letter", [NSCharacterSet letterCharacterSet]);
        show(@"lower", [NSCharacterSet lowercaseLetterCharacterSet]);
        show(@"upper", [NSCharacterSet uppercaseLetterCharacterSet]);
        show(@"punct", [NSCharacterSet punctuationCharacterSet]);
        show(@"alnum", [NSCharacterSet alphanumericCharacterSet]);
        show(@"illegal", [NSCharacterSet illegalCharacterSet]);
        show(@"nonBase", [NSCharacterSet nonBaseCharacterSet]);
        NSCharacterSet *ws = [NSCharacterSet whitespaceCharacterSet];
        NSUInteger oc = 0, cc = 0;
        for (unsigned int c = 0; c < 0x10000; c++) {
            if ([ws characterIsMember:c]) oc++;
            if (CFCharacterSetIsCharacterMember((CFCharacterSetRef)ws, c)) cc++;
        }
        printf("diag ws objcCount=%lu cfCount=%lu bitmapLen=%lu\n", (unsigned long)oc, (unsigned long)cc, (unsigned long)[[ws bitmapRepresentation] length]);
        NSCharacterSet *inv = [[NSCharacterSet alphanumericCharacterSet] invertedSet];
        printf("invA %d invSpace %d\n", [inv characterIsMember:'a'], [inv characterIsMember:' ']);
        CFMutableCharacterSetRef m = CFCharacterSetCreateMutable(NULL);
        CFCharacterSetAddCharactersInRange(m, CFRangeMake(0x41, 26));
        printf("mutable A %d a %d countCheck %d\n", CFCharacterSetIsCharacterMember(m, 'A'), CFCharacterSetIsCharacterMember(m, 'a'), CFCharacterSetIsCharacterMember(m, 'Z'));
        CFCharacterSetRemoveCharactersInRange(m, CFRangeMake(0x41, 1));
        printf("afterRemove A %d B %d\n", CFCharacterSetIsCharacterMember(m, 'A'), CFCharacterSetIsCharacterMember(m, 'B'));
    }
    return 0;
}
