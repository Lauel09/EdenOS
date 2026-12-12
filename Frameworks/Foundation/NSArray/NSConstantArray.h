/* ravynOS: host-clang constant-array NSArray subclass.
 * Layout must match clang's static emission: isa, _count at 8, _objects at 16. */
#import <Foundation/NSArray.h>

@interface NSConstantArray : NSArray {
    NSUInteger _count;
    id *_objects;
}
@end

@interface __NSArray0 : NSArray
@end

extern struct __NSArray0Struct { Class isa; } __NSArray0__struct;
extern id __NSArray0__;
