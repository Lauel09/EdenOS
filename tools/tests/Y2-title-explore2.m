/* Host-only clean-room exploration: CGS title/property error paths. */
#import <AppKit/AppKit.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

extern int CGSMainConnectionID(void);
extern int CGSSetWindowTitle(int cid, unsigned int wid, CFStringRef title);
extern int CGSCopyWindowProperty(int cid, unsigned int wid, CFStringRef key, CFTypeRef *value);
extern int CGSSetWindowProperty(int cid, unsigned int wid, CFStringRef key, CFTypeRef value);

int main(void)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        fprintf(stderr,"S1\n"); int cid = CGSMainConnectionID();
        fprintf(stderr,"S2\n"); NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(10,10,200,100)
            styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        [w setTitle:@"Original Title"];
        unsigned int wid = (unsigned int)[w windowNumber];
        CFTypeRef v = NULL;

        printf("COPY_BADKEY_RC=%d V=%s\n", CGSCopyWindowProperty(cid, wid, CFSTR("no.such.key"), &v), v?"yes":"no");
        printf("SET_NULLTITLE_RC=%d\n", CGSSetWindowTitle(cid, wid, NULL));
        printf("SET_BAD_RC=%d\n", CGSSetWindowTitle(cid, 0, CFSTR("x")));
        printf("COPY_BADWID_RC=%d\n", CGSCopyWindowProperty(cid, 0, CFSTR("kCGSWindowTitle"), &v));
        printf("SET_PROP_RC=%d\n", CGSSetWindowProperty(cid, wid, CFSTR("test.key"), CFSTR("test.value")));
        v = NULL;
        printf("COPY_PROP_RC=%d\n", CGSCopyWindowProperty(cid, wid, CFSTR("test.key"), &v));
        if (v) {
            char buf[128]={0};
            if (CFGetTypeID(v)==CFStringGetTypeID())
                CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8);
            printf("PROP_VALUE=%s\n", buf);
        }
        v = NULL;
        CGSSetWindowTitle(cid, wid, CFSTR("New Title"));
        CGSCopyWindowProperty(cid, wid, CFSTR("kCGSWindowTitle"), &v);
        if (v) {
            char buf[128]={0};
            if (CFGetTypeID(v)==CFStringGetTypeID())
                CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8);
            printf("TITLE_AFTER_SET=%s\n", buf);
        }
    }
    return 0;
}
