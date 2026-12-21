/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __OSLOG_ENTRY_SIGNPOST_H__
#define __OSLOG_ENTRY_SIGNPOST_H__

#import <OSLog/Entry.h>
#if __has_include(<os/signpost.h>)
#import <os/signpost.h>
#else
#ifndef _OS_SIGNPOST_ID_T_DEFINED
#define _OS_SIGNPOST_ID_T_DEFINED
typedef uint64_t os_signpost_id_t;
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, OSLogEntrySignpostType) {
    OSLogEntrySignpostTypeUndefined     = 0,
    OSLogEntrySignpostTypeIntervalBegin = 1,
    OSLogEntrySignpostTypeIntervalEnd   = 2,
    OSLogEntrySignpostTypeEvent         = 3,
};

@interface OSLogEntrySignpost : OSLogEntry <OSLogEntryFromProcess, OSLogEntryWithPayload>
@property (nonatomic, readonly) os_signpost_id_t signpostIdentifier;
@property (nonatomic, readonly) NSString *signpostName;
@property (nonatomic, readonly) OSLogEntrySignpostType signpostType;
@end

NS_ASSUME_NONNULL_END

#endif /* __OSLOG_ENTRY_SIGNPOST_H__ */
