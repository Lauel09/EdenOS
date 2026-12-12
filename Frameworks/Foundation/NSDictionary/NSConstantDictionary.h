/* ravynOS: host-clang constant-dictionary NSDictionary subclass.
 * Layout must match clang's static emission: isa, _options at 8, _count at 16,
 * _keys at 24, _objects at 32. */
#import <Foundation/NSDictionary.h>

@interface NSConstantDictionary : NSDictionary {
    NSUInteger _options;
    NSUInteger _count;
    id *_keys;
    id *_objects;
}
@end

@interface __NSDictionary0 : NSDictionary
@end

extern struct __NSDictionary0Struct { Class isa; } __NSDictionary0__struct;
extern id __NSDictionary0__;
