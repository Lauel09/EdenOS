/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __OSLOG_MESSAGE_COMPONENT_H__
#define __OSLOG_MESSAGE_COMPONENT_H__

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, OSLogMessageComponentArgumentCategory) {
    OSLogMessageComponentArgumentCategoryUndefined = 0,
    OSLogMessageComponentArgumentCategoryData      = 1,
    OSLogMessageComponentArgumentCategoryDouble    = 2,
    OSLogMessageComponentArgumentCategoryInt64     = 3,
    OSLogMessageComponentArgumentCategoryString    = 4,
    OSLogMessageComponentArgumentCategoryUInt64    = 5,
};

@interface OSLogMessageComponent : NSObject
@property (nonatomic, readonly) NSString *formatSubstring;
@property (nonatomic, readonly) NSString *placeholder;
@property (nonatomic, readonly) OSLogMessageComponentArgumentCategory argumentCategory;
@property (nonatomic, readonly, nullable) NSData *argumentDataValue;
@property (nonatomic, readonly) double argumentDoubleValue;
@property (nonatomic, readonly) int64_t argumentInt64Value;
@property (nonatomic, readonly, nullable) NSNumber *argumentNumberValue;
@property (nonatomic, readonly, nullable) NSString *argumentStringValue;
@property (nonatomic, readonly) uint64_t argumentUInt64Value;
@end

NS_ASSUME_NONNULL_END

#endif /* __OSLOG_MESSAGE_COMPONENT_H__ */
