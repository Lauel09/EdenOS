/* D2-colorprobe - ground-truth NSColorSpace / NSColor values.
 *
 * Compiles for the host Mac (host SDK, public AppKit API) and the guest
 * ravynOS sysroot.  Prints stable D2-tagged lines so a gate can compare
 * guest against host.  Clean room: uses only SDK headers and host behavior
 * (no disassembly, no closed-binary inspection).
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifdef __ravynos__
/* Guest sysroot headers predate these SDK APIs; declare the public methods
 * we exercise so the same source compiles on both sides.  The AppKit build
 * (C1-build-appkit.sh) compiles the real implementations from this tree. */
typedef NS_ENUM(NSInteger, NSColorType) {
    NSColorTypeComponentBased,
    NSColorTypePattern,
    NSColorTypeCatalog
};
@class NSColorSpace;
@interface NSColor (D2Probe)
+ (NSColor *)colorWithSRGBRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha;
+ (NSColor *)colorWithGenericGamma22White:(CGFloat)white alpha:(CGFloat)alpha;
+ (NSColor *)systemRedColor;
+ (NSColor *)systemGreenColor;
+ (NSColor *)systemBlueColor;
+ (NSColor *)systemOrangeColor;
+ (NSColor *)systemYellowColor;
+ (NSColor *)systemBrownColor;
+ (NSColor *)systemPinkColor;
+ (NSColor *)systemPurpleColor;
+ (NSColor *)systemGrayColor;
+ (NSColor *)systemTealColor;
+ (NSColor *)systemIndigoColor;
+ (NSColor *)systemMintColor;
+ (NSColor *)systemCyanColor;
+ (NSColor *)labelColor;
+ (NSColor *)secondaryLabelColor;
+ (NSColor *)controlAccentColor;
- (NSColorType)type;
- (NSColorSpace *)colorSpace;
- (NSColor *)colorUsingColorSpace:(NSColorSpace *)space;
@end
@interface NSColorSpace (D2Probe)
+ (NSColorSpace *)sRGBColorSpace;
+ (NSColorSpace *)genericGamma22GrayColorSpace;
+ (NSColorSpace *)extendedSRGBColorSpace;
+ (NSColorSpace *)extendedGenericGamma22GrayColorSpace;
+ (NSColorSpace *)displayP3ColorSpace;
+ (NSColorSpace *)adobeRGB1998ColorSpace;
+ (NSColorSpace *)genericRGBColorSpace;
+ (NSColorSpace *)genericGrayColorSpace;
+ (NSColorSpace *)genericCMYKColorSpace;
+ (NSColorSpace *)deviceRGBColorSpace;
+ (NSColorSpace *)deviceGrayColorSpace;
+ (NSColorSpace *)deviceCMYKColorSpace;
- (NSInteger)numberOfColorComponents;
- (NSInteger)colorSpaceModel;
- (NSString *)localizedName;
@end
#endif

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void dumpSpace(const char *key, NSColorSpace *sp)
{
    if (sp == nil) { printf("D2 SPACE %s NIL\n", key); return; }
    NSInteger model = [sp colorSpaceModel];
    NSInteger comps = [sp numberOfColorComponents];
    NSString *name = [sp localizedName];
    printf("D2 SPACE %s model=%ld comps=%ld name=%s\n", key,
           (long)model, (long)comps,
           name == nil ? "NIL" : [[name stringByReplacingOccurrencesOfString:@" "
                                                                  withString:@"_"] UTF8String]);
}

static void dumpColor(const char *key, NSColor *c)
{
    if (c == nil) { printf("D2 COLOR %s NIL\n", key); return; }
    /* Catalog/dynamic colors raise on -colorSpace/-getComponents; resolve
       them to a component-based sRGB color first (as Apple's docs advise). */
    if ([c type] == NSColorTypeCatalog) {
        NSColor *resolved = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        printf("D2 TYPE %s catalog->%s\n", key, resolved == nil ? "NIL" : "component");
        if (resolved == nil) { printf("D2 COLOR %s NIL\n", key); return; }
        c = resolved;
    }
    NSColorSpace *sp = [c colorSpace];
    NSString *spname = [sp localizedName];
    NSString *csn = [c colorSpaceName];
    NSInteger n = [c numberOfComponents];
    CGFloat comps[16] = {0};
    if (n > 16) n = 16;
    [c getComponents:comps];
    printf("D2 COLOR %s sp=%s csn=%s model=%ld n=%ld",
           key, spname == nil ? "NIL" : [[spname stringByReplacingOccurrencesOfString:@" " withString:@"_"] UTF8String],
           csn == nil ? "NIL" : [csn UTF8String],
           (long)[sp colorSpaceModel], (long)n);
    for (NSInteger i = 0; i < n; i++) printf(" c%ld=%.6f", (long)i, comps[i]);
    printf("\n");
    /* also force an sRGB conversion and print RGBA */
    NSColor *srgb = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (srgb != nil) {
        CGFloat r=0,g=0,b=0,a=0;
        [srgb getRed:&r green:&g blue:&b alpha:&a];
        printf("D2 SRGB %s r=%.6f g=%.6f b=%.6f a=%.6f\n", key, r,g,b,a);
    } else {
        printf("D2 SRGB %s NIL\n", key);
    }
}

static void dumpConv(const char *key, NSColor *c, NSColorSpace *space)
{
    NSColor *out = [c colorUsingColorSpace:space];
    if (out == nil) { printf("D2 CONV %s NIL\n", key); return; }
    NSInteger n = [out numberOfComponents];
    CGFloat comps[16] = {0};
    if (n > 16) n = 16;
    [out getComponents:comps];
    printf("D2 CONV %s model=%ld n=%ld", key, (long)[[out colorSpace] colorSpaceModel], (long)n);
    for (NSInteger i = 0; i < n; i++) printf(" c%ld=%.6f", (long)i, comps[i]);
    printf("\n");
}

int main(void)
{
    @autoreleasepool {
#if !defined(__ravynos__)
        /* Host only: force Aqua (light) appearance so system colors resolve
         * to light values.  Guest colors are already light value objects. */
        NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        if (aqua != nil) [NSAppearance setCurrentAppearance:aqua];
#endif

        dumpSpace("sRGB", [NSColorSpace sRGBColorSpace]);
        dumpSpace("genericGamma22Gray", [NSColorSpace genericGamma22GrayColorSpace]);
        dumpSpace("extendedSRGB", [NSColorSpace extendedSRGBColorSpace]);
        dumpSpace("extendedGenericGamma22Gray", [NSColorSpace extendedGenericGamma22GrayColorSpace]);
        dumpSpace("displayP3", [NSColorSpace displayP3ColorSpace]);
        dumpSpace("adobeRGB1998", [NSColorSpace adobeRGB1998ColorSpace]);
        dumpSpace("deviceRGB", [NSColorSpace deviceRGBColorSpace]);
        dumpSpace("deviceGray", [NSColorSpace deviceGrayColorSpace]);
        dumpSpace("deviceCMYK", [NSColorSpace deviceCMYKColorSpace]);
        dumpSpace("genericRGB", [NSColorSpace genericRGBColorSpace]);
        dumpSpace("genericGray", [NSColorSpace genericGrayColorSpace]);
        dumpSpace("genericCMYK", [NSColorSpace genericCMYKColorSpace]);

        /* item 2: standard colors (15 + clear) */
        dumpColor("black", [NSColor blackColor]);
        dumpColor("darkGray", [NSColor darkGrayColor]);
        dumpColor("lightGray", [NSColor lightGrayColor]);
        dumpColor("white", [NSColor whiteColor]);
        dumpColor("gray", [NSColor grayColor]);
        dumpColor("red", [NSColor redColor]);
        dumpColor("green", [NSColor greenColor]);
        dumpColor("blue", [NSColor blueColor]);
        dumpColor("cyan", [NSColor cyanColor]);
        dumpColor("yellow", [NSColor yellowColor]);
        dumpColor("magenta", [NSColor magentaColor]);
        dumpColor("orange", [NSColor orangeColor]);
        dumpColor("purple", [NSColor purpleColor]);
        dumpColor("brown", [NSColor brownColor]);
        dumpColor("clear", [NSColor clearColor]);

        /* constructors */
        dumpColor("srgbCtor", [NSColor colorWithSRGBRed:0.2 green:0.4 blue:0.6 alpha:0.8]);
        dumpColor("gamma22Ctor", [NSColor colorWithGenericGamma22White:0.3 alpha:0.7]);
        dumpColor("deviceRGBCtor", [NSColor colorWithDeviceRed:0.2 green:0.4 blue:0.6 alpha:0.8]);

        /* item 3: conversions */
        NSColor *s = [NSColor colorWithSRGBRed:0.25 green:0.5 blue:0.75 alpha:0.9];
        dumpConv("sRGB->deviceRGB", s, [NSColorSpace deviceRGBColorSpace]);
        dumpConv("sRGB->gamma22", s, [NSColorSpace genericGamma22GrayColorSpace]);
        NSColor *d = [NSColor colorWithDeviceRed:0.25 green:0.5 blue:0.75 alpha:0.9];
        dumpConv("deviceRGB->sRGB", d, [NSColorSpace sRGBColorSpace]);
        dumpConv("deviceRGB->gamma22", d, [NSColorSpace genericGamma22GrayColorSpace]);
        NSColor *g = [NSColor colorWithGenericGamma22White:0.5 alpha:0.9];
        dumpConv("gamma22->sRGB", g, [NSColorSpace sRGBColorSpace]);
        dumpConv("gamma22->deviceRGB", g, [NSColorSpace deviceRGBColorSpace]);

        /* extra points to derive the exact sRGB -> genericGamma22Gray curve */
        dumpConv("sRGB(1,0,0)->gamma22", [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1], [NSColorSpace genericGamma22GrayColorSpace]);
        dumpConv("sRGB(0,1,0)->gamma22", [NSColor colorWithSRGBRed:0 green:1 blue:0 alpha:1], [NSColorSpace genericGamma22GrayColorSpace]);
        dumpConv("sRGB(0,0,1)->gamma22", [NSColor colorWithSRGBRed:0 green:0 blue:1 alpha:1], [NSColorSpace genericGamma22GrayColorSpace]);
        dumpConv("sRGB(.5,.5,.5)->gamma22", [NSColor colorWithSRGBRed:0.5 green:0.5 blue:0.5 alpha:1], [NSColorSpace genericGamma22GrayColorSpace]);
        dumpConv("sRGB(.1,.2,.3)->gamma22", [NSColor colorWithSRGBRed:0.1 green:0.2 blue:0.3 alpha:1], [NSColorSpace genericGamma22GrayColorSpace]);
        dumpConv("sRGB(1,1,1)->gamma22", [NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:1], [NSColorSpace genericGamma22GrayColorSpace]);
        dumpConv("sRGB(0,0,0)->gamma22", [NSColor colorWithSRGBRed:0 green:0 blue:0 alpha:1], [NSColorSpace genericGamma22GrayColorSpace]);

        /* item 4: system colors, resolved to sRGB under Aqua */
        dumpColor("sysRed", [NSColor systemRedColor]);
        dumpColor("sysGreen", [NSColor systemGreenColor]);
        dumpColor("sysBlue", [NSColor systemBlueColor]);
        dumpColor("sysOrange", [NSColor systemOrangeColor]);
        dumpColor("sysYellow", [NSColor systemYellowColor]);
        dumpColor("sysBrown", [NSColor systemBrownColor]);
        dumpColor("sysPink", [NSColor systemPinkColor]);
        dumpColor("sysPurple", [NSColor systemPurpleColor]);
        dumpColor("sysGray", [NSColor systemGrayColor]);
        dumpColor("sysTeal", [NSColor systemTealColor]);
        dumpColor("sysIndigo", [NSColor systemIndigoColor]);
        dumpColor("sysMint", [NSColor systemMintColor]);
        dumpColor("sysCyan", [NSColor systemCyanColor]);
        dumpColor("label", [NSColor labelColor]);
        dumpColor("secondaryLabel", [NSColor secondaryLabelColor]);
        dumpColor("controlAccent", [NSColor controlAccentColor]);

        printf("D2 PROBE DONE\n");
        fflush(stdout);
    }
    return 0;
}

#pragma clang diagnostic pop
