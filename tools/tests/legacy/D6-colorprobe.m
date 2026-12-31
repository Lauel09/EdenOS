/* D6-colorprobe - ground-truth NSColorSpace facts for sprint 10.
 *
 * Compiles for the host Mac (host SDK, public AppKit API) and the guest
 * ravynOS sysroot.  Prints stable D6-tagged lines so a gate can compare
 * guest against host.  Clean room: SDK headers + host behavior only;
 * no disassembly, no Apple profile bytes are embedded in this source.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <string.h>

#if defined(__edenos__) || defined(__ravynos__)
/* Guest SDK headers predate these SDK APIs; activate the same declarations
 * the SDK uses so this one source compiles on both sides. */
@interface NSColorSpace (D6Probe)
+ (NSArray<NSColorSpace *> *)availableColorSpacesWithModel:(NSInteger)model;
- (instancetype)initWithICCProfileData:(NSData *)iccData;
- (NSData *)ICCProfileData;
@end
#endif

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

/* ---- big-endian ICC readers ------------------------------------------- */
static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static uint16_t be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}
static double s15f16(uint32_t v) { return (int32_t)v / 65536.0; }

/* Print the tag table in a stable form. */
static void dumpICC(const char *key, NSData *data)
{
    if (data == nil) { printf("D6 ICC %s NIL\n", key); return; }
    const uint8_t *p = [data bytes];
    NSUInteger len = [data length];
    if (len < 132) { printf("D6 ICC %s SHORT len=%lu\n", key, (unsigned long)len); return; }
    printf("D6 ICC %s len=%lu hdrsize=%u", key, (unsigned long)len, be32(p));
    printf(" clas=%c%c%c%c", p[12], p[13], p[14], p[15]);
    printf(" space=%c%c%c%c", p[16], p[17], p[18], p[19]);
    printf(" pcs=%c%c%c%c", p[20], p[21], p[22], p[23]);
    printf(" tags=%u\n", be32(p + 128));

    uint32_t n = be32(p + 128);
    if (n > 128) n = 128;
    printf("D6 TAGS %s ", key);
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *e = p + 132 + 12 * i;
        if (e + 12 > p + len) break;
        printf("%c%c%c%c(%u,%u) ", e[0], e[1], e[2], e[3],
               be32(e + 4), be32(e + 8));
    }
    printf("\n");
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *e = p + 132 + 12 * i;
        if (e + 12 > p + len) break;
        char sig[5] = { (char)e[0], (char)e[1], (char)e[2], (char)e[3], 0 };
        uint32_t off = be32(e + 4), sz = be32(e + 8);
        if ((uint64_t)off + sz > len) { printf("D6 TAG %s %s BAD off=%u sz=%u\n", key, sig, off, sz); continue; }
        const uint8_t *t = p + off;
        char type[5] = { (char)t[0], (char)t[1], (char)t[2], (char)t[3], 0 };
        if (strcmp(sig, "desc") == 0) {
            const char *s = "";
            if (strcmp(type, "desc") == 0 && sz >= 12) {
                uint32_t nbytes = be32(t + 8);
                if (nbytes > sz - 12) nbytes = (uint32_t)(sz - 12);
                s = (const char *)(t + 12);
                char flat[256];
                snprintf(flat, sizeof flat, "%.*s", (int)nbytes, s);
                for (char *q = flat; *q != 0; q++) if (*q == ' ') *q = '_';
                printf("D6 TAG %s desc type=desc n=%u s=\"%s\"\n", key, nbytes, flat);
            } else if (strcmp(type, "mluc") == 0 && sz >= 20) {
                uint32_t rec = be32(t + 8), rs = be32(t + 12);
                if (rec > 0 && sz >= 16 + rs) {
                    const uint8_t *r = t + 16;
                    uint32_t sl = be32(r + 4), so = be32(r + 8);
                    if (so + sl <= sz) {
                        printf("D6 TAG %s desc type=mluc lang=%c%c n=%u u16=",
                               key, r[0], r[1], sl / 2);
                        for (uint32_t k = 0; k + 1 < sl && k < 80; k += 2)
                            printf("%04x", be16(t + so + k));
                        printf("\n");
                    }
                }
            } else {
                printf("D6 TAG %s desc type=%s\n", key, type);
            }
        } else if (strcmp(sig, "wtpt") == 0 || strcmp(sig, "bkpt") == 0 ||
                   strcmp(sig, "rXYZ") == 0 || strcmp(sig, "gXYZ") == 0 ||
                   strcmp(sig, "bXYZ") == 0 || strcmp(sig, "kXYZ") == 0) {
            if (strcmp(type, "XYZ ") == 0 && sz >= 20)
                printf("D6 TAG %s %s X=%.8f Y=%.8f Z=%.8f\n", key, sig,
                       s15f16(be32(t + 8)), s15f16(be32(t + 12)), s15f16(be32(t + 16)));
        } else if (strstr(sig, "TRC") != NULL) {
            if (strcmp(type, "curv") == 0 && sz >= 12) {
                uint32_t cnt = be32(t + 8);
                if (cnt == 0) printf("D6 TAG %s %s curv type=identity\n", key, sig);
                else if (cnt == 1 && sz >= 12)
                    printf("D6 TAG %s %s curv type=gamma g=%.8f\n", key, sig,
                           be16(t + 12) / 256.0);
                else {
                    uint32_t show = cnt < 4 ? cnt : 4;
                    printf("D6 TAG %s %s curv type=table n=%u", key, sig, cnt);
                    for (uint32_t k = 0; k < show && 12 + 2 * k + 1 < sz; k++)
                        printf(" v%u=%.8f", k, be16(t + 12 + 2 * k) / 65535.0);
                    if (cnt > 0 && 12 + 2 * (uint64_t)(cnt - 1) + 1 < sz)
                        printf(" last=%.8f", be16(t + 12 + 2 * (cnt - 1)) / 65535.0);
                    printf("\n");
                    uint64_t sum = 0;
                    uint32_t samples[5] = { 1, cnt / 4, cnt / 2, 3 * cnt / 4, cnt - 1 };
                    for (uint32_t i = 0; i < cnt && 12 + 2 * i + 1 < sz; i++)
                        sum += be16(t + 12 + 2 * i);
                    printf("D6 TRCSUM %s %s sum=%llu samples=", key, sig,
                           (unsigned long long)sum);
                    for (int j = 0; j < 5; j++)
                        printf("%u:%.8f ", samples[j],
                               be16(t + 12 + 2 * samples[j]) / 65535.0);
                    printf("\n");
                }
            } else if (strcmp(type, "para") == 0 && sz >= 12) {
                uint16_t fn = be16(t + 8);
                printf("D6 TAG %s %s para type=para fn=%u params=", key, sig, fn);
                uint32_t np = fn == 0 ? 1 : (fn == 1 ? 3 : (fn == 2 ? 4 : (fn == 3 ? 5 : 7)));
                for (uint32_t k = 0; k < np && 12 + 4 * k + 3 < sz; k++)
                    printf("%.8f ", s15f16(be32(t + 12 + 4 * k)));
                printf("\n");
            } else {
                printf("D6 TAG %s %s type=%s\n", key, sig, type);
            }
        }
    }
}

static void dumpSpacesForModel(NSInteger model)
{
    NSArray *arr = [NSColorSpace availableColorSpacesWithModel:model];
    printf("D6 AVAIL model=%ld count=%lu names=", (long)model,
           (unsigned long)[arr count]);
    for (NSColorSpace *sp in arr) {
        NSString *nm = [sp localizedName];
        const char *s = nm == nil ? "NIL" : [[nm stringByReplacingOccurrencesOfString:@" " withString:@"_"] UTF8String];
        printf("%s|", s == NULL ? "NIL" : s);
    }
    printf("\n");
}

static void dumpInitRaw(const char *key, NSData *icc)
{
    NSColorSpace *sp = [[NSColorSpace alloc] initWithICCProfileData:icc];
    if (sp == nil) { printf("D6 INIT %s NIL\n", key); return; }
    NSString *nm = [sp localizedName];
    printf("D6 INIT %s model=%ld comps=%ld name=%s rtlen=%lu\n", key,
           (long)[sp colorSpaceModel], (long)[sp numberOfColorComponents],
           nm == nil ? "NIL" : [[nm stringByReplacingOccurrencesOfString:@" " withString:@"_"] UTF8String],
           (unsigned long)[[sp ICCProfileData] length]);
}

static void dumpInitICC(const char *key, NSData *icc)
{
    if (icc == nil) { printf("D6 INIT %s src=NIL\n", key); return; }
    NSColorSpace *sp = [[NSColorSpace alloc] initWithICCProfileData:icc];
    if (sp == nil) { printf("D6 INIT %s NIL\n", key); return; }
    NSString *nm = [sp localizedName];
    printf("D6 INIT %s model=%ld comps=%ld name=%s",
           key, (long)[sp colorSpaceModel], (long)[sp numberOfColorComponents],
           nm == nil ? "NIL" : [[nm stringByReplacingOccurrencesOfString:@" " withString:@"_"] UTF8String]);
    NSData *rt = [sp ICCProfileData];
    printf(" rtlen=%lu rtsame=%d\n", (unsigned long)[rt length],
           (int)(rt != nil && [rt isEqualToData:icc]));
}

int main(void)
{
    @autoreleasepool {
        /* item 1: NSCustomColorSpace resolves from NSGraphics.h alone. */
        printf("D6 CUSTOM name=%s\n",
               [[NSCustomColorSpace stringByReplacingOccurrencesOfString:@" " withString:@"_"] UTF8String]);

        /* item 2: available spaces in host order for each model. */
        for (NSInteger m = -1; m <= 7; m++) dumpSpacesForModel(m);

        /* item 3: ICC facts (numbers only; no profile bytes printed). */
        NSColorSpace *spaces[] = {
            [NSColorSpace sRGBColorSpace],
            [NSColorSpace displayP3ColorSpace],
            [NSColorSpace genericGamma22GrayColorSpace],
            [NSColorSpace genericGrayColorSpace],
            [NSColorSpace extendedSRGBColorSpace],
            [NSColorSpace adobeRGB1998ColorSpace],
        };
        const char *keys[] = { "sRGB", "P3", "gamma22", "genericGray",
                               "extSRGB", "adobeRGB" };
        for (int i = 0; i < 6; i++) {
            char k[64];
            snprintf(k, sizeof k, "%s", keys[i]);
            NSData *d = [spaces[i] ICCProfileData];
            dumpICC(k, d);
            dumpInitICC(k, d);
        }
        /* invalid ICC data: host behavior pin. */
        NSData *empty = [NSData data];
        NSColorSpace *bad1 = [[NSColorSpace alloc] initWithICCProfileData:empty];
        dumpInitRaw("empty", empty);
        NSMutableData *garbage = [NSMutableData dataWithLength:200];
        dumpInitRaw("garbage", garbage);
        NSData *trunc = [[NSColorSpace sRGBColorSpace] ICCProfileData];
        trunc = [trunc subdataWithRange:NSMakeRange(0, 100)];
        dumpInitRaw("trunc", trunc);

        printf("D6 PROBE DONE\n");
        fflush(stdout);
    }
    return 0;
}
#pragma clang diagnostic pop
