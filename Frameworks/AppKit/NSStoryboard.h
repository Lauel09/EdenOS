/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStoryboard.h -- Clean-room AppKit NSStoryboard & NSStoryboardSegue API.
 */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

@class NSWindowController, NSViewController;

APPKIT_EXPORT
@interface NSStoryboard : NSObject {
    NSString *_name;
    NSBundle *_bundle;
    NSString *_storyboardPath;
    NSDictionary *_infoPlist;
}

+ (NSStoryboard *)storyboardWithName:(NSString *)name bundle:(NSBundle *)storyboardBundleOrNil;

- (id)instantiateInitialController;
- (id)instantiateControllerWithIdentifier:(NSString *)identifier;

/* Internal helpers used by NSApplicationMain / relationship segues */
- (NSString *)_mainMenuNibName;
- (BOOL)_instantiateMainMenuWithOwner:(id)owner;

@end

APPKIT_EXPORT
@interface NSStoryboardSegue : NSObject {
    NSString *_identifier;
    id _sourceController;
    id _destinationController;
    void (^_performHandler)(void);
}

+ (instancetype)segueWithIdentifier:(NSString *)identifier
                             source:(id)sourceController
                        destination:(id)destinationController
                     performHandler:(void (^)(void))performHandler;

- (instancetype)initWithIdentifier:(NSString *)identifier
                            source:(id)sourceController
                       destination:(id)destinationController;

- (NSString *)identifier;
- (id)sourceController;
- (id)destinationController;
- (void)perform;

@end

@protocol NSSeguePerforming <NSObject>
@optional
- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender;
- (void)performSegueWithIdentifier:(NSString *)identifier sender:(id)sender;
- (BOOL)shouldPerformSegueWithIdentifier:(NSString *)identifier sender:(id)sender;
@end
