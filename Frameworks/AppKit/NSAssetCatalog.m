/* NSAssetCatalog — Assets.car reader.  See NSAssetCatalog.h for provenance.
 *
 * Sources: spec: Docs/specs/coreui-car.md §§1-4; SDK: host zlib.h (gzip
 * inflate via libz, already linked into AppKit).  The format facts (block
 * order, tree entry order, CSI offsets, CELM compression IDs) are each from
 * the spec; no value below was inferred from a closed Apple binary.
 */
#import <AppKit/NSAssetCatalog.h>
#include <string.h>
#include <stdlib.h>
#include <zlib.h>

typedef struct {
    const uint8_t *bytes;
    size_t         length;
    uint32_t      *offsets;
    uint32_t      *sizes;
    uint32_t       count;
} D2BOM;

static uint16_t d2be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t d2be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static uint16_t d2le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t d2le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static const uint8_t *d2block(D2BOM *b, uint32_t id, size_t *length)
{
    if (id >= b->count || b->offsets[id] == 0xffffffff) return NULL;
    uint64_t off = b->offsets[id], len = b->sizes[id];
    if (off > b->length || len > b->length - off) return NULL;
    if (length) *length = (size_t)len;
    return b->bytes + off;
}

/* B+ tree entries: value block ID first, key block ID second (spec §1.4).
 * The block we were given is the tree header; nodes are chained by fwd. */
static void d2collectTree(D2BOM *b, uint32_t nodeID, NSMutableSet *seen,
                          NSMutableArray *entries)
{
    size_t nodeLen = 0;
    const uint8_t *node = d2block(b, nodeID, &nodeLen);
    if (node == NULL || nodeLen < 12) return;
    if ([seen containsObject:[NSNumber numberWithUnsignedInt:nodeID]]) return;
    [seen addObject:[NSNumber numberWithUnsignedInt:nodeID]];

    unsigned isLeaf = d2be16(node);
    unsigned count = d2be16(node + 2);
    uint32_t forward = d2be32(node + 4);
    if (count > (nodeLen - 12) / 8) return;

    unsigned i;
    for (i = 0; i < count; i++) {
        uint32_t valueID = d2be32(node + 12 + 8 * i);
        uint32_t keyID = d2be32(node + 16 + 8 * i);
        if (isLeaf) {
            size_t keyLen = 0, valueLen = 0;
            const uint8_t *key = d2block(b, keyID, &keyLen);
            const uint8_t *value = d2block(b, valueID, &valueLen);
            if (key == NULL || value == NULL) continue;
            [entries addObject:[NSArray arrayWithObjects:
                [NSData dataWithBytes:key length:keyLen],
                [NSData dataWithBytes:value length:valueLen], nil]];
        } else {
            d2collectTree(b, valueID, seen, entries);
        }
    }
    if (isLeaf && forward != 0) d2collectTree(b, forward, seen, entries);
}

static NSArray *d2treeEntries(D2BOM *b, uint32_t treeBlockID)
{
    size_t headerLen = 0;
    const uint8_t *header = d2block(b, treeBlockID, &headerLen);
    NSMutableArray *entries = [NSMutableArray array];
    if (header == NULL || headerLen < 20 ||
        memcmp(header, "tree", 4) != 0) return entries;
    NSMutableSet *seen = [NSMutableSet set];
    d2collectTree(b, d2be32(header + 8), seen, entries);
    return entries;
}

static NSString *d2cstring(const uint8_t *p, size_t length)
{
    size_t n = 0;
    while (n < length && p[n] != 0) n++;
    return [[[NSString alloc] initWithBytes:p length:n
                                  encoding:NSUTF8StringEncoding] autorelease];
}

NSString *D2CAREncodingName(NSUInteger pixelFormat)
{
    unsigned char b[4];
    b[0] = (unsigned char)(pixelFormat & 0xff);
    b[1] = (unsigned char)((pixelFormat >> 8) & 0xff);
    b[2] = (unsigned char)((pixelFormat >> 16) & 0xff);
    b[3] = (unsigned char)((pixelFormat >> 24) & 0xff);
    if (memcmp(b, "BGRA", 4) == 0 || memcmp(b, "WBGR", 4) == 0) return @"ARGB";
    if (memcmp(b, " 8AG", 4) == 0) return @"Gray";
    if (memcmp(b, "61AG", 4) == 0) return @"GA16";
    if (memcmp(b, "ATAD", 4) == 0) return @"DATA";
    if (memcmp(b, " FDP", 4) == 0) return @"PDF";
    if (memcmp(b, " GVS", 4) == 0) return @"SVG";
    if (b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0) return @"-";
    return @"?";
}

@implementation NSAssetCatalogRendition
- (void)dealloc
{
    [_facetName release];
    [_sourceName release];
    [_appearanceName release];
    [_bitmapData release];
    [super dealloc];
}
@end

@implementation NSAssetCatalog

+ (NSAssetCatalog *)catalogWithContentsOfFile:(NSString *)path
{
    NSData *file = [NSData dataWithContentsOfFile:path];
    if (file == nil || [file length] < 32) return nil;
    const uint8_t *bytes = (const uint8_t *)[file bytes];
    size_t fileLen = [file length];
    if (memcmp(bytes, "BOMStore", 8) != 0) return nil;

    D2BOM bom;
    memset(&bom, 0, sizeof(bom));
    bom.bytes = bytes;
    bom.length = fileLen;
    uint32_t indexOff = d2be32(bytes + 16), varsOff = d2be32(bytes + 24);
    if (indexOff > fileLen || varsOff > fileLen || fileLen - indexOff < 4 ||
        fileLen - varsOff < 4) return nil;
    uint64_t indexCount = d2be32(bytes + indexOff);
    if (indexCount == 0 || indexCount > (fileLen - indexOff - 4) / 8) return nil;
    bom.count = (uint32_t)indexCount;
    bom.offsets = malloc(bom.count * sizeof(uint32_t));
    bom.sizes = malloc(bom.count * sizeof(uint32_t));
    if (bom.offsets == NULL || bom.sizes == NULL) {
        free(bom.offsets); free(bom.sizes); return nil;
    }
    unsigned i;
    for (i = 0; i < bom.count; i++) {
        bom.offsets[i] = d2be32(bytes + indexOff + 4 + 8 * i);
        bom.sizes[i] = d2be32(bytes + indexOff + 8 + 8 * i);
    }

    NSMutableDictionary *vars = [NSMutableDictionary dictionary];
    uint32_t varCount = d2be32(bytes + varsOff);
    size_t vp = varsOff + 4;
    for (i = 0; i < varCount; i++) {
        if (vp + 5 > fileLen) goto invalid;
        uint32_t blockID = d2be32(bytes + vp);
        unsigned nameLen = bytes[vp + 4];
        vp += 5;
        if (nameLen > fileLen - vp) goto invalid;
        NSString *name = d2cstring(bytes + vp, nameLen);
        if (name != nil) [vars setObject:[NSNumber numberWithUnsignedInt:blockID]
                                  forKey:name];
        vp += nameLen;
    }

    NSNumber *formatID = [vars objectForKey:@"KEYFORMAT"];
    if (formatID == nil) goto invalid;
    size_t formatLen = 0;
    const uint8_t *format = d2block(&bom, [formatID unsignedIntValue], &formatLen);
    if (format == NULL || formatLen < 12 ||
        memcmp(format, "tmfk", 4) != 0) goto invalid;
    uint64_t tokenCount = d2le32(format + 8);
    if (tokenCount == 0 || tokenCount > (formatLen - 12) / 4) goto invalid;
    uint32_t *tokens = malloc((size_t)tokenCount * sizeof(uint32_t));
    if (tokens == NULL) goto invalid;
    for (i = 0; i < tokenCount; i++) tokens[i] = d2le32(format + 12 + 4 * i);

    NSAssetCatalog *catalog = [[[NSAssetCatalog alloc] init] autorelease];
    NSMutableDictionary *appearances = [NSMutableDictionary dictionary];
    NSNumber *appearanceID = [vars objectForKey:@"APPEARANCEKEYS"];
    if (appearanceID != nil) {
        NSArray *pairs = d2treeEntries(&bom, [appearanceID unsignedIntValue]);
        for (NSArray *pair in pairs) {
            NSData *key = [pair objectAtIndex:0], *value = [pair objectAtIndex:1];
            if ([value length] < 2) continue;
            NSString *name = d2cstring([key bytes], [key length]);
            if (name != nil) [appearances setObject:name
                forKey:[NSNumber numberWithUnsignedInt:d2le16([value bytes])]];
        }
    }
    catalog->_appearanceNames = [appearances copy];

    NSMutableDictionary *facets = [NSMutableDictionary dictionary];
    NSNumber *facetID = [vars objectForKey:@"FACETKEYS"];
    if (facetID != nil) {
        NSArray *pairs = d2treeEntries(&bom, [facetID unsignedIntValue]);
        for (NSArray *pair in pairs) {
            NSData *key = [pair objectAtIndex:0], *value = [pair objectAtIndex:1];
            const uint8_t *v = [value bytes];
            size_t vlen = [value length];
            if (vlen < 6 || d2le16(v + 4) > (vlen - 6) / 4) continue;
            unsigned n = d2le16(v + 4), j;
            for (j = 0; j < n; j++) {
                if (d2le16(v + 6 + 4 * j) == 17) {
                    NSString *name = d2cstring([key bytes], [key length]);
                    if (name != nil) [facets setObject:name
                        forKey:[NSNumber numberWithUnsignedInt:d2le16(v + 8 + 4 * j)]];
                }
            }
        }
    }

    NSMutableArray *renditions = [NSMutableArray array];
    NSNumber *renditionsID = [vars objectForKey:@"RENDITIONS"];
    if (renditionsID != nil) {
        NSArray *pairs = d2treeEntries(&bom, [renditionsID unsignedIntValue]);
        for (NSArray *pair in pairs) {
            NSData *keyData = [pair objectAtIndex:0], *csiData = [pair objectAtIndex:1];
            const uint8_t *key = [keyData bytes], *csi = [csiData bytes];
            size_t klen = [keyData length], clen = [csiData length];
            if (clen < 180 || memcmp(csi, "ISTC", 4) != 0 ||
                klen < tokenCount * 2) continue;
            uint32_t bitmapCount = d2le32(csi + 172);
            uint64_t prefix = 180 + (uint64_t)bitmapCount * 4;
            if (bitmapCount > 16 || prefix > clen) continue;
            uint32_t tlvLength = d2le32(csi + 168);
            uint64_t payloadStart = prefix + tlvLength;
            if (payloadStart > clen) continue;

            NSMutableDictionary *attr = [NSMutableDictionary dictionary];
            for (i = 0; i < tokenCount; i++)
                [attr setObject:[NSNumber numberWithUnsignedInt:d2le16(key + 2 * i)]
                         forKey:[NSNumber numberWithUnsignedInt:tokens[i]]];

            NSAssetCatalogRendition *r =
                [[[NSAssetCatalogRendition alloc] init] autorelease];
            NSNumber *ident = [attr objectForKey:[NSNumber numberWithUnsignedInt:17]];
            r->_sourceName = [d2cstring(csi + 40, 128) copy];
            NSString *facet = ident != nil ? [facets objectForKey:ident] : nil;
            /* Packed images and icon stacks have no FACETKEYS record (spec
             * §2.3); assetutil names those after the CSI source filename. */
            if (facet == nil) facet = r->_sourceName;
            r->_facetName = [facet copy];
            r->_flags = d2le32(csi + 8);
            r->_pixelWidth = d2le32(csi + 12);
            r->_pixelHeight = d2le32(csi + 16);
            r->_scale = d2le32(csi + 20) / 100;
            r->_pixelFormat = d2le32(csi + 24);
            r->_colorSpace = d2le32(csi + 28);
            r->_layout = d2le16(csi + 36);
            NSNumber *app = [attr objectForKey:[NSNumber numberWithUnsignedInt:7]];
            r->_appearanceID = app != nil ? [app unsignedIntValue] : 0;
            NSString *appName = [appearances
                objectForKey:[NSNumber numberWithUnsignedInt:r->_appearanceID]];
            r->_appearanceName = [(appName != nil ? appName : @"System") copy];
            NSNumber *idiom = [attr objectForKey:[NSNumber numberWithUnsignedInt:15]];
            r->_idiom = idiom != nil ? [idiom unsignedIntValue] : 0;

            /* CELM payload: tag, version, compression ID, data length, bytes
             * (spec §3.4).  Other payload tags carry no bitmap. */
            const uint8_t *payload = csi + payloadStart;
            size_t payloadLen = clen - (size_t)payloadStart;
            if (payloadLen >= 16 && memcmp(payload, "MLEC", 4) == 0) {
                r->_compressionID = d2le32(payload + 8);
                uint32_t dataLen = d2le32(payload + 12);
                if (dataLen <= payloadLen - 16)
                    r->_bitmapData = [[NSData alloc] initWithBytes:payload + 16
                                                           length:dataLen];
            }
            [renditions addObject:r];
        }
    }
    catalog->_renditions = [renditions copy];
    free(tokens);
    free(bom.offsets);
    free(bom.sizes);
    return catalog;

invalid:
    free(bom.offsets);
    free(bom.sizes);
    return nil;
}

- (NSArray *)renditions
{
    return _renditions;
}

- (NSArray *)renditionsForName:(NSString *)name
{
    NSMutableArray *result = [NSMutableArray array];
    for (NSAssetCatalogRendition *r in _renditions) {
        if ([r->_facetName isEqual:name] && r->_bitmapData != nil)
            [result addObject:r];
    }
    return result;
}

- (NSAssetCatalogRendition *)renditionForName:(NSString *)name
                                       points:(NSUInteger)points
                                        scale:(NSUInteger)scale
                                 appearanceID:(NSUInteger)appearanceID
{
    NSArray *candidates = [self renditionsForName:name];
    NSUInteger want = points * scale;
    NSAssetCatalogRendition *best = nil;
    for (NSAssetCatalogRendition *r in candidates) {
        if (r->_appearanceID != appearanceID && r->_appearanceID != 0) continue;
        if (r->_pixelWidth < want) continue;
        if (best == nil || r->_pixelWidth < best->_pixelWidth ||
            (r->_pixelWidth == best->_pixelWidth &&
             r->_appearanceID == appearanceID))
            best = r;
    }
    if (best == nil) {
        for (NSAssetCatalogRendition *r in candidates) {
            if (r->_appearanceID != appearanceID && r->_appearanceID != 0) continue;
            if (best == nil || r->_pixelWidth > best->_pixelWidth) best = r;
        }
    }
    return best;
}

- (NSAssetCatalogRendition *)renditionForName:(NSString *)name
                                        scale:(NSUInteger)scale
                                 appearanceID:(NSUInteger)appearanceID
{
    NSAssetCatalogRendition *best = nil;
    NSUInteger bestScore = 0xffffffff;
    for (NSAssetCatalogRendition *r in _renditions) {
        if (r->_facetName == nil || ![r->_facetName isEqual:name] ||
            r->_bitmapData == nil) continue;
        NSUInteger appScore = (r->_appearanceID == appearanceID) ? 0 :
                              (r->_appearanceID == 0 ? 1 : 2);
        NSUInteger scaleScore = r->_scale >= scale ? r->_scale - scale :
                                scale - r->_scale;
        NSUInteger score = appScore * 1000 + scaleScore * 10;
        if (best == nil || score < bestScore ||
            (score == bestScore && r->_pixelWidth > best->_pixelWidth)) {
            best = r;
            bestScore = score;
        }
    }
    return best;
}

- (NSAssetCatalogRendition *)renditionForSourceName:(NSString *)sourceName
                                              width:(NSUInteger)width
{
    for (NSAssetCatalogRendition *r in _renditions) {
        if (r->_pixelWidth == width && [r->_sourceName isEqual:sourceName])
            return r;
    }
    return nil;
}

- (void)dealloc
{
    [_renditions release];
    [_appearanceNames release];
    [super dealloc];
}

@end

NSArray *D2CARReducedLines(NSAssetCatalog *catalog, NSString *label)
{
    NSMutableArray *lines = [NSMutableArray array];
    for (NSAssetCatalogRendition *r in [catalog renditions]) {
        if (r->_facetName == nil || r->_pixelWidth == 0) continue;
        NSString *encoding = D2CAREncodingName(r->_pixelFormat);
        /* assetutil lists bitmap renditions only: DATA/PDF/SVG/colours and
         * icon stacks have no PixelWidth (spec §§3.2, 3.5). */
        if (![encoding isEqual:@"ARGB"] && ![encoding isEqual:@"Gray"] &&
            ![encoding isEqual:@"GA16"]) continue;
        /* host probe: assetutil prints no Appearance field for ID 0 (the
         * system/Aqua rendition).  Report it as "System", as the host does. */
        NSString *appearance = r->_appearanceID == 0 ? @"System" : r->_appearanceName;
        [lines addObject:[NSString stringWithFormat:@"D2R %@ %@ %lu %lu %@ %lux%lu %@",
            label, r->_facetName, (unsigned long)r->_idiom,
            (unsigned long)r->_scale, appearance,
            (unsigned long)r->_pixelWidth, (unsigned long)r->_pixelHeight,
            encoding]];
    }
    return [lines sortedArrayUsingSelector:@selector(compare:)];
}

static int d2inflateGzip(const uint8_t *src, size_t srcLen, uint8_t *dst,
                         size_t dstLen)
{
    z_stream stream;
    memset(&stream, 0, sizeof(stream));
    stream.next_in = (Bytef *)src;
    stream.avail_in = (uInt)srcLen;
    stream.next_out = dst;
    stream.avail_out = (uInt)dstLen;
    /* 15+16: gzip wrapper, as used by CELM compression ID 2 on host files. */
    if (inflateInit2(&stream, 15 + 16) != Z_OK) return -1;
    int rc = inflate(&stream, Z_FINISH);
    if (rc != Z_STREAM_END) rc = -1;
    else rc = (int)stream.total_out;
    inflateEnd(&stream);
    return rc;
}

NSData *D2CARDecodeRGBA(NSAssetCatalogRendition *r)
{
    size_t w = r->_pixelWidth, h = r->_pixelHeight;
    if (w == 0 || h == 0 || w > 8192 || h > 8192 ||
        r->_bitmapData == nil) return nil;
    const uint8_t *src = [r->_bitmapData bytes];
    size_t srcLen = [r->_bitmapData length];
    unsigned char pf[4];
    pf[0] = (unsigned char)(r->_pixelFormat & 0xff);
    pf[1] = (unsigned char)((r->_pixelFormat >> 8) & 0xff);
    pf[2] = (unsigned char)((r->_pixelFormat >> 16) & 0xff);
    pf[3] = (unsigned char)((r->_pixelFormat >> 24) & 0xff);
    BOOL argb = (memcmp(pf, "BGRA", 4) == 0 || memcmp(pf, "WBGR", 4) == 0);
    BOOL gray = (memcmp(pf, " 8AG", 4) == 0);
    if (!argb && !gray) return nil;       /* LZFSE/deepmap/vector: not decoded */
    size_t components = argb ? 4 : 2;     /* GA8 has a gray and an alpha byte */
    size_t expected = w * h * components;
    if (expected / w / h != components) return nil;
    uint8_t *raw = malloc(expected);
    if (raw == NULL) return nil;
    int produced = -1;
    if (r->_compressionID == 0) {
        if (srcLen >= expected) {
            memcpy(raw, src, expected);
            produced = (int)expected;
        }
    } else if (r->_compressionID == 2) {
        produced = d2inflateGzip(src, srcLen, raw, expected);
    }
    if (produced < 0 || (size_t)produced < w * h) {
        free(raw);
        return nil;
    }
    NSMutableData *rgba = [NSMutableData dataWithLength:w * h * 4];
    uint8_t *out = [rgba mutableBytes];
    size_t i;
    if (argb) {
        if ((size_t)produced != expected) { free(raw); return nil; }
        for (i = 0; i < w * h; i++) {
            /* On-disk BGRA -> RGBA; the host's NSBitmapImageRep produces the
             * same bytes (host probe D2-pixels). */
            out[4 * i]     = raw[4 * i + 2];
            out[4 * i + 1] = raw[4 * i + 1];
            out[4 * i + 2] = raw[4 * i];
            out[4 * i + 3] = raw[4 * i + 3];
        }
    } else {
        for (i = 0; i < w * h; i++) {
            uint8_t v = raw[i * (produced == (int)(w * h) ? 1 : 2)];
            uint8_t a = produced == (int)(w * h) ? 255 : raw[i * 2 + 1];
            out[4 * i] = out[4 * i + 1] = out[4 * i + 2] = v;
            out[4 * i + 3] = a;
        }
    }
    free(raw);
    return rgba;
}
