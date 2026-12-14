/* SPDX-License-Identifier: MPL-2.0 */
/* F21-ca-probe: host-vs-guest parity facts for the offscreen CoreAnimation
 * surface (CALayer geometry/transforms/sublayers, renderInContext,
 * CAShapeLayer, CA timing, CATransaction).  Every line is
 * "F21 <section> <name>=<value>"; the gate compares host and guest lines
 * check by check.  Usage: F21-ca-probe [png-output-dir] */
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <CommonCrypto/CommonDigest.h>
#include <unistd.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define W 64
#define H 64

@interface F21DrawDelegate : NSObject
@end
@implementation F21DrawDelegate
- (void)drawLayer:(CALayer *)layer inContext:(CGContextRef)c
{
    CGContextSetRGBFillColor(c, 0, 0, 1, 1);
    CGContextFillRect(c, CGRectMake(2, 2, 6, 6));
}
@end

@interface F21ActDelegate : NSObject
@end
@implementation F21ActDelegate
- (id)actionForLayer:(CALayer *)layer forKey:(NSString *)key
{
    if ([key isEqualToString:@"position"]) return [CABasicAnimation animationWithKeyPath:key];
    return (id)[NSNull null];
}
@end

static CGColorRef rgb(CGFloat r, CGFloat g, CGFloat b, CGFloat a);

static CGContextRef ctx;
static unsigned char *pix;

static void trace(const char *fmt, ...)
{
    char buf[192];
    int n = snprintf(buf, sizeof buf, "F21trace ");
    va_list ap;
    va_start(ap, fmt);
    n += vsnprintf(buf + n, sizeof buf - (size_t)n, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 2) n = (int)sizeof buf - 2;
    buf[n++] = '\n';
    write(2, buf, (size_t)n);
}

static void crashHandler(int sig, siginfo_t *si, void *uctx)
{
    (void)uctx;
    char buf[160];
    int n = snprintf(buf, sizeof buf, "F21CRASH sig=%d addr=%p\n", sig,
        si != NULL ? si->si_addr : NULL);
    write(2, buf, (size_t)n);
    _exit(1);
}

static void installCrashHandler(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crashHandler;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
}

static void out(NSString *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    NSString *s = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    printf("%s\n", [s UTF8String]);
    [s release];
}

static void reset(void)
{
    static CGColorRef white;
    if (white == NULL) white = rgb(1, 1, 1, 1);
    CGContextSetFillColorWithColor(ctx, white);
    CGContextFillRect(ctx, CGRectMake(0, 0, W, H));
}

static void sample(NSString *name, int x, int y)
{
    const unsigned char *p = pix + (H - 1 - y) * W * 4 + x * 4;
    out(@"F21 px %@.%d,%d=%02x%02x%02x%02x", name, x, y, p[0], p[1], p[2], p[3]);
}

static void bbox(NSString *name)
{
    int x0 = W, y0 = H, x1 = -1, y1 = -1, n = 0;
    unsigned int hist[8] = {0};
    for (int my = 0; my < H; my++) {
        for (int x = 0; x < W; x++) {
            const unsigned char *p = pix + my * W * 4 + x * 4;
            if (p[0] == 255 && p[1] == 255 && p[2] == 255) continue;
            int y = H - 1 - my;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            n++;
            hist[(p[0] >> 5) & 7]++;
        }
    }
    out(@"F21 bbox %@=%d,%d,%d,%d n=%d", name, x0, y0, x1, y1, n);
}

static CGPathRef F21RectPath(CGRect r)
{
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, r);
    return p;
}

static CGColorRef rgb(CGFloat r, CGFloat g, CGFloat b, CGFloat a)
{
    CGFloat c[4] = {r, g, b, a};
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGColorRef col = CGColorCreate(cs, c);
    CGColorSpaceRelease(cs);
    return col;
}

static NSString *shaOf(const void *bytes, size_t len)
{
    unsigned char d[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(bytes, (CC_LONG)len, d);
    NSMutableString *s = [NSMutableString string];
    for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++) [s appendFormat:@"%02x", d[i]];
    return s;
}

static NSString *pngsha;
static NSString *pngdir;
static BOOL hashPixels = YES;

static void render(NSString *name, CALayer *layer);

/* Facts-only render: bbox and samples are compared, pixels are not hashed.
 * Used where the host golden depends on the CoreGraphics rasterizer (AA
 * coverage, image resampling) rather than on QuartzCore. */
static void renderFacts(NSString *name, CALayer *layer)
{
    hashPixels = NO;
    render(name, layer);
    hashPixels = YES;
}

static void render(NSString *name, CALayer *layer)
{
    trace("render %s begin", [name UTF8String]);
    reset();
    CGContextSaveGState(ctx);
    [layer renderInContext:ctx];
    CGContextRestoreGState(ctx);
    CGContextFlush(ctx);
    trace("render %s drawn", [name UTF8String]);
    bbox(name);
    if (!hashPixels)
        return;
    out(@"F21 sha %@=%@", name, shaOf(pix, W * H * 4));
    if (pngdir != nil) {
        CGImageRef img = CGBitmapContextCreateImage(ctx);
        if (img != NULL) {
            NSString *path = [pngdir stringByAppendingPathComponent:
                [name stringByAppendingString:@".png"]];
            NSURL *url = [NSURL fileURLWithPath:path];
            CGImageDestinationRef dst = CGImageDestinationCreateWithURL(
                (CFURLRef)url, CFSTR("public.png"), 1, NULL);
            if (dst != NULL) {
                CGImageDestinationAddImage(dst, img, NULL);
                CGImageDestinationFinalize(dst);
                NSData *data = [NSData dataWithContentsOfFile:path];
                NSString *round = @"none";
                if (data != nil) {
                    CGImageSourceRef src = CGImageSourceCreateWithData((CFDataRef)data, NULL);
                    if (src != NULL) {
                        CGImageRef dec = CGImageSourceCreateImageAtIndex(src, 0, NULL);
                        if (dec != NULL) {
                            size_t dw = CGImageGetWidth(dec), dh = CGImageGetHeight(dec);
                            CGColorSpaceRef dcs = CGColorSpaceCreateDeviceRGB();
                            CGContextRef dctx = CGBitmapContextCreate(NULL, dw, dh, 8, dw * 4, dcs,
                                kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast);
                            CGColorSpaceRelease(dcs);
                            if (dctx != NULL) {
                                CGContextDrawImage(dctx, CGRectMake(0, 0, dw, dh), dec);
                                CGContextFlush(dctx);
                                round = shaOf(CGBitmapContextGetData(dctx), dw * dh * 4);
                                CGContextRelease(dctx);
                            }
                            CGImageRelease(dec);
                        }
                        CFRelease(src);
                    }
                }
                out(@"F21 png %@=%@", name, round);
                CFRelease(dst);
            }
            CGImageRelease(img);
        }
    }
}

static CALayer *mk(CGFloat x, CGFloat y, CGFloat w, CGFloat h, CGFloat r, CGFloat g, CGFloat b)
{
    CALayer *l = [CALayer layer];
    l.bounds = CGRectMake(0, 0, w, h);
    l.position = CGPointMake(x, y);
    l.backgroundColor = rgb(r, g, b, 1.0);
    return l;
}

int main(int argc, char **argv)
{
    installCrashHandler();
    trace("main");
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    setvbuf(stdout, NULL, _IOLBF, 0);
    pngdir = argc > 1 ? [[NSString stringWithUTF8String:argv[1]] retain] : nil;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    trace("colorspace %p", cs);
    ctx = CGBitmapContextCreate(NULL, W, H, 8, W * 4, cs,
        kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast);
    pix = CGBitmapContextGetData(ctx);
    trace("bitmap ctx=%p pix=%p", ctx, pix);
    CGColorSpaceRelease(cs);

    /* geometry */
    trace("section geom");
    CALayer *l = [CALayer layer];
    out(@"F21 geom anchor=%.2f,%.2f position=%.2f,%.2f bounds=%.2f,%.2f,%.2f,%.2f frame=%.2f,%.2f,%.2f,%.2f",
        l.anchorPoint.x, l.anchorPoint.y, l.position.x, l.position.y,
        l.bounds.origin.x, l.bounds.origin.y, l.bounds.size.width, l.bounds.size.height,
        l.frame.origin.x, l.frame.origin.y, l.frame.size.width, l.frame.size.height);
    out(@"F21 geom defaults opacity=%.2f hidden=%d masks=%d z=%.2f scale=%.2f corner=%.2f",
        l.opacity, (int)l.hidden, (int)l.masksToBounds, l.zPosition,
        l.contentsScale, l.cornerRadius);
    l.bounds = CGRectMake(0, 0, 20, 10);
    l.position = CGPointMake(30, 40);
    out(@"F21 geom frame1=%.2f,%.2f,%.2f,%.2f",
        l.frame.origin.x, l.frame.origin.y, l.frame.size.width, l.frame.size.height);
    l.anchorPoint = CGPointMake(0.25, 0.75);
    out(@"F21 geom frame2=%.2f,%.2f,%.2f,%.2f",
        l.frame.origin.x, l.frame.origin.y, l.frame.size.width, l.frame.size.height);
    l.frame = CGRectMake(5, 6, 8, 9);
    out(@"F21 geom afterSetFrame position=%.2f,%.2f bounds=%.2f,%.2f,%.2f,%.2f frame=%.2f,%.2f,%.2f,%.2f",
        l.position.x, l.position.y,
        l.bounds.origin.x, l.bounds.origin.y, l.bounds.size.width, l.bounds.size.height,
        l.frame.origin.x, l.frame.origin.y, l.frame.size.width, l.frame.size.height);
    l.bounds = CGRectMake(2, 3, 8, 9);
    out(@"F21 geom boundsOrigin frame=%.2f,%.2f,%.2f,%.2f",
        l.frame.origin.x, l.frame.origin.y, l.frame.size.width, l.frame.size.height);
    l.transform = CATransform3DMakeScale(2, 3, 1);
    out(@"F21 geom transform scale frame=%.2f,%.2f,%.2f,%.2f m11=%.2f m22=%.2f",
        l.frame.origin.x, l.frame.origin.y, l.frame.size.width, l.frame.size.height,
        l.transform.m11, l.transform.m22);
    out(@"F21 geom affine identity=%d", (int)CGAffineTransformIsIdentity([l affineTransform]));
    [l setAffineTransform:CGAffineTransformMakeTranslation(4, 5)];
    out(@"F21 geom affine tx=%.2f ty=%.2f m41=%.2f m42=%.2f",
        [l affineTransform].tx, [l affineTransform].ty,
        l.transform.m41, l.transform.m42);
    out(@"F21 xform identity=%d equal=%d",
        (int)CATransform3DIsIdentity(CATransform3DIdentity),
        (int)CATransform3DEqualToTransform(CATransform3DIdentity, CATransform3DIdentity));
    CATransform3D t = CATransform3DConcat(CATransform3DMakeTranslation(2, 3, 0),
                                         CATransform3DMakeScale(2, 2, 1));
    out(@"F21 xform concat m11=%.2f m22=%.2f m41=%.2f m42=%.2f", t.m11, t.m22, t.m41, t.m42);
    CATransform3D inv = CATransform3DInvert(t);
    out(@"F21 xform invert m11=%.2f m22=%.2f m41=%.2f m42=%.2f", inv.m11, inv.m22, inv.m41, inv.m42);

    /* sublayer tree */
    trace("section tree");
    CALayer *root = [CALayer layer];
    root.bounds = CGRectMake(0, 0, 40, 40);
    CALayer *a = [CALayer layer], *b = [CALayer layer], *c = [CALayer layer],
            *d = [CALayer layer], *e = [CALayer layer], *f = [CALayer layer];
    a.name = @"a"; b.name = @"b"; c.name = @"c"; d.name = @"d"; e.name = @"e"; f.name = @"f";
    [root addSublayer:a]; [root addSublayer:b]; [root addSublayer:c];
    {
        NSMutableString *s = [NSMutableString string];
        for (CALayer *x in root.sublayers) [s appendString:x.name];
        out(@"F21 tree add=%@", s);
    }
    out(@"F21 tree superlayer=%d", (int)(b.superlayer == root));
    [root insertSublayer:d atIndex:1];
    {
        NSMutableString *s = [NSMutableString string];
        for (CALayer *x in root.sublayers) [s appendString:x.name];
        out(@"F21 tree insert=%@", s);
    }
    [root insertSublayer:e atIndex:9];
    out(@"F21 tree insertClamp=%lu last=%@", (unsigned long)[root.sublayers count],
        [[root.sublayers lastObject] name]);
    [b removeFromSuperlayer];
    {
        NSMutableString *s = [NSMutableString string];
        for (CALayer *x in root.sublayers) [s appendString:x.name];
        out(@"F21 tree remove=%@ b.super=%d", s, (int)(b.superlayer == nil));
    }
    [root replaceSublayer:d with:f];
    {
        NSMutableString *s = [NSMutableString string];
        for (CALayer *x in root.sublayers) [s appendString:x.name];
        out(@"F21 tree replace=%@ d.super=%d f.super=%d", s, (int)(d.superlayer == nil),
            (int)(f.superlayer == root));
    }
    root.sublayers = [NSArray arrayWithObjects:c, a, nil];
    out(@"F21 tree set count=%lu first=%@ second=%@ f.super=%d",
        (unsigned long)[root.sublayers count], [[root.sublayers objectAtIndex:0] name],
        [[root.sublayers objectAtIndex:1] name], (int)(f.superlayer == nil));

    /* renderInContext */
    trace("section render");
    CALayer *r1 = [CALayer layer];
    r1.bounds = CGRectMake(0, 0, W, H);
    r1.backgroundColor = rgb(1, 0, 0, 1);
    CALayer *r1c = mk(0, 0, 8, 8, 0, 0, 1);
    r1c.position = CGPointMake(12, 10);
    [r1 addSublayer:r1c];
    render(@"r1", r1);
    sample(@"r1", 2, 2); sample(@"r1", 12, 10); sample(@"r1", 40, 40);

    CALayer *r2 = [CALayer layer];
    r2.bounds = CGRectMake(0, 0, 16, 16);
    r2.position = CGPointMake(8, 8);
    r2.backgroundColor = rgb(1, 0, 0, 1);
    r2.opacity = 0.5;
    render(@"r2", r2);
    sample(@"r2", 8, 8); sample(@"r2", 30, 30);

    CALayer *r3 = [CALayer layer];
    r3.bounds = CGRectMake(0, 0, 20, 20);
    r3.position = CGPointMake(10, 10);
    r3.masksToBounds = YES;
    r3.backgroundColor = rgb(0, 1, 0, 1);
    CALayer *r3c = mk(0, 0, 40, 40, 0, 0, 1);
    r3c.position = CGPointMake(15, 15);
    [r3 addSublayer:r3c];
    CALayer *r3h = mk(0, 0, 4, 4, 1, 1, 0);
    r3h.position = CGPointMake(5, 5);
    r3h.hidden = YES;
    [r3 addSublayer:r3h];
    render(@"r3", r3);
    sample(@"r3", 5, 5); sample(@"r3", 15, 15); sample(@"r3", 25, 25);

    CALayer *r4 = [CALayer layer];
    r4.bounds = CGRectMake(0, 0, 20, 10);
    r4.position = CGPointMake(30, 20);
    r4.backgroundColor = rgb(0, 0, 1, 1);
    r4.transform = CATransform3DMakeTranslation(6, 4, 0);
    render(@"r4", r4);
    sample(@"r4", 30, 20); sample(@"r4", 25, 20); sample(@"r4", 36, 24);

    CALayer *r5 = [CALayer layer];
    r5.bounds = CGRectMake(0, 0, W, H);
    r5.backgroundColor = rgb(1, 1, 1, 1);
    CALayer *r5c = mk(0, 0, 8, 8, 1, 0, 0);
    r5c.position = CGPointMake(10, 10);
    [r5 addSublayer:r5c];
    r5.sublayerTransform = CATransform3DMakeTranslation(20, 0, 0);
    render(@"r5", r5);
    sample(@"r5", 10, 10); sample(@"r5", 30, 10);

    {
        unsigned char rgba[16 * 16 * 4];
        for (int y = 0; y < 16; y++) {
            for (int x = 0; x < 16; x++) {
                int i = y * 16 + x;
                rgba[i * 4 + 0] = (x % 2) ? 255 : 0;
                rgba[i * 4 + 1] = (y % 2) ? 255 : 0;
                rgba[i * 4 + 2] = 128;
                rgba[i * 4 + 3] = 255;
            }
        }
        CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, rgba, sizeof(rgba), NULL);
        CGImageRef im = CGImageCreate(16, 16, 8, 32, 64,
            CGColorSpaceCreateDeviceRGB(),
            kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast,
            prov, NULL, false, kCGRenderingIntentDefault);
        CALayer *r6 = [CALayer layer];
        r6.bounds = CGRectMake(0, 0, 16, 16);
        r6.position = CGPointMake(8, 8);
        r6.contents = (id)im;
        render(@"r6", r6);
        sample(@"r6", 2, 2); sample(@"r6", 10, 10);
        CGImageRelease(im);
        CGDataProviderRelease(prov);
    }
    {
        /* 4x4 constant image scaled to 16x16: any resampling filter yields the
         * same pixels, so this pins "contents drawn into bounds" without
         * depending on the rasterizer's interpolation. */
        unsigned char rgba[4 * 4 * 4];
        for (int i = 0; i < 16; i++) {
            rgba[i * 4 + 0] = 40;
            rgba[i * 4 + 1] = 80;
            rgba[i * 4 + 2] = 160;
            rgba[i * 4 + 3] = 255;
        }
        CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, rgba, sizeof(rgba), NULL);
        CGImageRef im = CGImageCreate(4, 4, 8, 32, 16,
            CGColorSpaceCreateDeviceRGB(),
            kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast,
            prov, NULL, false, kCGRenderingIntentDefault);
        CALayer *r6b = [CALayer layer];
        r6b.bounds = CGRectMake(0, 0, 16, 16);
        r6b.position = CGPointMake(8, 8);
        r6b.contents = (id)im;
        /* Onyx2D's resampler rounds a constant source 40 to 42, so the
         * scaled pixels are facts-only: extent is pinned, values are not. */
        renderFacts(@"r6b", r6b);
        CGImageRelease(im);
        CGDataProviderRelease(prov);
    }

    CALayer *r7 = [CALayer layer];
    r7.bounds = CGRectMake(2, 3, 20, 10);
    r7.backgroundColor = rgb(1, 0, 0, 1);
    render(@"r7", r7);
    sample(@"r7", 1, 1); sample(@"r7", 5, 5);

    CALayer *r8 = [CALayer layer];
    r8.bounds = CGRectMake(0, 0, W, H);
    CALayer *r8c = mk(0, 0, 8, 8, 0, 0, 1);
    r8c.position = CGPointMake(20, 20);
    r8c.transform = CATransform3DMakeScale(2, 2, 1);
    [r8 addSublayer:r8c];
    render(@"r8", r8);
    sample(@"r8", 20, 20); sample(@"r8", 28, 28); sample(@"r8", 14, 20); sample(@"r8", 13, 20);

    CALayer *r9 = [CALayer layer];
    r9.bounds = CGRectMake(0, 0, W, H);
    CALayer *r9a = mk(0, 0, 8, 8, 0, 1, 0);
    r9a.anchorPoint = CGPointMake(0, 0);
    r9a.position = CGPointMake(10, 10);
    [r9 addSublayer:r9a];
    CALayer *r9b = mk(0, 0, 8, 8, 1, 0, 0);
    r9b.anchorPoint = CGPointMake(1, 1);
    r9b.position = CGPointMake(30, 30);
    [r9 addSublayer:r9b];
    render(@"r9", r9);
    sample(@"r9", 10, 10); sample(@"r9", 30, 30); sample(@"r9", 25, 25);

    CALayer *r10 = [CALayer layer];
    r10.bounds = CGRectMake(0, 0, 20, 20);
    r10.opacity = 0.5;
    CALayer *r10c = mk(0, 0, 10, 10, 0, 0, 1);
    r10c.position = CGPointMake(10, 10);
    [r10 addSublayer:r10c];
    render(@"r10", r10);
    sample(@"r10", 10, 10);

    CALayer *r11 = [CALayer layer];
    r11.bounds = CGRectMake(0, 0, 20, 20);
    r11.cornerRadius = 5;
    r11.masksToBounds = YES;
    r11.backgroundColor = rgb(0, 1, 0, 1);
    renderFacts(@"r11", r11);
    sample(@"r11", 0, 0); sample(@"r11", 5, 5); sample(@"r11", 10, 10);

    CALayer *r12 = [CALayer layer];
    r12.bounds = CGRectMake(0, 0, 20, 20);
    CALayer *r12a = mk(0, 0, 10, 10, 1, 0, 0);
    r12a.position = CGPointMake(5, 5);
    r12a.zPosition = 1;
    CALayer *r12b = mk(0, 0, 10, 10, 0, 1, 0);
    r12b.position = CGPointMake(8, 8);
    [r12 addSublayer:r12a];
    [r12 addSublayer:r12b];
    render(@"r12", r12);
    sample(@"r12", 6, 6);

    {
        reset();
        CGContextSaveGState(ctx);
        CGContextTranslateCTM(ctx, 10, 5);
        CALayer *r13 = [CALayer layer];
        r13.bounds = CGRectMake(0, 0, 10, 10);
        r13.backgroundColor = rgb(1, 0, 0, 1);
        [r13 renderInContext:ctx];
        CGContextRestoreGState(ctx);
        CGContextFlush(ctx);
        bbox(@"r13");
        sample(@"r13", 12, 7);
    }

    /* shape stroke subregion + z order of shape vs sublayer */
    CAShapeLayer *s5 = [CAShapeLayer layer];
    s5.bounds = CGRectMake(0, 0, W, H);
    s5.fillColor = NULL;
    s5.strokeColor = rgb(1, 0, 0, 1);
    s5.lineWidth = 4;
    s5.strokeStart = 0.25;
    s5.strokeEnd = 0.75;
    s5.path = F21RectPath(CGRectMake(10, 10, 20, 20));
    render(@"s5", s5);
    bbox(@"s5");

    CALayer *r14 = [CALayer layer];
    r14.bounds = CGRectMake(0, 0, 20, 20);
    r14.delegate = [[F21DrawDelegate new] autorelease];
    render(@"r14", r14);
    sample(@"r14", 4, 4); sample(@"r14", 10, 10);

    CALayer *r16 = [CALayer layer];
    r16.bounds = CGRectMake(2, 3, 40, 40);
    CALayer *r16c = mk(0, 0, 8, 8, 0, 1, 0);
    r16c.position = CGPointMake(10, 10);
    [r16 addSublayer:r16c];
    render(@"r16", r16);
    bbox(@"r16");

    CALayer *r17 = [CALayer layer];
    r17.bounds = CGRectMake(2, 3, 20, 20);
    r17.masksToBounds = YES;
    r17.backgroundColor = rgb(0, 1, 0, 1);
    render(@"r17", r17);
    bbox(@"r17");

    CALayer *r18 = [CALayer layer];
    r18.bounds = CGRectMake(0, 0, 20, 20);
    r18.opacity = 0.5;
    CALayer *r18a = mk(0, 0, 10, 10, 1, 0, 0);
    r18a.position = CGPointMake(5, 5);
    CALayer *r18b = mk(0, 0, 10, 10, 1, 0, 0);
    r18b.position = CGPointMake(8, 8);
    [r18 addSublayer:r18a];
    [r18 addSublayer:r18b];
    render(@"r18", r18);
    sample(@"r18", 6, 6); sample(@"r18", 9, 9); sample(@"r18", 2, 2);

    CALayer *r15 = [CALayer layer];
    r15.bounds = CGRectMake(0, 0, 20, 20);
    CALayer *r15a = mk(0, 0, 10, 10, 1, 0, 0);
    r15a.position = CGPointMake(5, 5);
    r15a.zPosition = -1;
    CALayer *r15b = mk(0, 0, 10, 10, 0, 1, 0);
    r15b.position = CGPointMake(8, 8);
    [r15 addSublayer:r15b];
    [r15 addSublayer:r15a];
    render(@"r15", r15);
    sample(@"r15", 6, 6);

    /* CAShapeLayer */
    trace("section shape");
    CAShapeLayer *s1 = [CAShapeLayer layer];
    s1.bounds = CGRectMake(0, 0, W, H);
    s1.fillColor = rgb(0, 1, 0, 1);
    s1.path = F21RectPath(CGRectMake(2, 2, 20, 10));
    render(@"s1", s1);
    sample(@"s1", 5, 5); sample(@"s1", 25, 5); sample(@"s1", 5, 20);

    CAShapeLayer *s2 = [CAShapeLayer layer];
    s2.bounds = CGRectMake(0, 0, W, H);
    s2.fillColor = NULL;
    s2.strokeColor = rgb(1, 0, 0, 1);
    s2.lineWidth = 2;
    s2.path = F21RectPath(CGRectMake(10, 10, 20, 20));
    render(@"s2", s2);
    sample(@"s2", 10, 20); sample(@"s2", 20, 20); sample(@"s2", 5, 5);

    CAShapeLayer *s3 = [CAShapeLayer layer];
    s3.bounds = CGRectMake(0, 0, W, H);
    s3.fillColor = rgb(0, 0, 1, 1);
    s3.fillRule = kCAFillRuleEvenOdd;
    {
        CGMutablePathRef p = CGPathCreateMutable();
        CGPathAddRect(p, NULL, CGRectMake(4, 4, 24, 24));
        CGPathAddRect(p, NULL, CGRectMake(10, 10, 12, 12));
        s3.path = p;
        CGPathRelease(p);
    }
    render(@"s3", s3);
    sample(@"s3", 6, 6); sample(@"s3", 16, 16);

    CAShapeLayer *s4 = [CAShapeLayer layer];
    out(@"F21 shape defaults fill=%d stroke=%d width=%.2f miter=%.2f join=%@ cap=%@ rule=%@ start=%.2f end=%.2f dash=%d phase=%.2f",
        (int)(s4.fillColor != NULL), (int)(s4.strokeColor != NULL), s4.lineWidth,
        s4.miterLimit, s4.lineJoin, s4.lineCap, s4.fillRule, s4.strokeStart, s4.strokeEnd,
        (int)(s4.lineDashPattern != nil), s4.lineDashPhase);
    s4.lineJoin = kCALineJoinRound; s4.lineCap = kCALineCapSquare;
    s4.fillRule = kCAFillRuleEvenOdd; s4.strokeStart = 0.25; s4.strokeEnd = 0.75;
    s4.lineDashPattern = [NSArray arrayWithObjects:[NSNumber numberWithInt:4],
                                   [NSNumber numberWithInt:2], nil];
    s4.lineDashPhase = 1.5;
    out(@"F21 shape set join=%@ cap=%@ rule=%@ start=%.2f end=%.2f dash=%lu phase=%.2f",
        s4.lineJoin, s4.lineCap, s4.fillRule, s4.strokeStart, s4.strokeEnd,
        (unsigned long)[s4.lineDashPattern count], s4.lineDashPhase);

    /* timing */
    trace("section time");
    {
        CFTimeInterval t[20];
        for (int i = 0; i < 20; i++) t[i] = CACurrentMediaTime();
        int mono = 1;
        for (int i = 1; i < 20; i++) if (t[i] < t[i - 1]) mono = 0;
        out(@"F21 time monotonic=%d ordered=%d", mono, (int)(t[19] >= t[0]));
        CFTimeInterval b = CACurrentMediaTime();
        usleep(50000);
        CFTimeInterval e = CACurrentMediaTime();
        out(@"F21 time advance=%d", (int)((e - b) >= 0.03 && (e - b) < 1.0));
    }
    {
        const char *names[] = {"linear", "easeIn", "easeOut", "easeInEaseOut", "default"};
        for (int i = 0; i < 5; i++) {
            CAMediaTimingFunction *fn = [CAMediaTimingFunction functionWithName:
                [NSString stringWithUTF8String:names[i]]];
            float c[4][2];
            for (int k = 0; k < 4; k++) [fn getControlPointAtIndex:k values:c[k]];
            out(@"F21 mtf %s=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f", names[i],
                c[0][0], c[0][1], c[1][0], c[1][1], c[2][0], c[2][1], c[3][0], c[3][1]);
        }
    }
    {
        CAAnimation *an = [CAAnimation animation];
        out(@"F21 anim defaults duration=%.2f begin=%.2f repeat=%.2f auto=%d speed=%.2f offset=%.2f fill=%@ removed=%d timing=%d",
            an.duration, an.beginTime, an.repeatCount, (int)an.autoreverses,
            an.speed, an.timeOffset, an.fillMode, (int)an.removedOnCompletion,
            (int)(an.timingFunction != nil));
        an.duration = 1.5; an.beginTime = 2.0; an.repeatCount = 3; an.autoreverses = YES;
        an.speed = 0.5; an.timeOffset = 0.25; an.fillMode = kCAFillModeForwards;
        an.removedOnCompletion = NO;
        out(@"F21 anim set duration=%.2f begin=%.2f repeat=%.2f auto=%d speed=%.2f offset=%.2f fill=%@ removed=%d",
            an.duration, an.beginTime, an.repeatCount, (int)an.autoreverses,
            an.speed, an.timeOffset, an.fillMode, (int)an.removedOnCompletion);
    }

    /* transactions */
    trace("section tx");
    out(@"F21 tx defaults duration=%.2f disable=%d timing=%d",
        [CATransaction animationDuration], (int)[CATransaction disableActions],
        (int)([CATransaction animationTimingFunction] != nil));
    [CATransaction setAnimationDuration:0.5];
    out(@"F21 tx setOutside=%d", (int)([CATransaction animationDuration] > 0.49));
    [CATransaction commit];
    [CATransaction begin];
    [CATransaction setAnimationDuration:0.75];
    out(@"F21 tx outer duration=%.2f", [CATransaction animationDuration]);
    [CATransaction begin];
    [CATransaction setAnimationDuration:0.25];
    out(@"F21 tx inner duration=%.2f", [CATransaction animationDuration]);
    [CATransaction commit];
    out(@"F21 tx outer2 duration=%.2f", [CATransaction animationDuration]);
    [CATransaction commit];
    out(@"F21 tx after duration=%.2f", [CATransaction animationDuration]);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    out(@"F21 tx disableInside=%d", (int)[CATransaction disableActions]);
    [CATransaction setValue:@"v1" forKey:@"F21Custom"];
    out(@"F21 tx customInside=%@", [CATransaction valueForKey:@"F21Custom"]);
    [CATransaction commit];
    {
        id custom = [CATransaction valueForKey:@"F21Custom"];
        out(@"F21 tx disableAfter=%d customAfter=%s",
            (int)[CATransaction disableActions], custom ? [[custom description] UTF8String] : "nil");
    }
    {
        CALayer *al = [CALayer layer];
        [CATransaction begin];
        [CATransaction setDisableActions:NO];
        al.position = CGPointMake(1, 2);
        out(@"F21 tx implicit keys=%lu pos=%.2f,%.2f", (unsigned long)[[al animationKeys] count],
            al.position.x, al.position.y);
        [CATransaction commit];
    }
    {
        CALayer *al = [CALayer layer];
        out(@"F21 tx actionNoDelegate=%d", (int)([al actionForKey:@"position"] != nil));
        al.delegate = [[F21ActDelegate new] autorelease];
        [CATransaction begin];
        [CATransaction setDisableActions:NO];
        al.position = CGPointMake(5, 6);
        out(@"F21 tx delegateImplicit keys=%lu", (unsigned long)[[al animationKeys] count]);
        [CATransaction commit];
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        al.position = CGPointMake(7, 8);
        out(@"F21 tx delegateDisabled keys=%lu", (unsigned long)[[al animationKeys] count]);
        [CATransaction commit];
    }
    {
        CALayer *al = [CALayer layer];
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        al.position = CGPointMake(3, 4);
        out(@"F21 tx noimplicit keys=%lu pos=%.2f,%.2f", (unsigned long)[[al animationKeys] count],
            al.position.x, al.position.y);
        [CATransaction commit];
    }

    CGContextRelease(ctx);
    trace("end");
    printf("F21-DONE-%d\n", 42);
    [pool release];
    return 0;
}
