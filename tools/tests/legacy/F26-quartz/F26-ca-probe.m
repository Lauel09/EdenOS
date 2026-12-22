/* SPDX-License-Identifier: MPL-2.0 */
/* F26-ca-probe: host-vs-guest parity facts for the second QuartzCore
 * breadth slice: CATextLayer, CAGradientLayer, CAReplicatorLayer,
 * CAScrollLayer, CAKeyframeAnimation, CAAnimationGroup, CAPropertyAnimation,
 * CAValueFunction, media timing functions, CAMediaTiming overrides and
 * conversion, animation copy-on-add, and CATransaction completion blocks.
 * Every line is "F26 <section> <name>=<value>"; the gate compares host and
 * guest lines check by check.  Usage: F26-ca-probe [png-output-dir] */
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
    int n = snprintf(buf, sizeof buf, "F26trace ");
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
    int n = snprintf(buf, sizeof buf, "F26CRASH sig=%d addr=%p\n", sig,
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
    out(@"F26 px %@.%d,%d=%02x%02x%02x%02x", name, x, y, p[0], p[1], p[2], p[3]);
}

static void bbox(NSString *name)
{
    int x0 = W, y0 = H, x1 = -1, y1 = -1, n = 0;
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
        }
    }
    out(@"F26 bbox %@=%d,%d,%d,%d n=%d", name, x0, y0, x1, y1, n);
}

static void render(NSString *name, CALayer *layer, BOOL hash)
{
    reset();
    CGContextSaveGState(ctx);
    [layer renderInContext:ctx];
    CGContextRestoreGState(ctx);
    CGContextFlush(ctx);
    bbox(name);
    if (hash) out(@"F26 sha %@=%@", name, shaOf(pix, W * H * 4));
}

static void colorFacts(NSString *name, CGColorRef color)
{
    if (color == NULL) {
        out(@"F26 %@", name);
        return;
    }
    const CGFloat *c = CGColorGetComponents(color);
    out(@"F26 %@=%.2f,%.2f,%.2f,%.2f n=%zu", name, c[0], c[1], c[2], c[3],
        CGColorGetNumberOfComponents(color));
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

    /* CATextLayer: property surface, defaults, copy semantics, constants.
     * Glyph rasterization belongs to the text stack, not QuartzCore, so no
     * text pixels are hashed here. */
    trace("section text");
    {
        CATextLayer *t = [CATextLayer layer];
        out(@"F26 text defaults size=%.2f wrapped=%d trunc=%s align=%s subpix=%d stringNil=%d",
            t.fontSize, (int)t.wrapped, [t.truncationMode UTF8String],
            [t.alignmentMode UTF8String], (int)t.allowsFontSubpixelQuantization,
            (int)(t.string == nil));
        colorFacts(@"text fg", t.foregroundColor);

        NSMutableString *m = [NSMutableString stringWithString:@"ab"];
        t.string = m;
        [m appendString:@"cd"];
        out(@"F26 text stringCopy=%@", (NSString *)t.string);

        NSMutableAttributedString *am =
            [[NSMutableAttributedString alloc] initWithString:@"xy"];
        [am addAttribute:@"F26Attr" value:@"v1" range:NSMakeRange(0, 2)];
        t.string = am;
        NSAttributedString *held = (NSAttributedString *)t.string;
        out(@"F26 text attributed len=%lu attr=%@",
            (unsigned long)[held length],
            [held attribute:@"F26Attr" atIndex:0 effectiveRange:NULL]);
        [am release];

        t.fontSize = 12;
        t.alignmentMode = kCAAlignmentCenter;
        t.truncationMode = kCATruncationMiddle;
        t.wrapped = YES;
        t.allowsFontSubpixelQuantization = YES;
        t.foregroundColor = rgb(0, 1, 0, 1);
        out(@"F26 text set size=%.2f align=%s trunc=%s wrapped=%d subpix=%d",
            t.fontSize, [t.alignmentMode UTF8String], [t.truncationMode UTF8String],
            (int)t.wrapped, (int)t.allowsFontSubpixelQuantization);
        colorFacts(@"text fgSet", t.foregroundColor);

        out(@"F26 text consts %s,%s,%s,%s %s,%s,%s,%s,%s",
            [kCATruncationNone UTF8String], [kCATruncationStart UTF8String],
            [kCATruncationEnd UTF8String], [kCATruncationMiddle UTF8String],
            [kCAAlignmentNatural UTF8String], [kCAAlignmentLeft UTF8String],
            [kCAAlignmentRight UTF8String], [kCAAlignmentCenter UTF8String],
            [kCAAlignmentJustified UTF8String]);

        CATextLayer *empty = [CATextLayer layer];
        empty.bounds = CGRectMake(0, 0, W, H);
        render(@"textEmpty", empty, NO);
    }

    /* CAGradientLayer */
    trace("section grad");
    {
        CAGradientLayer *g = [CAGradientLayer layer];
        out(@"F26 grad defaults colorsNil=%d locNil=%d start=%.2f,%.2f end=%.2f,%.2f",
            (int)(g.colors == nil), (int)(g.locations == nil),
            g.startPoint.x, g.startPoint.y, g.endPoint.x, g.endPoint.y);
        out(@"F26 grad consts %s,%s,%s", [kCAGradientLayerAxial UTF8String],
            [kCAGradientLayerRadial UTF8String], [kCAGradientLayerConic UTF8String]);

        NSMutableArray *colors = [NSMutableArray arrayWithObjects:
            (id)rgb(1, 0, 0, 1), (id)rgb(0, 0, 1, 1), nil];
        g.colors = colors;
        [colors addObject:(id)rgb(0, 1, 0, 1)];
        NSMutableArray *locs = [NSMutableArray arrayWithObjects:@0.0, @1.0, nil];
        g.locations = locs;
        [locs addObject:@0.5];
        out(@"F26 grad copy colors=%lu locs=%lu typeSame=%d",
            (unsigned long)[g.colors count], (unsigned long)[g.locations count],
            (int)(g.type == kCAGradientLayerAxial));
        g.startPoint = CGPointMake(0, 0);
        g.endPoint = CGPointMake(1, 1);
        out(@"F26 grad set start=%.2f,%.2f end=%.2f,%.2f",
            g.startPoint.x, g.startPoint.y, g.endPoint.x, g.endPoint.y);

        CAGradientLayer *r = [CAGradientLayer layer];
        r.bounds = CGRectMake(0, 0, 20, 20);
        r.position = CGPointMake(10, 10);
        r.colors = [NSArray arrayWithObjects:
            (id)rgb(1, 0, 0, 1), (id)rgb(1, 0, 0, 1),
            (id)rgb(0, 0, 1, 1), (id)rgb(0, 0, 1, 1), nil];
        r.locations = [NSArray arrayWithObjects:@0.0, @0.4, @0.6, @1.0, nil];
        /* The host gradient paint dithers even solid stops, so only the
         * extent is compared, not pixel values. */
        render(@"grad", r, NO);

        CALayer *clip = [CALayer layer];
        clip.bounds = CGRectMake(0, 0, 10, 10);
        clip.masksToBounds = YES;
        CAGradientLayer *rc = [CAGradientLayer layer];
        rc.bounds = CGRectMake(0, 0, 20, 20);
        rc.colors = r.colors;
        rc.locations = r.locations;
        [clip addSublayer:rc];
        render(@"gradClip", clip, NO);
    }

    /* CAReplicatorLayer */
    trace("section repl");
    {
        CAReplicatorLayer *rep = [CAReplicatorLayer layer];
        out(@"F26 repl defaults count=%ld depth=%d delay=%.2f xform=%d offsets=%.2f,%.2f,%.2f,%.2f",
            (long)rep.instanceCount, (int)rep.preservesDepth, rep.instanceDelay,
            (int)CATransform3DIsIdentity(rep.instanceTransform),
            rep.instanceRedOffset, rep.instanceGreenOffset,
            rep.instanceBlueOffset, rep.instanceAlphaOffset);
        colorFacts(@"repl color", rep.instanceColor);
        rep.instanceCount = 4;
        rep.instanceDelay = 0.25;
        rep.instanceTransform = CATransform3DMakeTranslation(3, 0, 0);
        rep.instanceRedOffset = 0.125;
        out(@"F26 repl set count=%ld delay=%.2f m41=%.2f red=%.3f",
            (long)rep.instanceCount, rep.instanceDelay,
            rep.instanceTransform.m41, rep.instanceRedOffset);

        CAReplicatorLayer *rr = [CAReplicatorLayer layer];
        rr.bounds = CGRectMake(0, 0, 30, 30);
        rr.position = CGPointMake(15, 15);
        rr.instanceCount = 3;
        rr.instanceTransform = CATransform3DMakeTranslation(8, 0, 0);
        CALayer *child = [CALayer layer];
        child.bounds = CGRectMake(0, 0, 4, 4);
        child.position = CGPointMake(4, 15);
        child.backgroundColor = rgb(1, 0, 0, 1);
        [rr addSublayer:child];
        render(@"repl", rr, YES);
        sample(@"repl", 4, 15); sample(@"repl", 12, 15);
        sample(@"repl", 20, 15); sample(@"repl", 26, 15);

    }

    /* CAScrollLayer */
    trace("section scroll");
    {
        CAScrollLayer *s = [CAScrollLayer layer];
        out(@"F26 scroll defaults mode=%s masks=%d", [s.scrollMode UTF8String],
            (int)s.masksToBounds);
        out(@"F26 scroll consts %s,%s,%s,%s", [kCAScrollNone UTF8String],
            [kCAScrollVertically UTF8String], [kCAScrollHorizontally UTF8String],
            [kCAScrollBoth UTF8String]);

        s.bounds = CGRectMake(0, 0, 10, 10);
        CALayer *c = [CALayer layer];
        c.bounds = CGRectMake(0, 0, 30, 30);
        [s addSublayer:c];
        [s scrollToPoint:CGPointMake(5, 6)];
        out(@"F26 scroll point bounds=%.2f,%.2f", s.bounds.origin.x, s.bounds.origin.y);
        [s scrollToRect:CGRectMake(25, 25, 4, 4)];
        out(@"F26 scroll rect bounds=%.2f,%.2f", s.bounds.origin.x, s.bounds.origin.y);
        s.scrollMode = kCAScrollNone;
        [s scrollToPoint:CGPointMake(9, 9)];
        out(@"F26 scroll none bounds=%.2f,%.2f", s.bounds.origin.x, s.bounds.origin.y);
        s.scrollMode = kCAScrollHorizontally;
        [s scrollToPoint:CGPointMake(1, 2)];
        out(@"F26 scroll horiz bounds=%.2f,%.2f", s.bounds.origin.x, s.bounds.origin.y);
        s.scrollMode = kCAScrollVertically;
        [s scrollToPoint:CGPointMake(3, 4)];
        out(@"F26 scroll vert bounds=%.2f,%.2f", s.bounds.origin.x, s.bounds.origin.y);
        s.scrollMode = kCAScrollBoth;
        CALayer *orphan = [CALayer layer];
        out(@"F26 scroll orphanVisible=%.2f,%.2f,%.2f,%.2f",
            orphan.visibleRect.origin.x, orphan.visibleRect.origin.y,
            orphan.visibleRect.size.width, orphan.visibleRect.size.height);

        CAScrollLayer *sr = [CAScrollLayer layer];
        sr.bounds = CGRectMake(0, 0, 10, 10);
        CALayer *sc = [CALayer layer];
        sc.bounds = CGRectMake(0, 0, 20, 20);
        sc.position = CGPointMake(10, 10);
        sc.backgroundColor = rgb(0, 1, 0, 1);
        [sr addSublayer:sc];
        [sr scrollToPoint:CGPointMake(5, 5)];
        out(@"F26 scroll visible=%.2f,%.2f,%.2f,%.2f",
            sc.visibleRect.origin.x, sc.visibleRect.origin.y,
            sc.visibleRect.size.width, sc.visibleRect.size.height);
        render(@"scroll", sr, YES);
        sample(@"scroll", 2, 2); sample(@"scroll", 5, 5); sample(@"scroll", 14, 14);
    }

    /* CAKeyframeAnimation */
    trace("section kf");
    {
        CAKeyframeAnimation *k = [CAKeyframeAnimation animation];
        out(@"F26 kf defaults valuesNil=%d keyTimesNil=%d tfNil=%d pathNil=%d mode=%s tensionNil=%d contNil=%d biasNil=%d rotNil=%d",
            (int)(k.values == nil), (int)(k.keyTimes == nil),
            (int)(k.timingFunctions == nil), (int)(k.path == NULL),
            [k.calculationMode UTF8String], (int)(k.tensionValues == nil),
            (int)(k.continuityValues == nil), (int)(k.biasValues == nil),
            (int)(k.rotationMode == nil));
        out(@"F26 kf consts %s,%s,%s,%s,%s %s,%s",
            [kCAAnimationLinear UTF8String], [kCAAnimationDiscrete UTF8String],
            [kCAAnimationPaced UTF8String], [kCAAnimationCubic UTF8String],
            [kCAAnimationCubicPaced UTF8String],
            [kCAAnimationRotateAuto UTF8String], [kCAAnimationRotateAutoReverse UTF8String]);

        NSMutableArray *v = [NSMutableArray arrayWithObjects:@1, @2, nil];
        k.values = v;
        [v addObject:@3];
        NSMutableArray *tf = [NSMutableArray arrayWithObject:
            [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionLinear]];
        k.timingFunctions = tf;
        [tf addObject:[CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseIn]];
        k.keyTimes = [NSArray arrayWithObjects:@0.0, @0.5, @1.0, nil];
        k.calculationMode = kCAAnimationPaced;
        k.rotationMode = kCAAnimationRotateAuto;
        CGMutablePathRef p = CGPathCreateMutable();
        CGPathAddRect(p, NULL, CGRectMake(0, 0, 5, 5));
        k.path = p;
        CGPathRelease(p);
        CAKeyframeAnimation *kc = [[k copy] autorelease];
        out(@"F26 kf copy same=%d values=%lu tf=%lu keyTimes=%lu path=%d mode=%s rot=%s",
            (int)(kc == k), (unsigned long)[kc.values count],
            (unsigned long)[kc.timingFunctions count],
            (unsigned long)[kc.keyTimes count], (int)(kc.path != NULL),
            [kc.calculationMode UTF8String], [kc.rotationMode UTF8String]);
    }

    /* CAAnimationGroup */
    trace("section group");
    {
        CAAnimationGroup *g = [CAAnimationGroup animation];
        out(@"F26 group defaults animsNil=%d", (int)(g.animations == nil));
        CABasicAnimation *a = [CABasicAnimation animationWithKeyPath:@"opacity"];
        NSMutableArray *list = [NSMutableArray arrayWithObject:a];
        g.animations = list;
        [list addObject:[CABasicAnimation animationWithKeyPath:@"bounds"]];
        CAAnimationGroup *gc = [[g copy] autorelease];
        out(@"F26 group copy count=%lu inner=%s sameAnim=%d",
            (unsigned long)[gc.animations count],
            [NSStringFromClass([[[gc animations] objectAtIndex:0] class]) UTF8String],
            (int)([[gc animations] objectAtIndex:0] == a));
    }

    /* CAPropertyAnimation / CABasicAnimation */
    trace("section prop");
    {
        CAPropertyAnimation *pa = [CAPropertyAnimation animationWithKeyPath:@"opacity"];
        out(@"F26 prop defaults key=%s additive=%d cumulative=%d vfNil=%d",
            [pa.keyPath UTF8String], (int)pa.isAdditive, (int)pa.isCumulative,
            (int)(pa.valueFunction == nil));
        pa.additive = YES;
        pa.cumulative = YES;
        pa.valueFunction = [CAValueFunction functionWithName:kCAValueFunctionScale];
        out(@"F26 prop set key=%s additive=%d cumulative=%d vf=%s",
            [pa.keyPath UTF8String], (int)pa.isAdditive, (int)pa.isCumulative,
            [[pa.valueFunction name] UTF8String]);

        CABasicAnimation *b = [CABasicAnimation animationWithKeyPath:@"position"];
        out(@"F26 prop basic defaults fromNil=%d toNil=%d byNil=%d",
            (int)(b.fromValue == nil), (int)(b.toValue == nil), (int)(b.byValue == nil));
        b.fromValue = @1; b.toValue = @2; b.byValue = @3;
        out(@"F26 prop basic set from=%@ to=%@ by=%@", b.fromValue, b.toValue, b.byValue);

        b.duration = 1.0;
        b.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseIn];
        b.valueFunction = [CAValueFunction functionWithName:kCAValueFunctionTranslateX];
        CABasicAnimation *bc = [[b copy] autorelease];
        out(@"F26 prop copy same=%d fromShared=%d tfShared=%d vfShared=%d dur=%.2f key=%s",
            (int)(bc == b), (int)(bc.fromValue == b.fromValue),
            (int)(bc.timingFunction == b.timingFunction),
            (int)(bc.valueFunction == b.valueFunction), bc.duration,
            [bc.keyPath UTF8String]);

        CALayer *l = [CALayer layer];
        [l addAnimation:b forKey:@"op"];
        b.duration = 2.0;
        out(@"F26 prop addCopy same=%d dur=%.2f orig=%.2f keys=%lu",
            (int)([l animationForKey:@"op"] == b),
            [[l animationForKey:@"op"] duration], b.duration,
            (unsigned long)[[l animationKeys] count]);
        [l removeAnimationForKey:@"op"];
        out(@"F26 prop remove keys=%lu", (unsigned long)[[l animationKeys] count]);
    }

    /* CAValueFunction */
    trace("section vf");
    {
        const char *names[] = {"translate", "translateX", "translateY", "translateZ",
            "scale", "scaleX", "scaleY", "scaleZ", "rotateX", "rotateY", "rotateZ"};
        NSMutableString *s = [NSMutableString string];
        for (int i = 0; i < 11; i++) {
            NSString *n = [NSString stringWithUTF8String:names[i]];
            CAValueFunction *f = [CAValueFunction functionWithName:n];
            [s appendFormat:@"%@%@", i ? @"," : @"", [f name]];
        }
        out(@"F26 vf names=%@", s);
        out(@"F26 vf invalidNil=%d",
            (int)([CAValueFunction functionWithName:@"F26bogus"] == nil));
    }

    /* CAMediaTimingFunction: custom control points round-trip */
    trace("section mtf");
    {
        CAMediaTimingFunction *f =
            [CAMediaTimingFunction functionWithControlPoints:0.1:0.2:0.8:0.9];
        float c[4][2];
        for (int i = 0; i < 4; i++) [f getControlPointAtIndex:i values:c[i]];
        out(@"F26 mtf custom=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f",
            c[0][0], c[0][1], c[1][0], c[1][1], c[2][0], c[2][1], c[3][0], c[3][1]);
    }

    /* CAMediaTiming on layers: defaults, overrides, conversions */
    trace("section timing");
    {
        CALayer *l = [CALayer layer];
        out(@"F26 timing defaults begin=%.2f durInf=%d speed=%.2f offset=%.2f repeat=%.2f rd=%.2f auto=%d fill=%s",
            l.beginTime, (int)isinf(l.duration), l.speed, l.timeOffset,
            l.repeatCount, l.repeatDuration, (int)l.autoreverses, [l.fillMode UTF8String]);
        l.beginTime = 1.25; l.duration = 3.5; l.speed = 0.5; l.timeOffset = 2.0;
        l.repeatCount = 1.5; l.repeatDuration = 4.0; l.autoreverses = YES;
        l.fillMode = kCAFillModeBoth;
        out(@"F26 timing set begin=%.2f dur=%.2f speed=%.2f offset=%.2f repeat=%.2f rd=%.2f auto=%d fill=%s",
            l.beginTime, l.duration, l.speed, l.timeOffset, l.repeatCount,
            l.repeatDuration, (int)l.autoreverses, [l.fillMode UTF8String]);
        l.beginTime = 0; l.duration = INFINITY; l.speed = 1; l.timeOffset = 0;
        l.repeatCount = 0; l.repeatDuration = 0; l.autoreverses = NO;

        CALayer *root = [CALayer layer], *mid = [CALayer layer], *leaf = [CALayer layer];
        [root addSublayer:mid];
        [mid addSublayer:leaf];
        root.speed = 2; root.timeOffset = 0.5; root.beginTime = 0.25;
        mid.speed = 0.5; mid.timeOffset = 1.0;
        out(@"F26 timing conv same=%.3f nil=%.3f down=%.3f up=%.3f midDown=%.3f toLayer=%.3f",
            [leaf convertTime:1.0 fromLayer:leaf], [leaf convertTime:1.0 fromLayer:nil],
            [leaf convertTime:1.0 fromLayer:root], [root convertTime:1.0 fromLayer:leaf],
            [mid convertTime:1.0 fromLayer:root], [leaf convertTime:1.0 toLayer:root]);

        CAAnimation *a = [CAAnimation animation];
        a.speed = 0.25; a.timeOffset = 0.75; a.beginTime = 1.5;
        a.repeatCount = 2.5; a.repeatDuration = 3.5; a.autoreverses = YES;
        a.fillMode = kCAFillModeBoth;
        out(@"F26 timing anim speed=%.2f offset=%.2f begin=%.2f repeat=%.2f rd=%.2f auto=%d fill=%s",
            a.speed, a.timeOffset, a.beginTime, a.repeatCount, a.repeatDuration,
            (int)a.autoreverses, [a.fillMode UTF8String]);
        out(@"F26 timing fill consts %s,%s,%s,%s", [kCAFillModeForwards UTF8String],
            [kCAFillModeBackwards UTF8String], [kCAFillModeBoth UTF8String],
            [kCAFillModeRemoved UTF8String]);
    }

    /* CATransaction completion blocks */
    trace("section tx2");
    {
        static int calls = 0;
        [CATransaction begin];
        [CATransaction setCompletionBlock:^{ calls += 1; }];
        out(@"F26 tx2 blockGetNonNull=%d", (int)([CATransaction completionBlock] != NULL));
        [CATransaction commit];
        out(@"F26 tx2 afterCommit=%d", calls);
        [[NSRunLoop currentRunLoop] runUntilDate:
            [NSDate dateWithTimeIntervalSinceNow:0.05]];
        out(@"F26 tx2 afterLoop=%d", calls);
        [CATransaction begin];
        [CATransaction setValue:^{ calls += 10; } forKey:kCATransactionCompletionBlock];
        [CATransaction commit];
        [[NSRunLoop currentRunLoop] runUntilDate:
            [NSDate dateWithTimeIntervalSinceNow:0.05]];
        out(@"F26 tx2 keyBlock=%d", calls);
        out(@"F26 tx2 key=%s", [kCATransactionCompletionBlock UTF8String]);
    }

    CGContextRelease(ctx);
    trace("end");
    printf("F26-DONE-42\n");
    [pool release];
    return 0;
}
