// SPDX-License-Identifier: MPL-2.0
// Host probe: read Helvetica hhea/OS2 metrics via CoreText font tables.
#include <CoreText/CoreText.h>
#include <stdio.h>
#include <stdint.h>

static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static int16_t sbe16(const uint8_t *p) { return (int16_t)be16(p); }

int main(void) {
    CTFontRef f = CTFontCreateWithName(CFSTR("Helvetica"), 24, NULL);
    CFDataRef hhea = CTFontCopyTable(f, kCTFontTableHhea, 0);
    if (hhea) {
        const uint8_t *p = CFDataGetBytePtr(hhea);
        printf("hhea len=%ld asc=%d desc=%d gap=%d\n", (long)CFDataGetLength(hhea),
            sbe16(p + 4), sbe16(p + 6), sbe16(p + 8));
        CFRelease(hhea);
    } else printf("no hhea\n");
    CFDataRef head = CTFontCopyTable(f, kCTFontTableHead, 0);
    if (head) {
        const uint8_t *p = CFDataGetBytePtr(head);
        printf("head upem=%d\n", be16(p + 18));
        CFRelease(head);
    }
    CFDataRef os2 = CTFontCopyTable(f, kCTFontTableOS2, 0);
    if (os2) {
        const uint8_t *p = CFDataGetBytePtr(os2);
        printf("os2 typoAsc=%d typoDesc=%d typoGap=%d winAsc=%d winDesc=%d\n",
            sbe16(p + 68), sbe16(p + 70), sbe16(p + 72), be16(p + 74), be16(p + 76));
        CFRelease(os2);
    }
    printf("CTFont leading=%.3f asc=%.3f desc=%.3f\n", CTFontGetLeading(f), CTFontGetAscent(f), CTFontGetDescent(f));
    CFRelease(f);
    return 0;
}
