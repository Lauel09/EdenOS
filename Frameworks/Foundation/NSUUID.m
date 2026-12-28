#import <Foundation/NSUUID.h>
#import <Foundation/NSZone.h>
#import <Foundation/NSData.h>
#import <Foundation/NSString.h>
#import <Foundation/NSException.h>
#import <objc/runtime.h>
#import <string.h>
#import <stdlib.h>

@interface __NSConcreteUUID : NSUUID
@end

@implementation NSUUID {
    unsigned char _storage[16];
}

static int hexVal(unichar c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void randomBytes(unsigned char b[16]) {
    arc4random_buf(b, 16);
    b[6] = (b[6] & 0x0F) | 0x40;
    b[8] = (b[8] & 0x3F) | 0x80;
}

+ (instancetype)UUID {
    __NSConcreteUUID *u = [[__NSConcreteUUID alloc] init];
    return [u autorelease];
}

- (instancetype)init {
    randomBytes(_storage);
    object_setClass(self, [__NSConcreteUUID class]);
    return self;
}

- (instancetype)initWithUUIDString:(NSString *)string {
    if (string == nil || [string length] != 36) {
        [self release];
        return nil;
    }
    unsigned char parsed[16];
    NSUInteger out = 0;
    BOOL hiNibble = YES;
    for (NSUInteger i = 0; i < 36; i++) {
        unichar c = [string characterAtIndex:i];
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != '-') { [self release]; return nil; }
            continue;
        }
        int v = hexVal(c);
        if (v < 0) { [self release]; return nil; }
        if (hiNibble) {
            parsed[out] = (unsigned char)(v << 4);
        } else {
            parsed[out++] |= (unsigned char)v;
        }
        hiNibble = !hiNibble;
    }
    memcpy(_storage, parsed, 16);
    object_setClass(self, [__NSConcreteUUID class]);
    return self;
}

- (instancetype)initWithUUIDBytes:(const unsigned char[16])bytes {
    if (bytes) memcpy(_storage, bytes, 16);
    else memset(_storage, 0, 16);
    object_setClass(self, [__NSConcreteUUID class]);
    return self;
}

- (void)getUUIDBytes:(unsigned char[16])uuid {
    if (uuid) memcpy(uuid, _storage, 16);
}

- (NSString *)UUIDString {
    return [NSString stringWithFormat:@"%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
        _storage[0], _storage[1], _storage[2], _storage[3], _storage[4], _storage[5], _storage[6], _storage[7],
        _storage[8], _storage[9], _storage[10], _storage[11], _storage[12], _storage[13], _storage[14], _storage[15]];
}

- (NSString *)description { return [self UUIDString]; }
- (NSString *)debugDescription { return [self UUIDString]; }

- (NSUInteger)hash {
    /* Host probe: hash == CFHashBytes(bytes,16) == the ELF hash of the 16
       bytes (Apple CFUUID uses CFHashBytes; NSUUID agrees with it). */
    uint32_t H = 0;
    for (int i = 0; i < 16; i++) {
        H = (H << 4) + _storage[i];
        uint32_t T2 = H & 0xF0000000;
        if (T2) H ^= (T2 >> 24);
        H &= ~T2;
    }
    return (NSUInteger)H;
}

- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSUUID class]]) return NO;
    unsigned char ob[16];
    [(NSUUID *)other getUUIDBytes:ob];
    return memcmp(_storage, ob, 16) == 0;
}

- (NSComparisonResult)compare:(NSUUID *)other {
    unsigned char ob[16];
    [other getUUIDBytes:ob];
    int r = memcmp(_storage, ob, 16);
    return r < 0 ? NSOrderedAscending : r > 0 ? NSOrderedDescending : NSOrderedSame;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [[__NSConcreteUUID alloc] initWithUUIDBytes:_storage];
}

+ (BOOL)supportsSecureCoding { return YES; }

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:[NSData dataWithBytes:_storage length:16] forKey:@"UUIDBytes"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSData *d = [coder decodeObjectForKey:@"UUIDBytes"];
    if (d == nil || [d length] != 16) { [self release]; return nil; }
    memcpy(_storage, [d bytes], 16);
    object_setClass(self, [__NSConcreteUUID class]);
    return self;
}

- (Class)classForCoder { return [NSUUID class]; }

@end

@implementation __NSConcreteUUID
@end
