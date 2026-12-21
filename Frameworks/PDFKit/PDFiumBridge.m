// SPDX-License-Identifier: MPL-2.0
//
// PDFiumBridge.m — Thread-safe PDFium library lifecycle & per-document bridge
// Copyright (C) 2026 EdenOS Contributors

#import "PDFiumBridge.h"
#import <stdlib.h>
#import <string.h>

static os_unfair_lock gPDFiumInitLock = OS_UNFAIR_LOCK_INIT;
static int64_t gPDFiumRefCount = 0;

void PDFiumLibraryRetain(void) {
    os_unfair_lock_lock(&gPDFiumInitLock);
    if (gPDFiumRefCount == 0) {
        FPDF_LIBRARY_CONFIG config;
        memset(&config, 0, sizeof(config));
        config.version = 2;
        config.m_pUserFontPaths = NULL;
        config.m_pIsolate = NULL;
        config.m_v8EmbedderSlot = 0;
        FPDF_InitLibraryWithConfig(&config);
    }
    gPDFiumRefCount++;
    os_unfair_lock_unlock(&gPDFiumInitLock);
}

void PDFiumLibraryRelease(void) {
    os_unfair_lock_lock(&gPDFiumInitLock);
    if (gPDFiumRefCount > 0) {
        gPDFiumRefCount--;
        if (gPDFiumRefCount == 0) {
            FPDF_DestroyLibrary();
        }
    }
    os_unfair_lock_unlock(&gPDFiumInitLock);
}

NSString *PDFiumStringFromUTF16LE(const unsigned short *buf, unsigned long byteLength) {
    if (!buf || byteLength < 2) return nil;
    NSUInteger charCount = (NSUInteger)(byteLength / 2);
    while (charCount > 0 && buf[charCount - 1] == 0) {
        charCount--;
    }
    if (charCount == 0) return @"";
    return [NSString stringWithCharacters:(const unichar *)buf length:charCount];
}

NSData *PDFiumUTF16LEDataFromString(NSString *string) {
    if (!string) {
        uint16_t zero = 0;
        return [NSData dataWithBytes:&zero length:2];
    }
    NSUInteger len = [string length];
    NSMutableData *out = [NSMutableData dataWithLength:(len + 1) * sizeof(uint16_t)];
    uint16_t *dst = (uint16_t *)out.mutableBytes;
    if (len > 0) {
        [string getCharacters:(unichar *)dst range:NSMakeRange(0, len)];
    }
    dst[len] = 0;
    return out;
}

typedef struct {
    FPDF_FILEWRITE base;
    void *mutableData; /* __bridge NSMutableData * */
} PDFiumMemoryFileWrite;

static int PDFiumWriteBlockCallback(FPDF_FILEWRITE *pThis, const void *pData, unsigned long size) {
    PDFiumMemoryFileWrite *writer = (PDFiumMemoryFileWrite *)pThis;
    if (!writer || !writer->mutableData || (!pData && size > 0)) return 0;
    NSMutableData *buf = (__bridge NSMutableData *)writer->mutableData;
    if (size > 0) {
        [buf appendBytes:pData length:(NSUInteger)size];
    }
    return 1;
}

static void PDFiumFreePixelBuffer(void *info, const void *data, size_t size) {
    (void)info;
    (void)size;
    free((void *)data);
}

@implementation PDFiumDocHandle {
    FPDF_DOCUMENT _doc;
    NSData *_data;
    NSString *_password;
    BOOL _isEncrypted;
    BOOL _isLocked;
    os_unfair_lock _lock;
    dispatch_queue_t _renderQueue;
    CGPDFDocumentRef _cgDoc;
}

- (instancetype)initEmptyDocument {
    self = [super init];
    if (self) {
        PDFiumLibraryRetain();
        _lock = OS_UNFAIR_LOCK_INIT;
        _renderQueue = dispatch_queue_create("org.edenos.pdfkit.render", DISPATCH_QUEUE_SERIAL);
        _doc = FPDF_CreateNewDocument();
        _isEncrypted = NO;
        _isLocked = NO;
    }
    return self;
}

- (instancetype)initWithData:(NSData *)data {
    if (!data || data.length == 0) return nil;
    self = [super init];
    if (self) {
        PDFiumLibraryRetain();
        _lock = OS_UNFAIR_LOCK_INIT;
        _renderQueue = dispatch_queue_create("org.edenos.pdfkit.render", DISPATCH_QUEUE_SERIAL);
        _data = [data copy];
        _doc = FPDF_LoadMemDocument(_data.bytes, (int)_data.length, NULL);
        if (_doc != NULL) {
            int rev = FPDF_GetSecurityHandlerRevision(_doc);
            _isEncrypted = (rev >= 0);
            _isLocked = NO;
        } else {
            unsigned long err = FPDF_GetLastError();
            if (err == FPDF_ERR_PASSWORD) {
                _isEncrypted = YES;
                _isLocked = YES;
            } else {
                PDFiumLibraryRelease();
                return nil;
            }
        }
    }
    return self;
}

- (void)dealloc {
    os_unfair_lock_lock(&_lock);
    if (_cgDoc) {
        CGPDFDocumentRelease(_cgDoc);
        _cgDoc = NULL;
    }
    if (_doc) {
        FPDF_CloseDocument(_doc);
        _doc = NULL;
    }
    os_unfair_lock_unlock(&_lock);
    PDFiumLibraryRelease();
}

- (FPDF_DOCUMENT)fpdfDocument {
    return _doc;
}

- (NSData *)backingData {
    return _data;
}

- (BOOL)isEncrypted {
    os_unfair_lock_lock(&_lock);
    BOOL v = _isEncrypted;
    os_unfair_lock_unlock(&_lock);
    return v;
}

- (BOOL)isLocked {
    os_unfair_lock_lock(&_lock);
    BOOL v = _isLocked;
    os_unfair_lock_unlock(&_lock);
    return v;
}

- (dispatch_queue_t)renderQueue {
    return _renderQueue;
}

- (BOOL)unlockWithPassword:(NSString *)password {
    os_unfair_lock_lock(&_lock);
    if (!_isLocked) {
        os_unfair_lock_unlock(&_lock);
        return YES;
    }
    if (!_data) {
        os_unfair_lock_unlock(&_lock);
        return NO;
    }
    const char *cpass = password ? [password UTF8String] : "";
    FPDF_DOCUMENT opened = FPDF_LoadMemDocument(_data.bytes, (int)_data.length, cpass);
    if (opened != NULL) {
        if (_doc) FPDF_CloseDocument(_doc);
        _doc = opened;
        _password = [password copy];
        _isLocked = NO;
        if (_cgDoc && cpass) {
            CGPDFDocumentUnlockWithPassword(_cgDoc, cpass);
        }
        os_unfair_lock_unlock(&_lock);
        return YES;
    }
    os_unfair_lock_unlock(&_lock);
    return NO;
}

- (void)performLocked:(void (NS_NOESCAPE ^)(FPDF_DOCUMENT _Nullable doc))block {
    if (!block) return;
    os_unfair_lock_lock(&_lock);
    block(_doc);
    os_unfair_lock_unlock(&_lock);
}

- (CGPDFDocumentRef)cgPDFDocument {
    os_unfair_lock_lock(&_lock);
    if (!_cgDoc && _data && _data.length > 0) {
        CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)_data);
        if (provider) {
            _cgDoc = CGPDFDocumentCreateWithProvider(provider);
            CGDataProviderRelease(provider);
            if (_cgDoc && _password) {
                CGPDFDocumentUnlockWithPassword(_cgDoc, _password.UTF8String);
            }
        }
    }
    CGPDFDocumentRef ref = _cgDoc;
    os_unfair_lock_unlock(&_lock);
    return ref;
}

- (NSData *)saveToData {
    __block NSData *result = nil;
    [self performLocked:^(FPDF_DOCUMENT doc) {
        if (!doc) return;
        NSMutableData *out = [[NSMutableData alloc] init];
        PDFiumMemoryFileWrite writer;
        memset(&writer, 0, sizeof(writer));
        writer.base.version = 1;
        writer.base.WriteBlock = PDFiumWriteBlockCallback;
        writer.mutableData = (__bridge void *)out;
        FPDF_BOOL ok = FPDF_SaveAsCopy(doc, &writer.base, FPDF_NO_INCREMENTAL);
        if (ok && out.length > 0) {
            result = [out copy];
        }
    }];
    return result;
}

- (CGImageRef)createRenderedImageForPageIndex:(int)pageIndex
                                        scale:(CGFloat)scale
                               topLeftSubRect:(CGRect)topLeftSubRect
                              drawAnnotations:(BOOL)drawAnnotations
                                  opaquePaper:(BOOL)opaquePaper {
    if (pageIndex < 0) return NULL;
    if (scale <= 0.0) scale = 1.0;
    if (scale > 8.0) scale = 8.0;

    __block CGImageRef cgImage = NULL;
    [self performLocked:^(FPDF_DOCUMENT doc) {
        if (!doc) return;
        FPDF_PAGE page = FPDF_LoadPage(doc, pageIndex);
        if (!page) return;

        float pageW = FPDF_GetPageWidthF(page);
        float pageH = FPDF_GetPageHeightF(page);
        if (pageW <= 0.0f || pageH <= 0.0f) {
            FPDF_ClosePage(page);
            return;
        }

        CGRect sub = topLeftSubRect;
        if (CGRectIsEmpty(sub)) {
            sub = CGRectMake(0.0, 0.0, (CGFloat)pageW, (CGFloat)pageH);
        }

        int bmpW = (int)ceil(sub.size.width * scale);
        int bmpH = (int)ceil(sub.size.height * scale);
        if (bmpW < 1) bmpW = 1;
        if (bmpH < 1) bmpH = 1;
        if (bmpW > 8192) bmpW = 8192;
        if (bmpH > 8192) bmpH = 8192;

        size_t stride = (size_t)bmpW * 4;
        size_t byteCount = stride * (size_t)bmpH;
        uint8_t *pixels = (uint8_t *)calloc(1, byteCount);
        if (!pixels) {
            FPDF_ClosePage(page);
            return;
        }

        FPDF_BITMAP bitmap = FPDFBitmap_CreateEx(bmpW, bmpH, FPDFBitmap_BGRA, pixels, (int)stride);
        if (!bitmap) {
            free(pixels);
            FPDF_ClosePage(page);
            return;
        }

        FPDFBitmap_FillRect(bitmap, 0, 0, bmpW, bmpH, opaquePaper ? 0xFFFFFFFF : 0x00000000);

        FS_MATRIX matrix;
        matrix.a = (float)scale;
        matrix.b = 0.0f;
        matrix.c = 0.0f;
        matrix.d = (float)scale;
        matrix.e = (float)(-sub.origin.x * scale);
        matrix.f = (float)(-sub.origin.y * scale);

        FS_RECTF clip;
        clip.left = 0.0f;
        clip.top = 0.0f;
        clip.right = (float)bmpW;
        clip.bottom = (float)bmpH;

        int flags = FPDF_LCD_TEXT;
        if (drawAnnotations) flags |= FPDF_ANNOT;

        FPDF_RenderPageBitmapWithMatrix(bitmap, page, &matrix, &clip, flags);
        FPDFBitmap_Destroy(bitmap);
        FPDF_ClosePage(page);

        if (!opaquePaper) {
            for (int y = 0; y < bmpH; y++) {
                uint8_t *row = pixels + (size_t)y * stride;
                for (int x = 0; x < bmpW; x++) {
                    uint8_t a = row[x * 4 + 3];
                    if (a == 0) {
                        row[x * 4 + 0] = 0;
                        row[x * 4 + 1] = 0;
                        row[x * 4 + 2] = 0;
                    } else if (a < 255) {
                        row[x * 4 + 0] = (uint8_t)(((unsigned)row[x * 4 + 0] * a + 127) / 255);
                        row[x * 4 + 1] = (uint8_t)(((unsigned)row[x * 4 + 1] * a + 127) / 255);
                        row[x * 4 + 2] = (uint8_t)(((unsigned)row[x * 4 + 2] * a + 127) / 255);
                    }
                }
            }
        }

        CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, pixels, byteCount, PDFiumFreePixelBuffer);
        if (!dp) {
            free(pixels);
            return;
        }
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGBitmapInfo info = (CGBitmapInfo)kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaPremultipliedFirst;
        cgImage = CGImageCreate((size_t)bmpW,
                                (size_t)bmpH,
                                8,
                                32,
                                stride,
                                cs,
                                info,
                                dp,
                                NULL,
                                true,
                                kCGRenderingIntentDefault);
        CGColorSpaceRelease(cs);
        CGDataProviderRelease(dp);
    }];

    return cgImage;
}

@end
