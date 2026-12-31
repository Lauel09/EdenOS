/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPageController implementation. */
#import "NSPageController.h"
#import <AppKit/NSViewController+Hosting.h>

@implementation NSPageController {
    NSMutableArray *_arrangedObjects;
    NSInteger _selectedIndex;
    NSString *_currentIdentifier;
    NSPageControllerTransitionStyle _transitionStyle;
    id<NSPageControllerDelegate> _delegate;
}

- (instancetype)initWithNibName:(NSString *)nibName bundle:(NSBundle *)bundle {
    self = [super initWithNibName:nibName bundle:bundle];
    if (self != nil) {
        _arrangedObjects = [[NSMutableArray alloc] init];
        _selectedIndex = 0;
        _transitionStyle = NSPageControllerTransitionStyleStackHistory;
    }
    return self;
}

- (instancetype)init {
    return [self initWithNibName:nil bundle:nil];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self initWithNibName:nil bundle:nil];
}

- (void)dealloc {
    [_arrangedObjects release];
    [_currentIdentifier release];
    [super dealloc];
}

- (id<NSPageControllerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSPageControllerDelegate>)delegate {
    _delegate = delegate;
}

- (NSPageControllerTransitionStyle)transitionStyle {
    return _transitionStyle;
}

- (void)setTransitionStyle:(NSPageControllerTransitionStyle)style {
    _transitionStyle = style;
}

- (NSArray *)arrangedObjects {
    return [[_arrangedObjects copy] autorelease];
}

- (void)setArrangedObjects:(NSArray *)objects {
    NSMutableArray *copy = objects ? [objects mutableCopy] : [[NSMutableArray alloc] init];
    [_arrangedObjects release];
    _arrangedObjects = copy;
    if (_arrangedObjects.count == 0)
        _selectedIndex = 0;
    else if (_selectedIndex >= (NSInteger)_arrangedObjects.count)
        _selectedIndex = (NSInteger)_arrangedObjects.count - 1;
}

- (NSInteger)selectedIndex {
    return _selectedIndex;
}

- (void)setSelectedIndex:(NSInteger)index {
    NSInteger count = (NSInteger)_arrangedObjects.count;
    BOOL valid = (count == 0) ? (index == 0) : (index >= 0 && index < count);
    if (!valid) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"index out of range"];
    }
    _selectedIndex = index;
}

- (NSViewController *)selectedViewController {
    if (_selectedIndex < 0 || (NSUInteger)_selectedIndex >= [_arrangedObjects count])
        return nil;
    id object = [_arrangedObjects objectAtIndex:(NSUInteger)_selectedIndex];
    if ([object isKindOfClass:[NSViewController class]])
        return (NSViewController *)object;
    NSString *identifier = nil;
    if ([_delegate respondsToSelector:@selector(pageController:identifierForObject:)])
        identifier = [_delegate pageController:self identifierForObject:object];
    if (identifier == nil && [object isKindOfClass:[NSString class]])
        identifier = (NSString *)object;
    if (identifier == nil)
        identifier = _currentIdentifier;
    if (identifier != nil && [_delegate respondsToSelector:@selector(pageController:viewControllerForIdentifier:)])
        return [_delegate pageController:self viewControllerForIdentifier:identifier];
    if (identifier != nil) {
        for (NSViewController *controller in [self childViewControllers]) {
            if ([[controller identifier] isEqualToString:identifier])
                return controller;
        }
    }
    return nil;
}

- (NSString *)currentIdentifier {
    return _currentIdentifier;
}

- (void)setCurrentIdentifier:(NSString *)identifier {
    NSString *copy = [identifier copy];
    [_currentIdentifier release];
    _currentIdentifier = copy;
}

- (void)navigateForward:(id)sender {
    (void)sender;
    if (_arrangedObjects.count == 0)
        return;
    if (_selectedIndex + 1 < (NSInteger)_arrangedObjects.count)
        _selectedIndex++;
}

- (void)navigateBack:(id)sender {
    (void)sender;
    if (_selectedIndex > 0)
        _selectedIndex--;
}

- (void)takeSelectedIndexFrom:(id)sender {
    if ([sender respondsToSelector:@selector(integerValue)])
        [self setSelectedIndex:[sender integerValue]];
}

- (void)navigateForwardToObject:(id)object {
    if (object == nil)
        return;
    NSInteger keep = _selectedIndex + 1;
    if (keep < (NSInteger)_arrangedObjects.count) {
        [_arrangedObjects removeObjectsInRange:
            NSMakeRange((NSUInteger)keep, _arrangedObjects.count - (NSUInteger)keep)];
    }
    [_arrangedObjects addObject:object];
    _selectedIndex = (NSInteger)_arrangedObjects.count - 1;
}

- (void)removeForwardNavigableObjects {
    NSInteger keep = _selectedIndex + 1;
    if (keep < (NSInteger)_arrangedObjects.count) {
        [_arrangedObjects removeObjectsInRange:
            NSMakeRange((NSUInteger)keep, _arrangedObjects.count - (NSUInteger)keep)];
    }
}

- (void)completeTransition {
    if (_selectedIndex >= 0 && (NSUInteger)_selectedIndex < [_arrangedObjects count]) {
        id object = [_arrangedObjects objectAtIndex:(NSUInteger)_selectedIndex];
        NSString *identifier = nil;
        if ([_delegate respondsToSelector:@selector(pageController:identifierForObject:)])
            identifier = [_delegate pageController:self identifierForObject:object];
        if (identifier == nil && [object isKindOfClass:[NSString class]])
            identifier = (NSString *)object;
        if (identifier != nil) {
            NSString *copy = [identifier copy];
            [_currentIdentifier release];
            _currentIdentifier = copy;
        }
        if ([_delegate respondsToSelector:@selector(pageController:didTransitionToObject:)])
            [_delegate pageController:self didTransitionToObject:object];
    }
    if ([_delegate respondsToSelector:@selector(pageControllerDidEndLiveTransition:)])
        [_delegate pageControllerDidEndLiveTransition:self];
}

@end
