/* SPDX-License-Identifier: MPL-2.0 */
#import <Onyx2D/O2PDFObject.h>

@class NSData, O2PDFDictionary;

@interface O2PDFCrypt : NSObject {
    NSData *_key;
    NSData *_fileID;
    NSData *_ownerValue;
    NSData *_userValue;
    int _permissions;
    int _revision;
    int _version;
    unsigned _keyLength;
    BOOL _encryptMetadata;
    BOOL _aes;
    BOOL _unlocked;
    BOOL _owner;
}

- initWithEncryptDictionary:(O2PDFDictionary *)dictionary trailer:(O2PDFDictionary *)trailer;

- (BOOL)isUnlocked;
- (BOOL)isOwnerUnlocked;
- (BOOL)unlockWithPassword:(const char *)password;
- (int)permissions;
- (NSData *)decryptData:(NSData *)data objectNumber:(int)number generation:(int)generation;

@end
