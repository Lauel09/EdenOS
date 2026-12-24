#import <Foundation/NSObject.h>

@class CIImage, NSDictionary, NSMutableDictionary, NSString;

@interface CIFilter : NSObject {
    NSMutableDictionary *_keyValues;
}

+ (CIFilter *)filterWithName:(NSString *)name;
+ (CIFilter *)filterWithName:(NSString *)name withInputParameters:(NSDictionary *)params;

- (NSString *)name;
- (CIImage *)outputImage;
- (void)setDefaults;

- (id)valueForKey:(NSString *)key;
- (void)setValue:(id)value forKey:(NSString *)key;

@end
