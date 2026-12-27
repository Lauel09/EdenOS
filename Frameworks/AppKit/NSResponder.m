/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSResponder.h>
#import <AppKit/NSAlert.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSKeyboardBindingManager.h>
#import <AppKit/NSKeyboardBinding.h>
#import <AppKit/NSApplication.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSRaise.h>
#import <objc/runtime.h>

@implementation NSResponder

-(void)encodeWithCoder:(NSCoder *)encoder {
}

-initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    // NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    
    //; _nextResponder=[keyed decodeObjectForKey:@"NSNextResponder"]; 
   }
   return self;
}

-(NSResponder *)nextResponder {
   return _nextResponder;
}

-(NSMenu *)menu {
   NSInvalidAbstractInvocation();
   return nil;
}

-(NSUndoManager *)undoManager {
    return [_nextResponder performSelector:_cmd];
}

-(void)setNextResponder:(NSResponder *)responder {
   _nextResponder=responder;
}

-(void)setMenu:(NSMenu *)menu {
   NSInvalidAbstractInvocation();
}

-validRequestorForSendType:(NSString *)sendType returnType:(NSString *)returnType {
   return [_nextResponder validRequestorForSendType:sendType returnType:returnType];
}

-(void)doCommandBySelector:(SEL)selector {

    if([self respondsToSelector:selector]) {
        [self performSelector:selector withObject:nil];
    }
    else
        [_nextResponder doCommandBySelector:selector];
}

static SEL _appkit_default_command_for_event(NSEvent *event) {
   NSString *chars = [event characters];
   NSString *charsIgn = [event charactersIgnoringModifiers];
   NSUInteger mods = [event modifierFlags];
   BOOL shift = (mods & NSShiftKeyMask) != 0;
   BOOL ctrl = (mods & NSControlKeyMask) != 0;

   if ([chars length] != 1)
    return NULL;

   unichar ch = [chars characterAtIndex:0];
   unichar ig = ([charsIgn length] > 0) ? [charsIgn characterAtIndex:0] : ch;

   if (ctrl) {
    unichar low = (ig >= 'A' && ig <= 'Z') ? (unichar)(ig + ('a' - 'A')) : ig;
    switch (low) {
     case 'a': return @selector(moveToBeginningOfParagraph:);
     case 'b': return @selector(moveBackward:);
     case 'd': return @selector(deleteForward:);
     case 'e': return @selector(moveToEndOfParagraph:);
     case 'f': return @selector(moveForward:);
     case 'h': return @selector(deleteBackward:);
     case 'k': return @selector(deleteToEndOfParagraph:);
     case 'n': return @selector(moveDown:);
     case 'p': return @selector(moveUp:);
     case 'y': return @selector(yank:);
     default:  return @selector(noop:);
    }
   }

   switch (ch) {
    case '\r':
    case '\n':
     return @selector(insertNewline:);
    case '\t':
     return shift ? @selector(insertBacktab:) : @selector(insertTab:);
    case 0x19: /* NSBackTabCharacter */
     return @selector(insertBacktab:);
    case 0x7f:
    case 0x08:
     return @selector(deleteBackward:);
    case 0x1b: /* Escape */
     return @selector(cancelOperation:);
    case NSUpArrowFunctionKey:
     return shift ? @selector(moveUpAndModifySelection:) : @selector(moveUp:);
    case NSDownArrowFunctionKey:
     return shift ? @selector(moveDownAndModifySelection:) : @selector(moveDown:);
    case NSLeftArrowFunctionKey:
     return shift ? @selector(moveLeftAndModifySelection:) : @selector(moveLeft:);
    case NSRightArrowFunctionKey:
     return shift ? @selector(moveRightAndModifySelection:) : @selector(moveRight:);
    case NSDeleteFunctionKey:
     return @selector(deleteForward:);
    case NSHomeFunctionKey:
     return @selector(scrollToBeginningOfDocument:);
    case NSEndFunctionKey:
     return @selector(scrollToEndOfDocument:);
    case NSPageUpFunctionKey:
     return @selector(scrollPageUp:);
    case NSPageDownFunctionKey:
     return @selector(scrollPageDown:);
    default:
     break;
   }

   if (ch >= NSUpArrowFunctionKey && ch <= NSModeSwitchFunctionKey)
    return @selector(noop:);
   if (ch < 0x20)
    return @selector(noop:);

   return NULL;
}

-(void)interpretKeyEvents:(NSArray *)events {
   int i,icount=[events count];

   for(i=0;i<icount;i++){
    NSEvent      *event=[events objectAtIndex:i];
    NSString     *string=[event charactersIgnoringModifiers];

    NSKeyboardBinding *keyBinding=[[NSKeyboardBindingManager defaultKeyBindingManager] keyBindingWithString:string modifierFlags:[event modifierFlags]];
    NSArray      *selectorNames=[keyBinding selectorNames];
    if(selectorNames!=nil){
     int j = 0, jcount = [selectorNames count];

     for (j = 0; j < jcount; ++j) {
      [self doCommandBySelector:NSSelectorFromString([selectorNames objectAtIndex:j])];
     }
     continue;
    }

    SEL cmdSel = _appkit_default_command_for_event(event);
    if (cmdSel != NULL) {
     [self doCommandBySelector:cmdSel];
     continue;
    }

    if (([event modifierFlags] & (NSCommandKeyMask | NSControlKeyMask)) != 0)
     continue;

    string = [event characters];
    if ([string length] == 0)
     continue;

    if ([self respondsToSelector:@selector(insertText:replacementRange:)]) {
     [(id)self insertText:string replacementRange:NSMakeRange(NSNotFound, 0)];
    } else if ([self respondsToSelector:@selector(insertText:)]) {
     [self insertText:string];
    }
   }
}

-(BOOL)performKeyEquivalent:(NSEvent *)event {
   return NO;
}

-(BOOL)tryToPerform:(SEL)action with:object {
   if([self respondsToSelector:action]){
    [self performSelector:action withObject:object];
    return YES;
   }

   return [_nextResponder tryToPerform:action with:object];
}

-(void)noResponderFor:(SEL)action {
   if(sel_isEqual(action,@selector(keyDown:)))
    NSBeep();
}

-(BOOL)acceptsFirstResponder {
   return NO;
}

-(BOOL)becomeFirstResponder {
   return YES;
}

-(BOOL)resignFirstResponder {
   return YES;
}

-(NSError *)willPresentError:(NSError *)error {
	// do nothing
	return error;
}

-(BOOL)presentError:(NSError *)error {
	BOOL result;
	if (self == NSApp) {
		result=NO;

		NSError *newError; //error after being modified by delegate
		id delegate = [NSApp delegate];
		if ([delegate respondsToSelector:@selector(application:willPresentError:)])
			newError = [delegate application:NSApp willPresentError:error];
		else
			newError = error;
		
		NSError *strippedError; //newError stripped of its recovery options if necessary
		BOOL needToRemoveOptions=NO;
		BOOL validRecoveryAttempter=NO;
		id recoveryAttempter = [newError recoveryAttempter];
		NSArray *recoveryOptions = [newError localizedRecoveryOptions];
		if ([recoveryOptions count]) {
			if (!recoveryAttempter) {
				NSLog(@"There are recovery options but no recovery attempter to interpret the user's choice of one of them. Ignoring the recovery options and suggestion.");
				needToRemoveOptions=YES;
			}
			else if (![recoveryAttempter respondsToSelector:@selector(attemptRecoveryFromError:optionIndex:)]) {
				NSLog(@"The recovery attempter %@ doesn't respond to -attemptRecoveryFromError:optionIndex:. Ignoring the recovery attempter, options, and suggestion.",
					  recoveryAttempter);
				needToRemoveOptions=YES;
			}
			else
				validRecoveryAttempter=YES;
		}
		if (needToRemoveOptions) {
			NSMutableDictionary *newUserInfo = [NSMutableDictionary dictionaryWithDictionary:[newError userInfo]];
			[newUserInfo removeObjectForKey:NSLocalizedRecoveryOptionsErrorKey];
			strippedError = [NSError errorWithDomain:[newError domain] code:[newError code] userInfo:newUserInfo];
		}
		else 
			strippedError = newError;
		NSInteger alertButton=[[NSAlert alertWithError:strippedError] runModal];
		if (validRecoveryAttempter)
			result = [recoveryAttempter attemptRecoveryFromError:strippedError optionIndex:alertButton];
	}
	else {
		//Forward message to nextResponder or to NSApp if there is no nextResponder
		result = [_nextResponder ? _nextResponder : NSApp presentError:[self willPresentError:error]];
	}
	return result;
}

-(void)presentError:(NSError *)error modalForWindow:(NSWindow *)window delegate:delegate didPresentSelector:(SEL)selector contextInfo:(void *)info {
	NSUnimplementedMethod();
}

-(void)flagsChanged:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)keyUp:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)keyDown:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)cursorUpdate:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)scrollWheel:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)mouseUp:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)mouseDown:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)mouseMoved:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)mouseEntered:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)mouseExited:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)mouseDragged:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)rightMouseUp:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)rightMouseDown:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)rightMouseDragged:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)swipeWithEvent:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)magnifyWithEvent:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)rotateWithEvent:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)beginGestureWithEvent:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)endGestureWithEvent:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)smartMagnifyWithEvent:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)tabletProximity:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)quickLookWithEvent:(NSEvent *)event {
   [_nextResponder performSelector:_cmd withObject:event];
}

-(void)noop:sender {
}

@end

@implementation NSResponder (NSRestorableState)

+(NSArray *)restorableStateKeyPaths {
   return [NSArray array];
}

+(NSArray *)allowedClassesForRestorableStateKeyPath:(NSString *)keyPath {
   (void)keyPath;
   return [NSArray array];
}

-(void)encodeRestorableStateWithCoder:(NSCoder *)coder {
   (void)coder;
}

-(void)encodeRestorableStateWithCoder:(NSCoder *)coder backgroundQueue:(NSOperationQueue *)queue {
   (void)coder;
   (void)queue;
}

-(void)restoreStateWithCoder:(NSCoder *)coder {
   (void)coder;
}

-(void)invalidateRestorableState {
}

@end

static const void *kEdenUserActivityKey = &kEdenUserActivityKey;

@implementation NSResponder (EdenFirefoxGroupA)

-(id)userActivity {
   return objc_getAssociatedObject(self, kEdenUserActivityKey);
}

-(void)setUserActivity:(id)userActivity {
   objc_setAssociatedObject(self, kEdenUserActivityKey, userActivity, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)updateUserActivityState:(id)userActivity {
   (void)userActivity;
}

-(void)restoreUserActivityState:(id)userActivity {
   (void)userActivity;
}

-(NSArray *)accessibilityCustomActions {
   return nil;
}

-(NSArray *)accessibilityCustomContent {
   return nil;
}

@end
