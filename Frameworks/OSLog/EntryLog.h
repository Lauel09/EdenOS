/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __OSLOG_ENTRY_LOG_H__
#define __OSLOG_ENTRY_LOG_H__

#import <OSLog/Entry.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, OSLogEntryLogLevel) {
    OSLogEntryLogLevelUndefined = 0,
    OSLogEntryLogLevelDebug     = 1,
    OSLogEntryLogLevelInfo      = 2,
    OSLogEntryLogLevelNotice    = 3,
    OSLogEntryLogLevelError     = 4,
    OSLogEntryLogLevelFault     = 5,
};

@interface OSLogEntryLog : OSLogEntry <OSLogEntryFromProcess, OSLogEntryWithPayload>
@property (nonatomic, readonly) OSLogEntryLogLevel level;
@end

NS_ASSUME_NONNULL_END

#endif /* __OSLOG_ENTRY_LOG_H__ */
