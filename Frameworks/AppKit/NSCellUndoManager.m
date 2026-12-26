/* Copyright (c) 2009 Andy Balholm
 
 Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 
 The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 
 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import "NSCellUndoManager.h"

#import <Foundation/Foundation.h>
#import <AppKit/NSCell.h>
#import <objc/runtime.h>

@interface NSCell (EdenUserInterfaceItemIdentification)
- (NSString *)identifier;
- (void)setIdentifier:(NSString *)identifier;
@end

static const char kEdenNSCellIdentifierKey = 0;
static IMP kEdenNSCellEncodeOriginal = NULL;
static IMP kEdenNSCellInitCoderOriginal = NULL;

static void
edenNSCellEncodeWithCoder(id self, SEL _cmd, NSCoder *coder)
{
  ((void (*)(id, SEL, NSCoder *))kEdenNSCellEncodeOriginal)(self, _cmd, coder);
  if ([coder allowsKeyedCoding]) {
    NSString *identifier = [self identifier];
    if (identifier != nil)
      [coder encodeObject:identifier forKey:@"NSCellIdentifier"];
  }
}

static id
edenNSCellInitWithCoder(id self, SEL _cmd, NSCoder *coder)
{
  self = ((id (*)(id, SEL, NSCoder *))kEdenNSCellInitCoderOriginal)(self, _cmd, coder);
  if (self != nil && [coder allowsKeyedCoding]) {
    NSString *identifier = [coder decodeObjectForKey:@"NSCellIdentifier"];
    if (identifier != nil)
      [self setIdentifier:identifier];
  }
  return self;
}

@implementation NSCell (EdenUserInterfaceItemIdentification)

+ (void)load
{
  Method encodeMethod = class_getInstanceMethod(self, @selector(encodeWithCoder:));
  Method initMethod = class_getInstanceMethod(self, @selector(initWithCoder:));
  if (encodeMethod != NULL && kEdenNSCellEncodeOriginal == NULL) {
    kEdenNSCellEncodeOriginal = method_getImplementation(encodeMethod);
    method_setImplementation(encodeMethod, (IMP)edenNSCellEncodeWithCoder);
  }
  if (initMethod != NULL && kEdenNSCellInitCoderOriginal == NULL) {
    kEdenNSCellInitCoderOriginal = method_getImplementation(initMethod);
    method_setImplementation(initMethod, (IMP)edenNSCellInitWithCoder);
  }
}

- (NSString *)identifier {
  return objc_getAssociatedObject(self, &kEdenNSCellIdentifierKey);
}

- (void)setIdentifier:(NSString *)identifier {
  objc_setAssociatedObject(self, &kEdenNSCellIdentifierKey, identifier,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

@end


@implementation NSCellUndoManager

- (void)dealloc
{
  [_nextUndoManager release];
  [super dealloc];
}

- (BOOL)canUndo
{
  return [super canUndo] || [_nextUndoManager canUndo];
}

- (void)undo
{
  if ([super canUndo])
    {
      [super undo];
    }
  else
    {
      [_nextUndoManager undo];
    }
}

- (BOOL)canRedo
{
  return [_nextUndoManager canRedo] || [super canRedo];
}

- (void)redo
{
  if ([_nextUndoManager canRedo])
    {
      [_nextUndoManager redo];
    }
  else
    {
      [super redo];
    }
}

- (void)setNextUndoManager:(NSUndoManager *)manager
{
  [manager retain];
  [_nextUndoManager release];
  _nextUndoManager = manager;
}

- (void)forwardInvocation:(NSInvocation *)invocation
{
  [super forwardInvocation:invocation];
  [_nextUndoManager clearRedoStackIfStateIsNormal];
}

- (void)registerUndoWithTarget:(id)target selector:(SEL)selector object:(id)object
{
  [super registerUndoWithTarget:target selector:selector object:object];
  [_nextUndoManager clearRedoStackIfStateIsNormal];
}

@end
