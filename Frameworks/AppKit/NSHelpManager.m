/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSHelpManager.h>
#import <Foundation/NSMapTable.h>
#import <Foundation/NSException.h>
#import <Foundation/NSNotificationCenter.h>
#import <AppKit/NSRaise.h>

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

-init {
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
   return NSMapGet(_objectToText, object) != nil;
}

-(void)findString:(NSString *)string inBook:(NSString *)bookName {
   NSUnimplementedMethod();
}

-(void)openHelpAnchor:(NSString *)anchor inBook:(NSString *)bookName {
   NSUnimplementedMethod();
}

@end
