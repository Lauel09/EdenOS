/* NSJSONSerialization -- minimal Apple-faithful JSON writer/reader.
 *
 * Public API mirrors <Foundation/NSJSONSerialization.h>.  The writer emits
 * compact JSON (no whitespace) for options == 0, matching Apple's default.
 */
#import <Foundation/NSObject.h>

@class NSData, NSString, NSError;

typedef NSUInteger NSJSONWritingOptions;
enum {
    NSJSONWritingPrettyPrinted = (1UL << 0)
};

typedef NSUInteger NSJSONReadingOptions;
enum {
    NSJSONReadingMutableContainers = (1UL << 0),
    NSJSONReadingMutableLeaves = (1UL << 1),
    NSJSONReadingAllowFragments = (1UL << 2)
};

@interface NSJSONSerialization : NSObject

+ (BOOL)isValidJSONObject:(id)obj;
+ (NSData *)dataWithJSONObject:(id)obj options:(NSJSONWritingOptions)opt
                         error:(NSError **)error;
+ (id)JSONObjectWithData:(NSData *)data options:(NSJSONReadingOptions)opt
                   error:(NSError **)error;

@end
