/* SPDX-License-Identifier: MPL-2.0 */
#import <IOBluetooth/IOBluetooth.h>
#include <ctype.h>
#include <dispatch/dispatch.h>
#include <stdatomic.h>
#include <string.h>

/* -------------------------------------------------------------------------- */
/* C Preferences & Utilities                                                  */
/* -------------------------------------------------------------------------- */

static _Atomic int g_bt_pref_power_state = 0;

int IOBluetoothPreferenceGetControllerPowerState(void) {
    return atomic_load(&g_bt_pref_power_state);
}

void IOBluetoothPreferenceSetControllerPowerState(int state) {
    /* Privacy-first: record preference state without activating any radio. */
    atomic_store(&g_bt_pref_power_state, state ? 1 : 0);
}

static int bt_hex_nibble(unichar c) {
    if (c >= '0' && c <= '9') {
        return (int)(c - '0');
    }
    if (c >= 'a' && c <= 'f') {
        return (int)(c - 'a' + 10);
    }
    if (c >= 'A' && c <= 'F') {
        return (int)(c - 'A' + 10);
    }
    return -1;
}

IOReturn IOBluetoothNSStringToDeviceAddress(NSString *inNameString,
                                            BluetoothDeviceAddress *outDeviceAddress) {
    if (inNameString == nil || outDeviceAddress == NULL) {
        return kIOReturnBadArgument;
    }
    if ([inNameString length] != 17) {
        return kIOReturnBadArgument;
    }
    unichar sep = [inNameString characterAtIndex:2];
    if (sep != '-' && sep != ':') {
        return kIOReturnBadArgument;
    }
    uint8_t bytes[6];
    for (int i = 0; i < 6; i++) {
        int hi = bt_hex_nibble([inNameString characterAtIndex:(NSUInteger)(i * 3)]);
        int lo = bt_hex_nibble([inNameString characterAtIndex:(NSUInteger)(i * 3 + 1)]);
        if (hi < 0 || lo < 0) {
            return kIOReturnBadArgument;
        }
        if (i < 5 && [inNameString characterAtIndex:(NSUInteger)(i * 3 + 2)] != sep) {
            return kIOReturnBadArgument;
        }
        bytes[i] = (uint8_t)((hi << 4) | lo);
    }
    memcpy(outDeviceAddress->data, bytes, 6);
    return kIOReturnSuccess;
}

NSString *IOBluetoothNSStringFromDeviceAddress(const BluetoothDeviceAddress *deviceAddress) {
    if (deviceAddress == NULL) {
        return nil;
    }
    return [NSString stringWithFormat:@"%02x-%02x-%02x-%02x-%02x-%02x", deviceAddress->data[0],
                                      deviceAddress->data[1], deviceAddress->data[2],
                                      deviceAddress->data[3], deviceAddress->data[4],
                                      deviceAddress->data[5]];
}

NSString *IOBluetoothNSStringFromDeviceAddressColon(const BluetoothDeviceAddress *deviceAddress) {
    if (deviceAddress == NULL) {
        return nil;
    }
    return [NSString stringWithFormat:@"%02x:%02x:%02x:%02x:%02x:%02x", deviceAddress->data[0],
                                      deviceAddress->data[1], deviceAddress->data[2],
                                      deviceAddress->data[3], deviceAddress->data[4],
                                      deviceAddress->data[5]];
}

/* -------------------------------------------------------------------------- */
/* IOBluetoothObject & IOBluetoothUserNotification                            */
/* -------------------------------------------------------------------------- */

@implementation IOBluetoothObject

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

@end

@implementation IOBluetoothUserNotification

- (void)unregister {
    /* No-op when no hardware notifications are active. */
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothHostController                                                  */
/* -------------------------------------------------------------------------- */

@implementation IOBluetoothHostController

@synthesize delegate = _delegate;
@synthesize powerState = _powerState;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _delegate = nil;
        _powerState = kBluetoothHCIPowerStateOFF;
        _classOfDevice = 0;
        _addressString = nil;
        _nameString = nil;
    }
    return self;
}

- (void)dealloc {
    [_addressString release];
    [_nameString release];
    [super dealloc];
}

+ (instancetype)defaultController {
    static IOBluetoothHostController *sDefault = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sDefault = [[IOBluetoothHostController alloc] init];
    });
    return sDefault;
}

- (BluetoothClassOfDevice)classOfDevice {
    return _classOfDevice;
}

- (IOReturn)setClassOfDevice:(BluetoothClassOfDevice)classOfDevice
             forTimeInterval:(NSTimeInterval)seconds {
    (void)classOfDevice;
    (void)seconds;
    return kIOBluetoothNoHCIController;
}

- (NSString *)addressAsString {
    return [[_addressString retain] autorelease];
}

- (NSString *)nameAsString {
    return [[_nameString retain] autorelease];
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothSDPUUID                                                         */
/* -------------------------------------------------------------------------- */

static const uint8_t kBluetoothBaseUUID[16] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00,
                                               0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB};

@implementation IOBluetoothSDPUUID

- (instancetype)initWithBytes:(const void *)bytes length:(NSUInteger)length {
    if (bytes == NULL || length == 0) {
        [self release];
        return nil;
    }
    self = [super init];
    if (self != nil) {
        _uuidData = [[NSData alloc] initWithBytes:bytes length:length];
    }
    return self;
}

- (instancetype)initWithBytesNoCopy:(void *)bytes
                             length:(NSUInteger)length
                       freeWhenDone:(BOOL)freeWhenDone {
    if (bytes == NULL || length == 0) {
        [self release];
        return nil;
    }
    self = [super init];
    if (self != nil) {
        _uuidData = [[NSData alloc] initWithBytesNoCopy:bytes
                                                 length:length
                                           freeWhenDone:freeWhenDone];
    }
    return self;
}

- (instancetype)initWithUUID16:(BluetoothSDPUUID16)uuid16 {
    uint8_t buf[2];
    buf[0] = (uint8_t)((uuid16 >> 8) & 0xFFU);
    buf[1] = (uint8_t)(uuid16 & 0xFFU);
    return [self initWithBytes:buf length:2];
}

- (instancetype)initWithUUID32:(BluetoothSDPUUID32)uuid32 {
    uint8_t buf[4];
    buf[0] = (uint8_t)((uuid32 >> 24) & 0xFFU);
    buf[1] = (uint8_t)((uuid32 >> 16) & 0xFFU);
    buf[2] = (uint8_t)((uuid32 >> 8) & 0xFFU);
    buf[3] = (uint8_t)(uuid32 & 0xFFU);
    return [self initWithBytes:buf length:4];
}

- (void)dealloc {
    [_uuidData release];
    [super dealloc];
}

+ (instancetype)uuidWithBytes:(const void *)bytes length:(unsigned)length {
    return [[[self alloc] initWithBytes:bytes length:(NSUInteger)length] autorelease];
}

+ (instancetype)uuidWithData:(NSData *)data {
    if (data == nil || [data length] == 0) {
        return nil;
    }
    return [[[self alloc] initWithBytes:[data bytes] length:[data length]] autorelease];
}

+ (instancetype)uuid16:(BluetoothSDPUUID16)uuid16 {
    return [[[self alloc] initWithUUID16:uuid16] autorelease];
}

+ (instancetype)uuid32:(BluetoothSDPUUID32)uuid32 {
    return [[[self alloc] initWithUUID32:uuid32] autorelease];
}

+ (instancetype)withSDPUUIDRef:(IOBluetoothSDPUUIDRef)sdpUUIDRef {
    return (IOBluetoothSDPUUID *)sdpUUIDRef;
}

- (IOBluetoothSDPUUIDRef)getSDPUUIDRef {
    return (IOBluetoothSDPUUIDRef)self;
}

- (NSUInteger)length {
    return [_uuidData length];
}

- (const void *)bytes {
    return [_uuidData bytes];
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (instancetype)getUUIDWithLength:(unsigned)newLength {
    NSUInteger curLen = [self length];
    const uint8_t *curBytes = (const uint8_t *)[self bytes];
    if (curBytes == NULL || curLen == 0) {
        return nil;
    }
    if ((NSUInteger)newLength == curLen) {
        return [[self retain] autorelease];
    }
    if (newLength == 16) {
        uint8_t out[16];
        memcpy(out, kBluetoothBaseUUID, 16);
        if (curLen == 2) {
            out[2] = curBytes[0];
            out[3] = curBytes[1];
            return [IOBluetoothSDPUUID uuidWithBytes:out length:16];
        }
        if (curLen == 4) {
            memcpy(out, curBytes, 4);
            return [IOBluetoothSDPUUID uuidWithBytes:out length:16];
        }
        return nil;
    }
    if (newLength == 4) {
        uint8_t out[4];
        if (curLen == 2) {
            out[0] = 0;
            out[1] = 0;
            out[2] = curBytes[0];
            out[3] = curBytes[1];
            return [IOBluetoothSDPUUID uuidWithBytes:out length:4];
        }
        if (curLen == 16 && memcmp(curBytes + 4, kBluetoothBaseUUID + 4, 12) == 0) {
            memcpy(out, curBytes, 4);
            return [IOBluetoothSDPUUID uuidWithBytes:out length:4];
        }
        return nil;
    }
    if (newLength == 2) {
        if (curLen == 4 && curBytes[0] == 0 && curBytes[1] == 0) {
            return [IOBluetoothSDPUUID uuidWithBytes:curBytes + 2 length:2];
        }
        if (curLen == 16 && curBytes[0] == 0 && curBytes[1] == 0 &&
            memcmp(curBytes + 4, kBluetoothBaseUUID + 4, 12) == 0) {
            return [IOBluetoothSDPUUID uuidWithBytes:curBytes + 2 length:2];
        }
        return nil;
    }
    return nil;
}

- (BOOL)isEqualToUUID:(IOBluetoothSDPUUID *)otherUUID {
    if (otherUUID == nil || ![otherUUID isKindOfClass:[IOBluetoothSDPUUID class]]) {
        return NO;
    }
    if (self == otherUUID) {
        return YES;
    }
    NSUInteger lenA = [self length];
    NSUInteger lenB = [otherUUID length];
    if (lenA == lenB) {
        return memcmp([self bytes], [otherUUID bytes], lenA) == 0;
    }
    IOBluetoothSDPUUID *a128 = [self getUUIDWithLength:16];
    IOBluetoothSDPUUID *b128 = [otherUUID getUUIDWithLength:16];
    if (a128 != nil && b128 != nil && [a128 length] == 16 && [b128 length] == 16) {
        return memcmp([a128 bytes], [b128 bytes], 16) == 0;
    }
    return NO;
}

- (BOOL)isEqual:(id)other {
    if ([other isKindOfClass:[IOBluetoothSDPUUID class]]) {
        return [self isEqualToUUID:(IOBluetoothSDPUUID *)other];
    }
    return [super isEqual:other];
}

- (NSUInteger)hash {
    IOBluetoothSDPUUID *u128 = [self getUUIDWithLength:16];
    if (u128 != nil) {
        return [u128->_uuidData hash];
    }
    return [_uuidData hash];
}

- (Class)classForCoder {
    return [IOBluetoothSDPUUID class];
}

- (Class)classForArchiver {
    return [IOBluetoothSDPUUID class];
}

- (Class)classForPortCoder {
    return [IOBluetoothSDPUUID class];
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothSDPDataElement                                                  */
/* -------------------------------------------------------------------------- */

@implementation IOBluetoothSDPDataElement

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (instancetype)withElementValue:(NSObject *)element {
    return [[[self alloc] initWithElementValue:element] autorelease];
}

- (instancetype)initWithElementValue:(NSObject *)element {
    self = [super init];
    if (self != nil) {
        _value = [element retain];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self initWithElementValue:nil];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (void)dealloc {
    [_value release];
    [super dealloc];
}

- (NSObject *)getValue {
    return [[_value retain] autorelease];
}

- (NSNumber *)getNumberValue {
    return [_value isKindOfClass:[NSNumber class]] ? (NSNumber *)_value : nil;
}

- (NSData *)getDataValue {
    return [_value isKindOfClass:[NSData class]] ? (NSData *)_value : nil;
}

- (NSString *)getStringValue {
    return [_value isKindOfClass:[NSString class]] ? (NSString *)_value : nil;
}

- (NSArray *)getArrayValue {
    return [_value isKindOfClass:[NSArray class]] ? (NSArray *)_value : nil;
}

- (IOBluetoothSDPUUID *)getUUIDValue {
    return [_value isKindOfClass:[IOBluetoothSDPUUID class]] ? (IOBluetoothSDPUUID *)_value : nil;
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothSDPServiceRecord                                                */
/* -------------------------------------------------------------------------- */

static BOOL sdp_parse_attr_key(id key, BluetoothSDPServiceAttributeID *outId) {
    if ([key isKindOfClass:[NSNumber class]]) {
        *outId = (BluetoothSDPServiceAttributeID)[(NSNumber *)key unsignedShortValue];
        return YES;
    }
    if ([key isKindOfClass:[NSString class]]) {
        const char *s = [(NSString *)key UTF8String];
        if (s != NULL && isxdigit((unsigned char)s[0])) {
            unsigned long v = strtoul(s, NULL, 16);
            if (v <= 0xFFFFUL) {
                *outId = (BluetoothSDPServiceAttributeID)v;
                return YES;
            }
        }
    }
    return NO;
}

@implementation IOBluetoothSDPServiceRecord

@synthesize device = _device;
@synthesize attributes = _attributes;

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (instancetype)publishedServiceRecordWithDictionary:(NSDictionary *)serviceDict {
    if (serviceDict == nil) {
        return nil;
    }
    return [[[self alloc] initWithServiceDictionary:serviceDict device:nil] autorelease];
}

+ (instancetype)withServiceDictionary:(NSDictionary *)serviceDict
                               device:(IOBluetoothDevice *)device {
    if (serviceDict == nil) {
        return nil;
    }
    return [[[self alloc] initWithServiceDictionary:serviceDict device:device] autorelease];
}

- (instancetype)initWithServiceDictionary:(NSDictionary *)serviceDict
                                   device:(IOBluetoothDevice *)device {
    self = [super init];
    if (self != nil) {
        NSMutableDictionary *parsed = [[NSMutableDictionary alloc] init];
        for (id key in serviceDict) {
            BluetoothSDPServiceAttributeID attrId = 0;
            if (!sdp_parse_attr_key(key, &attrId)) {
                continue;
            }
            id val = [serviceDict objectForKey:key];
            IOBluetoothSDPDataElement *elem =
                [val isKindOfClass:[IOBluetoothSDPDataElement class]]
                    ? (IOBluetoothSDPDataElement *)val
                    : [IOBluetoothSDPDataElement withElementValue:val];
            if (elem != nil) {
                [parsed setObject:elem forKey:[NSNumber numberWithUnsignedShort:attrId]];
            }
        }
        _attributes = parsed;
        _device = [device retain];
        _handle = 0;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self initWithServiceDictionary:@{} device:nil];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (void)dealloc {
    [_attributes release];
    [_device release];
    [super dealloc];
}

+ (instancetype)withSDPServiceRecordRef:(IOBluetoothSDPServiceRecordRef)sdpServiceRecordRef {
    return (IOBluetoothSDPServiceRecord *)sdpServiceRecordRef;
}

- (IOBluetoothSDPServiceRecordRef)getSDPServiceRecordRef {
    return (IOBluetoothSDPServiceRecordRef)self;
}

- (IOReturn)removeServiceRecord {
    return kIOReturnSuccess;
}

- (IOBluetoothDevice *)getDevice {
    return [[_device retain] autorelease];
}

- (NSDictionary *)getAttributes {
    return [[_attributes copy] autorelease];
}

- (IOBluetoothSDPDataElement *)getAttributeDataElement:(BluetoothSDPServiceAttributeID)attributeID {
    return [_attributes objectForKey:[NSNumber numberWithUnsignedShort:attributeID]];
}

- (NSString *)getServiceName {
    IOBluetoothSDPDataElement *elem =
        [self getAttributeDataElement:kBluetoothSDPAttributeIdentifierServiceName];
    return [elem getStringValue];
}

- (IOReturn)_extractProtocolParam:(BluetoothSDPUUID16)protoUUID outValue:(uint16_t *)outVal {
    IOBluetoothSDPDataElement *protoList =
        [self getAttributeDataElement:kBluetoothSDPAttributeIdentifierProtocolDescriptorList];
    NSArray *outer = [protoList getArrayValue];
    if (outer == nil) {
        return kIOReturnNotFound;
    }
    IOBluetoothSDPUUID *target = [IOBluetoothSDPUUID uuid16:protoUUID];
    for (id item in outer) {
        NSArray *inner = nil;
        if ([item isKindOfClass:[NSArray class]]) {
            inner = (NSArray *)item;
        } else if ([item isKindOfClass:[IOBluetoothSDPDataElement class]]) {
            inner = [(IOBluetoothSDPDataElement *)item getArrayValue];
        }
        if (inner == nil || [inner count] < 2) {
            continue;
        }
        id first = [inner objectAtIndex:0];
        IOBluetoothSDPUUID *uuid = nil;
        if ([first isKindOfClass:[IOBluetoothSDPUUID class]]) {
            uuid = (IOBluetoothSDPUUID *)first;
        } else if ([first isKindOfClass:[IOBluetoothSDPDataElement class]]) {
            uuid = [(IOBluetoothSDPDataElement *)first getUUIDValue];
        }
        if (uuid != nil && [uuid isEqualToUUID:target]) {
            id second = [inner objectAtIndex:1];
            NSNumber *num = nil;
            if ([second isKindOfClass:[NSNumber class]]) {
                num = (NSNumber *)second;
            } else if ([second isKindOfClass:[IOBluetoothSDPDataElement class]]) {
                num = [(IOBluetoothSDPDataElement *)second getNumberValue];
            }
            if (num != nil) {
                if (outVal != NULL) {
                    *outVal = [num unsignedShortValue];
                }
                return kIOReturnSuccess;
            }
        }
    }
    return kIOReturnNotFound;
}

- (IOReturn)getRFCOMMChannelID:(BluetoothRFCOMMChannelID *)rfcommChannelID {
    uint16_t val = 0;
    IOReturn rc = [self _extractProtocolParam:kBluetoothSDPUUID16RFCOMM outValue:&val];
    if (rc == kIOReturnSuccess && rfcommChannelID != NULL) {
        *rfcommChannelID = (BluetoothRFCOMMChannelID)(val & 0xFFU);
    }
    return rc;
}

- (IOReturn)getL2CAPPSM:(BluetoothL2CAPPSM *)outPSM {
    uint16_t val = 0;
    IOReturn rc = [self _extractProtocolParam:kBluetoothSDPUUID16L2CAP outValue:&val];
    if (rc == kIOReturnSuccess && outPSM != NULL) {
        *outPSM = (BluetoothL2CAPPSM)val;
    }
    return rc;
}

- (IOReturn)getServiceRecordHandle:(BluetoothSDPServiceRecordHandle *)outServiceRecordHandle {
    IOBluetoothSDPDataElement *elem =
        [self getAttributeDataElement:kBluetoothSDPAttributeIdentifierServiceRecordHandle];
    NSNumber *num = [elem getNumberValue];
    if (num != nil) {
        if (outServiceRecordHandle != NULL) {
            *outServiceRecordHandle = [num unsignedIntValue];
        }
        return kIOReturnSuccess;
    }
    if (_handle != 0) {
        if (outServiceRecordHandle != NULL) {
            *outServiceRecordHandle = _handle;
        }
        return kIOReturnSuccess;
    }
    return kIOReturnNotFound;
}

- (BOOL)matchesUUID16:(BluetoothSDPUUID16)uuid16 {
    return [self matchesUUIDArray:@[ [IOBluetoothSDPUUID uuid16:uuid16] ]];
}

- (BOOL)matchesUUIDArray:(NSArray *)uuidArray {
    if (uuidArray == nil || [uuidArray count] == 0) {
        return NO;
    }
    IOBluetoothSDPDataElement *clsList =
        [self getAttributeDataElement:kBluetoothSDPAttributeIdentifierServiceClassIDList];
    NSArray *arr = [clsList getArrayValue];
    if (arr == nil) {
        return NO;
    }
    for (IOBluetoothSDPUUID *needle in uuidArray) {
        BOOL found = NO;
        for (id entry in arr) {
            IOBluetoothSDPUUID *u = nil;
            if ([entry isKindOfClass:[IOBluetoothSDPUUID class]]) {
                u = (IOBluetoothSDPUUID *)entry;
            } else if ([entry isKindOfClass:[IOBluetoothSDPDataElement class]]) {
                u = [(IOBluetoothSDPDataElement *)entry getUUIDValue];
            }
            if (u != nil && [u isEqualToUUID:needle]) {
                found = YES;
                break;
            }
        }
        if (!found) {
            return NO;
        }
    }
    return YES;
}

- (BOOL)matchesSearchArray:(NSArray *)searchArray {
    for (id item in searchArray) {
        if ([item isKindOfClass:[NSArray class]] && [self matchesUUIDArray:(NSArray *)item]) {
            return YES;
        }
    }
    return NO;
}

- (BOOL)hasServiceFromArray:(NSArray *)array {
    for (id item in array) {
        if ([item isKindOfClass:[IOBluetoothSDPUUID class]] &&
            [self matchesUUIDArray:@[ item ]]) {
            return YES;
        }
    }
    return NO;
}

- (NSArray *)sortedAttributes {
    NSArray *keys = [[_attributes allKeys] sortedArrayUsingSelector:@selector(compare:)];
    NSMutableArray *result = [NSMutableArray arrayWithCapacity:[keys count]];
    for (NSNumber *k in keys) {
        id v = [_attributes objectForKey:k];
        if (v != nil) {
            [result addObject:v];
        }
    }
    return result;
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothL2CAPChannel                                                    */
/* -------------------------------------------------------------------------- */

@implementation IOBluetoothL2CAPChannel

@synthesize outgoingMTU = _outgoingMTU;
@synthesize incomingMTU = _incomingMTU;
@synthesize device = _device;
@synthesize objectID = _objectID;
@synthesize PSM = _psm;
@synthesize localChannelID = _localChannelID;
@synthesize remoteChannelID = _remoteChannelID;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _delegate = nil;
        _device = nil;
        _objectID = kIOBluetoothObjectIDNULL;
        _psm = 0;
        _outgoingMTU = 0;
        _incomingMTU = 0;
        _localChannelID = 0;
        _remoteChannelID = 0;
        _incoming = NO;
        _isOpen = NO;
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [super dealloc];
}

+ (IOBluetoothUserNotification *)registerForChannelOpenNotifications:(id)object
                                                            selector:(SEL)selector {
    (void)object;
    (void)selector;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

+ (IOBluetoothUserNotification *)
    registerForChannelOpenNotifications:(id)object
                               selector:(SEL)selector
                                withPSM:(BluetoothL2CAPPSM)psm
                              direction:(IOBluetoothUserNotificationChannelDirection)inDirection {
    (void)object;
    (void)selector;
    (void)psm;
    (void)inDirection;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

+ (instancetype)withObjectID:(IOBluetoothObjectID)objectID {
    (void)objectID;
    return nil;
}

- (IOReturn)closeChannel {
    _isOpen = NO;
    return kIOReturnSuccess;
}

- (BluetoothL2CAPMTU)getOutgoingMTU {
    return _outgoingMTU;
}

- (BluetoothL2CAPMTU)getIncomingMTU {
    return _incomingMTU;
}

- (IOReturn)requestRemoteMTU:(BluetoothL2CAPMTU)remoteMTU {
    (void)remoteMTU;
    return kIOReturnNotOpen;
}

- (IOReturn)writeAsyncTrap:(void *)data length:(uint16_t)length refcon:(void *)refcon {
    (void)data;
    (void)length;
    (void)refcon;
    return kIOReturnNotOpen;
}

- (IOReturn)writeAsync:(void *)data length:(uint16_t)length refcon:(void *)refcon {
    (void)data;
    (void)length;
    (void)refcon;
    return kIOReturnNotOpen;
}

- (IOReturn)writeSync:(void *)data length:(uint16_t)length {
    (void)data;
    (void)length;
    return kIOReturnNotOpen;
}

- (IOReturn)setDelegate:(id)channelDelegate {
    _delegate = channelDelegate;
    return kIOReturnSuccess;
}

- (IOReturn)setDelegate:(id)channelDelegate withConfiguration:(NSDictionary *)channelConfiguration {
    (void)channelConfiguration;
    _delegate = channelDelegate;
    return kIOReturnSuccess;
}

- (id)delegate {
    return _delegate;
}

- (IOBluetoothDevice *)getDevice {
    return [[_device retain] autorelease];
}

- (IOBluetoothObjectID)getObjectID {
    return _objectID;
}

- (BluetoothL2CAPPSM)getPSM {
    return _psm;
}

- (BluetoothL2CAPChannelID)getLocalChannelID {
    return _localChannelID;
}

- (BluetoothL2CAPChannelID)getRemoteChannelID {
    return _remoteChannelID;
}

- (BOOL)isIncoming {
    return _incoming;
}

- (IOBluetoothUserNotification *)registerForChannelCloseNotification:(id)observer
                                                            selector:(SEL)inSelector {
    (void)observer;
    (void)inSelector;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothRFCOMMChannel                                                   */
/* -------------------------------------------------------------------------- */

@implementation IOBluetoothRFCOMMChannel

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _delegate = nil;
        _device = nil;
        _objectID = kIOBluetoothObjectIDNULL;
        _channelID = 0;
        _mtu = 0;
        _incoming = NO;
        _isOpen = NO;
        _transmissionPaused = NO;
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [super dealloc];
}

+ (IOBluetoothUserNotification *)registerForChannelOpenNotifications:(id)object
                                                            selector:(SEL)selector {
    (void)object;
    (void)selector;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

+ (IOBluetoothUserNotification *)
    registerForChannelOpenNotifications:(id)object
                               selector:(SEL)selector
                          withChannelID:(BluetoothRFCOMMChannelID)channelID
                              direction:(IOBluetoothUserNotificationChannelDirection)inDirection {
    (void)object;
    (void)selector;
    (void)channelID;
    (void)inDirection;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

+ (instancetype)withRFCOMMChannelRef:(IOBluetoothRFCOMMChannelRef)rfcommChannelRef {
    return (IOBluetoothRFCOMMChannel *)rfcommChannelRef;
}

+ (instancetype)withObjectID:(IOBluetoothObjectID)objectID {
    (void)objectID;
    return nil;
}

- (IOBluetoothRFCOMMChannelRef)getRFCOMMChannelRef {
    return (IOBluetoothRFCOMMChannelRef)self;
}

- (IOReturn)closeChannel {
    _isOpen = NO;
    return kIOReturnSuccess;
}

- (BOOL)isOpen {
    return _isOpen;
}

- (BluetoothRFCOMMMTU)getMTU {
    return _mtu;
}

- (BOOL)isTransmissionPaused {
    return _transmissionPaused;
}

- (IOReturn)write:(void *)data length:(uint16_t)length sleep:(BOOL)sleep {
    (void)data;
    (void)length;
    (void)sleep;
    return kIOReturnNotOpen;
}

- (IOReturn)writeAsync:(void *)data length:(uint16_t)length refcon:(void *)refcon {
    (void)data;
    (void)length;
    (void)refcon;
    return kIOReturnNotOpen;
}

- (IOReturn)writeSync:(void *)data length:(uint16_t)length {
    (void)data;
    (void)length;
    return kIOReturnNotOpen;
}

- (IOReturn)writeSimple:(void *)data
                 length:(uint16_t)length
                  sleep:(BOOL)sleep
              bytesSent:(uint32_t *)numBytesSent {
    (void)data;
    (void)length;
    (void)sleep;
    if (numBytesSent != NULL) {
        *numBytesSent = 0;
    }
    return kIOReturnNotOpen;
}

- (IOReturn)setSerialParameters:(uint32_t)speed
                       dataBits:(uint8_t)nBits
                         parity:(BluetoothRFCOMMParityType)parity
                       stopBits:(uint8_t)bitStop {
    (void)speed;
    (void)nBits;
    (void)parity;
    (void)bitStop;
    return kIOReturnNotOpen;
}

- (IOReturn)sendRemoteLineStatus:(BluetoothRFCOMMLineStatus)lineStatus {
    (void)lineStatus;
    return kIOReturnNotOpen;
}

- (IOReturn)setDelegate:(id)delegate {
    _delegate = delegate;
    return kIOReturnSuccess;
}

- (id)delegate {
    return _delegate;
}

- (BluetoothRFCOMMChannelID)getChannelID {
    return _channelID;
}

- (BOOL)isIncoming {
    return _incoming;
}

- (IOBluetoothDevice *)getDevice {
    return [[_device retain] autorelease];
}

- (IOBluetoothObjectID)getObjectID {
    return _objectID;
}

- (IOBluetoothUserNotification *)registerForChannelCloseNotification:(id)observer
                                                            selector:(SEL)inSelector {
    (void)observer;
    (void)inSelector;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothDevice                                                          */
/* -------------------------------------------------------------------------- */

@implementation IOBluetoothDevice

@synthesize classOfDevice = _classOfDevice;
@synthesize name = _name;
@synthesize lastNameUpdate = _lastNameUpdate;
@synthesize addressString = _addressString;
@synthesize connectionHandle = _connectionHandle;
@synthesize services = _services;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initWithAddress:(const BluetoothDeviceAddress *)address {
    if (address == NULL) {
        [self release];
        return nil;
    }
    self = [super init];
    if (self != nil) {
        memcpy(_address.data, address->data, 6);
        _addressString = [IOBluetoothNSStringFromDeviceAddress(&_address) copy];
        _name = nil;
        _lastNameUpdate = nil;
        _lastInquiryUpdate = nil;
        _lastServicesUpdate = nil;
        _services = [[NSArray alloc] init];
        _classOfDevice = 0;
        _connectionHandle = 0;
        _connected = NO;
        _paired = NO;
        _favorite = NO;
        _incoming = NO;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    BluetoothDeviceAddress zero;
    memset(&zero, 0, sizeof(zero));
    return [self _initWithAddress:&zero];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (void)dealloc {
    [_addressString release];
    [_name release];
    [_lastNameUpdate release];
    [_lastInquiryUpdate release];
    [_lastServicesUpdate release];
    [_services release];
    [super dealloc];
}

+ (IOBluetoothUserNotification *)registerForConnectNotifications:(id)observer
                                                        selector:(SEL)inSelector {
    (void)observer;
    (void)inSelector;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

- (IOBluetoothUserNotification *)registerForDisconnectNotification:(id)observer
                                                          selector:(SEL)inSelector {
    (void)observer;
    (void)inSelector;
    return [[[IOBluetoothUserNotification alloc] init] autorelease];
}

+ (instancetype)deviceWithAddress:(const BluetoothDeviceAddress *)address {
    return [[[self alloc] _initWithAddress:address] autorelease];
}

+ (instancetype)withAddress:(const BluetoothDeviceAddress *)address {
    return [self deviceWithAddress:address];
}

+ (instancetype)deviceWithAddressString:(NSString *)address {
    BluetoothDeviceAddress parsed;
    if (IOBluetoothNSStringToDeviceAddress(address, &parsed) != kIOReturnSuccess) {
        return nil;
    }
    return [self deviceWithAddress:&parsed];
}

+ (instancetype)withDeviceRef:(IOBluetoothDeviceRef)deviceRef {
    return (IOBluetoothDevice *)deviceRef;
}

- (IOBluetoothDeviceRef)getDeviceRef {
    return (IOBluetoothDeviceRef)self;
}

- (IOReturn)openL2CAPChannelSync:(IOBluetoothL2CAPChannel **)newChannel
                         withPSM:(BluetoothL2CAPPSM)psm
                        delegate:(id)channelDelegate {
    (void)psm;
    (void)channelDelegate;
    if (newChannel != NULL) {
        *newChannel = nil;
    }
    return kIOBluetoothNoHCIController;
}

- (IOReturn)openL2CAPChannelAsync:(IOBluetoothL2CAPChannel **)newChannel
                          withPSM:(BluetoothL2CAPPSM)psm
                         delegate:(id)channelDelegate {
    (void)psm;
    (void)channelDelegate;
    if (newChannel != NULL) {
        *newChannel = nil;
    }
    return kIOBluetoothNoHCIController;
}

- (IOReturn)openL2CAPChannelSync:(IOBluetoothL2CAPChannel **)newChannel
                         withPSM:(BluetoothL2CAPPSM)psm
               withConfiguration:(NSDictionary *)channelConfiguration
                        delegate:(id)channelDelegate {
    (void)channelConfiguration;
    return [self openL2CAPChannelSync:newChannel withPSM:psm delegate:channelDelegate];
}

- (IOReturn)openL2CAPChannelAsync:(IOBluetoothL2CAPChannel **)newChannel
                          withPSM:(BluetoothL2CAPPSM)psm
                withConfiguration:(NSDictionary *)channelConfiguration
                         delegate:(id)channelDelegate {
    (void)channelConfiguration;
    return [self openL2CAPChannelAsync:newChannel withPSM:psm delegate:channelDelegate];
}

- (IOReturn)openL2CAPChannel:(BluetoothL2CAPPSM)psm
                findExisting:(BOOL)findExisting
                  newChannel:(IOBluetoothL2CAPChannel **)newChannel {
    (void)findExisting;
    return [self openL2CAPChannelSync:newChannel withPSM:psm delegate:nil];
}

- (IOReturn)sendL2CAPEchoRequest:(void *)data length:(uint16_t)length {
    (void)data;
    (void)length;
    return kIOBluetoothNoHCIController;
}

- (IOReturn)openRFCOMMChannel:(BluetoothRFCOMMChannelID)channelID
                      channel:(IOBluetoothRFCOMMChannel **)rfcommChannel {
    return [self openRFCOMMChannelSync:rfcommChannel withChannelID:channelID delegate:nil];
}

- (IOReturn)openRFCOMMChannelSync:(IOBluetoothRFCOMMChannel **)rfcommChannel
                    withChannelID:(BluetoothRFCOMMChannelID)channelID
                         delegate:(id)channelDelegate {
    (void)channelID;
    (void)channelDelegate;
    if (rfcommChannel != NULL) {
        *rfcommChannel = nil;
    }
    return kIOBluetoothNoHCIController;
}

- (IOReturn)openRFCOMMChannelAsync:(IOBluetoothRFCOMMChannel **)rfcommChannel
                     withChannelID:(BluetoothRFCOMMChannelID)channelID
                          delegate:(id)channelDelegate {
    (void)channelID;
    (void)channelDelegate;
    if (rfcommChannel != NULL) {
        *rfcommChannel = nil;
    }
    return kIOBluetoothNoHCIController;
}

- (BluetoothClassOfDevice)getClassOfDevice {
    return _classOfDevice;
}

- (BluetoothServiceClassMajor)serviceClassMajor {
    return (_classOfDevice >> 13) & 0x7FFU;
}

- (BluetoothServiceClassMajor)getServiceClassMajor {
    return [self serviceClassMajor];
}

- (BluetoothDeviceClassMajor)deviceClassMajor {
    return (_classOfDevice >> 8) & 0x1FU;
}

- (BluetoothDeviceClassMajor)getDeviceClassMajor {
    return [self deviceClassMajor];
}

- (BluetoothDeviceClassMinor)deviceClassMinor {
    return (_classOfDevice >> 2) & 0x3FU;
}

- (BluetoothDeviceClassMinor)getDeviceClassMinor {
    return [self deviceClassMinor];
}

- (NSString *)getName {
    return [[_name retain] autorelease];
}

- (NSString *)nameOrAddress {
    return (_name != nil && [_name length] > 0) ? _name : _addressString;
}

- (NSString *)getNameOrAddress {
    return [self nameOrAddress];
}

- (NSDate *)getLastNameUpdate {
    return [[_lastNameUpdate retain] autorelease];
}

- (const BluetoothDeviceAddress *)getAddress {
    return &_address;
}

- (NSString *)getAddressString {
    return [[_addressString retain] autorelease];
}

- (BluetoothPageScanRepetitionMode)getPageScanRepetitionMode {
    return 0;
}

- (BluetoothPageScanPeriodMode)getPageScanPeriodMode {
    return 0;
}

- (BluetoothPageScanMode)getPageScanMode {
    return 0;
}

- (BluetoothClockOffset)getClockOffset {
    return 0;
}

- (NSDate *)getLastInquiryUpdate {
    return [[_lastInquiryUpdate retain] autorelease];
}

- (BluetoothHCIRSSIValue)RSSI {
    return 127;
}

- (BluetoothHCIRSSIValue)rawRSSI {
    return 127;
}

- (BOOL)isConnected {
    return _connected;
}

- (IOReturn)openConnection {
    return kIOBluetoothNoHCIController;
}

- (IOReturn)openConnection:(id)target {
    (void)target;
    return kIOBluetoothNoHCIController;
}

- (IOReturn)openConnection:(id)target
           withPageTimeout:(BluetoothHCIPageTimeout)pageTimeoutValue
    authenticationRequired:(BOOL)authenticationRequired {
    (void)target;
    (void)pageTimeoutValue;
    (void)authenticationRequired;
    return kIOBluetoothNoHCIController;
}

- (IOReturn)closeConnection {
    _connected = NO;
    return kIOReturnSuccess;
}

- (IOReturn)remoteNameRequest:(id)target {
    (void)target;
    return kIOBluetoothNoHCIController;
}

- (IOReturn)remoteNameRequest:(id)target withPageTimeout:(BluetoothHCIPageTimeout)pageTimeoutValue {
    (void)target;
    (void)pageTimeoutValue;
    return kIOBluetoothNoHCIController;
}

- (IOReturn)requestAuthentication {
    return kIOBluetoothNoHCIController;
}

- (BluetoothConnectionHandle)getConnectionHandle {
    return _connectionHandle;
}

- (BOOL)isIncoming {
    return _incoming;
}

- (BluetoothLinkType)getLinkType {
    return 0;
}

- (BluetoothHCIEncryptionMode)getEncryptionMode {
    return 0;
}

- (IOReturn)performSDPQuery:(id)target {
    (void)target;
    return kIOBluetoothNoHCIController;
}

- (IOReturn)performSDPQuery:(id)target uuids:(NSArray *)uuidArray {
    (void)target;
    (void)uuidArray;
    return kIOBluetoothNoHCIController;
}

- (NSArray *)getServices {
    return [[_services retain] autorelease];
}

- (NSDate *)getLastServicesUpdate {
    return [[_lastServicesUpdate retain] autorelease];
}

- (IOBluetoothSDPServiceRecord *)getServiceRecordForUUID:(IOBluetoothSDPUUID *)sdpUUID {
    if (sdpUUID == nil) {
        return nil;
    }
    for (IOBluetoothSDPServiceRecord *rec in _services) {
        if ([rec hasServiceFromArray:@[ sdpUUID ]]) {
            return rec;
        }
    }
    return nil;
}

+ (NSArray *)favoriteDevices {
    return [NSArray array];
}

- (BOOL)isFavorite {
    return _favorite;
}

- (IOReturn)addToFavorites {
    return kIOBluetoothNoHCIController;
}

- (IOReturn)removeFromFavorites {
    return kIOReturnSuccess;
}

+ (NSArray *)recentDevices:(unsigned long)numDevices {
    (void)numDevices;
    return [NSArray array];
}

- (NSDate *)recentAccessDate {
    return nil;
}

+ (NSArray *)pairedDevices {
    return [NSArray array];
}

- (BOOL)isPaired {
    return _paired;
}

- (IOReturn)setSupervisionTimeout:(uint16_t)timeout {
    (void)timeout;
    return kIOBluetoothNoHCIController;
}

@end

/* -------------------------------------------------------------------------- */
/* IOBluetoothDeviceInquiry                                                   */
/* -------------------------------------------------------------------------- */

@implementation IOBluetoothDeviceInquiry

@synthesize delegate = _delegate;
@synthesize inquiryLength = _inquiryLength;
@synthesize searchType = _searchType;
@synthesize updateNewDeviceNames = _updateNewDeviceNames;

+ (instancetype)inquiryWithDelegate:(id)delegate {
    return [[[self alloc] initWithDelegate:delegate] autorelease];
}

- (instancetype)init {
    return [self initWithDelegate:nil];
}

- (instancetype)initWithDelegate:(id)delegate {
    self = [super init];
    if (self != nil) {
        _delegate = delegate;
        _inquiryLength = 10;
        _searchType = kIOBluetoothDeviceSearchClassic;
        _updateNewDeviceNames = YES;
        _foundDevices = [[NSMutableArray alloc] init];
        _serviceClassMajor = 0;
        _deviceClassMajor = 0;
        _deviceClassMinor = 0;
    }
    return self;
}

- (void)dealloc {
    [_foundDevices release];
    [super dealloc];
}

- (IOReturn)start {
    /* Privacy-first: zero background scanning or radio activation without hardware. */
    return kIOBluetoothNoHCIController;
}

- (IOReturn)stop {
    return kIOReturnSuccess;
}

- (NSArray *)foundDevices {
    return [NSArray arrayWithArray:_foundDevices];
}

- (void)clearFoundDevices {
    [_foundDevices removeAllObjects];
}

- (void)setSearchCriteria:(BluetoothServiceClassMajor)inServiceClassMajor
         majorDeviceClass:(BluetoothDeviceClassMajor)inMajorDeviceClass
         minorDeviceClass:(BluetoothDeviceClassMinor)inMinorDeviceClass {
    _serviceClassMajor = inServiceClassMajor;
    _deviceClassMajor = inMajorDeviceClass;
    _deviceClassMinor = inMinorDeviceClass;
}

@end
