// SPDX-License-Identifier: MPL-2.0
// Exploratory host probe for Foundation helpers F19 implements.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <dlfcn.h>

extern NSDictionary *_NSDictionaryOfVariableBindings(NSString *keys, ...);
extern NSString *_NSFullMethodName(Class cls, SEL sel);

static NSString *(*pNSStringFromBOOL)(BOOL);
static void (*pNSRequestConcreteImplementation)(id, SEL, Class);

@protocol F19Proto
@end

@interface F19Base : NSObject
@end
@implementation F19Base
@end

int main(void) {
    @autoreleasepool {
        pNSStringFromBOOL = (NSString *(*)(BOOL))dlsym(RTLD_DEFAULT, "__NSStringFromBOOL");
        pNSRequestConcreteImplementation = (void (*)(id, SEL, Class))dlsym(RTLD_DEFAULT, "__NSRequestConcreteImplementation");
        printf("DLSYM bool=%d concrete=%d\n", pNSStringFromBOOL != NULL, pNSRequestConcreteImplementation != NULL);
        id v1 = @"one", v2 = [NSNumber numberWithInt:2];
        NSDictionary *d = _NSDictionaryOfVariableBindings(@"v1, v2", v1, v2, nil);
        printf("VARBIND count=%lu v1=%s v2=%s\n", (unsigned long)[d count],
            [[d objectForKey:@"v1"] description].UTF8String,
            [[d objectForKey:@"v2"] description].UTF8String);
        printf("BOOL yes=%s no=%s\n",
            pNSStringFromBOOL ? [pNSStringFromBOOL(YES) UTF8String] : "<missing>",
            pNSStringFromBOOL ? [pNSStringFromBOOL(NO) UTF8String] : "<missing>");
        printf("FULLNAME %s\n", [_NSFullMethodName([F19Base class], @selector(description)) UTF8String]);
        printf("PROTO from=%s back=%s nil=%s\n",
            [NSStringFromProtocol(@protocol(F19Proto)) UTF8String],
            [NSStringFromProtocol(NSProtocolFromString(@"F19Proto")) UTF8String],
            NSStringFromProtocol(nil) ? "nonnull" : "nil");
        printf("PROTOSTR known=%s unknown=%s nil=%s\n",
            NSProtocolFromString(@"F19Proto") ? "yes" : "no",
            NSProtocolFromString(@"NoSuchProtocol") ? "yes" : "no",
            NSProtocolFromString(nil) ? "yes" : "no");
        NSEdgeInsets e1 = NSEdgeInsetsMake(1, 2, 3, 4), e2 = NSEdgeInsetsMake(1, 2, 3, 4);
        NSEdgeInsets e3 = NSEdgeInsetsMake(1, 2, 3, 5);
        printf("EDGE eq=%d ne=%d nan=%d\n", NSEdgeInsetsEqual(e1, e2), NSEdgeInsetsEqual(e1, e3),
            NSEdgeInsetsEqual(NSEdgeInsetsMake(NAN, 0, 0, 0), NSEdgeInsetsMake(NAN, 0, 0, 0)));
        @try {
            if (pNSRequestConcreteImplementation) {
                pNSRequestConcreteImplementation([[F19Base alloc] init], @selector(description), [F19Base class]);
                printf("CONCRETE no-raise\n");
            } else {
                printf("CONCRETE <missing>\n");
            }
        } @catch (NSException *e) {
            printf("CONCRETE name=%s reason-has-class=%d\n", [[e name] UTF8String],
                [[e reason] rangeOfString:@"F19Base"].location != NSNotFound);
        }
    }
    printf("F19-FND-DONE\n");
    return 0;
}
