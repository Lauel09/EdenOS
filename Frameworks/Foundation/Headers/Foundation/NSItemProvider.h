/* ravynOS NSItemProvider: API per macOS SDK Foundation/NSItemProvider.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>

@class NSData, NSDictionary, NSError, NSItemProvider, NSProgress, NSString, NSURL;

typedef NSInteger NSItemProviderRepresentationVisibility;
enum {
    NSItemProviderRepresentationVisibilityAll = 0,
    NSItemProviderRepresentationVisibilityTeam = 1,
    NSItemProviderRepresentationVisibilityGroup = 2,
    NSItemProviderRepresentationVisibilityOwnProcess = 3
};

typedef NSInteger NSItemProviderFileOptions;
enum {
    NSItemProviderFileOptionOpenInPlace = 1
};

@protocol NSItemProviderWriting <NSObject>
@property (class, readonly, copy) NSArray *writableTypeIdentifiersForItemProvider;
@optional
@property (readonly, copy) NSArray *writableTypeIdentifiersForItemProvider;
+ (NSItemProviderRepresentationVisibility)itemProviderVisibilityForRepresentationWithTypeIdentifier:(NSString *)typeIdentifier;
- (NSItemProviderRepresentationVisibility)itemProviderVisibilityForRepresentationWithTypeIdentifier:(NSString *)typeIdentifier;
@required
- (NSProgress *)loadDataWithTypeIdentifier:(NSString *)typeIdentifier forItemProviderCompletionHandler:(void (^)(NSData *data, NSError *error))completionHandler;
@end

@protocol NSItemProviderReading <NSObject>
@property (class, readonly, copy) NSArray *readableTypeIdentifiersForItemProvider;
+ (instancetype)objectWithItemProviderData:(NSData *)data typeIdentifier:(NSString *)typeIdentifier error:(NSError **)outError;
@end

typedef void (^NSItemProviderCompletionHandler)(id item, NSError *error);
typedef void (^NSItemProviderLoadHandler)(NSItemProviderCompletionHandler completionHandler, Class expectedValueClass, NSDictionary *options);

@interface NSItemProvider : NSObject <NSCopying> {
    NSMutableArray *_representations;
    NSString *_suggestedName;
    NSItemProviderLoadHandler _previewImageHandler;
}

- (instancetype)init NS_DESIGNATED_INITIALIZER;

- (void)registerDataRepresentationForTypeIdentifier:(NSString *)typeIdentifier visibility:(NSItemProviderRepresentationVisibility)visibility loadHandler:(NSProgress *(^)(void (^completionHandler)(NSData *data, NSError *error)))loadHandler;
- (void)registerFileRepresentationForTypeIdentifier:(NSString *)typeIdentifier fileOptions:(NSItemProviderFileOptions)fileOptions visibility:(NSItemProviderRepresentationVisibility)visibility loadHandler:(NSProgress *(^)(void (^completionHandler)(NSURL *url, BOOL coordinated, NSError *error)))loadHandler;

@property (copy, readonly) NSArray *registeredTypeIdentifiers;
- (NSArray *)registeredTypeIdentifiersWithFileOptions:(NSItemProviderFileOptions)fileOptions;
- (BOOL)hasItemConformingToTypeIdentifier:(NSString *)typeIdentifier;
- (BOOL)hasRepresentationConformingToTypeIdentifier:(NSString *)typeIdentifier fileOptions:(NSItemProviderFileOptions)fileOptions;

- (NSProgress *)loadDataRepresentationForTypeIdentifier:(NSString *)typeIdentifier completionHandler:(void (^)(NSData *data, NSError *error))completionHandler;
- (NSProgress *)loadFileRepresentationForTypeIdentifier:(NSString *)typeIdentifier completionHandler:(void (^)(NSURL *url, NSError *error))completionHandler;
- (NSProgress *)loadInPlaceFileRepresentationForTypeIdentifier:(NSString *)typeIdentifier completionHandler:(void (^)(NSURL *url, BOOL isInPlace, NSError *error))completionHandler;

@property (copy) NSString *suggestedName;

- (instancetype)initWithObject:(id<NSItemProviderWriting>)object;
- (void)registerObject:(id<NSItemProviderWriting>)object visibility:(NSItemProviderRepresentationVisibility)visibility;
- (void)registerObjectOfClass:(Class<NSItemProviderWriting>)aClass visibility:(NSItemProviderRepresentationVisibility)visibility loadHandler:(NSProgress *(^)(void (^completionHandler)(id<NSItemProviderWriting> object, NSError *error)))loadHandler;
- (BOOL)canLoadObjectOfClass:(Class<NSItemProviderReading>)aClass;
- (NSProgress *)loadObjectOfClass:(Class<NSItemProviderReading>)aClass completionHandler:(void (^)(id<NSItemProviderReading> object, NSError *error))completionHandler;

- (instancetype)initWithItem:(id)item typeIdentifier:(NSString *)typeIdentifier NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithContentsOfURL:(NSURL *)fileURL;
- (void)registerItemForTypeIdentifier:(NSString *)typeIdentifier loadHandler:(NSItemProviderLoadHandler)loadHandler;
- (void)loadItemForTypeIdentifier:(NSString *)typeIdentifier options:(NSDictionary *)options completionHandler:(NSItemProviderCompletionHandler)completionHandler;

@end

@interface NSItemProvider (NSPreviewSupport)
@property (copy) NSItemProviderLoadHandler previewImageHandler;
- (void)loadPreviewImageWithOptions:(NSDictionary *)options completionHandler:(NSItemProviderCompletionHandler)completionHandler;
@end

extern NSString * const NSItemProviderPreferredImageSizeKey;
extern NSString * const NSExtensionJavaScriptPreprocessingResultsKey;
extern NSString * const NSExtensionJavaScriptFinalizeArgumentKey;
extern NSString * const NSItemProviderErrorDomain;

typedef NSInteger NSItemProviderErrorCode;
enum {
    NSItemProviderUnknownError = -1,
    NSItemProviderItemUnavailableError = -1000,
    NSItemProviderUnexpectedValueClassError = -1100,
    NSItemProviderUnavailableCoercionError = -1200
};
