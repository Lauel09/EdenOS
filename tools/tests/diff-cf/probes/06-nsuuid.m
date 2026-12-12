#import <Foundation/Foundation.h>
#import <objc/runtime.h>
static void hexbytes(NSUUID *u, char *out) {
    unsigned char b[16]; [u getUUIDBytes:b];
    for (int i = 0; i < 16; i++) sprintf(out + i * 2, "%02x", b[i]);
    out[32] = 0;
}
int main(void) {
    @autoreleasepool {
        NSUUID *u = [[NSUUID alloc] initWithUUIDString:@"E621E1F8-C36C-495A-93FC-0C247A3E6E5F"];
        char hx[33]; hexbytes(u, hx);
        printf("str %s bytes %s descEq %d class %s\n", [[u UUIDString] UTF8String], hx, [[u description] isEqualToString:[u UUIDString]], object_getClassName(u));
        printf("hash %lu\n", (unsigned long)[u hash]);
        NSUUID *lo = [[NSUUID alloc] initWithUUIDString:@"e621e1f8-c36c-495a-93fc-0c247a3e6e5f"];
        printf("lower eq %d hashEq %d cmp %ld\n", [u isEqual:lo], [u hash] == [lo hash], (long)[u compare:lo]);
        unsigned char raw[16] = {0};
        NSUUID *z = [[NSUUID alloc] initWithUUIDBytes:raw];
        printf("zero str %s hash %lu\n", [[z UUIDString] UTF8String], (unsigned long)[z hash]);
        NSUUID *a = [[NSUUID alloc] initWithUUIDString:@"00000000-0000-0000-0000-000000000001"];
        NSUUID *b = [[NSUUID alloc] initWithUUIDString:@"00000000-0000-0000-0000-000000000002"];
        printf("cmp %ld %ld eq %d\n", (long)[a compare:b], (long)[b compare:a], [a isEqual:b]);
        printf("bad nil %d %d %d %d\n", [[NSUUID alloc] initWithUUIDString:@"xyz"] == nil,
            [[NSUUID alloc] initWithUUIDString:@"E621E1F8"] == nil,
            [[NSUUID alloc] initWithUUIDString:@"E621E1F8C36C495A93FC0C247A3E6E5F"] == nil,
            [[NSUUID alloc] initWithUUIDString:@"{E621E1F8-C36C-495A-93FC-0C247A3E6E5F}"] == nil);
        printf("copyEq %d copyClass %s\n", [[u copy] isEqual:u], object_getClassName([u copy]));
        NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:u];
        NSUUID *back = [NSKeyedUnarchiver unarchiveObjectWithData:arch];
        printf("archRoundtrip %d class %s\n", [back isEqual:u], object_getClassName(back));
        NSUUID *r1 = [NSUUID UUID], *r2 = [NSUUID UUID];
        NSString *rs = [r1 UUIDString];
        BOOL hexOK = YES;
        for (NSUInteger i = 0; i < [rs length]; i++) {
            unichar c = [rs characterAtIndex:i];
            if (c == '-') continue;
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) hexOK = NO;
        }
        printf("rand len %lu ver %c varOk %d hex %d neq %d\n", (unsigned long)[rs length], [rs characterAtIndex:14],
            strchr("89AB", [rs characterAtIndex:19]) != NULL, hexOK, ![r1 isEqual:r2]);
        NSUUID *w = [[NSUUID alloc] initWithUUIDBytes:(unsigned char[]){0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15}];
        printf("bytesInit %s hash %lu\n", [[w UUIDString] UTF8String], (unsigned long)[w hash]);
    }
    return 0;
}
