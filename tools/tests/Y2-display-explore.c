/* Host-only clean-room exploration of SLS display getters (names from the
 * SkyLight tbd export list; signatures mirror the public CGDisplay API). */
#include <stdio.h>
#include <CoreGraphics/CoreGraphics.h>

extern unsigned int CGMainDisplayID(void);
extern CGRect SLDisplayBounds(unsigned int d);
extern size_t SLDisplayPixelsWide(unsigned int d);
extern size_t SLDisplayPixelsHigh(unsigned int d);
extern int SLDisplayIsMain(unsigned int d);
extern int SLDisplayIsActive(unsigned int d);
extern int SLDisplayIsOnline(unsigned int d);
extern int SLDisplayIsAsleep(unsigned int d);
extern int SLDisplayIsBuiltin(unsigned int d);
extern int SLDisplayIsCaptured(unsigned int d);
extern double SLDisplayRotation(unsigned int d);
extern unsigned int SLDisplayUnitNumber(unsigned int d);
extern unsigned int SLDisplayVendorNumber(unsigned int d);
extern unsigned int SLDisplayModelNumber(unsigned int d);
extern unsigned int SLDisplaySerialNumber(unsigned int d);
extern size_t SLDisplayBitsPerPixel(unsigned int d);
extern size_t SLDisplayBitsPerSample(unsigned int d);
extern size_t SLDisplaySamplesPerPixel(unsigned int d);
extern size_t SLDisplayBytesPerRow(unsigned int d);
extern unsigned int SLMainDisplayID(void);
extern unsigned int SLDisplayIDToOpenGLDisplayMask(unsigned int d);
extern CGSize SLDisplayScreenSize(unsigned int d);

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    unsigned int d = CGMainDisplayID();
    printf("DID_VALID=%d\n", d != 0);
    CGRect b = SLDisplayBounds(d);
    printf("BOUNDS=%.0f,%.0f,%.0f,%.0f\n", b.origin.x,b.origin.y,b.size.width,b.size.height);
    printf("PIXW=%zu PIXH=%zu\n", SLDisplayPixelsWide(d), SLDisplayPixelsHigh(d));
    printf("ISMAIN=%d ACTIVE=%d ONLINE=%d ASLEEP=%d BUILTIN=%d CAPTURED=%d\n",
        SLDisplayIsMain(d),SLDisplayIsActive(d),SLDisplayIsOnline(d),
        SLDisplayIsAsleep(d),SLDisplayIsBuiltin(d),SLDisplayIsCaptured(d));
    printf("ROTATION=%.1f\n", SLDisplayRotation(d));
    printf("UNIT=%u VENDOR=%u MODEL=%u SERIAL=%u\n", SLDisplayUnitNumber(d),
        SLDisplayVendorNumber(d),SLDisplayModelNumber(d),SLDisplaySerialNumber(d));
    printf("BPP=%zu BPS=%zu SPP=%zu BPR=%zu\n", SLDisplayBitsPerPixel(d),
        SLDisplayBitsPerSample(d),SLDisplaySamplesPerPixel(d),SLDisplayBytesPerRow(d));
    printf("SLMAIN=%u MASK=%u\n", SLMainDisplayID(), SLDisplayIDToOpenGLDisplayMask(d));
    CGSize ss = SLDisplayScreenSize(d);
    printf("SCREENSIZE=%.2f,%.2f\n", ss.width, ss.height);
    return 0;
}
