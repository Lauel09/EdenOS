/* ravynOS NSFileCoordinator: API per macOS SDK Foundation/NSFileCoordinator.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSFileManager.h>

@class NSURL, NSError;

typedef NSUInteger NSFileManagerItemReplacementOptions;
enum {
    NSFileManagerItemReplacementUsingNewMetadataOnly = 1UL << 0,
    NSFileManagerItemReplacementWithoutDeletingBackupItem = 1UL << 1,
};

@interface NSFileManager (EdenMissingFileManagerMethods)
- (NSURL *)homeDirectoryForCurrentUser;
- (NSURL *)homeDirectoryForUser:(NSString *)userName;
- (BOOL)trashItemAtURL:(NSURL *)url resultingItemURL:(NSURL **)resultingItemURL error:(NSError **)error;
- (BOOL)replaceItemAtURL:(NSURL *)originalItemURL
           withItemAtURL:(NSURL *)newItemURL
          backupItemName:(NSString *)backupItemName
                 options:(NSFileManagerItemReplacementOptions)options
        resultingItemURL:(NSURL **)resultingItemURL
                   error:(NSError **)error;
@end

@class NSArray, NSError, NSMutableDictionary, NSOperationQueue, NSSet;
@protocol NSFilePresenter;

typedef NSUInteger NSFileCoordinatorReadingOptions;
enum {
    NSFileCoordinatorReadingWithoutChanges = 1UL << 0,
    NSFileCoordinatorReadingResolvesSymbolicLink = 1UL << 1,
    NSFileCoordinatorReadingImmediatelyAvailableMetadataOnly = 1UL << 2,
    NSFileCoordinatorReadingForUploading = 1UL << 3
};

typedef NSUInteger NSFileCoordinatorWritingOptions;
enum {
    NSFileCoordinatorWritingForDeleting = 1UL << 0,
    NSFileCoordinatorWritingForMoving = 1UL << 1,
    NSFileCoordinatorWritingForMerging = 1UL << 2,
    NSFileCoordinatorWritingForReplacing = 1UL << 3,
    NSFileCoordinatorWritingContentIndependentMetadataOnly = 1UL << 4
};

@interface NSFileAccessIntent : NSObject {
    NSURL *_URL;
    NSFileCoordinatorReadingOptions _readingOptions;
    NSFileCoordinatorWritingOptions _writingOptions;
    BOOL _isReading;
}

+ (instancetype)readingIntentWithURL:(NSURL *)url options:(NSFileCoordinatorReadingOptions)options;
+ (instancetype)writingIntentWithURL:(NSURL *)url options:(NSFileCoordinatorWritingOptions)options;
@property (readonly, copy) NSURL *URL;

@end

@interface NSFileCoordinator : NSObject {
    id<NSFilePresenter> _filePresenter;
    NSString *_purposeIdentifier;
    NSMutableDictionary *_accessClaims;
    BOOL _isCancelled;
    BOOL _purposeWasSet;
}

+ (void)addFilePresenter:(id<NSFilePresenter>)filePresenter;
+ (void)removeFilePresenter:(id<NSFilePresenter>)filePresenter;
+ (NSArray *)filePresenters;

- (instancetype)initWithFilePresenter:(id<NSFilePresenter>)filePresenterOrNil NS_DESIGNATED_INITIALIZER;

@property (copy) NSString *purposeIdentifier;

- (void)coordinateAccessWithIntents:(NSArray *)intents queue:(NSOperationQueue *)queue byAccessor:(void (^)(NSError *error))accessor;

- (void)coordinateReadingItemAtURL:(NSURL *)url options:(NSFileCoordinatorReadingOptions)options error:(NSError **)outError byAccessor:(void (^)(NSURL *newURL))reader;
- (void)coordinateWritingItemAtURL:(NSURL *)url options:(NSFileCoordinatorWritingOptions)options error:(NSError **)outError byAccessor:(void (^)(NSURL *newURL))writer;
- (void)coordinateReadingItemAtURL:(NSURL *)readingURL options:(NSFileCoordinatorReadingOptions)readingOptions writingItemAtURL:(NSURL *)writingURL options:(NSFileCoordinatorWritingOptions)writingOptions error:(NSError **)outError byAccessor:(void (^)(NSURL *newReadingURL, NSURL *newWritingURL))readerWriter;
- (void)coordinateWritingItemAtURL:(NSURL *)url1 options:(NSFileCoordinatorWritingOptions)options1 writingItemAtURL:(NSURL *)url2 options:(NSFileCoordinatorWritingOptions)options2 error:(NSError **)outError byAccessor:(void (^)(NSURL *newURL1, NSURL *newURL2))writer;

- (void)prepareForReadingItemsAtURLs:(NSArray *)readingURLs options:(NSFileCoordinatorReadingOptions)readingOptions writingItemsAtURLs:(NSArray *)writingURLs options:(NSFileCoordinatorWritingOptions)writingOptions error:(NSError **)outError byAccessor:(void (^)(void (^completionHandler)(void)))batchAccessor;

- (void)itemAtURL:(NSURL *)oldURL willMoveToURL:(NSURL *)newURL;
- (void)itemAtURL:(NSURL *)oldURL didMoveToURL:(NSURL *)newURL;
- (void)itemAtURL:(NSURL *)url didChangeUbiquityAttributes:(NSSet *)attributes;

- (void)cancel;

@end
