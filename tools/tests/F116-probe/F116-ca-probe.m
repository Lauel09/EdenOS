/* SPDX-License-Identifier: MPL-2.0 */
/* F116-ca-probe: host-vs-guest parity facts for the third QuartzCore
 * breadth slice: CALayer renderInContext composition (background, corner
 * radius, masking, anchors, transforms, zPosition, opacity groups,
 * contents), CAShapeLayer rasterization (fill rules, trim, dash, caps),
 * CAGradientLayer axial/radial/conic, deeper CATransaction and CAMediaTiming
 * cases.  Every line is "F116 <section> ..."; the gate compares host and
 * guest lines check by check.  Usage: F116-ca-probe */
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CommonCrypto/CommonDigest.h>
#include <unistd.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#define W 64
#define H 64

static void trace(const char *fmt, ...)
{
    char buf[192];
    int n = snprintf(buf, sizeof buf, "F116trace ");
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
    int n = snprintf(buf, sizeof buf, "F116CRASH sig=%d addr=%p\n", sig,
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

static CGContextRef ctx;
static unsigned char *pix;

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

static void clear(void)
{
    CGContextClearRect(ctx, CGRectMake(0, 0, W, H));
}

static void sample(NSString *name, int x, int y)
{
    const unsigned char *p = pix + (H - 1 - y) * W * 4 + x * 4;
    out(@"F116 px %@.%d,%d=%02x%02x%02x%02x", name, x, y, p[0], p[1], p[2], p[3]);
}

static void bbox(NSString *name)
{
    int x0 = W, y0 = H, x1 = -1, y1 = -1, n = 0;
    for (int my = 0; my < H; my++) {
        for (int x = 0; x < W; x++) {
            const unsigned char *p = pix + my * W * 4 + x * 4;
            if (p[3] == 0) continue;
            int y = H - 1 - my;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            n++;
        }
    }
    out(@"F116 bbox %@=%d,%d,%d,%d n=%d", name, x0, y0, x1, y1, n);
}

static void render(NSString *name, CALayer *layer)
{
    clear();
    CGContextSaveGState(ctx);
    [layer renderInContext:ctx];
    CGContextRestoreGState(ctx);
    CGContextFlush(ctx);
    bbox(name);
    out(@"F116 sha %@=%@", name, shaOf(pix, W * H * 4));
}

static CALayer *solid(CGRect bounds, CGPoint position, CGColorRef color)
{
    CALayer *l = [CALayer layer];
    l.bounds = bounds;
    l.position = position;
    l.backgroundColor = color;
    return l;
}

static void sectionRender(void)
{
    trace("section render");
    CGColorRef red = rgb(1, 0, 0, 1);
    CGColorRef green = rgb(0, 1, 0, 1);
    CGColorRef blue = rgb(0, 0, 1, 1);

    CALayer *bg = solid(CGRectMake(0, 0, 10, 10), CGPointMake(20, 20), red);
    render(@"bg", bg);
    sample(@"bg", 20, 20);
    sample(@"bg", 15, 15);

    CALayer *anch = solid(CGRectMake(0, 0, 10, 10), CGPointMake(5, 5), blue);
    anch.anchorPoint = CGPointMake(0, 0);
    render(@"anchor", anch);

    CALayer *borg = solid(CGRectMake(2, 3, 10, 10), CGPointMake(20, 20), red);
    render(@"boundsOrigin", borg);

    CALayer *fr = [CALayer layer];
    fr.frame = CGRectMake(5, 6, 8, 9);
    fr.backgroundColor = green;
    out(@"F116 geom frame pos=%.1f,%.1f bounds=%.1f,%.1f,%.1f,%.1f",
        fr.position.x, fr.position.y, fr.bounds.origin.x, fr.bounds.origin.y,
        fr.bounds.size.width, fr.bounds.size.height);
    render(@"frame", fr);

    CALayer *corner = solid(CGRectMake(0, 0, 20, 20), CGPointMake(10, 10), red);
    corner.cornerRadius = 6;
    render(@"corner", corner);
    sample(@"corner", 0, 0);
    sample(@"corner", 1, 1);
    sample(@"corner", 3, 3);
    sample(@"corner", 10, 10);
    sample(@"corner", 10, 0);

    unsigned char cimg[16 * 16 * 4];
    for (int i = 0; i < 16 * 16; i++) {
        cimg[i * 4 + 0] = 0;
        cimg[i * 4 + 1] = 0;
        cimg[i * 4 + 2] = 255;
        cimg[i * 4 + 3] = 255;
    }
    CGDataProviderRef cprov = CGDataProviderCreateWithData(NULL, cimg, sizeof cimg, NULL);
    CGColorSpaceRef ccs = CGColorSpaceCreateDeviceRGB();
    CGImageRef cim = CGImageCreate(16, 16, 8, 32, 64, ccs,
        kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast,
        cprov, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(ccs);
    CGDataProviderRelease(cprov);
    CALayer *cornerContents = solid(CGRectMake(0, 0, 20, 20), CGPointMake(10, 10), red);
    cornerContents.cornerRadius = 6;
    cornerContents.contents = (id)cim;
    render(@"cornerContents", cornerContents);
    sample(@"cornerContents", 0, 0);
    sample(@"cornerContents", 1, 1);
    sample(@"cornerContents", 10, 0);

    CALayer *cm = solid(CGRectMake(0, 0, 20, 20), CGPointMake(10, 10), red);
    cm.cornerRadius = 6;
    cm.masksToBounds = YES;
    CALayer *cchild = solid(CGRectMake(0, 0, 30, 30), CGPointMake(10, 10), green);
    [cm addSublayer:cchild];
    render(@"cornerMask", cm);
    sample(@"cornerMask", 0, 0);
    sample(@"cornerMask", 17, 17);
    sample(@"cornerMask", 10, 10);

    CALayer *clip = [CALayer layer];
    clip.bounds = CGRectMake(0, 0, 10, 10);
    clip.position = CGPointMake(10, 10);
    clip.masksToBounds = YES;
    [clip addSublayer:solid(CGRectMake(0, 0, 20, 20), CGPointMake(10, 10), green)];
    render(@"clip", clip);

    CALayer *z = [CALayer layer];
    z.bounds = CGRectMake(0, 0, 30, 30);
    z.position = CGPointMake(15, 15);
    CALayer *za = solid(CGRectMake(0, 0, 10, 10), CGPointMake(5, 5), red);
    za.zPosition = 2;
    CALayer *zb = solid(CGRectMake(0, 0, 10, 10), CGPointMake(5, 5), green);
    zb.zPosition = 0;
    CALayer *zc = solid(CGRectMake(0, 0, 10, 10), CGPointMake(5, 5), blue);
    zc.zPosition = 1;
    [z addSublayer:za];
    [z addSublayer:zb];
    [z addSublayer:zc];
    render(@"zorder", z);
    sample(@"zorder", 5, 5);
    sample(@"zorder", 12, 5);

    CALayer *og = [CALayer layer];
    og.bounds = CGRectMake(0, 0, 30, 30);
    og.position = CGPointMake(15, 15);
    og.opacity = 0.5;
    [og addSublayer:solid(CGRectMake(0, 0, 10, 10), CGPointMake(5, 5), red)];
    [og addSublayer:solid(CGRectMake(0, 0, 10, 10), CGPointMake(9, 9), green)];
    render(@"opacityGroup", og);
    sample(@"opacityGroup", 5, 5);
    sample(@"opacityGroup", 7, 7);
    sample(@"opacityGroup", 9, 9);

    CALayer *os = solid(CGRectMake(0, 0, 10, 10), CGPointMake(5, 5), red);
    os.opacity = 0.5;
    render(@"opacitySingle", os);
    sample(@"opacitySingle", 5, 5);

    CALayer *hid = [CALayer layer];
    hid.bounds = CGRectMake(0, 0, 30, 30);
    CALayer *hc = solid(CGRectMake(0, 0, 10, 10), CGPointMake(5, 5), red);
    hc.hidden = YES;
    [hid addSublayer:hc];
    render(@"hiddenChild", hid);
    hid.hidden = YES;
    hc.hidden = NO;
    render(@"hiddenParent", hid);

    CALayer *sx = [CALayer layer];
    sx.bounds = CGRectMake(0, 0, 40, 40);
    sx.sublayerTransform = CATransform3DMakeScale(2, 2, 1);
    [sx addSublayer:solid(CGRectMake(0, 0, 10, 10), CGPointMake(25, 25), red)];
    render(@"sublayerXform", sx);
    sample(@"sublayerXform", 25, 25);
    sample(@"sublayerXform", 15, 15);
    sample(@"sublayerXform", 35, 35);

    CALayer *st = [CALayer layer];
    st.bounds = CGRectMake(0, 0, 40, 40);
    st.sublayerTransform = CATransform3DMakeTranslation(5, -3, 0);
    [st addSublayer:solid(CGRectMake(0, 0, 10, 10), CGPointMake(10, 10), green)];
    render(@"sublayerTranslate", st);
    sample(@"sublayerTranslate", 15, 7);
    sample(@"sublayerTranslate", 10, 10);

    CALayer *cx = solid(CGRectMake(0, 0, 10, 10), CGPointMake(20, 20), red);
    cx.transform = CATransform3DMakeRotation(M_PI / 4, 0, 0, 1);
    render(@"childXform", cx);

    CALayer *cparent = [CALayer layer];
    cparent.bounds = CGRectMake(0, 0, 40, 40);
    CALayer *cc = solid(CGRectMake(0, 0, 10, 10), CGPointMake(20, 20), red);
    cc.transform = CATransform3DMakeScale(2, 2, 1);
    cc.anchorPoint = CGPointMake(0, 0);
    [cparent addSublayer:cc];
    render(@"childAnchorXform", cparent);

    CALayer *cbo = [CALayer layer];
    cbo.bounds = CGRectMake(0, 0, 40, 40);
    [cbo addSublayer:solid(CGRectMake(2, 3, 8, 8), CGPointMake(20, 20), green)];
    render(@"childBoundsOrigin", cbo);

    CALayer *ov = [CALayer layer];
    ov.bounds = CGRectMake(0, 0, 10, 10);
    [ov addSublayer:solid(CGRectMake(0, 0, 20, 20), CGPointMake(10, 10), green)];
    render(@"overflowChild", ov);

    unsigned char img[2 * 2 * 4] = {
        255, 0, 0, 255, 0, 255, 0, 255,
        0, 0, 255, 255, 255, 255, 255, 255,
    };
    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, img, sizeof img, NULL);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef cg = CGImageCreate(2, 2, 8, 32, 8, cs,
        kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast,
        prov, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(prov);
    CALayer *ct = [CALayer layer];
    ct.bounds = CGRectMake(0, 0, 16, 16);
    ct.contents = (id)cg;
    render(@"contents", ct);
    sample(@"contents", 4, 4);
    sample(@"contents", 4, 12);
    sample(@"contents", 12, 4);
    sample(@"contents", 12, 12);

    CALayer *nest = [CALayer layer];
    nest.bounds = CGRectMake(0, 0, 40, 40);
    nest.opacity = 0.75;
    CALayer *n1 = solid(CGRectMake(0, 0, 16, 16), CGPointMake(10, 10), red);
    n1.zPosition = 1;
    n1.cornerRadius = 4;
    CALayer *n2 = solid(CGRectMake(0, 0, 16, 16), CGPointMake(14, 14), green);
    n2.transform = CATransform3DMakeScale(0.5, 0.5, 1);
    [nest addSublayer:n1];
    [nest addSublayer:n2];
    render(@"nest", nest);
    sample(@"nest", 10, 10);
    sample(@"nest", 14, 14);
}

static void sectionShape(void)
{
    trace("section shape");
    CGColorRef red = rgb(1, 0, 0, 1);
    CGColorRef green = rgb(0, 1, 0, 1);

    CAShapeLayer *s1 = [CAShapeLayer layer];
    CGMutablePathRef p1 = CGPathCreateMutable();
    CGPathAddRect(p1, NULL, CGRectMake(5, 5, 20, 10));
    s1.path = p1;
    s1.fillColor = red;
    render(@"shapeFill", s1);
    sample(@"shapeFill", 10, 10);

    CAShapeLayer *s2 = [CAShapeLayer layer];
    CGMutablePathRef p2 = CGPathCreateMutable();
    CGPathAddRect(p2, NULL, CGRectMake(5, 5, 20, 20));
    CGPathAddRect(p2, NULL, CGRectMake(10, 10, 10, 10));
    s2.path = p2;
    s2.fillColor = red;
    s2.fillRule = kCAFillRuleEvenOdd;
    render(@"shapeEO", s2);
    sample(@"shapeEO", 12, 12);
    sample(@"shapeEO", 7, 7);
    s2.fillRule = kCAFillRuleNonZero;
    render(@"shapeNZ", s2);
    sample(@"shapeNZ", 12, 12);

    CAShapeLayer *s3 = [CAShapeLayer layer];
    CGMutablePathRef p3 = CGPathCreateMutable();
    CGPathMoveToPoint(p3, NULL, 5, 10);
    CGPathAddLineToPoint(p3, NULL, 45, 10);
    s3.path = p3;
    s3.strokeColor = green;
    s3.fillColor = NULL;
    s3.lineWidth = 3;
    s3.strokeStart = 0.25;
    s3.strokeEnd = 0.75;
    render(@"shapeTrim", s3);
    sample(@"shapeTrim", 10, 10);
    sample(@"shapeTrim", 25, 10);
    sample(@"shapeTrim", 40, 10);

    CAShapeLayer *s4 = [CAShapeLayer layer];
    CGMutablePathRef p4 = CGPathCreateMutable();
    CGPathMoveToPoint(p4, NULL, 5, 20);
    CGPathAddLineToPoint(p4, NULL, 40, 20);
    s4.path = p4;
    s4.strokeColor = green;
    s4.fillColor = NULL;
    s4.lineWidth = 3;
    s4.lineDashPattern = [NSArray arrayWithObjects:
        [NSNumber numberWithInt:4], [NSNumber numberWithInt:2], nil];
    s4.lineDashPhase = 1;
    render(@"shapeDash", s4);

    CAShapeLayer *s5 = [CAShapeLayer layer];
    CGMutablePathRef p5 = CGPathCreateMutable();
    CGPathMoveToPoint(p5, NULL, 10, 10);
    CGPathAddLineToPoint(p5, NULL, 40, 10);
    s5.path = p5;
    s5.strokeColor = green;
    s5.fillColor = NULL;
    s5.lineWidth = 6;
    s5.lineCap = kCALineCapRound;
    render(@"shapeRoundCap", s5);
    sample(@"shapeRoundCap", 10, 10);
    sample(@"shapeRoundCap", 10, 12);

    CAShapeLayer *s6 = [CAShapeLayer layer];
    CGMutablePathRef p6 = CGPathCreateMutable();
    CGPathAddRect(p6, NULL, CGRectMake(10, 10, 20, 20));
    s6.path = p6;
    s6.fillColor = red;
    s6.strokeColor = green;
    s6.lineWidth = 4;
    render(@"shapeFillStroke", s6);
    sample(@"shapeFillStroke", 10, 10);
    sample(@"shapeFillStroke", 20, 20);

    CAShapeLayer *s7 = [CAShapeLayer layer];
    render(@"shapeNoPath", s7);

    CAShapeLayer *s8 = [CAShapeLayer layer];
    CGMutablePathRef p8 = CGPathCreateMutable();
    CGPathMoveToPoint(p8, NULL, 5, 5);
    CGPathAddCurveToPoint(p8, NULL, 15, 55, 45, -15, 55, 45);
    s8.path = p8;
    s8.strokeColor = green;
    s8.fillColor = NULL;
    s8.lineWidth = 2;
    s8.strokeStart = 0.2;
    s8.strokeEnd = 0.8;
    render(@"shapeTrimCurve", s8);
}

static const char *nearestStop(int x, int y)
{
    const unsigned char *p = pix + (H - 1 - y) * W * 4 + x * 4;
    static const int stops[4][3] = {{255,0,0},{0,255,0},{0,0,255},{255,255,255}};
    static const char *names[4] = {"r","g","b","w"};
    int best = 0; long bestd = -1;
    for (int i = 0; i < 4; i++) {
        long dr = (long)p[0]-stops[i][0], dg = (long)p[1]-stops[i][1], db = (long)p[2]-stops[i][2];
        long d = dr*dr + dg*dg + db*db;
        if (bestd < 0 || d < bestd) { bestd = d; best = i; }
    }
    return names[best];
}

static void conicMap(NSString *name, CGPoint end)
{
    CAGradientLayer *g = [CAGradientLayer layer];
    g.bounds = CGRectMake(0, 0, 32, 32);
    g.colors = [NSArray arrayWithObjects:
        (id)rgb(1,0,0,1), (id)rgb(0,1,0,1), (id)rgb(0,0,1,1), (id)rgb(1,1,1,1), nil];
    g.locations = [NSArray arrayWithObjects:@0.0, @0.25, @0.5, @0.75, nil];
    g.type = kCAGradientLayerConic;
    g.startPoint = CGPointMake(0.5, 0.5);
    g.endPoint = end;
    clear();
    CGContextSaveGState(ctx);
    [g renderInContext:ctx];
    CGContextRestoreGState(ctx);
    CGContextFlush(ctx);
    out(@"F116 conicmap %@ 30=%s 120=%s 210=%s 300=%s", name,
        nearestStop((int)lround(16 + 8 * cos(M_PI / 6)), (int)lround(16 + 8 * sin(M_PI / 6))),
        nearestStop((int)lround(16 + 8 * cos(M_PI * 2 / 3)), (int)lround(16 + 8 * sin(M_PI * 2 / 3))),
        nearestStop((int)lround(16 + 8 * cos(M_PI * 7 / 6)), (int)lround(16 + 8 * sin(M_PI * 7 / 6))),
        nearestStop((int)lround(16 + 8 * cos(M_PI * 5 / 3)), (int)lround(16 + 8 * sin(M_PI * 5 / 3))));
}

static void sectionGrad(void)
{
    trace("section grad");
    CGColorRef red = rgb(1, 0, 0, 1);
    CGColorRef green = rgb(0, 1, 0, 1);
    CGColorRef blue = rgb(0, 0, 1, 1);
    NSArray *rgba = [NSArray arrayWithObjects:(id)red, (id)green, (id)blue, (id)red, nil];

    CAGradientLayer *g1 = [CAGradientLayer layer];
    g1.bounds = CGRectMake(0, 0, 32, 32);
    g1.colors = [NSArray arrayWithObjects:(id)red, (id)blue, nil];
    g1.startPoint = CGPointMake(0, 0.5);
    g1.endPoint = CGPointMake(1, 0.5);
    render(@"gradAxialH", g1);
    sample(@"gradAxialH", 16, 16);

    CAGradientLayer *g2 = [CAGradientLayer layer];
    g2.bounds = CGRectMake(0, 0, 32, 32);
    g2.colors = [NSArray arrayWithObjects:(id)red, (id)blue, nil];
    g2.startPoint = CGPointMake(0.5, 0);
    g2.endPoint = CGPointMake(0.5, 1);
    render(@"gradAxialV", g2);
    sample(@"gradAxialV", 16, 16);

    CAGradientLayer *g3 = [CAGradientLayer layer];
    g3.bounds = CGRectMake(0, 0, 32, 32);
    g3.colors = [NSArray arrayWithObjects:(id)red, (id)blue, nil];
    g3.type = kCAGradientLayerRadial;
    g3.startPoint = CGPointMake(0.5, 0.5);
    g3.endPoint = CGPointMake(1, 1);
    render(@"gradRadial", g3);
    sample(@"gradRadial", 16, 16);
    sample(@"gradRadial", 28, 28);

    CAGradientLayer *g5 = [CAGradientLayer layer];
    g5.bounds = CGRectMake(0, 0, 32, 32);
    g5.colors = [NSArray arrayWithObjects:(id)red, (id)blue, nil];
    g5.type = kCAGradientLayerRadial;
    g5.startPoint = CGPointMake(0.5, 0.5);
    g5.endPoint = CGPointMake(1, 0.6);
    render(@"gradRadialEllipse", g5);
    sample(@"gradRadialEllipse", 16, 16);
    sample(@"gradRadialEllipse", 26, 16);
    sample(@"gradRadialEllipse", 16, 18);

    CAGradientLayer *g6 = [CAGradientLayer layer];
    g6.bounds = CGRectMake(0, 0, 32, 32);
    g6.colors = [NSArray arrayWithObjects:(id)red, (id)blue, nil];
    g6.type = kCAGradientLayerRadial;
    g6.startPoint = CGPointMake(0.5, 0.5);
    g6.endPoint = CGPointMake(1, 0.5);
    render(@"gradRadialDegenerate", g6);

    CAGradientLayer *g4 = [CAGradientLayer layer];
    g4.colors = rgba;
    g4.type = kCAGradientLayerConic;
    conicMap(@"up", CGPointMake(0.5, 0));
    conicMap(@"right", CGPointMake(1, 0.5));
    conicMap(@"left", CGPointMake(0, 0.5));
    conicMap(@"down", CGPointMake(0.5, 1));
    conicMap(@"diag", CGPointMake(0.8, 0.6));

    CAGradientLayer *g7 = [CAGradientLayer layer];
    g7.bounds = CGRectMake(0, 0, 32, 32);
    g7.colors = rgba;
    g7.locations = [NSArray arrayWithObjects:@0.0, @0.33, @0.66, @1.0, nil];
    g7.type = kCAGradientLayerConic;
    g7.startPoint = CGPointMake(0.5, 0.5);
    g7.endPoint = CGPointMake(0.5, 0);
    render(@"gradConic", g7);
    sample(@"gradConic", 16, 24);
    sample(@"gradConic", 24, 16);
    sample(@"gradConic", 8, 16);
}

static void sectionTx(void)
{
    trace("section tx");

    [CATransaction begin];
    [CATransaction setValue:[NSNumber numberWithDouble:0.75] forKey:kCATransactionAnimationDuration];
    [CATransaction begin];
    out(@"F116 tx inherit=%.2f", [CATransaction animationDuration]);
    [CATransaction setValue:[NSNumber numberWithDouble:0.5] forKey:kCATransactionAnimationDuration];
    [CATransaction commit];
    out(@"F116 tx outerAfterInner=%.2f", [CATransaction animationDuration]);
    [CATransaction commit];
    out(@"F116 tx afterAll=%.2f", [CATransaction animationDuration]);

    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [CATransaction flush];
    out(@"F116 tx flushKeeps=%d", [CATransaction disableActions]);
    [CATransaction commit];
    out(@"F116 tx flushAfter=%d", [CATransaction disableActions]);

    [CATransaction lock];
    [CATransaction unlock];
    out(@"F116 tx lockUnlock=ok");

    out(@"F116 tx consts %s,%s,%s,%s",
        [kCATransactionAnimationDuration UTF8String],
        [kCATransactionDisableActions UTF8String],
        [kCATransactionAnimationTimingFunction UTF8String],
        [kCATransactionCompletionBlock UTF8String]);

    NSMutableString *order = [NSMutableString string];
    [CATransaction begin];
    [CATransaction setCompletionBlock:^{ [order appendString:@"a"]; }];
    [CATransaction begin];
    [CATransaction setCompletionBlock:^{ [order appendString:@"b"]; }];
    [CATransaction commit];
    [CATransaction commit];
    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
        beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    out(@"F116 tx completionOrder=%@", order);
}

static CALayer *timingLayer(CALayer *parent, CFTimeInterval begin, float speed,
    CFTimeInterval offset)
{
    CALayer *l = [CALayer layer];
    l.beginTime = begin;
    l.speed = speed;
    l.timeOffset = offset;
    if (parent != nil) [parent addSublayer:l];
    return l;
}

static void sectionTime(void)
{
    trace("section time");
    CALayer *root = [CALayer layer];
    root.beginTime = 1;
    root.speed = 1;
    CALayer *mid = timingLayer(root, 2, 2, 0.5);
    CALayer *leaf = timingLayer(mid, 0.5, 0.5, 1);

    out(@"F116 time leafToNil=%.4f", [leaf convertTime:4.0 fromLayer:nil]);
    out(@"F116 time nilToLeaf=%.4f", [leaf convertTime:4.0 toLayer:nil]);
    out(@"F116 time leafToMid=%.4f", [leaf convertTime:4.0 fromLayer:mid]);
    out(@"F116 time midToLeaf=%.4f", [leaf convertTime:4.0 toLayer:mid]);

    CALayer *sib = timingLayer(mid, 1, 3, 2);
    out(@"F116 time leafToSib=%.4f", [sib convertTime:4.0 fromLayer:leaf]);
    out(@"F116 time sibToLeaf=%.4f", [leaf convertTime:4.0 fromLayer:sib]);

    CALayer *neg = timingLayer(root, 1, -2, 0);
    out(@"F116 time negUp=%.4f", [neg convertTime:4.0 fromLayer:nil]);
    out(@"F116 time negDown=%.4f", [neg convertTime:4.0 toLayer:nil]);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    installCrashHandler();
    trace("main");
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    setvbuf(stdout, NULL, _IOLBF, 0);

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    ctx = CGBitmapContextCreate(NULL, W, H, 8, W * 4, cs,
        kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast);
    pix = CGBitmapContextGetData(ctx);
    CGColorSpaceRelease(cs);

    sectionRender();
    sectionShape();
    sectionGrad();
    sectionTx();
    sectionTime();

    out(@"F116-DONE-42");
    [pool drain];
    return 0;
}
