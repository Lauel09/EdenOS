/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Modified for EdenOS (SPDX-License-Identifier: MPL-2.0) — Keychain-backed NSURLCredentialStorage. */
#import <Foundation/NSURLCredentialStorage.h>
#import <Foundation/NSURLCredential.h>
#import <Foundation/NSURLProtectionSpace.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Security/Security.h>

#ifndef NSURLCredentialPersistenceNone
enum {
    NSURLCredentialPersistenceNone = 0,
    NSURLCredentialPersistenceForSession = 1,
    NSURLCredentialPersistencePermanent = 2,
    NSURLCredentialPersistenceSynchronizable = 3
};
#endif

NSString * const NSURLCredentialStorageChangedNotification = @"NSURLCredentialStorageChangedNotification";

static NSURLCredentialStorage *g_sharedCredStorage = nil;

@implementation NSURLCredentialStorage {
    NSMutableDictionary *_memoryStore;   /* space -> NSMutableDictionary(user -> NSURLCredential) */
    NSMutableDictionary *_defaultStore;  /* space -> NSURLCredential */
}

+(NSURLCredentialStorage *)sharedCredentialStorage {
    @synchronized(self) {
        if (g_sharedCredStorage == nil) {
            g_sharedCredStorage = [[NSURLCredentialStorage alloc] init];
        }
    }
    return g_sharedCredStorage;
}

-init {
    if ((self = [super init])) {
        _memoryStore = [[NSMutableDictionary alloc] init];
        _defaultStore = [[NSMutableDictionary alloc] init];
    }
    return self;
}

-(void)dealloc {
    [_memoryStore release];
    [_defaultStore release];
    [super dealloc];
}

static CFMutableDictionaryRef _eden_keychain_base_query(NSURLProtectionSpace *space, NSString *user) {
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(kCFAllocatorDefault, 8,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!q) return NULL;
    CFDictionarySetValue(q, kSecClass, kSecClassInternetPassword);
    if ([space host]) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, [[space host] UTF8String], kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(q, kSecAttrServer, s); CFRelease(s); }
    }
    if ([space port] > 0) {
        int port = (int)[space port];
        CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
        if (pn) { CFDictionarySetValue(q, kSecAttrPort, pn); CFRelease(pn); }
    }
    if ([space protocol]) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, [[space protocol] UTF8String], kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(q, kSecAttrProtocol, s); CFRelease(s); }
    }
    if ([space realm]) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, [[space realm] UTF8String], kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(q, kSecAttrSecurityDomain, s); CFRelease(s); }
    }
    if (user) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, [user UTF8String], kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(q, kSecAttrAccount, s); CFRelease(s); }
    }
    return q;
}

static NSString *_eden_nsstring_from_cfstring(CFStringRef cf) {
    if (!cf || CFGetTypeID(cf) != CFStringGetTypeID()) return nil;
    CFIndex len = CFStringGetLength(cf);
    CFIndex maxSz = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    char *buf = (char *)malloc((size_t)maxSz);
    if (!buf) return nil;
    NSString *res = nil;
    if (CFStringGetCString(cf, buf, maxSz, kCFStringEncodingUTF8)) {
        res = [NSString stringWithUTF8String:buf];
    }
    free(buf);
    return res;
}

static void _eden_extract_kc_item(CFDictionaryRef item, NSMutableDictionary *found) {
    if (!item || CFGetTypeID(item) != CFDictionaryGetTypeID()) return;
    CFTypeRef acctCF = CFDictionaryGetValue(item, kSecAttrAccount);
    CFTypeRef pwCF = CFDictionaryGetValue(item, kSecValueData);
    if (!acctCF || !pwCF) return;
    NSString *acct = _eden_nsstring_from_cfstring((CFStringRef)acctCF);
    NSString *pw = nil;
    if (CFGetTypeID(pwCF) == CFDataGetTypeID()) {
        const UInt8 *bytes = CFDataGetBytePtr((CFDataRef)pwCF);
        CFIndex blen = CFDataGetLength((CFDataRef)pwCF);
        if (bytes && blen >= 0) {
            pw = [[[NSString alloc] initWithBytes:bytes length:(NSUInteger)blen encoding:NSUTF8StringEncoding] autorelease];
        }
    } else if (CFGetTypeID(pwCF) == CFStringGetTypeID()) {
        pw = _eden_nsstring_from_cfstring((CFStringRef)pwCF);
    }
    if (acct && pw) {
        NSURLCredential *c = [NSURLCredential credentialWithUser:acct
                                                        password:pw
                                                     persistence:NSURLCredentialPersistencePermanent];
        if (c) [found setObject:c forKey:acct];
    }
}

-(void)_saveToKeychain:(NSURLCredential *)cred space:(NSURLProtectionSpace *)space {
    if (!cred || !space || ![cred user] || ![cred password]) return;
    NSData *pwData = [[cred password] dataUsingEncoding:NSUTF8StringEncoding];
    if (!pwData) return;

    CFMutableDictionaryRef q = _eden_keychain_base_query(space, [cred user]);
    if (!q) return;
    CFDataRef pwCF = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)[pwData bytes], (CFIndex)[pwData length]);
    if (!pwCF) { CFRelease(q); return; }

    CFMutableDictionaryRef addAttrs = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, q);
    if (addAttrs) {
        CFDictionarySetValue(addAttrs, kSecValueData, pwCF);
        OSStatus st = SecItemAdd(addAttrs, NULL);
        if (st == errSecDuplicateItem) {
            CFMutableDictionaryRef upd = CFDictionaryCreateMutable(kCFAllocatorDefault, 1,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (upd) {
                CFDictionarySetValue(upd, kSecValueData, pwCF);
                SecItemUpdate(q, upd);
                CFRelease(upd);
            }
        }
        CFRelease(addAttrs);
    }
    CFRelease(pwCF);
    CFRelease(q);
}

-(void)_deleteFromKeychain:(NSURLCredential *)cred space:(NSURLProtectionSpace *)space {
    if (!cred || !space || ![cred user]) return;
    CFMutableDictionaryRef q = _eden_keychain_base_query(space, [cred user]);
    if (!q) return;
    SecItemDelete(q);
    CFRelease(q);
}

-(NSDictionary *)_loadFromKeychainForSpace:(NSURLProtectionSpace *)space {
    NSMutableDictionary *found = [NSMutableDictionary dictionary];
    if (!space || ![space host]) return found;

    CFMutableDictionaryRef q = _eden_keychain_base_query(space, nil);
    if (!q) return found;
    CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitAll);

    CFTypeRef result = NULL;
    OSStatus st = SecItemCopyMatching(q, &result);
    CFRelease(q);
    if (st == errSecSuccess && result != NULL) {
        if (CFGetTypeID(result) == CFArrayGetTypeID()) {
            CFArrayRef arr = (CFArrayRef)result;
            CFIndex n = CFArrayGetCount(arr);
            for (CFIndex i = 0; i < n; i++) {
                _eden_extract_kc_item((CFDictionaryRef)CFArrayGetValueAtIndex(arr, i), found);
            }
        } else if (CFGetTypeID(result) == CFDictionaryGetTypeID()) {
            _eden_extract_kc_item((CFDictionaryRef)result, found);
        }
        CFRelease(result);
    }
    return found;
}

-(NSDictionary *)allCredentials {
    @synchronized(self) {
        NSMutableDictionary *out = [NSMutableDictionary dictionary];
        for (NSURLProtectionSpace *space in _memoryStore) {
            NSDictionary *d = [_memoryStore objectForKey:space];
            if ([d count] > 0) [out setObject:[[d copy] autorelease] forKey:space];
        }
        return out;
    }
}

-(NSDictionary *)credentialsForProtectionSpace:(NSURLProtectionSpace *)protectionSpace {
    if (!protectionSpace) return nil;
    @synchronized(self) {
        NSMutableDictionary *combined = [NSMutableDictionary dictionary];
        NSDictionary *kc = [self _loadFromKeychainForSpace:protectionSpace];
        if ([kc count] > 0) [combined addEntriesFromDictionary:kc];
        NSDictionary *mem = [_memoryStore objectForKey:protectionSpace];
        if ([mem count] > 0) [combined addEntriesFromDictionary:mem];
        return ([combined count] > 0) ? combined : nil;
    }
}

-(NSURLCredential *)defaultCredentialForProtectionSpace:(NSURLProtectionSpace *)protectionSpace {
    if (!protectionSpace) return nil;
    @synchronized(self) {
        NSURLCredential *def = [_defaultStore objectForKey:protectionSpace];
        if (def) return def;
        NSDictionary *creds = [self credentialsForProtectionSpace:protectionSpace];
        if ([creds count] > 0) {
            return [[creds allValues] objectAtIndex:0];
        }
        return nil;
    }
}

-(void)setCredential:(NSURLCredential *)credential forProtectionSpace:(NSURLProtectionSpace *)protectionSpace {
    if (!credential || !protectionSpace) return;
    @synchronized(self) {
        if ([credential persistence] == NSURLCredentialPersistenceNone) return;
        NSMutableDictionary *bucket = [_memoryStore objectForKey:protectionSpace];
        if (!bucket) {
            bucket = [NSMutableDictionary dictionary];
            [_memoryStore setObject:bucket forKey:protectionSpace];
        }
        NSString *key = [credential user] ? [credential user] : @"";
        [bucket setObject:credential forKey:key];
        if ([credential persistence] == NSURLCredentialPersistencePermanent) {
            [self _saveToKeychain:credential space:protectionSpace];
        }
    }
    [[NSNotificationCenter defaultCenter] postNotificationName:NSURLCredentialStorageChangedNotification object:self];
}

-(void)setDefaultCredential:(NSURLCredential *)credential forProtectionSpace:(NSURLProtectionSpace *)protectionSpace {
    if (!credential || !protectionSpace) return;
    [self setCredential:credential forProtectionSpace:protectionSpace];
    @synchronized(self) {
        [_defaultStore setObject:credential forKey:protectionSpace];
    }
}

-(void)removeCredential:(NSURLCredential *)credential forProtectionSpace:(NSURLProtectionSpace *)protectionSpace {
    if (!credential || !protectionSpace) return;
    @synchronized(self) {
        NSMutableDictionary *bucket = [_memoryStore objectForKey:protectionSpace];
        if (bucket && [credential user]) {
            [bucket removeObjectForKey:[credential user]];
        }
        NSURLCredential *def = [_defaultStore objectForKey:protectionSpace];
        if (def && [[def user] isEqualToString:[credential user]]) {
            [_defaultStore removeObjectForKey:protectionSpace];
        }
        [self _deleteFromKeychain:credential space:protectionSpace];
    }
    [[NSNotificationCenter defaultCenter] postNotificationName:NSURLCredentialStorageChangedNotification object:self];
}

@end
