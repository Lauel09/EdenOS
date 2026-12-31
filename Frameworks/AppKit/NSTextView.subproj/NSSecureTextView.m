/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <AppKit/NSSecureTextView.h>
#import <AppKit/NSSecureLayoutManager.h>
#import <AppKit/NSTextStorage.h>
#import <AppKit/NSGraphics.h>

@implementation NSSecureTextView

-(id)initWithFrame:(NSRect)frame {
   NSLayoutManager       *removeManager;
   NSSecureLayoutManager *secureManager=[[NSSecureLayoutManager new] autorelease];

   [super initWithFrame:frame];

   removeManager=[self layoutManager];

   [[self textStorage] addLayoutManager:secureManager];
   [secureManager addTextContainer:[self textContainer]];
   [[self textStorage] removeLayoutManager:removeManager];

   return self;
}

-(void)setEchosBullets:(BOOL)yorn {
   [(NSSecureLayoutManager *)[self layoutManager] setEchosBullets:yorn];
}

-(NSArray *)writablePasteboardTypes {
   return [NSArray array];
}

-(BOOL)writeSelectionToPasteboard:(NSPasteboard *)pboard type:(NSString *)type {
   // MACOS-NOOP: macOS secure text view rejects pasteboard writes and returns NO.
   (void)pboard;
   (void)type;
   return NO;
}

-(BOOL)writeSelectionToPasteboard:(NSPasteboard *)pboard types:(NSArray *)types {
   // MACOS-NOOP: macOS secure text view rejects pasteboard writes and returns NO.
   (void)pboard;
   (void)types;
   return NO;
}

-(void)cut:sender {
   (void)sender;
   if([self selectedRange].length>0)
      NSBeep();
}

-(void)copy:sender {
   (void)sender;
   NSBeep();
}

-(void)paste:sender {
   [super paste:sender];
}

@end
