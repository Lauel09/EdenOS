/* Shared helpers for the diff-cf probes.
 *
 * canonClass() collapses Apple's private implementation class names to the
 * public class they implement.  The host and ravynOS pick different private
 * classes for the same public value (compiler-lowered constant objects on
 * the host vs. factory-created instances here); private class names are not
 * API and change between OS releases, so the probes compare public identity
 * and behavior instead.
 */
#import <Foundation/Foundation.h>
#import <objc/runtime.h>

static inline const char *canonClass(id object) {
    if ([object isKindOfClass:[NSNumber class]])
        return "NSNumber";
    if ([object isKindOfClass:[NSArray class]])
        return [object isKindOfClass:[NSMutableArray class]] ? "NSMutableArray" : "NSArray";
    if ([object isKindOfClass:[NSDictionary class]])
        return [object isKindOfClass:[NSMutableDictionary class]] ? "NSMutableDictionary" : "NSDictionary";
    if ([object isKindOfClass:[NSString class]])
        return "NSString";
    if ([object isKindOfClass:[NSUUID class]])
        return "NSUUID";
    if ([object isKindOfClass:[NSOrderedSet class]])
        return [object isKindOfClass:[NSMutableOrderedSet class]] ? "NSMutableOrderedSet" : "NSOrderedSet";
    if ([object isKindOfClass:[NSData class]])
        return "NSData";
    if ([object isKindOfClass:[NSDate class]])
        return "NSDate";
    return object_getClassName(object);
}

static inline void printUTF8Hex(const char *string) {
    if (string == NULL) {
        printf("(null)");
        return;
    }
    for (const unsigned char *p = (const unsigned char *)string; *p; p++)
        printf("%02x", *p);
}
