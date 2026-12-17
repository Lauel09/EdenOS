/*
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef _COREWLAN_CWNETWORK_H
#define _COREWLAN_CWNETWORK_H

#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#import <CoreWLAN/CoreWLANTypes.h>
#import <CoreWLAN/CWChannel.h>

@interface CWNetwork : NSObject <NSCopying>

@property (readonly, copy) NSString *ssid;
@property (readonly, copy) NSData *ssidData;
@property (readonly, copy) NSString *bssid;
@property (readonly, strong) CWChannel *wlanChannel;
@property (readonly) NSInteger rssiValue;
@property (readonly) NSInteger noiseMeasurement;
@property (readonly) NSInteger beaconInterval;
@property (readonly) BOOL ibss;
@property (readonly, copy) NSData *informationElementData;

- (BOOL)supportsSecurity:(CWSecurity)security;
- (BOOL)isEqualToNetwork:(CWNetwork *)network;

@end

#endif /* _COREWLAN_CWNETWORK_H */
