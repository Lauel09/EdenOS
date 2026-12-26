/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStoryboard.h -- Clean-room AppKit NSStoryboard & NSStoryboardSegue API.
 */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

@class NSWindowController, NSViewController, NSCoder;

typedef NSString *NSStoryboardName;
typedef NSString *NSStoryboardSceneIdentifier;
typedef NSString *NSStoryboardSegueIdentifier;

typedef id (^NSStoryboardControllerCreator)(NSCoder *coder);

APPKIT_EXPORT
@interface NSStoryboard : NSObject {
    NSString *_name;
    NSBundle *_bundle;
    NSString *_storyboardPath;
    NSDictionary *_infoPlist;
}

+ (NSStoryboard *)mainStoryboard;
+ (instancetype)storyboardWithName:(NSStoryboardName)name
                            bundle:(NSBundle *)storyboardBundleOrNil;

- (id)instantiateInitialController;
- (id)instantiateInitialControllerWithCreator:(NSStoryboardControllerCreator)block;
- (id)instantiateControllerWithIdentifier:(NSStoryboardSceneIdentifier)identifier;
- (id)instantiateControllerWithIdentifier:(NSStoryboardSceneIdentifier)identifier
                                  creator:(NSStoryboardControllerCreator)block;

/* Internal helpers used by NSApplicationMain / relationship segues / creator: */
- (NSString *)_mainMenuNibName;
- (BOOL)_instantiateMainMenuWithOwner:(id)owner;
+ (id)_invokeActiveCreatorWithCoder:(NSCoder *)coder;

@end

#define EDEN_STORYBOARD_SEGUE_HANDLERS_API 1

APPKIT_EXPORT
@interface NSStoryboardSegue : NSObject {
    NSString *_identifier;
    id _sourceController;
    id _destinationController;
    void (^_performHandler)(void);
    void (^_prepareHandler)(void);
}

+ (instancetype)segueWithIdentifier:(NSStoryboardSegueIdentifier)identifier
                             source:(id)sourceController
                        destination:(id)destinationController
                     performHandler:(void (^)(void))performHandler;

- (instancetype)initWithIdentifier:(NSStoryboardSegueIdentifier)identifier
                            source:(id)sourceController
                       destination:(id)destinationController;

- (NSStoryboardSegueIdentifier)identifier;
- (id)sourceController;
- (id)destinationController;
- (void)perform;

- (void (^)(void))performHandler;
- (void)setPerformHandler:(void (^)(void))handler;
- (void (^)(void))prepareHandler;
- (void)setPrepareHandler:(void (^)(void))handler;

@end

@protocol NSSeguePerforming <NSObject>
@optional
- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender;
- (void)performSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender;
- (BOOL)shouldPerformSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender;
@end
