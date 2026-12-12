#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>

static void dump(const char *tag, CFStringTokenizerRef t) {
    printf("%s\n", tag);
    int guard = 0;
    CFStringTokenizerTokenType ty;
    while ((ty = CFStringTokenizerAdvanceToNextToken(t)) != kCFStringTokenizerTokenNone && guard++ < 30) {
        CFRange r = CFStringTokenizerGetCurrentTokenRange(t);
        printf("  ty=0x%lx [%ld,%ld]", (unsigned long)ty, (long)r.location, (long)r.length);
        CFRange sub[8];
        CFIndex n = CFStringTokenizerGetCurrentSubTokens(t, sub, 8, NULL);
        printf(" sub=%ld", (long)n);
        for (CFIndex i = 0; i < n && i < 8; i++) printf(" %ld,%ld", (long)sub[i].location, (long)sub[i].length);
        printf("\n");
    }
}

int main(void) {
    @autoreleasepool {
        CFLocaleRef loc = CFLocaleCreate(NULL, CFSTR("en_US"));
        CFStringRef s = CFSTR("The quick brown fox, jumps 42 times! 3.14 is pi. Next sentence here.");
        CFIndex len = CFStringGetLength(s);
        printf("typeid nonzero=%d\n", CFStringTokenizerGetTypeID() != 0);
        CFStringTokenizerRef t = CFStringTokenizerCreate(NULL, s, CFRangeMake(0, len), kCFStringTokenizerUnitWord, loc);
        dump("word", t);
        t = CFStringTokenizerCreate(NULL, s, CFRangeMake(0, len), kCFStringTokenizerUnitSentence, loc);
        dump("sentence", t);
        t = CFStringTokenizerCreate(NULL, s, CFRangeMake(0, len), kCFStringTokenizerUnitParagraph, loc);
        dump("paragraph", t);
        t = CFStringTokenizerCreate(NULL, s, CFRangeMake(0, len), kCFStringTokenizerUnitLineBreak, loc);
        dump("linebreak", t);
        t = CFStringTokenizerCreate(NULL, s, CFRangeMake(0, len), kCFStringTokenizerUnitWordBoundary, loc);
        dump("wordboundary", t);
        t = CFStringTokenizerCreate(NULL, CFSTR("\u05e9\u05dc\u05d5\u05dd hello"), CFRangeMake(0, 10), kCFStringTokenizerUnitWord, loc);
        dump("hebrew", t);
        t = CFStringTokenizerCreate(NULL, CFSTR("one two three"), CFRangeMake(0, 13), kCFStringTokenizerUnitWord, loc);
        printf("goto0=%lu\n", (unsigned long)CFStringTokenizerGoToTokenAtIndex(t, 0));
        printf("goto4=%lu range=%ld,%ld\n", (unsigned long)CFStringTokenizerGoToTokenAtIndex(t, 4), (long)CFStringTokenizerGetCurrentTokenRange(t).location, (long)CFStringTokenizerGetCurrentTokenRange(t).length);
        printf("goto12=%lu range=%ld,%ld\n", (unsigned long)CFStringTokenizerGoToTokenAtIndex(t, 12), (long)CFStringTokenizerGetCurrentTokenRange(t).location, (long)CFStringTokenizerGetCurrentTokenRange(t).length);
        printf("goto99=%lu range=%ld,%ld\n", (unsigned long)CFStringTokenizerGoToTokenAtIndex(t, 99), (long)CFStringTokenizerGetCurrentTokenRange(t).location, (long)CFStringTokenizerGetCurrentTokenRange(t).length);
        CFStringTokenizerSetString(t, CFSTR("alpha beta"), CFRangeMake(0, 10));
        dump("setstring", t);
        CFStringTokenizerSetString(t, s, CFRangeMake(4, 15));
        dump("setrange", t);
        CFStringTokenizerRef w = CFStringTokenizerCreate(NULL, CFSTR("hyphenated-compound"), CFRangeMake(0, 19), kCFStringTokenizerUnitWord, loc);
        while (CFStringTokenizerAdvanceToNextToken(w) != kCFStringTokenizerTokenNone) {
            CFRange wr = CFStringTokenizerGetCurrentTokenRange(w);
            CFStringRef latin = CFStringTokenizerCopyCurrentTokenAttribute(w, kCFStringTokenizerAttributeLatinTranscription);
            char lb[64] = "";
            if (latin) { CFStringGetCString(latin, lb, sizeof(lb), kCFStringEncodingUTF8); CFRelease(latin); }
            printf("attr [%ld,%ld] latin=%s\n", (long)wr.location, (long)wr.length, lb);
        }
        CFRelease(loc);
    }
    return 0;
}
