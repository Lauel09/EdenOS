/*
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef _COREWLAN_CWINTERFACE_H
#define _COREWLAN_CWINTERFACE_H

#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSError.h>
#import <CoreWLAN/CoreWLANTypes.h>
#import <CoreWLAN/CWChannel.h>
#import <CoreWLAN/CWNetwork.h>

@interface CWInterface : NSObject

@property (readonly, copy) NSString *interfaceName;

- (instancetype)initWithInterfaceName:(NSString *)name;
+ (instancetype)interface;
+ (instancetype)interfaceWithName:(NSString *)name;

- (BOOL)powerOn;
- (BOOL)setPower:(BOOL)power error:(NSError **)error;

- (NSSet *)scanForNetworksWithName:(NSString *)networkName
                             error:(NSError **)error;
- (NSSet *)scanForNetworksWithSSID:(NSData *)ssid
                             error:(NSError **)error;

- (BOOL)associateToNetwork:(CWNetwork *)network
                  password:(NSString *)password
                     error:(NSError **)error;
- (void)disassociate;

- (NSString *)ssid;
- (NSData *)ssidData;
- (NSString *)bssid;
- (NSInteger)rssiValue;
- (NSInteger)noiseMeasurement;
- (CWSecurity)security;
- (double)transmitRate;
- (CWChannel *)wlanChannel;
- (BOOL)serviceActive;
- (NSString *)hardwareAddress;
- (NSString *)countryCode;

@end

#endif /* _COREWLAN_CWINTERFACE_H */
