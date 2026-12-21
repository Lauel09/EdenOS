/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __OSLOG_ENTRY_ACTIVITY_H__
#define __OSLOG_ENTRY_ACTIVITY_H__

#import <OSLog/Entry.h>

NS_ASSUME_NONNULL_BEGIN

@interface OSLogEntryActivity : OSLogEntry <OSLogEntryFromProcess>
@property (nonatomic, readonly) os_activity_id_t parentActivityIdentifier;
@end

NS_ASSUME_NONNULL_END

#endif /* __OSLOG_ENTRY_ACTIVITY_H__ */
