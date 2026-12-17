/*
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef _COREWLAN_CWCHANNEL_H
#define _COREWLAN_CWCHANNEL_H

#import <Foundation/NSObject.h>
#import <CoreWLAN/CoreWLANTypes.h>

@interface CWChannel : NSObject <NSCopying>

@property (readonly) NSInteger channelNumber;
@property (readonly) CWChannelWidth channelWidth;
@property (readonly) CWChannelBand channelBand;

- (BOOL)isEqualToChannel:(CWChannel *)channel;

@end

#endif /* _COREWLAN_CWCHANNEL_H */
