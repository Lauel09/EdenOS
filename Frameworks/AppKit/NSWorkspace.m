/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSWorkspace.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGradient.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSRaise.h>
#include "../../CoreServices/LaunchServices/LaunchServices.h"
extern void LSRecentItemsAddApplication(CFStringRef path);
#include <dlfcn.h>
#include <limits.h>
#include <os/lock.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

NSString * const NSWorkspaceWillPowerOffNotification=@"NSWorkspaceWillPowerOffNotification";
NSString * const NSWorkspaceDidWakeNotification=@"NSWorkspaceDidWakeNotification";
NSString * const NSWorkspaceWillSleepNotification=@"NSWorkspaceWillSleepNotification";
NSString * const NSWorkspaceDidActivateApplicationNotification=@"NSWorkspaceDidActivateApplicationNotification";
NSString * const NSWorkspaceDidTerminateApplicationNotification=@"NSWorkspaceDidTerminateApplicationNotification";
NSString * const NSWorkspaceDidMountNotification=@"NSWorkspaceDidMountNotification";
NSString * const NSWorkspaceDidUnmountNotification=@"NSWorkspaceDidUnmountNotification";
NSString * const NSWorkspaceApplicationKey=@"NSWorkspaceApplicationKey";
NSString * const NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification=@"NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification";
NSString * const NSWorkspaceActiveSpaceDidChangeNotification=@"NSWorkspaceActiveSpaceDidChangeNotification";
NSString * const NSWorkspaceSessionDidBecomeActiveNotification=@"NSWorkspaceSessionDidBecomeActiveNotification";
NSString * const NSWorkspaceSessionDidResignActiveNotification=@"NSWorkspaceSessionDidResignActiveNotification";

NSString * const NSWorkspaceRecycleOperation=@"recycle";

NSWorkspaceLaunchConfigurationKey const NSWorkspaceLaunchConfigurationArguments = @"NSWorkspaceLaunchConfigurationArguments";

@interface NSRunningApplication : NSObject
+ (NSRunningApplication *)currentApplication;
+ (NSRunningApplication *)runningApplicationWithProcessIdentifier:(pid_t)pid;
- (BOOL)isHidden;
- (BOOL)hide;
- (BOOL)unhide;
- (BOOL)activateWithOptions:(NSUInteger)options;
@end

@implementation NSWorkspaceOpenConfiguration

@synthesize promptsUserIfNeeded = _promptsUserIfNeeded;
@synthesize addsToRecentItems = _addsToRecentItems;
@synthesize activates = _activates;
@synthesize hides = _hides;
@synthesize hidesOthers = _hidesOthers;
@synthesize forPrinting = _forPrinting;
@synthesize createsNewApplicationInstance = _createsNewApplicationInstance;
@synthesize allowsRunningApplicationSubstitution = _allowsRunningApplicationSubstitution;
@synthesize arguments = _arguments;
@synthesize environment = _environment;
@synthesize appleEvent = _appleEvent;
@synthesize architecture = _architecture;
@synthesize requiresUniversalLinks = _requiresUniversalLinks;

+ (instancetype)configuration {
   return [[[self alloc] init] autorelease];
}

- (instancetype)init {
   self = [super init];
   if (self != nil) {
      _promptsUserIfNeeded = YES;
      _addsToRecentItems = YES;
      _activates = YES;
      _hides = NO;
      _hidesOthers = NO;
      _forPrinting = NO;
      _createsNewApplicationInstance = NO;
      _allowsRunningApplicationSubstitution = YES;
      _arguments = [[NSArray alloc] init];
      _environment = [[NSDictionary alloc] init];
      _appleEvent = nil;
      _architecture = CPU_TYPE_ANY;
      _requiresUniversalLinks = NO;
   }
   return self;
}

- (void)dealloc {
   [_arguments release];
   [_environment release];
   [_appleEvent release];
   [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
   NSWorkspaceOpenConfiguration *copy = [[[self class] allocWithZone:zone] init];
   if (copy != nil) {
      copy.promptsUserIfNeeded = _promptsUserIfNeeded;
      copy.addsToRecentItems = _addsToRecentItems;
      copy.activates = _activates;
      copy.hides = _hides;
      copy.hidesOthers = _hidesOthers;
      copy.forPrinting = _forPrinting;
      copy.createsNewApplicationInstance = _createsNewApplicationInstance;
      copy.allowsRunningApplicationSubstitution = _allowsRunningApplicationSubstitution;
      copy.arguments = _arguments;
      copy.environment = _environment;
      copy.appleEvent = _appleEvent;
      copy.architecture = _architecture;
      copy.requiresUniversalLinks = _requiresUniversalLinks;
   }
   return copy;
}

@end

@implementation NSWorkspace

+(NSWorkspace *)sharedWorkspace {
   return NSThreadSharedInstance(@"NSWorkspace");
}

-init {
   _notificationCenter=[[NSNotificationCenter alloc] init];
   return self;
}

-(NSNotificationCenter *)notificationCenter {
   return _notificationCenter;
}

-(NSImage *)iconForFile:(NSString *)path {
   if (path == nil || [path length] == 0) {
      return [self iconForFileType:nil];
   }
   BOOL isDir = NO;
   BOOL exists = [[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir];
   if (exists && isDir) {
      return [self iconForFileType:@"public.folder"];
   }
   if (exists && [[NSFileManager defaultManager] isExecutableFileAtPath:path]) {
      os_unfair_lock_lock(&g_workspace_icon_lock);
      NSImage *copy = [[_edenExecutableIconLocked() copy] autorelease];
      os_unfair_lock_unlock(&g_workspace_icon_lock);
      return copy;
   }
   return [self iconForFileType:[path pathExtension]];
}

-(NSImage *)iconForFiles:(NSArray *)array {
   NSInvalidAbstractInvocation();
   return 0;
}

static os_unfair_lock g_workspace_icon_lock = OS_UNFAIR_LOCK_INIT;
static NSMutableDictionary *g_workspace_icon_cache = nil;
static NSImage *g_workspace_generic_doc_icon = nil;

static NSImage *_edenMake32ptSymbolIcon(NSString *symbolName, NSString *desc) {
   if (symbolName == nil || [symbolName length] == 0) {
      return nil;
   }
   NSImage *base = [NSImage imageWithSystemSymbolName:symbolName accessibilityDescription:desc];
   if (base == nil) {
      return nil;
   }
   NSImageSymbolConfiguration *cfg =
      [NSImageSymbolConfiguration configurationWithPointSize:32.0 weight:NSFontWeightRegular];
   NSImage *sized = (cfg != nil) ? [base imageWithSymbolConfiguration:cfg] : base;
   if (sized == nil) {
      sized = base;
   }
   [sized setSize:NSMakeSize(32.0, 32.0)];
   [sized setTemplate:NO];
   return sized;
}

static NSImage *_edenMakeSynthesizedDocumentIcon(void) {
   const NSInteger px = 32;
   NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc]
       initWithBitmapDataPlanes:NULL
                     pixelsWide:px
                     pixelsHigh:px
                  bitsPerSample:8
                samplesPerPixel:4
                       hasAlpha:YES
                       isPlanar:NO
                 colorSpaceName:NSDeviceRGBColorSpace
                    bytesPerRow:px * 4
                   bitsPerPixel:32] autorelease];
   if (rep == nil) {
      return nil;
   }
   unsigned char *buf = [rep bitmapData];
   if (buf != NULL) {
      memset(buf, 0, (size_t)(px * px * 4));
      for (NSInteger y = 2; y < px - 2; y++) {
         for (NSInteger x = 5; x < px - 5; x++) {
            /* Cut off top-right corner for classic folded-page silhouette. */
            if (y < 9 && x > (px - 12 + y)) {
               continue;
            }
            BOOL border = (x == 5 || x == px - 6 || y == 2 || y == px - 3 ||
                           (y < 9 && x == (px - 12 + y)));
            unsigned char *p = buf + ((size_t)y * (size_t)px + (size_t)x) * 4u;
            if (border) {
               p[0] = 140; p[1] = 146; p[2] = 156; p[3] = 255;
            } else {
               p[0] = 245; p[1] = 247; p[2] = 250; p[3] = 255;
            }
         }
      }
   }
   [rep setSize:NSMakeSize(32.0, 32.0)];
   NSImage *img = [[[NSImage alloc] initWithSize:NSMakeSize(32.0, 32.0)] autorelease];
   [img addRepresentation:rep];
   return img;
}

static NSImage *g_workspace_exec_icon = nil;

static NSImage *_edenMakeExecutableIcon(void) {
   const NSInteger px = 64;
   NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc]
       initWithBitmapDataPlanes:NULL
                     pixelsWide:px
                     pixelsHigh:px
                  bitsPerSample:8
                samplesPerPixel:4
                       hasAlpha:YES
                       isPlanar:NO
                 colorSpaceName:NSDeviceRGBColorSpace
                    bytesPerRow:px * 4
                   bitsPerPixel:32] autorelease];
   if (rep == nil) {
      return nil;
   }
   NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
   if (ctx == nil) {
      return nil;
   }
   [NSGraphicsContext saveGraphicsState];
   [NSGraphicsContext setCurrentContext:ctx];
   CGContextRef cg = [ctx graphicsPort];
   CGContextScaleCTM(cg, 2.0, 2.0);
   CGContextClearRect(cg, CGRectMake(0.0, 0.0, 32.0, 32.0));
   NSRect outer = NSMakeRect(2.0, 4.25, 27.75, 24.25);
   NSBezierPath *outerPath = [NSBezierPath bezierPathWithRoundedRect:outer xRadius:2.5 yRadius:2.5];
   NSGradient *borderGradient = [[[NSGradient alloc]
       initWithStartingColor:[NSColor colorWithCalibratedRed:210.0 / 255.0
                                                       green:231.0 / 255.0
                                                        blue:238.0 / 255.0
                                                       alpha:1.0]
                 endingColor:[NSColor colorWithCalibratedRed:117.0 / 255.0
                                                       green:117.0 / 255.0
                                                        blue:116.0 / 255.0
                                                       alpha:1.0]] autorelease];
   [borderGradient drawInBezierPath:outerPath angle:-90.0];
   NSBezierPath *innerPath =
       [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(outer, 0.5, 0.5) xRadius:2.0 yRadius:2.0];
   [[NSColor colorWithCalibratedWhite:0.055 alpha:1.0] setFill];
   [innerPath fill];
   [[NSColor colorWithCalibratedWhite:0.15 alpha:1.0] setFill];
   NSRectFill(NSInsetRect(outer, 2.25, 2.25));
   NSFont *font = [NSFont systemFontOfSize:4.2];
   if (font == nil) font = [NSFont boldSystemFontOfSize:4.2];
   NSDictionary *attributes = [NSDictionary dictionaryWithObjectsAndKeys:
       font, NSFontAttributeName,
       [NSColor colorWithCalibratedRed:0.30 green:0.96 blue:0.41 alpha:1.0],
       NSForegroundColorAttributeName,
       nil];
   [@"exec" drawAtPoint:NSMakePoint(6.0, 21.15) withAttributes:attributes];
   [NSGraphicsContext restoreGraphicsState];
   [rep setSize:NSMakeSize(32.0, 32.0)];
   NSImage *image = [[[NSImage alloc] initWithSize:NSMakeSize(32.0, 32.0)] autorelease];
   [image addRepresentation:rep];
   return [image retain];
}
static NSImage *_edenExecutableIconLocked(void) {
   if (g_workspace_exec_icon == nil) {
      g_workspace_exec_icon = _edenMakeExecutableIcon();
   }
   return g_workspace_exec_icon;
}

static NSImage *_edenGenericDocumentIconLocked(void) {
   if (g_workspace_generic_doc_icon == nil) {
      NSImage *img = _edenMake32ptSymbolIcon(@"doc", @"document");
      if (img == nil) {
         img = _edenMake32ptSymbolIcon(@"doc.on.doc", @"document");
      }
      if (img == nil) {
         img = _edenMakeSynthesizedDocumentIcon();
      }
      g_workspace_generic_doc_icon = [img retain];
   }
   return g_workspace_generic_doc_icon;
}

static NSString *_edenSymbolForNormalizedFileType(NSString *norm) {
   if ([norm isEqualToString:@"public.folder"] || [norm isEqualToString:@"public.directory"]) {
      return @"folder.fill";
   }
   if ([norm isEqualToString:@"app"] ||
       [norm isEqualToString:@"com.apple.application-bundle"] ||
       [norm isEqualToString:@"com.apple.application"]) {
      return @"app.badge";
   }
   if ([norm isEqualToString:@"txt"] || [norm isEqualToString:@"text"] ||
       [norm isEqualToString:@"md"] || [norm isEqualToString:@"markdown"] ||
       [norm isEqualToString:@"rtf"] || [norm isEqualToString:@"log"] ||
       [norm isEqualToString:@"public.plain-text"] || [norm isEqualToString:@"public.utf8-plain-text"]) {
      return @"doc.text";
   }
   if ([norm isEqualToString:@"pdf"] || [norm isEqualToString:@"com.adobe.pdf"]) {
      return @"doc.richtext";
   }
   if ([norm isEqualToString:@"png"] || [norm isEqualToString:@"jpg"] ||
       [norm isEqualToString:@"jpeg"] || [norm isEqualToString:@"gif"] ||
       [norm isEqualToString:@"tif"] || [norm isEqualToString:@"tiff"] ||
       [norm isEqualToString:@"bmp"] || [norm isEqualToString:@"webp"] ||
       [norm isEqualToString:@"heic"] || [norm isEqualToString:@"public.image"] ||
       [norm isEqualToString:@"public.png"] || [norm isEqualToString:@"public.jpeg"]) {
      return @"photo";
   }
   if ([norm isEqualToString:@"mp3"] || [norm isEqualToString:@"wav"] ||
       [norm isEqualToString:@"m4a"] || [norm isEqualToString:@"flac"] ||
       [norm isEqualToString:@"aac"] || [norm isEqualToString:@"public.audio"]) {
      return @"music.note";
   }
   if ([norm isEqualToString:@"mp4"] || [norm isEqualToString:@"mov"] ||
       [norm isEqualToString:@"mkv"] || [norm isEqualToString:@"avi"] ||
       [norm isEqualToString:@"public.movie"]) {
      return @"film";
   }
   if ([norm isEqualToString:@"zip"] || [norm isEqualToString:@"tar"] ||
       [norm isEqualToString:@"gz"] || [norm isEqualToString:@"bz2"] ||
       [norm isEqualToString:@"xz"] || [norm isEqualToString:@"dmg"] ||
       [norm isEqualToString:@"public.archive"]) {
      return @"archivebox";
   }
   return nil;
}

-(NSImage *)iconForFileType:(NSString *)type {
   /* Handle HFS 4-char type codes (NSFileTypeForHFSTypeCode -> "'XXXX'"). */
   if (type != nil && [type length] == 6 &&
       [type characterAtIndex:0] == '\'' && [type characterAtIndex:5] == '\'') {
      NSString *code = [type substringWithRange:NSMakeRange(1, 4)];
      NSString *sym = nil;
      if ([code isEqualToString:@"fldr"] || [code isEqualToString:@"flrd"] ||
          [code isEqualToString:@"shfl"] || [code isEqualToString:@"macs"]) {
         sym = @"folder.fill";
      } else if ([code isEqualToString:@"APPL"] || [code isEqualToString:@"apps"]) {
         sym = @"app.badge";
      }
      NSImage *hfsImg = (sym != nil) ? _edenMake32ptSymbolIcon(sym, code) : nil;
      if (hfsImg != nil) {
         return hfsImg;
      }
      os_unfair_lock_lock(&g_workspace_icon_lock);
      NSImage *genericCopy = [[_edenGenericDocumentIconLocked() copy] autorelease];
      os_unfair_lock_unlock(&g_workspace_icon_lock);
      return genericCopy;
   }

   /* Normalize extension / UTI: strip leading dots, lowercase. */
   NSString *norm = nil;
   if (type != nil && [type length] > 0) {
      NSUInteger start = 0;
      NSUInteger len = [type length];
      while (start < len && [type characterAtIndex:start] == '.') {
         start++;
      }
      if (start < len) {
         norm = [[type substringFromIndex:start] lowercaseString];
      }
   }

   os_unfair_lock_lock(&g_workspace_icon_lock);
   if (norm != nil &&
       ([norm isEqualToString:@"public.unix-executable"] ||
        [norm isEqualToString:@"public.executable"] ||
        [norm isEqualToString:@"public.shell-script"])) {
      NSImage *execCopy = [[_edenExecutableIconLocked() copy] autorelease];
      os_unfair_lock_unlock(&g_workspace_icon_lock);
      return execCopy;
   }
   if (norm == nil || [norm length] == 0) {
      NSImage *genericCopy = [[_edenGenericDocumentIconLocked() copy] autorelease];
      os_unfair_lock_unlock(&g_workspace_icon_lock);
      return genericCopy;
   }
   if (g_workspace_icon_cache == nil) {
      g_workspace_icon_cache = [[NSMutableDictionary alloc] init];
   }
   NSImage *cached = [g_workspace_icon_cache objectForKey:norm];
   if (cached != nil) {
      NSImage *copy = [[cached copy] autorelease];
      os_unfair_lock_unlock(&g_workspace_icon_lock);
      return copy;
   }
   os_unfair_lock_unlock(&g_workspace_icon_lock);

   /* Resolve outside the lock using system symbols only.  Calling bundle
    * CFBundleDocumentTypes must not influence the resolved icon. */
   NSString *sym = _edenSymbolForNormalizedFileType(norm);
   NSImage *resolved = (sym != nil) ? _edenMake32ptSymbolIcon(sym, norm) : nil;

   os_unfair_lock_lock(&g_workspace_icon_lock);
   NSImage *existing = [g_workspace_icon_cache objectForKey:norm];
   if (existing != nil) {
      NSImage *copy = [[existing copy] autorelease];
      os_unfair_lock_unlock(&g_workspace_icon_lock);
      return copy;
   }
   if (resolved == nil) {
      resolved = _edenGenericDocumentIconLocked();
   }
   if (resolved != nil) {
      [g_workspace_icon_cache setObject:resolved forKey:norm];
   }
   NSImage *result = [[resolved copy] autorelease];
   os_unfair_lock_unlock(&g_workspace_icon_lock);
   return result;
}

-(NSString *)localizedDescriptionForType:(NSString *)type {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)filenameExtension:(NSString *)extension isValidForType:(NSString *)type {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSString *)preferredFilenameExtensionForType:(NSString *)type {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)type:(NSString *)type conformsToType:(NSString *)conformsToType {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSString *)typeOfFile:(NSString *)path error:(NSError **)error {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)openFile:(NSString *)path {
   if (path == nil || [path length] == 0)
      return NO;
   if (![[NSFileManager defaultManager] fileExistsAtPath:path])
      return NO;
   return LSOpenCFURLRef((CFURLRef)[NSURL fileURLWithPath:path], NULL) == noErr;
}

-(BOOL)openFile:(NSString *)path withApplication:(NSString *)application {
   if (path == nil || [path length] == 0 ||
       ![[NSFileManager defaultManager] fileExistsAtPath:path])
      return NO;
   if (application == nil || [application length] == 0)
      return [self openFile:path];

   NSURL *appURL = nil;
   BOOL looksLikePath = [application hasPrefix:@"/"] ||
                        [application hasSuffix:@".app"] ||
                        [application rangeOfString:@"/"].location != NSNotFound;
   if (looksLikePath) {
      if (![[NSFileManager defaultManager] fileExistsAtPath:application])
         return NO;
      appURL = [NSURL fileURLWithPath:application];
   } else {
      CFURLRef found = NULL;
      OSStatus status = LSFindApplicationForInfo(kLSUnknownCreator, NULL,
                                                 (CFStringRef)application,
                                                 NULL, &found);
      if (status != noErr || found == NULL)
         return NO;
      appURL = [(NSURL *)found autorelease];
   }

   LSLaunchURLSpec spec;
   memset(&spec, 0, sizeof(spec));
   spec.appURL = (CFURLRef)appURL;
   const void *items[1] = { (CFURLRef)[NSURL fileURLWithPath:path] };
   CFArrayRef itemURLs = CFArrayCreate(NULL, items, 1, &kCFTypeArrayCallBacks);
   if (itemURLs == NULL)
      return NO;
   spec.itemURLs = itemURLs;
   spec.launchFlags = kLSLaunchDefaults;
   OSStatus status = LSOpenFromURLSpec(&spec, NULL);
   CFRelease(itemURLs);
   return status == noErr;
}

-(BOOL)openTempFile:(NSString *)path {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)openFile:(NSString *)path fromImage:(NSImage *)image at:(NSPoint)point inView:(NSView *)view {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)openFile:(NSString *)path withApplication:(NSString *)application andDeactivate:(BOOL)deactivate {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)openURL:(NSURL *)url {
   if (url == nil)
      return NO;
   if ([url isFileURL] &&
       ![[NSFileManager defaultManager] fileExistsAtPath:[url path]])
      return NO;
   return LSOpenCFURLRef((CFURLRef)url, NULL) == noErr;
}

-(BOOL)selectFile:(NSString *)path inFileViewerRootedAtPath:(NSString *)rootedAtPath {
   NSInvalidAbstractInvocation();
   return 0;
}

-(void)slideImage:(NSImage *)image from:(NSPoint)from to:(NSPoint)to {
   NSInvalidAbstractInvocation();
}

-(BOOL)performFileOperation:(NSString *)operation source:(NSString *)source destination:(NSString *)destination files:(NSArray *)files tag:(NSInteger *)tag {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)getFileSystemInfoForPath:(NSString *)path isRemovable:(BOOL *)isRemovable isWritable:(BOOL *)isWritable isUnmountable:(BOOL *)isUnmountable description:(NSString **)description type:(NSString **)type {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)getInfoForFile:(NSString *)path application:(NSString **)application type:(NSString **)type {
   NSInvalidAbstractInvocation();
   return 0;
}

-(void)checkForRemovableMedia {
   NSInvalidAbstractInvocation();
}

-(NSArray *)mountNewRemovableMedia {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSArray *)mountedRemovableMedia {
   NSInvalidAbstractInvocation();
   return 0;
}

-(NSArray *)mountedLocalVolumePaths {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)unmountAndEjectDeviceAtPath:(NSString *)path {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)fileSystemChanged {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)userDefaultsChanged {
   NSInvalidAbstractInvocation();
   return 0;
}

-(void)noteFileSystemChanged {
   NSInvalidAbstractInvocation();
}

-(void)noteFileSystemChanged:(NSString *)path {
   NSInvalidAbstractInvocation();
}

-(void)noteUserDefaultsChanged {
   NSInvalidAbstractInvocation();
}

-(BOOL)isFilePackageAtPath:(NSString *)path {
   NSInvalidAbstractInvocation();
   return 0;
}

static NSString *_edenBundleIdentifierAtAppPath(NSString *appPath) {
   if (appPath == nil || [appPath length] == 0) {
      return nil;
   }
   NSFileManager *fm = [NSFileManager defaultManager];
   NSString *plistPath = [appPath stringByAppendingPathComponent:@"Contents/Info.plist"];
   if (![fm fileExistsAtPath:plistPath]) {
      plistPath = [appPath stringByAppendingPathComponent:@"Info.plist"];
      if (![fm fileExistsAtPath:plistPath]) {
         return nil;
      }
   }
   NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];
   if (![info isKindOfClass:[NSDictionary class]]) {
      return nil;
   }
   id bid = [info objectForKey:@"CFBundleIdentifier"];
   return [bid isKindOfClass:[NSString class]] ? (NSString *)bid : nil;
}

static NSString *_edenCanonicalBundlePath(NSString *appPath) {
   if (appPath == nil || [appPath length] == 0) {
      return nil;
   }
   char resolved[PATH_MAX];
   const char *fsPath = [appPath fileSystemRepresentation];
   if (fsPath != NULL && realpath(fsPath, resolved) != NULL) {
      return [NSString stringWithUTF8String:resolved];
   }
   return [appPath stringByStandardizingPath];
}

static void _edenAddMatchingBundleURL(NSString *appPath,
                                      NSString *bundleIdentifier,
                                      NSMutableArray *results,
                                      NSMutableSet *seenCanonicalPaths) {
   if (appPath == nil || [appPath length] == 0) {
      return;
   }
   NSString *canonical = _edenCanonicalBundlePath(appPath);
   if (canonical == nil || [canonical length] == 0 || [seenCanonicalPaths containsObject:canonical]) {
      return;
   }
   NSString *bid = _edenBundleIdentifierAtAppPath(appPath);
   if (bid != nil && [bid isEqualToString:bundleIdentifier]) {
      [seenCanonicalPaths addObject:canonical];
      NSURL *url = [NSURL fileURLWithPath:appPath];
      if (url != nil) {
         [results addObject:url];
      }
   }
}

- (NSArray *)URLsForApplicationsWithBundleIdentifier:(NSString *)bundleIdentifier {
   if (bundleIdentifier == nil || [bundleIdentifier length] == 0) {
      return [NSArray array];
   }

   NSMutableArray *results = [NSMutableArray array];
   NSMutableSet *seen = [NSMutableSet set];
   NSFileManager *fm = [NSFileManager defaultManager];

   NSArray *searchDirs = [NSArray arrayWithObjects:
      @"/Applications",
      @"/Applications/Utilities",
      @"/System/Applications",
      @"/System/Applications/Utilities",
      @"/System/Library/CoreServices",
      [NSHomeDirectory() stringByAppendingPathComponent:@"Applications"],
      nil];

   for (NSString *dir in searchDirs) {
      NSArray *entries = [fm contentsOfDirectoryAtPath:dir error:nil];
      if (entries == nil || [entries count] == 0) {
         continue;
      }
      NSArray *sorted = [entries sortedArrayUsingSelector:@selector(compare:)];
      for (NSString *entry in sorted) {
         if ([[entry pathExtension] caseInsensitiveCompare:@"app"] != NSOrderedSame) {
            continue;
         }
         NSString *candidate = [dir stringByAppendingPathComponent:entry];
         _edenAddMatchingBundleURL(candidate, bundleIdentifier, results, seen);
      }
   }

   NSBundle *mainBundle = [NSBundle mainBundle];
   if (mainBundle != nil) {
      NSString *mainID = [mainBundle bundleIdentifier];
      NSString *mainPath = [mainBundle bundlePath];
      if (mainID != nil && [mainID isEqualToString:bundleIdentifier] &&
          mainPath != nil && [mainPath length] > 0) {
         NSString *canonical = _edenCanonicalBundlePath(mainPath);
         if (canonical != nil && [canonical length] > 0 && ![seen containsObject:canonical]) {
            [seen addObject:canonical];
            NSURL *url = [NSURL fileURLWithPath:mainPath];
            if (url != nil) {
               [results addObject:url];
            }
         }
      }
   }

   return [NSArray arrayWithArray:results];
}

- (NSURL *)URLForApplicationWithBundleIdentifier:(NSString *)bundleIdentifier {
   if (bundleIdentifier == nil || [bundleIdentifier length] == 0) {
      return nil;
   }
   NSArray *urls = [self URLsForApplicationsWithBundleIdentifier:bundleIdentifier];
   return ([urls count] > 0) ? [urls objectAtIndex:0] : nil;
}

- (NSString *)absolutePathForAppBundleWithIdentifier:(NSString *)identifier {
   return [[self URLForApplicationWithBundleIdentifier:identifier] path];
}

- (NSString *)fullPathForApplication:(NSString *)appName {
   if (appName == nil || [appName length] == 0) {
      return nil;
   }

   NSFileManager *fm = [NSFileManager defaultManager];
   NSString *expanded = [appName stringByExpandingTildeInPath];
   if ([expanded isAbsolutePath]) {
      if ([fm fileExistsAtPath:expanded]) {
         return expanded;
      }
      if ([[expanded pathExtension] caseInsensitiveCompare:@"app"] != NSOrderedSame) {
         NSString *withExt = [expanded stringByAppendingString:@".app"];
         if ([fm fileExistsAtPath:withExt]) {
            return withExt;
         }
      }
      return nil;
   }

   BOOL hasAppExt = ([[appName pathExtension] caseInsensitiveCompare:@"app"] == NSOrderedSame);
   NSString *bundleName = hasAppExt ? appName : [appName stringByAppendingString:@".app"];
   NSArray *searchDirs = [NSArray arrayWithObjects:
      @"/Applications",
      @"/Applications/Utilities",
      @"/System/Applications",
      @"/System/Applications/Utilities",
      @"/System/Library/CoreServices",
      [NSHomeDirectory() stringByAppendingPathComponent:@"Applications"],
      nil];

   for (NSString *dir in searchDirs) {
      NSString *candidate = [dir stringByAppendingPathComponent:bundleName];
      if ([fm fileExistsAtPath:candidate]) {
         return candidate;
      }
   }
   return nil;
}

-(NSString *)pathForApplication:(NSString *)application {
   return [self fullPathForApplication:application];
}

-(NSArray *)launchedApplications {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)launchApplication:(NSString *)application {
   return [self launchApplication:application showIcon:YES autolaunch:NO];
}

-(BOOL)launchApplication:(NSString *)application showIcon:(BOOL)showIcon autolaunch:(BOOL)autolaunch {
   (void)showIcon;
   (void)autolaunch;
   NSString *resolvedPath = [self fullPathForApplication:application];
   if (resolvedPath == nil || [resolvedPath length] == 0) {
      return NO;
   }
   NSURL *url = [NSURL fileURLWithPath:resolvedPath];
   NSError *error = nil;
   NSRunningApplication *app = [self launchApplicationAtURL:url
                                                    options:0
                                              configuration:nil
                                                      error:&error];
   return (app != nil && error == nil);
}

typedef int (*_eden_proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize);
typedef uint32_t (*_eden_notify_post_fn)(const char *name);

static pid_t _edenFindRunningPIDForExecutablePath(NSString *execPath) {
   if (execPath == nil || [execPath length] == 0) {
      return 0;
   }
   const char *rawTarget = [execPath fileSystemRepresentation];
   if (rawTarget == NULL || rawTarget[0] == '\0') {
      return 0;
   }

   char targetCanon[PATH_MAX];
   const char *target = realpath(rawTarget, targetCanon) ? targetCanon : rawTarget;

   static _eden_proc_pidpath_fn procPidPathFn = NULL;
   static BOOL resolvedProcPidPath = NO;
   if (!resolvedProcPidPath) {
      procPidPathFn = (_eden_proc_pidpath_fn)dlsym(RTLD_DEFAULT, "proc_pidpath");
      resolvedProcPidPath = YES;
   }
   if (procPidPathFn == NULL) {
      return 0;
   }

   int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
   size_t len = 0;
   if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0) {
      return 0;
   }
   len += len / 4 + 4096;
   struct kinfo_proc *procs = (struct kinfo_proc *)malloc(len);
   if (procs == NULL) {
      return 0;
   }
   if (sysctl(mib, 4, procs, &len, NULL, 0) != 0) {
      free(procs);
      return 0;
   }

   int count = (int)(len / sizeof(struct kinfo_proc));
   pid_t bestPid = 0;
   for (int i = 0; i < count; i++) {
      pid_t p = procs[i].kp_proc.p_pid;
      if (p <= 1 || procs[i].kp_proc.p_stat == SZOMB) {
         continue;
      }
      char ppath[PATH_MAX];
      if (procPidPathFn((int)p, ppath, (uint32_t)sizeof(ppath)) <= 0) {
         continue;
      }
      char pcanon[PATH_MAX];
      const char *cmp = realpath(ppath, pcanon) ? pcanon : ppath;
      if (strcmp(cmp, target) == 0) {
         if (bestPid == 0 || p < bestPid) {
            bestPid = p;
         }
      }
   }
   free(procs);
   return bestPid;
}

static void _edenPostReopenNotification(pid_t pid) {
   if (pid <= 1) {
      return;
   }
   static _eden_notify_post_fn notifyPostFn = NULL;
   static BOOL resolvedNotifyPost = NO;
   if (!resolvedNotifyPost) {
      notifyPostFn = (_eden_notify_post_fn)dlsym(RTLD_DEFAULT, "notify_post");
      resolvedNotifyPost = YES;
   }
   if (notifyPostFn != NULL) {
      char name[96];
      snprintf(name, sizeof(name), "org.edenos.appkit.reopenApplication.%d", (int)pid);
      notifyPostFn(name);
   }
}

- (NSRunningApplication *)launchApplicationAtURL:(NSURL *)url
                                         options:(NSWorkspaceLaunchOptions)options
                                   configuration:(NSDictionary *)configuration
                                           error:(NSError **)error {
   if (url == nil || ![url isFileURL]) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:nil];
      }
      return nil;
   }

   NSString *path = [url path];
   BOOL isDir = NO;
   if (path == nil || ![[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir]) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:nil];
      }
      return nil;
   }

   NSString *execPath = path;
   if (isDir) {
      NSBundle *bundle = [NSBundle bundleWithPath:path];
      execPath = [bundle executablePath];
   }
   if (execPath == nil || access([execPath fileSystemRepresentation], X_OK) != 0) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:nil];
      }
      return nil;
   }

   Class runningAppClass = NSClassFromString(@"NSRunningApplication");
   if ((options & NSWorkspaceLaunchNewInstance) == 0) {
      pid_t existingPid = _edenFindRunningPIDForExecutablePath(execPath);
      if (existingPid > 0) {
         NSRunningApplication *existing = nil;
         if (runningAppClass != Nil) {
            if (existingPid == getpid()) {
               existing = [runningAppClass currentApplication];
            } else {
               existing = [runningAppClass runningApplicationWithProcessIdentifier:existingPid];
            }
         }
         LSRecentItemsAddApplication((CFStringRef)path);
         if (existing != nil) {
            if ((options & NSWorkspaceLaunchAndHide) != 0) {
               if ([existing respondsToSelector:@selector(hide)]) {
                  [existing hide];
               }
            } else if ((options & NSWorkspaceLaunchWithoutActivation) == 0) {
               if ([existing respondsToSelector:@selector(isHidden)] && [existing isHidden] &&
                   [existing respondsToSelector:@selector(unhide)]) {
                  [existing unhide];
               }
               if ([existing respondsToSelector:@selector(activateWithOptions:)]) {
                  [existing activateWithOptions:(1U << 1)];
               }
               _edenPostReopenNotification(existingPid);
            }
         }
         return existing;
      }
   }

   NSMutableArray *launchArgs = [NSMutableArray array];
   id cfgArgs = [configuration objectForKey:NSWorkspaceLaunchConfigurationArguments];
   if ([cfgArgs isKindOfClass:[NSArray class]]) {
      for (id item in (NSArray *)cfgArgs) {
         if ([item isKindOfClass:[NSString class]]) {
            [launchArgs addObject:item];
         }
      }
   }

   NSTask *task = [[[NSTask alloc] init] autorelease];
   [task setLaunchPath:execPath];
   [task setArguments:launchArgs];
   @try {
      [task launch];
   } @catch (NSException *ex) {
      if (error != NULL) {
         NSDictionary *info = [NSDictionary dictionaryWithObject:[ex reason] ? [ex reason] : @"Launch failed"
                                                          forKey:NSLocalizedDescriptionKey];
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:info];
      }
      return nil;
   }

   LSRecentItemsAddApplication((CFStringRef)path);
   if (runningAppClass != Nil) {
      return [runningAppClass runningApplicationWithProcessIdentifier:[task processIdentifier]];
   }
   return nil;
}

- (void)openApplicationAtURL:(NSURL *)applicationURL
               configuration:(NSWorkspaceOpenConfiguration *)configuration
           completionHandler:(void (^)(NSRunningApplication *app, NSError *error))completionHandler {
   NSWorkspaceLaunchOptions opts = NSWorkspaceLaunchDefault;
   NSMutableDictionary *launchConfig = [NSMutableDictionary dictionary];
   if (configuration != nil) {
      if ([configuration createsNewApplicationInstance]) {
         opts |= NSWorkspaceLaunchNewInstance;
      }
      if (![configuration activates]) {
         opts |= NSWorkspaceLaunchWithoutActivation;
      }
      if ([configuration hides]) {
         opts |= NSWorkspaceLaunchAndHide;
      }
      if ([configuration hidesOthers]) {
         opts |= NSWorkspaceLaunchAndHideOthers;
      }
      if ([[configuration arguments] count] > 0) {
         [launchConfig setObject:[configuration arguments]
                          forKey:NSWorkspaceLaunchConfigurationArguments];
      }
   }
   NSError *error = nil;
   NSRunningApplication *app = [self launchApplicationAtURL:applicationURL
                                                    options:opts
                                              configuration:launchConfig
                                                      error:&error];
   if (completionHandler != nil) {
      completionHandler(app, error);
   }
}

-(void)findApplications {
   NSInvalidAbstractInvocation();
}

-(NSDictionary *)activeApplication {
   NSInvalidAbstractInvocation();
   return 0;
}

-(void)hideOtherApplications {
   NSInvalidAbstractInvocation();
}

-(NSInteger)extendPowerOffBy:(NSInteger)milliseconds {
   NSInvalidAbstractInvocation();
   return 0;
}

@end

static BOOL _edenUniversalAccessBool(NSString *key) {
   if (key == nil || [key length] == 0) {
      return NO;
   }
   NSDictionary *domain =
      [[NSUserDefaults standardUserDefaults] persistentDomainForName:@"com.apple.universalaccess"];
   if (![domain isKindOfClass:[NSDictionary class]]) {
      return NO;
   }
   id val = [domain objectForKey:key];
   if ([val respondsToSelector:@selector(boolValue)]) {
      return [val boolValue];
   }
   return NO;
}

@implementation NSWorkspace (NSWorkspaceAccessibilityDisplay)

- (BOOL)accessibilityDisplayShouldDifferentiateWithoutColor {
   return _edenUniversalAccessBool(@"differentiateWithoutColor");
}

- (BOOL)accessibilityDisplayShouldIncreaseContrast {
   return _edenUniversalAccessBool(@"increaseContrast");
}

- (BOOL)accessibilityDisplayShouldReduceTransparency {
   return _edenUniversalAccessBool(@"reduceTransparency");
}

- (BOOL)accessibilityDisplayShouldInvertColors {
   return _edenUniversalAccessBool(@"whiteOnBlack");
}

- (BOOL)accessibilityDisplayShouldReduceMotion {
   return _edenUniversalAccessBool(@"reduceMotion");
}

@end

@implementation NSWorkspace (NSWorkspaceAccessibility)

- (BOOL)isVoiceOverEnabled {
   return _edenUniversalAccessBool(@"voiceOverOnOffKey");
}

- (BOOL)isSwitchControlEnabled {
   return _edenUniversalAccessBool(@"switchControlOnOffKey");
}

@end

@implementation NSWorkspace (CocotronAdditions)

- (BOOL)isFileHiddenAtPath:(NSString*)path
{
	return NO;
}

@end

