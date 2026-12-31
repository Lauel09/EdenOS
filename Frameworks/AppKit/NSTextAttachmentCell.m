/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSTextAttachmentCell.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFileWrapper.h>
#import <AppKit/NSTextAttachment.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSView.h>
#import <AppKit/NSWindow.h>
#import <objc/runtime.h>

static char kAttachmentCellHighlightKey;

static NSImage *NSTextAttachmentCellImage(NSTextAttachmentCell *cell) {
   NSFileWrapper *wrapper=[[cell attachment] fileWrapper];
   if(wrapper!=nil && [wrapper respondsToSelector:@selector(icon)])
      return [wrapper performSelector:@selector(icon)];
   return nil;
}

@implementation NSTextAttachmentCell

-(NSTextAttachment *)attachment {
   return _attachment;
}

-(void)setAttachment:(NSTextAttachment *)attachment {
   _attachment=attachment;
}

-(NSSize)cellSize {
   NSImage *image=NSTextAttachmentCellImage(self);
   if(image!=nil){
      NSSize size=[image size];
      if(size.width>0 && size.height>0)
         return size;
   }
   return NSMakeSize(16,16);
}

-(NSPoint)cellBaselineOffset {
   return NSMakePoint(0,0);
}

-(NSRect)cellFrameForTextContainer:(NSTextContainer *)textContainer proposedLineFragment:(NSRect)proposedRect glyphPosition:(NSPoint)glyphPoint characterIndex:(NSUInteger)characterIndex {
   (void)textContainer;
   (void)proposedRect;
   (void)characterIndex;
   NSSize size=[self cellSize];
   NSPoint baseline=[self cellBaselineOffset];
   return NSMakeRect(glyphPoint.x+baseline.x,glyphPoint.y+baseline.y,size.width,size.height);
}

-(BOOL)wantsToTrackMouse {
   return YES;
}

-(BOOL)wantsToTrackMouseForEvent:(NSEvent *)event inRect:(NSRect)rect ofView:(NSView *)view atCharacterIndex:(NSUInteger)characterIndex {
   return [self wantsToTrackMouse];
}

-(BOOL)trackMouse:(NSEvent *)event inRect:(NSRect)rect ofView:(NSView *)view atCharacterIndex:(NSUInteger)characterIndex untilMouseUp:(BOOL)untilMouseUp {
   (void)characterIndex;
   if(view==nil || event==nil)
      return NO;
   NSPoint point=[view convertPoint:[event locationInWindow] fromView:nil];
   BOOL inside=NSMouseInRect(point,rect,[view isFlipped]);
   while(untilMouseUp){
      NSEvent *next=[[view window] nextEventMatchingMask:(NSLeftMouseDraggedMask|NSLeftMouseUpMask)];
      if(next==nil)
         break;
      point=[view convertPoint:[next locationInWindow] fromView:nil];
      inside=NSMouseInRect(point,rect,[view isFlipped]);
      if([next type]==NSLeftMouseUp)
         break;
   }
   [view setNeedsDisplayInRect:rect];
   return inside;
}

-(BOOL)trackMouse:(NSEvent *)event inRect:(NSRect)rect ofView:(NSView *)view untilMouseUp:(BOOL)untilMouseUp {
   return [self trackMouse:event inRect:rect ofView:view atCharacterIndex:NSNotFound untilMouseUp:untilMouseUp];
}

-(void)highlight:(BOOL)highlight withFrame:(NSRect)frame inView:(NSView *)view {
   objc_setAssociatedObject(self,&kAttachmentCellHighlightKey,[NSNumber numberWithBool:highlight],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   [view setNeedsDisplayInRect:frame];
}

-(void)drawWithFrame:(NSRect)frame inView:(NSView *)view characterIndex:(NSUInteger)characterIndex layoutManager:(NSLayoutManager *)layoutManager {
   (void)characterIndex;
   (void)layoutManager;
   [self drawWithFrame:frame inView:view];
}

-(void)drawWithFrame:(NSRect)frame inView:(NSView *)view characterIndex:(NSUInteger)characterIndex {
   (void)characterIndex;
   [self drawWithFrame:frame inView:view];
}

-(void)drawWithFrame:(NSRect)frame inView:(NSView *)view {
   (void)view;
   NSImage *image=NSTextAttachmentCellImage(self);
   if(image!=nil){
      [image drawInRect:frame fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:1.0];
      return;
   }
   BOOL highlighted=[objc_getAssociatedObject(self,&kAttachmentCellHighlightKey) boolValue];
   [[NSColor selectedControlColor] set];
   if(highlighted)
      NSRectFill(frame);
   else {
      [[NSColor controlTextColor] set];
      NSFrameRect(frame);
   }
}

@end
