/* SPDX-License-Identifier: MPL-2.0 */
#import <Onyx2D/O2PDFCrypt.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2PDFString.h>
#import <Foundation/NSData.h>
#import <CommonCrypto/CommonDigest.h>
#import <CommonCrypto/CommonCryptor.h>
#include <string.h>

static const unsigned char O2PDFCryptPadding[32] = {
    0x28, 0xBF, 0x4E, 0x5E, 0x4E, 0x75, 0x8A, 0x41, 0x64, 0x00, 0x4E, 0x56, 0xFF, 0xFA, 0x01, 0x08,
    0x2E, 0x2E, 0x00, 0xB6, 0xD0, 0x68, 0x3E, 0x80, 0x2F, 0x0C, 0xA9, 0xFE, 0x64, 0x53, 0x69, 0x7A};

static void O2PDFCryptMD5(const void *bytes, unsigned length, unsigned char digest[16]) {
    CC_MD5(bytes, (CC_LONG)length, digest);
}

static void O2PDFCryptRC4(const unsigned char *key, unsigned keyLength, const unsigned char *input, unsigned char *output, unsigned length) {
    unsigned char state[256];
    unsigned i, j = 0;

    for (i = 0; i < 256; i++)
        state[i] = (unsigned char)i;
    for (i = 0; i < 256; i++) {
        unsigned char t;

        j = (j + state[i] + key[i % keyLength]) & 0xFF;
        t = state[i];
        state[i] = state[j];
        state[j] = t;
    }
    i = 0;
    j = 0;
    for (unsigned k = 0; k < length; k++) {
        unsigned char t;

        i = (i + 1) & 0xFF;
        j = (j + state[i]) & 0xFF;
        t = state[i];
        state[i] = state[j];
        state[j] = t;
        output[k] = input[k] ^ state[(state[i] + state[j]) & 0xFF];
    }
}

static NSData *O2PDFCryptPadPassword(const char *password) {
    unsigned char buffer[32];
    unsigned length = password ? (unsigned)strlen(password) : 0;

    if (length > 32)
        length = 32;
    if (length)
        memcpy(buffer, password, length);
    memcpy(buffer + length, O2PDFCryptPadding, 32 - length);
    return [NSData dataWithBytes:buffer length:32];
}

static NSData *O2PDFCryptComputeKey(NSData *userPad, NSData *ownerValue, int permission, NSData *fileID, unsigned keyLength, int revision, BOOL encryptMetadata) {
    NSMutableData *material = [NSMutableData data];
    unsigned char digest[16];
    unsigned char p[4];

    p[0] = (unsigned char)(permission & 0xFF);
    p[1] = (unsigned char)((permission >> 8) & 0xFF);
    p[2] = (unsigned char)((permission >> 16) & 0xFF);
    p[3] = (unsigned char)((permission >> 24) & 0xFF);
    [material appendData:userPad];
    [material appendData:ownerValue];
    [material appendBytes:p length:4];
    [material appendData:fileID];
    if (revision >= 4 && !encryptMetadata) {
        unsigned char marker[4] = {0xFF, 0xFF, 0xFF, 0xFF};
        [material appendBytes:marker length:4];
    }
    O2PDFCryptMD5([material bytes], (unsigned)[material length], digest);
    if (revision >= 3)
        for (int i = 0; i < 50; i++)
            O2PDFCryptMD5(digest, keyLength, digest);
    return [NSData dataWithBytes:digest length:keyLength];
}

static BOOL O2PDFCryptCheckUserPassword(NSData *key, NSData *userPad, NSData *fileID, NSData *userValue, int revision) {
    unsigned char digest[16];
    unsigned char value[32];
    unsigned keyLength = (unsigned)[key length];

    if ([userValue length] < 16)
        return NO;
    if (revision == 2) {
        O2PDFCryptRC4([key bytes], keyLength, O2PDFCryptPadding, value, 32);
        return memcmp(value, [userValue bytes], 32) == 0;
    }
    unsigned char material[32 + 16];
    memcpy(material, O2PDFCryptPadding, 32);
    memcpy(material + 32, [fileID bytes], [fileID length]);
    O2PDFCryptMD5(material, 32 + (unsigned)[fileID length], digest);
    O2PDFCryptRC4([key bytes], keyLength, digest, value, 16);
    for (int i = 1; i <= 19; i++) {
        unsigned char round[16];

        for (unsigned k = 0; k < keyLength; k++)
            round[k] = ((const unsigned char *)[key bytes])[k] ^ i;
        O2PDFCryptRC4(round, keyLength, value, value, 16);
    }
    return memcmp(value, [userValue bytes], 16) == 0;
}

static NSData *O2PDFCryptRecoverUserPad(const char *ownerPassword, NSData *ownerValue, unsigned keyLength, int revision) {
    unsigned char digest[16];
    unsigned char value[32];

    NSData *ownerPad = O2PDFCryptPadPassword(ownerPassword);
    O2PDFCryptMD5([ownerPad bytes], 32, digest);
    if (revision >= 3)
        for (int i = 0; i < 50; i++)
            O2PDFCryptMD5(digest, keyLength, digest);
    memcpy(value, [ownerValue bytes], 32);
    if (revision >= 3) {
        for (int i = 19; i >= 1; i--) {
            unsigned char round[16];

            for (unsigned k = 0; k < keyLength; k++)
                round[k] = digest[k] ^ i;
            O2PDFCryptRC4(round, keyLength, value, value, 32);
        }
    }
    O2PDFCryptRC4(digest, keyLength, value, value, 32);
    return [NSData dataWithBytes:value length:32];
}

static NSData *O2PDFCryptObjectKey(NSData *key, unsigned number, unsigned generation, BOOL aes) {
    unsigned char material[16 + 5 + 4];
    unsigned char digest[16];
    unsigned length = (unsigned)[key length];
    unsigned objectKeyLength = length + 5;

    memcpy(material, [key bytes], length);
    material[length + 0] = (unsigned char)(number & 0xFF);
    material[length + 1] = (unsigned char)((number >> 8) & 0xFF);
    material[length + 2] = (unsigned char)((number >> 16) & 0xFF);
    material[length + 3] = (unsigned char)(generation & 0xFF);
    material[length + 4] = (unsigned char)((generation >> 8) & 0xFF);
    if (aes) {
        memcpy(material + length + 5, "sAlT", 4);
        length += 4;
    }
    O2PDFCryptMD5(material, length + 5, digest);
    if (objectKeyLength > 16)
        objectKeyLength = 16;
    return [NSData dataWithBytes:digest length:objectKeyLength];
}

@implementation O2PDFCrypt

- initWithEncryptDictionary:(O2PDFDictionary *)dictionary trailer:(O2PDFDictionary *)trailer {
    O2PDFInteger integer;
    O2PDFString *string;
    O2PDFArray *ids;

    _keyLength = 5;
    _encryptMetadata = YES;
    _version = 0;
    _revision = 0;
    if ([dictionary getIntegerForKey:"V" value:&integer])
        _version = (int)integer;
    if ([dictionary getIntegerForKey:"R" value:&integer])
        _revision = (int)integer;
    if ([dictionary getIntegerForKey:"Length" value:&integer])
        _keyLength = (unsigned)integer / 8;
    if ([dictionary getIntegerForKey:"P" value:&integer])
        _permissions = (int)(int32_t)integer;
    O2PDFBoolean boolean;

    if ([dictionary getBooleanForKey:"EncryptMetadata" value:&boolean])
        _encryptMetadata = boolean ? YES : NO;
    if ([dictionary getStringForKey:"O" value:&string])
        _ownerValue = [[NSData alloc] initWithBytes:O2PDFStringGetBytePtr(string) length:O2PDFStringGetLength(string)];
    if ([dictionary getStringForKey:"U" value:&string])
        _userValue = [[NSData alloc] initWithBytes:O2PDFStringGetBytePtr(string) length:O2PDFStringGetLength(string)];
    if (trailer != nil && [trailer getArrayForKey:"ID" value:&ids] && [ids count] > 0) {
        if ([ids getStringAtIndex:0 value:&string])
            _fileID = [[NSData alloc] initWithBytes:O2PDFStringGetBytePtr(string) length:O2PDFStringGetLength(string)];
    }
    if (_fileID == nil)
        _fileID = [[NSData alloc] init];
    if (_version >= 4) {
        O2PDFDictionary *cryptFilters, *standardFilter;
        const char *name;

        if ([dictionary getDictionaryForKey:"CF" value:&cryptFilters] &&
            [cryptFilters getDictionaryForKey:"StdCF" value:&standardFilter] &&
            [standardFilter getNameForKey:"CFM" value:&name] && strcmp(name, "AESV2") == 0) {
            _aes = YES;
            if (_keyLength < 16)
                _keyLength = 16;
        }
    }
    if (_revision == 2)
        _keyLength = 5;
    if (_keyLength > 16)
        _keyLength = 16;
    return self;
}

- (void)dealloc {
    [_key release];
    [_fileID release];
    [_ownerValue release];
    [_userValue release];
    [super dealloc];
}

- (BOOL)isUnlocked {
    return _unlocked;
}

- (BOOL)isOwnerUnlocked {
    return _owner;
}

- (int)permissions {
    return _permissions;
}

- (BOOL)unlockWithPassword:(const char *)password {
    NSData *userPad = O2PDFCryptPadPassword(password);
    NSData *key = O2PDFCryptComputeKey(userPad, _ownerValue, _permissions, _fileID, _keyLength, _revision, _encryptMetadata);

    if (O2PDFCryptCheckUserPassword(key, userPad, _fileID, _userValue, _revision)) {
        [_key release];
        _key = [key retain];
        _unlocked = YES;
        _owner = NO;
        return YES;
    }
    if (_ownerValue != nil) {
        NSData *recovered = O2PDFCryptRecoverUserPad(password ? password : "", _ownerValue, _keyLength, _revision);
        NSData *ownerKey = O2PDFCryptComputeKey(recovered, _ownerValue, _permissions, _fileID, _keyLength, _revision, _encryptMetadata);

        if (O2PDFCryptCheckUserPassword(ownerKey, recovered, _fileID, _userValue, _revision)) {
            [_key release];
            _key = [ownerKey retain];
            _unlocked = YES;
            _owner = YES;
            return YES;
        }
    }
    return NO;
}

- (NSData *)decryptData:(NSData *)data objectNumber:(int)number generation:(int)generation {
    if (!_unlocked || _key == nil || [data length] == 0)
        return data;
    NSData *objectKey = O2PDFCryptObjectKey(_key, (unsigned)number, (unsigned)generation, _aes);

    if (!_aes) {
        NSMutableData *result = [NSMutableData dataWithLength:[data length]];

        O2PDFCryptRC4([objectKey bytes], (unsigned)[objectKey length], [data bytes], [result mutableBytes], (unsigned)[data length]);
        return result;
    }
    if ([data length] < 32 || (([data length] - 16) % 16) != 0)
        return data;
    size_t bufferLength = [data length] - 16;
    unsigned char *buffer = malloc(bufferLength + 16);
    size_t written = 0;
    const unsigned char *bytes = [data bytes];

    CCCryptorStatus status = CCCrypt(kCCDecrypt, kCCAlgorithmAES128, kCCOptionPKCS7Padding,
                                     [objectKey bytes], [objectKey length], bytes,
                                     bytes + 16, [data length] - 16, buffer, bufferLength + 16, &written);
    NSData *result = status == kCCSuccess ? [NSData dataWithBytes:buffer length:written] : data;

    free(buffer);
    return result;
}

@end
