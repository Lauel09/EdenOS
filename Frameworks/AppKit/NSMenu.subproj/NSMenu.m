/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSMenu.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSRaise.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSDate.h>
#import <AppKit/NSScreen.h>
#import "NSMenuView.h"
#import "NSMenuBarView.h"
#import <objc/runtime.h>
#import <AppKit/NSUserInterfaceValidation.h>
#import <AppKit/NSObject+BindingSupport.h>
#include <eden/HarmonyMetrics.h>

NSString *const NSMenuDidEndTrackingNotification = @"NSMenuDidEndTrackingNotification";
NSString *const NSMenuDidChangeItemNotification = @"NSMenuDidChangeItemNotification";
NSString *const NSMenuWillSendActionNotification = @"NSMenuWillSendActionNotification";

static const char kEdenNSMenuIdentifierKey = 0;

@implementation NSMenu

+(void)popUpContextMenu:(NSMenu *)menu withEvent:(NSEvent *)event forView:(NSView *)view {
   [menu popUpMenuPositioningItem:nil atLocation:[event locationInWindow]
                           inView:view];
}

+(void)popUpContextMenu:(NSMenu *)menu withEvent:(NSEvent *)event forView:(NSView *)view withFont:(NSFont *)font {
   [self popUpContextMenu:menu withEvent:event forView:view];
}

-(void)encodeWithCoder:(NSCoder *)coder {
   [coder encodeObject:_title forKey:@"NSTitle"];
   [coder encodeObject:_name forKey:@"NSName"];
   [coder encodeObject:_itemArray forKey:@"NSMenuItems"];
   [coder encodeBool:!_autoenablesItems forKey:@"NSNoAutoenable"];
   NSString *identifier = [self identifier];
   if (identifier != nil)
      [coder encodeObject:identifier forKey:@"NSMenuIdentifier"];
}

-(id)initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    
    _supermenu=[keyed decodeObjectForKey:@"NSMenu"];
    _title=[[keyed decodeObjectForKey:@"NSTitle"] copy];
    _name=[[keyed decodeObjectForKey:@"NSName"] copy];
    
    _itemArray=[[NSMutableArray alloc] initWithArray:[keyed decodeObjectForKey:@"NSMenuItems"]];
    for (NSMenuItem *item in _itemArray) {
       [item _setMenu:self];
    }
    _autoenablesItems=![keyed decodeBoolForKey:@"NSNoAutoenable"];    
    NSString *identifier = [keyed decodeObjectForKey:@"NSMenuIdentifier"];
    if (identifier != nil)
       [self setIdentifier:identifier];
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class], [coder class]];
   }
   return self;
}

-(id)initWithTitle:(NSString *)title {
   _title=[title copy];
   _itemArray=[NSMutableArray new];
   _autoenablesItems=YES;
   return self;
}

-(id)init {
   return [self initWithTitle:@""];
}

-(id)initApplicationMenu:(NSString*)appName {
   [self init];
   NSMenuItem *hideItem = [[[NSMenuItem alloc] initWithTitle:[@"Hide " stringByAppendingString:appName] action:@selector(hide:) keyEquivalent:@"h"] autorelease];
   [self addItem: hideItem];
   [self addItem: [NSMenuItem separatorItem]];
   NSMenuItem *quitItem = [[[NSMenuItem alloc] initWithTitle:[@"Quit " stringByAppendingString:appName] action:@selector(terminate:) keyEquivalent:@"q"] autorelease];
   [self addItem: quitItem];
   [self setValue:@"NSAppleMenu" forKey:@"name"];
   return self;
}

-(void)dealloc {
   [_title release];
   [_name release];
   [_itemArray makeObjectsPerformSelector:@selector(_setMenu:) withObject:nil];
   [_itemArray release];
   [super dealloc];
}

-(id)copyWithZone:(NSZone *)zone {
	NSMenu *copy=NSCopyObject(self, 0, zone);
	
	copy->_title=[_title copy];
	copy->_name=nil;
	{
		NSString *identifier=[self identifier];
		if (identifier != nil)
			objc_setAssociatedObject(copy, &kEdenNSMenuIdentifierKey,
				[identifier copy], OBJC_ASSOCIATION_COPY_NONATOMIC);
	}
	copy->_itemArray = [[NSMutableArray alloc] init];
	for (NSMenuItem *item in _itemArray) {
		[copy addItem: [[item copyWithZone:zone] autorelease]];
    }
	
	return copy;
}

-(NSString *)identifier {
   return objc_getAssociatedObject(self, &kEdenNSMenuIdentifierKey);
}

-(void)setIdentifier:(NSString *)identifier {
   objc_setAssociatedObject(self, &kEdenNSMenuIdentifierKey, identifier,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSMenu *)supermenu {
   return _supermenu;
}

-(NSString *)title {
   return _title;
}

-(NSInteger)numberOfItems {
   return [_itemArray count];
}

-(NSArray *)itemArray {
   return _itemArray;
}

-(void)_setItemArray:itemArray {
	if(_itemArray!=itemArray)
	{
		NSMutableArray *copy = [[NSMutableArray alloc] initWithArray:(itemArray ? itemArray : [NSArray array])];
		for (NSMenuItem *item in copy) {
			[item performSelector:@selector(_setMenu:) withObject:self];
		}
		[_itemArray release];
		_itemArray=copy;
	}
}

-(BOOL)autoenablesItems {
   return _autoenablesItems;
}

-(NSMenuItem *)itemAtIndex:(NSInteger)index {
   return [_itemArray objectAtIndex:index];
}

-(NSMenuItem *)itemWithTag:(NSInteger)tag {
    NSInteger i,count=[_itemArray count];

    for(i=0;i<count;i++){
        NSMenuItem *item=[_itemArray objectAtIndex:i];

        if ([item tag] == tag)
            return item;
    }

    return nil;
}

-(NSMenuItem *)itemWithTitle:(NSString *)title {
   NSInteger i,count=[_itemArray count];

   for(i=0;i<count;i++){
    NSMenuItem *item=[_itemArray objectAtIndex:i];

    if([[item title] isEqualToString:title])
     return item;
   }

   return nil;
}

-(NSInteger)indexOfItem:(NSMenuItem *)item {
    return [_itemArray indexOfObjectIdenticalTo:item];
}

-(NSInteger)indexOfItemWithTag:(NSInteger)tag {
    NSInteger i,count=[_itemArray count];

    for (i=0; i<count; ++i)
        if ([[_itemArray objectAtIndex:i] tag] == tag)
            return i;

    return -1;
}

-(NSInteger)indexOfItemWithTitle:(NSString *)title {
    NSInteger i,count=[_itemArray count];

    for (i=0;i<count;i++)
        if ([[[_itemArray objectAtIndex:i] title] isEqualToString:title])
            return i;

    return -1;
}

-(NSInteger)indexOfItemWithRepresentedObject:object {
   NSInteger i,count=[_itemArray count];
   
   for(i=0;i<count;i++)
    if([[(NSMenuItem *)[_itemArray objectAtIndex:i] representedObject] isEqual:object])
     return i;

   return -1;
}

// needed this for NSApplication windowsMenu stuff, so i did 'em all..
-(NSInteger)indexOfItemWithTarget:(id)target andAction:(SEL)action {
    NSInteger i,count=[_itemArray count];

    for (i=0; i<count; ++i) {
        NSMenuItem *item = [_itemArray objectAtIndex:i];

        if ([item target] == target) {
            if (action == NULL)
                return i;
            else if ([item action] == action)
                return i;
        }
    }

    return -1;
}

-(NSInteger)indexOfItemWithSubmenu:(NSMenu *)submenu {
    NSInteger i, count=[_itemArray count];

    for (i = 0; i < count; ++i) 
        if ([[_itemArray objectAtIndex:i] submenu] == submenu)
            return i;

    return -1;
}

-(void)setSupermenu:(NSMenu *)value {
   _supermenu=value;
}

-(void)setTitle:(NSString *)title {
   title=[title copy];
   [_title release];
   _title=title;
}

-(void)setAutoenablesItems:(BOOL)flag {
   _autoenablesItems=flag;
}

-(BOOL)_belongsToMainMenu {
   if (NSApp == nil)
      return NO;
   NSMenu *mainMenu = [NSApp mainMenu];
   if (mainMenu == nil)
      return NO;
   NSMenu *cur = self;
   int guard = 0;
   while (cur != nil && guard++ < 32) {
      if (cur == mainMenu)
         return YES;
      cur = [cur supermenu];
   }
   return NO;
}

-(void)_notifyMainMenuChanged {
   if ([self _belongsToMainMenu] && [NSApp respondsToSelector:@selector(_scheduleMenuBarSync)]) {
      [NSApp performSelector:@selector(_scheduleMenuBarSync)];
   }
}

-(void)addItem:(NSMenuItem *)item {
   [item performSelector:@selector(_setMenu:) withObject:self];
   [_itemArray addObject:item];
   [self _notifyMainMenuChanged];
}

-(NSMenuItem *)addItemWithTitle:(NSString *)title action:(SEL)action keyEquivalent:(NSString *)keyEquivalent {
   NSMenuItem *item=[[[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:keyEquivalent] autorelease];

   [self addItem:item];

   return item;
}

-(void)removeAllItems {
   while([_itemArray count]>0)
    [self removeItem:[_itemArray lastObject]];
}

-(void)removeItem:(NSMenuItem *)item {
   [item performSelector:@selector(_setMenu:) withObject:nil];
   [_itemArray removeObjectIdenticalTo:item];
   [self _notifyMainMenuChanged];
}

-(void)removeItemAtIndex:(NSInteger)index {
   [self removeItem:[_itemArray objectAtIndex:index]];
}

-(void)insertItem:(NSMenuItem *)item atIndex:(NSInteger)index {
   [item performSelector:@selector(_setMenu:) withObject:self];
   [_itemArray insertObject:item atIndex:index];
   [self _notifyMainMenuChanged];
}

-(NSMenuItem *)insertItemWithTitle:(NSString *)title action:(SEL)action keyEquivalent:(NSString *)keyEquivalent atIndex:(NSInteger)index {
   NSMenuItem *item=[[[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:keyEquivalent] autorelease];

   [self insertItem:item atIndex:index];

   return item;
}

-(void)setSubmenu:(NSMenu *)submenu forItem:(NSMenuItem *)item {
   [item setSubmenu:submenu];
   [self _notifyMainMenuChanged];
}

-(void)submenuAction:(id)sender {
   if(sender==nil || ![sender isKindOfClass:[NSMenuItem class]])
    return;
   NSMenuItem *item=(NSMenuItem *)sender;
   if([item submenu]!=self)
    return;
   [self popUpMenuPositioningItem:nil atLocation:[NSEvent mouseLocation] inView:nil];
}

BOOL itemIsEnabled(NSMenuItem *item);
BOOL itemIsEnabled(NSMenuItem *item) {
    if ([item isSeparatorItem])
        return NO;
    if ([item hasSubmenu] && ([item action] == NULL || [item action] == @selector(submenuAction:)))
        return YES;

    BOOL enabled=NO;
    
    if([item action]!=NULL){
        id target = (NSApp != nil)
            ? [NSApp targetForAction:[item action] to:[item target] from:nil]
            : [item target];
        
        if ((target == nil) || ![target respondsToSelector:[item action]]) {
            enabled = NO;
        } else if ([target respondsToSelector:@selector(validateMenuItem:)]) {
            enabled = [target validateMenuItem:item];
        } else if ([target respondsToSelector:@selector(validateUserInterfaceItem:)]) { // New validation scheme
            enabled = (BOOL)[(id<NSUserInterfaceValidations>)target validateUserInterfaceItem:item];
        } else {
            enabled = YES;
        }
    } 

    return enabled;
}

-(void)_updateDirectItemsOnly {
    if ([_delegate respondsToSelector:@selector(menuNeedsUpdate:)]) {
        [_delegate menuNeedsUpdate:self];
    }
    if ([_delegate respondsToSelector:@selector(menuWillOpen:)]) {
        [_delegate menuWillOpen:self];
    }

    NSInteger i,count=[_itemArray count];
    for(i=0;i<count;i++){
        NSMenuItem *item=[_itemArray objectAtIndex:i];
        if(_autoenablesItems){
            BOOL enabled = itemIsEnabled(item) ? YES : NO;
            BOOL currentlyEnabled = [item isEnabled] ? YES : NO;
            if(enabled!=currentlyEnabled && ![item _binderForBinding:@"enabled" create:NO]){
                [item setEnabled:enabled];
            }
        }
    }
}

-(void)update {
    if ([_delegate respondsToSelector:@selector(menuNeedsUpdate:)]) {
        [_delegate menuNeedsUpdate:self];
    }

    NSInteger i,count=[_itemArray count];
    
    for(i=0;i<count;i++){
        NSMenuItem *item=[_itemArray objectAtIndex:i];
        
        if(_autoenablesItems){
            BOOL enabled = itemIsEnabled(item) ? YES : NO;
            BOOL currentlyEnabled = [item isEnabled] ? YES : NO;
            
            if(enabled!=currentlyEnabled && ![item _binderForBinding:@"enabled" create:NO]){
                [item setEnabled:enabled];
                [self itemChanged:item];
            }
        }
        
        [[item submenu] update];
    }
}

-(void)itemChanged:(NSMenuItem *)item {
    if (item == nil)
        return;
    NSUInteger idx = [_itemArray indexOfObjectIdenticalTo:item];
    NSDictionary *info = (idx != NSNotFound)
        ? [NSDictionary dictionaryWithObject:[NSNumber numberWithUnsignedInteger:idx]
                                      forKey:@"NSMenuItemIndex"]
        : nil;
    [[NSNotificationCenter defaultCenter] postNotificationName:NSMenuDidChangeItemNotification
                                                        object:self
                                                      userInfo:info];
    [self _notifyMainMenuChanged];
}

-(BOOL)_sendActionForMenuItem:(NSMenuItem *)item {
    if (item == nil)
        return NO;
    NSDictionary *info = [NSDictionary dictionaryWithObject:item forKey:@"MenuItem"];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSMenuWillSendActionNotification
                                                        object:self
                                                      userInfo:info];
    if (NSApp != nil)
        return [NSApp sendAction:[item action] to:[item target] from:item];
    id target = [item target];
    SEL action = [item action];
    if (target != nil && action != NULL && [target respondsToSelector:action]) {
        [target performSelector:action withObject:item];
        return YES;
    }
    return NO;
}

-(BOOL)performKeyEquivalent:(NSEvent *)event {
    if ([_delegate respondsToSelector:@selector(menuHasKeyEquivalent:forEvent:target:action:)]) {
        id target = nil;
        SEL action = NULL;
        if ([_delegate menuHasKeyEquivalent:self forEvent:event target:&target action:&action]) {
            if (action != NULL)
                return [NSApp sendAction:action to:target from:self];
            return YES;
        }
        return NO;
    }

    if ([_delegate respondsToSelector:@selector(menuNeedsUpdate:)])
        [_delegate menuNeedsUpdate:self];

    int       i,count=[_itemArray count];
    NSString *characters=[event charactersIgnoringModifiers];
    unsigned  modifiers=[event modifierFlags];
    BOOL      eventShift=(modifiers & NSShiftKeyMask) != 0;
    
    if (_autoenablesItems)
        [self update];
    
    for(i=0;i<count;i++){
        NSMenuItem *item=[_itemArray objectAtIndex:i];
        unsigned    rawItemMods=[item keyEquivalentModifierMask];
        unsigned    itemModifiers=rawItemMods&(NSCommandKeyMask|NSAlternateKeyMask|NSControlKeyMask);
        NSString *key=[item keyEquivalent];
        
        if([key length] > 0 && (modifiers&(NSCommandKeyMask|NSAlternateKeyMask|NSControlKeyMask))==itemModifiers){
            BOOL itemWantsShift = (rawItemMods & NSShiftKeyMask) != 0;
            if (!itemWantsShift && [key length] == 1) {
                unichar kc = [key characterAtIndex:0];
                if (kc >= 'A' && kc <= 'Z')
                    itemWantsShift = YES;
            }
            if(eventShift == itemWantsShift && [key caseInsensitiveCompare:characters] == NSOrderedSame){
                if (itemIsEnabled(item))
                    return [self _sendActionForMenuItem:item];
            }
        }
        
        if([[item submenu] performKeyEquivalent:event])
            return YES;
    }
    
    return NO;
}

-(BOOL)performClickEquivalent:(NSMenuItem *)item {
    if(_autoenablesItems)
        [self update];

    if(itemIsEnabled(item))
        return [self _sendActionForMenuItem:item];

    return NO;
}


- (void)setDelegate:(id <NSMenuDelegate>)object
{
	_delegate = object;
}

- (id<NSMenuDelegate>)delegate
{
	return _delegate;
}

-(NSString *)_name {
   return _name;
}

-(NSString *)_menuName {
   return _name;
}

-(void)_setMenuName:(NSString *)name {
   name=[name copy];
   [_name release];
   _name=name;
}

-(NSMenu *)_menuWithName:(NSString *)name {
   if([_name isEqual:name])
    return self;
   else {
    NSInteger i,count=[_itemArray count];
    
    for(i=0;i<count;i++){
     NSMenu *check=[[[_itemArray objectAtIndex:i] submenu] _menuWithName:name];
     
     if(check!=nil)
      return check;
    }
   }   
   
   return nil;
}

-(int)DBusItemID {
    return _DBusItemID;
}

-(void)setDBusItemID:(int)itemID {
    _DBusItemID=itemID;
}

-(void)setItemArray:(NSArray *)array {
   [self _setItemArray:array];
}

-(CGFloat)minimumWidth {
   return _minimumWidth;
}

-(void)setMinimumWidth:(CGFloat)value {
   _minimumWidth=value;
}

-(CGFloat)menuBarHeight {
   if([NSApp mainMenu]==self)
    return [NSAppearance _harmonyMenuBarHeight];
   return 0.0;
}

static BOOL _menuBarVisible=YES;

+(void)setMenuBarVisible:(BOOL)visible {
   _menuBarVisible=visible;
}

+(BOOL)menuBarVisible {
   return _menuBarVisible;
}

-(NSMenuItem *)highlightedItem {
   return _highlightedItem;
}

-(void)_setHighlightedItem:(NSMenuItem *)item {
   _highlightedItem=item;
}

-(void)sizeToFit {
   NSMenuView *view=[[[NSMenuView alloc] initWithMenu:self] autorelease];
   [view sizeToFit];
   [self setMinimumWidth:[view frame].size.width];
}

-(void)performActionForItemAtIndex:(NSInteger)index {
   if(index<0 || index>=(NSInteger)[_itemArray count])
    return;
   NSMenuItem *item=[_itemArray objectAtIndex:index];
   if([item isSeparatorItem] || ![item isEnabled])
    return;
   if(_autoenablesItems)
    [self update];
   if(itemIsEnabled(item))
    [self _sendActionForMenuItem:item];
}

-(void)cancelTracking {
   if(_isTracking){
    _isTracking=NO;
    return;
   }
   [self _closeTrackingWindow];
}

-(void)cancelTrackingWithoutAnimation {
   if(_isTracking){
    _isTracking=NO;
    return;
   }
   [self _closeTrackingWindow];
}

-(void)_closeTrackingWindow {
   _isTracking=NO;
   _highlightedItem=nil;
   if(_menuWindow!=nil){
    NSMenuWindow *window=_menuWindow;
    NSMenuView *view=[window menuView];
    _menuWindow=nil;
    [view setHighlightedIndex:-1];
    {
        [window orderOut:nil];
        [window close];
        [window release];
    }
   }
   if([_delegate respondsToSelector:@selector(menuDidClose:)])
    [_delegate menuDidClose:self];
}

-(BOOL)_trackWindow:(NSMenuWindow *)window {
   NSMenuView *view=[window menuView];
   NSPoint location;
   BOOL selected=NO;

   _isTracking=YES;
   _menuWindow=window;
   if([_delegate respondsToSelector:@selector(menuWillOpen:)])
    [_delegate menuWillOpen:self];

   BOOL sawUpOutside = NO;
   while(_isTracking){
    NSEvent *event=[NSApp nextEventMatchingMask:
        (NSLeftMouseDownMask|NSLeftMouseUpMask|NSLeftMouseDraggedMask|NSMouseMovedMask|
         NSRightMouseDownMask|NSKeyDownMask|NSAppKitDefinedMask)
        untilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]
        inMode:NSEventTrackingRunLoopMode dequeue:YES];

    if(event!=nil){
     NSEventType etype=[event type];
     if(etype==NSAppKitDefined && [event subtype]==NSApplicationDeactivated)
      break;
     if(etype==NSKeyDown && [event keyCode]==0x35)
      break;
    }

    location=[window convertScreenToBase:[NSEvent mouseLocation]];
    location=[view convertPoint:location fromView:nil];

    NSInteger index=[view indexOfItemAtPoint:location];
    NSMenuItem *item=(index>=0)?[_itemArray objectAtIndex:index]:nil;
    if([item isSeparatorItem])
     item=nil;
    if(item!=_highlightedItem){
     _highlightedItem=item;
     [view setHighlightedIndex:index];
     if([_delegate respondsToSelector:@selector(menu:willHighlightItem:)])
      [_delegate menu:self willHighlightItem:item];
    }

    if([window isVisible])
     [window display];

    if(event!=nil && [event type]==NSLeftMouseUp){
     if(item!=nil && [item isEnabled]){
      selected=YES;
      break;
     }
     if(!sawUpOutside){
      /* Standard macOS click-open menu: release on menu bar keeps menu open
       * so a subsequent click selects an item or dismisses it. */
      sawUpOutside=YES;
      continue;
     }
     break;
    }
    if(event!=nil && ([event type]==NSLeftMouseDown || [event type]==NSRightMouseDown) && sawUpOutside){
     if(item==nil)
      break;
    }
   }

   if(selected){
    NSInteger index=[_itemArray indexOfObjectIdenticalTo:_highlightedItem];
    _isTracking=NO;
    [self _closeTrackingWindow];
    if(index>=0)
     [self performActionForItemAtIndex:index];
   }
   else
    [self _closeTrackingWindow];

   return selected;
}

-(BOOL)_trackMenuBarItemAtIndex:(NSInteger)index withEvent:(NSEvent *)event {
   if(index<0 || index>=(NSInteger)[_itemArray count])
    return NO;
   NSMenuItem *barItem=[_itemArray objectAtIndex:index];
   NSMenu *submenu=[barItem submenu];
   if(submenu==nil)
    return NO;

   [submenu update];
   NSMenuWindow *window=[[NSMenuWindow alloc] initWithMenu:submenu];
   if(window==nil)
    return NO;

   NSMenuBarView *barView=[[[NSMenuBarView alloc] initWithMenu:self] autorelease];
   CGFloat menuBarH=[NSAppearance _harmonyMenuBarHeight];
   [barView setFrameSize:NSMakeSize([[NSScreen mainScreen] frame].size.width, menuBarH)];
   NSRect itemRect=[barView rectForMenuAtIndex:index];
   CGFloat screenHeight=[[NSScreen mainScreen] frame].size.height;
   [window setFrameTopLeftPoint:NSMakePoint(NSMinX(itemRect)+4.0,
                                            screenHeight-menuBarH)];
   [window orderFront:nil];
   return [submenu _trackWindow:window];
}

-(BOOL)popUpMenuPositioningItem:(NSMenuItem *)item atLocation:(NSPoint)location inView:(NSView *)view {
   [self update];
   NSMenuWindow *window=[[NSMenuWindow alloc] initWithMenu:self];
   if(window==nil)
    return NO;

   NSPoint screenPoint=location;
   if(view!=nil){
    NSPoint base=[view convertPoint:location toView:nil];
    screenPoint=[[view window] convertBaseToScreen:base];
   }
   if(item!=nil){
    NSMenuView *menuView=[window menuView];
    NSInteger index=[_itemArray indexOfObjectIdenticalTo:item];
    if(index>=0){
     NSRect row=[menuView rectForItemAtIndex:index];
     screenPoint.y-=[menuView frame].size.height-NSMaxY(row);
    }
   }
   [window setFrameTopLeftPoint:screenPoint];
   [window orderFront:nil];
   return [self _trackWindow:window];
}

@end
