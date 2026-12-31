/* Copyright (c) 2006-2009 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <AppKit/NSToolbarItem.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSToolbarItemView.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSDocument.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSStringDrawer.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSFontManager.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSGraphicsContext.h>
#import <Foundation/NSException.h>

NSString * const NSToolbarCustomizeToolbarItemIdentifier=@"NSToolbarCustomizeToolbarItem";
NSString * const NSToolbarFlexibleSpaceItemIdentifier=@"NSToolbarFlexibleSpaceItem";
NSString * const NSToolbarPrintItemIdentifier=@"NSToolbarPrintItem";
NSString * const NSToolbarSeparatorItemIdentifier=@"NSToolbarSeparatorItem";
NSString * const NSToolbarShowColorsItemIdentifier=@"NSToolbarShowColorsItem";
NSString * const NSToolbarShowFontsItemIdentifier=@"NSToolbarShowFontsItem";
NSString * const NSToolbarSpaceItemIdentifier=@"NSToolbarSpaceItem";

extern NSSize _NSToolbarSizeRegular;
extern NSSize _NSToolbarSizeSmall;
extern NSSize _NSToolbarIconSizeRegular;
extern NSSize _NSToolbarIconSizeSmall;

@interface NSToolbar(private)
-(NSView *)_view;
-(void)itemSizeDidChange;
-(NSDictionary *)_labelAttributes;
-(NSDictionary *)_labelAttributesForSizeMode:(NSToolbarSizeMode)sizeMode;
@end

static NSImage *EdenToolbarItemDefaultImage(void) {
   static NSImage *image = nil;
   if (image == nil)
    image = [[NSImage alloc] initWithSize:NSMakeSize(1.0, 1.0)];
   return image;
}

@implementation NSToolbarItem

extern NSSize _NSToolbarIconSizeRegular;
extern NSSize _NSToolbarIconSizeSmall;

-(void)_configureAsStandardItemIfNeeded {
   if ([_itemIdentifier isEqualToString:NSToolbarSeparatorItemIdentifier]){
    NSSize size;

    [self setLabel:@""];
    [self setPaletteLabel: NSLocalizedStringFromTableInBundle(@"Separator", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Describes a toolbar separator item")];
    [self setImage:nil];

    size = [self minSize];
    size.width = floor(size.width/2);
    [self setMinSize:size];
    size = [self maxSize];
    size.width = floor(size.width/2);
    [self setMaxSize:size];

   }
   else if ([_itemIdentifier isEqualToString:NSToolbarSpaceItemIdentifier]){
    NSSize size;

    [self setLabel:@""];
    [self setPaletteLabel: NSLocalizedStringFromTableInBundle(@"Space", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Describes a toolbar space item")];
    [self setImage:nil];

    size = [self minSize];
    size.width /= 2;
    [self setMinSize:size];
    size = [self maxSize];
    size.width /= 2;
    [self setMaxSize:size];

   }
   else if ([_itemIdentifier isEqualToString:NSToolbarFlexibleSpaceItemIdentifier]){
    NSSize size;

    [self setLabel:@""];
    [self setPaletteLabel: NSLocalizedStringFromTableInBundle(@"Flexible Space", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Describes a toolbar flexible space item")];
    [self setImage:nil];

    size = [self minSize];
    size.width = floor(size.width / 2.0);
    [self setMinSize:size];
    [self setMaxSize:NSMakeSize(20000.0, [self maxSize].height)];


   }
   else if ([_itemIdentifier isEqualToString:NSToolbarShowColorsItemIdentifier]){
    [self setLabel: NSLocalizedStringFromTableInBundle(@"Colors", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a color picker")];
    [self setPaletteLabel: NSLocalizedStringFromTableInBundle(@"Colors", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a color picker")];
    [self setTarget:[NSApplication sharedApplication]];
    [self setAction:@selector(orderFrontColorPanel:)];
    [self setImage:[NSImage imageNamed:NSToolbarShowColorsItemIdentifier]];
    [self setToolTip: NSLocalizedStringFromTableInBundle(@"Show Color Panel", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a color picker")];
   }
   else if ([_itemIdentifier isEqualToString:NSToolbarShowFontsItemIdentifier]){
    [self setLabel: NSLocalizedStringFromTableInBundle(@"Fonts", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a font picker")];
    [self setPaletteLabel: NSLocalizedStringFromTableInBundle(@"Fonts", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a font picker")];
    [self setTarget:[NSFontManager sharedFontManager]];
    [self setAction:@selector(orderFrontFontPanel:)];
    [self setImage:[NSImage imageNamed:NSToolbarShowFontsItemIdentifier]];
    [self setToolTip: NSLocalizedStringFromTableInBundle(@"Show Font Panel", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a font picker")];
   }
   else if ([_itemIdentifier isEqualToString:NSToolbarCustomizeToolbarItemIdentifier]){
    [self setLabel: NSLocalizedStringFromTableInBundle(@"Customize", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a toolbar customization dialog")];
    [self setPaletteLabel: NSLocalizedStringFromTableInBundle(@"Customize", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a toolbar customization dialog")];
    [self setTarget:nil];
    [self setAction:@selector(runToolbarCustomizationPalette:)];
    [self setImage:[NSImage imageNamed:NSToolbarCustomizeToolbarItemIdentifier]];
    [self setToolTip: NSLocalizedStringFromTableInBundle(@"Customize this toolbar.", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"Reveals a toolbar customization dialog")];
   }
   else if ([_itemIdentifier isEqualToString:NSToolbarPrintItemIdentifier]){
    [self setLabel: NSLocalizedStringFromTableInBundle(@"Print", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"")];
    [self setPaletteLabel: NSLocalizedStringFromTableInBundle(@"Print", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"")];
    [self setTarget:nil];
    [self setAction:@selector(printDocument:)];
    [self setImage:[NSImage imageNamed:NSToolbarPrintItemIdentifier]];
    [self setToolTip: NSLocalizedStringFromTableInBundle(@"Print", nil, [NSBundle bundleForClass: [NSToolbarItem class]], @"")];
   }
}

-(id)initWithItemIdentifier:(NSString *)identifier {
   _itemIdentifier=[identifier retain];
   _toolbar=nil;
   _enclosingView=[[NSToolbarItemView alloc] init];
   [_enclosingView setToolbarItem:self];
   _image=[EdenToolbarItemDefaultImage() retain];
   _label=@"";
   _paletteLabel=nil;
   _target=nil;
   _action=NULL;
   _menuFormRepresentation=nil;
   _view=nil;
   _minSize=NSMakeSize(32.0, 32.0);
   _maxSize=NSMakeSize(32.0, 32.0);
   _visibilityPriority=NSToolbarItemVisibilityPriorityStandard;
   _autovalidates=YES;
   _isEnabled=YES;
   _navigational=NO;
   _bordered=NO;
   _title=[@"" copy];
   _tag=-1;
   _possibleLabels=[[NSSet alloc] init];
   _style=0;
   _hidden=NO;
   _bezelColor=nil;
   _tintColor=nil;
   _badge=nil;

   return self;
}

-(void)dealloc {
   [_itemIdentifier release];
   _toolbar=nil;
   [_image release];
   [_label release];
   [_paletteLabel release];
   [_menuFormRepresentation release];
   [_view release];
   [_title release];
   [_possibleLabels release];
   [_bezelColor release];
   [_tintColor release];
   [_badge release];
   [super dealloc];
}

-(id)copyWithZone:(NSZone *)zone {
// FIXME: copying views, ugh
   NSToolbarItem *copy=NSCopyObject(self, 0, zone);

   copy->_itemIdentifier=[_itemIdentifier copy];
   copy->_toolbar=nil;
   copy->_image=[_image retain];
   copy->_label=[_label copy];
   copy->_paletteLabel=[_paletteLabel copy];
   copy->_toolTip=[_toolTip copy];
   copy->_menuFormRepresentation=[_menuFormRepresentation copy];
   copy->_view=[_view copy];
   copy->_title=[_title copy];
   copy->_possibleLabels=[_possibleLabels copy];
   copy->_navigational=_navigational;
   copy->_bordered=_bordered;
   copy->_isEnabled=YES;
   copy->_style=0;
   copy->_hidden=NO;
   copy->_bezelColor=nil;
   copy->_tintColor=nil;
   copy->_badge=nil;

   return copy;
}

-(NSView *)_enclosingView {
   return _enclosingView;
}

-(void)_setToolbar:(NSToolbar *)toolbar {
   _toolbar = toolbar;
}

-(NSString *)itemIdentifier {
   return _itemIdentifier;
}

-(NSToolbar *)toolbar {
   return _toolbar;
}

-(NSString *)label {
   return _label != nil ? _label : @"";
}

-(NSString *)paletteLabel {
   if (_paletteLabel != nil)
    return _paletteLabel;
   return _label != nil ? _label : @"";
}

// By default, this method returns a singleton menu item with item label as the title.  For standard items, the target, action is set.
- (NSMenuItem *)menuFormRepresentation
{
    // FIX should update standard item for action/target/label changes?
    if (_menuFormRepresentation == nil && [self label] != nil) {
        _menuFormRepresentation = [[NSMenuItem alloc] initWithTitle:[self label] action:[self action] keyEquivalent:@""];
        [_menuFormRepresentation setImage:[self image]];
        [_menuFormRepresentation setTarget:[self target]];
        [_menuFormRepresentation setRepresentedObject:self];
    }

    return _menuFormRepresentation;
}

-(NSView *)view {
   return _view;
}

-(NSSize)minSize {
   return _minSize;
}

-(NSSize)maxSize {
   return _maxSize;
}

-(NSToolbarItemVisibilityPriority)visibilityPriority {
   return _visibilityPriority;
}

-(BOOL)autovalidates {
   return _autovalidates;
}

-(BOOL)allowsDuplicatesInToolbar {
   return NO;
}

-(BOOL)isNavigational {
   return _navigational;
}

-(BOOL)isBordered {
   return _bordered && [_title length] == 0;
}

-(NSString *)title {
   return _title;
}

-(NSSet *)possibleLabels {
   return _possibleLabels;
}

-(void)_didChange {
    // Changing a toolbar item doesn't change the height of the toolbar - so this call is not helping
    // [_toolbar itemSizeDidChange];

   [_enclosingView setNeedsDisplay:YES];
}

-(void)setLabel:(NSString *)label {
// does not forward to view
   label = [label != nil ? label : @"" copy];
   [_label release];
   _label=label;
   [self _didChange];
}

-(void)setPaletteLabel:(NSString *)label {
// does not forward to view
    [_paletteLabel release];
    _paletteLabel = [label retain];
   [self _didChange];
}

-(void)setMenuFormRepresentation:(NSMenuItem *)menuItem {
// does not forward to view
   menuItem=[menuItem retain];
   [_menuFormRepresentation release];
   _menuFormRepresentation=menuItem;
}

-(void)setView:(NSView *)view {
   view=[view retain];
   [_view release];
   _view=view;
   if(view!=nil){
    _minSize=[_view frame].size;
    _maxSize=[_view frame].size;
   } else {
    _minSize=NSZeroSize;
    _maxSize=NSZeroSize;
   }
   [_enclosingView setSubview:_view];
   [self _didChange];
}

-(void)setMinSize:(NSSize)size {
   _minSize = size;
   [self _didChange];
}

-(void)setMaxSize:(NSSize)size {
   _maxSize = size;
   [self _didChange];
}

-(void)setVisibilityPriority:(NSToolbarItemVisibilityPriority)value {
   _visibilityPriority=value;
   [self _didChange];
}

-(void)setAutovalidates:(BOOL)value {
   _autovalidates=value;
}

-(void)setNavigational:(BOOL)navigational {
   _navigational=navigational;
   [self _didChange];
}

-(void)setBordered:(BOOL)bordered {
   _bordered=bordered;
   [self _didChange];
}

-(void)setTitle:(NSString *)title {
   if (title == nil)
    [NSException raise:NSInternalInconsistencyException
                format:@"Invalid parameter not satisfying: aString != nil"];
   NSString *copy = [title copy];
   [_title release];
   _title = copy;
   [self _didChange];
}

-(void)setPossibleLabels:(NSSet *)possibleLabels {
   NSSet *copy = possibleLabels ? [possibleLabels copy] : [[NSSet alloc] init];
   [_possibleLabels release];
   _possibleLabels = copy;
   [self _didChange];
}


/* The understanding is that NSToolbarItem only forwards enabled/tag/action/target/image setters and getters to the publicly settable view. The rest are managed internally.
 */

-(NSImage *)image {
   if([_view respondsToSelector:@selector(image)])
    return [(id)_view image];

   return _image;
}

-(id)target {
   if ([_view respondsToSelector:@selector(target)])
    return [(id)_view target];

   return _target;
}

-(SEL)action {
   if ([_view respondsToSelector:@selector(action)])
    return [(id)_view action];

   return _action;
}

-(NSInteger)tag {
   if ([_view respondsToSelector:@selector(tag)])
    return [(id)_view tag];

   return _tag;
}

-(BOOL)isEnabled {
   if([_view respondsToSelector:@selector(isEnabled)])
    return [(id)_view isEnabled];

   return _isEnabled;
}

-(NSString *)toolTip  {
   return _toolTip;
}

-(void)setImage:(NSImage *)image {
   image=[image retain];
   [_image release];
   _image=image;

    if([_view respondsToSelector:@selector(setImage:)]) {
        [(id)_view setImage:image];
    }
    [self _didChange];
}

-(void)setTarget:target {
   _target=target;

   if([_view respondsToSelector:@selector(setTarget:)])
    [(id)_view setTarget:target];
}

-(void)setAction:(SEL)action {
   _action=action;

   if([_view respondsToSelector:@selector(setAction:)])
    [(id)_view setAction:action];
}

-(void)setTag:(NSInteger)tag {
   _tag=tag;
   if ([_view respondsToSelector:@selector(setTag:)])
    [(id)_view setTag:tag];
}

-(void)setEnabled:(BOOL)enabled {
   _isEnabled=enabled;
   if([_view respondsToSelector:@selector(setEnabled:)]) {
    [(id)_view setEnabled:enabled];
   }
    [self _didChange];
}

-(void)setToolTip:(NSString *)tip {
   tip=[tip copy];
   [_toolTip release];
   _toolTip=tip;
}

-(NSInteger)style {
   return _style;
}

-(void)setStyle:(NSInteger)style {
   _style=style;
   [self _didChange];
}

-(BOOL)isHidden {
   return _hidden;
}

-(void)setHidden:(BOOL)hidden {
   _hidden=hidden?YES:NO;
   [self _didChange];
}

-(BOOL)isVisible {
   return _toolbar!=nil && !_hidden;
}

-(BOOL)isCollapsed {
   return NO;
}

-(NSColor *)bezelColor {
   return _bezelColor;
}

-(void)setBezelColor:(NSColor *)color {
   color=[color retain];
   [_bezelColor release];
   _bezelColor=color;
   [self _didChange];
}

-(NSColor *)tintColor {
   return _tintColor;
}

-(void)setTintColor:(NSColor *)color {
   color=[color retain];
   [_tintColor release];
   _tintColor=color;
   [self _didChange];
}

-(id)badge {
   return _badge;
}

-(void)setBadge:(id)badge {
   if(_badge==badge)
    return;
   [badge retain];
   [_badge release];
   _badge=badge;
   [self _didChange];
}

-(BOOL)validateMenuItem:(NSMenuItem *)menuItem {
   (void)menuItem;
   return NO;
}

-(void)observeValueForKeyPath:(NSString *)keyPath
                     ofObject:(id)object
                       change:(NSDictionary *)change
                      context:(void *)context {
   (void)keyPath;
   (void)object;
   (void)change;
   (void)context;
}

-(void)validate
{
    BOOL enabled = NO;

    id target=[NSApp targetForAction:[self action] to:[self target] from:nil];

    if ([self action] == nil && [self view] != nil) {
        // Views can be arbitrarily complex - so let's not try to figure out what they
        enabled = YES;
    } else if ((target == nil) || ![target respondsToSelector:[self action]]) {
        enabled = NO;
    } else if ([target respondsToSelector:@selector(validateToolbarItem:)]) {
        enabled = [target validateToolbarItem:self];
    } else if ([target respondsToSelector:@selector(validateUserInterfaceItem:)]) { // New validation scheme
        enabled = [target validateUserInterfaceItem:self];
    } else {
        enabled = YES;
    }
    if (enabled != [self isEnabled]) {
        [self setEnabled:enabled];
    }
}

-(NSSize)_labelSize {
   switch ([_toolbar displayMode]) {
    case NSToolbarDisplayModeIconOnly:
     return NSZeroSize;

    case NSToolbarDisplayModeLabelOnly:
    case NSToolbarDisplayModeIconAndLabel:
    case NSToolbarDisplayModeDefault:
    default:
     return [_label sizeWithAttributes:[_toolbar _labelAttributesForSizeMode:[_toolbar sizeMode]]];
   }

}

-(CGFloat)_standardLabelHeightForSizeMode:(NSToolbarSizeMode)sizeMode {
   NSDictionary *attrs = [_toolbar _labelAttributesForSizeMode:sizeMode];
   CGFloat h = ceil([@"Ag" sizeWithAttributes:attrs].height);
   return h > 0.0 ? h : 14.0;
}

-(CGFloat)_standardLabelHeight {
   return [self _standardLabelHeightForSizeMode:[_toolbar sizeMode]];
}

-(NSSize)sizeForSizeMode:(NSToolbarSizeMode)sizeMode displayMode:(NSToolbarDisplayMode)displayMode minSize:(NSSize)minSize maxSize:(NSSize)maxSize {
   static const CGFloat kBottomMargin = 6.0;
   static const CGFloat kLabelGap = 3.0;
   static const CGFloat kTopMargin = 3.0;
   static const CGFloat kHorizontalInset = 4.0;
   static const CGFloat kLabelHorizontalPadding = 5.0;
   NSSize result;

   switch (sizeMode) {
    case NSToolbarSizeModeSmall:
     result = _NSToolbarSizeSmall;
     break;

    case NSToolbarSizeModeRegular:
    case NSToolbarSizeModeDefault:
    default:
     result = _NSToolbarSizeRegular;
     break;
   }

   if ([self view] != nil) {
    result = [[self view] frame].size;
   }

   if (minSize.width > 0 && result.width < minSize.width)
    result.width = minSize.width;
   if (minSize.height > 0 && result.height < minSize.height)
    result.height = minSize.height;
   if (maxSize.width > 0 && result.width > maxSize.width)
    result.width = maxSize.width;
   if (maxSize.height > 0 && result.height > maxSize.height)
    result.height = maxSize.height;

   /* Add 4 pt horizontal inset on each side (8 pt gap between adjacent controls). */
   if (![_itemIdentifier isEqualToString:NSToolbarFlexibleSpaceItemIdentifier] &&
       ![_itemIdentifier isEqualToString:NSToolbarSpaceItemIdentifier] &&
       ![_itemIdentifier isEqualToString:NSToolbarSeparatorItemIdentifier]) {
    result.width += kHorizontalInset * 2.0;
   }

   NSSize labelSize = [_label sizeWithAttributes:[_toolbar _labelAttributesForSizeMode:sizeMode]];
   CGFloat stdLabelH = [self _standardLabelHeightForSizeMode:sizeMode];
   CGFloat paddedLabelW = ([_label length] > 0) ? (ceil(labelSize.width) + kLabelHorizontalPadding * 2.0) : 0.0;

   switch (displayMode) {
    case NSToolbarDisplayModeIconOnly:
     result.height += kTopMargin * 2.0;
     break;

    case NSToolbarDisplayModeLabelOnly:
     result.height = kBottomMargin + stdLabelH + kBottomMargin;
     if (result.width < paddedLabelW)
      result.width = paddedLabelW;
     break;

    case NSToolbarDisplayModeIconAndLabel:
    case NSToolbarDisplayModeDefault:
    default:
     result.height += kBottomMargin + stdLabelH + kLabelGap + kTopMargin;
     if (result.width < paddedLabelW)
      result.width = paddedLabelW;
     break;
   }

   return result;
}

-(NSSize)sizeForSizeMode:(NSToolbarSizeMode)sizeMode displayMode:(NSToolbarDisplayMode)displayMode  {
   return [self sizeForSizeMode:sizeMode displayMode:displayMode minSize:_minSize maxSize:_maxSize];
}

-(NSSize)constrainedSize {
   return [self sizeForSizeMode:[_toolbar sizeMode] displayMode:[_toolbar displayMode] minSize:_minSize maxSize:_maxSize];
}

-(void)_setItemViewFrame:(NSRect)rect {
   [_enclosingView setFrame:rect];
}

-(CGFloat)_expandWidth:(CGFloat)width {
   if([self view]!=nil){
    return MIN(width,_maxSize.width);
   }

   if([_itemIdentifier isEqualToString:NSToolbarFlexibleSpaceItemIdentifier])
    return width;

   return [self constrainedSize].width;
}

-(void)drawInRect:(NSRect)bounds highlighted:(BOOL)highlighted {
   static const CGFloat kBottomMargin = 6.0;
   static const CGFloat kLabelGap = 3.0;
   static const CGFloat kTopMargin = 3.0;

   if([_itemIdentifier isEqualToString:NSToolbarSeparatorItemIdentifier]){
    bounds.origin.x = floor(bounds.origin.x + (bounds.size.width/2));
    bounds.size.width = 1;
    [[NSColor separatorColor] set];
    NSDottedFrameRect(bounds);

    return;
   }

   CGFloat controlBottom = bounds.origin.y + kTopMargin;
   CGFloat controlTop = NSMaxY(bounds) - kTopMargin;

   if([_toolbar displayMode]!=NSToolbarDisplayModeIconOnly){
    CGFloat stdLabelH = [self _standardLabelHeight];
    if ([_label length] > 0) {
     NSMutableDictionary *attributes=[NSMutableDictionary dictionaryWithDictionary:[_toolbar _labelAttributes]];
     NSColor *color=[self isEnabled]?[NSColor controlTextColor]:[NSColor disabledControlTextColor];

     [attributes setObject:color forKey:NSForegroundColorAttributeName];

     NSRect labelRect;
     labelRect.size=[_label sizeWithAttributes:attributes];
     labelRect.origin.x=bounds.origin.x + floor((bounds.size.width-labelRect.size.width)*0.5);
     labelRect.origin.y=bounds.origin.y + kBottomMargin;

     [_label _clipAndDrawInRect:labelRect withAttributes:attributes];
    }
    controlBottom = bounds.origin.y + kBottomMargin + stdLabelH + kLabelGap;
   }

   if([_toolbar displayMode]!=NSToolbarDisplayModeLabelOnly){
    if([self view]==nil){
     NSImage *image=[self image];
     if (image != nil) {
      NSRect imageRect;

      if([_toolbar sizeMode]==NSToolbarSizeModeSmall)
       imageRect.size=_NSToolbarIconSizeSmall;
      else
       imageRect.size=_NSToolbarIconSizeRegular;

      CGFloat availH = MAX(0.0, controlTop - controlBottom);
      imageRect.origin.x = bounds.origin.x + floor((bounds.size.width - imageRect.size.width) * 0.5);
      imageRect.origin.y = controlBottom + floor((availH - imageRect.size.height) * 0.5);

      CGFloat alpha = ![self isEnabled] ? 0.4 : (highlighted ? 0.5 : 1.0);
      [image drawInRect:imageRect fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:alpha];
     }
    }
   }
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@[0x%lx] %@ label: \"%@\" image: %@ view: %@>",
        [self class], self, _itemIdentifier, _label, [self image], _view];
}

-(id)initWithCoder:(NSCoder *)coder {
   if(![coder allowsKeyedCoding]){
    [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] requires keyed coding",[self class],sel_getName(_cmd)];
    [self release];
    return nil;
   }
   else {
    _itemIdentifier=[[coder decodeObjectForKey:@"NSToolbarItemIdentifier"] retain];

    _enclosingView=[[NSToolbarItemView alloc] init];
    [_enclosingView setToolbarItem:self];
    [self setView:[coder decodeObjectForKey:@"NSToolbarItemView"]];
    [self setTarget:[coder decodeObjectForKey:@"NSToolbarItemTarget"]];
    [self setAction:NSSelectorFromString([coder decodeObjectForKey:@"NSToolbarItemAction"])];

    [self setImage:[coder decodeObjectForKey:@"NSToolbarItemImage"]];
    [self setLabel:[coder decodeObjectForKey:@"NSToolbarItemLabel"]];
    [self setPaletteLabel:[coder decodeObjectForKey:@"NSToolbarItemPaletteLabel"]];

    _maxSize=[coder decodeSizeForKey:@"NSToolbarItemMaxSize"];
    _minSize=[coder decodeSizeForKey:@"NSToolbarItemMinSize"];
    [self setEnabled:[coder decodeBoolForKey:@"NSToolbarItemEnabled"]];
    [self setTag:[coder decodeIntForKey:@"NSToolbarItemTag"]];

    [self setAutovalidates:[coder decodeBoolForKey:@"NSToolbarItemAutovalidates"]];
    [self setToolTip:[coder decodeObjectForKey:@"NSToolbarItemToolTip"]];
    [self setVisibilityPriority:[coder decodeIntForKey:@"NSToolbarItemVisibilityPriority"]];
    _title = [@"" copy];
    _possibleLabels = [[NSSet alloc] init];
    _navigational = [coder decodeBoolForKey:@"NSToolbarItemNavigational"];
    _bordered = [coder decodeBoolForKey:@"NSToolbarItemBordered"];
    NSString *decodedTitle = [coder decodeObjectForKey:@"NSToolbarItemTitle"];
    if (decodedTitle != nil) {
     [self setTitle:decodedTitle];
    }

      /*
       NSToolbarIsUserRemovable = 1;
       */
    [self _configureAsStandardItemIfNeeded];
   }

   return self;
}
@end

@interface NSToolbarSpaceItem : NSToolbarItem
@end

@implementation NSToolbarSpaceItem
@end


@interface NSToolbarFlexibleSpaceItem : NSToolbarItem
@end

@implementation NSToolbarFlexibleSpaceItem
@end

@interface NSToolbarSeparatorItem : NSToolbarItem
@end

@implementation NSToolbarSeparatorItem
@end
