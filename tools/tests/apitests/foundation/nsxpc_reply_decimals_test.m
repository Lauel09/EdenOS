// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// API test for NSXPCConnection reply blocks with 1..6 mixed object/decimal arguments (#332).

#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *name) {
    if (cond) {
        g_pass++;
    } else {
        fprintf(stderr, "FAIL: %s\n", name);
        g_fail++;
    }
}

static int dbl_eq(double a, double b) {
    return fabs(a - b) < 1e-9;
}

@protocol DecimalReplyProto
- (void)reply1Double:(void (^)(double))reply;
- (void)reply3DDN:(void (^)(double, double, NSString *))reply;
- (void)reply3DND:(void (^)(double, NSString *, double))reply;
- (void)reply3NDD:(void (^)(NSString *, double, double))reply;
- (void)reply4Mix:(void (^)(NSString *, double, NSInteger, double))reply;
- (void)reply4AllD:(void (^)(double, double, double, double))reply;
- (void)reply5Mix:(void (^)(NSString *, double, NSString *, double, double))reply;
- (void)reply6Mix:(void (^)(NSString *, double, NSInteger, double, NSString *, double))reply;
- (void)reply6AllD:(void (^)(double, double, double, double, double, double))reply;
- (void)reply4FloatDouble:(void (^)(NSString *, float, double, float))reply;
@end

@interface DecimalReplyService : NSObject <DecimalReplyProto, NSXPCListenerDelegate>
@end

@implementation DecimalReplyService
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)conn {
    (void)listener;
    conn.exportedInterface = [NSXPCInterface interfaceWithProtocol:@protocol(DecimalReplyProto)];
    conn.exportedObject = self;
    [conn resume];
    return YES;
}
- (void)reply1Double:(void (^)(double))reply {
    reply(3.1415926535);
}
- (void)reply3DDN:(void (^)(double, double, NSString *))reply {
    reply(1.25, -2.5, @"three");
}
- (void)reply3DND:(void (^)(double, NSString *, double))reply {
    reply(4.5, @"mid", 9.75);
}
- (void)reply3NDD:(void (^)(NSString *, double, double))reply {
    reply(@"head", -0.125, 100.5);
}
- (void)reply4Mix:(void (^)(NSString *, double, NSInteger, double))reply {
    reply(@"four", 2.71828, 42, -99.25);
}
- (void)reply4AllD:(void (^)(double, double, double, double))reply {
    reply(1.1, 2.2, 3.3, 4.4);
}
- (void)reply5Mix:(void (^)(NSString *, double, NSString *, double, double))reply {
    reply(@"a", 10.5, @"b", 20.25, 30.125);
}
- (void)reply6Mix:(void (^)(NSString *, double, NSInteger, double, NSString *, double))reply {
    reply(@"s0", 1.5, 77, -2.25, @"s4", 8.875);
}
- (void)reply6AllD:(void (^)(double, double, double, double, double, double))reply {
    reply(0.5, 1.5, 2.5, 3.5, 4.5, 5.5);
}
- (void)reply4FloatDouble:(void (^)(NSString *, float, double, float))reply {
    reply(@"flt", 1.5f, 2.25, -3.75f);
}
@end

int main(void) {
    @autoreleasepool {
        NSXPCListener *listener = [NSXPCListener anonymousListener];
        DecimalReplyService *svc = [[DecimalReplyService alloc] init];
        listener.delegate = svc;
        [listener resume];

        NSXPCConnection *conn =
            [[NSXPCConnection alloc] initWithListenerEndpoint:listener.endpoint];
        conn.remoteObjectInterface =
            [NSXPCInterface interfaceWithProtocol:@protocol(DecimalReplyProto)];
        [conn resume];

        id<DecimalReplyProto> proxy =
            [conn synchronousRemoteObjectProxyWithErrorHandler:^(NSError *e) {
                fprintf(stderr, "XPC error: %s\n", [[e description] UTF8String]);
            }];

        [proxy reply1Double:^(double a) {
            check(dbl_eq(a, 3.1415926535), "1 double");
        }];
        [proxy reply3DDN:^(double a, double b, NSString *c) {
            check(dbl_eq(a, 1.25) && dbl_eq(b, -2.5) && [c isEqualToString:@"three"], "3 (D,D,N)");
        }];
        [proxy reply3DND:^(double a, NSString *b, double c) {
            check(dbl_eq(a, 4.5) && [b isEqualToString:@"mid"] && dbl_eq(c, 9.75), "3 (D,N,D)");
        }];
        [proxy reply3NDD:^(NSString *a, double b, double c) {
            check([a isEqualToString:@"head"] && dbl_eq(b, -0.125) && dbl_eq(c, 100.5),
                  "3 (N,D,D)");
        }];
        [proxy reply4Mix:^(NSString *a, double b, NSInteger c, double d) {
            check([a isEqualToString:@"four"] && dbl_eq(b, 2.71828) && c == 42 && dbl_eq(d, -99.25),
                  "4 (N,D,I,D)");
        }];
        [proxy reply4AllD:^(double a, double b, double c, double d) {
            check(dbl_eq(a, 1.1) && dbl_eq(b, 2.2) && dbl_eq(c, 3.3) && dbl_eq(d, 4.4),
                  "4 (D,D,D,D)");
        }];
        [proxy reply5Mix:^(NSString *a, double b, NSString *c, double d, double e) {
            check([a isEqualToString:@"a"] && dbl_eq(b, 10.5) && [c isEqualToString:@"b"] &&
                      dbl_eq(d, 20.25) && dbl_eq(e, 30.125),
                  "5 (N,D,N,D,D)");
        }];
        [proxy reply6Mix:^(NSString *a, double b, NSInteger c, double d, NSString *e, double f) {
            check([a isEqualToString:@"s0"] && dbl_eq(b, 1.5) && c == 77 && dbl_eq(d, -2.25) &&
                      [e isEqualToString:@"s4"] && dbl_eq(f, 8.875),
                  "6 (N,D,I,D,N,D)");
        }];
        [proxy reply6AllD:^(double a, double b, double c, double d, double e, double f) {
            check(dbl_eq(a, 0.5) && dbl_eq(b, 1.5) && dbl_eq(c, 2.5) && dbl_eq(d, 3.5) &&
                      dbl_eq(e, 4.5) && dbl_eq(f, 5.5),
                  "6 (D,D,D,D,D,D)");
        }];
        [proxy reply4FloatDouble:^(NSString *a, float b, double c, float d) {
            check([a isEqualToString:@"flt"] && fabsf(b - 1.5f) < 1e-6f && dbl_eq(c, 2.25) &&
                      fabsf(d - (-3.75f)) < 1e-6f,
                  "4 (N,f,d,f)");
        }];

        [conn invalidate];
        [listener invalidate];
    }
    printf("PASS=%d FAILS=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
