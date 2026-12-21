/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __OSLOG_ENTRY_H__
#define __OSLOG_ENTRY_H__

#import <Foundation/Foundation.h>
#if __has_include(<os/activity.h>)
#import <os/activity.h>
#else
#ifndef _OS_ACTIVITY_ID_T_DEFINED
#define _OS_ACTIVITY_ID_T_DEFINED
typedef uint64_t os_activity_id_t;
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

@class OSLogMessageComponent;

typedef NS_ENUM(NSInteger, OSLogEntryStoreCategory) {
    OSLogEntryStoreCategoryUndefined = 0,
    OSLogEntryStoreCategoryMetadata  = 1,
    OSLogEntryStoreCategoryShortTerm = 2,
    OSLogEntryStoreCategoryLongTermAuto = 3,
    OSLogEntryStoreCategoryLongTerm1 = 4,
    OSLogEntryStoreCategoryLongTerm3 = 5,
    OSLogEntryStoreCategoryLongTerm7 = 6,
    OSLogEntryStoreCategoryLongTerm14 = 7,
    OSLogEntryStoreCategoryLongTerm30 = 8,
};

@interface OSLogEntry : NSObject
@property (nonatomic, readonly) NSString *composedMessage;
@property (nonatomic, readonly) NSDate *date;
@property (nonatomic, readonly) OSLogEntryStoreCategory storeCategory;
@end

@protocol OSLogEntryFromProcess
@property (nonatomic, readonly) os_activity_id_t activityIdentifier;
@property (nonatomic, readonly) NSString *process;
@property (nonatomic, readonly) pid_t processIdentifier;
@property (nonatomic, readonly) NSString *sender;
@property (nonatomic, readonly) uint64_t threadIdentifier;
@end

@protocol OSLogEntryWithPayload
@property (nonatomic, readonly) NSString *category;
@property (nonatomic, readonly) NSArray *components;
@property (nonatomic, readonly) NSString *formatString;
@property (nonatomic, readonly) NSString *subsystem;
@end

NS_ASSUME_NONNULL_END

#endif /* __OSLOG_ENTRY_H__ */
