/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
   Copyright (C) 2022-2024 Zoe Knox <zoe@ravynsoft.com>

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE. */

#import <AppKit/NSDisplay.h>
#import <AppKit/NSDraggingManager.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSColorList.h>
#import <AppKit/NSFontTypeface.h>
#import <Onyx2D/O2Font.h>
#import <AppKit/O2Font_FT.h>
#import <SkyLight/SkyLight.h>
#import <fontconfig.h>
#include <pthread.h>

static NSUInteger _displayModifierFlags = 0;

#define MENU_BAR_HEIGHT 24  // exclude from visibleFrame height

/* A20: _eventQueue is appended on the mach service thread (postEvent:)
 * while the main thread dequeues/discards it here - concurrent
 * NSMutableArray mutation corrupts the heap (pool-drain crash family,
 * R14-R22). One static lock serializes queue access; the runMode wait
 * itself stays outside the lock. */
static pthread_mutex_t _eventQueueLock = PTHREAD_MUTEX_INITIALIZER;

/* Apple exposes NSEvent.doubleClickInterval as a class method.  ravyn's
 * NSEvent.m does not implement it (that file is owned by another lane), so
 * provide the Apple-faithful value here, sourced from the same display
 * setting the double-click tracking in NSApplication uses. */
@interface NSEvent (A1DoubleClickInterval)
+ (NSTimeInterval)doubleClickInterval;
@end
@implementation NSEvent (A1DoubleClickInterval)
+ (NSTimeInterval)doubleClickInterval {
    return 0.5;
}
@end

@implementation NSDisplay

+(void)initialize {
   if(self==[NSDisplay class]){
    NSDictionary *map=[NSDictionary dictionaryWithObjectsAndKeys:
     @"Command",@"LeftControl",
     @"Alt",@"LeftAlt",
     @"Control",@"RightControl",
     @"Alt",@"RightAlt",
     nil];
    NSDictionary *modifierMapping=[NSDictionary dictionaryWithObject:map forKey:@"NSModifierFlagMapping"];

    [[NSUserDefaults standardUserDefaults] registerDefaults:modifierMapping];
   }
}

+(NSDisplay *)currentDisplay {
   return NSThreadSharedInstance(@"NSDisplay");
}

-init {
    _eventQueue=[NSMutableArray new];
    _screens = [NSMutableArray new];

    CGDirectDisplayID cgDisplays[8];
    uint32_t count = 0;
    CGDirectDisplayID mainDisplay = SLMainDisplayID();
    if(mainDisplay == 0)
        mainDisplay = CGMainDisplayID();
    CGGetActiveDisplayList(8, &cgDisplays, &count);

    // make the main display first in our screen list
    // the main display is the one that has an origin of 0,0
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(mainDisplay);
    CGColorSpaceRef cs = CGDisplayCopyColorSpace(mainDisplay);
    size_t dispW = SLDisplayPixelsWide(mainDisplay);
    size_t dispH = SLDisplayPixelsHigh(mainDisplay);
    if((dispW == 0 || dispH == 0) && mode != NULL) {
        dispW = CGDisplayModeGetWidth(mode);
        dispH = CGDisplayModeGetHeight(mode);
    }
    if(dispW == 0) dispW = 1280;
    if(dispH == 0) dispH = 800;
    NSRect frame = NSMakeRect(0, 0, (CGFloat)dispW, (CGFloat)dispH);
    NSRect visFrame = frame;
    visFrame.size.height -= MENU_BAR_HEIGHT;
    NSScreen *screen = [[[NSScreen alloc] initWithFrame:frame visibleFrame:visFrame] retain];
    [screen _propertiesFromMode:mode colorSpace:cs displayID:mainDisplay];
    CGDisplayModeRelease(mode);
    [_screens addObject:screen];

    // now add any other displays as additional screens
    for(int i = 0; i < count; ++i) {
        if(cgDisplays[i] == mainDisplay)
            continue;
        mode = CGDisplayCopyDisplayMode(cgDisplays[i]);
        cs = CGDisplayCopyColorSpace(mainDisplay);
        frame = NSMakeRect(0, 0, CGDisplayModeGetWidth(mode), CGDisplayModeGetHeight(mode));
        NSScreen *screen = [[[NSScreen alloc] initWithFrame:frame visibleFrame:frame] retain];
        [screen _propertiesFromMode:mode colorSpace:cs displayID:cgDisplays[i]];
        CGDisplayModeRelease(mode);
        [_screens addObject:screen];
    }
    
    _depth = 32;
    return self;
}

-(BOOL)isReady {
    /* Display geometry is obtained synchronously from WindowServer in -init
     * (CGMainDisplayID / CGDisplayCopyDisplayMode), so by the time this object
     * exists the connection is live.  GNUstep's original asynchronous
     * CODE_DISPLAY_INFO handshake does not exist in ravynOS. */
    return YES;
}

-(NSArray *)screens {
    return [NSArray arrayWithArray:_screens];
}

-(uint32_t)depth { return _depth; }

-(NSPasteboard *)pasteboardWithName:(NSString *)name {
   return [NSPasteboard _edenPasteboardWithName:name];
}

-(NSDraggingManager *)draggingManager {
   /* Apple: NSDisplay owns one dragging manager per display, created on
    * first use.  NSWindow's -init calls +[NSDraggingManager draggingManager]
    * (which forwards here) unconditionally; returning nil used to make the
    * following registerWindow: crash a real Cocoa app.  Apple: NSWindow's
    * internal drag-registration path, public +[NSDraggingManager
    * draggingManager] singleton behavior. */
   if(_draggingManager == nil)
      _draggingManager=[[NSDraggingManager alloc] init];
   return _draggingManager;
}

-(NSColor *)colorWithName:(NSString *)colorName {
   if([colorName isEqual:@"controlColor"])
      return [NSColor lightGrayColor];
   if([colorName isEqual:@"disabledControlTextColor"])
      return [NSColor grayColor];
   if([colorName isEqual:@"controlTextColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"menuBackgroundColor"])
      return [NSColor lightGrayColor];
   if([colorName isEqual:@"controlShadowColor"])
      return [NSColor darkGrayColor];
   if([colorName isEqual:@"selectedControlColor"])
      return [NSColor cyanColor];
   if([colorName isEqual:@"controlBackgroundColor"])
      return [NSColor whiteColor];
   if([colorName isEqual:@"controlLightHighlightColor"])
      return [NSColor lightGrayColor];

   if([colorName isEqual:@"textBackgroundColor"])
      return [NSColor whiteColor];
   if([colorName isEqual:@"textColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"menuItemTextColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"selectedMenuItemTextColor"])
      return [NSColor blackColor];
   if([colorName isEqual:@"selectedMenuItemColor"])
      return [NSColor cyanColor];
   if([colorName isEqual:@"selectedControlTextColor"])
      return [NSColor blackColor];
   
   return nil;
}

-(void)_addSystemColor:(NSColor *) result forName:(NSString *)colorName {
   NSUnimplementedMethod();
 }


-(NSTimeInterval)textCaretBlinkInterval {
   return 0.5;
}

-(void)hideCursor {
   NSUnimplementedMethod();
}

-(void)unhideCursor {
   NSUnimplementedMethod();
}

// Arrow, IBeam, HorizontalResize, VerticalResize
-(id)cursorWithName:(NSString *)name {
   NSUnimplementedMethod();
   return nil;
}

-(void)setCursor:(id)cursor {
   NSUnimplementedMethod();
}

-(NSEvent *)nextEventMatchingMask:(unsigned)mask untilDate:(NSDate *)untilDate inMode:(NSString *)mode dequeue:(BOOL)dequeue {
    NSEvent *result=nil;

    pthread_mutex_lock(&_eventQueueLock);
    NSDate *waitDate = untilDate;
    if([_eventQueue count])
        waitDate=[NSDate date];
    else {
        NSDate *cap = [NSDate dateWithTimeIntervalSinceNow:0.05];
        if(waitDate == nil || [waitDate timeIntervalSinceDate:cap] > 0)
            waitDate = cap;
    }
    /* A24-H4 (A20-owned file, marker only): queue depth on entry. */
    if(getenv("A24_TRACE") != NULL)
        NSLog(@"A24-H4 enter count=%d mask=0x%x", (int)[_eventQueue count], mask);
    pthread_mutex_unlock(&_eventQueueLock);
   
    [[NSRunLoop currentRunLoop] addInputSource:[NSApp inputSource] forMode:mode];
    [[NSRunLoop currentRunLoop] runMode:mode beforeDate:waitDate];
    [NSApp _drainPipe]; // if there are events, read one at a time
    [[NSRunLoop currentRunLoop] removeInputSource:[NSApp inputSource] forMode:mode];

    pthread_mutex_lock(&_eventQueueLock);
    while(result==nil && [_eventQueue count]>0) {
        NSEvent *check=[_eventQueue objectAtIndex:0];
    
    if(!(NSEventMaskFromType([check type])&mask)) {
         /* A24-H4: silent discard of a posted event (mask mismatch). */
         if(getenv("A24_TRACE") != NULL)
             NSLog(@"A24-H4 discard type=%d mask=0x%x", (int)[check type], mask);
         [_eventQueue removeObjectAtIndex:0];
    }
    else {
         result=[[check retain] autorelease];
         if(getenv("A24_TRACE") != NULL)
             NSLog(@"A24-H4 dequeue type=%d win=%s", (int)[result type],
                   [[result window] ? NSStringFromClass([[result window] class]) : @"nil" UTF8String]);

         NSEventType _type = [result type];
         /* A20: button down/up also move the pointer (menu tracking reads
          * +mouseLocation from the press point before any move event). */
         if(_type == NSMouseMoved || _type == NSLeftMouseDragged || _type == NSRightMouseDragged ||
            _type == NSLeftMouseDown || _type == NSLeftMouseUp ||
            _type == NSRightMouseDown || _type == NSRightMouseUp) {
             /* Apple: +[NSEvent mouseLocation] is in screen coordinates, while
              * an event's location is in its window's base coordinates. */
             NSWindow *eventWindow = [result window];
             if(eventWindow != nil)
                 pointerPos = [eventWindow convertBaseToScreen:[result locationInWindow]];
             else
                 pointerPos = [result locationInWindow];
         }

        if(dequeue)
            [_eventQueue removeObjectAtIndex:0];
       }
   }

    pthread_mutex_unlock(&_eventQueueLock);

    if(result==nil)
        result=[[[NSEvent alloc] initWithType:NSAppKitSystem location:NSMakePoint(0,0) modifierFlags:0 window:nil] autorelease];
   
    return result;
}

-(void)discardEventsMatchingMask:(unsigned)mask beforeEvent:(NSEvent *)event {
   pthread_mutex_lock(&_eventQueueLock);
   int count=[_eventQueue count];

   while(--count>=0){
    NSEvent *check=[_eventQueue objectAtIndex:count];

    if(check==event)
     break;
   }

   while(--count>=0){
    if(NSEventMaskFromType([event type])&mask)
     [_eventQueue removeObjectAtIndex:count];
   }
   pthread_mutex_unlock(&_eventQueueLock);
}

-(void)postEvent:(NSEvent *)event atStart:(BOOL)atStart {
   pthread_mutex_lock(&_eventQueueLock);
   if(atStart)
    [_eventQueue insertObject:event atIndex:0];
   else
    [_eventQueue addObject:event];
   pthread_mutex_unlock(&_eventQueueLock);
}

-(BOOL)containsAndRemovePeriodicEvents {
   pthread_mutex_lock(&_eventQueueLock);
   BOOL result=NO;
   int  count=[_eventQueue count];

   while(--count>=0){
    if([(NSEvent *)[_eventQueue objectAtIndex:count] type]==NSPeriodic){
     result=YES;
     [_eventQueue removeObjectAtIndex:count];
    }
   }

   pthread_mutex_unlock(&_eventQueueLock);
   return result;
}

-(unsigned)modifierForDefault:(NSString *)key:(unsigned)standard {
   NSDictionary *modmap=[[NSUserDefaults standardUserDefaults] dictionaryForKey:@"NSModifierFlagMapping"];
   NSString     *remap=[modmap objectForKey:key];

   if([remap isEqualToString:@"Command"])
    return NSCommandKeyMask;
   if([remap isEqualToString:@"Alt"])
    return NSAlternateKeyMask;
   if([remap isEqualToString:@"Control"])
    return NSControlKeyMask;

   return standard;
}

-(void)beep {
   NSUnimplementedMethod();
}

+(NSSet *)fontFamilyNames {
   int i;
   FcPattern *pat=FcPatternCreate();
   FcObjectSet *props=FcObjectSetBuild(FC_FAMILY, NULL);
   
   FcFontSet *set = FcFontList (O2FontSharedFontConfig(), pat, props);
   NSMutableSet* ret=[NSMutableSet set];
   
   for(i = 0; i < set->nfont; i++)
   {
      FcChar8 *family;
      if (FcPatternGetString (set->fonts[i], FC_FAMILY, 0, &family) == FcResultMatch) {
         [ret addObject:[NSString stringWithUTF8String:(char*)family]];
      }
   }
   
   FcPatternDestroy(pat);
   FcObjectSetDestroy(props);
   FcFontSetDestroy(set);
   return ret;
}

+(NSArray *)fontTypefacesForFamilyName:(NSString *)familyName {
   int i;
   FcPattern *pat=FcPatternCreate();
   FcPatternAddString(pat, FC_FAMILY, (unsigned char*)[familyName UTF8String]);
   FcObjectSet *props=FcObjectSetBuild(FC_FAMILY, FC_STYLE, FC_SLANT, FC_WIDTH, FC_WEIGHT, NULL);

   FcFontSet *set = FcFontList (O2FontSharedFontConfig(), pat, props);
   NSMutableArray* ret=[NSMutableArray array];
   
   for(i = 0; i < set->nfont; i++)
   {
      FcChar8 *typeface;
      FcPattern *p=set->fonts[i];
      if (FcPatternGetString (p, FC_STYLE, 0, &typeface) == FcResultMatch) {
         NSString* traitName=[NSString stringWithUTF8String:(char*)typeface];
         FcChar8* pattern=FcNameUnparse(p);
         NSString* name=[NSString stringWithUTF8String:(char*)pattern];
         FcStrFree(pattern);
         
         NSFontTraitMask traits=0;
         int slant, width, weight;
         
         FcPatternGetInteger(p, FC_SLANT, FC_SLANT_ROMAN, &slant);
         FcPatternGetInteger(p, FC_WIDTH, FC_WIDTH_NORMAL, &width);
         FcPatternGetInteger(p, FC_WEIGHT, 0, &weight);

         switch(slant) {
            case FC_SLANT_OBLIQUE:
            case FC_SLANT_ITALIC:
               traits|=NSItalicFontMask;
               break;
         }
         
         if(weight>FC_WEIGHT_SEMIBOLD)
            traits|=NSBoldFontMask;

         if(width<=FC_WIDTH_SEMICONDENSED)
            traits|=NSNarrowFontMask;
         else if(width>=FC_WIDTH_SEMIEXPANDED)
            traits|=NSExpandedFontMask;

        // FIXME: we should set FixedPitch (monospace) and other attrs too (see NSFontManager.h)
         
         name = [NSString stringWithFormat:@"%@-%@",
            [[[[name componentsSeparatedByString:@":"] firstObject] // strip off any 'style=XXX' stuff
            componentsSeparatedByString:@","] firstObject],         // and any multiple names
            traitName]; // and append "-Traits"
         NSFontTypeface *face=[[NSFontTypeface alloc] initWithName:name traitName:traitName traits:traits];
         [ret addObject:face];
         [face release];
      }
   }
   
   FcPatternDestroy(pat);
   FcObjectSetDestroy(props);
   FcFontSetDestroy(set);
   return ret;
}

-(NSSet *)allFontFamilyNames {
   return [[self class] fontFamilyNames];
}

-(NSArray *)fontTypefacesForFamilyName:(NSString *)name {
   return [[self class] fontTypefacesForFamilyName:name];
}

-(float)scrollerWidth {
   return 15.0;
}

-(float)doubleClickInterval {
   /* Apple: NSEvent.doubleClickInterval default is 0.5 s (host probe on the
    * MacOSX.sdk AppKit returned HOST-DOUBLECLICK=0.500000). */
   return 0.5;
}


-(int)runModalPageLayoutWithPrintInfo:(NSPrintInfo *)printInfo {
   NSUnimplementedMethod();
	return 0;
}

-(int)runModalPrintPanelWithPrintInfoDictionary:(NSMutableDictionary *)attributes {
   NSUnimplementedMethod();
   return 0;
}

-(O2Context *)graphicsPortForPrintOperationWithView:(NSView *)view printInfo:(NSPrintInfo *)printInfo pageRange:(NSRange)pageRange {
   NSUnimplementedMethod();
   return nil;
}

-(int)savePanel:(NSSavePanel *)savePanel runModalForDirectory:(NSString *)directory file:(NSString *)file {
   NSUnimplementedMethod();
   return 0;
}

-(int)openPanel:(NSOpenPanel *)openPanel runModalForDirectory:(NSString *)directory file:(NSString *)file types:(NSArray *)types {
   NSUnimplementedMethod();
   return 0;
}

-(NSPoint)mouseLocation {
    pthread_mutex_lock(&_eventQueueLock);
    NSPoint pt = pointerPos;
    pthread_mutex_unlock(&_eventQueueLock);
    return pt;
}

-(void)_setMouseLocation:(NSPoint)point {
    pthread_mutex_lock(&_eventQueueLock);
    pointerPos = point;
    pthread_mutex_unlock(&_eventQueueLock);
}

-(NSUInteger)currentModifierFlags {
    pthread_mutex_lock(&_eventQueueLock);
    NSUInteger flags = _displayModifierFlags;
    pthread_mutex_unlock(&_eventQueueLock);
    return flags;
}

-(void)_setModifierFlags:(NSUInteger)flags {
    pthread_mutex_lock(&_eventQueueLock);
    _displayModifierFlags = flags;
    pthread_mutex_unlock(&_eventQueueLock);
}

@end

void NSColorSetCatalogColor(NSString *catalogName,NSString *colorName,NSColor *color){
    NSColorList *list = [NSColorList colorListNamed:catalogName];
    if(list)
        [list setColor:color forKey:colorName];
}

NSColor *NSColorGetCatalogColor(NSString *catalogName,NSString *colorName){
    return [NSColor colorWithCatalogName:catalogName colorName:colorName];
}

#import <AppKit/NSGraphicsStyle.h>

@implementation NSGraphicsStyle (Overrides) 
-(void)drawMenuBranchArrowInRect:(NSRect)rect selected:(BOOL)selected {
    NSImage* arrow=[NSImage imageNamed:@"NSMenuArrow"];
    // ??? magic numbers
    rect.origin.y+=5;
    rect.origin.x-=2;
    [arrow drawInRect:rect fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:1.0];
}
@end
