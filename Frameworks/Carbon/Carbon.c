/* SPDX-License-Identifier: MPL-2.0
 * Carbon.c -- Carbon/HIToolbox Text Input Source (TIS) and keyboard layout
 * compatibility exports required by unmodified macOS apps (e.g. Alacritty, MacVim).
 */
#include <stdint.h>
#include <string.h>
#include <pthread.h>
#include <CoreFoundation/CoreFoundation.h>

const CFStringRef kTISPropertyUnicodeKeyLayoutData = CFSTR("TISPropertyUnicodeKeyLayoutData");
const CFStringRef kTISPropertyInputSourceID = CFSTR("TISPropertyInputSourceID");
const CFStringRef kTISNotifySelectedKeyboardInputSourceChanged =
    CFSTR("com.apple.Carbon.TISNotifySelectedKeyboardInputSourceChanged");

static pthread_mutex_t s_tis_lock = PTHREAD_MUTEX_INITIALIZER;
static CFStringRef s_current_source_id = NULL;
static CFStringRef s_ascii_source_id = NULL;

static CFStringRef tis_default_ascii_id(void)
{
    return CFSTR("com.apple.keylayout.US");
}

/* Standard ANSI keyboard type on macOS (ISO=41, JIS=42, ANSI=40). */
uint8_t LMGetKbdType(void)
{
    return 40;
}

void *TISCopyCurrentKeyboardLayoutInputSource(void)
{
    pthread_mutex_lock(&s_tis_lock);
    CFStringRef src = s_current_source_id ? s_current_source_id : tis_default_ascii_id();
    CFRetain(src);
    pthread_mutex_unlock(&s_tis_lock);
    return (void *)src;
}

void *TISCopyCurrentKeyboardInputSource(void)
{
    return TISCopyCurrentKeyboardLayoutInputSource();
}

void *TISCopyCurrentASCIICapableKeyboardInputSource(void)
{
    pthread_mutex_lock(&s_tis_lock);
    CFStringRef src = s_ascii_source_id ? s_ascii_source_id : tis_default_ascii_id();
    CFRetain(src);
    pthread_mutex_unlock(&s_tis_lock);
    return (void *)src;
}

void *TISCopyInputSourceForLanguage(CFStringRef language)
{
    if (language == NULL || CFGetTypeID(language) != CFStringGetTypeID()) {
        return (void *)CFRetain(tis_default_ascii_id());
    }
    char lang[64];
    if (!CFStringGetCString(language, lang, sizeof(lang), kCFStringEncodingUTF8) || lang[0] == '\0') {
        return (void *)CFRetain(tis_default_ascii_id());
    }
    if (strncmp(lang, "en", 2) == 0) {
        return (void *)CFRetain(CFSTR("com.apple.keylayout.US"));
    }
    if (strncmp(lang, "fr", 2) == 0) {
        return (void *)CFRetain(CFSTR("com.apple.keylayout.French"));
    }
    if (strncmp(lang, "de", 2) == 0) {
        return (void *)CFRetain(CFSTR("com.apple.keylayout.German"));
    }
    if (strncmp(lang, "ja", 2) == 0) {
        return (void *)CFRetain(CFSTR("com.apple.inputmethod.Kotoeri.RomajiTyping.Japanese"));
    }
    CFMutableStringRef built = CFStringCreateMutable(kCFAllocatorDefault, 0);
    if (built == NULL) {
        return (void *)CFRetain(tis_default_ascii_id());
    }
    CFStringAppend(built, CFSTR("com.apple.keylayout."));
    CFStringAppend(built, language);
    return (void *)built;
}

int32_t TISSelectInputSource(void *inputSource)
{
    if (inputSource == NULL) {
        return -50; /* paramErr */
    }
    CFStringRef src = (CFStringRef)inputSource;
    if (CFGetTypeID(src) != CFStringGetTypeID()) {
        return -50; /* paramErr */
    }

    Boolean changed = FALSE;
    pthread_mutex_lock(&s_tis_lock);
    CFStringRef prev = s_current_source_id ? s_current_source_id : tis_default_ascii_id();
    if (!CFEqual(prev, src)) {
        changed = TRUE;
        if (s_current_source_id != NULL) {
            CFRelease(s_current_source_id);
        }
        s_current_source_id = CFStringCreateCopy(kCFAllocatorDefault, src);
        /* Track ASCII-capable keylayouts as most recent ASCII source. */
        if (CFStringHasPrefix(src, CFSTR("com.apple.keylayout."))) {
            if (s_ascii_source_id != NULL) {
                CFRelease(s_ascii_source_id);
            }
            s_ascii_source_id = CFStringCreateCopy(kCFAllocatorDefault, src);
        }
    }
    pthread_mutex_unlock(&s_tis_lock);

    if (changed) {
        CFNotificationCenterRef center = CFNotificationCenterGetDistributedCenter();
        if (center != NULL) {
            CFNotificationCenterPostNotification(
                center,
                kTISNotifySelectedKeyboardInputSourceChanged,
                NULL,
                NULL,
                TRUE);
        }
    }
    return 0; /* noErr */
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
    if (propertyKey == NULL) {
        return NULL;
    }
    if (CFEqual(propertyKey, kTISPropertyInputSourceID)) {
        if (inputSource != NULL && CFGetTypeID(inputSource) == CFStringGetTypeID()) {
            return inputSource;
        }
        pthread_mutex_lock(&s_tis_lock);
        CFStringRef cur = s_current_source_id ? s_current_source_id : tis_default_ascii_id();
        pthread_mutex_unlock(&s_tis_lock);
        return (void *)cur;
    }
    if (CFEqual(propertyKey, kTISPropertyUnicodeKeyLayoutData)) {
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
