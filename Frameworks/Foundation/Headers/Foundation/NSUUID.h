/* ravynOS NSUUID: API per macOS SDK Foundation/NSUUID.h (macOS 10.8+). */
#import <Foundation/NSObject.h>

@interface NSUUID : NSObject <NSCopying, NSSecureCoding>

+ (instancetype)UUID;
- (instancetype)init;
- (instancetype)initWithUUIDString:(NSString *)string;
- (instancetype)initWithUUIDBytes:(const unsigned char *)bytes;
- (void)getUUIDBytes:(unsigned char *)uuid;
- (NSComparisonResult)compare:(NSUUID *)otherUUID;
@property (readonly, copy) NSString *UUIDString;

@end
