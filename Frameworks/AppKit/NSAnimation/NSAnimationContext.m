/* Copyright (c) 2007 Christopher J. W. Lloyd
 * Copyright (c) 2026 EdenOS Contributors
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import "NSAnimationContext.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSString.h>
#import <Foundation/NSThread.h>
#import <QuartzCore/CABasicAnimation.h>
#import <QuartzCore/CAMediaTimingFunction.h>
#import <objc/runtime.h>

static NSString *const kEdenAnimationContextThreadKey = @"_EdenNSAnimationContextThreadState";
static const NSTimeInterval kEdenDefaultAnimationDuration = 0.25;

@interface _EdenAnimationGroupFrame : NSObject {
@public
    NSTimeInterval _duration;
    CAMediaTimingFunction *_timingFunction;
    BOOL _allowsImplicitAnimation;
    void (^_completionHandler)(void);
    BOOL _completionHandlerSet;
}
@end

@implementation _EdenAnimationGroupFrame

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _duration = kEdenDefaultAnimationDuration;
        _timingFunction = nil;
        _allowsImplicitAnimation = NO;
        _completionHandler = nil;
        _completionHandlerSet = NO;
    }
    return self;
}

- (instancetype)initInheritingFrom:(_EdenAnimationGroupFrame *)parent {
    self = [super init];
    if (self != nil) {
        if (parent != nil) {
            _duration = parent->_duration;
            _timingFunction = [parent->_timingFunction retain];
            _allowsImplicitAnimation = parent->_allowsImplicitAnimation;
            _completionHandler = [parent->_completionHandler retain];
        } else {
            _duration = kEdenDefaultAnimationDuration;
            _timingFunction = nil;
            _allowsImplicitAnimation = NO;
            _completionHandler = nil;
        }
        _completionHandlerSet = NO;
    }
    return self;
}

- (void)dealloc {
    [_timingFunction release];
    [_completionHandler release];
    [super dealloc];
}

@end

@interface _EdenAnimationCompletionTrampoline : NSObject {
    void (^_handler)(void);
    _EdenAnimationGroupFrame *_rootFrame;
    void (^_expectedRootHandler)(void);
}
+ (void)scheduleHandler:(void (^)(void))handler;
+ (void)scheduleHandler:(void (^)(void))handler
      clearingRootFrame:(_EdenAnimationGroupFrame *)rootFrame;
@end

@implementation _EdenAnimationCompletionTrampoline

- (instancetype)initWithHandler:(void (^)(void))handler
                      rootFrame:(_EdenAnimationGroupFrame *)rootFrame {
    self = [super init];
    if (self != nil) {
        _handler = [handler copy];
        _rootFrame = [rootFrame retain];
        if (rootFrame != nil) {
            _expectedRootHandler = [rootFrame->_completionHandler retain];
        }
    }
    return self;
}

- (void)dealloc {
    [_handler release];
    [_rootFrame release];
    [_expectedRootHandler release];
    [super dealloc];
}

- (void)_fire:(id)unused {
    (void)unused;
    if (_rootFrame != nil &&
        _rootFrame->_completionHandler == _expectedRootHandler) {
        [_rootFrame->_completionHandler release];
        _rootFrame->_completionHandler = nil;
        _rootFrame->_completionHandlerSet = NO;
    }
    if (_handler != nil) {
        void (^h)(void) = [_handler retain];
        [_handler release];
        _handler = nil;
        h();
        [h release];
    }
}

+ (void)scheduleHandler:(void (^)(void))handler {
    [self scheduleHandler:handler clearingRootFrame:nil];
}

+ (void)scheduleHandler:(void (^)(void))handler
      clearingRootFrame:(_EdenAnimationGroupFrame *)rootFrame {
    if (handler == nil) {
        return;
    }
    _EdenAnimationCompletionTrampoline *t =
        [[[self alloc] initWithHandler:handler rootFrame:rootFrame] autorelease];
    [t performSelector:@selector(_fire:) withObject:nil afterDelay:0.0];
}

@end

@interface _EdenAnimationThreadState : NSObject {
@public
    NSAnimationContext *_facade;
    _EdenAnimationGroupFrame *_rootFrame;
    NSMutableArray *_stack;
    BOOL _active;
}
+ (_EdenAnimationThreadState *)currentThreadState;
- (_EdenAnimationGroupFrame *)activeFrame;
@end

@implementation _EdenAnimationThreadState

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _facade = [[NSAnimationContext alloc] init];
        _rootFrame = [[_EdenAnimationGroupFrame alloc] init];
        _stack = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_stack release];
    [_rootFrame release];
    [_facade release];
    [super dealloc];
}

+ (_EdenAnimationThreadState *)currentThreadState {
    NSMutableDictionary *dict = [[NSThread currentThread] threadDictionary];
    _EdenAnimationThreadState *state = [dict objectForKey:kEdenAnimationContextThreadKey];
    if (state == nil) {
        state = [[_EdenAnimationThreadState alloc] init];
        [dict setObject:state forKey:kEdenAnimationContextThreadKey];
        [state release];
    }
    return state;
}

- (_EdenAnimationGroupFrame *)activeFrame {
    if ([_stack count] > 0) {
        return [_stack lastObject];
    }
    return _rootFrame;
}

@end

@implementation NSAnimationContext

+ (void)beginGrouping {
    _EdenAnimationThreadState *state = [_EdenAnimationThreadState currentThreadState];
    _EdenAnimationGroupFrame *parent = [state activeFrame];
    _EdenAnimationGroupFrame *frame =
        [[_EdenAnimationGroupFrame alloc] initInheritingFrom:parent];
    [state->_stack addObject:frame];
    [frame release];
}

+ (void)endGrouping {
    _EdenAnimationThreadState *state = [_EdenAnimationThreadState currentThreadState];
    if ([state->_stack count] == 0) {
        _EdenAnimationGroupFrame *root = state->_rootFrame;
        root->_duration = kEdenDefaultAnimationDuration;
        [root->_timingFunction release];
        root->_timingFunction = nil;
        root->_allowsImplicitAnimation = NO;
        [root->_completionHandler release];
        root->_completionHandler = nil;
        root->_completionHandlerSet = NO;
        return;
    }
    _EdenAnimationGroupFrame *frame = [[state->_stack lastObject] retain];
    [state->_stack removeLastObject];
    void (^frameHandler)(void) =
        frame->_completionHandlerSet ? frame->_completionHandler : nil;
    void (^handler)(void) = [frameHandler copy];
    [frame release];
    BOOL becameEmpty = ([state->_stack count] == 0);
    _EdenAnimationGroupFrame *root = state->_rootFrame;
    BOOL rootHas = root->_completionHandlerSet &&
                   root->_completionHandler != nil;
    BOOL rootSame = becameEmpty && frameHandler != nil && rootHas &&
                    root->_completionHandler == frameHandler;
    void (^rootHandler)(void) = nil;
    if (becameEmpty && rootHas && !rootSame) {
        rootHandler = [root->_completionHandler copy];
    }
    if (handler != nil) {
        [_EdenAnimationCompletionTrampoline
            scheduleHandler:handler
          clearingRootFrame:(rootSame ? root : nil)];
        [handler release];
    }
    if (rootHandler != nil) {
        [_EdenAnimationCompletionTrampoline scheduleHandler:rootHandler
                                          clearingRootFrame:root];
        [rootHandler release];
    }
}

+ (NSAnimationContext *)currentContext {
    return [_EdenAnimationThreadState currentThreadState]->_facade;
}

+ (void)activate {
    [_EdenAnimationThreadState currentThreadState]->_active = YES;
}

+ (void)flush {
    [_EdenAnimationThreadState currentThreadState]->_active = NO;
}

- (BOOL)isActive {
    _EdenAnimationThreadState *state = [_EdenAnimationThreadState currentThreadState];
    return state->_active || [state->_stack count] > 0;
}

+ (void)runAnimationGroup:(void (^)(NSAnimationContext *context))changes
        completionHandler:(void (^)(void))completionHandler {
    [_EdenAnimationThreadState currentThreadState]->_active = YES;
    [[self currentContext] setCompletionHandler:completionHandler];
    [self beginGrouping];
    @try {
        NSAnimationContext *ctx = [self currentContext];
        if (changes != nil) {
            changes(ctx);
        }
    } @finally {
        [self endGrouping];
    }
}

+ (void)runAnimationGroup:(void (^)(NSAnimationContext *context))changes {
    [self runAnimationGroup:changes completionHandler:nil];
}

- (void)setDuration:(NSTimeInterval)duration {
    _EdenAnimationGroupFrame *frame =
        [[_EdenAnimationThreadState currentThreadState] activeFrame];
    frame->_duration = duration;
}

- (NSTimeInterval)duration {
    return [[_EdenAnimationThreadState currentThreadState] activeFrame]->_duration;
}

- (void)setTimingFunction:(CAMediaTimingFunction *)timingFunction {
    _EdenAnimationGroupFrame *frame =
        [[_EdenAnimationThreadState currentThreadState] activeFrame];
    if (frame->_timingFunction != timingFunction) {
        [frame->_timingFunction release];
        frame->_timingFunction = [timingFunction retain];
    }
}

- (CAMediaTimingFunction *)timingFunction {
    return [[_EdenAnimationThreadState currentThreadState] activeFrame]->_timingFunction;
}

- (void)setCompletionHandler:(void (^)(void))completionHandler {
    _EdenAnimationGroupFrame *frame =
        [[_EdenAnimationThreadState currentThreadState] activeFrame];
    void (^copied)(void) = [completionHandler copy];
    [frame->_completionHandler release];
    frame->_completionHandler = copied;
    frame->_completionHandlerSet = YES;
}

- (void (^)(void))completionHandler {
    return [[_EdenAnimationThreadState currentThreadState] activeFrame]->_completionHandler;
}

- (void)setAllowsImplicitAnimation:(BOOL)flag {
    _EdenAnimationGroupFrame *frame =
        [[_EdenAnimationThreadState currentThreadState] activeFrame];
    frame->_allowsImplicitAnimation = flag ? YES : NO;
}

- (BOOL)allowsImplicitAnimation {
    return [[_EdenAnimationThreadState currentThreadState] activeFrame]->_allowsImplicitAnimation;
}

@end

/* ---- NSWindow NSAnimatablePropertyContainer ---- */

static char kEdenWindowAnimatorProxyKey;
static char kEdenWindowAnimationsKey;

@interface _EdenWindowAnimatorProxy : NSObject {
    NSWindow *_target; /* unretained; lifetime owned by NSWindow via associated object */
}
- (instancetype)initWithTarget:(NSWindow *)target;
@end

@implementation _EdenWindowAnimatorProxy

- (instancetype)initWithTarget:(NSWindow *)target {
    self = [super init];
    if (self != nil) {
        _target = target;
    }
    return self;
}

- (id)forwardingTargetForSelector:(SEL)aSelector {
    (void)aSelector;
    return _target;
}

- (BOOL)respondsToSelector:(SEL)aSelector {
    return [super respondsToSelector:aSelector] || [_target respondsToSelector:aSelector];
}

- (BOOL)isKindOfClass:(Class)aClass {
    return [super isKindOfClass:aClass] || [_target isKindOfClass:aClass];
}

- (NSMethodSignature *)methodSignatureForSelector:(SEL)aSelector {
    NSMethodSignature *sig = [super methodSignatureForSelector:aSelector];
    if (sig != nil) {
        return sig;
    }
    return [_target methodSignatureForSelector:aSelector];
}

- (void)forwardInvocation:(NSInvocation *)anInvocation {
    if (_target != nil && [_target respondsToSelector:[anInvocation selector]]) {
        [anInvocation invokeWithTarget:_target];
    } else {
        [super forwardInvocation:anInvocation];
    }
}

@end

@implementation NSWindow (NSAnimatablePropertyContainer)

+ (id)defaultAnimationForKey:(NSString *)key {
    if (key == nil) {
        return nil;
    }
    if ([key isEqualToString:@"alphaValue"] ||
        [key isEqualToString:@"frame"] ||
        [key isEqualToString:@"frameOrigin"] ||
        [key isEqualToString:@"frameSize"] ||
        [key isEqualToString:@"backgroundColor"] ||
        [key isEqualToString:@"contentSize"] ||
        [key isEqualToString:@"alpha"] ||
        [key isEqualToString:NSAnimationTriggerOrderIn] ||
        [key isEqualToString:NSAnimationTriggerOrderOut]) {
        return [CABasicAnimation animation];
    }
    return nil;
}

- (id)animator {
    _EdenWindowAnimatorProxy *proxy =
        objc_getAssociatedObject(self, &kEdenWindowAnimatorProxyKey);
    if (proxy == nil) {
        proxy = [[_EdenWindowAnimatorProxy alloc] initWithTarget:self];
        objc_setAssociatedObject(self, &kEdenWindowAnimatorProxyKey, proxy,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [proxy release];
    }
    return proxy;
}

- (NSDictionary *)animations {
    NSDictionary *dict = objc_getAssociatedObject(self, &kEdenWindowAnimationsKey);
    if (dict != nil) {
        return dict;
    }
    return [NSDictionary dictionary];
}

- (void)setAnimations:(NSDictionary *)dictionary {
    objc_setAssociatedObject(self, &kEdenWindowAnimationsKey, dictionary,
                             OBJC_ASSOCIATION_COPY_NONATOMIC);
}

- (id)animationForKey:(NSString *)key {
    if (key == nil) {
        return nil;
    }
    NSDictionary *dict = objc_getAssociatedObject(self, &kEdenWindowAnimationsKey);
    if (dict != nil) {
        id custom = [dict objectForKey:key];
        if (custom != nil) {
            return custom;
        }
    }
    return [[self class] defaultAnimationForKey:key];
}

@end
