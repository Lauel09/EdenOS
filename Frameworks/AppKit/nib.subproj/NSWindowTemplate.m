/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import "NSWindowTemplate.h"
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSToolbar.h>

@interface NSWindow (EdenIdentifierAdditions)
- (void)setIdentifier:(NSString *)identifier;
@end

@implementation NSWindowTemplate

-(NSString *)identifier {
   return _identifier;
}

-(void)setIdentifier:(NSString *)identifier {
   if (_identifier != identifier) {
      NSString *copy = [identifier copy];
      [_identifier release];
      _identifier = copy;
   }
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      [coder encodeSize:_maxSize forKey:@"NSMaxSize"];
      [coder encodeSize:_minSize forKey:@"NSMinSize"];
      [coder encodeRect:_screenRect forKey:@"NSScreenRect"];
      [coder encodeObject:_viewClass forKey:@"NSViewClass"];
      [coder encodeInt:_wtFlags forKey:@"NSWTFlags"];
      [coder encodeInt:_windowBacking forKey:@"NSWindowBacking"];
      [coder encodeObject:_windowClass forKey:@"NSWindowClass"];
      [coder encodeRect:_windowRect forKey:@"NSWindowRect"];
      [coder encodeInt:_windowStyleMask forKey:@"NSWindowStyleMask"];
      [coder encodeObject:_windowTitle forKey:@"NSWindowTitle"];
      [coder encodeObject:_windowView forKey:@"NSWindowView"];
      [coder encodeObject:_windowAutosave forKey:@"NSFrameAutosaveName"];
      [coder encodeObject:_identifier forKey:@"NSUserInterfaceItemIdentifier"];
   }
   else {
      [NSException raise:NSInvalidArgumentException format:@"%@ can not encodeWithCoder:%@",[self class],[coder class]];
   }
}

-(id)initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;

    _maxSize=[keyed decodeSizeForKey:@"NSMaxSize"];
    _minSize=[keyed decodeSizeForKey:@"NSMinSize"];
    _screenRect=[keyed decodeRectForKey:@"NSScreenRect"]; // screen created on
    _viewClass=[[keyed decodeObjectForKey:@"NSViewClass"] retain];
    _wtFlags=[keyed decodeIntForKey:@"NSWTFlags"];
    _windowBacking=[keyed decodeIntForKey:@"NSWindowBacking"];
    _windowClass=[[keyed decodeObjectForKey:@"NSWindowClass"] retain];
    _windowRect=[keyed decodeRectForKey:@"NSWindowRect"];
    _windowStyleMask=[keyed decodeIntForKey:@"NSWindowStyleMask"];
    _windowTitle=[[keyed decodeObjectForKey:@"NSWindowTitle"] retain];
    _windowView=[[keyed decodeObjectForKey:@"NSWindowView"] retain];
   _windowAutosave=[[keyed decodeObjectForKey:@"NSFrameAutosaveName"] retain];
   {
    NSString *identifier=[keyed decodeObjectForKey:@"NSUserInterfaceItemIdentifier"];
    if(identifier!=nil)
     [self setIdentifier:identifier];
   }

    if ([NSScreen mainScreen])
      _windowRect.origin.y -= _screenRect.size.height - [[NSScreen mainScreen] frame].size.height;
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class],[coder class]];
   }
   return self;
}

-(void)dealloc {
   [_viewClass release];
   [_windowClass release];
   [_windowTitle release];
   [_windowView release];
   [_windowAutosave release];
   [_identifier release];
   [super dealloc];
}

-(id)awakeAfterUsingCoder:(NSCoder *)coder {
   NSWindow *result;
   Class     class;
   BOOL      defer;

   if((class=NSClassFromString(_windowClass))==Nil){
    NSLog(@"Unable to locate NSWindow class %@, using NSWindow",_windowClass);
    class=[NSWindow class];
   }
   if(_windowRect.size.width<=0.0 || _windowRect.size.height<=0.0)
    _windowRect=NSMakeRect(120.0, 120.0, 480.0, 320.0);
   defer=(_wtFlags&0x20000000)?YES:NO;
   result=[[class alloc] initWithContentRect:_windowRect styleMask:_windowStyleMask backing:_windowBacking defer:defer];
   if(_minSize.width>0.0 || _minSize.height>0.0)
    [result setMinSize:_minSize];
   if(_maxSize.width>0.0 && _maxSize.height>0.0)
    [result setMaxSize:_maxSize];
   [result setOneShot:(_wtFlags&0x10000000)?YES:NO];
   [result setReleasedWhenClosed:(_wtFlags&0x40000000)?NO:YES];
   [result setHidesOnDeactivate:(_wtFlags&0x80000000)?YES:NO];
   [result setTitle:_windowTitle];

   [result setContentView:_windowView];
   [_windowView setAutoresizesSubviews:YES];
   [_windowView setAutoresizingMask:NSViewWidthSizable|NSViewHeightSizable];

   if([_viewClass isKindOfClass:[NSToolbar class]]) {
      [result setToolbar:_viewClass];
   }

   if([_windowAutosave length]>0)
    [result _setFrameAutosaveNameNoIO:_windowAutosave];

   if(_identifier!=nil)
    [result setIdentifier:_identifier];

   [self release];
   return result;
}

@end
