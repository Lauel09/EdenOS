/*
 * Y2 item 2 gate: CGS window title/properties.  ERR_* lines are host-vs-guest
 * comparisons (window 0 error paths, which are window-independent).  FUNC_*
 * lines exercise the set/copy cache in the guest; Apple's own round-trip on a
 * real NSWindow was verified on the host with Y2-title-explore2.m.
 * Signatures/results were discovered by calling the host frameworks; no
 * closed binary was disassembled.
 */
#include <stdio.h>
#include <CoreFoundation/CoreFoundation.h>

extern int CGSMainConnectionID(void);
extern int CGSSetWindowTitle(int cid, unsigned int wid, CFStringRef title);
extern int CGSCopyWindowProperty(int cid, unsigned int wid, CFStringRef key, CFTypeRef *value);
extern int CGSSetWindowProperty(int cid, unsigned int wid, CFStringRef key, CFTypeRef value);

static void string_value(const char *label, CFTypeRef v)
{
    char buf[128] = {0};
    if (v != NULL && CFGetTypeID(v) == CFStringGetTypeID())
        CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s=%s\n", label, buf[0] ? buf : "none");
}

int main(void)
{
    printf("Y2TITLE-BEGIN\n");
    int cid = CGSMainConnectionID();
    printf("ERR_CID_VALID=%d\n", cid != 0);
    CFTypeRef v = NULL;
    printf("ERR_SET_BAD=%d\n", CGSSetWindowTitle(cid, 0, CFSTR("x")));
    printf("ERR_SET_NULL_BAD=%d\n", CGSSetWindowTitle(cid, 0, NULL));
    printf("ERR_COPY_BAD=%d\n", CGSCopyWindowProperty(cid, 0, CFSTR("kCGSWindowTitle"), &v));
    printf("ERR_SETPROP_BAD=%d\n", CGSSetWindowProperty(cid, 0, CFSTR("k"), CFSTR("v")));
    printf("ERR_COPYPROP_BAD=%d\n", CGSCopyWindowProperty(cid, 0, CFSTR("k"), &v));

    unsigned int wid = 0x1234;          /* guest: accepted by the title cache */
    printf("FUNC_SET=%d\n", CGSSetWindowTitle(cid, wid, CFSTR("Y2 Test Title")));
    v = NULL;
    printf("FUNC_COPY_RC=%d\n", CGSCopyWindowProperty(cid, wid, CFSTR("kCGSWindowTitle"), &v));
    string_value("FUNC_TITLE", v);

    printf("FUNC_SETPROP=%d\n", CGSSetWindowProperty(cid, wid, CFSTR("y2.key"), CFSTR("y2.value")));
    v = NULL;
    printf("FUNC_COPYPROP_RC=%d\n", CGSCopyWindowProperty(cid, wid, CFSTR("y2.key"), &v));
    string_value("FUNC_PROP", v);

    v = (CFTypeRef)1;
    printf("FUNC_BADKEY_RC=%d\n", CGSCopyWindowProperty(cid, wid, CFSTR("no.such.key"), &v));
    printf("FUNC_BADKEY_NULL=%d\n", v == NULL);

    printf("FUNC_SET_NULL=%d\n", CGSSetWindowTitle(cid, wid, NULL));
    v = NULL;
    CGSCopyWindowProperty(cid, wid, CFSTR("kCGSWindowTitle"), &v);
    string_value("FUNC_TITLE_AFTER_NULL", v);
    printf("Y2TITLE-END\n");
    return 0;
}
