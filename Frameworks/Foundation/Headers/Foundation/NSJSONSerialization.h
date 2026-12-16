/* NSJSONSerialization -- minimal Apple-faithful JSON writer/reader.
 *
 * Public API mirrors <Foundation/NSJSONSerialization.h>.  The writer emits
 * compact JSON (no whitespace) for options == 0, matching Apple's default.
 */
#import <Foundation/NSObject.h>

@class NSData, NSString, NSError, NSInputStream, NSOutputStream;

typedef NSUInteger NSJSONWritingOptions;
enum {
    NSJSONWritingPrettyPrinted = (1UL << 0),
    NSJSONWritingSortedKeys = (1UL << 1),
    NSJSONWritingFragmentsAllowed = (1UL << 2),
    NSJSONWritingWithoutEscapingSlashes = (1UL << 3)
};

typedef NSUInteger NSJSONReadingOptions;
enum {
    NSJSONReadingMutableContainers = (1UL << 0),
    NSJSONReadingMutableLeaves = (1UL << 1),
    NSJSONReadingFragmentsAllowed = (1UL << 2),
    NSJSONReadingJSON5Allowed = (1UL << 3),
    NSJSONReadingTopLevelDictionaryAssumed = (1UL << 4),
    NSJSONReadingAllowFragments = NSJSONReadingFragmentsAllowed
};

@interface NSJSONSerialization : NSObject

+ (BOOL)isValidJSONObject:(id)obj;
+ (NSData *)dataWithJSONObject:(id)obj options:(NSJSONWritingOptions)opt
                         error:(NSError **)error;
+ (id)JSONObjectWithData:(NSData *)data options:(NSJSONReadingOptions)opt
                   error:(NSError **)error;
+ (id)JSONObjectWithStream:(NSInputStream *)stream options:(NSJSONReadingOptions)opt
                     error:(NSError **)error;
+ (NSInteger)writeJSONObject:(id)obj toStream:(NSOutputStream *)stream
                     options:(NSJSONWritingOptions)opt error:(NSError **)error;

@end
