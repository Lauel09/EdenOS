// SPDX-License-Identifier: MPL-2.0
/*
 * APP-SUBLIME-TEXT-9 host-first differential parity test:
 * NSObject methodSignatureForSelector:, +methodSignatureForSelector:,
 * +instanceMethodSignatureForSelector:, doesNotRecognizeSelector:, and
 * [super methodSignatureForSelector:] forwarding subclass delegation.
 *
 * On macOS, methodSignatureForSelector: and instanceMethodSignatureForSelector:
 * return nil (never throw) for unknown or NULL selectors, while
 * doesNotRecognizeSelector: raises a catchable NSInvalidArgumentException.
 *
 * Emits deterministic CHECK <key>: <val> lines for diff-oracle.sh.
 */
#import <Foundation/Foundation.h>
#import <stdio.h>
#import <string.h>

@protocol Sublime9DelegatedProto <NSObject>
@optional
- (NSInteger)computeSumA:(NSInteger)a b:(NSInteger)b;
- (void)nonExistentInstanceSelectorAppSublime9:(id)arg;
+ (void)nonExistentClassSelectorAppSublime9;
@end

@interface Sublime9Delegate : NSObject <Sublime9DelegatedProto>
@end

@implementation Sublime9Delegate
- (NSInteger)computeSumA:(NSInteger)a b:(NSInteger)b {
    return a + b;
}
@end

@interface Sublime9Forwarder : NSObject <Sublime9DelegatedProto> {
    id _delegate;
}
- (instancetype)initWithDelegate:(id)delegate;
- (NSInteger)ownMethod;
@end

@implementation Sublime9Forwarder
- (instancetype)initWithDelegate:(id)delegate {
    self = [super init];
    if (self != nil) {
        _delegate = [delegate retain];
    }
    return self;
}

- (void)dealloc {
    [_delegate release];
    [super dealloc];
}

- (NSInteger)ownMethod {
    return 77;
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)aSelector {
    NSMethodSignature *sig = [super methodSignatureForSelector:aSelector];
    if (sig != nil) {
        return sig;
    }
    return [_delegate methodSignatureForSelector:aSelector];
}

- (void)forwardInvocation:(NSInvocation *)anInvocation {
    if ([_delegate respondsToSelector:[anInvocation selector]]) {
        [anInvocation invokeWithTarget:_delegate];
        return;
    }
    [super forwardInvocation:anInvocation];
}
@end

@interface Sublime9CustomDNR : NSObject <Sublime9DelegatedProto>
@property (nonatomic, assign) NSInteger dnrCount;
@end

@implementation Sublime9CustomDNR
- (void)doesNotRecognizeSelector:(SEL)aSelector {
    self.dnrCount += 1;
    [super doesNotRecognizeSelector:aSelector];
}
@end

static int check_cond(const char *key, int cond, int *fails) {
    if (!cond) {
        (*fails)++;
    }
    printf("CHECK %s: %s\n", key, cond ? "PASS" : "FAIL");
    return cond;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int fails = 0;

    NSObject *obj = [[NSObject alloc] init];

    /* 1. Instance methodSignatureForSelector: on known selector */
    {
        NSMethodSignature *sig = [obj methodSignatureForSelector:@selector(description)];
        int ok = (sig != nil && [sig numberOfArguments] == 2 && [sig methodReturnType] != NULL &&
                  [sig methodReturnType][0] == '@');
        check_cond("inst_sig_known", ok, &fails);
    }

    /* 2. Instance methodSignatureForSelector: on unknown selector returns nil, does not throw */
    {
        int threw = 0;
        NSMethodSignature *sig = nil;
        @try {
            sig =
                [obj methodSignatureForSelector:@selector(nonExistentInstanceSelectorAppSublime9:)];
        } @catch (NSException *ex) {
            (void)ex;
            threw = 1;
        }
        check_cond("inst_sig_unknown_nil_nothrow", (!threw && sig == nil), &fails);
    }

    /* 3. Instance methodSignatureForSelector:NULL returns nil, does not throw */
    {
        int threw = 0;
        NSMethodSignature *sig = nil;
        @try {
            sig = [obj methodSignatureForSelector:(SEL)NULL];
        } @catch (NSException *ex) {
            (void)ex;
            threw = 1;
        }
        check_cond("inst_sig_null_nil_nothrow", (!threw && sig == nil), &fails);
    }

    /* 4. Class +methodSignatureForSelector: on known class & root instance selectors */
    {
        NSMethodSignature *allocSig = [NSObject methodSignatureForSelector:@selector(alloc)];
        NSMethodSignature *descSig = [NSObject methodSignatureForSelector:@selector(description)];
        int ok = (allocSig != nil && [allocSig numberOfArguments] == 2 && descSig != nil &&
                  [descSig numberOfArguments] == 2);
        check_cond("class_sig_known", ok, &fails);
    }

    /* 5. Class +methodSignatureForSelector: on unknown selector returns nil, does not throw */
    {
        int threw = 0;
        NSMethodSignature *sig = nil;
        @try {
            sig = [NSObject
                methodSignatureForSelector:@selector(nonExistentClassSelectorAppSublime9)];
        } @catch (NSException *ex) {
            (void)ex;
            threw = 1;
        }
        check_cond("class_sig_unknown_nil_nothrow", (!threw && sig == nil), &fails);
    }

    /* 6. Class +methodSignatureForSelector:NULL returns nil, does not throw */
    {
        int threw = 0;
        NSMethodSignature *sig = nil;
        @try {
            sig = [NSObject methodSignatureForSelector:(SEL)NULL];
        } @catch (NSException *ex) {
            (void)ex;
            threw = 1;
        }
        check_cond("class_sig_null_nil_nothrow", (!threw && sig == nil), &fails);
    }

    /* 7. Class +instanceMethodSignatureForSelector: on known selector */
    {
        NSMethodSignature *sig = [NSObject instanceMethodSignatureForSelector:@selector(isEqual:)];
        int ok = (sig != nil && [sig numberOfArguments] == 3);
        check_cond("inst_class_sig_known", ok, &fails);
    }

    /* 8. Class +instanceMethodSignatureForSelector: on unknown selector returns nil */
    {
        int threw = 0;
        NSMethodSignature *sig = nil;
        SEL unknownSel = @selector(nonExistentInstanceSelectorAppSublime9:);
        @try {
            sig = [NSObject instanceMethodSignatureForSelector:unknownSel];
        } @catch (NSException *ex) {
            (void)ex;
            threw = 1;
        }
        check_cond("inst_class_sig_unknown_nil_nothrow", (!threw && sig == nil), &fails);
    }

    /* 9. Class +instanceMethodSignatureForSelector:NULL returns nil */
    {
        int threw = 0;
        NSMethodSignature *sig = nil;
        @try {
            sig = [NSObject instanceMethodSignatureForSelector:(SEL)NULL];
        } @catch (NSException *ex) {
            (void)ex;
            threw = 1;
        }
        check_cond("inst_class_sig_null_nil_nothrow", (!threw && sig == nil), &fails);
    }

    /* 10. Forwarding subclass calling [super methodSignatureForSelector:] */
    {
        Sublime9Delegate *del = [[Sublime9Delegate alloc] init];
        Sublime9Forwarder *fwd = [[Sublime9Forwarder alloc] initWithDelegate:del];
        int threw = 0;
        NSInteger ownVal = 0;
        NSInteger sumVal = 0;
        NSMethodSignature *missingSig = nil;
        @try {
            ownVal = [fwd ownMethod];
            sumVal = [fwd computeSumA:19 b:23];
            missingSig = [fwd methodSignatureForSelector:NSSelectorFromString(
                                                             @"trulyUnknownSelectorAppSublime9:")];
        } @catch (NSException *ex) {
            (void)ex;
            threw = 1;
        }
        int ok = (!threw && ownVal == 77 && sumVal == 42 && missingSig == nil);
        check_cond("super_sig_forwarding_delegate", ok, &fails);
        [fwd release];
        [del release];
    }

    /* 10b. Optional protocol method signature lookup on class adopting protocol */
    {
        Sublime9Delegate *del = [[Sublime9Delegate alloc] init];
        NSMethodSignature *optSig =
            [del methodSignatureForSelector:@selector(nonExistentInstanceSelectorAppSublime9:)];
        NSMethodSignature *clsOptSig = [Sublime9Delegate
            instanceMethodSignatureForSelector:@selector(nonExistentInstanceSelectorAppSublime9:)];
        int ok = (optSig != nil && [optSig numberOfArguments] == 3 && clsOptSig != nil &&
                  [clsOptSig numberOfArguments] == 3);
        check_cond("protocol_optional_method_sig", ok, &fails);
        [del release];
    }

    /* 11. Direct -doesNotRecognizeSelector: raises catchable NSInvalidArgumentException */
    {
        int caught = 0;
        @try {
            [obj doesNotRecognizeSelector:@selector(nonExistentInstanceSelectorAppSublime9:)];
        } @catch (NSException *ex) {
            if ([[ex name] isEqualToString:NSInvalidArgumentException] &&
                [[ex reason] length] > 0) {
                caught = 1;
            }
        }
        check_cond("inst_dnr_throws_invalid_arg", caught, &fails);
    }

    /* 12. Direct +doesNotRecognizeSelector: raises catchable NSInvalidArgumentException */
    {
        int caught = 0;
        @try {
            [NSObject doesNotRecognizeSelector:@selector(nonExistentClassSelectorAppSublime9)];
        } @catch (NSException *ex) {
            if ([[ex name] isEqualToString:NSInvalidArgumentException] &&
                [[ex reason] length] > 0) {
                caught = 1;
            }
        }
        check_cond("class_dnr_throws_invalid_arg", caught, &fails);
    }

    /* 13. Unrecognized message send reaches custom -doesNotRecognizeSelector: and throws */
    {
        Sublime9CustomDNR *dnrObj = [[Sublime9CustomDNR alloc] init];
        int caught = 0;
        @try {
            [dnrObj nonExistentInstanceSelectorAppSublime9:nil];
        } @catch (NSException *ex) {
            if ([[ex name] isEqualToString:NSInvalidArgumentException]) {
                caught = 1;
            }
        }
        check_cond("unrecognized_send_calls_dnr", (caught && dnrObj.dnrCount == 1), &fails);
        [dnrObj release];
    }

    /* 14. Unrecognized class message send throws catchable NSInvalidArgumentException */
    {
        int caught = 0;
        @try {
            [(id)[Sublime9Delegate class] nonExistentClassSelectorAppSublime9];
        } @catch (NSException *ex) {
            if ([[ex name] isEqualToString:NSInvalidArgumentException]) {
                caught = 1;
            }
        }
        check_cond("unrecognized_class_send_throws", caught, &fails);
    }

    printf("FAILS=%d\n", fails);
    printf("APP-SUBLIME-TEXT-9-PROBE-DONE\n");

    [obj release];
    [pool drain];
    return fails ? 1 : 0;
}
