/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>
#import <AppKit/NSPasteboard.h>

@class NSPasteboard, NSWindow, NSImage, NSEvent, NSView, NSOperationQueue;
@class NSDraggingItem, NSDraggingSession, NSDraggingImageComponent;
@class NSFilePromiseProvider, NSFilePromiseReceiver;

typedef NSUInteger NSDragOperation;

enum {
    NSDragOperationNone = 0x00,
    NSDragOperationCopy = 0x01,
    NSDragOperationLink = 0x02,
    NSDragOperationGeneric = 0x04,
    NSDragOperationPrivate = 0x08,
    NSDragOperationMove = 0x10,
    NSDragOperationDelete = 0x20,
    NSDragOperationEvery = UINT_MAX
};

typedef NSInteger NSDraggingFormation;
enum {
    NSDraggingFormationDefault = 0,
    NSDraggingFormationNone = 1,
    NSDraggingFormationPile = 2,
    NSDraggingFormationList = 3,
    NSDraggingFormationStack = 4
};

typedef NSInteger NSDraggingContext;
enum {
    NSDraggingContextOutsideApplication = 0,
    NSDraggingContextWithinApplication = 1
};

typedef NSUInteger NSDraggingItemEnumerationOptions;
enum {
    NSDraggingItemEnumerationConcurrent = (1UL << 0),
    NSDraggingItemEnumerationClearNonenumeratedImages = (1UL << 16)
};

typedef NSString *NSDraggingImageComponentKey;
APPKIT_EXPORT NSDraggingImageComponentKey const NSDraggingImageComponentIconKey;
APPKIT_EXPORT NSDraggingImageComponentKey const NSDraggingImageComponentLabelKey;

@protocol NSDraggingInfo
- (NSPasteboard *)draggingPasteboard;
- (NSDragOperation)draggingSourceOperationMask;
- (NSPoint)draggingLocation;
- (NSImage *)draggedImage;
- (NSPoint)draggedImageLocation;
- (NSWindow *)draggingDestinationWindow;
- (id)draggingSource;
- (void)slideDraggedImageTo:(NSPoint)point;
- (int)draggingSequenceNumber;
- (NSArray *)namesOfPromisedFilesDroppedAtDestination:(NSURL *)destination;
@end

@protocol NSDraggingDestination <NSObject>
@optional
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender;
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender;
- (void)draggingExited:(id<NSDraggingInfo>)sender;
- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender;
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender;
- (void)concludeDragOperation:(id<NSDraggingInfo>)sender;
- (void)draggingEnded:(id<NSDraggingInfo>)sender;
- (BOOL)wantsPeriodicDraggingUpdates;
@end

@protocol NSDraggingSource <NSObject>
- (NSDragOperation)draggingSession:(NSDraggingSession *)session sourceOperationMaskForDraggingContext:(NSDraggingContext)context;
@optional
- (void)draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint;
- (void)draggingSession:(NSDraggingSession *)session movedToPoint:(NSPoint)screenPoint;
- (void)draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)screenPoint operation:(NSDragOperation)operation;
- (BOOL)ignoreModifierKeysForDraggingSession:(NSDraggingSession *)session;
@end

@interface NSDraggingImageComponent : NSObject {
    NSString *_key;
    id _contents;
    NSRect _frame;
}
@property (copy) NSDraggingImageComponentKey key;
@property (retain) id contents;
@property NSRect frame;

+ (NSDraggingImageComponent *)draggingImageComponentWithKey:(NSDraggingImageComponentKey)key;
- (id)initWithKey:(NSDraggingImageComponentKey)key;
- (NSDraggingImageComponentKey)key;
- (void)setKey:(NSDraggingImageComponentKey)key;
- (id)contents;
- (void)setContents:(id)contents;
- (NSImage *)image;
- (NSRect)frame;
- (void)setFrame:(NSRect)frame;
@end

#define EDEN_DRAGGING_ITEM_EXTENDED_API 1

@interface NSDraggingItem : NSObject {
    id _item;
    NSRect _draggingFrame;
    NSArray *_imageComponents;
    id _localObject;
    NSArray *(^_imageComponentsProvider)(void);
}
@property (readonly, retain) id item;
@property NSRect draggingFrame;
@property (readonly, copy) NSArray *imageComponents;

- (id)initWithPasteboardWriter:(id<NSPasteboardWriting>)pasteboardWriter;
- (id)item;
- (NSRect)draggingFrame;
- (void)setDraggingFrame:(NSRect)frame;
- (void)setDraggingFrame:(NSRect)frame contents:(id)contents;
- (NSArray *)imageComponents;
- (void)setImageComponents:(NSArray *)components;
- (id)localObject;
- (void)setLocalObject:(id)object;
- (NSArray *(^)(void))imageComponentsProvider;
- (void)setImageComponentsProvider:(NSArray *(^)(void))provider;
@end

@interface NSDraggingSession : NSObject {
    NSDraggingFormation _draggingFormation;
    BOOL _animatesToStartingPositionsOnCancelOrFail;
    NSInteger _draggingLeaderIndex;
    NSPasteboard *_draggingPasteboard;
    NSInteger _draggingSequenceNumber;
    NSPoint _draggingLocation;
    uint32_t _slsSessionID;
    id<NSDraggingSource> _source;
    NSArray *_draggingItems;
}
@property NSDraggingFormation draggingFormation;
@property BOOL animatesToStartingPositionsOnCancelOrFail;
@property NSInteger draggingLeaderIndex;
@property (readonly, retain) NSPasteboard *draggingPasteboard;
@property (readonly) NSInteger draggingSequenceNumber;
@property (readonly) NSPoint draggingLocation;

- (NSDraggingFormation)draggingFormation;
- (void)setDraggingFormation:(NSDraggingFormation)formation;
- (BOOL)animatesToStartingPositionsOnCancelOrFail;
- (void)setAnimatesToStartingPositionsOnCancelOrFail:(BOOL)flag;
- (NSInteger)draggingLeaderIndex;
- (void)setDraggingLeaderIndex:(NSInteger)index;
- (NSPasteboard *)draggingPasteboard;
- (NSInteger)draggingSequenceNumber;
- (NSPoint)draggingLocation;
- (void)enumerateDraggingItemsWithOptions:(NSDraggingItemEnumerationOptions)enumOpts
                                  forView:(NSView *)view
                                  classes:(NSArray *)classArray
                            searchOptions:(NSDictionary *)searchOptions
                               usingBlock:(void (^)(NSDraggingItem *draggingItem, NSInteger idx, BOOL *stop))block;
@end

@protocol NSFilePromiseProviderDelegate <NSObject>
- (NSString *)filePromiseProvider:(NSFilePromiseProvider *)filePromiseProvider fileNameForType:(NSString *)fileType;
- (void)filePromiseProvider:(NSFilePromiseProvider *)filePromiseProvider writePromiseToURL:(NSURL *)url completionHandler:(void (^)(NSError *errorOrNil))completionHandler;
@optional
- (NSOperationQueue *)operationQueueForFilePromiseProvider:(NSFilePromiseProvider *)filePromiseProvider;
@end

@interface NSFilePromiseProvider : NSObject <NSPasteboardWriting> {
    NSString *_fileType;
    id<NSFilePromiseProviderDelegate> _delegate; /* non-retained */
    id _userInfo;
    NSPasteboard *_currentPasteboard; /* non-retained */
}
@property (copy) NSString *fileType;
@property (assign) id<NSFilePromiseProviderDelegate> delegate;
@property (retain) id userInfo;

- (id)initWithFileType:(NSString *)fileType delegate:(id<NSFilePromiseProviderDelegate>)delegate;
- (NSString *)fileType;
- (void)setFileType:(NSString *)fileType;
- (id<NSFilePromiseProviderDelegate>)delegate;
- (void)setDelegate:(id<NSFilePromiseProviderDelegate>)delegate;
- (id)userInfo;
- (void)setUserInfo:(id)userInfo;
@end

@interface NSFilePromiseReceiver : NSObject <NSPasteboardReading> {
    NSArray *_fileTypes;
    NSArray *_fileNames;
    NSPasteboard *_pasteboard;
    uint64_t _itemID;
}
@property (readonly, copy) NSArray *fileTypes;
@property (readonly, copy) NSArray *fileNames;

+ (NSArray *)readableDraggedTypes;
- (NSArray *)fileTypes;
- (NSArray *)fileNames;
- (void)receivePromisedFilesAtDestination:(NSURL *)destinationDir options:(NSDictionary *)options operationQueue:(NSOperationQueue *)operationQueue reader:(void (^)(NSURL *fileURL, NSError *errorOrNil))reader;
@end

#import <AppKit/NSView.h>

@interface NSView (NSView_DraggingSession)
- (NSDraggingSession *)beginDraggingSessionWithItems:(NSArray *)items event:(NSEvent *)event source:(id<NSDraggingSource>)source;
@end

@interface NSObject (NSDragging_destination)
- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender;
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender;
- (void)concludeDragOperation:(id<NSDraggingInfo>)sender;

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender;
- (void)draggingExited:(id<NSDraggingInfo>)sender;
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender;

- (BOOL)wantsPeriodicDraggingUpdates;
@end

@interface NSObject (NSDragging_source)
- (BOOL)ignoreModifierKeysWhileDragging;
- (NSDragOperation)draggingSourceOperationMaskForLocal:(BOOL)flag;
- (void)draggedImage:(NSImage *)image beganAt:(NSPoint)point;
- (void)draggedImage:(NSImage *)image movedTo:(NSPoint)point;
- (void)draggedImage:(NSImage *)image endedAt:(NSPoint)point operation:(NSDragOperation)operation;
- (NSArray *)namesOfPromisedFilesDroppedAtDestination:(NSURL *)destination;
@end
