/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSImage.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSSharingService.h>
#import <AppKit/NSView.h>

@implementation NSSharingService

+ (NSArray *)sharingServicesForItems:(NSArray *)items {
    (void)items;
    return [NSArray array];
}

+ (NSSharingService *)sharingServiceNamed:(NSSharingServiceName)serviceName {
    (void)serviceName;
    return nil;
}

- (instancetype)initWithTitle:(NSString *)title
                        image:(NSImage *)image
               alternateImage:(NSImage *)alternateImage
                      handler:(void (^)(void))block {
    self = [super init];
    if (self) {
        _title = [title copy];
        _image = [image retain];
        _alternateImage = [alternateImage retain];
        _handler = [block copy];
    }
    return self;
}

- (void)dealloc {
    [_title release];
    [_menuItemTitle release];
    [_image release];
    [_alternateImage release];
    [_recipients release];
    [_subject release];
    [_messageBody release];
    [_permanentLink release];
    [_accountName release];
    [_attachmentFileURLs release];
    [_handler release];
    [super dealloc];
}

- (id<NSSharingServiceDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSSharingServiceDelegate>)delegate {
    _delegate = delegate;
}

- (NSString *)title {
    return _title;
}

- (NSString *)menuItemTitle {
    return _menuItemTitle ? _menuItemTitle : _title;
}

- (void)setMenuItemTitle:(NSString *)menuItemTitle {
    menuItemTitle = [menuItemTitle copy];
    [_menuItemTitle release];
    _menuItemTitle = menuItemTitle;
}

- (NSImage *)image {
    return _image;
}

- (NSImage *)alternateImage {
    return _alternateImage;
}

- (NSArray *)recipients {
    return _recipients;
}

- (void)setRecipients:(NSArray *)recipients {
    recipients = [recipients copy];
    [_recipients release];
    _recipients = recipients;
}

- (NSString *)subject {
    return _subject;
}

- (void)setSubject:(NSString *)subject {
    subject = [subject copy];
    [_subject release];
    _subject = subject;
}

- (NSString *)messageBody {
    return _messageBody;
}

- (NSURL *)permanentLink {
    return _permanentLink;
}

- (NSString *)accountName {
    return _accountName;
}

- (NSArray *)attachmentFileURLs {
    return _attachmentFileURLs;
}

- (BOOL)canPerformWithItems:(NSArray *)items {
    return (items != nil && _handler != nil);
}

- (void)performWithItems:(NSArray *)items {
    if (items == nil) {
        if ([_delegate respondsToSelector:@selector(sharingService:didFailToShareItems:error:)]) {
            NSError *err = [NSError errorWithDomain:NSCocoaErrorDomain
                                               code:3072 /* NSUserCancelledError */
                                           userInfo:nil];
            [_delegate sharingService:self didFailToShareItems:[NSArray array] error:err];
        }
        return;
    }

    if ([_delegate respondsToSelector:@selector(sharingService:willShareItems:)]) {
        [_delegate sharingService:self willShareItems:items];
    }

    if (_handler != nil) {
        _handler();
    }

    if ([_delegate respondsToSelector:@selector(sharingService:didShareItems:)]) {
        [_delegate sharingService:self didShareItems:items];
    }
}

@end

@implementation NSSharingServicePicker

- (instancetype)initWithItems:(NSArray *)items {
    self = [super init];
    if (self) {
        _items = items ? [items copy] : [[NSArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_items release];
    [_standardShareMenuItem release];
    [super dealloc];
}

- (id<NSSharingServicePickerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSSharingServicePickerDelegate>)delegate {
    _delegate = delegate;
}

- (NSMenuItem *)standardShareMenuItem {
    if (_standardShareMenuItem == nil) {
        _standardShareMenuItem = [[NSMenuItem alloc] initWithTitle:@"Share"
                                                            action:NULL
                                                     keyEquivalent:@""];
    }
    return _standardShareMenuItem;
}

- (void)showRelativeToRect:(NSRect)rect
                    ofView:(NSView *)view
             preferredEdge:(NSRectEdge)preferredEdge {
    (void)rect;
    (void)view;
    (void)preferredEdge;

    NSArray *proposed = [NSSharingService sharingServicesForItems:_items];
    if ([_delegate respondsToSelector:@selector(sharingServicePicker:
                                              sharingServicesForItems:proposedSharingServices:)]) {
        (void)[_delegate sharingServicePicker:self
                      sharingServicesForItems:_items
                      proposedSharingServices:proposed];
    }
    if ([_delegate respondsToSelector:@selector(sharingServicePicker:didChooseSharingService:)]) {
        [_delegate sharingServicePicker:self didChooseSharingService:nil];
    }
}

@end
