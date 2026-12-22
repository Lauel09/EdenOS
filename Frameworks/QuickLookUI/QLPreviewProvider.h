/* SPDX-License-Identifier: MPL-2.0 */
#if !defined(__QUICKLOOKUI_QLPREVIEWPROVIDER__)
#define __QUICKLOOKUI_QLPREVIEWPROVIDER__

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

@class PDFDocument;
@class UTType;

__attribute__((visibility("default")))
@interface QLPreviewProvider : NSObject
@end

__attribute__((visibility("default")))
@interface QLPreviewReplyAttachment : NSObject

@property (readonly) NSData *data;
@property (readonly) UTType *contentType;

- (instancetype)initWithData:(NSData *)data contentType:(UTType *)contentType;

@end

__attribute__((visibility("default")))
@interface QLPreviewReply : NSObject

@property NSStringEncoding stringEncoding;
@property (copy) NSDictionary *attachments;
@property (copy) NSString *title;
@property (readonly) CGSize contentSize;

- (instancetype)initWithContextSize:(CGSize)contextSize
                           isBitmap:(BOOL)isBitmap
                       drawingBlock:(BOOL (^)(CGContextRef context,
                                              QLPreviewReply *reply,
                                              NSError **error))drawingBlock;
- (instancetype)initWithFileURL:(NSURL *)fileURL;
- (instancetype)initWithDataOfContentType:(UTType *)contentType
                              contentSize:(CGSize)contentSize
                        dataCreationBlock:(NSData * (^)(QLPreviewReply *reply,
                                                        NSError **error))dataCreationBlock;
- (instancetype)initForPDFWithPageSize:(CGSize)defaultPageSize
                 documentCreationBlock:(PDFDocument * (^)(QLPreviewReply *reply,
                                                          NSError **error))documentCreationBlock;

@end

#endif /* __QUICKLOOKUI_QLPREVIEWPROVIDER__ */
