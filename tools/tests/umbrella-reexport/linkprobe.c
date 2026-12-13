#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern double ApplicationServicesVersionNumber;
extern char ApplicationServicesVersionString[];
extern double CocoaVersionNumber;
extern char CocoaVersionString[];
extern uint32_t ColorSyncAPIVersion(void);
extern unsigned char AXAPIEnabled(void);
extern unsigned char AXIsProcessTrusted(void);
extern char CGColorSpaceCreateDeviceRGB;
extern char CTFontCreateWithName;
extern char CGImageSourceCreateWithURL;
extern char _OBJC_CLASS_$_NSApplication;
extern char _OBJC_CLASS_$_NSString;
extern char _OBJC_CLASS_$_NSManagedObjectContext;
struct NumVersion {
    unsigned char nonRelRev;
    unsigned char stage;
    unsigned char minorAndBugRev;
    unsigned char majorRev;
};
extern struct NumVersion SpeechManagerVersion(void);

int main(void) {
    printf("LINKPROBE BEGIN\n");
    printf("ApplicationServicesVersionNumber %.17g\n", ApplicationServicesVersionNumber);
    printf("ApplicationServicesVersionString %s", ApplicationServicesVersionString);
    if (ApplicationServicesVersionString[0] && ApplicationServicesVersionString[strlen(ApplicationServicesVersionString)-1] != '\n') printf("\n");
    printf("CocoaVersionNumber %.17g\n", CocoaVersionNumber);
    printf("CocoaVersionString %s", CocoaVersionString);
    if (CocoaVersionString[0] && CocoaVersionString[strlen(CocoaVersionString)-1] != '\n') printf("\n");
    printf("ColorSyncAPIVersion 0x%08x\n", ColorSyncAPIVersion());
    printf("AXAPIEnabled %d\n", AXAPIEnabled());
    printf("AXIsProcessTrusted %d\n", AXIsProcessTrusted());
    struct NumVersion sv = SpeechManagerVersion();
    uint32_t spacked = 0;
    memcpy(&spacked, &sv, sizeof(spacked));
    printf("SpeechManagerVersion 0x%08x\n", spacked);
    printf("BIND CoreGraphics %d\n", (void *)&CGColorSpaceCreateDeviceRGB != NULL);
    printf("BIND CoreText %d\n", (void *)&CTFontCreateWithName != NULL);
    printf("BIND ImageIO %d\n", (void *)&CGImageSourceCreateWithURL != NULL);
    printf("BIND AppKit %d\n", (void *)&_OBJC_CLASS_$_NSApplication != NULL);
    printf("BIND Foundation %d\n", (void *)&_OBJC_CLASS_$_NSString != NULL);
    printf("BIND CoreData %d\n", (void *)&_OBJC_CLASS_$_NSManagedObjectContext != NULL);
    printf("LINKPROBE PASS\n");
    return 0;
}
