/* SPDX-License-Identifier: MPL-2.0 */
#import "CoreBluetooth.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Exported String Constants (verified against macOS CoreBluetooth runtime)
 * ------------------------------------------------------------------------- */

NSString *const CBAdvertisementDataLocalNameKey = @"kCBAdvDataLocalName";
NSString *const CBAdvertisementDataTxPowerLevelKey = @"kCBAdvDataTxPowerLevel";
NSString *const CBAdvertisementDataServiceUUIDsKey = @"kCBAdvDataServiceUUIDs";
NSString *const CBAdvertisementDataServiceDataKey = @"kCBAdvDataServiceData";
NSString *const CBAdvertisementDataManufacturerDataKey = @"kCBAdvDataManufacturerData";
NSString *const CBAdvertisementDataOverflowServiceUUIDsKey = @"kCBAdvDataHashedServiceUUIDs";
NSString *const CBAdvertisementDataIsConnectable = @"kCBAdvDataIsConnectable";
NSString *const CBAdvertisementDataSolicitedServiceUUIDsKey = @"kCBAdvDataSolicitedServiceUUIDs";

NSString *const CBCentralManagerOptionShowPowerAlertKey = @"kCBInitOptionShowPowerAlert";
NSString *const CBCentralManagerOptionRestoreIdentifierKey = @"kCBInitOptionRestoreIdentifier";
NSString *const CBCentralManagerScanOptionAllowDuplicatesKey = @"kCBScanOptionAllowDuplicates";
NSString *const CBCentralManagerScanOptionSolicitedServiceUUIDsKey =
    @"kCBScanOptionSolicitedServiceUUIDs";
NSString *const CBConnectPeripheralOptionNotifyOnConnectionKey =
    @"kCBConnectOptionNotifyOnConnection";
NSString *const CBConnectPeripheralOptionNotifyOnDisconnectionKey =
    @"kCBConnectOptionNotifyOnDisconnection";
NSString *const CBConnectPeripheralOptionNotifyOnNotificationKey =
    @"kCBConnectOptionNotifyOnNotification";
NSString *const CBConnectPeripheralOptionStartDelayKey = @"kCBConnectOptionStartDelay";
NSString *const CBCentralManagerRestoredStatePeripheralsKey = @"kCBRestoredPeripherals";
NSString *const CBCentralManagerRestoredStateScanServicesKey = @"kCBRestoredScanServices";
NSString *const CBCentralManagerRestoredStateScanOptionsKey = @"kCBRestoredScanOptions";

NSString *const CBPeripheralManagerOptionShowPowerAlertKey = @"kCBInitOptionShowPowerAlert";
NSString *const CBPeripheralManagerOptionRestoreIdentifierKey = @"kCBInitOptionRestoreIdentifier";
NSString *const CBPeripheralManagerRestoredStateServicesKey = @"kCBRestoredServices";
NSString *const CBPeripheralManagerRestoredStateAdvertisementDataKey = @"kCBRestoredAdvertisement";

NSString *const CBUUIDCharacteristicExtendedPropertiesString = @"2900";
NSString *const CBUUIDCharacteristicUserDescriptionString = @"2901";
NSString *const CBUUIDClientCharacteristicConfigurationString = @"2902";
NSString *const CBUUIDServerCharacteristicConfigurationString = @"2903";
NSString *const CBUUIDCharacteristicFormatString = @"2904";
NSString *const CBUUIDCharacteristicAggregateFormatString = @"2905";
NSString *const CBUUIDCharacteristicValidRangeString = @"2906";
NSString *const CBUUIDCharacteristicObservationScheduleString = @"2910";
NSString *const CBUUIDL2CAPPSMCharacteristicString = @"ABDD3056-28FA-441D-A470-55A75A52553A";

NSString *const CBErrorDomain = @"CBErrorDomain";
NSString *const CBATTErrorDomain = @"CBATTErrorDomain";

/* -------------------------------------------------------------------------
 * CBUUID
 * ------------------------------------------------------------------------- */

static const uint8_t kBluetoothBaseUUID[16] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00,
    0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB,
};

static int cb_hex_nibble(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

static BOOL cb_parse_hex_bytes(const char *s, size_t nbytes, uint8_t *out) {
    for (size_t i = 0; i < nbytes; i++) {
        int hi = cb_hex_nibble(s[i * 2]);
        int lo = cb_hex_nibble(s[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            return NO;
        }
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return YES;
}

static void cb_expand_to_128(const uint8_t *bytes, NSUInteger len, uint8_t out[16]) {
    memcpy(out, kBluetoothBaseUUID, 16);
    if (len == 2) {
        out[2] = bytes[0];
        out[3] = bytes[1];
    } else if (len == 4) {
        memcpy(out, bytes, 4);
    } else if (len == 16) {
        memcpy(out, bytes, 16);
    }
}

@implementation CBUUID {
    NSData *_data;
    NSString *_uuidString;
}

- (instancetype)_initWithRawBytes:(const uint8_t *)bytes length:(NSUInteger)length {
    if (length != 2 && length != 4 && length != 16) {
        [self release];
        [NSException raise:NSInternalInconsistencyException
                    format:@"Data <%lu bytes> does not represent a valid UUID",
                           (unsigned long)length];
        return nil;
    }
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _data = [[NSData alloc] initWithBytes:bytes length:length];

    char buf[40];
    if (length == 2) {
        snprintf(buf, sizeof(buf), "%02X%02X", bytes[0], bytes[1]);
    } else if (length == 4) {
        snprintf(buf, sizeof(buf), "%02X%02X%02X%02X", bytes[0], bytes[1], bytes[2], bytes[3]);
    } else {
        snprintf(buf, sizeof(buf),
                 "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                 bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
                 bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14],
                 bytes[15]);
    }
    _uuidString = [[NSString alloc] initWithUTF8String:buf];
    return self;
}

- (void)dealloc {
    [_data release];
    [_uuidString release];
    [super dealloc];
}

+ (CBUUID *)UUIDWithString:(NSString *)theString {
    if (theString == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"String (null) does not represent a valid UUID"];
        return nil;
    }
    const char *s = [theString UTF8String];
    if (s == NULL) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"String does not represent a valid UUID"];
        return nil;
    }
    size_t len = strlen(s);
    uint8_t bytes[16];

    if ((len == 6 || len == 10) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        len -= 2;
    }

    if (len == 4) {
        if (cb_parse_hex_bytes(s, 2, bytes)) {
            return [[[CBUUID alloc] _initWithRawBytes:bytes length:2] autorelease];
        }
    } else if (len == 8) {
        if (cb_parse_hex_bytes(s, 4, bytes)) {
            return [[[CBUUID alloc] _initWithRawBytes:bytes length:4] autorelease];
        }
    } else if (len == 36 && s[8] == '-' && s[13] == '-' && s[18] == '-' && s[23] == '-') {
        char compact[32];
        memcpy(compact + 0, s + 0, 8);
        memcpy(compact + 8, s + 9, 4);
        memcpy(compact + 12, s + 14, 4);
        memcpy(compact + 16, s + 19, 4);
        memcpy(compact + 20, s + 24, 12);
        if (cb_parse_hex_bytes(compact, 16, bytes)) {
            return [[[CBUUID alloc] _initWithRawBytes:bytes length:16] autorelease];
        }
    }

    [NSException raise:NSInternalInconsistencyException
                format:@"String %@ does not represent a valid UUID", theString];
    return nil;
}

+ (CBUUID *)UUIDWithData:(NSData *)theData {
    if (theData == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Data (null) does not represent a valid UUID"];
        return nil;
    }
    return [[[CBUUID alloc] _initWithRawBytes:(const uint8_t *)[theData bytes]
                                       length:[theData length]] autorelease];
}

+ (CBUUID *)UUIDWithCFUUID:(CFUUIDRef)theUUID {
    if (theUUID == NULL) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"CFUUIDRef (null) does not represent a valid UUID"];
        return nil;
    }
    CFUUIDBytes b = CFUUIDGetUUIDBytes(theUUID);
    uint8_t bytes[16] = {
        b.byte0,  b.byte1,  b.byte2,  b.byte3,  b.byte4,  b.byte5,  b.byte6,  b.byte7,
        b.byte8,  b.byte9,  b.byte10, b.byte11, b.byte12, b.byte13, b.byte14, b.byte15,
    };
    return [[[CBUUID alloc] _initWithRawBytes:bytes length:16] autorelease];
}

+ (CBUUID *)UUIDWithNSUUID:(NSUUID *)theUUID {
    if (theUUID == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"NSUUID (null) does not represent a valid UUID"];
        return nil;
    }
    uint8_t bytes[16];
    [theUUID getUUIDBytes:bytes];
    return [[[CBUUID alloc] _initWithRawBytes:bytes length:16] autorelease];
}

- (NSData *)data {
    return _data;
}

- (NSString *)UUIDString {
    return _uuidString;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[CBUUID class]]) {
        return NO;
    }
    CBUUID *other = (CBUUID *)object;
    uint8_t lhs[16];
    uint8_t rhs[16];
    cb_expand_to_128((const uint8_t *)[_data bytes], [_data length], lhs);
    cb_expand_to_128((const uint8_t *)[other->_data bytes], [other->_data length], rhs);
    return memcmp(lhs, rhs, 16) == 0;
}

- (NSUInteger)hash {
    uint8_t expanded[16];
    cb_expand_to_128((const uint8_t *)[_data bytes], [_data length], expanded);
    /* FNV-1a 64-bit over the canonical 128-bit Bluetooth UUID bytes. */
    uint64_t h = 14695981039346656037ULL;
    for (int i = 0; i < 16; i++) {
        h ^= (uint64_t)expanded[i];
        h *= 1099511628211ULL;
    }
    return (NSUInteger)h;
}

- (NSString *)description {
    return _uuidString;
}

@end

/* -------------------------------------------------------------------------
 * CBManager
 * ------------------------------------------------------------------------- */

@implementation CBManager {
@protected
    CBManagerState _state;
    CBManagerAuthorization _authorization;
}

- (instancetype)_initInternal {
    self = [super init];
    if (self != nil) {
        _state = CBManagerStateUnsupported;
        _authorization = CBManagerAuthorizationAllowedAlways;
    }
    return self;
}

- (CBManagerState)state {
    return _state;
}

- (CBManagerAuthorization)authorization {
    return _authorization;
}

+ (CBManagerAuthorization)authorization {
    return CBManagerAuthorizationAllowedAlways;
}

@end

/* -------------------------------------------------------------------------
 * CBCentralManager
 * ------------------------------------------------------------------------- */

@implementation CBCentralManager {
    id<CBCentralManagerDelegate> _delegate;
    dispatch_queue_t _queue;
    BOOL _ownsQueue;
    BOOL _isScanning;
}

- (instancetype)init {
    return [self initWithDelegate:nil queue:nil options:nil];
}

- (instancetype)initWithDelegate:(id<CBCentralManagerDelegate>)delegate
                           queue:(dispatch_queue_t)queue {
    return [self initWithDelegate:delegate queue:queue options:nil];
}

- (instancetype)initWithDelegate:(id<CBCentralManagerDelegate>)delegate
                           queue:(dispatch_queue_t)queue
                         options:(NSDictionary *)options {
    (void)options;
    self = [super _initInternal];
    if (self == nil) {
        return nil;
    }
    _delegate = delegate;
    _isScanning = NO;
    if (queue != NULL) {
        _queue = queue;
        dispatch_retain(_queue);
        _ownsQueue = YES;
    } else {
        _queue = dispatch_get_main_queue();
        _ownsQueue = NO;
    }

    if (_delegate != nil &&
        [_delegate respondsToSelector:@selector(centralManagerDidUpdateState:)]) {
        CBCentralManager *retainedSelf = [self retain];
        dispatch_async(_queue, ^{
            id<CBCentralManagerDelegate> del = retainedSelf->_delegate;
            if (del != nil &&
                [del respondsToSelector:@selector(centralManagerDidUpdateState:)]) {
                [del centralManagerDidUpdateState:retainedSelf];
            }
            [retainedSelf release];
        });
    }
    return self;
}

- (void)dealloc {
    _delegate = nil;
    if (_ownsQueue && _queue != NULL) {
        dispatch_release(_queue);
        _queue = NULL;
    }
    [super dealloc];
}

- (id<CBCentralManagerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<CBCentralManagerDelegate>)delegate {
    _delegate = delegate;
}

- (BOOL)isScanning {
    return _isScanning;
}

- (NSArray *)retrievePeripheralsWithIdentifiers:(NSArray *)identifiers {
    (void)identifiers;
    return [NSArray array];
}

- (NSArray *)retrieveConnectedPeripheralsWithServices:
    (NSArray *)serviceUUIDs {
    (void)serviceUUIDs;
    return [NSArray array];
}

- (void)scanForPeripheralsWithServices:(NSArray *)serviceUUIDs
                               options:(NSDictionary *)options {
    (void)serviceUUIDs;
    (void)options;
    /* Without Bluetooth hardware (state != PoweredOn), scanning stays inactive. */
    if (_state != CBManagerStatePoweredOn) {
        _isScanning = NO;
        return;
    }
    _isScanning = YES;
}

- (void)stopScan {
    _isScanning = NO;
}

- (void)connectPeripheral:(CBPeripheral *)peripheral
                  options:(NSDictionary *)options {
    (void)peripheral;
    (void)options;
}

- (void)cancelPeripheralConnection:(CBPeripheral *)peripheral {
    (void)peripheral;
}

@end

/* -------------------------------------------------------------------------
 * CBPeripheralManager
 * ------------------------------------------------------------------------- */

@implementation CBPeripheralManager {
    id<CBPeripheralManagerDelegate> _delegate;
    dispatch_queue_t _queue;
    BOOL _ownsQueue;
    BOOL _isAdvertising;
}

+ (CBPeripheralManagerAuthorizationStatus)authorizationStatus {
    return CBPeripheralManagerAuthorizationStatusAuthorized;
}

- (instancetype)init {
    return [self initWithDelegate:nil queue:nil options:nil];
}

- (instancetype)initWithDelegate:(id<CBPeripheralManagerDelegate>)delegate
                           queue:(dispatch_queue_t)queue {
    return [self initWithDelegate:delegate queue:queue options:nil];
}

- (instancetype)initWithDelegate:(id<CBPeripheralManagerDelegate>)delegate
                           queue:(dispatch_queue_t)queue
                         options:(NSDictionary *)options {
    (void)options;
    self = [super _initInternal];
    if (self == nil) {
        return nil;
    }
    _delegate = delegate;
    _isAdvertising = NO;
    if (queue != NULL) {
        _queue = queue;
        dispatch_retain(_queue);
        _ownsQueue = YES;
    } else {
        _queue = dispatch_get_main_queue();
        _ownsQueue = NO;
    }

    if (_delegate != nil &&
        [_delegate respondsToSelector:@selector(peripheralManagerDidUpdateState:)]) {
        CBPeripheralManager *retainedSelf = [self retain];
        dispatch_async(_queue, ^{
            id<CBPeripheralManagerDelegate> del = retainedSelf->_delegate;
            if (del != nil &&
                [del respondsToSelector:@selector(peripheralManagerDidUpdateState:)]) {
                [del peripheralManagerDidUpdateState:retainedSelf];
            }
            [retainedSelf release];
        });
    }
    return self;
}

- (void)dealloc {
    _delegate = nil;
    if (_ownsQueue && _queue != NULL) {
        dispatch_release(_queue);
        _queue = NULL;
    }
    [super dealloc];
}

- (id<CBPeripheralManagerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<CBPeripheralManagerDelegate>)delegate {
    _delegate = delegate;
}

- (BOOL)isAdvertising {
    return _isAdvertising;
}

- (void)startAdvertising:(NSDictionary *)advertisementData {
    (void)advertisementData;
    /* Without Bluetooth hardware (state != PoweredOn), advertising stays inactive. */
    if (_state != CBManagerStatePoweredOn) {
        _isAdvertising = NO;
        return;
    }
    _isAdvertising = YES;
}

- (void)stopAdvertising {
    _isAdvertising = NO;
}

- (void)setDesiredConnectionLatency:(CBPeripheralManagerConnectionLatency)latency
                         forCentral:(CBCentral *)central {
    (void)latency;
    (void)central;
}

- (void)addService:(CBMutableService *)service {
    (void)service;
}

- (void)removeService:(CBMutableService *)service {
    (void)service;
}

- (void)removeAllServices {
}

- (void)respondToRequest:(CBATTRequest *)request withResult:(CBATTError)result {
    (void)request;
    (void)result;
}

- (BOOL)updateValue:(NSData *)value
       forCharacteristic:(CBMutableCharacteristic *)characteristic
    onSubscribedCentrals:(NSArray *)centrals {
    (void)value;
    (void)characteristic;
    (void)centrals;
    return NO;
}

@end
