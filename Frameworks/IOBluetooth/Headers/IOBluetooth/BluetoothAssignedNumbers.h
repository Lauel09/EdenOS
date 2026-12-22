/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOBLUETOOTH_BLUETOOTH_ASSIGNED_NUMBERS_H
#define IOBLUETOOTH_BLUETOOTH_ASSIGNED_NUMBERS_H

enum {
    kBluetoothSDPUUID16Base = 0x0000,
    kBluetoothSDPUUID16SDP = 0x0001,
    kBluetoothSDPUUID16UDP = 0x0002,
    kBluetoothSDPUUID16RFCOMM = 0x0003,
    kBluetoothSDPUUID16TCP = 0x0004,
    kBluetoothSDPUUID16OBEX = 0x0008,
    kBluetoothSDPUUID16L2CAP = 0x0100,
    kBluetoothSDPUUID16ServiceClassServiceDiscoveryServer = 0x1000,
    kBluetoothSDPUUID16ServiceClassBrowseGroupDescriptor = 0x1001,
    kBluetoothSDPUUID16ServiceClassPublicBrowseGroup = 0x1002,
    kBluetoothSDPUUID16ServiceClassSerialPort = 0x1101,
    kBluetoothSDPUUID16ServiceClassOBEXObjectPush = 0x1105,
    kBluetoothSDPUUID16ServiceClassOBEXFileTransfer = 0x1106,
    kBluetoothSDPUUID16ServiceClassHeadset = 0x1108,
    kBluetoothSDPUUID16ServiceClassAudioSource = 0x110A,
    kBluetoothSDPUUID16ServiceClassAudioSink = 0x110B,
    kBluetoothSDPUUID16ServiceClassAdvancedAudioDistribution = 0x110D,
    kBluetoothSDPUUID16ServiceClassHandsFree = 0x111E,
    kBluetoothSDPUUID16ServiceClassHumanInterfaceDeviceService = 0x1124,
    kBluetoothSDPUUID16ServiceClassPnPInformation = 0x1200,
    kBluetoothSDPUUID16ServiceClassGATT = 0x1801,
};

enum {
    kBluetoothSDPAttributeIdentifierServiceRecordHandle = 0x0000,
    kBluetoothSDPAttributeIdentifierServiceClassIDList = 0x0001,
    kBluetoothSDPAttributeIdentifierServiceRecordState = 0x0002,
    kBluetoothSDPAttributeIdentifierServiceID = 0x0003,
    kBluetoothSDPAttributeIdentifierProtocolDescriptorList = 0x0004,
    kBluetoothSDPAttributeIdentifierBrowseGroupList = 0x0005,
    kBluetoothSDPAttributeIdentifierLanguageBaseAttributeIDList = 0x0006,
    kBluetoothSDPAttributeIdentifierBluetoothProfileDescriptorList = 0x0009,
    kBluetoothSDPAttributeIdentifierServiceName = 0x0100,
    kBluetoothSDPAttributeIdentifierServiceDescription = 0x0101,
    kBluetoothSDPAttributeIdentifierProviderName = 0x0102,
};

#endif /* IOBLUETOOTH_BLUETOOTH_ASSIGNED_NUMBERS_H */
