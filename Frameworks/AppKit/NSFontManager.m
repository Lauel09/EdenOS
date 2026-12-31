/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSFontManager.h>
#import <AppKit/NSFontDescriptor.h>
#import <AppKit/NSFontPanel.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSFontFamily.h>
#import <AppKit/NSFontTypeface.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSNibLoading.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSRaise.h>

NSString *const NSFontSetChangedNotification = @"NSFontSetChangedNotification";

static NSMutableDictionary *sFontManagerCollections = nil;
static NSArray *_EdenAllAvailableFontDescriptors(void);
static BOOL _EdenFontDescriptorMatches(NSFontDescriptor *candidate, NSFontDescriptor *query);

@implementation NSFontManager

static Class _fontManagerFactory;
static Class _fontPanelFactory;

+(NSFontManager *)sharedFontManager {
   NSString *name=@"NSFontManager";
   
   if(_fontManagerFactory!=Nil)
    name=NSStringFromClass(_fontManagerFactory);
   
   return NSThreadSharedInstance(name);
}

+(void)setFontManagerFactory:(Class)value {
   _fontManagerFactory=value;
}

+(void)setFontPanelFactory:(Class)value {
   _fontPanelFactory=value;
}

-(id)init {
   _panel=nil;
   _action=@selector(changeFont:);
   _selectedFont=[[NSFont userFontOfSize:0] retain];
   _isMultiple=NO;
   return self;
}

-(id)delegate {
   return _delegate;
}

-(SEL)action {
   return _action;
}

-(void)setDelegate:delegate {
   _delegate=delegate;
}

-(void)setAction:(SEL)value {
   _action=value;
}

- (NSFontAction)currentFontAction
{
    return _currentFontAction;
}

-(NSArray *)collectionNames {
   if(sFontManagerCollections==nil)
      return [NSArray array];
   return [sFontManagerCollections allKeys];
}

-(BOOL)addCollection:(NSString *)name options:(NSUInteger)options {
   (void)options;
   if([name length]==0)
      return NO;
   if(sFontManagerCollections==nil)
      sFontManagerCollections=[[NSMutableDictionary alloc] init];
   if([sFontManagerCollections objectForKey:name]!=nil)
      return NO;
   [sFontManagerCollections setObject:[NSMutableArray array] forKey:name];
   return YES;
}

-(void)addFontDescriptors:(NSArray *)descriptors toCollection:(NSString *)name {
   if([name length]==0 || descriptors==nil)
      return;
   if(sFontManagerCollections==nil)
      sFontManagerCollections=[[NSMutableDictionary alloc] init];
   NSMutableArray *collection=[sFontManagerCollections objectForKey:name];
   if(collection==nil){
      collection=[NSMutableArray array];
      [sFontManagerCollections setObject:collection forKey:name];
   }
   for(id descriptor in descriptors)
      if([collection indexOfObjectIdenticalTo:descriptor]==NSNotFound)
         [collection addObject:descriptor];
}

-(BOOL)removeCollection:(NSString *)name {
   if([name length]==0 || sFontManagerCollections==nil)
      return NO;
   BOOL existed=[sFontManagerCollections objectForKey:name]!=nil;
   [sFontManagerCollections removeObjectForKey:name];
   return existed;
}

-(NSArray *)fontDescriptorsInCollection:(NSString *)name {
   if([name length]==0 || sFontManagerCollections==nil)
      return [NSArray array];
   NSArray *collection=[sFontManagerCollections objectForKey:name];
   return collection!=nil ? [NSArray arrayWithArray:collection] : [NSArray array];
}

-(NSArray *)availableFonts {
   NSMutableArray *result=[NSMutableArray array];
   NSArray        *families=[NSFontFamily allFontFamilyNames];
   int             i,count=[families count];

   for(i=0;i<count;i++){
    NSString     *familyName=[families objectAtIndex:i];
    NSFontFamily *family=[NSFontFamily fontFamilyWithName:familyName];
    NSArray      *typefaces=[family typefaces];
    int           t,tcount=[typefaces count];

    for(t=0;t<tcount;t++){
     NSFontTypeface *typeface=[typefaces objectAtIndex:t];
     NSString       *name=[typeface name];

     [result addObject:name];
    }
   }

   return result;
}

-(NSArray *)availableFontFamilies {
   NSArray *families=[NSFontFamily allFontFamilyNames];

   if(![_delegate respondsToSelector:@selector(fontManager:willIncludeFont:)])
    return families;
   else {
    NSMutableArray *result=[NSMutableArray array];
    int             i,count=[families count];

    for(i=0;i<count;i++){
     NSString     *familyName=[families objectAtIndex:i];
     NSFontFamily *family=[NSFontFamily fontFamilyWithName:familyName];
     NSArray      *typefaces=[family typefaces];
     int           t,tcount=[typefaces count];

     for(t=0;t<tcount;t++){
      NSFontTypeface *typeface=[typefaces objectAtIndex:t];
      NSString       *name=[typeface name];

      if([_delegate fontManager:self willIncludeFont:name]){
       [result addObject:familyName];
       break;
      }
     }
    }

    return result;
   }
}

-(NSArray *)availableMembersOfFontFamily:(NSString *)familyName {
   NSMutableArray *result=[NSMutableArray array];
   NSFontFamily   *family=[NSFontFamily fontFamilyWithName:familyName];
   NSArray        *typefaces=[family typefaces];
   int             i,count=[typefaces count];

   for(i=0;i<count;i++){
    NSFontTypeface *typeface=[typefaces objectAtIndex:i];
    NSString       *name=[typeface name];
    NSString       *traitName=[typeface traitName];

	   // Callers expect an array of four objects
    [result addObject:[NSArray arrayWithObjects:name,traitName, [NSNumber numberWithInt: 0], [NSNumber numberWithInt: 0], nil]];
   }

   return result;
}

-(NSArray *)availableFontNamesMatchingFontDescriptor:(NSFontDescriptor *)descriptor {
   if(descriptor==nil)
      return [self availableFonts];
   NSMutableArray *result=[NSMutableArray array];
   for(NSFontDescriptor *candidate in _EdenAllAvailableFontDescriptors()){
      if(!_EdenFontDescriptorMatches(candidate,descriptor))
         continue;
      NSString *name=[candidate objectForKey:NSFontNameAttribute];
      if(name==nil)
         name=[descriptor objectForKey:NSFontNameAttribute];
      if(name!=nil && ![result containsObject:name])
         [result addObject:name];
   }
   return result;
}

-(NSArray *)availableFontNamesWithTraits:(NSFontTraitMask)traits {
   NSMutableArray *result=[NSMutableArray array];
   NSArray        *families=[NSFontFamily allFontFamilyNames];
   NSUInteger      i,count=[families count];

   NSFontTraitMask requiredTraits = traits & ~(NSUnboldFontMask | NSUnitalicFontMask);
   NSFontTraitMask excludedTraits = 0;
   if (traits & NSUnboldFontMask)
    excludedTraits |= NSBoldFontMask;
   if (traits & NSUnitalicFontMask)
    excludedTraits |= NSItalicFontMask;

   for(i=0;i<count;i++){
    NSString     *familyName=[families objectAtIndex:i];
    NSFontFamily *family=[NSFontFamily fontFamilyWithName:familyName];
    NSArray      *typefaces=[family typefaces];
    NSUInteger    t,tcount=[typefaces count];

    for(t=0;t<tcount;t++){
     NSFontTypeface *typeface=[typefaces objectAtIndex:t];
     NSFontTraitMask checkTraits=[typeface traits];
     if(((checkTraits & requiredTraits) == requiredTraits) &&
        ((checkTraits & excludedTraits) == 0)) {
      NSString *name=[typeface name];
      if (name != nil)
       [result addObject:name];
     }
    }
   }

   return result;
}

-(BOOL)fontNamed:(NSString *)name hasTraits:(NSFontTraitMask)traits {
	NSFont* font = [NSFont fontWithName: name size: 12];
	NSFontTraitMask fontTraits=[self traitsOfFont:font];
	return (traits & fontTraits) == traits;
}

-(NSFont *)fontWithFamily:(NSString *)familyName traits:(NSFontTraitMask)traits weight:(NSInteger)weight size:(CGFloat)size {
	// Note : weight is ignored 
	
	NSFontFamily *family=[NSFontFamily fontFamilyWithName:familyName];
	NSArray      *typefaces=[family typefaces];
	int           i,count=[typefaces count];
	NSString     *fontName=nil; 
	
	for(i=0;i<count;i++){
		NSFontTypeface *typeface=[typefaces objectAtIndex:i];
		NSFontTraitMask checkTraits=[typeface traits];
		
		if(((traits&NSItalicFontMask)==(checkTraits&NSItalicFontMask)) &&
		   ((traits&NSBoldFontMask)==(checkTraits&NSBoldFontMask))) {
			fontName = [typeface name];
			break;
		}
	}
	
	if (fontName == nil) {
		// match something!
		if ([typefaces count] > 0) {
			NSFontTypeface *typeface=[typefaces objectAtIndex:0];
			fontName = [typeface name];
		}
	}
	
	NSFont *font = nil;
	if (fontName != nil) {
		font = [NSFont fontWithName:fontName size:size];
	} else {
		NSLog(@"unable to match any font in faces '%@' of family '%@' with traits mask: %lu", typefaces, familyName, (unsigned long)traits);
	}
	
	return font;
}

-(NSInteger)weightOfFont:(NSFont *)font {
	return 5; // default to the normal weight
}

-(NSFontTraitMask)traitsOfFont:(NSFont *)font {
   NSFontTypeface *typeface=[NSFontFamily fontTypefaceWithName:[font fontName]];

   return [typeface traits];
}

-(NSString *)localizedNameForFamily:(NSString *)family face:(NSString *)face {
	if (face == nil) {
		return family;
	}
	return [NSString stringWithFormat: @"%@ %@", family, face];
}

-(void)setFontPanel:(NSFontPanel *)panel {
   panel=[panel retain];
   [_panel release];
   _panel=panel;
}

-(NSFontPanel *)fontPanel:(BOOL)create {
   if(_panel==nil && create){
    [NSBundle loadNibNamed:@"NSFontPanel" owner:self];
   }

	if(![_panel setFrameUsingName:@"NSFontPanel"]) {
		[_panel center];
	}
    [_panel setFrameAutosaveName:@"NSFontPanel"];
	
	
   [_panel setPanelFont:_selectedFont isMultiple:_isMultiple];
   return _panel;
}

-(BOOL)sendAction {
   return [NSApp sendAction:_action to:nil from:[NSFontManager sharedFontManager]];
}

-(BOOL)isEnabled {
   return [[self availableFonts] count]>0;
}

-(BOOL)isMultiple {
   return _isMultiple;
}

-(NSFont *)selectedFont {
   return _selectedFont;
}

-(void)_configureMenu:(NSMenu *)menu forFont:(NSFont *)font {
   NSArray *items=[menu itemArray];
   int      i,count=[items count];

   for(i=0;i<count;i++){
    NSMenuItem *item=[items objectAtIndex:i];

    if([item hasSubmenu])
     [self _configureMenu:[item submenu] forFont:font];
    else if(sel_isEqual([item action],@selector(addFontTrait:)) && [item target]==self){
     unsigned        tag=[item tag];
     NSFontTraitMask traits=[self traitsOfFont:font];

     if(tag&(NSItalicFontMask|NSUnitalicFontMask)){
      if(traits&NSItalicFontMask){
       [item setTag:NSUnitalicFontMask];
       [item setTitle: NSLocalizedStringFromTableInBundle(@"Unitalic", nil, [NSBundle bundleForClass: [NSFontManager class]], @"Remove the italic font trait")];
      }
      else {
       [item setTag:NSItalicFontMask];
       [item setTitle: NSLocalizedStringFromTableInBundle(@"Italic", nil, [NSBundle bundleForClass: [NSFontManager class]], @"Add the italic font trait")];
      }
     }
     if(tag&(NSBoldFontMask|NSUnboldFontMask)){
      if(traits& NSBoldFontMask){
       [item setTag:NSUnboldFontMask];
       [item setTitle: NSLocalizedStringFromTableInBundle(@"Unbold", nil, [NSBundle bundleForClass: [NSFontManager class]], @"Remove the bold font trait")];
      }
      else {
       [item setTag:NSBoldFontMask];
		[item setTitle: NSLocalizedStringFromTableInBundle(@"Bold", nil, [NSBundle bundleForClass: [NSFontManager class]], @"Add the bold font trait")];
      }
     }
    }
   }
}

-(void)setSelectedFont:(NSFont *)font isMultiple:(BOOL)flag {
   [_selectedFont autorelease];
   _selectedFont=[font retain];
   _isMultiple=flag;

   [[self fontPanel:NO] setPanelFont:font isMultiple:flag];
   [self _configureMenu:[NSApp mainMenu] forFont:font];
}

- (void)_udpdateSelectedFont
{
    if (_selectedFont) {
        NSFont *font = [self convertFont:_selectedFont];
        if (font && font != _selectedFont) {
            [self setSelectedFont:font isMultiple:_isMultiple];
        }
    }
}

-(NSFont *)convertFont:(NSFont *)font {
    
    if (font == nil) {
        return nil;
    }
    switch(_currentFontAction){
            
        case NSNoFontChangeAction:
            break;
            
        case NSViaPanelFontAction:
            font=[_panel panelConvertFont:font];
            break;
            
        case NSAddTraitFontAction:
            font=[self convertFont:font toHaveTrait:_currentTrait];
            break;
            
        case NSSizeUpFontAction:
            font=[self convertFont:font toSize:[font pointSize]+1];
            break;
            
        case NSSizeDownFontAction:{
            float ps=[font pointSize];
            if(ps>1) {
                ps-=1;
            }
            font=[self convertFont:font toSize:ps];
        }
            break;
            
        case NSHeavierFontAction:
            font=[self convertWeight:YES ofFont:font];
            break;
            
        case NSLighterFontAction:
            font=[self convertWeight:NO ofFont:font];
            break;
            
        case NSRemoveTraitFontAction:
            font=[self convertFont:font toNotHaveTrait:_currentTrait];
            break;
    }
    
    return font;
}


-(NSFont *)convertFont:(NSFont *)font toSize:(CGFloat)size {
   if(size==[font pointSize])
    return font;

   return [NSFont fontWithName:[font fontName] size:size];
}

- (BOOL)_canConvertFont:(NSFont*)font toHaveTrait: (NSFontTraitMask)addTraits
{
	NSFontFamily   *family = [NSFontFamily fontFamilyWithTypefaceName: [font fontName]];
	NSFontTypeface *typeface = [family typefaceWithName: [font fontName]];
	NSFontTraitMask traits = [typeface traits];
	
	if(addTraits & NSItalicFontMask) {
		traits |= NSItalicFontMask;
	}
	
	if(addTraits & NSBoldFontMask) {
		traits |= NSBoldFontMask;
	}
	
	if(addTraits & NSUnboldFontMask) {
		traits &= ~NSBoldFontMask;
	}
	
	if(addTraits & NSUnitalicFontMask) {
		traits &= ~NSItalicFontMask;
	}
	
	NSFontTypeface* newface = [family typefaceWithTraits:traits];
	return newface != nil;
}

-(NSFont *)convertFont:(NSFont *)font toHaveTrait:(NSFontTraitMask)addTraits {
    if (font == nil) {
        return nil;
    }

   NSFontFamily   *family=[NSFontFamily fontFamilyWithTypefaceName:[font fontName]];
   NSFontTypeface *typeface=[family typefaceWithName:[font fontName]];
   NSFontTraitMask traits=[typeface traits];
   NSFontTypeface *newface;

   if(addTraits&NSItalicFontMask)
    traits|=NSItalicFontMask;
   if(addTraits&NSBoldFontMask)
    traits|=NSBoldFontMask;
   if(addTraits&NSUnboldFontMask)
    traits&=~NSBoldFontMask;
   if(addTraits&NSUnitalicFontMask)
    traits&=~NSItalicFontMask;

   newface=[family typefaceWithTraits:traits];

	if(newface!=nil) {
		return [NSFont fontWithName:[newface name] size:[font pointSize]];
	}
   NSLog(@"%s failed, %@ %lu",sel_getName(_cmd),[font fontName],(unsigned long)addTraits);
   return font;
}

-(NSFont *)convertFont:(NSFont *)font toNotHaveTrait:(NSFontTraitMask)trait {
    if (font == nil) {
        return nil;
    }

	NSFontFamily   *family=[NSFontFamily fontFamilyWithName: [font familyName]];
	NSFontTypeface *typeface=[family typefaceWithName:[font fontName]];
	NSFontTraitMask traits=[typeface traits];
	traits &= ~trait; // remove the traits
	NSFontTypeface *newface;
		
	newface=[family typefaceWithTraits:traits];
	
	if(newface!=nil) {
		return [NSFont fontWithName:[newface name] size:[font pointSize]];
	}
	NSLog(@"%s failed, %@ %lu",sel_getName(_cmd),[font fontName],(unsigned long)trait);
	return font;
}

-(NSFont *)convertFont:(NSFont *)font toFace:(NSString *)typeface {
    if (font == nil) {
        return nil;
    }

	NSFont *convertedFont = [NSFont fontWithName: typeface size: [font pointSize]];
    if (convertedFont) {
        return convertedFont;
    }
    
    return font;
}

-(NSFont *)convertFont:(NSFont *)font toFamily:(NSString *)family {
    if (font == nil) {
        return nil;
    }

	// Get the current traits so we try and match them...
	NSFontFamily   *fontFamily=[NSFontFamily fontFamilyWithName: [font familyName]];
	NSFontTypeface *typeface=[fontFamily typefaceWithName:[font fontName]];
	NSFontTraitMask traits=[typeface traits];
	return [self fontWithFamily: family traits: traits weight: 5 size: [font pointSize]];
}

-(NSFont *)convertWeight:(BOOL)heavierNotLighter ofFont:(NSFont *)font {
    if (font == nil) {
        return nil;
    }

	NSLog(@"convertWeight: %d ofFont: %@ ignored", heavierNotLighter, font);
	return font;
}

-(NSDictionary *)convertAttributes:(NSDictionary *)attributes {
   if(attributes==nil)
      return nil;
   NSMutableDictionary *result=[NSMutableDictionary dictionaryWithDictionary:attributes];
   NSFont *font=[attributes objectForKey:NSFontAttributeName];
   if(font!=nil){
      NSFont *converted=[self convertFont:font];
      if(converted==nil)
         converted=font;
      [result setObject:converted forKey:NSFontAttributeName];
   }
   NSFont *font2=[attributes objectForKey:@"NSFont"];
   if(font2!=nil && font2!=font){
      NSFont *converted=[self convertFont:font2];
      if(converted!=nil)
         [result setObject:converted forKey:@"NSFont"];
   }
   return result;
}

-(void)addFontTrait:sender {
    _currentTrait = [sender tag];
    _currentFontAction = NSAddTraitFontAction;

    [self sendAction];
    
    [self _udpdateSelectedFont];
}

-(void)modifyFont:sender {
    _currentFontAction=[sender tag];
   
    [self sendAction];
    
    [self _udpdateSelectedFont];
}

-(void)modifyFontViaPanel:sender {
    _currentFontAction = NSViaPanelFontAction;
    
    [self sendAction];
    
    [self _udpdateSelectedFont];
}

-(void)removeFontTrait:sender {
    _currentTrait = [sender tag];
    _currentFontAction = NSRemoveTraitFontAction;
    
    [self sendAction];
    
    [self _udpdateSelectedFont];
}

-(void)orderFrontFontPanel:sender {
   [[NSFontPanel sharedFontPanel] orderFront:sender];
}

-(void)orderFrontStylesPanel:sender {
   [[self fontPanel:YES] orderFront:sender];
}

#pragma mark -
#pragma mark Font Menu Support

- (BOOL)validateMenuItem:(NSMenuItem*)item
{
	BOOL valid = YES;
	SEL action = [item action];
	if (action == @selector(addFontTrait:)) {
		NSInteger tag = [item tag];
		valid = [self _canConvertFont: [self selectedFont] toHaveTrait: tag];
	}
	return valid;
}

@end

static NSMutableDictionary *_EdenNamedFontCollections(void) {
    static NSMutableDictionary *dict = nil;
    if (dict == nil) {
        dict = [[NSMutableDictionary alloc] init];
    }
    return dict;
}

static NSArray *_EdenAllAvailableFontDescriptors(void) {
    NSArray *fontNames = [[NSFontManager sharedFontManager] availableFonts];
    NSMutableArray *result = [NSMutableArray arrayWithCapacity:[fontNames count]];
    for (NSString *fontName in fontNames) {
        NSFontDescriptor *desc = [NSFontDescriptor fontDescriptorWithName:fontName size:0.0f];
        if (desc != nil) {
            [result addObject:desc];
        }
    }
    if ([result count] == 0) {
        NSArray *families = [[NSFontManager sharedFontManager] availableFontFamilies];
        for (NSString *family in families) {
            NSFontDescriptor *desc = [NSFontDescriptor fontDescriptorWithFontAttributes:
                [NSDictionary dictionaryWithObject:family forKey:NSFontFamilyAttribute]];
            if (desc != nil) {
                [result addObject:desc];
            }
        }
    }
    return result;
}

static BOOL _EdenFontDescriptorMatches(NSFontDescriptor *candidate, NSFontDescriptor *query) {
    if (candidate == nil || query == nil)
        return NO;
    NSString *qName = [query objectForKey:NSFontNameAttribute];
    NSString *qFamily = [query objectForKey:NSFontFamilyAttribute];
    NSString *cName = [candidate objectForKey:NSFontNameAttribute];
    NSString *cFamily = [candidate objectForKey:NSFontFamilyAttribute];

    if (qName != nil) {
        if (cName != nil && [cName caseInsensitiveCompare:qName] == NSOrderedSame)
            return YES;
        return NO;
    }
    if (qFamily != nil) {
        if (cFamily != nil && [cFamily caseInsensitiveCompare:qFamily] == NSOrderedSame)
            return YES;
        if (cName != nil && [[cName lowercaseString] hasPrefix:[qFamily lowercaseString]])
            return YES;
        return NO;
    }
    return YES;
}

@implementation NSFontCollection

- (id)_initWithQueryDescriptors:(NSArray *)queries exclusions:(NSArray *)exclusions allAvailable:(BOOL)allAvailable {
    self = [super init];
    if (self != nil) {
        _queryDescriptors = [queries copy];
        _exclusionDescriptors = [exclusions copy];
        _matchesAllAvailable = allAvailable;
    }
    return self;
}

- (void)dealloc {
    [_queryDescriptors release];
    [_exclusionDescriptors release];
    [super dealloc];
}

+ (NSFontCollection *)fontCollectionWithDescriptors:(NSArray *)queryDescriptors {
    return [[[self alloc] _initWithQueryDescriptors:queryDescriptors exclusions:nil allAvailable:NO] autorelease];
}

+ (NSFontCollection *)fontCollectionWithAllAvailableDescriptors {
    return [[[self alloc] _initWithQueryDescriptors:nil exclusions:nil allAvailable:YES] autorelease];
}

+ (NSFontCollection *)fontCollectionWithLocale:(NSLocale *)locale {
    (void)locale;
    return [self fontCollectionWithAllAvailableDescriptors];
}

+ (NSFontCollection *)fontCollectionWithName:(NSFontCollectionName)name {
    return [self fontCollectionWithName:name visibility:NSFontCollectionVisibilityProcess | NSFontCollectionVisibilityUser | NSFontCollectionVisibilityComputer];
}

+ (NSFontCollection *)fontCollectionWithName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility {
    (void)visibility;
    if (name == nil)
        return nil;
    NSFontCollection *stored = [_EdenNamedFontCollections() objectForKey:name];
    if (stored != nil)
        return [[stored copy] autorelease];
    if ([name isEqualToString:@"com.apple.AllFonts"] || [name isEqualToString:@"All Fonts"])
        return [self fontCollectionWithAllAvailableDescriptors];
    if ([name isEqualToString:@"com.apple.UserFonts"] ||
        [name isEqualToString:@"com.apple.Favorites"] ||
        [name isEqualToString:@"com.apple.Recents"]) {
        return [self fontCollectionWithDescriptors:[NSArray array]];
    }
    return nil;
}

+ (NSArray *)allFontCollectionNames {
    NSMutableArray *names = [NSMutableArray arrayWithObjects:
        @"com.apple.AllFonts",
        @"com.apple.UserFonts",
        @"com.apple.Favorites",
        @"com.apple.Recents",
        nil];
    for (NSString *customName in [_EdenNamedFontCollections() allKeys]) {
        if (![names containsObject:customName]) {
            [names addObject:customName];
        }
    }
    return names;
}

+ (BOOL)showFontCollection:(NSFontCollection *)collection withName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility error:(NSError **)error {
    (void)visibility;
    (void)error;
    if (collection == nil || name == nil)
        return NO;
    [_EdenNamedFontCollections() setObject:[[collection copy] autorelease] forKey:name];
    return YES;
}

+ (BOOL)hideFontCollectionWithName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility error:(NSError **)error {
    (void)visibility;
    (void)error;
    if (name == nil)
        return NO;
    [_EdenNamedFontCollections() removeObjectForKey:name];
    return YES;
}

- (id)copyWithZone:(NSZone *)zone {
    return [[NSFontCollection allocWithZone:zone] _initWithQueryDescriptors:_queryDescriptors
                                                                 exclusions:_exclusionDescriptors
                                                               allAvailable:_matchesAllAvailable];
}

- (id)mutableCopyWithZone:(NSZone *)zone {
    return [[NSMutableFontCollection allocWithZone:zone] _initWithQueryDescriptors:_queryDescriptors
                                                                        exclusions:_exclusionDescriptors
                                                                      allAvailable:_matchesAllAvailable];
}

- (NSArray *)queryDescriptors {
    return _queryDescriptors;
}

- (NSArray *)exclusionDescriptors {
    return _exclusionDescriptors;
}

- (NSArray *)matchingDescriptors {
    return [self matchingDescriptorsWithOptions:nil];
}

- (NSArray *)matchingDescriptorsWithOptions:(NSDictionary *)options {
    (void)options;
    NSArray *all = _EdenAllAvailableFontDescriptors();
    NSMutableArray *matched = [NSMutableArray array];

    if (_matchesAllAvailable) {
        [matched addObjectsFromArray:all];
    } else if (_queryDescriptors != nil) {
        for (NSFontDescriptor *q in _queryDescriptors) {
            BOOL foundAny = NO;
            for (NSFontDescriptor *cand in all) {
                if (_EdenFontDescriptorMatches(cand, q)) {
                    if (![matched containsObject:cand])
                        [matched addObject:cand];
                    foundAny = YES;
                }
            }
            if (!foundAny && ([q objectForKey:NSFontNameAttribute] != nil || [q objectForKey:NSFontFamilyAttribute] != nil)) {
                [matched addObject:q];
            }
        }
    }

    if (_exclusionDescriptors != nil && [_exclusionDescriptors count] > 0) {
        NSMutableArray *filtered = [NSMutableArray arrayWithCapacity:[matched count]];
        for (NSFontDescriptor *cand in matched) {
            BOOL excluded = NO;
            for (NSFontDescriptor *ex in _exclusionDescriptors) {
                if (_EdenFontDescriptorMatches(cand, ex)) {
                    excluded = YES;
                    break;
                }
            }
            if (!excluded)
                [filtered addObject:cand];
        }
        return filtered;
    }

    return matched;
}

- (NSArray *)matchingDescriptorsForFamily:(NSString *)familyName {
    return [self matchingDescriptorsForFamily:familyName options:nil];
}

- (NSArray *)matchingDescriptorsForFamily:(NSString *)familyName options:(NSDictionary *)options {
    if (familyName == nil)
        return [NSArray array];
    NSFontDescriptor *familyQuery = [NSFontDescriptor fontDescriptorWithFontAttributes:
        [NSDictionary dictionaryWithObject:familyName forKey:NSFontFamilyAttribute]];
    NSArray *base = [self matchingDescriptorsWithOptions:options];
    NSMutableArray *result = [NSMutableArray array];
    for (NSFontDescriptor *cand in base) {
        if (_EdenFontDescriptorMatches(cand, familyQuery)) {
            [result addObject:cand];
        }
    }
    return result;
}

@end

@implementation NSMutableFontCollection

+ (NSMutableFontCollection *)fontCollectionWithDescriptors:(NSArray *)queryDescriptors {
    return [[[self alloc] _initWithQueryDescriptors:queryDescriptors exclusions:nil allAvailable:NO] autorelease];
}

+ (NSMutableFontCollection *)fontCollectionWithAllAvailableDescriptors {
    return [[[self alloc] _initWithQueryDescriptors:nil exclusions:nil allAvailable:YES] autorelease];
}

+ (NSMutableFontCollection *)fontCollectionWithLocale:(NSLocale *)locale {
    (void)locale;
    return [self fontCollectionWithAllAvailableDescriptors];
}

+ (NSMutableFontCollection *)fontCollectionWithName:(NSFontCollectionName)name {
    NSFontCollection *base = [NSFontCollection fontCollectionWithName:name];
    return [[base mutableCopy] autorelease];
}

+ (NSMutableFontCollection *)fontCollectionWithName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility {
    NSFontCollection *base = [NSFontCollection fontCollectionWithName:name visibility:visibility];
    return [[base mutableCopy] autorelease];
}

- (void)setQueryDescriptors:(NSArray *)descriptors {
    NSArray *copy = [descriptors copy];
    [_queryDescriptors release];
    _queryDescriptors = copy;
    _matchesAllAvailable = NO;
}

- (void)setExclusionDescriptors:(NSArray *)descriptors {
    NSArray *copy = [descriptors copy];
    [_exclusionDescriptors release];
    _exclusionDescriptors = copy;
}

- (void)addQueryForDescriptors:(NSArray *)descriptors {
    if (descriptors == nil || [descriptors count] == 0)
        return;
    NSMutableArray *updated = [NSMutableArray arrayWithArray:_queryDescriptors ?: [NSArray array]];
    for (NSFontDescriptor *d in descriptors) {
        if (![updated containsObject:d])
            [updated addObject:d];
    }
    [self setQueryDescriptors:updated];
}

- (void)removeQueryForDescriptors:(NSArray *)descriptors {
    if (descriptors == nil || _queryDescriptors == nil)
        return;
    NSMutableArray *updated = [NSMutableArray arrayWithArray:_queryDescriptors];
    [updated removeObjectsInArray:descriptors];
    [self setQueryDescriptors:updated];
}

@end
