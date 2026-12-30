/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

// New Pasteboard Types (added in 10.6) and interchangeable with the old pasteboard types in Cocotron
typedef NSString *NSPasteboardType;
typedef NSUInteger NSPasteboardWritingOptions;
typedef NSUInteger NSPasteboardReadingOptions;

enum {
    NSPasteboardWritingPromised = (1 << 9)
};

enum {
    NSPasteboardReadingAsData = 0,
    NSPasteboardReadingAsString = (1 << 0),
    NSPasteboardReadingAsPropertyList = (1 << 1),
    NSPasteboardReadingAsKeyedArchive = (1 << 2)
};

APPKIT_EXPORT NSString *const NSPasteboardTypeString;
APPKIT_EXPORT NSString *const NSPasteboardTypePDF;
APPKIT_EXPORT NSString *const NSPasteboardTypeTIFF;
APPKIT_EXPORT NSString *const NSPasteboardTypePNG;
APPKIT_EXPORT NSString *const NSPasteboardTypeRTF;
APPKIT_EXPORT NSString *const NSPasteboardTypeRTFD;
APPKIT_EXPORT NSString *const NSPasteboardTypeHTML;
APPKIT_EXPORT NSString *const NSPasteboardTypeTabularText;
APPKIT_EXPORT NSString *const NSPasteboardTypeFont;
APPKIT_EXPORT NSString *const NSPasteboardTypeRuler;
APPKIT_EXPORT NSString *const NSPasteboardTypeColor;
APPKIT_EXPORT NSString *const NSPasteboardTypeFileURL;
APPKIT_EXPORT NSString *const NSPasteboardTypeURL;
APPKIT_EXPORT NSString *const NSPasteboardTypeFilePromiseContentType;
APPKIT_EXPORT NSString *const NSPasteboardTypeFilePromiseURL;
APPKIT_EXPORT NSString *const NSPasteboardTypeMultipleTextSelection;

// Old Pasteboard Types
APPKIT_EXPORT NSString *const NSColorPboardType;
APPKIT_EXPORT NSString *const NSFileContentsPboardType;
APPKIT_EXPORT NSString *const NSFilenamesPboardType;
APPKIT_EXPORT NSString *const NSFontPboardType;
APPKIT_EXPORT NSString *const NSPDFPboardType;
APPKIT_EXPORT NSString *const NSPICTPboardType;
APPKIT_EXPORT NSString *const NSPostScriptPboardType;
APPKIT_EXPORT NSString *const NSRTFDPboardType;
APPKIT_EXPORT NSString *const NSRTFPboardType;
APPKIT_EXPORT NSString *const NSRulerPboardType;
APPKIT_EXPORT NSString *const NSStringPboardType;
APPKIT_EXPORT NSString *const NSTabularTextPboardType;
APPKIT_EXPORT NSString *const NSTIFFPboardType;
APPKIT_EXPORT NSString *const NSURLPboardType;

APPKIT_EXPORT NSString *const NSDragPboard;
APPKIT_EXPORT NSString *const NSFindPboard;
APPKIT_EXPORT NSString *const NSFontPboard;
APPKIT_EXPORT NSString *const NSGeneralPboard;
APPKIT_EXPORT NSString *const NSRulerPboard;

typedef NSString *NSPasteboardName;
typedef NSString *NSPasteboardReadingOptionKey;

APPKIT_EXPORT NSPasteboardName const NSPasteboardNameDrag;
APPKIT_EXPORT NSPasteboardName const NSPasteboardNameFind;
APPKIT_EXPORT NSPasteboardName const NSPasteboardNameFont;
APPKIT_EXPORT NSPasteboardName const NSPasteboardNameGeneral;
APPKIT_EXPORT NSPasteboardReadingOptionKey const NSPasteboardURLReadingFileURLsOnlyKey;

@class NSPasteboard, NSPasteboardItem;

@protocol NSPasteboardWriting <NSObject>
- (NSArray *)writableTypesForPasteboard:(NSPasteboard *)pasteboard;
@optional
- (NSPasteboardWritingOptions)writingOptionsForType:(NSPasteboardType)type pasteboard:(NSPasteboard *)pasteboard;
- (id)pasteboardPropertyListForType:(NSPasteboardType)type;
@end

@protocol NSPasteboardReading <NSObject>
+ (NSArray *)readableTypesForPasteboard:(NSPasteboard *)pasteboard;
@optional
+ (NSPasteboardReadingOptions)readingOptionsForType:(NSPasteboardType)type pasteboard:(NSPasteboard *)pasteboard;
- (id)initWithPasteboardPropertyList:(id)propertyList ofType:(NSPasteboardType)type;
@end

@protocol NSPasteboardItemDataProvider <NSObject>
- (void)pasteboard:(NSPasteboard *)pasteboard item:(NSPasteboardItem *)item provideDataForType:(NSPasteboardType)type;
@optional
- (void)pasteboardFinishedWithDataProvider:(NSPasteboard *)pasteboard;
@end

@interface NSPasteboardItem : NSObject <NSPasteboardWriting, NSPasteboardReading> {
    NSMutableArray *_types;
    NSMutableDictionary *_dataByType;
    NSMutableDictionary *_providersByType;
    NSPasteboard *_pasteboard; /* non-retained */
    uint64_t _itemID;
}

- (NSArray *)types;
- (NSPasteboardType)availableTypeFromArray:(NSArray *)types;

- (BOOL)setDataProvider:(id<NSPasteboardItemDataProvider>)dataProvider forTypes:(NSArray *)types;

- (BOOL)setData:(NSData *)data forType:(NSPasteboardType)type;
- (BOOL)setString:(NSString *)string forType:(NSPasteboardType)type;
- (BOOL)setPropertyList:(id)propertyList forType:(NSPasteboardType)type;

- (NSData *)dataForType:(NSPasteboardType)type;
- (NSString *)stringForType:(NSPasteboardType)type;
- (id)propertyListForType:(NSPasteboardType)type;

@end

@interface NSPasteboard : NSObject

+ (NSPasteboard *)generalPasteboard;
+ (NSPasteboard *)pasteboardWithName:(NSString *)name;
+ (NSPasteboard *)pasteboardWithUniqueName;

- (NSString *)name;
- (void)releaseGlobally;
- (NSInteger)changeCount;
- (NSInteger)clearContents;

- (NSArray *)types;
- (NSString *)availableTypeFromArray:(NSArray *)types;
- (NSArray *)pasteboardItems;

- (NSData *)dataForType:(NSString *)type;
- (NSString *)stringForType:(NSString *)type;
- (id)propertyListForType:(NSString *)type;

- (NSInteger)declareTypes:(NSArray *)types owner:owner;
- (NSInteger)addTypes:(NSArray *)types owner:(id)owner;

- (BOOL)setData:(NSData *)data forType:(NSString *)type;
- (BOOL)setString:(NSString *)string forType:(NSString *)type;
- (BOOL)setPropertyList:plist forType:(NSString *)type;

- (BOOL)writeObjects:(NSArray *)objects;
- (NSArray *)readObjectsForClasses:(NSArray *)classArray options:(NSDictionary *)options;

@end

@interface NSObject (NSPasteboard)
- (void)pasteboard:(NSPasteboard *)sender provideDataForType:(NSString *)type;
- (void)pasteboardChangedOwner:(NSPasteboard *)sender;
@end
