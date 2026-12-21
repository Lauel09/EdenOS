/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __OSLOG_ENUMERATOR_H__
#define __OSLOG_ENUMERATOR_H__

#import <Foundation/Foundation.h>
#import <OSLog/Entry.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_OPTIONS(NSUInteger, OSLogEnumeratorOptions) {
    OSLogEnumeratorReverse = 0x01,
};

@interface OSLogEnumerator : NSEnumerator
@end

NS_ASSUME_NONNULL_END

#endif /* __OSLOG_ENUMERATOR_H__ */
