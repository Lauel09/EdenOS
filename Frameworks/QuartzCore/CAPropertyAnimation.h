#pragma once
#import <QuartzCore/CAAnimation.h>

@class CAValueFunction;

@interface CAPropertyAnimation : CAAnimation {
    NSString *_keyPath;
    BOOL _additive;
    BOOL _cumulative;
    CAValueFunction *_valueFunction;
}

+ animationWithKeyPath:(NSString *)keyPath;
@property(copy) NSString *keyPath;
@property(getter=isAdditive) BOOL additive;
@property(getter=isCumulative) BOOL cumulative;
@property(retain) CAValueFunction *valueFunction;

@end
