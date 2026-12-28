/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSView.h>
#import <Foundation/NSKeyedArchiver.h>
#import <objc/runtime.h>

@interface NSView (EdenEnclosingMenuItem)
-(void)_setEnclosingMenuItem:(NSMenuItem *)item;
@end

@implementation NSMenuItem

static BOOL _usesUserKeyEquivalents=NO;
static const char kEdenNSMenuItemIdentifierKey = 0;
static const char kEdenNSMenuItemAXTitleKey = 0;
static const char kEdenNSMenuItemAXLabelKey = 0;
static const char kEdenNSMenuItemAXHelpKey = 0;
static const char kEdenNSMenuItemAXIdentifierKey = 0;
static const char kEdenNSMenuItemAXRoleKey = 0;
static const char kEdenNSMenuItemAXRoleDescriptionKey = 0;
static const char kEdenNSMenuItemAXValueKey = 0;

+(BOOL)usesUserKeyEquivalents {
   return _usesUserKeyEquivalents;
}

+(void)setUsesUserKeyEquivalents:(BOOL)value {
   _usesUserKeyEquivalents=value;
}

+(NSMenuItem *)separatorItem {
   return [[[self alloc] initWithTitle:nil action:NULL keyEquivalent:nil] autorelease];
}

-(void)encodeWithCoder:(NSCoder *)coder {
   [coder encodeObject:_title forKey:@"NSTitle"];
   [coder encodeObject:_keyEquivalent forKey:@"NSKeyEquiv"];
   [coder encodeInt:_keyEquivalentModifierMask forKey:@"NSKeyEquivModMask"];
   [coder encodeObject:_submenu forKey:@"NSSubmenu"];
   [coder encodeInt:_tag forKey:@"NSTag"];
   [coder encodeObject: NSStringFromSelector(_action) forKey: @"NSAction"];
   [coder encodeObject: _target forKey: @"NSTarget"];
   [coder encodeObject:_image forKey: @"NSImage"];
   [coder encodeBool:_hidden forKey: @"NSIsHidden"];
   NSString *identifier = [self identifier];
   if (identifier != nil)
      [coder encodeObject:identifier forKey:@"NSMenuItemIdentifier"];
}

-initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    NSString          *title=[keyed decodeObjectForKey:@"NSTitle"];
    NSString          *keyEquivalent=[keyed decodeObjectForKey:@"NSKeyEquiv"];

    SEL action = NULL;
    NSString *actionString = [coder decodeObjectForKey: @"NSAction"];
    if (actionString) {
        action = NSSelectorFromString(actionString);
    }
    [self initWithTitle:title action:action keyEquivalent:keyEquivalent];
    id target = [coder decodeObjectForKey: @"NSTarget"];
    [self setTarget: target];

    [self setKeyEquivalentModifierMask:[keyed decodeIntForKey:@"NSKeyEquivModMask"]];
    [self setSubmenu:[keyed decodeObjectForKey:@"NSSubmenu"]];
    _tag=[keyed decodeIntForKey:@"NSTag"];
    _hidden = [keyed decodeBoolForKey:@"NSIsHidden"];
    _image = [[coder decodeObjectForKey:@"NSImage"] retain];
    NSString *identifier = [keyed decodeObjectForKey:@"NSMenuItemIdentifier"];
    if (identifier != nil)
        [self setIdentifier:identifier];
   if([keyed decodeBoolForKey:@"NSIsSeparator"]){
     [_title release];
     _title=nil;
    }
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class],[coder class]];
   }

   return self;
}

-initWithTitle:(NSString *)title action:(SEL)action keyEquivalent:(NSString *)keyEquivalent {
    _title= [title copy];
   _target=nil;
   _action=action;
   _keyEquivalent=[keyEquivalent copy];
   /* Apple: -[NSMenuItem initWithTitle:action:keyEquivalent:] defaults
    * keyEquivalentModifierMask to NSCommandKeyMask (host probe:
    * HOST-KEYEQUIV-MASK=0x100000).  A 0 mask makes every key equivalent
    * unreachable because -[NSMenu performKeyEquivalent:] compares it against
    * the event's Command/Alternate flags. */
   _keyEquivalentModifierMask=NSCommandKeyMask;
   _mnemonic=@"";
   _mnemonicLocation=0;
   _submenu=nil;
   _tag=-1;
   _indentationLevel = 0;
   _enabled=YES;
   _hidden=NO;
   _highlighted=NO;
   _isAlternate=NO;
   _allowsKeyEquivalentWhenHidden=NO;
   _state=0;

   return self;
}

-init {
   return [self initWithTitle:@"NSMenuItem" action:NULL keyEquivalent:@""];
}

-(void)dealloc {
   if (_view != nil) {
      [_view _setEnclosingMenuItem:nil];
      [_view release];
      _view = nil;
   }
   [_title release];
   [_atitle release];
   [_keyEquivalent release];
   [_submenu release];
   [_image release];
   [_onStateImage release];
   [_mixedStateImage release];
   [_offStateImage release];
   [_representedObject release];
   [_toolTip release];
   [super dealloc];
}

-copyWithZone:(NSZone *)zone {
    NSMenuItem *copy=NSCopyObject(self, 0, zone);

    copy->_title=[_title copyWithZone:zone];
    copy->_atitle=[_atitle copyWithZone:zone];
    {
        NSString *identifier=[self identifier];
        if (identifier != nil)
            objc_setAssociatedObject(copy, &kEdenNSMenuItemIdentifierKey,
                [identifier copyWithZone:zone], OBJC_ASSOCIATION_COPY_NONATOMIC);
    }
    copy->_submenu=[_submenu copyWithZone:zone];
    if (_target == _submenu)
        copy->_target = copy->_submenu;
    copy->_keyEquivalent=[_keyEquivalent copyWithZone:zone];;
    copy->_image=[_image retain];
    copy->_onStateImage=[_onStateImage retain];
    copy->_mixedStateImage=[_mixedStateImage retain];
    copy->_offStateImage=[_offStateImage retain];
    copy->_representedObject=[_representedObject retain];
    copy->_view=nil;
    copy->_toolTip=[_toolTip copyWithZone:zone];
    return copy;
}

-(NSString *)identifier {
   return objc_getAssociatedObject(self, &kEdenNSMenuItemIdentifierKey);
}

-(void)setIdentifier:(NSString *)identifier {
   objc_setAssociatedObject(self, &kEdenNSMenuItemIdentifierKey, identifier,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSString *)accessibilityTitle {
   NSString *val = objc_getAssociatedObject(self, &kEdenNSMenuItemAXTitleKey);
   return val != nil ? val : _title;
}

-(void)setAccessibilityTitle:(NSString *)title {
   objc_setAssociatedObject(self, &kEdenNSMenuItemAXTitleKey, title,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSString *)accessibilityLabel {
   return objc_getAssociatedObject(self, &kEdenNSMenuItemAXLabelKey);
}

-(void)setAccessibilityLabel:(NSString *)label {
   objc_setAssociatedObject(self, &kEdenNSMenuItemAXLabelKey, label,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSString *)accessibilityHelp {
   NSString *val = objc_getAssociatedObject(self, &kEdenNSMenuItemAXHelpKey);
   return val != nil ? val : _toolTip;
}

-(void)setAccessibilityHelp:(NSString *)help {
   objc_setAssociatedObject(self, &kEdenNSMenuItemAXHelpKey, help,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSString *)accessibilityIdentifier {
   NSString *val = objc_getAssociatedObject(self, &kEdenNSMenuItemAXIdentifierKey);
   return val != nil ? val : [self identifier];
}

-(void)setAccessibilityIdentifier:(NSString *)identifier {
   objc_setAssociatedObject(self, &kEdenNSMenuItemAXIdentifierKey, identifier,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSString *)accessibilityRole {
   return objc_getAssociatedObject(self, &kEdenNSMenuItemAXRoleKey);
}

-(void)setAccessibilityRole:(NSString *)role {
   objc_setAssociatedObject(self, &kEdenNSMenuItemAXRoleKey, role,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSString *)accessibilityRoleDescription {
   return objc_getAssociatedObject(self, &kEdenNSMenuItemAXRoleDescriptionKey);
}

-(void)setAccessibilityRoleDescription:(NSString *)description {
   objc_setAssociatedObject(self, &kEdenNSMenuItemAXRoleDescriptionKey, description,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(id)accessibilityValue {
   return objc_getAssociatedObject(self, &kEdenNSMenuItemAXValueKey);
}

-(void)setAccessibilityValue:(id)value {
   objc_setAssociatedObject(self, &kEdenNSMenuItemAXValueKey, value,
      OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(NSMenu *)menu {
   return _menu;
}

-(void)_setMenu:(NSMenu *)menu {
   _menu=menu;
   _submenu.supermenu=menu;
}

-(NSString *)title {
   return _title;
}

-(NSAttributedString *)attributedTitle {
   return _atitle;
}

-(NSString *)mnemonic {
   return _mnemonic;
}

-(NSUInteger)mnemonicLocation {
   return _mnemonicLocation;
}

-(id)target {
   return _target;
}

-(SEL)action {
   return _action;
}

-(NSInteger)indentationLevel
{
    return _indentationLevel;
}

-(NSInteger)tag {
   return _tag;
}

-(NSInteger)state {
    return _state;
}

-(NSString *)keyEquivalent {
   return _keyEquivalent;
}

-(NSEventModifierFlags)keyEquivalentModifierMask {
   return _keyEquivalentModifierMask;
}

-(NSImage *)image {
    return _image;
}

-(NSImage *)onStateImage {
    return _onStateImage;
}

-(NSImage *)offStateImage {
    return _offStateImage;
}

-(NSImage *)mixedStateImage {
    return _mixedStateImage;
}

-(id)representedObject {
    return _representedObject;
}

-(BOOL)hasSubmenu {
   return (_submenu!=nil)?YES:NO;
}

-(NSMenu *)submenu {
   return _submenu;
}

-(BOOL)isSeparatorItem {
   return _title==nil;
}

-(BOOL)isEnabled {
   return _enabled;
}

-(BOOL)isHidden {
    return _hidden;
}

-(BOOL)isHiddenOrHasHiddenAncestor {
   if(_hidden)
    return YES;
   NSMenuItem *parent=[self parentItem];
   return (parent!=nil)?[parent isHiddenOrHasHiddenAncestor]:NO;
}

-(BOOL)isHighlighted {
   return _highlighted;
}

-(BOOL)isAlternate {
   return _isAlternate;
}

-(BOOL)allowsKeyEquivalentWhenHidden {
   return _allowsKeyEquivalentWhenHidden;
}

-(NSMenuItem *)parentItem {
   NSMenu *menu=[self menu];
   NSMenu *super=[menu supermenu];
   if(super!=nil){
    int i,count=[super numberOfItems];
    for(i=0;i<count;i++){
     NSMenuItem *item=[super itemAtIndex:i];
     if([item submenu]==menu)
      return item;
    }
   }
   return nil;
}

-(NSView *)view {
   return _view;
}

-(NSString *)toolTip {
   return _toolTip;
}

-(void)setTitle:(NSString *)title {
    title=[title copy];
    [_title release];
    _title=title;
    if (_menu != nil) [_menu itemChanged:self];
}

-(void)setAttributedTitle:(NSAttributedString *)title {
   title=[title copy];
   [_atitle release];
   _atitle=title;
    [self setTitle: [title string]];
}

-(void)setTitleWithMnemonic:(NSString *)mnemonic {
   mnemonic=[mnemonic copy];
   [_mnemonic release];
   _mnemonic=mnemonic;
}

-(void)setMnemonicLocation:(NSUInteger)location {
   _mnemonicLocation=location;
}

-(void)setTarget:(id)target {
   _target=target;
}

-(void)setAction:(SEL)action {
   _action=action;
}

-(void)setIndentationLevel:(NSInteger)indentationLevel
{
    _indentationLevel = indentationLevel;
}

-(void)setTag:(NSInteger)tag {
   _tag=tag;
}

-(void)setState:(NSInteger)state {
    if (_state != state) {
        _state = state;
        if (_menu != nil) [_menu itemChanged:self];
    }
}

-(void)setKeyEquivalent:(NSString *)keyEquivalent {
   keyEquivalent=[keyEquivalent copy];
   [_keyEquivalent release];
   _keyEquivalent=keyEquivalent;
   if (_menu != nil) [_menu itemChanged:self];
}

-(void)setKeyEquivalentModifierMask:(NSEventModifierFlags)mask {
   if (_keyEquivalentModifierMask != mask) {
       _keyEquivalentModifierMask=mask;
       if (_menu != nil) [_menu itemChanged:self];
   }
}

-(void)setImage:(NSImage *)image {
   image=[image retain];
    [_image release];
    _image = image;
}

-(void)setOnStateImage:(NSImage *)image {
    [_onStateImage release];
    _onStateImage = [image retain];
}

-(void)setOffStateImage:(NSImage *)image {
    [_offStateImage release];
    _offStateImage = [image retain];
}

-(void)setMixedStateImage:(NSImage *)image {
    [_mixedStateImage release];
    _mixedStateImage = [image retain];
}

-(void)setRepresentedObject:(id)object {
    [_representedObject release];
    _representedObject = [object retain];
}

-(void)setSubmenu:(NSMenu *)submenu {
   NSMenu *oldSubmenu=_submenu;
   if(oldSubmenu==submenu){
    [submenu setSupermenu:_menu];
    return;
   }
   [oldSubmenu setSupermenu:nil];
   _submenu=[submenu retain];
   [_submenu setSupermenu:_menu];
   if(_submenu!=nil){
    if(_action==NULL)
     _action=@selector(submenuAction:);
    if(_target==nil || _target==oldSubmenu)
     _target=_submenu;
   } else {
    if(_target==oldSubmenu)
     _target=nil;
    if(_action==@selector(submenuAction:))
     _action=NULL;
   }
   [oldSubmenu release];
   if (_menu != nil) [_menu itemChanged:self];
}

-(void)setEnabled:(BOOL)flag {
   if (_enabled != flag) {
       _enabled=flag;
       if (_menu != nil) [_menu itemChanged:self];
   }
}

-(void)setHidden:(BOOL)flag {
   if (_hidden != flag) {
       _hidden=flag;
       if (_menu != nil) [_menu itemChanged:self];
   }
}

+(NSDictionary *)keyNames {
   static NSDictionary *shared=nil;

   if(shared==nil){
    NSBundle *bundle=[NSBundle bundleForClass:self];
    NSString *path=[bundle pathForResource:@"NSMenu" ofType:@"plist"];

    shared=[[NSDictionary alloc] initWithContentsOfFile:path];
   }

   return shared;
}

-(NSString *)_scanModifierMapFor:(NSString *)key longForm:(BOOL)longForm {
   NSDictionary *modmap=[[NSUserDefaults standardUserDefaults]
      dictionaryForKey:@"NSModifierFlagMapping"];

   if([[modmap objectForKey:@"LeftControl"] isEqual:key])
    return longForm?@"LCtrl+":@"Ctrl+";
   else if([[modmap objectForKey:@"LeftAlt"] isEqual:key])
    return longForm?@"LAlt+":@"Alt+";
   else if([[modmap objectForKey:@"RightAlt"] isEqual:key])
    return longForm?@"RAlt+":@"Alt+";
   else if([[modmap objectForKey:@"RightControl"] isEqual:key])
    return longForm?@"RCtrl+":@"Ctrl+";
   else {
    if([key isEqualToString:@"Alt"]){
     if([[modmap objectForKey:@"LeftAlt"] length]==0)
      return longForm?@"LAlt+":@"Alt+";

     if([[modmap objectForKey:@"RightAlt"] length]==0)
      return longForm?@"RAlt+":@"Alt+";
    }
    return nil;
   }
}

-(NSString *)_keyEquivalentDescription {
   NSString     *result=@"";
   NSString     *uppercaseKey=[_keyEquivalent uppercaseString];
   NSString     *lowercaseKey=[_keyEquivalent lowercaseString];
   NSDictionary *keyNames=[[self class] keyNames];
   NSString     *keyName;
   NSString     *command=nil,*alt=nil;
   if(![_keyEquivalent isEqualToString:lowercaseKey]) // [key isEqualToString:uppercaseKey] doesn't work for numbers
    result=@"Shift+";

   if(_keyEquivalentModifierMask&NSCommandKeyMask)
    if((command=[self _scanModifierMapFor:@"Command" longForm:NO])==nil)
     return @"";

   if(_keyEquivalentModifierMask&NSAlternateKeyMask)
    if((alt=[self _scanModifierMapFor:@"Alt" longForm:NO])==nil)
     return @"";

   if([command isEqualToString:alt]){
    command=[self _scanModifierMapFor:@"Command" longForm:YES];
    alt=[self _scanModifierMapFor:@"Alt" longForm:YES];
   }

   if(command!=nil)
    result=[result stringByAppendingString:command];
   if(alt!=nil)
    result=[result stringByAppendingString:alt];

   if((keyName=[keyNames objectForKey:_keyEquivalent])==nil)
    keyName=uppercaseKey;

   result=[result stringByAppendingString:keyName];

   return result;
}

-(int)DBusItemID {
    return _DBusItemID;
}

-(void)setAlternate:(BOOL)flag {
   _isAlternate=flag;
}

-(void)setAllowsKeyEquivalentWhenHidden:(BOOL)flag {
   _allowsKeyEquivalentWhenHidden=flag;
}

-(void)setView:(NSView *)view {
   if(_view!=view){
    [_view _setEnclosingMenuItem:nil];
    [_view release];
    _view=[view retain];
    [_view _setEnclosingMenuItem:self];
   }
}

-(void)setToolTip:(NSString *)toolTip {
   toolTip=[toolTip copy];
   [_toolTip release];
   _toolTip=toolTip;
}

-(void)_setHighlighted:(BOOL)flag {
   _highlighted=flag;
}

-(void)setDBusItemID:(int)tag {
    _DBusItemID = tag;
}

-(NSString *)description {
    return [NSString stringWithFormat:@"<%@[0x%x]: title: %@ action: %@ hasSubmenu: %@>",
        [self class],self,[self title],NSStringFromSelector(_action),([self hasSubmenu] ? @"YES" : @"NO")];
}

@end
