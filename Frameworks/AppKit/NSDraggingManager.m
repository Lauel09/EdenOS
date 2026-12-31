/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
 * Copyright (c) 2026 EdenOS Contributors (SPDX-License-Identifier: MPL-2.0)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSDraggingManager.h>
#import <AppKit/NSDragging.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSDisplay.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSWindow-Drag.h>
#import <AppKit/NSView.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSImageRep.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSApplication.h>
#import <Foundation/Foundation.h>
#import <Foundation/NSOperationQueue.h>
#import <objc/runtime.h>
#import <SkyLight/SkyLight.h>

#include <mach/mach.h>
#include <pthread.h>
#include <string.h>
#include <time.h>

@interface NSPasteboard (EdenInternal)
- (NSString *)_canonicalName;
- (NSData *)_dataForItemID:(uint64_t)itemID type:(NSString *)type;
- (BOOL)_setDropDestinationURL:(NSURL *)url;
- (NSURL *)_dropDestinationURL;
@end

@interface NSDraggingSession (EdenInternal)
- (id)_initWithPasteboard:(NSPasteboard *)pb
                   source:(id<NSDraggingSource>)source
                 location:(NSPoint)location
             slsSessionID:(uint32_t)sessionID
                    items:(NSArray *)items;
- (uint32_t)_slsSessionID;
- (void)_setSlsSessionID:(uint32_t)sid;
- (id<NSDraggingSource>)_source;
- (void)_setDraggingLocation:(NSPoint)pt;
- (NSImage *)_edenDraggedImage;
@end

@interface NSDraggingManager (EdenInternal)
- (NSImage *)_edenDraggedImageForSequence:(int)seq;
- (void)_ensureDragPortAndThread;
- (mach_port_t)_dragRecvPort;
- (void)_handleDragEvent:(const SLSDragEventMessage *)ev;
- (void)_handleDragEventData:(NSData *)data;
- (void)_handleDragEventBytes:(const SLSDragEventMessage *)ev;
- (void)_dispatchDragEventToMainThread:(NSData *)data;
@end

static char kEdenDraggingSessionImageKey;

@interface NSFilePromiseReceiver (EdenInternal)
- (void)_attachToPasteboard:(NSPasteboard *)pasteboard itemID:(uint64_t)itemID;
@end

NSDraggingImageComponentKey const NSDraggingImageComponentIconKey = @"icon";
NSDraggingImageComponentKey const NSDraggingImageComponentLabelKey = @"label";

static volatile int32_t gEdenDragSeqCounter = 0;

static NSOperationQueue *_edenDefaultFilePromiseQueue(void) {
    static NSOperationQueue *q = nil;
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mu);
    if (q == nil) {
        q = [[NSOperationQueue alloc] init];
        [q setMaxConcurrentOperationCount:4];
    }
    pthread_mutex_unlock(&mu);
    return q;
}

/* ========================================================================= */
/* NSDraggingImageComponent                                                  */
/* ========================================================================= */

@implementation NSDraggingImageComponent

@dynamic key;
@dynamic contents;
@dynamic frame;

+ (NSDraggingImageComponent *)draggingImageComponentWithKey:(NSDraggingImageComponentKey)key {
    return [[[self alloc] initWithKey:key] autorelease];
}

- (id)initWithKey:(NSDraggingImageComponentKey)key {
    if ((self = [super init])) {
        _key = [key copy];
        _frame = NSZeroRect;
    }
    return self;
}

- (void)dealloc {
    [_key release];
    [_contents release];
    [super dealloc];
}

- (NSDraggingImageComponentKey)key { return _key; }
- (void)setKey:(NSDraggingImageComponentKey)key {
    if (_key != key) {
        [_key release];
        _key = [key copy];
    }
}

- (id)contents { return _contents; }
- (void)setContents:(id)contents {
    if (_contents != contents) {
        [_contents release];
        _contents = [contents retain];
    }
}
- (NSImage *)image { return (NSImage *)_contents; }

- (NSRect)frame { return _frame; }
- (void)setFrame:(NSRect)frame { _frame = frame; }

@end

/* ========================================================================= */
/* NSDraggingItem                                                            */
/* ========================================================================= */

@implementation NSDraggingItem

@dynamic item;
@dynamic draggingFrame;
@dynamic imageComponents;

- (id)initWithPasteboardWriter:(id<NSPasteboardWriting>)pasteboardWriter {
    if ((self = [super init])) {
        _item = [pasteboardWriter retain];
        _draggingFrame = NSZeroRect;
    }
    return self;
}

- (void)dealloc {
    [_item release];
    [_imageComponents release];
    [_localObject release];
    [_imageComponentsProvider release];
    [super dealloc];
}

- (id)item { return _item; }
- (NSRect)draggingFrame { return _draggingFrame; }
- (void)setDraggingFrame:(NSRect)frame { _draggingFrame = frame; }

- (void)setDraggingFrame:(NSRect)frame contents:(id)contents {
    _draggingFrame = frame;
    NSDraggingImageComponent *comp = [NSDraggingImageComponent draggingImageComponentWithKey:NSDraggingImageComponentIconKey];
    [comp setContents:contents];
    [comp setFrame:NSMakeRect(0, 0, frame.size.width, frame.size.height)];
    [_imageComponents release];
    _imageComponents = [[NSArray arrayWithObject:comp] retain];
}

- (NSArray *)imageComponents {
    if (_imageComponents != nil)
        return _imageComponents;
    if (_imageComponentsProvider != nil) {
        NSArray *components = _imageComponentsProvider();
        _imageComponents = [components copy];
        return _imageComponents;
    }
    return nil;
}

- (void)setImageComponents:(NSArray *)components {
    if (_imageComponents == components)
        return;
    [_imageComponents release];
    _imageComponents = [components copy];
}

- (id)localObject { return _localObject; }
- (void)setLocalObject:(id)object {
    if (_localObject != object) {
        [_localObject release];
        _localObject = [object retain];
    }
}

- (NSArray *(^)(void))imageComponentsProvider {
    return _imageComponentsProvider;
}

- (void)setImageComponentsProvider:(NSArray *(^)(void))provider {
    if (_imageComponentsProvider == provider)
        return;
    [_imageComponentsProvider release];
    _imageComponentsProvider = [provider copy];
}

@end

/* ========================================================================= */
/* NSDraggingSession                                                         */
/* ========================================================================= */

@implementation NSDraggingSession

@dynamic draggingFormation;
@dynamic animatesToStartingPositionsOnCancelOrFail;
@dynamic draggingLeaderIndex;
@dynamic draggingPasteboard;
@dynamic draggingSequenceNumber;
@dynamic draggingLocation;

- (id)_initWithPasteboard:(NSPasteboard *)pb
                   source:(id<NSDraggingSource>)source
                 location:(NSPoint)location
             slsSessionID:(uint32_t)sessionID
                    items:(NSArray *)items {
    if ((self = [super init])) {
        _draggingPasteboard = [pb retain];
        _source = [source retain];
        _draggingLocation = location;
        _slsSessionID = sessionID;
        int32_t fallbackSeq = __sync_add_and_fetch(&gEdenDragSeqCounter, 1);
        _draggingSequenceNumber = (sessionID != 0) ? (NSInteger)sessionID : (NSInteger)fallbackSeq;
        _draggingFormation = NSDraggingFormationDefault;
        _animatesToStartingPositionsOnCancelOrFail = YES;
        _draggingLeaderIndex = 0;
        _draggingItems = [items copy];
    }
    return self;
}

- (void)dealloc {
    [_draggingPasteboard release];
    [_source release];
    [_draggingItems release];
    [super dealloc];
}

- (NSDraggingFormation)draggingFormation { return _draggingFormation; }
- (void)setDraggingFormation:(NSDraggingFormation)formation { _draggingFormation = formation; }
- (BOOL)animatesToStartingPositionsOnCancelOrFail { return _animatesToStartingPositionsOnCancelOrFail; }
- (void)setAnimatesToStartingPositionsOnCancelOrFail:(BOOL)flag { _animatesToStartingPositionsOnCancelOrFail = flag; }
- (NSInteger)draggingLeaderIndex { return _draggingLeaderIndex; }
- (void)setDraggingLeaderIndex:(NSInteger)index { _draggingLeaderIndex = index; }
- (NSPasteboard *)draggingPasteboard { return _draggingPasteboard; }
- (NSInteger)draggingSequenceNumber { return _draggingSequenceNumber; }
- (NSPoint)draggingLocation { return _draggingLocation; }
- (uint32_t)_slsSessionID { return _slsSessionID; }
- (void)_setSlsSessionID:(uint32_t)sid {
    _slsSessionID = sid;
    if (sid != 0)
        _draggingSequenceNumber = (NSInteger)sid;
}
- (id<NSDraggingSource>)_source { return _source; }
- (void)_setDraggingLocation:(NSPoint)pt { _draggingLocation = pt; }

- (NSImage *)_edenDraggedImage {
    NSImage *image = objc_getAssociatedObject(self, &kEdenDraggingSessionImageKey);
    if (image != nil)
        return image;
    for (NSDraggingItem *item in _draggingItems) {
        for (NSDraggingImageComponent *component in [item imageComponents]) {
            id contents = [component contents];
            if ([contents isKindOfClass:[NSImage class]])
                return (NSImage *)contents;
            if ([contents isKindOfClass:[NSImageRep class]]) {
                NSImage *repImage = [[[NSImage alloc] init] autorelease];
                [repImage addRepresentation:(NSImageRep *)contents];
                return repImage;
            }
        }
    }
    return nil;
}

- (void)enumerateDraggingItemsWithOptions:(NSDraggingItemEnumerationOptions)enumOpts
                                  forView:(NSView *)view
                                  classes:(NSArray *)classArray
                            searchOptions:(NSDictionary *)searchOptions
                               usingBlock:(void (^)(NSDraggingItem *draggingItem, NSInteger idx, BOOL *stop))block {
    (void)enumOpts;
    (void)view;
    (void)searchOptions;
    if (block == nil || _draggingItems == nil)
        return;

    NSInteger count = (NSInteger)[_draggingItems count];
    for (NSInteger i = 0; i < count; i++) {
        NSDraggingItem *di = [_draggingItems objectAtIndex:(NSUInteger)i];
        BOOL match = (classArray == nil || [classArray count] == 0);
        if (!match && [di item] != nil) {
            for (Class cls in classArray) {
                if ([[di item] isKindOfClass:cls]) {
                    match = YES;
                    break;
                }
            }
        }
        if (match) {
            BOOL stop = NO;
            block(di, i, &stop);
            if (stop)
                break;
        }
    }
}

@end

/* ========================================================================= */
/* NSFilePromiseProvider                                                     */
/* ========================================================================= */

@implementation NSFilePromiseProvider

@dynamic fileType;
@dynamic delegate;
@dynamic userInfo;

- (id)initWithFileType:(NSString *)fileType delegate:(id<NSFilePromiseProviderDelegate>)delegate {
    if ((self = [super init])) {
        _fileType = [fileType copy];
        _delegate = delegate;
    }
    return self;
}

- (void)dealloc {
    [_fileType release];
    [_userInfo release];
    [super dealloc];
}

- (NSString *)fileType { return _fileType; }
- (void)setFileType:(NSString *)fileType {
    if (_fileType != fileType) {
        [_fileType release];
        _fileType = [fileType copy];
    }
}

- (id<NSFilePromiseProviderDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<NSFilePromiseProviderDelegate>)delegate { _delegate = delegate; }

- (id)userInfo { return _userInfo; }
- (void)setUserInfo:(id)userInfo {
    if (_userInfo != userInfo) {
        [_userInfo release];
        _userInfo = [userInfo retain];
    }
}

- (NSArray *)writableTypesForPasteboard:(NSPasteboard *)pasteboard {
    _currentPasteboard = pasteboard;
    return [NSArray arrayWithObjects:
            NSPasteboardTypeFilePromiseContentType,
            NSPasteboardTypeFilePromiseURL,
            NSPasteboardTypeFileURL,
            nil];
}

- (NSPasteboardWritingOptions)writingOptionsForType:(NSPasteboardType)type pasteboard:(NSPasteboard *)pasteboard {
    _currentPasteboard = pasteboard;
    if ([type isEqualToString:NSPasteboardTypeFilePromiseContentType])
        return 0; /* eager: advertise promised UTI without materializing file */
    return NSPasteboardWritingPromised;
}

- (id)pasteboardPropertyListForType:(NSPasteboardType)type {
    if ([type isEqualToString:NSPasteboardTypeFilePromiseContentType]) {
        return _fileType ? _fileType : @"public.data";
    }
    if ([type isEqualToString:NSPasteboardTypeFilePromiseURL] ||
        [type isEqualToString:NSPasteboardTypeFileURL]) {
        if (_delegate == nil)
            return nil;
        NSURL *destDir = [_currentPasteboard _dropDestinationURL];
        if (destDir == nil)
            destDir = [NSURL fileURLWithPath:@"/tmp"];
        NSString *dirPath = [destDir path];
        if (dirPath != nil && [dirPath length] > 0) {
            [[NSFileManager defaultManager] createDirectoryAtPath:dirPath
                                      withIntermediateDirectories:YES
                                                       attributes:nil
                                                            error:NULL];
        }
        NSString *fname = nil;
        if ([_delegate respondsToSelector:@selector(filePromiseProvider:fileNameForType:)]) {
            fname = [_delegate filePromiseProvider:self
                                   fileNameForType:(_fileType ? _fileType : @"public.data")];
        }
        if (fname == nil || [fname length] == 0)
            fname = @"promised-file.dat";
        NSURL *destURL = [destDir URLByAppendingPathComponent:fname];

        /* Deliver asynchronously on the delegate's NSOperationQueue (or the
         * shared background promise queue) with zero TCC/sandbox prompts, then
         * wait for completionHandler so pboard receives the URL atomically. */
        __block pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
        __block pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
        __block BOOL done = NO;
        __block NSError *cbErr = nil;

        void (^completion)(NSError *) = ^(NSError *errorOrNil) {
            pthread_mutex_lock(&mu);
            if (errorOrNil != nil)
                cbErr = [errorOrNil retain];
            done = YES;
            pthread_cond_signal(&cv);
            pthread_mutex_unlock(&mu);
        };

        NSOperationQueue *q = nil;
        if ([_delegate respondsToSelector:@selector(operationQueueForFilePromiseProvider:)]) {
            q = [_delegate operationQueueForFilePromiseProvider:self];
        }
        if (q == nil) {
            q = _edenDefaultFilePromiseQueue();
        }
        [q addOperationWithBlock:^{
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            [_delegate filePromiseProvider:self
                         writePromiseToURL:destURL
                         completionHandler:completion];
            [pool drain];
        }];

        pthread_mutex_lock(&mu);
        if (!done) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_sec += 2;
            while (!done) {
                if (pthread_cond_timedwait(&cv, &mu, &ts) != 0)
                    break;
            }
        }
        BOOL ok = done && (cbErr == nil);
        [cbErr release];
        pthread_mutex_unlock(&mu);
        pthread_cond_destroy(&cv);
        pthread_mutex_destroy(&mu);

        if (!ok)
            return nil;
        return [destURL absoluteString];
    }
    return nil;
}

@end

/* ========================================================================= */
/* NSFilePromiseReceiver                                                     */
/* ========================================================================= */

@implementation NSFilePromiseReceiver

@dynamic fileTypes;
@dynamic fileNames;

+ (NSArray *)readableDraggedTypes {
    return [NSArray arrayWithObjects:
            NSPasteboardTypeFilePromiseContentType,
            NSPasteboardTypeFilePromiseURL,
            nil];
}

+ (NSArray *)readableTypesForPasteboard:(NSPasteboard *)pasteboard {
    (void)pasteboard;
    return [self readableDraggedTypes];
}

+ (NSPasteboardReadingOptions)readingOptionsForType:(NSPasteboardType)type pasteboard:(NSPasteboard *)pasteboard {
    (void)type;
    (void)pasteboard;
    return NSPasteboardReadingAsString;
}

- (id)initWithPasteboardPropertyList:(id)propertyList ofType:(NSPasteboardType)type {
    (void)type;
    if ((self = [super init])) {
        if ([propertyList isKindOfClass:[NSString class]]) {
            _fileTypes = [[NSArray arrayWithObject:propertyList] retain];
        } else {
            _fileTypes = [[NSArray array] retain];
        }
        _fileNames = [[NSArray array] retain];
        _itemID = 1;
    }
    return self;
}

- (void)dealloc {
    [_fileTypes release];
    [_fileNames release];
    [_pasteboard release];
    [super dealloc];
}

- (void)_attachToPasteboard:(NSPasteboard *)pasteboard itemID:(uint64_t)itemID {
    if (_pasteboard != pasteboard) {
        [_pasteboard release];
        _pasteboard = [pasteboard retain];
    }
    _itemID = (itemID == 0) ? 1 : itemID;
}

- (NSArray *)fileTypes { return _fileTypes; }
- (NSArray *)fileNames { return _fileNames; }

- (void)receivePromisedFilesAtDestination:(NSURL *)destinationDir
                                  options:(NSDictionary *)options
                           operationQueue:(NSOperationQueue *)operationQueue
                                   reader:(void (^)(NSURL *fileURL, NSError *errorOrNil))reader {
    (void)options;
    if (reader == nil)
        return;

    void (^work)(void) = ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSPasteboard *pb = _pasteboard ? _pasteboard : [NSPasteboard pasteboardWithName:NSPasteboardNameDrag];
        if (destinationDir != nil) {
            (void)[pb _setDropDestinationURL:destinationDir];
        }
        NSData *urlData = [pb _dataForItemID:_itemID type:NSPasteboardTypeFilePromiseURL];
        if (urlData == nil || [urlData length] == 0) {
            urlData = [pb _dataForItemID:_itemID type:NSPasteboardTypeFileURL];
        }
        if (urlData == nil || [urlData length] == 0) {
            NSError *err = [NSError errorWithDomain:@"EdenFilePromiseErrorDomain"
                                               code:-1
                                           userInfo:nil];
            reader(nil, err);
        } else {
            NSString *urlStr = [[[NSString alloc] initWithData:urlData encoding:NSUTF8StringEncoding] autorelease];
            NSURL *fileURL = [NSURL URLWithString:urlStr];
            if (fileURL == nil)
                fileURL = [NSURL fileURLWithPath:urlStr];
            if (fileURL != nil && [fileURL lastPathComponent] != nil) {
                [_fileNames release];
                _fileNames = [[NSArray arrayWithObject:[fileURL lastPathComponent]] retain];
            }
            reader(fileURL, nil);
        }
        [pool drain];
    };

    if (operationQueue != nil) {
        [operationQueue addOperationWithBlock:work];
    } else {
        work();
    }
}

@end

/* ========================================================================= */
/* _EdenDraggingInfo (<NSDraggingInfo>)                                      */
/* ========================================================================= */

@interface _EdenDraggingInfo : NSObject <NSDraggingInfo> {
    NSPasteboard *_pasteboard;
    NSDragOperation _sourceMask;
    NSPoint _location;
    NSWindow *_destWindow;
    id _source;
    int _sequenceNumber;
}
- (id)initWithPasteboard:(NSPasteboard *)pb
              sourceMask:(NSDragOperation)mask
                location:(NSPoint)location
              destWindow:(NSWindow *)win
                  source:(id)source
          sequenceNumber:(int)seq;
@end

@implementation _EdenDraggingInfo

- (id)initWithPasteboard:(NSPasteboard *)pb
              sourceMask:(NSDragOperation)mask
                location:(NSPoint)location
              destWindow:(NSWindow *)win
                  source:(id)source
          sequenceNumber:(int)seq {
    if ((self = [super init])) {
        _pasteboard = [pb retain];
        _sourceMask = mask;
        _location = location;
        _destWindow = [win retain];
        _source = [source retain];
        _sequenceNumber = seq;
    }
    return self;
}

- (void)dealloc {
    [_pasteboard release];
    [_destWindow release];
    [_source release];
    [super dealloc];
}

- (NSPasteboard *)draggingPasteboard { return _pasteboard; }
- (NSDragOperation)draggingSourceOperationMask { return _sourceMask; }
- (NSPoint)draggingLocation { return _location; }
- (NSImage *)draggedImage {
    return [[NSDraggingManager draggingManager] _edenDraggedImageForSequence:_sequenceNumber];
}
- (NSPoint)draggedImageLocation { return _location; }
- (NSWindow *)draggingDestinationWindow { return _destWindow; }
- (id)draggingSource { return _source; }
- (void)slideDraggedImageTo:(NSPoint)point { _location = point; }
- (int)draggingSequenceNumber { return _sequenceNumber; }
- (NSArray *)namesOfPromisedFilesDroppedAtDestination:(NSURL *)destination {
    (void)destination;
    return [NSArray array];
}

@end

/* ========================================================================= */
/* NSDraggingManager                                                         */
/* ========================================================================= */

static CGFloat _edenDragScreenHeight(void) {
    size_t h = SLDisplayPixelsHigh(SLMainDisplayID());
    return (h > 0) ? (CGFloat)h : 800.0;
}

typedef struct {
    SLSDragEventMessage msg;
    mach_msg_trailer_t  trailer;
} _eden_drag_evt_rcv_t;

static void *_edenDragEventThreadMain(void *arg) {
    NSDraggingManager *mgr = (NSDraggingManager *)arg;
    mach_port_t port = [mgr _dragRecvPort];

    while (port != MACH_PORT_NULL) {
        _eden_drag_evt_rcv_t rcv;
        memset(&rcv, 0, sizeof(rcv));
        kern_return_t kr = mach_msg(&rcv.msg.header,
                                    MACH_RCV_MSG,
                                    0,
                                    sizeof(rcv),
                                    port,
                                    MACH_MSG_TIMEOUT_NONE,
                                    MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (kr == MACH_RCV_PORT_DIED || kr == MACH_RCV_INVALID_NAME)
                break;
            continue;
        }
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        [mgr _handleDragEvent:&rcv.msg];
        [pool drain];
    }
    return NULL;
}

@implementation NSDraggingManager

+ (NSDraggingManager *)draggingManager {
    return [[NSDisplay currentDisplay] draggingManager];
}

- (id)init {
    if ((self = [super init])) {
        _registeredWindows =
            [[NSHashTable hashTableWithOptions:(NSHashTableWeakMemory |
                                                NSHashTableObjectPointerPersonality)] retain];
        pthread_mutex_init(&_lock, NULL);
        _dragRecvPort = MACH_PORT_NULL;
        _dragThreadStarted = NO;
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    if (_dragRecvPort != MACH_PORT_NULL) {
        mach_port_destruct(mach_task_self(), _dragRecvPort, 0, 0);
        _dragRecvPort = MACH_PORT_NULL;
    }
    [_activeSession release];
    [_currentReceiver release];
    [_currentReceiverWindow release];
    [_registeredWindows release];
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
    [super dealloc];
}

- (void)_ensureDragPortAndThread {
    pthread_mutex_lock(&_lock);
    if (_dragRecvPort == MACH_PORT_NULL) {
        mach_port_t p = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p) == KERN_SUCCESS) {
            if (mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND) == KERN_SUCCESS) {
                _dragRecvPort = p;
                CGSConnectionID cid = SLSMainConnectionID();
                if (cid != 0)
                    (void)SLSDragRegisterPort(cid, p);
            } else {
                mach_port_destruct(mach_task_self(), p, 0, 0);
            }
        }
    }
    if (_dragRecvPort != MACH_PORT_NULL && !_dragThreadStarted) {
        pthread_t th;
        if (pthread_create(&th, NULL, _edenDragEventThreadMain, self) == 0) {
            pthread_detach(th);
            _dragThreadStarted = YES;
        }
    }
    pthread_mutex_unlock(&_lock);
}

- (mach_port_t)_dragRecvPort {
    pthread_mutex_lock(&_lock);
    mach_port_t p = _dragRecvPort;
    pthread_mutex_unlock(&_lock);
    return p;
}

- (NSWindow *)_windowForWID:(uint32_t)wid {
    NSWindow *found = nil;
    pthread_mutex_lock(&_lock);
    for (NSWindow *w in _registeredWindows) {
        if ((uint32_t)[w windowNumber] == wid) {
            found = [w retain];
            break;
        }
    }
    pthread_mutex_unlock(&_lock);
    return [found autorelease];
}

- (void)_dispatchDragEventToMainThread:(NSData *)data {
    NSArray *modes = [NSArray arrayWithObjects:NSDefaultRunLoopMode,
                                               NSEventTrackingRunLoopMode,
                                               NSModalPanelRunLoopMode,
                                               nil];
    CFRunLoopRef mainLoop = CFRunLoopGetMain();
    CFRunLoopPerformBlock(mainLoop, (CFTypeRef)modes, ^{
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        [self _handleDragEventData:data];
        [pool drain];
    });
    CFRunLoopWakeUp(mainLoop);
}

- (void)_handleDragEventData:(NSData *)data {
    if (data == nil || [data length] < sizeof(SLSDragEventMessage))
        return;
    if (![NSThread isMainThread]) {
        [self _dispatchDragEventToMainThread:data];
        return;
    }
    [self _handleDragEventBytes:(const SLSDragEventMessage *)[data bytes]];
}

- (void)_handleDragEvent:(const SLSDragEventMessage *)ev {
    if (ev == NULL)
        return;
    if (![NSThread isMainThread]) {
        NSData *eventData = [[NSData alloc] initWithBytes:ev length:sizeof(*ev)];
        [self _dispatchDragEventToMainThread:eventData];
        [eventData release];
        return;
    }
    [self _handleDragEventBytes:ev];
}

- (void)_handleDragEventBytes:(const SLSDragEventMessage *)ev {
    if (ev == NULL)
        return;

    uint32_t msgID = (uint32_t)ev->header.msgh_id;
    CGSConnectionID cid = SLSMainConnectionID();
    CGFloat screenH = _edenDragScreenHeight();
    NSPoint appkitScreenPt = NSMakePoint((CGFloat)ev->x, screenH - (CGFloat)ev->y);

    if (msgID == SLSDragEventFeedback || msgID == SLSDragEventEnd) {
        pthread_mutex_lock(&_lock);
        NSDraggingSession *sess = [_activeSession retain];
        if (msgID == SLSDragEventEnd && sess != nil && [sess _slsSessionID] == ev->session_id) {
            [_activeSession release];
            _activeSession = nil;
        }
        pthread_mutex_unlock(&_lock);

        if (sess != nil && [sess _slsSessionID] == ev->session_id) {
            [sess _setDraggingLocation:appkitScreenPt];
            id<NSDraggingSource> src = [sess _source];
            if (msgID == SLSDragEventFeedback) {
                if ([src respondsToSelector:@selector(draggingSession:movedToPoint:)])
                    [src draggingSession:sess movedToPoint:appkitScreenPt];
            } else {
                NSDragOperation finalOp = (NSDragOperation)(ev->accepted ? ev->operation : NSDragOperationNone);
                if ([src respondsToSelector:@selector(draggingSession:endedAtPoint:operation:)])
                    [src draggingSession:sess endedAtPoint:appkitScreenPt operation:finalOp];
            }
        }
        [sess release];
        return;
    }

    NSWindow *win = [self _windowForWID:ev->wid];
    if (win == nil) {
        if (msgID == SLSDragEventEnter || msgID == SLSDragEventMove)
            (void)SLSDragReply(cid, ev->session_id, ev->wid, NSDragOperationNone);
        else if (msgID == SLSDragEventDrop)
            (void)SLSDragDropResult(cid, ev->session_id, ev->wid, 0, NSDragOperationNone);
        return;
    }

    NSString *pbName = (ev->pboard_name[0] != '\0')
        ? [NSString stringWithUTF8String:ev->pboard_name]
        : NSPasteboardNameDrag;
    NSPasteboard *pb = [NSPasteboard pasteboardWithName:pbName];

    NSRect wf = [win frame];
    NSPoint winPt = NSMakePoint(appkitScreenPt.x - wf.origin.x,
                                appkitScreenPt.y - wf.origin.y);

    _EdenDraggingInfo *info = [[[_EdenDraggingInfo alloc]
        initWithPasteboard:pb
                sourceMask:(NSDragOperation)ev->allowed_ops
                  location:winPt
                destWindow:win
                    source:[self localDraggingSource]
            sequenceNumber:(int)ev->session_id] autorelease];

    id receiver = nil;
    if ([win respondsToSelector:@selector(_receiverForDragSession:)])
        receiver = [win _receiverForDragSession:info];
    if (receiver == nil && [win respondsToSelector:@selector(draggingEntered:)])
        receiver = win;

    if (msgID == SLSDragEventEnter) {
        pthread_mutex_lock(&_lock);
        [_currentReceiver release];
        _currentReceiver = [receiver retain];
        [_currentReceiverWindow release];
        _currentReceiverWindow = [win retain];
        _currentReceiverSessionID = ev->session_id;
        pthread_mutex_unlock(&_lock);

        NSDragOperation op = NSDragOperationNone;
        if (receiver != nil && [receiver respondsToSelector:@selector(draggingEntered:)])
            op = [receiver draggingEntered:info];
        (void)SLSDragReply(cid, ev->session_id, ev->wid, (uint32_t)op);
    } else if (msgID == SLSDragEventMove) {
        pthread_mutex_lock(&_lock);
        id prev = [_currentReceiver retain];
        if (receiver != prev) {
            [_currentReceiver release];
            _currentReceiver = [receiver retain];
        }
        pthread_mutex_unlock(&_lock);

        if (prev != nil && prev != receiver &&
            [prev respondsToSelector:@selector(draggingExited:)]) {
            [prev draggingExited:info];
        }
        NSDragOperation op = NSDragOperationNone;
        if (receiver != nil) {
            if (receiver != prev && [receiver respondsToSelector:@selector(draggingEntered:)])
                op = [receiver draggingEntered:info];
            else if ([receiver respondsToSelector:@selector(draggingUpdated:)])
                op = [receiver draggingUpdated:info];
            else if ([receiver respondsToSelector:@selector(draggingEntered:)])
                op = [receiver draggingEntered:info];
        }
        [prev release];
        (void)SLSDragReply(cid, ev->session_id, ev->wid, (uint32_t)op);
    } else if (msgID == SLSDragEventLeave) {
        pthread_mutex_lock(&_lock);
        id prev = [_currentReceiver retain];
        [_currentReceiver release];
        _currentReceiver = nil;
        [_currentReceiverWindow release];
        _currentReceiverWindow = nil;
        _currentReceiverSessionID = 0;
        pthread_mutex_unlock(&_lock);

        if (prev != nil && [prev respondsToSelector:@selector(draggingExited:)])
            [prev draggingExited:info];
        [prev release];
    } else if (msgID == SLSDragEventDrop) {
        pthread_mutex_lock(&_lock);
        id target = receiver ? [receiver retain] : [_currentReceiver retain];
        [_currentReceiver release];
        _currentReceiver = nil;
        [_currentReceiverWindow release];
        _currentReceiverWindow = nil;
        _currentReceiverSessionID = 0;
        pthread_mutex_unlock(&_lock);

        BOOL prepared = YES;
        BOOL performed = NO;
        if (target != nil) {
            if ([target respondsToSelector:@selector(prepareForDragOperation:)])
                prepared = [target prepareForDragOperation:info];
            if (prepared && [target respondsToSelector:@selector(performDragOperation:)])
                performed = [target performDragOperation:info];
            if (performed && [target respondsToSelector:@selector(concludeDragOperation:)])
                [target concludeDragOperation:info];
            if ([target respondsToSelector:@selector(draggingEnded:)])
                [target draggingEnded:info];
        }
        [target release];

        uint32_t performedOp = performed
            ? (ev->operation ? ev->operation : (ev->allowed_ops ? ev->allowed_ops : NSDragOperationCopy))
            : NSDragOperationNone;
        (void)SLSDragDropResult(cid, ev->session_id, ev->wid, performed ? 1 : 0, performedOp);
    }
}

- (void)registerWindow:(NSWindow *)window dragTypes:(NSArray *)types {
    if (window == nil)
        return;
    [self _ensureDragPortAndThread];
    pthread_mutex_lock(&_lock);
    [_registeredWindows addObject:window];
    pthread_mutex_unlock(&_lock);

    CGSConnectionID cid = SLSMainConnectionID();
    CGSWindowID wid = (CGSWindowID)[window windowNumber];
    if (cid != 0 && wid != 0) {
        /* Always enable drag hit-testing for registered AppKit windows;
         * NSWindow -_receiverForDragSession: filters by registered dragged types. */
        (void)SLSWindowSetAcceptsDrag(cid, wid, 1);
    }
    (void)types;
}

- (void)unregisterWindow:(NSWindow *)window {
    if (window == nil)
        return;
    CGSConnectionID cid = SLSMainConnectionID();
    CGSWindowID wid = (CGSWindowID)[window windowNumber];
    if (cid != 0 && wid != 0)
        (void)SLSWindowSetAcceptsDrag(cid, wid, 0);
    pthread_mutex_lock(&_lock);
    [_registeredWindows removeObject:window];
    pthread_mutex_unlock(&_lock);
}

- (id)localDraggingSource {
    pthread_mutex_lock(&_lock);
    id src = [[_activeSession _source] retain];
    pthread_mutex_unlock(&_lock);
    return [src autorelease];
}

- (NSImage *)_edenDraggedImageForSequence:(int)seq {
    pthread_mutex_lock(&_lock);
    NSDraggingSession *session = [_activeSession retain];
    pthread_mutex_unlock(&_lock);
    NSImage *image = nil;
    if (session != nil &&
        (seq == 0 || (int)[session draggingSequenceNumber] == seq ||
         (int)[session _slsSessionID] == seq)) {
        image = [[session _edenDraggedImage] retain];
    }
    [session release];
    return [image autorelease];
}

- (NSDraggingSession *)beginDraggingSessionWithItems:(NSArray *)items
                                               event:(NSEvent *)event
                                              source:(id<NSDraggingSource>)source
                                            fromView:(NSView *)view {
    [self _ensureDragPortAndThread];

    NSPasteboard *dragPB = [NSPasteboard pasteboardWithName:NSPasteboardNameDrag];
    [dragPB clearContents];
    NSMutableArray *writers = [NSMutableArray arrayWithCapacity:[items count]];
    NSRect leaderFrame = NSMakeRect(0, 0, 96, 36);
    for (NSUInteger i = 0; i < [items count]; i++) {
        NSDraggingItem *di = [items objectAtIndex:i];
        if (i == 0 && [di draggingFrame].size.width > 0 && [di draggingFrame].size.height > 0)
            leaderFrame = [di draggingFrame];
        id writer = [di item];
        if (writer != nil)
            [writers addObject:writer];
    }
    if ([writers count] > 0)
        [dragPB writeObjects:writers];

    NSWindow *srcWin = [view window];
    CGSWindowID srcWid = srcWin ? (CGSWindowID)[srcWin windowNumber] : 0;

    NSPoint appkitScreenPt = NSZeroPoint;
    if (event != nil && srcWin != nil) {
        NSPoint wp = [event locationInWindow];
        NSRect wf = [srcWin frame];
        appkitScreenPt = NSMakePoint(wf.origin.x + wp.x, wf.origin.y + wp.y);
    } else if (srcWin != nil) {
        NSRect wf = [srcWin frame];
        appkitScreenPt = NSMakePoint(wf.origin.x + wf.size.width * 0.5,
                                     wf.origin.y + wf.size.height * 0.5);
    }

    CGFloat screenH = _edenDragScreenHeight();
    int32_t slX = (int32_t)appkitScreenPt.x;
    int32_t slY = (int32_t)(screenH - appkitScreenPt.y);

    NSDraggingSession *sess = [[NSDraggingSession alloc]
        _initWithPasteboard:dragPB
                     source:source
                   location:appkitScreenPt
               slsSessionID:0
                      items:items];

    NSDragOperation allowedOps = NSDragOperationCopy | NSDragOperationMove;
    if (source != nil &&
        [source respondsToSelector:@selector(draggingSession:sourceOperationMaskForDraggingContext:)]) {
        allowedOps = [source draggingSession:sess
           sourceOperationMaskForDraggingContext:NSDraggingContextOutsideApplication];
    }

    uint32_t sessionID = 0;
    CGSConnectionID cid = SLSMainConnectionID();
    const char *pbCName = [[dragPB _canonicalName] UTF8String];
    if (cid != 0) {
        (void)SLSDragBegin(cid, srcWid, pbCName, (uint32_t)allowedOps,
                           slX, slY, NULL,
                           (int32_t)leaderFrame.size.width,
                           (int32_t)leaderFrame.size.height,
                           (int32_t)(leaderFrame.size.width * 0.5),
                           (int32_t)(leaderFrame.size.height * 0.5),
                           &sessionID);
    }
    if (sessionID != 0)
        [sess _setSlsSessionID:sessionID];

    pthread_mutex_lock(&_lock);
    [_activeSession release];
    _activeSession = [sess retain];
    pthread_mutex_unlock(&_lock);

    if (source != nil &&
        [source respondsToSelector:@selector(draggingSession:willBeginAtPoint:)]) {
        [source draggingSession:sess willBeginAtPoint:appkitScreenPt];
    }

    return [sess autorelease];
}

- (void)updateDraggingSession:(NSDraggingSession *)session toScreenPoint:(NSPoint)screenPoint {
    if (session == nil)
        return;
    [session _setDraggingLocation:screenPoint];
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0 && [session _slsSessionID] != 0) {
        CGFloat screenH = _edenDragScreenHeight();
        (void)SLSDragMove(cid, [session _slsSessionID],
                          (int32_t)screenPoint.x,
                          (int32_t)(screenH - screenPoint.y));
    }
}

- (void)dropDraggingSession:(NSDraggingSession *)session atScreenPoint:(NSPoint)screenPoint {
    if (session == nil)
        return;
    [session _setDraggingLocation:screenPoint];
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0 && [session _slsSessionID] != 0) {
        CGFloat screenH = _edenDragScreenHeight();
        (void)SLSDragDrop(cid, [session _slsSessionID],
                          (int32_t)screenPoint.x,
                          (int32_t)(screenH - screenPoint.y));
    }
}

- (void)cancelDraggingSession:(NSDraggingSession *)session {
    if (session == nil)
        return;
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0 && [session _slsSessionID] != 0)
        (void)SLSDragCancel(cid, [session _slsSessionID]);
}

- (void)dragImage:(NSImage *)image
               at:(NSPoint)location
           offset:(NSSize)offset
            event:(NSEvent *)event
       pasteboard:(NSPasteboard *)pasteboard
           source:(id)source
        slideBack:(BOOL)slideBack {
    (void)image;
    (void)location;
    (void)offset;
    (void)slideBack;
    [self _ensureDragPortAndThread];
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid == 0)
        return;
    const char *pbCName = pasteboard ? [[pasteboard _canonicalName] UTF8String] : "com.apple.pasteboard.drag";
    NSDragOperation allowedOps = NSDragOperationCopy | NSDragOperationMove;
    if (source != nil && [source respondsToSelector:@selector(draggingSourceOperationMaskForLocal:)])
        allowedOps = [source draggingSourceOperationMaskForLocal:NO];
    NSPoint pt = event ? [event locationInWindow] : location;
    CGFloat screenH = _edenDragScreenHeight();
    uint32_t sid = 0;
    (void)SLSDragBegin(cid, 0, pbCName, (uint32_t)allowedOps,
                       (int32_t)pt.x, (int32_t)(screenH - pt.y),
                       NULL, 96, 36, 48, 18, &sid);
}

@end
