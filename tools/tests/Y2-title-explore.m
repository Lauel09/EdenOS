/* Host-only clean-room exploration of CGS title/property behavior. */
#import <AppKit/AppKit.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

extern int CGSMainConnectionID(void);
extern int CGSSetWindowTitle(int cid, unsigned int wid, CFStringRef title);
extern int CGSCopyWindowProperty(int cid, unsigned int wid, CFStringRef key, CFTypeRef *value);
extern int CGSSetWindowProperty(int cid, unsigned int wid, CFStringRef key, CFTypeRef value);
extern int CGSGetWindowTags(int cid, unsigned int wid, unsigned long long *tags, unsigned int mask);

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    fprintf(stderr, "STEP begin\n");
    @autoreleasepool {
        fprintf(stderr, "STEP cid\n");
        int cid = CGSMainConnectionID();
        printf("CID_VALID=%d\n", cid != 0);
        fprintf(stderr, "STEP window\n");
        NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(10,10,200,100)
            styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        [w setTitle:@"Original Title"];
        unsigned int wid = (unsigned int)[w windowNumber];
        printf("WID_VALID=%d\n", wid != 0);

        fprintf(stderr, "STEP copy\n");
        CFTypeRef v = NULL;
        int rc = CGSCopyWindowProperty(cid, wid, CFSTR("kCGSWindowTitle"), &v);
        printf("COPY_TITLE_RC=%d V=%s\n", rc, v ? "yes" : "no");
        if (v) {
            char buf[256] = {0};
            if (CFGetTypeID(v) == CFStringGetTypeID())
                CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8);
            printf("TITLE_VALUE=%s\n", buf);
        }
        fprintf(stderr, "STEP set\n");
        rc = CGSSetWindowTitle(cid, wid, CFSTR("Changed By CGS"));
        printf("SET_TITLE_RC=%d\n", rc);
        v = NULL;
        rc = CGSCopyWindowProperty(cid, wid, CFSTR("kCGSWindowTitle"), &v);
        printf("COPY2_RC=%d V=%s\n", rc, v ? "yes" : "no");
        if (v) {
            char buf[256] = {0};
            if (CFGetTypeID(v) == CFStringGetTypeID())
                CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8);
            printf("TITLE2_VALUE=%s\n", buf);
        }
        /* Invalid window */
        v = NULL;
        printf("COPY_BAD_RC=%d\n", CGSCopyWindowProperty(cid, 0, CFSTR("kCGSWindowTitle"), &v));
        printf("SET_BAD_RC=%d\n", CGSSetWindowTitle(cid, 0, CFSTR("x")));
        /* Tags */
        unsigned long long tags = 0;
        printf("TAGS_RC=%d TAGS=%llu\n", CGSGetWindowTags(cid, wid, &tags, 0xFFFFFFFF), tags);
    }
    return 0;
}
