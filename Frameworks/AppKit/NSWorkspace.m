/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSWorkspace.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSRaise.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

NSString * const NSWorkspaceWillPowerOffNotification=@"NSWorkspaceWillPowerOffNotification";
NSString * const NSWorkspaceDidWakeNotification=@"NSWorkspaceDidWakeNotification";
NSString * const NSWorkspaceWillSleepNotification=@"NSWorkspaceWillSleepNotification";
NSString * const NSWorkspaceScreensDidSleepNotification=@"NSWorkspaceScreensDidSleepNotification";
NSString * const NSWorkspaceScreensDidWakeNotification=@"NSWorkspaceScreensDidWakeNotification";
NSString * const NSWorkspaceDidActivateApplicationNotification=@"NSWorkspaceDidActivateApplicationNotification";
NSString * const NSWorkspaceDidDeactivateApplicationNotification=@"NSWorkspaceDidDeactivateApplicationNotification";
NSString * const NSWorkspaceDidTerminateApplicationNotification=@"NSWorkspaceDidTerminateApplicationNotification";
NSString * const NSWorkspaceDidMountNotification=@"NSWorkspaceDidMountNotification";
NSString * const NSWorkspaceDidUnmountNotification=@"NSWorkspaceDidUnmountNotification";
NSString * const NSWorkspaceApplicationKey=@"NSWorkspaceApplicationKey";
NSString * const NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification=@"NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification";
NSString * const NSWorkspaceActiveSpaceDidChangeNotification=@"NSWorkspaceActiveSpaceDidChangeNotification";
NSString * const NSWorkspaceSessionDidBecomeActiveNotification=@"NSWorkspaceSessionDidBecomeActiveNotification";
NSString * const NSWorkspaceSessionDidResignActiveNotification=@"NSWorkspaceSessionDidResignActiveNotification";

NSString * const NSWorkspaceRecycleOperation=@"NSWorkspaceRecycleOperation";

NSWorkspaceLaunchConfigurationKey const NSWorkspaceLaunchConfigurationArguments = @"NSWorkspaceLaunchConfigurationArguments";

@interface NSRunningApplication : NSObject
+ (NSRunningApplication *)runningApplicationWithProcessIdentifier:(pid_t)pid;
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

static NSImage *_edenWorkspaceIcon(NSString *symbolName, NSImageName fallbackName) {
   NSImage *base = nil;
   if (symbolName != nil && [symbolName length] > 0) {
      base = [NSImage imageWithSystemSymbolName:symbolName accessibilityDescription:nil];
   }
   if (base == nil && fallbackName != nil) {
      base = [NSImage imageNamed:fallbackName];
   }
   NSImage *img = (base != nil) ? [[base copy] autorelease] : nil;
   if (img == nil) {
      img = [[[NSImage alloc] initWithSize:NSMakeSize(32.0, 32.0)] autorelease];
   } else {
      [img setSize:NSMakeSize(32.0, 32.0)];
   }
   return img;
}

static BOOL _edenIsPackageExtension(NSString *ext) {
   if (ext == nil || [ext length] == 0) {
      return NO;
   }
   NSString *lower = [ext lowercaseString];
   return ([lower isEqualToString:@"app"] ||
           [lower isEqualToString:@"bundle"] ||
           [lower isEqualToString:@"framework"] ||
           [lower isEqualToString:@"plugin"] ||
           [lower isEqualToString:@"kext"] ||
           [lower isEqualToString:@"pkg"] ||
           [lower isEqualToString:@"mpkg"] ||
           [lower isEqualToString:@"rtfd"] ||
           [lower isEqualToString:@"xcassets"] ||
           [lower isEqualToString:@"xcodeproj"] ||
           [lower isEqualToString:@"appex"] ||
           [lower isEqualToString:@"xpc"]);
}

-(NSImage *)iconForFile:(NSString *)path {
   if (path == nil || [path length] == 0) {
      return [self iconForFileType:@""];
   }
   NSString *ext = [path pathExtension];
   if (ext != nil && [ext caseInsensitiveCompare:@"app"] == NSOrderedSame) {
      return [self iconForFileType:@"com.apple.application-bundle"];
   }
   BOOL isDir = NO;
   if ([[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir] && isDir) {
      return [self iconForFileType:@"public.folder"];
   }
   return [self iconForFileType:ext];
}

-(NSImage *)iconForFiles:(NSArray *)array {
   if (array == nil || [array count] == 0) {
      return nil;
   }
   if ([array count] == 1) {
      id first = [array objectAtIndex:0];
      return [first isKindOfClass:[NSString class]]
          ? [self iconForFile:(NSString *)first]
          : [self iconForFileType:@""];
   }
   return _edenWorkspaceIcon(@"doc.on.doc", NSImageNameMultipleDocuments);
}

-(NSImage *)iconForFileType:(NSString *)type {
   if (type != nil && [type length] > 0) {
      NSString *norm = [type lowercaseString];
      if ([norm hasPrefix:@"."]) {
         norm = [norm substringFromIndex:1];
      }
      if ([norm isEqualToString:@"public.folder"] ||
          [norm isEqualToString:@"public.directory"] ||
          [norm isEqualToString:@"folder"] ||
          [norm isEqualToString:@"fldr"] ||
          [norm isEqualToString:@"'fldr'"] ||
          [type isEqualToString:NSFileTypeDirectory]) {
         return _edenWorkspaceIcon(@"folder.fill", NSImageNameFolder);
      }
      if ([norm isEqualToString:@"app"] ||
          [norm isEqualToString:@"com.apple.application-bundle"] ||
          [norm isEqualToString:@"com.apple.application"]) {
         return _edenWorkspaceIcon(@"app.badge", NSImageNameApplicationIcon);
      }
   }
   return _edenWorkspaceIcon(@"doc", NSImageNameMultipleDocuments);
}

-(NSString *)localizedDescriptionForType:(NSString *)type {
   if (type == nil || [type length] == 0) {
      return @"Document";
   }
   NSString *lower = [type lowercaseString];
   if ([lower isEqualToString:@"public.folder"] || [lower isEqualToString:@"public.directory"]) {
      return @"Folder";
   }
   if ([lower isEqualToString:@"com.apple.application-bundle"] || [lower isEqualToString:@"com.apple.application"]) {
      return @"Application";
   }
   if ([lower isEqualToString:@"public.plain-text"]) {
      return @"Plain Text Document";
   }
   return @"Document";
}

-(BOOL)filenameExtension:(NSString *)extension isValidForType:(NSString *)type {
   if (extension == nil || [extension length] == 0 || type == nil || [type length] == 0) {
      return NO;
   }
   NSString *pref = [self preferredFilenameExtensionForType:type];
   if (pref != nil && [pref caseInsensitiveCompare:extension] == NSOrderedSame) {
      return YES;
   }
   return NO;
}

-(NSString *)preferredFilenameExtensionForType:(NSString *)type {
   if (type == nil || [type length] == 0) {
      return nil;
   }
   NSString *lower = [type lowercaseString];
   if ([lower isEqualToString:@"public.plain-text"]) return @"txt";
   if ([lower isEqualToString:@"public.html"]) return @"html";
   if ([lower isEqualToString:@"public.json"]) return @"json";
   if ([lower isEqualToString:@"public.xml"]) return @"xml";
   if ([lower isEqualToString:@"com.apple.property-list"]) return @"plist";
   if ([lower isEqualToString:@"com.adobe.pdf"]) return @"pdf";
   if ([lower isEqualToString:@"public.png"]) return @"png";
   if ([lower isEqualToString:@"public.jpeg"]) return @"jpg";
   if ([lower isEqualToString:@"public.zip-archive"]) return @"zip";
   if ([lower isEqualToString:@"org.bittorrent.torrent"]) return @"torrent";
   if ([lower isEqualToString:@"com.apple.application-bundle"]) return @"app";
   return nil;
}

-(BOOL)type:(NSString *)type conformsToType:(NSString *)conformsToType {
   if (type == nil || conformsToType == nil) {
      return NO;
   }
   if ([type caseInsensitiveCompare:conformsToType] == NSOrderedSame) {
      return YES;
   }
   NSString *target = [conformsToType lowercaseString];
   if ([target isEqualToString:@"public.item"] || [target isEqualToString:@"public.data"]) {
      return YES;
   }
   return NO;
}

-(NSString *)typeOfFile:(NSString *)path error:(NSError **)error {
   if (path == nil || [path length] == 0) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadNoSuchFileError userInfo:nil];
      }
      return nil;
   }
   struct stat st;
   if (lstat([path fileSystemRepresentation], &st) != 0) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadNoSuchFileError userInfo:nil];
      }
      return nil;
   }
   if (S_ISLNK(st.st_mode)) {
      if (error != NULL) {
         *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnknownError userInfo:nil];
      }
      return nil;
   }
   if (S_ISDIR(st.st_mode)) {
      NSString *ext = [[path pathExtension] lowercaseString];
      if ([ext isEqualToString:@"app"]) {
         return @"com.apple.application-bundle";
      }
      return @"public.folder";
   }
   NSString *ext = [[path pathExtension] lowercaseString];
   if ([ext isEqualToString:@"txt"]) return @"public.plain-text";
   if ([ext isEqualToString:@"html"] || [ext isEqualToString:@"htm"]) return @"public.html";
   if ([ext isEqualToString:@"json"]) return @"public.json";
   if ([ext isEqualToString:@"xml"]) return @"public.xml";
   if ([ext isEqualToString:@"plist"]) return @"com.apple.property-list";
   if ([ext isEqualToString:@"pdf"]) return @"com.adobe.pdf";
   if ([ext isEqualToString:@"png"]) return @"public.png";
   if ([ext isEqualToString:@"jpg"] || [ext isEqualToString:@"jpeg"]) return @"public.jpeg";
   if ([ext isEqualToString:@"zip"]) return @"public.zip-archive";
   if ([ext isEqualToString:@"torrent"]) return @"org.bittorrent.torrent";
   return @"public.data";
}

-(BOOL)openFile:(NSString *)path {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)openFile:(NSString *)path withApplication:(NSString *)application {
   NSInvalidAbstractInvocation();
   return 0;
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
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)selectFile:(NSString *)path inFileViewerRootedAtPath:(NSString *)rootedAtPath {
   NSInvalidAbstractInvocation();
   return 0;
}

-(void)slideImage:(NSImage *)image from:(NSPoint)from to:(NSPoint)to {
   NSInvalidAbstractInvocation();
}

-(BOOL)performFileOperation:(NSString *)operation source:(NSString *)source destination:(NSString *)destination files:(NSArray *)files tag:(int *)tag {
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
   if (path == nil || [path length] == 0) {
      return NO;
   }
   BOOL isDir = NO;
   if (![[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir] || !isDir) {
      return NO;
   }
   return _edenIsPackageExtension([path pathExtension]);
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

- (NSRunningApplication *)launchApplicationAtURL:(NSURL *)url
                                         options:(NSWorkspaceLaunchOptions)options
                                   configuration:(NSDictionary *)configuration
                                           error:(NSError **)error {
   (void)options;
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

   Class runningAppClass = NSClassFromString(@"NSRunningApplication");
   if (runningAppClass != Nil) {
      return [runningAppClass runningApplicationWithProcessIdentifier:[task processIdentifier]];
   }
   return nil;
}

- (void)openApplicationAtURL:(NSURL *)applicationURL
               configuration:(NSWorkspaceOpenConfiguration *)configuration
           completionHandler:(void (^)(NSRunningApplication *app, NSError *error))completionHandler {
   NSMutableDictionary *launchConfig = [NSMutableDictionary dictionary];
   if (configuration != nil && [[configuration arguments] count] > 0) {
      [launchConfig setObject:[configuration arguments]
                       forKey:NSWorkspaceLaunchConfigurationArguments];
   }
   NSError *error = nil;
   NSRunningApplication *app = [self launchApplicationAtURL:applicationURL
                                                    options:0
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

-(int)extendPowerOffBy:(int)milliseconds {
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

