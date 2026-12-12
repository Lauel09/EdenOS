#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>

static void run(const char *utf8, CFRange range, int8_t dir) {
    CFStringRef s = CFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8);
    CFAttributedStringRef a = CFAttributedStringCreate(NULL, s, NULL);
    uint8_t levels[64], bases[64];
    memset(levels, 0xEE, sizeof(levels));
    memset(bases, 0xEE, sizeof(bases));
    bool r = CFAttributedStringGetBidiLevelsAndResolvedDirections(a, range, dir, levels, bases);
    printf("str=[%s] range=%ld,%ld dir=%d ret=%d levels=", utf8, (long)range.location, (long)range.length, dir, r);
    for (CFIndex i = 0; i < range.length && i < 16; i++) printf("%02x", levels[i]);
    printf(" bases=");
    for (CFIndex i = 0; i < range.length && i < 16; i++) printf("%02x", bases[i]);
    printf("\n");
    CFRelease(a);
    CFRelease(s);
}

int main(void) {
    @autoreleasepool {
        run("hello", CFRangeMake(0, 5), -1);
        run("hello", CFRangeMake(0, 5), 0);
        run("hello", CFRangeMake(0, 5), 1);
        run("hello world", CFRangeMake(0, 11), 1);
        const char *heb = "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d";
        run(heb, CFRangeMake(0, 4), -1);
        run(heb, CFRangeMake(0, 4), 0);
        run(heb, CFRangeMake(0, 4), 1);
        const char *mix = "abc \xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d def";
        run(mix, CFRangeMake(0, 12), -1);
        run(mix, CFRangeMake(0, 12), 0);
        run(mix, CFRangeMake(0, 12), 1);
        run(mix, CFRangeMake(4, 4), -1);
        run("hello", CFRangeMake(1, 3), -1);
        run("hello", CFRangeMake(0, 0), -1);
    }
    return 0;
}
