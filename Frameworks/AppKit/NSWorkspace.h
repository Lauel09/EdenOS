/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>
#import <mach/machine.h>

@class NSAppleEventDescriptor, NSImage, NSRunningApplication, NSView;

typedef NSString *NSWorkspaceLaunchConfigurationKey;
typedef NSUInteger NSWorkspaceLaunchOptions;

enum {
    NSWorkspaceLaunchAndPrint = 0x00000002,
    NSWorkspaceLaunchWithErrorPresentation = 0x00000040,
    NSWorkspaceLaunchInhibitingBackgroundOnly = 0x00000080,
    NSWorkspaceLaunchWithoutAddingToRecents = 0x00000100,
    NSWorkspaceLaunchWithoutActivation = 0x00000200,
    NSWorkspaceLaunchAsync = 0x00010000,
    NSWorkspaceLaunchAllowingClassicStartup = 0x00020000,
    NSWorkspaceLaunchPreferringClassic = 0x00040000,
    NSWorkspaceLaunchNewInstance = 0x00080000,
    NSWorkspaceLaunchAndHide = 0x00100000,
    NSWorkspaceLaunchAndHideOthers = 0x00200000,
    NSWorkspaceLaunchDefault = NSWorkspaceLaunchAsync
};

APPKIT_EXPORT NSString *const NSWorkspaceWillPowerOffNotification;
APPKIT_EXPORT NSString *const NSWorkspaceDidWakeNotification;
APPKIT_EXPORT NSString *const NSWorkspaceWillSleepNotification;
APPKIT_EXPORT NSString *const NSWorkspaceDidActivateApplicationNotification;
APPKIT_EXPORT NSString *const NSWorkspaceDidDeactivateApplicationNotification;
APPKIT_EXPORT NSString *const NSWorkspaceDidTerminateApplicationNotification;
APPKIT_EXPORT NSString *const NSWorkspaceDidMountNotification;
APPKIT_EXPORT NSString *const NSWorkspaceDidUnmountNotification;
APPKIT_EXPORT NSString *const NSWorkspaceApplicationKey;
APPKIT_EXPORT NSString *const NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification;
APPKIT_EXPORT NSString *const NSWorkspaceActiveSpaceDidChangeNotification;
APPKIT_EXPORT NSString *const NSWorkspaceSessionDidBecomeActiveNotification;
APPKIT_EXPORT NSString *const NSWorkspaceSessionDidResignActiveNotification;

@interface NSWorkspaceOpenConfiguration : NSObject <NSCopying> {
    BOOL _promptsUserIfNeeded;
    BOOL _addsToRecentItems;
    BOOL _activates;
    BOOL _hides;
    BOOL _hidesOthers;
    BOOL _forPrinting;
    BOOL _createsNewApplicationInstance;
    BOOL _allowsRunningApplicationSubstitution;
    NSArray *_arguments;
    NSDictionary *_environment;
    NSAppleEventDescriptor *_appleEvent;
    cpu_type_t _architecture;
    BOOL _requiresUniversalLinks;
}

+ (instancetype)configuration;

@property BOOL promptsUserIfNeeded;
@property BOOL addsToRecentItems;
@property BOOL activates;
@property BOOL hides;
@property BOOL hidesOthers;
@property (getter=isForPrinting) BOOL forPrinting;
@property BOOL createsNewApplicationInstance;
@property BOOL allowsRunningApplicationSubstitution;
@property (copy) NSArray *arguments;
@property (copy) NSDictionary *environment;
@property (retain) NSAppleEventDescriptor *appleEvent;
@property cpu_type_t architecture;
@property BOOL requiresUniversalLinks;

@end

APPKIT_EXPORT NSString *const NSWorkspaceRecycleOperation;

APPKIT_EXPORT NSWorkspaceLaunchConfigurationKey const NSWorkspaceLaunchConfigurationArguments;

@interface NSWorkspace : NSObject {
    NSNotificationCenter *_notificationCenter;
}

+ (NSWorkspace *)sharedWorkspace;

- (NSNotificationCenter *)notificationCenter;

- (NSImage *)iconForFile:(NSString *)path;
- (NSImage *)iconForFiles:(NSArray *)array;
- (NSImage *)iconForFileType:(NSString *)type;
- (NSString *)localizedDescriptionForType:(NSString *)type;
- (BOOL)filenameExtension:(NSString *)extension isValidForType:(NSString *)type;
- (NSString *)preferredFilenameExtensionForType:(NSString *)type;
- (BOOL)type:(NSString *)type conformsToType:(NSString *)conformsToType;
- (NSString *)typeOfFile:(NSString *)path error:(NSError **)error;

- (BOOL)openFile:(NSString *)path;
- (BOOL)openFile:(NSString *)path withApplication:(NSString *)application;
- (BOOL)openTempFile:(NSString *)path;
- (BOOL)openFile:(NSString *)path fromImage:(NSImage *)image at:(NSPoint)point inView:(NSView *)view;
- (BOOL)openFile:(NSString *)path withApplication:(NSString *)application andDeactivate:(BOOL)deactivate;
- (BOOL)openURL:(NSURL *)url;

- (BOOL)selectFile:(NSString *)path inFileViewerRootedAtPath:(NSString *)rootedAtPath;
- (void)slideImage:(NSImage *)image from:(NSPoint)from to:(NSPoint)to;
- (BOOL)performFileOperation:(NSString *)operation source:(NSString *)source destination:(NSString *)destination files:(NSArray *)files tag:(NSInteger *)tag;

- (BOOL)getFileSystemInfoForPath:(NSString *)path isRemovable:(BOOL *)isRemovable isWritable:(BOOL *)isWritable isUnmountable:(BOOL *)isUnmountable description:(NSString **)description type:(NSString **)type;

- (BOOL)getInfoForFile:(NSString *)path application:(NSString **)application type:(NSString **)type;

- (void)checkForRemovableMedia;
- (NSArray *)mountNewRemovableMedia;
- (NSArray *)mountedRemovableMedia;
- (NSArray *)mountedLocalVolumePaths;

- (BOOL)unmountAndEjectDeviceAtPath:(NSString *)path;

- (BOOL)fileSystemChanged;
- (BOOL)userDefaultsChanged;

- (void)noteFileSystemChanged;
- (void)noteFileSystemChanged:(NSString *)path;
- (void)noteUserDefaultsChanged;

- (BOOL)isFilePackageAtPath:(NSString *)path;
- (NSURL *)URLForApplicationWithBundleIdentifier:(NSString *)bundleIdentifier;
- (NSArray *)URLsForApplicationsWithBundleIdentifier:(NSString *)bundleIdentifier;
- (NSString *)absolutePathForAppBundleWithIdentifier:(NSString *)identifier;
- (NSString *)fullPathForApplication:(NSString *)appName;
- (NSString *)pathForApplication:(NSString *)application;
- (NSArray *)launchedApplications;
- (BOOL)launchApplication:(NSString *)application;
- (BOOL)launchApplication:(NSString *)application showIcon:(BOOL)showIcon autolaunch:(BOOL)autolaunch;
- (NSRunningApplication *)launchApplicationAtURL:(NSURL *)url
                                         options:(NSWorkspaceLaunchOptions)options
                                   configuration:(NSDictionary *)configuration
                                           error:(NSError **)error;
- (void)openApplicationAtURL:(NSURL *)applicationURL
               configuration:(NSWorkspaceOpenConfiguration *)configuration
           completionHandler:(void (^)(NSRunningApplication *app, NSError *error))completionHandler;

- (void)findApplications;
- (NSDictionary *)activeApplication;
- (void)hideOtherApplications;

- (NSInteger)extendPowerOffBy:(NSInteger)milliseconds;

- (NSURL *)URLForApplicationToOpenURL:(NSURL *)url;
- (NSArray *)URLsForApplicationsToOpenURL:(NSURL *)url;
- (NSURL *)URLForApplicationToOpenContentType:(id)contentType;
- (NSImage *)iconForContentType:(id)contentType;
- (void)activateFileViewerSelectingURLs:(NSArray *)urls;

@end

@interface NSWorkspace (NSWorkspaceAccessibilityDisplay)

@property (readonly) BOOL accessibilityDisplayShouldDifferentiateWithoutColor;
@property (readonly) BOOL accessibilityDisplayShouldIncreaseContrast;
@property (readonly) BOOL accessibilityDisplayShouldReduceTransparency;
@property (readonly) BOOL accessibilityDisplayShouldInvertColors;
@property (readonly) BOOL accessibilityDisplayShouldReduceMotion;

@end

@interface NSWorkspace (NSWorkspaceAccessibility)

@property (readonly, getter=isVoiceOverEnabled) BOOL voiceOverEnabled;
@property (readonly, getter=isSwitchControlEnabled) BOOL switchControlEnabled;

@end

@interface NSWorkspace (CocotronAdditions)

// Cocoa should provide a simple method for this - but it doesn't. You have to build it with Launch Services
// But so many files are typically hidden from users in GUI browsers that this just makes life better for everyone...
- (BOOL)isFileHiddenAtPath:(NSString *)path;

@end
