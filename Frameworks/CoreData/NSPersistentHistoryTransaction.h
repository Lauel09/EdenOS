/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSString.h>

@class NSPersistentHistoryToken, NSPersistentHistoryChange, NSEntityDescription, NSFetchRequest, NSManagedObjectContext, NSNotification;

@interface NSPersistentHistoryTransaction : NSObject <NSCopying> {
    NSDate *_timestamp;
    NSArray *_changes;
    int64_t _transactionNumber;
    NSString *_storeID;
    NSString *_bundleID;
    NSString *_processID;
    NSString *_contextName;
    NSString *_author;
    NSPersistentHistoryToken *_token;
}
+ (NSEntityDescription *)entityDescriptionWithContext:(NSManagedObjectContext *)context;
+ (NSEntityDescription *)entityDescription;
+ (NSFetchRequest *)fetchRequest;
- (NSDate *)timestamp;
- (NSArray *)changes;
- (int64_t)transactionNumber;
- (NSString *)storeID;
- (NSString *)bundleID;
- (NSString *)processID;
- (NSString *)contextName;
- (NSString *)author;
- (NSPersistentHistoryToken *)token;
- (NSNotification *)objectIDNotification;
@end
