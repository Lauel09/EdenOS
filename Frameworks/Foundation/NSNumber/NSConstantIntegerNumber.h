/* ravynOS: host-clang constant-integer NSNumber subclass.
 * Layout must match clang's static emission: isa, _encoding at 8, _value at 16. */
#import <Foundation/NSNumber.h>

@interface NSConstantIntegerNumber : NSNumber {
    const char *_encoding;
    long long _value;
}
@end
