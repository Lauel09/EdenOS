#import <Onyx2D/O2Font.h>
#import "O2Defines_FreeType.h"

#ifdef FREETYPE_PRESENT

#include <pthread.h>
#include <stdint.h>
#include <ft2build.h>
#include FT_FREETYPE_H

@interface O2Font_freetype : O2Font {
    FT_Face _face;
    FT_Encoding _ftEncoding;
    O2Encoding *_macRomanEncoding;
    O2Encoding *_macExpertEncoding;
    O2Encoding *_winAnsiEncoding;
    uint64_t _uniqueFontID;
    uint32_t _variationHash;
    pthread_mutex_t _faceLock;
    BOOL _faceLockInit;
    BOOL _isCFF;
}

- initWithDataProvider:(O2DataProviderRef)provider;

FT_Face O2FontFreeTypeFace(O2Font_freetype *self);
uint64_t O2FontFreeTypeUniqueID(O2Font_freetype *self);
uint32_t O2FontFreeTypeVariationHash(O2Font_freetype *self);
pthread_mutex_t *O2FontFreeTypeFaceLock(O2Font_freetype *self);
BOOL O2FontFreeTypeIsCFF(O2Font_freetype *self);

@end

#endif
