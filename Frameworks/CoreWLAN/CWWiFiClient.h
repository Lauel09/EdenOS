/*
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef _COREWLAN_CWWIFICLIENT_H
#define _COREWLAN_CWWIFICLIENT_H

#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSString.h>
#import <CoreWLAN/CWInterface.h>

@interface CWWiFiClient : NSObject

+ (instancetype)sharedWiFiClient;
+ (NSArray *)interfaceNames;

- (CWInterface *)interface;
- (CWInterface *)interfaceWithName:(NSString *)interfaceName;
- (NSArray *)interfaces;

@end

#endif /* _COREWLAN_CWWIFICLIENT_H */
