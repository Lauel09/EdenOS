// SPDX-License-Identifier: MPL-2.0
//
// PDFDocument.h — PDF document container backed by PDFium
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>
#import <PDFKit/PDFPage.h>

@class PDFOutline, PDFSelection;
@protocol PDFDocumentDelegate;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, PDFPrintScalingMode) {
    kPDFPrintPageScaleNone = 0,
    kPDFPrintPageScaleToFit = 1,
    kPDFPrintPageScaleDownToFit = 2
};

typedef NS_ENUM(NSInteger, PDFDocumentPermissions) {
    kPDFDocumentPermissionsNone = 0,
    kPDFDocumentPermissionsUser = 1,
    kPDFDocumentPermissionsOwner = 2
};

typedef NS_ENUM(NSUInteger, PDFAccessPermissions) {
    PDFAllowsLowQualityPrinting = (1 << 0),
    PDFAllowsHighQualityPrinting = (1 << 1),
    PDFAllowsDocumentChanges = (1 << 2),
    PDFAllowsDocumentAssembly = (1 << 3),
    PDFAllowsContentCopying = (1 << 4),
    PDFAllowsContentAccessibility = (1 << 5),
    PDFAllowsCommenting = (1 << 6),
    PDFAllowsFormFieldEntry = (1 << 7)
};

typedef NSString *PDFDocumentAttribute NS_TYPED_ENUM;
typedef NSString *PDFDocumentWriteOption NS_TYPED_ENUM;

PDFKIT_EXTERN NSNotificationName const PDFDocumentDidUnlockNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidBeginFindNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidEndFindNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidBeginPageFindNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidEndPageFindNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidFindMatchNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidBeginWriteNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidEndWriteNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidBeginPageWriteNotification;
PDFKIT_EXTERN NSNotificationName const PDFDocumentDidEndPageWriteNotification;

PDFKIT_EXTERN NSString *const PDFDocumentFoundSelectionKey;
PDFKIT_EXTERN NSString *const PDFDocumentPageIndexKey;

PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentTitleAttribute;
PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentAuthorAttribute;
PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentSubjectAttribute;
PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentCreatorAttribute;
PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentProducerAttribute;
PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentCreationDateAttribute;
PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentModificationDateAttribute;
PDFKIT_EXTERN PDFDocumentAttribute const PDFDocumentKeywordsAttribute;

PDFKIT_EXTERN PDFDocumentWriteOption const PDFDocumentOwnerPasswordOption;
PDFKIT_EXTERN PDFDocumentWriteOption const PDFDocumentUserPasswordOption;

@protocol PDFDocumentDelegate <NSObject>
@optional
- (void)documentDidUnlock:(NSNotification *)notification;
- (void)documentDidBeginDocumentFind:(NSNotification *)notification;
- (void)documentDidEndDocumentFind:(NSNotification *)notification;
- (void)documentDidBeginPageFind:(NSNotification *)notification;
- (void)documentDidEndPageFind:(NSNotification *)notification;
- (void)documentDidFindMatch:(NSNotification *)notification;
- (void)didMatchString:(PDFSelection *)instance;
- (Class)classForPage;
@end

PDFKIT_EXPORT
@interface PDFDocument : NSObject <NSCopying>

- (instancetype)init NS_DESIGNATED_INITIALIZER;
- (nullable instancetype)initWithURL:(NSURL *)url;
- (nullable instancetype)initWithData:(NSData *)data NS_DESIGNATED_INITIALIZER;

@property (nonatomic, readonly, nullable) NSURL *documentURL;
@property (nonatomic, readonly, nullable) CGPDFDocumentRef documentRef;
@property (nonatomic, copy, nullable) NSDictionary *documentAttributes;
@property (nonatomic, readonly) NSInteger majorVersion;
@property (nonatomic, readonly) NSInteger minorVersion;
@property (nonatomic, readonly) BOOL isEncrypted;
@property (nonatomic, readonly) BOOL isLocked;
@property (nonatomic, readonly) BOOL allowsPrinting;
@property (nonatomic, readonly) BOOL allowsCopying;
@property (nonatomic, readonly) BOOL allowsDocumentChanges;
@property (nonatomic, readonly) BOOL allowsDocumentAssembly;
@property (nonatomic, readonly) BOOL allowsContentAccessibility;
@property (nonatomic, readonly) BOOL allowsCommenting;
@property (nonatomic, readonly) BOOL allowsFormFieldEntry;
@property (nonatomic, readonly) PDFDocumentPermissions permissionsStatus;
@property (nonatomic, readonly, nullable) NSString *string;
@property (nonatomic, weak, nullable) id<PDFDocumentDelegate> delegate;
@property (nonatomic, readonly) NSUInteger pageCount;
@property (nonatomic, readonly) Class pageClass;
@property (nonatomic, strong, nullable) PDFOutline *outlineRoot;
@property (nonatomic, readonly) BOOL isFinding;
@property (nonatomic, readonly, nullable) PDFSelection *selectionForEntireDocument;

- (BOOL)unlockWithPassword:(NSString *)password;

- (nullable NSData *)dataRepresentation;
- (nullable NSData *)dataRepresentationWithOptions:(NSDictionary *)options;
- (BOOL)writeToFile:(NSString *)path;
- (BOOL)writeToFile:(NSString *)path withOptions:(nullable NSDictionary<PDFDocumentWriteOption, id> *)options;
- (BOOL)writeToURL:(NSURL *)url;
- (BOOL)writeToURL:(NSURL *)url withOptions:(nullable NSDictionary<PDFDocumentWriteOption, id> *)options;

- (nullable PDFOutline *)outlineItemForSelection:(PDFSelection *)selection;

- (nullable PDFPage *)pageAtIndex:(NSUInteger)index;
- (NSUInteger)indexForPage:(PDFPage *)page;
- (void)insertPage:(PDFPage *)page atIndex:(NSUInteger)index;
- (void)removePageAtIndex:(NSUInteger)index;
- (void)exchangePageAtIndex:(NSUInteger)indexA withPageAtIndex:(NSUInteger)indexB;

- (NSArray<PDFSelection *> *)findString:(NSString *)string withOptions:(NSStringCompareOptions)options;
- (void)beginFindString:(NSString *)string withOptions:(NSStringCompareOptions)options;
- (void)beginFindStrings:(NSArray<NSString *> *)strings withOptions:(NSStringCompareOptions)options;
- (nullable PDFSelection *)findString:(NSString *)string
                        fromSelection:(nullable PDFSelection *)selection
                          withOptions:(NSStringCompareOptions)options;
- (void)cancelFindString;

- (nullable PDFSelection *)selectionFromPage:(PDFPage *)startPage
                                     atPoint:(PDFPoint)startPoint
                                      toPage:(PDFPage *)endPage
                                     atPoint:(PDFPoint)endPoint;
- (nullable PDFSelection *)selectionFromPage:(PDFPage *)startPage
                            atCharacterIndex:(NSUInteger)startCharacter
                                      toPage:(PDFPage *)endPage
                            atCharacterIndex:(NSUInteger)endCharacter;

@end

NS_ASSUME_NONNULL_END
