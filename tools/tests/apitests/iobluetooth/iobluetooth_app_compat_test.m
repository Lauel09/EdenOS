/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <IOBluetooth/IOBluetooth.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern void IOBluetoothPreferenceSetControllerPowerState(int state);

static int g_checks = 0;
static int g_fails = 0;

static void emit_check(const char *key, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, ok ? 1 : 0);
}

static void emit_check_str(const char *key, const char *val, const char *expected) {
    g_checks++;
    int ok = (val != NULL && expected != NULL && strcmp(val, expected) == 0);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, val ? val : "(null)");
}

int main(void) {
    @autoreleasepool {
        /* 1. IOBluetoothSDPUUID: 16/32/128-bit creation, bytes, length, conversion, equality */
        IOBluetoothSDPUUID *u16 = [IOBluetoothSDPUUID uuid16:0x1101];
        const uint8_t *b16 = (const uint8_t *)[u16 bytes];
        emit_check("uuid16_nonnil", u16 != nil && [u16 isKindOfClass:[NSData class]]);
        emit_check("uuid16_len_bytes",
                   u16 != nil && [u16 length] == 2 && b16[0] == 0x11 && b16[1] == 0x01);

        IOBluetoothSDPUUID *u32 = [IOBluetoothSDPUUID uuid32:0x00001101];
        const uint8_t *b32 = (const uint8_t *)[u32 bytes];
        emit_check("uuid32_len_bytes", u32 != nil && [u32 length] == 4 && b32[0] == 0x00 &&
                                           b32[1] == 0x00 && b32[2] == 0x11 && b32[3] == 0x01);

        const uint8_t expected128[16] = {0x00, 0x00, 0x11, 0x01, 0x00, 0x00, 0x10, 0x00,
                                         0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB};
        IOBluetoothSDPUUID *u128 = [IOBluetoothSDPUUID uuidWithBytes:expected128 length:16];
        emit_check("uuid128_len_bytes", u128 != nil && [u128 length] == 16 &&
                                            memcmp([u128 bytes], expected128, 16) == 0);

        IOBluetoothSDPUUID *u16_as_128 = [u16 getUUIDWithLength:16];
        emit_check("uuid16_to_128", u16_as_128 != nil && [u16_as_128 length] == 16 &&
                                        memcmp([u16_as_128 bytes], expected128, 16) == 0);

        IOBluetoothSDPUUID *u16_as_32 = [u16 getUUIDWithLength:4];
        emit_check("uuid16_to_32", u16_as_32 != nil && [u16_as_32 length] == 4 &&
                                       memcmp([u16_as_32 bytes], b32, 4) == 0);

        emit_check("uuid_eq_16_32", [u16 isEqualToUUID:u32] ? 1 : 0);
        emit_check("uuid_eq_16_128", [u16 isEqualToUUID:u128] ? 1 : 0);
        emit_check("uuid_eq_32_128", [u32 isEqualToUUID:u128] ? 1 : 0);

        IOBluetoothSDPUUID *u16_other = [IOBluetoothSDPUUID uuid16:0x110B];
        emit_check("uuid_neq_other", ![u16 isEqualToUUID:u16_other]);
        emit_check("uuid_neq_nil", ![u16 isEqualToUUID:nil]);

        const uint8_t raw2[2] = {0x11, 0x01};
        IOBluetoothSDPUUID *u_from_data =
            [IOBluetoothSDPUUID uuidWithData:[NSData dataWithBytes:raw2 length:2]];
        emit_check("uuid_from_data", u_from_data != nil && [u_from_data length] == 2 &&
                                         [u_from_data isEqualToUUID:u16]);

        /* 2. IOBluetoothDevice: address parsing, paired/recent arrays, disconnected state */
        IOBluetoothDevice *devDash =
            [IOBluetoothDevice deviceWithAddressString:@"01-23-45-67-89-ab"];
        const BluetoothDeviceAddress *addrDash = [devDash getAddress];
        emit_check("dev_dash_nonnil", devDash != nil &&
                                          [devDash isKindOfClass:[IOBluetoothDevice class]] &&
                                          [devDash isKindOfClass:[IOBluetoothObject class]]);
        emit_check("dev_dash_bytes", addrDash != NULL && addrDash->data[0] == 0x01 &&
                                         addrDash->data[1] == 0x23 && addrDash->data[2] == 0x45 &&
                                         addrDash->data[3] == 0x67 && addrDash->data[4] == 0x89 &&
                                         addrDash->data[5] == 0xAB);
        emit_check_str("dev_dash_addr_str", [[devDash addressString] UTF8String],
                       "01-23-45-67-89-ab");

        IOBluetoothDevice *devColon =
            [IOBluetoothDevice deviceWithAddressString:@"AA:BB:CC:DD:EE:FF"];
        const BluetoothDeviceAddress *addrColon = [devColon getAddress];
        emit_check("dev_colon_bytes",
                   devColon != nil && addrColon != NULL && addrColon->data[0] == 0xAA &&
                       addrColon->data[1] == 0xBB && addrColon->data[2] == 0xCC &&
                       addrColon->data[3] == 0xDD && addrColon->data[4] == 0xEE &&
                       addrColon->data[5] == 0xFF);
        emit_check_str("dev_colon_addr_str", [[devColon addressString] UTF8String],
                       "aa-bb-cc-dd-ee-ff");

        IOBluetoothDevice *devBad = [IOBluetoothDevice deviceWithAddressString:@"not-a-mac"];
        emit_check("dev_invalid_nil", devBad == nil);

        emit_check("dev_unconnected", ![devDash isConnected]);
        emit_check("dev_unpaired", ![devDash isPaired]);

        NSArray *paired = [IOBluetoothDevice pairedDevices];
        emit_check("dev_paired_array_or_nil",
                   paired == nil || [paired isKindOfClass:[NSArray class]]);

        NSArray *recent = [IOBluetoothDevice recentDevices:10];
        emit_check("dev_recent_array_or_nil",
                   recent == nil || [recent isKindOfClass:[NSArray class]]);

        /* 3. IOBluetoothHostController */
        IOBluetoothHostController *ctrl = [IOBluetoothHostController defaultController];
        emit_check("host_ctrl_nonnil",
                   ctrl != nil && [ctrl isKindOfClass:[IOBluetoothHostController class]]);
        BluetoothHCIPowerState ps = [ctrl powerState];
        emit_check("host_ctrl_power_valid", ps == kBluetoothHCIPowerStateOFF ||
                                                ps == kBluetoothHCIPowerStateON ||
                                                ps == kBluetoothHCIPowerStateUnintialized);
        NSString *ctrlAddr = [ctrl addressAsString];
        NSString *ctrlName = [ctrl nameAsString];
        emit_check("host_ctrl_addr_type",
                   ctrlAddr == nil || [ctrlAddr isKindOfClass:[NSString class]]);
        emit_check("host_ctrl_name_type",
                   ctrlName == nil || [ctrlName isKindOfClass:[NSString class]]);

        /* 4. IOBluetoothDeviceInquiry (privacy-first: no background scan triggered) */
        IOBluetoothDeviceInquiry *inq = [IOBluetoothDeviceInquiry inquiryWithDelegate:nil];
        emit_check("inquiry_nonnil",
                   inq != nil && [inq isKindOfClass:[IOBluetoothDeviceInquiry class]]);
        [inq setInquiryLength:5];
        emit_check("inquiry_length_rw", [inq inquiryLength] == 5);
        [inq setUpdateNewDeviceNames:NO];
        emit_check("inquiry_update_names_rw", [inq updateNewDeviceNames] == NO);
        NSArray *found = [inq foundDevices];
        emit_check("inquiry_found_empty",
                   found == nil || ([found isKindOfClass:[NSArray class]] && [found count] == 0));

        /* 5. IOBluetoothSDPServiceRecord */
        Class sdpCls = [IOBluetoothSDPServiceRecord class];
        emit_check("sdp_class_nonnil", sdpCls != Nil);
        NSDictionary *svcDict = @{
            @"0100 - ServiceName*" : @"EdenSerial",
        };
        IOBluetoothSDPServiceRecord *rec =
            [IOBluetoothSDPServiceRecord withServiceDictionary:svcDict device:devDash];
        emit_check("sdp_record_created",
                   rec != nil && [rec isKindOfClass:[IOBluetoothSDPServiceRecord class]]);
        emit_check("sdp_record_attrs_type",
                   [rec attributes] == nil ||
                       [[rec attributes] isKindOfClass:[NSDictionary class]]);
        BluetoothRFCOMMChannelID rfcommCh = 0;
        IOReturn rfcommRc = [rec getRFCOMMChannelID:&rfcommCh];
        emit_check("sdp_no_rfcomm_nonzero", rfcommRc != kIOReturnSuccess);
        BluetoothL2CAPPSM psm = 0;
        IOReturn psmRc = [rec getL2CAPPSM:&psm];
        emit_check("sdp_no_l2cap_nonzero", psmRc != kIOReturnSuccess);

        /* 6. IOBluetoothL2CAPChannel & IOBluetoothRFCOMMChannel */
        Class l2capCls = [IOBluetoothL2CAPChannel class];
        Class rfcommCls = [IOBluetoothRFCOMMChannel class];
        emit_check("l2cap_class_hier",
                   l2capCls != Nil && [l2capCls isSubclassOfClass:[IOBluetoothObject class]]);
        emit_check("rfcomm_class_hier",
                   rfcommCls != Nil && [rfcommCls isSubclassOfClass:[IOBluetoothObject class]]);
        IOBluetoothL2CAPChannel *l2null = [IOBluetoothL2CAPChannel withObjectID:0];
        IOBluetoothRFCOMMChannel *rfnull = [IOBluetoothRFCOMMChannel withObjectID:0];
        emit_check("l2cap_zero_id_nil", l2null == nil);
        emit_check("rfcomm_zero_id_nil", rfnull == nil);

        /* 7. IOBluetoothPreferenceSetControllerPowerState symbol linkage */
        void (*prefSetFn)(int) = &IOBluetoothPreferenceSetControllerPowerState;
        emit_check("pref_set_power_sym", prefSetFn != NULL);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-IOBLUETOOTH-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
