/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSHelpManager.h>
#import <Foundation/NSMapTable.h>
#import <Foundation/NSException.h>
#import <Foundation/NSNotificationCenter.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSPanel.h>
#import <AppKit/NSTextView.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSScreen.h>
#import <objc/runtime.h>

static char kHelpPanelKey;
static char kHelpSearchPanelKey;

@implementation NSHelpManager

static BOOL _isContextHelpModeActive=NO;

+(NSHelpManager *)sharedHelpManager {
   static NSHelpManager *shared=nil;
   
   if(shared==nil)
    shared=[[NSHelpManager alloc] init];
   
   return shared;
}

+(BOOL)isContextHelpModeActive {
   return _isContextHelpModeActive;
}

+(void)setContextHelpModeActive:(BOOL)flag {
   if (_isContextHelpModeActive == flag)
    return;
   _isContextHelpModeActive=flag;
   [[NSNotificationCenter defaultCenter]
       postNotificationName:(flag ? NSContextHelpModeDidActivateNotification
                                 : NSContextHelpModeDidDeactivateNotification)
                     object:[NSHelpManager class]];
}

-(id)init {
   _objectToText=NSCreateMapTable(NSNonOwnedPointerMapKeyCallBacks,NSObjectMapValueCallBacks,0);
   return self;
}

-(void)dealloc {
   NSFreeMapTable(_objectToText);
   [super dealloc];
}

-(NSAttributedString *)contextHelpForObject:object {
   if (object == nil)
    [NSException raise:NSInternalInconsistencyException
                format:@"Invalid parameter not satisfying: object"];
   return NSMapGet(_objectToText,object);
}

-(void)setContextHelp:(NSAttributedString *)text forObject:object {
   if (text == nil)
    [NSException raise:NSInternalInconsistencyException
                format:@"Invalid parameter not satisfying: attrString"];
   if (object == nil)
    [NSException raise:NSInternalInconsistencyException
                format:@"Invalid parameter not satisfying: object"];
   NSMapInsert(_objectToText,object,text);
}

-(void)removeContextHelpForObject:object {
   if (object == nil)
    [NSException raise:NSInternalInconsistencyException
                format:@"Invalid parameter not satisfying: object"];
   NSMapRemove(_objectToText,object);
}

-(BOOL)showContextHelpForObject:object locationHint:(NSPoint)hintPoint {
   if (object == nil)
    [NSException raise:NSInternalInconsistencyException
                format:@"Invalid parameter not satisfying: object"];
   NSAttributedString *text=[self contextHelpForObject:object];
   if (text == nil)
    return NO;
   NSPanel *panel=objc_getAssociatedObject(self,&kHelpPanelKey);
   if(panel==nil){
    panel=[[NSPanel alloc] initWithContentRect:NSMakeRect(0,0,320,120)
                                     styleMask:(NSTitledWindowMask|NSClosableWindowMask)
                                       backing:NSBackingStoreBuffered
                                         defer:NO];
    [panel setTitle:@"Help"];
    [panel setReleasedWhenClosed:NO];
    NSTextView *view=[[NSTextView alloc] initWithFrame:NSMakeRect(0,0,320,120)];
    [view setEditable:NO];
    [view setSelectable:YES];
    [[panel contentView] addSubview:view];
    [view release];
    objc_setAssociatedObject(self,&kHelpPanelKey,panel,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [panel release];
   }
   NSTextView *view=[[panel contentView] subviews].count>0 ? [[[panel contentView] subviews] objectAtIndex:0] : nil;
   [[view textStorage] setAttributedString:text];
   NSRect frame=[panel frame];
   frame.origin=NSMakePoint(hintPoint.x,hintPoint.y-frame.size.height-4.0);
   NSScreen *screen=[NSScreen mainScreen];
   if(screen!=nil){
    NSRect visible=[screen visibleFrame];
    if(frame.origin.x<NSMinX(visible))
     frame.origin.x=NSMinX(visible);
    if(frame.origin.y<NSMinY(visible))
     frame.origin.y=NSMinY(visible);
    if(NSMaxX(frame)>NSMaxX(visible))
     frame.origin.x=NSMaxX(visible)-frame.size.width;
    if(NSMaxY(frame)>NSMaxY(visible))
     frame.origin.y=NSMaxY(visible)-frame.size.height;
   }
   [panel setFrame:frame display:YES];
   [panel orderFront:nil];
   return YES;
}

-(void)findString:(NSString *)string inBook:(NSString *)bookName {
   if([string length]==0)
    return;
   NSAttributedString *text=[[[NSAttributedString alloc] initWithString:string] autorelease];
   NSPanel *panel=objc_getAssociatedObject(self,&kHelpSearchPanelKey);
   if(panel==nil){
    panel=[[NSPanel alloc] initWithContentRect:NSMakeRect(0,0,320,100)
                                     styleMask:(NSTitledWindowMask|NSClosableWindowMask)
                                       backing:NSBackingStoreBuffered
                                         defer:NO];
    [panel setReleasedWhenClosed:NO];
    NSTextView *view=[[NSTextView alloc] initWithFrame:NSMakeRect(0,0,320,100)];
    [view setEditable:NO];
    [[panel contentView] addSubview:view];
    [view release];
    objc_setAssociatedObject(self,&kHelpSearchPanelKey,panel,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [panel release];
   }
   [panel setTitle:bookName!=nil ? [NSString stringWithFormat:@"Help: %@",bookName] : @"Help"];
   NSTextView *view=[[[panel contentView] subviews] lastObject];
   [[view textStorage] setAttributedString:text];
   [panel center];
   [panel makeKeyAndOrderFront:nil];
}

-(void)openHelpAnchor:(NSString *)anchor inBook:(NSString *)bookName {
   if([anchor length]==0)
    return;
   NSString *title=bookName!=nil ? bookName : @"Help";
   [self findString:[NSString stringWithFormat:@"%@: %@",title,anchor] inBook:bookName];
}

@end
