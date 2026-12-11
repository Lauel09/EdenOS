/*
 * a16-offscreen — A16 gate: render the AppKit menu bar, a highlighted menu
 * item and normal/pressed/rollover buttons into an NSBitmapImageRep through
 * Onyx2D (no WindowServer, no GPU) and check the pixels.
 *
 * The renderer draws into the bitmap with the same classes the desktop uses:
 * NSMenuBarView (bar titles), NSMenuView (menu items/selection) and
 * NSButtonCell (bezel states).  Pass markers: A16-GATE ... PASS and
 * A16-OFFSCREEN-OK.  Channel order is discovered from swatches so the check
 * is independent of the surface's byte order.
 */

#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import "../../Frameworks/AppKit/NSMenu.subproj/NSMenuBarView.h"
#import "../../Frameworks/AppKit/NSMenu.subproj/NSMenuView.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <dlfcn.h>

#define GATE_W 360
#define GATE_H 300

static void hangHandler(int sig) {
    char buf[512];
    int len = snprintf(buf, sizeof(buf), "A16-HANG sig=%d\n", sig);
    void **fp = (void **)__builtin_frame_address(0);
    int i;
    write(1, buf, len);
    for (i = 0; i < 24 && fp != NULL; i++) {
        void *lr = fp[1];
        Dl_info info;
        if (lr != NULL && dladdr(lr, &info) && info.dli_fname != NULL)
            len = snprintf(buf, sizeof(buf), "A16-BT %d %s+0x%lx\n", i,
                           info.dli_fname,
                           (unsigned long)((char *)lr - (char *)info.dli_fbase));
        else
            len = snprintf(buf, sizeof(buf), "A16-BT %d %p\n", i, lr);
        write(1, buf, len);
        void **next = (void **)fp[0];
        if (next <= fp)
            break;
        fp = next;
    }
    _exit(99);
}

static void mark(const char *name) {
    printf("A16-MARK %s\n", name);
    fflush(stdout);
}

static unsigned char *gData;
static int gBpr;
static int gChannel[4]; /* index of R, G, B, A bytes */
static int gFailures;

static void check(int ok, const char *what, const char *detail) {
    printf("A16-GATE %s %s%s%s\n", ok ? "PASS" : "FAIL", what,
           detail != NULL ? " " : "", detail != NULL ? detail : "");
    if (!ok)
        gFailures++;
}

/* Bitmap backing memory is top-down while drawing coordinates start at the
 * bottom-left, so convert the drawing y into a memory row. */
static void pixel(int x, int y, unsigned char out[4]) {
    unsigned char *p = gData + (GATE_H - 1 - y) * gBpr + x * 4;
    int i;
    for (i = 0; i < 4; i++)
        out[i] = p[i];
}

static int value(unsigned char p[4], int channel) {
    return p[gChannel[channel]];
}

static int near(int v, int expected, int tolerance) {
    int d = v - expected;
    return d < 0 ? -d <= tolerance : d <= tolerance;
}

static void checkPixel(int x, int y, int r, int g, int b, int tolerance,
                       const char *what) {
    unsigned char p[4];
    char detail[128];
    pixel(x, y, p);
    int ok = near(value(p, 0), r, tolerance) &&
             near(value(p, 1), g, tolerance) &&
             near(value(p, 2), b, tolerance);
    snprintf(detail, sizeof(detail), "at %d,%d got %d,%d,%d want %d,%d,%d",
             x, y, value(p, 0), value(p, 1), value(p, 2), r, g, b);
    check(ok, what, detail);
}

/* Pass iff some pixel in the drawing-coord rect is within tolerance of the
 * target on every channel.  Used for 1-px strokes, whose coverage blends
 * with the background depending on sub-pixel alignment. */
static void checkScan(int x0, int y0, int x1, int y1, int r, int g, int b,
                      int tolerance, const char *what) {
    int x, y, found = 0;
    int bestR = 0, bestG = 0, bestB = 0, bestDist = 1 << 30;
    for (y = y0; y <= y1 && !found; y++) {
        for (x = x0; x <= x1; x++) {
            unsigned char p[4];
            int dr, dg, db, dist;
            pixel(x, y, p);
            dr = abs(value(p, 0) - r);
            dg = abs(value(p, 1) - g);
            db = abs(value(p, 2) - b);
            dist = dr + dg + db;
            if (dist < bestDist) {
                bestDist = dist; bestR = value(p, 0); bestG = value(p, 1); bestB = value(p, 2);
            }
            if (dr <= tolerance && dg <= tolerance && db <= tolerance) {
                found = 1;
                break;
            }
        }
    }
    char detail[160];
    snprintf(detail, sizeof(detail),
             "scan %d,%d-%d,%d closest %d,%d,%d want %d,%d,%d",
             x0, y0, x1, y1, bestR, bestG, bestB, r, g, b);
    check(found, what, detail);
}

static void discoverChannels(void) {
    unsigned char pr[4], pg[4], pb[4], pw[4];
    int j;
    pixel(1, 1, pr);
    pixel(3, 1, pg);
    pixel(5, 1, pb);
    pixel(7, 1, pw);
    gChannel[0] = gChannel[1] = gChannel[2] = gChannel[3] = -1;
    for (j = 0; j < 4; j++) {
        if (pr[j] > 240 && pg[j] < 16 && pb[j] < 16)
            gChannel[0] = j;
        if (pg[j] > 240 && pr[j] < 16 && pb[j] < 16)
            gChannel[1] = j;
        if (pb[j] > 240 && pr[j] < 16 && pg[j] < 16)
            gChannel[2] = j;
    }
    for (j = 0; j < 4; j++)
        if (pw[j] > 240 && j != gChannel[0] && j != gChannel[1] && j != gChannel[2])
            gChannel[3] = j;
    check(gChannel[0] >= 0 && gChannel[1] >= 0 && gChannel[2] >= 0 &&
          gChannel[3] >= 0, "pixel-channels", "RGBA discovery");
    for (j = 0; j < 4; j++)
        if (gChannel[j] < 0)
            gChannel[j] = j;
    printf("A16-GATE INFO channels r=%d g=%d b=%d a=%d bpr=%d\n",
           gChannel[0], gChannel[1], gChannel[2], gChannel[3], gBpr);
}

static void drawView(NSView *view, NSGraphicsContext *gc) {
    if (![view lockFocusIfCanDrawInContext:gc])
        return;
    [view drawRect:[view bounds]];
    [view unlockFocus];
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    signal(SIGALRM, hangHandler);
    alarm(150);
    mark("start");
    @autoreleasepool {
        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL pixelsWide:GATE_W pixelsHigh:GATE_H
            bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
            colorSpaceName:NSDeviceRGBColorSpace
            bitmapFormat:NSAlphaFirstBitmapFormat
            bytesPerRow:0 bitsPerPixel:0];
        if (rep == nil) {
            printf("A16-GATE FAIL bitmap (NSBitmapImageRep allocation)\n");
            printf("A16-OFFSCREEN-FAIL\n");
            return 1;
        }
        gData = [rep bitmapData];
        gBpr = [rep bytesPerRow];
        mark("bitmap");
        if (gData == NULL || gBpr < GATE_W * 4) {
            printf("A16-GATE FAIL bitmap (no backing, bpr=%d)\n", gBpr);
            printf("A16-OFFSCREEN-FAIL\n");
            return 1;
        }

        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        if (gc == nil) {
            printf("A16-GATE FAIL context (graphicsContextWithBitmapImageRep nil)\n");
            printf("A16-OFFSCREEN-FAIL\n");
            return 1;
        }
        mark("context");
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:gc];

        [[NSColor whiteColor] setFill];
        NSRectFill(NSMakeRect(0, 0, GATE_W, GATE_H));

        /* Swatches for byte-order discovery (bottom-left, 2 px tall). */
        [[NSColor colorWithCalibratedRed:1 green:0 blue:0 alpha:1] setFill];
        NSRectFill(NSMakeRect(0, 0, 2, 2));
        [[NSColor colorWithCalibratedRed:0 green:1 blue:0 alpha:1] setFill];
        NSRectFill(NSMakeRect(2, 0, 2, 2));
        [[NSColor colorWithCalibratedRed:0 green:0 blue:1 alpha:1] setFill];
        NSRectFill(NSMakeRect(4, 0, 2, 2));
        [[NSColor whiteColor] setFill];
        NSRectFill(NSMakeRect(6, 0, 2, 2));
        [[NSColor blackColor] setFill];
        NSRectFill(NSMakeRect(8, 0, 2, 2));

        mark("swatches");
        discoverChannels();

        /* Main menu: application item + "Shell" with a "Terminal" item. */
        NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
        NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"A16"
            action:NULL keyEquivalent:@""];
        NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"A16"];
        NSMenuItem *quit = [[NSMenuItem alloc] initWithTitle:@"Quit"
            action:@selector(terminate:) keyEquivalent:@"q"];
        [appMenu addItem:quit];
        [appItem setSubmenu:appMenu];
        [mainMenu addItem:appItem];

        NSMenuItem *shellItem = [[NSMenuItem alloc] initWithTitle:@"Shell"
            action:NULL keyEquivalent:@""];
        NSMenu *shellMenu = [[NSMenu alloc] initWithTitle:@"Shell"];
        NSMenuItem *terminal = [[NSMenuItem alloc] initWithTitle:@"Terminal"
            action:@selector(openTerminal:) keyEquivalent:@"t"];
        [shellMenu addItem:terminal];
        [shellMenu addItem:[NSMenuItem separatorItem]];
        [shellMenu addItem:[[NSMenuItem alloc] initWithTitle:@"Close"
            action:@selector(performClose:) keyEquivalent:@"w"]];
        [shellItem setSubmenu:shellMenu];
        [mainMenu addItem:shellItem];

        NSFont *gateFont = [NSFont systemFontOfSize:13.0];
        check(gateFont != nil, "font", gateFont != nil ? "system font" : "no usable system font");

        check([[NSApp mainMenu] isEqual:nil] ||
              [mainMenu numberOfItems] == 2, "menu-structure", "app+Shell");
        check([terminal keyEquivalentModifierMask] == NSCommandKeyMask,
              "menu-key-equivalent", "Terminal Cmd-T");

        /* Menu bar: top 24 px of the bitmap. */
        mark("text");
        {
            NSFont *textFont = [NSFont systemFontOfSize:13.0];
            if (textFont != nil) {
                NSAttributedString *text = [[NSAttributedString alloc]
                    initWithString:@"Ag" attributes:
                    [NSDictionary dictionaryWithObjectsAndKeys:
                        textFont, NSFontAttributeName, nil]];
                mark("text-size");
                [text size];
                mark("text-sized");
                [text drawAtPoint:NSMakePoint(280, 60)];
                mark("text-drawn");
                [text release];
            }
        }

        mark("menu-built");
        NSMenuBarView *bar = [[NSMenuBarView alloc] initWithMenu:mainMenu];
        [bar setFrame:NSMakeRect(0, GATE_H - 24, GATE_W, 24)];
        [bar setHighlightedIndex:1];
        mark("bar-draw");
        drawView(bar, gc);
        mark("bar-drawn");

        NSRect shellRect = [bar rectForMenuAtIndex:1];
        NSPoint shellHit = NSMakePoint(NSMidX(shellRect),
                                       GATE_H - 24 + NSMidY(shellRect));
        NSPoint shellLocal = NSMakePoint(shellHit.x, shellHit.y - (GATE_H - 24));
        check([bar menuIndexAtPoint:shellLocal] == 1, "menubar-hit", "Shell");

        checkPixel(GATE_W - 6, GATE_H - 24 + 12, 242, 242, 242, 12, "menubar-background");
        checkPixel(GATE_W - 6, GATE_H - 24, 140, 140, 140, 12, "menubar-hairline");
        {
            unsigned char p[4];
            NSPoint c = NSMakePoint(NSMinX(shellRect) + 1.0, GATE_H - 24 + 12);
            pixel((int)c.x, (int)c.y, p);
            int selected = near(value(p, 0), 52, 14) &&
                           near(value(p, 1), 93, 14) &&
                           near(value(p, 2), 241, 14);
            char detail[128];
            snprintf(detail, sizeof(detail), "at %d,%d got %d,%d,%d",
                     (int)c.x, (int)c.y, value(p, 0), value(p, 1), value(p, 2));
            check(selected, "menubar-highlight", detail);
        }

        /* Popup menu with row 0 highlighted. */
        mark("menuview-init");
        NSMenuView *menuView = [[NSMenuView alloc] initWithMenu:shellMenu];
        mark("menuview-sized");
        [menuView sizeToFit];
        [menuView setFrameOrigin:NSMakePoint(20, 110)];
        [menuView setHighlightedIndex:0];
        mark("menu-draw");
        drawView(menuView, gc);
        mark("menu-drawn");

        NSRect frame = [menuView frame];
        NSRect row0 = [menuView rectForItemAtIndex:0];
        NSRect row1 = [menuView rectForItemAtIndex:1];
        NSRect row2 = [menuView rectForItemAtIndex:2];
        check([menuView indexOfItemAtPoint:NSMakePoint(10, NSMidY(row1))] == 1,
              "menu-hit", "separator row");
        check([menuView indexOfItemAtPoint:NSMakePoint(10, NSMidY(row0))] == 0,
              "menu-hit", "highlighted row");
        /* lockFocus lays the view out at its frame origin, so drawing
         * coordinates are frame.origin + view coordinates. */
        checkPixel((int)(NSMinX(frame) + 2), (int)(NSMinY(frame) + NSMidY(row0)),
                   52, 93, 241, 14, "menu-selection");
        checkPixel((int)(NSMinX(frame) + 2), (int)(NSMinY(frame) + NSMidY(row2)),
                   250, 250, 250, 10, "menu-row-background");
        checkScan((int)(NSMinX(frame) + 2), (int)NSMinY(frame),
                  (int)(NSMinX(frame) + 2), (int)(NSMinY(frame) + 3),
                  140, 140, 140, 40, "menu-border");
        checkScan((int)(NSMinX(frame) + 30), (int)(NSMinY(frame) + NSMinY(row1)),
                  (int)(NSMaxX(frame) - 30), (int)(NSMinY(frame) + NSMaxY(row1)),
                  191, 191, 191, 45, "menu-separator");

        /* Buttons: normal, pressed and rollover (border only while inside). */
        mark("buttons");
        NSView *host = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, GATE_W, GATE_H)];
        NSButton *normal = [[NSButton alloc] initWithFrame:NSMakeRect(190, 20, 140, 44)];
        [normal setTitle:@""];
        [normal setBezelStyle:NSRoundedBezelStyle];
        [normal setBordered:YES];
        [[normal cell] setControlView:normal];
        CGContextSaveGState([gc graphicsPort]);
        { NSRect f = [normal frame]; CGContextTranslateCTM([gc graphicsPort], f.origin.x, f.origin.y); }
        [[normal cell] drawWithFrame:[normal bounds] inView:normal];
        CGContextRestoreGState([gc graphicsPort]);

        NSButton *pressed = [[NSButton alloc] initWithFrame:NSMakeRect(190, 74, 140, 44)];
        [pressed setTitle:@""];
        [pressed setBezelStyle:NSRoundedBezelStyle];
        [pressed setBordered:YES];
        [[pressed cell] setControlView:pressed];
        [[pressed cell] setHighlighted:YES];
        {
            NSColor *cc = [[NSColor controlColor] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
            NSColor *hc = [[NSColor highlightColor] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
            printf("A16-GATE INFO pressed highlightsBy=%d isHighlighted=%d bezelStyle=%d\n",
                   (int)[[pressed cell] highlightsBy], (int)[[pressed cell] isHighlighted],
                   (int)[[pressed cell] bezelStyle]);
            if (cc != nil)
                printf("A16-GATE INFO controlColor %.4f %.4f %.4f %.4f class=%s\n",
                       [cc redComponent], [cc greenComponent], [cc blueComponent], [cc alphaComponent],
                       [NSStringFromClass([[NSColor controlColor] class]) UTF8String]);
            else
                printf("A16-GATE INFO controlColor nil rawclass=%s\n",
                       [NSStringFromClass([[NSColor controlColor] class]) UTF8String]);
            if (hc != nil)
                printf("A16-GATE INFO highlightColor %.4f %.4f %.4f %.4f class=%s\n",
                       [hc redComponent], [hc greenComponent], [hc blueComponent], [hc alphaComponent],
                       [NSStringFromClass([[NSColor highlightColor] class]) UTF8String]);
            else
                printf("A16-GATE INFO highlightColor nil\n");
            fflush(stdout);
        }
        CGContextSaveGState([gc graphicsPort]);
        { NSRect f = [pressed frame]; CGContextTranslateCTM([gc graphicsPort], f.origin.x, f.origin.y); }
        [[pressed cell] drawWithFrame:[pressed bounds] inView:pressed];
        CGContextRestoreGState([gc graphicsPort]);

        NSButton *rollover = [[NSButton alloc] initWithFrame:NSMakeRect(190, 128, 140, 44)];
        [rollover setTitle:@""];
        [rollover setBezelStyle:NSRoundedBezelStyle];
        [rollover setBordered:YES];
        [rollover setShowsBorderOnlyWhileMouseInside:YES];
        [[rollover cell] setControlView:rollover];
        NSEvent *enter = [NSEvent mouseEventWithType:NSMouseEntered
            location:NSMakePoint(10, 10) modifierFlags:0 window:nil
            clickCount:0 deltaX:0 deltaY:0];
        [rollover mouseEntered:enter];
        CGContextSaveGState([gc graphicsPort]);
        { NSRect f = [rollover frame]; CGContextTranslateCTM([gc graphicsPort], f.origin.x, f.origin.y); }
        [[rollover cell] drawWithFrame:[rollover bounds] inView:rollover];
        CGContextRestoreGState([gc graphicsPort]);

        checkPixel(190 + 70, 20, 0, 0, 0, 24, "button-normal-bottom");
        checkPixel(190 + 139, 20 + 22, 0, 0, 0, 24, "button-normal-edge");
        /* Pressed bezel (NSDrawGrayBezel): black inset ring, interior is
         * controlColor composited over the black bezel rect.  The expected
         * center is derived from the guest's own controlColor. */
        checkScan(190, 74, 329, 76, 0, 0, 0, 24, "button-pressed-ring-bottom");
        checkScan(190, 115, 329, 117, 0, 0, 0, 24, "button-pressed-ring-top");
        {
            NSColor *cc = [[NSColor controlColor] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
            if (cc != nil) {
                CGFloat a = [cc alphaComponent];
                int er = (int)lrint([cc redComponent] * a * 255.0);
                int eg = (int)lrint([cc greenComponent] * a * 255.0);
                int eb = (int)lrint([cc blueComponent] * a * 255.0);
                checkPixel(190 + 70, 74 + 22, er, eg, eb, 30, "button-pressed-center");
            } else
                check(0, "button-pressed-center", "controlColor nil");
        }
        checkPixel(190 + 139, 128 + 22, 0, 0, 0, 24, "button-rollover-bevel");
        [rollover mouseExited:enter];
        /* Erase first: an unbordered redraw paints nothing over the old
         * bevel (in a window the backing store would be cleared for us). */
        [[NSColor whiteColor] setFill];
        NSRectFill([rollover frame]);
        CGContextSaveGState([gc graphicsPort]);
        { NSRect f = [rollover frame]; CGContextTranslateCTM([gc graphicsPort], f.origin.x, f.origin.y); }
        [[rollover cell] drawWithFrame:[rollover bounds] inView:rollover];
        CGContextRestoreGState([gc graphicsPort]);
        checkPixel(190 + 139, 128 + 22, 255, 255, 255, 24, "button-rollover-off");

        (void)host;
        mark("buttons-drawn");
        [NSGraphicsContext restoreGraphicsState];
    }
    mark("summary");

    if (gFailures == 0) {
        printf("A16-OFFSCREEN-OK\n");
        return 0;
    }
    printf("A16-GATE SUMMARY FAIL (%d failures)\n", gFailures);
    printf("A16-OFFSCREEN-FAIL\n");
    return 1;
}
