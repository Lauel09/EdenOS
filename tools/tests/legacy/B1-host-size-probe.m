// B1: host ground-truth probe for NSObject instance size and non-fragile ivar
// offsets.  Built with Apple clang + host SDK, run on the host Mac.
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>

@interface D : NSObject
@property (nonatomic, strong) id w;
@end
@implementation D
@end

int main(void) {
    printf("HOST-NSObject-size=%zu\n", class_getInstanceSize([NSObject class]));
    printf("HOST-D-size=%zu\n", class_getInstanceSize([D class]));
    Ivar iv = class_getInstanceVariable([D class], "_w");
    printf("HOST-D-_w-offset=%td\n", ivar_getOffset(iv));
    return 0;
}
