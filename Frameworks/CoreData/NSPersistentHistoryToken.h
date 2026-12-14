/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <Foundation/NSDictionary.h>

@interface NSPersistentHistoryToken : NSObject <NSCopying, NSSecureCoding> {
    NSDictionary *_numbers;
}
@end
