/* Clean-room NIBArchive keyed decoder (Docs/specs/nib-archive.md).
 * Presents the NSCoder keyed API over the four archive tables so AppKit's
 * existing -initWithCoder: implementations can decode modern compiled nibs. */
#import <Foundation/NSObject.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSGeometry.h>
#include "D1NibArchiveCore.h"

@class NSData, NSString, NSSet, NSArray, NSMutableDictionary, NSMutableArray;

@interface NSNibArchiveDecoder : NSCoder {
@private
    NSData *_data;
    D1Archive _archive;
    NSMutableDictionary *_cache;
    NSMutableArray *_stack;
    NSMutableArray *_archivedConstraints;
    id _delegate;
    BOOL _requiresSecureCoding;
}

+ (BOOL)isNibArchiveData:(NSData *)data;
- (id)initWithData:(NSData *)data;
- (BOOL)isValid;
- (void)dumpToStdout;
- (id)decodeRootObject;
- (id)delegate;
- (void)setDelegate:(id)delegate;
- (void)replaceObject:(id)oldObject withObject:(id)newObject;
- (NSArray *)archivedConstraints;

/* NSSecureCoding support */
- (BOOL)requiresSecureCoding;
- (void)setRequiresSecureCoding:(BOOL)flag;
- (id)decodeObjectOfClass:(Class)aClass forKey:(NSString *)key;
- (id)decodeObjectOfClasses:(NSSet *)classes forKey:(NSString *)key;

/* NSCoder keyed API */
- (BOOL)allowsKeyedCoding;
- (BOOL)containsValueForKey:(NSString *)key;
- (id)decodeObjectForKey:(NSString *)key;
- (int)decodeIntForKey:(NSString *)key;
- (int32_t)decodeInt32ForKey:(NSString *)key;
- (int64_t)decodeInt64ForKey:(NSString *)key;
- (NSInteger)decodeIntegerForKey:(NSString *)key;
- (BOOL)decodeBoolForKey:(NSString *)key;
- (float)decodeFloatForKey:(NSString *)key;
- (double)decodeDoubleForKey:(NSString *)key;
- (const uint8_t *)decodeBytesForKey:(NSString *)key returnedLength:(NSUInteger *)lengthp;
- (NSPoint)decodePointForKey:(NSString *)key;
- (NSSize)decodeSizeForKey:(NSString *)key;
- (NSRect)decodeRectForKey:(NSString *)key;

@end
