/* SPDX-License-Identifier: MPL-2.0
 * Carbon.c -- Minimal Carbon/HIToolbox keyboard layout compatibility exports
 * required by unmodified macOS apps (e.g. winit / Alacritty.app).
 */
#include <stdint.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>

const CFStringRef kTISPropertyUnicodeKeyLayoutData = CFSTR("TISPropertyUnicodeKeyLayoutData");

/* Standard ANSI keyboard type on macOS (ISO=41, JIS=42, ANSI=40). */
uint8_t LMGetKbdType(void)
{
    return 40;
}

void *TISCopyCurrentKeyboardLayoutInputSource(void)
{
    return (void *)CFRetain(CFSTR("com.apple.keylayout.US"));
}

/* Minimal valid UCKeyboardLayout header (64 bytes) consumed by CoreServices's
 * UCKeyTranslate implementation. */
static const uint8_t s_us_uchr_stub[64] = {
    0x02, 0x10, 0x00, 0x00, /* keyLayoutHeaderFormat = kUCKeyLayoutHeaderFormat (0x1002 LE) */
    0x00, 0x00, 0x00, 0x00, /* keyLayoutDataVersion */
    0x00, 0x00, 0x00, 0x00, /* keyLayoutFeatureInfoOffset */
    0x01, 0x00, 0x00, 0x00  /* keyboardTypeCount = 1 */
};

static CFDataRef s_us_uchr_data = NULL;

void *TISGetInputSourceProperty(void *inputSource, CFStringRef propertyKey)
{
    (void)inputSource;
    if (propertyKey != NULL &&
        CFEqual(propertyKey, kTISPropertyUnicodeKeyLayoutData)) {
        if (s_us_uchr_data == NULL) {
            s_us_uchr_data = CFDataCreateWithBytesNoCopy(
                kCFAllocatorDefault,
                s_us_uchr_stub,
                (CFIndex)sizeof(s_us_uchr_stub),
                kCFAllocatorNull);
        }
        return (void *)s_us_uchr_data;
    }
    return NULL;
}
