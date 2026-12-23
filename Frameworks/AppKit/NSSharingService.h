/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKitExport.h>
#import <AppKit/NSGraphics.h>
#import <Foundation/Foundation.h>

@class NSImage, NSMenuItem, NSView, NSWindow;
@class NSSharingService, NSSharingServicePicker;

typedef NSString *NSSharingServiceName;

@protocol NSSharingServiceDelegate <NSObject>
@optional
- (void)sharingService:(NSSharingService *)sharingService willShareItems:(NSArray *)items;
- (void)sharingService:(NSSharingService *)sharingService
    didFailToShareItems:(NSArray *)items
                  error:(NSError *)error;
- (void)sharingService:(NSSharingService *)sharingService didShareItems:(NSArray *)items;
- (NSRect)sharingService:(NSSharingService *)sharingService
    sourceFrameOnScreenForShareItem:(id)item;
- (NSImage *)sharingService:(NSSharingService *)sharingService
    transitionImageForShareItem:(id)item
                    contentRect:(NSRect *)contentRect;
- (NSWindow *)sharingService:(NSSharingService *)sharingService
    sourceWindowForShareItems:(NSArray *)items
          sharingContentScope:(NSInteger *)sharingContentScope;
@end

@protocol NSSharingServicePickerDelegate <NSObject>
@optional
- (NSArray *)sharingServicePicker:(NSSharingServicePicker *)sharingServicePicker
          sharingServicesForItems:(NSArray *)items
          proposedSharingServices:(NSArray *)proposedServices;
- (id<NSSharingServiceDelegate>)sharingServicePicker:(NSSharingServicePicker *)sharingServicePicker
                          delegateForSharingService:(NSSharingService *)sharingService;
- (void)sharingServicePicker:(NSSharingServicePicker *)sharingServicePicker
     didChooseSharingService:(NSSharingService *)service;
@end

@interface NSSharingService : NSObject {
    id<NSSharingServiceDelegate> _delegate;
    NSString *_title;
    NSString *_menuItemTitle;
    NSImage *_image;
    NSImage *_alternateImage;
    NSArray *_recipients;
    NSString *_subject;
    NSString *_messageBody;
    NSURL *_permanentLink;
    NSString *_accountName;
    NSArray *_attachmentFileURLs;
    void (^_handler)(void);
}

+ (NSArray *)sharingServicesForItems:(NSArray *)items;
+ (NSSharingService *)sharingServiceNamed:(NSSharingServiceName)serviceName;

- (instancetype)initWithTitle:(NSString *)title
                        image:(NSImage *)image
               alternateImage:(NSImage *)alternateImage
                      handler:(void (^)(void))block;

- (id<NSSharingServiceDelegate>)delegate;
- (void)setDelegate:(id<NSSharingServiceDelegate>)delegate;

- (NSString *)title;
- (NSString *)menuItemTitle;
- (void)setMenuItemTitle:(NSString *)menuItemTitle;

- (NSImage *)image;
- (NSImage *)alternateImage;

- (NSArray *)recipients;
- (void)setRecipients:(NSArray *)recipients;

- (NSString *)subject;
- (void)setSubject:(NSString *)subject;

- (NSString *)messageBody;
- (NSURL *)permanentLink;
- (NSString *)accountName;
- (NSArray *)attachmentFileURLs;

- (BOOL)canPerformWithItems:(NSArray *)items;
- (void)performWithItems:(NSArray *)items;

@end

@interface NSSharingServicePicker : NSObject {
    id<NSSharingServicePickerDelegate> _delegate;
    NSArray *_items;
    NSMenuItem *_standardShareMenuItem;
}

- (instancetype)initWithItems:(NSArray *)items;

- (id<NSSharingServicePickerDelegate>)delegate;
- (void)setDelegate:(id<NSSharingServicePickerDelegate>)delegate;

- (NSMenuItem *)standardShareMenuItem;

- (void)showRelativeToRect:(NSRect)rect
                    ofView:(NSView *)view
             preferredEdge:(NSRectEdge)preferredEdge;

@end
