/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for APP-VSCODIUM-COREBLUETOOTH-1 (CoreBluetooth.framework). */

#import <CoreBluetooth/CoreBluetooth.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

@interface CBProbeDelegate : NSObject <CBCentralManagerDelegate, CBPeripheralManagerDelegate>
@property (nonatomic, strong) dispatch_semaphore_t centralSem;
@property (nonatomic, strong) dispatch_semaphore_t peripheralSem;
@property (nonatomic, assign) CBManagerState centralState;
@property (nonatomic, assign) CBManagerState peripheralState;
@property (nonatomic, assign) int centralUpdates;
@property (nonatomic, assign) int peripheralUpdates;
@end

@implementation CBProbeDelegate

- (void)centralManagerDidUpdateState:(CBCentralManager *)central {
    self.centralState = central.state;
    self.centralUpdates++;
    if (self.centralSem != nil) {
        dispatch_semaphore_signal(self.centralSem);
    }
}

- (void)peripheralManagerDidUpdateState:(CBPeripheralManager *)peripheral {
    self.peripheralState = peripheral.state;
    self.peripheralUpdates++;
    if (self.peripheralSem != nil) {
        dispatch_semaphore_signal(self.peripheralSem);
    }
}

@end

int main(void) {
    @autoreleasepool {
        /* 1. Exported string constants */
        check("const_local_name",
              [CBAdvertisementDataLocalNameKey isEqualToString:@"kCBAdvDataLocalName"]);
        check("const_manufacturer_data", [CBAdvertisementDataManufacturerDataKey
                                             isEqualToString:@"kCBAdvDataManufacturerData"]);
        check("const_overflow_uuids", [CBAdvertisementDataOverflowServiceUUIDsKey
                                          isEqualToString:@"kCBAdvDataHashedServiceUUIDs"]);
        check("const_service_data",
              [CBAdvertisementDataServiceDataKey isEqualToString:@"kCBAdvDataServiceData"]);
        check("const_service_uuids",
              [CBAdvertisementDataServiceUUIDsKey isEqualToString:@"kCBAdvDataServiceUUIDs"]);
        check("const_tx_power",
              [CBAdvertisementDataTxPowerLevelKey isEqualToString:@"kCBAdvDataTxPowerLevel"]);
        check("const_allow_duplicates", [CBCentralManagerScanOptionAllowDuplicatesKey
                                            isEqualToString:@"kCBScanOptionAllowDuplicates"]);
        check("const_is_connectable",
              [CBAdvertisementDataIsConnectable isEqualToString:@"kCBAdvDataIsConnectable"]);
        check("const_show_power_alert", [CBCentralManagerOptionShowPowerAlertKey
                                            isEqualToString:@"kCBInitOptionShowPowerAlert"]);
        check("const_error_domains", [CBErrorDomain isEqualToString:@"CBErrorDomain"] &&
                                         [CBATTErrorDomain isEqualToString:@"CBATTErrorDomain"]);

        /* 2. Enum ABI values */
        check("enum_manager_state",
              CBManagerStateUnknown == 0 && CBManagerStateResetting == 1 &&
                  CBManagerStateUnsupported == 2 && CBManagerStateUnauthorized == 3 &&
                  CBManagerStatePoweredOff == 4 && CBManagerStatePoweredOn == 5);
        check("enum_manager_auth",
              CBManagerAuthorizationNotDetermined == 0 && CBManagerAuthorizationRestricted == 1 &&
                  CBManagerAuthorizationDenied == 2 && CBManagerAuthorizationAllowedAlways == 3);

        /* 3. CBUUID 16-bit, 32-bit, 128-bit parsing, formatting, equality, hash, copy */
        CBUUID *u16 = [CBUUID UUIDWithString:@"180d"];
        const uint8_t *b16 = (const uint8_t *)u16.data.bytes;
        check("cbuuid_16_parse", u16 != nil && [u16.UUIDString isEqualToString:@"180D"] &&
                                     u16.data.length == 2 && b16[0] == 0x18 && b16[1] == 0x0D);

        CBUUID *u16_0x = [CBUUID UUIDWithString:@"0x180D"];
        check("cbuuid_16_0x", u16_0x != nil && [u16_0x.UUIDString isEqualToString:@"180D"] &&
                                  [u16 isEqual:u16_0x] && u16.hash == u16_0x.hash);

        CBUUID *u32 = [CBUUID UUIDWithString:@"0000180d"];
        const uint8_t *b32 = (const uint8_t *)u32.data.bytes;
        check("cbuuid_32_parse", u32 != nil && [u32.UUIDString isEqualToString:@"0000180D"] &&
                                     u32.data.length == 4 && b32[0] == 0x00 && b32[1] == 0x00 &&
                                     b32[2] == 0x18 && b32[3] == 0x0D);
        check("cbuuid_32_eq_16", [u32 isEqual:u16] && u32.hash == u16.hash);

        CBUUID *u128_base = [CBUUID UUIDWithString:@"0000180d-0000-1000-8000-00805f9b34fb"];
        check("cbuuid_128_base",
              u128_base != nil &&
                  [u128_base.UUIDString isEqualToString:@"0000180D-0000-1000-8000-00805F9B34FB"] &&
                  u128_base.data.length == 16 && [u128_base isEqual:u16] &&
                  u128_base.hash == u16.hash);

        CBUUID *u128 = [CBUUID UUIDWithString:@"68753a44-4d6f-1226-9c60-0050e4c00067"];
        check("cbuuid_128_custom",
              u128 != nil &&
                  [u128.UUIDString isEqualToString:@"68753A44-4D6F-1226-9C60-0050E4C00067"] &&
                  u128.data.length == 16 && ![u128 isEqual:u16]);

        NSUUID *nsu = [[NSUUID alloc] initWithUUIDString:@"68753A44-4D6F-1226-9C60-0050E4C00067"];
        CBUUID *u_ns = [CBUUID UUIDWithNSUUID:nsu];
        check("cbuuid_from_nsuuid", u_ns != nil && [u_ns isEqual:u128] && u_ns.hash == u128.hash &&
                                        [u_ns.UUIDString isEqualToString:u128.UUIDString]);

        CFUUIDRef cfu = CFUUIDCreateFromString(kCFAllocatorDefault,
                                               CFSTR("68753A44-4D6F-1226-9C60-0050E4C00067"));
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        CBUUID *u_cf = [CBUUID UUIDWithCFUUID:cfu];
#pragma clang diagnostic pop
        CFRelease(cfu);
        check("cbuuid_from_cfuuid", u_cf != nil && [u_cf isEqual:u128] && u_cf.hash == u128.hash &&
                                        u_cf.data.length == 16);

        uint8_t d2[2] = {0x18, 0x0D};
        CBUUID *ud2 = [CBUUID UUIDWithData:[NSData dataWithBytes:d2 length:2]];
        uint8_t d4[4] = {0x12, 0x34, 0x56, 0x78};
        CBUUID *ud4 = [CBUUID UUIDWithData:[NSData dataWithBytes:d4 length:4]];
        check("cbuuid_from_data", ud2 != nil && [ud2 isEqual:u16] && ud4 != nil &&
                                      [ud4.UUIDString isEqualToString:@"12345678"] &&
                                      ud4.data.length == 4);

        CBUUID *u_copy = [u16 copy];
        check("cbuuid_copy", u_copy != nil && [u_copy isEqual:u16] && u_copy.hash == u16.hash);

        NSDictionary *dict = @{u16 : @"HeartRate"};
        check("cbuuid_dict_key", [dict[u128_base] isEqualToString:@"HeartRate"] &&
                                     [dict[u32] isEqualToString:@"HeartRate"]);

        BOOL threw = NO;
        @try {
            (void)[CBUUID UUIDWithString:@"not-a-valid-uuid"];
        } @catch (NSException *ex) {
            threw = (ex != nil);
        }
        check("cbuuid_invalid_throws", threw);

        /* 4. CBManager & CBCentralManager lifecycle */
        CBManagerAuthorization auth = [CBManager authorization];
        check("cbmanager_auth_valid", auth >= CBManagerAuthorizationNotDetermined &&
                                          auth <= CBManagerAuthorizationAllowedAlways);

        dispatch_queue_t cq = dispatch_queue_create("org.edenos.cb.central", DISPATCH_QUEUE_SERIAL);
        CBProbeDelegate *del = [[CBProbeDelegate alloc] init];
        del.centralSem = dispatch_semaphore_create(0);
        CBCentralManager *cm =
            [[CBCentralManager alloc] initWithDelegate:del
                                                 queue:cq
                                               options:@{
                                                   CBCentralManagerOptionShowPowerAlertKey : @NO
                                               }];
        check("central_init", cm != nil && [cm isKindOfClass:[CBManager class]] &&
                                  cm.delegate == del && !cm.isScanning);

        long cwait = dispatch_semaphore_wait(del.centralSem,
                                             dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
        check("central_state_callback",
              cwait == 0 && del.centralUpdates >= 1 && del.centralState == cm.state &&
                  cm.state >= CBManagerStateUnsupported && cm.state <= CBManagerStatePoweredOn);

        NSArray *rp = [cm retrievePeripheralsWithIdentifiers:@[ [NSUUID UUID] ]];
        NSArray *rc = [cm retrieveConnectedPeripheralsWithServices:@[ u16 ]];
        check("central_retrieve_empty", rp != nil && rp.count == 0 && rc != nil && rc.count == 0);

        [cm scanForPeripheralsWithServices:@[ u16 ]
                                   options:@{
                                       CBCentralManagerScanOptionAllowDuplicatesKey : @YES
                                   }];
        [cm stopScan];
        check("central_scan_stop_safe", !cm.isScanning);

        /* 5. CBPeripheralManager lifecycle */
        dispatch_queue_t pq =
            dispatch_queue_create("org.edenos.cb.peripheral", DISPATCH_QUEUE_SERIAL);
        del.peripheralSem = dispatch_semaphore_create(0);
        CBPeripheralManager *pm = [[CBPeripheralManager alloc]
            initWithDelegate:del
                       queue:pq
                     options:@{
                         CBPeripheralManagerOptionShowPowerAlertKey : @NO
                     }];
        check("peripheral_init", pm != nil && [pm isKindOfClass:[CBManager class]] &&
                                     pm.delegate == del && !pm.isAdvertising);

        long pwait = dispatch_semaphore_wait(del.peripheralSem,
                                             dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
        check("peripheral_state_callback",
              pwait == 0 && del.peripheralUpdates >= 1 && del.peripheralState == pm.state &&
                  pm.state >= CBManagerStateUnsupported && pm.state <= CBManagerStatePoweredOn);

        [pm startAdvertising:@{
            CBAdvertisementDataLocalNameKey : @"EdenTest",
            CBAdvertisementDataServiceUUIDsKey : @[ u16 ],
        }];
        [pm stopAdvertising];
        [pm removeAllServices];
        check("peripheral_adv_stop_safe", !pm.isAdvertising);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VSCODIUM-COREBLUETOOTH-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
