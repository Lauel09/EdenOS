/* SPDX-License-Identifier: MPL-2.0 */
#import "QuickLookUI.h"

@implementation NSURL (QLPreviewConvenienceAdditions)

- (NSURL *)previewItemURL {
    return self;
}

@end

@implementation NSObject (QLPreviewPanelController)

- (BOOL)acceptsPreviewPanelControl:(QLPreviewPanel *)panel {
    (void)panel;
    return NO;
}

- (void)beginPreviewPanelControl:(QLPreviewPanel *)panel {
    (void)panel;
}

- (void)endPreviewPanelControl:(QLPreviewPanel *)panel {
    (void)panel;
}

@end

@implementation QLPreviewPanel {
    __weak id _currentController;
    __weak id<QLPreviewPanelDataSource> _dataSource;
    NSInteger _currentPreviewItemIndex;
    id<QLPreviewItem> _currentPreviewItem;
    id _displayState;
    BOOL _inFullScreenMode;
}

static QLPreviewPanel *sSharedPreviewPanel = nil;

+ (QLPreviewPanel *)sharedPreviewPanel {
    if (sSharedPreviewPanel == nil) {
        NSRect frame = NSMakeRect(120.0, 120.0, 640.0, 480.0);
        NSWindowStyleMask mask =
            NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;
        sSharedPreviewPanel = [[self alloc] initWithContentRect:frame
                                                      styleMask:mask
                                                        backing:NSBackingStoreBuffered
                                                          defer:YES];
        if (sSharedPreviewPanel != nil) {
            sSharedPreviewPanel->_currentPreviewItemIndex = NSNotFound;
        }
    }
    return sSharedPreviewPanel;
}

+ (BOOL)sharedPreviewPanelExists {
    return sSharedPreviewPanel != nil;
}

- (id)currentController {
    return _currentController;
}

- (void)updateController {
    NSResponder *responder = [[NSApp keyWindow] firstResponder];
    id nextController = nil;
    while (responder != nil) {
        if ([responder respondsToSelector:@selector(acceptsPreviewPanelControl:)] &&
            [responder acceptsPreviewPanelControl:self]) {
            nextController = responder;
            break;
        }
        responder = [responder nextResponder];
    }

    if (nextController == _currentController) {
        return;
    }

    id oldController = _currentController;
    if (oldController != nil &&
        [oldController respondsToSelector:@selector(endPreviewPanelControl:)]) {
        [oldController endPreviewPanelControl:self];
    }

    _currentController = nextController;
    if (nextController != nil &&
        [nextController respondsToSelector:@selector(beginPreviewPanelControl:)]) {
        [nextController beginPreviewPanelControl:self];
    }
    [self reloadData];
}

- (id<QLPreviewPanelDataSource>)dataSource {
    return _dataSource;
}

- (void)setDataSource:(id<QLPreviewPanelDataSource>)dataSource {
    _dataSource = dataSource;
    [self reloadData];
}

- (NSInteger)currentPreviewItemIndex {
    return _currentPreviewItemIndex;
}

- (void)setCurrentPreviewItemIndex:(NSInteger)index {
    _currentPreviewItemIndex = index;
    [self refreshCurrentPreviewItem];
}

- (id<QLPreviewItem>)currentPreviewItem {
    return _currentPreviewItem;
}

- (id)displayState {
    return _displayState;
}

- (void)setDisplayState:(id)displayState {
    _displayState = displayState;
}

- (id)delegate {
    return [super delegate];
}

- (void)setDelegate:(id)delegate {
    [super setDelegate:delegate];
}

- (void)reloadData {
    id<QLPreviewPanelDataSource> ds = _dataSource;
    if (ds == nil) {
        _currentPreviewItemIndex = NSNotFound;
        _currentPreviewItem = nil;
        return;
    }
    NSInteger count = [ds numberOfPreviewItemsInPreviewPanel:self];
    if (count <= 0) {
        _currentPreviewItemIndex = NSNotFound;
        _currentPreviewItem = nil;
        return;
    }
    if (_currentPreviewItemIndex == NSNotFound || _currentPreviewItemIndex < 0 ||
        _currentPreviewItemIndex >= count) {
        _currentPreviewItemIndex = 0;
    }
    [self refreshCurrentPreviewItem];
}

- (void)refreshCurrentPreviewItem {
    id<QLPreviewPanelDataSource> ds = _dataSource;
    if (ds == nil) {
        _currentPreviewItem = nil;
        return;
    }
    NSInteger count = [ds numberOfPreviewItemsInPreviewPanel:self];
    if (count <= 0 || _currentPreviewItemIndex < 0 || _currentPreviewItemIndex >= count) {
        _currentPreviewItem = nil;
        return;
    }
    _currentPreviewItem = [ds previewPanel:self previewItemAtIndex:_currentPreviewItemIndex];
}

- (BOOL)enterFullScreenMode:(NSScreen *)screen withOptions:(NSDictionary *)options {
    (void)screen;
    (void)options;
    _inFullScreenMode = YES;
    return YES;
}

- (void)exitFullScreenModeWithOptions:(NSDictionary *)options {
    (void)options;
    _inFullScreenMode = NO;
}

- (BOOL)isInFullScreenMode {
    return _inFullScreenMode;
}

@end

@implementation QLPreviewView {
    QLPreviewViewStyle _style;
    id<QLPreviewItem> _previewItem;
    id _displayState;
    BOOL _shouldCloseWithWindow;
    BOOL _autostarts;
    BOOL _closed;
}

- (instancetype)initWithFrame:(NSRect)frame style:(QLPreviewViewStyle)style {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _style = style;
        _shouldCloseWithWindow = YES;
        _autostarts = NO;
        _closed = NO;
    }
    return self;
}

- (instancetype)initWithFrame:(NSRect)frame {
    return [self initWithFrame:frame style:QLPreviewViewStyleNormal];
}

- (id<QLPreviewItem>)previewItem {
    return _previewItem;
}

- (void)setPreviewItem:(id<QLPreviewItem>)previewItem {
    _previewItem = previewItem;
    if (_previewItem == nil) {
        _displayState = nil;
    }
}

- (void)refreshPreviewItem {
    if (_closed) {
        return;
    }
    [self setNeedsDisplay:YES];
}

- (id)displayState {
    return _displayState;
}

- (void)setDisplayState:(id)displayState {
    _displayState = displayState;
}

- (void)close {
    _closed = YES;
    _previewItem = nil;
    _displayState = nil;
}

- (BOOL)shouldCloseWithWindow {
    return _shouldCloseWithWindow;
}

- (void)setShouldCloseWithWindow:(BOOL)shouldCloseWithWindow {
    _shouldCloseWithWindow = shouldCloseWithWindow;
}

- (BOOL)autostarts {
    return _autostarts;
}

- (void)setAutostarts:(BOOL)autostarts {
    _autostarts = autostarts;
}

@end

@implementation QLPreviewProvider
@end

@implementation QLPreviewReplyAttachment {
    NSData *_data;
    UTType *_contentType;
}

- (instancetype)initWithData:(NSData *)data contentType:(UTType *)contentType {
    self = [super init];
    if (self != nil) {
        _data = [data copy];
        _contentType = contentType;
    }
    return self;
}

- (NSData *)data {
    return _data;
}

- (UTType *)contentType {
    return _contentType;
}

@end

@implementation QLPreviewReply {
    NSStringEncoding _stringEncoding;
    NSDictionary *_attachments;
    NSString *_title;
    CGSize _contentSize;
    NSURL *_fileURL;
    UTType *_contentType;
    BOOL _isBitmap;
    BOOL (^_drawingBlock)(CGContextRef, QLPreviewReply *, NSError **);
    NSData * (^_dataCreationBlock)(QLPreviewReply *, NSError **);
    PDFDocument * (^_documentCreationBlock)(QLPreviewReply *, NSError **);
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _stringEncoding = NSUTF8StringEncoding;
        _title = @"";
        _attachments = @{};
        _contentSize = CGSizeZero;
    }
    return self;
}

- (instancetype)initWithContextSize:(CGSize)contextSize
                           isBitmap:(BOOL)isBitmap
                       drawingBlock:(BOOL (^)(CGContextRef context,
                                              QLPreviewReply *reply,
                                              NSError **error))drawingBlock {
    self = [self init];
    if (self != nil) {
        _contentSize = contextSize;
        _isBitmap = isBitmap;
        _drawingBlock = [drawingBlock copy];
    }
    return self;
}

- (instancetype)initWithFileURL:(NSURL *)fileURL {
    self = [self init];
    if (self != nil) {
        _fileURL = [fileURL copy];
    }
    return self;
}

- (instancetype)initWithDataOfContentType:(UTType *)contentType
                              contentSize:(CGSize)contentSize
                        dataCreationBlock:(NSData * (^)(QLPreviewReply *reply,
                                                        NSError **error))dataCreationBlock {
    self = [self init];
    if (self != nil) {
        _contentType = contentType;
        _contentSize = contentSize;
        _dataCreationBlock = [dataCreationBlock copy];
    }
    return self;
}

- (instancetype)initForPDFWithPageSize:(CGSize)defaultPageSize
                 documentCreationBlock:(PDFDocument * (^)(QLPreviewReply *reply,
                                                          NSError **error))documentCreationBlock {
    self = [self init];
    if (self != nil) {
        _contentSize = defaultPageSize;
        _documentCreationBlock = [documentCreationBlock copy];
    }
    return self;
}

- (NSStringEncoding)stringEncoding {
    return _stringEncoding;
}

- (void)setStringEncoding:(NSStringEncoding)stringEncoding {
    _stringEncoding = stringEncoding;
}

- (NSDictionary *)attachments {
    return _attachments;
}

- (void)setAttachments:(NSDictionary *)attachments {
    _attachments = attachments != nil ? [attachments copy] : @{};
}

- (NSString *)title {
    return _title;
}

- (void)setTitle:(NSString *)title {
    _title = title != nil ? [title copy] : @"";
}

- (CGSize)contentSize {
    return _contentSize;
}

@end
