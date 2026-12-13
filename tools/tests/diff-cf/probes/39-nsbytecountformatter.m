#import <Foundation/Foundation.h>

static void show(NSByteCountFormatter *f, long long n) {
    printf("[%s]\n", [[f stringFromByteCount:n] UTF8String]);
}

int main(void) {
    @autoreleasepool {
        NSByteCountFormatter *d = [[NSByteCountFormatter alloc] init];
        long long nums[] = {0, 1, 999, 1000, 1023, 1024, 1500, 1536, 999994,
            1000000, 1048576, 123456789, -1, -1024, 1LL << 40, 1LL << 50};
        for (unsigned i = 0; i < sizeof(nums) / sizeof(nums[0]); i++) {
            printf("%lld ", nums[i]);
            show(d, nums[i]);
        }
        for (int style = 0; style <= 3; style++) {
            printf("style%d %lld %s\n", style, 1500LL,
                [[NSByteCountFormatter stringFromByteCount:1500 countStyle:(NSByteCountFormatterCountStyle)style] UTF8String]);
            printf("style%d %lld %s\n", style, 1048576LL,
                [[NSByteCountFormatter stringFromByteCount:1048576 countStyle:(NSByteCountFormatterCountStyle)style] UTF8String]);
        }
        NSByteCountFormatter *u = [[NSByteCountFormatter alloc] init];
        [u setAllowedUnits:NSByteCountFormatterUseKB];
        printf("kb %s\n", [[u stringFromByteCount:5000] UTF8String]);
        [u setAllowedUnits:NSByteCountFormatterUseBytes];
        printf("bytes %s\n", [[u stringFromByteCount:999] UTF8String]);
        [u setAllowedUnits:NSByteCountFormatterUseDefault];
        [u setIncludesUnit:NO];
        printf("nounit %s\n", [[u stringFromByteCount:1500] UTF8String]);
        [u setIncludesUnit:YES];
        [u setIncludesCount:NO];
        printf("nocount %s\n", [[u stringFromByteCount:1500] UTF8String]);
        [u setIncludesCount:YES];
        [u setIncludesActualByteCount:YES];
        printf("actual %s\n", [[u stringFromByteCount:1500] UTF8String]);
        [u setIncludesActualByteCount:NO];
        [u setAllowsNonnumericFormatting:NO];
        printf("zero-nonnum %s\n", [[u stringFromByteCount:0] UTF8String]);
        printf("obj %s\n", [[u stringForObjectValue:[NSNumber numberWithLongLong:2048]] UTF8String]);
        printf("objstr %s\n", [[u stringForObjectValue:@"x"] UTF8String] ?: "(nil)");
        printf("defaults %lu %ld %d %d %d %d %d %d\n",
            (unsigned long)[d allowedUnits], (long)[d countStyle],
            [d allowsNonnumericFormatting], [d includesUnit], [d includesCount],
            [d includesActualByteCount], [d isAdaptive], [d zeroPadsFractionDigits]);
        NSByteCountFormatter *z = [[NSByteCountFormatter alloc] init];
        [z setZeroPadsFractionDigits:YES];
        printf("zeropad %s %s\n", [[z stringFromByteCount:1024] UTF8String],
            [[z stringFromByteCount:1587] UTF8String]);
        NSByteCountFormatter *a = [[NSByteCountFormatter alloc] init];
        [a setAdaptive:YES];
        printf("adaptive %s %s\n", [[a stringFromByteCount:1024] UTF8String],
            [[a stringFromByteCount:1500] UTF8String]);
    }
    return 0;
}
