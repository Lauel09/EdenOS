/* SPDX-License-Identifier: MPL-2.0
 * Carbon.c -- Carbon/HIToolbox Text Input Source (TIS), keyboard layout, and
 * hardware key modifier compatibility exports required by unmodified macOS apps
 * (e.g. Alacritty, MacVim, Sublime Text, Transmission, Firefox, iTerm2).
 */
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>

const CFStringRef kTISPropertyUnicodeKeyLayoutData = CFSTR("TISPropertyUnicodeKeyLayoutData");
const CFStringRef kTISPropertyInputSourceID = CFSTR("TISPropertyInputSourceID");
const CFStringRef kTISPropertyInputSourceIsASCIICapable =
    CFSTR("TISPropertyInputSourceIsASCIICapable");
const CFStringRef kTISPropertyBundleID = CFSTR("TSMInputSourcePropertyBundleID");
const CFStringRef kTISPropertyInputSourceCategory = CFSTR("TISPropertyInputSourceCategory");
const CFStringRef kTISPropertyInputSourceIsEnabled = CFSTR("TSMInputSourcePropertyIsEnabled");
const CFStringRef kTISPropertyInputSourceLanguages = CFSTR("TISPropertyInputSourceLanguages");
const CFStringRef kTISPropertyInputSourceType = CFSTR("TISPropertyInputSourceType");
const CFStringRef kTISPropertyLocalizedName = CFSTR("TSMInputSourcePropertyLocalizedName");
const CFStringRef kTISNotifySelectedKeyboardInputSourceChanged =
    CFSTR("com.apple.Carbon.TISNotifySelectedKeyboardInputSourceChanged");

/* Carbon Event Manager modifier masks (HIToolbox/Events.h). */
#define EDEN_CARBON_CMD_KEY     0x0100U
#define EDEN_CARBON_SHIFT_KEY   0x0200U
#define EDEN_CARBON_ALPHA_LOCK  0x0400U
#define EDEN_CARBON_OPTION_KEY  0x0800U
#define EDEN_CARBON_CONTROL_KEY 0x1000U

/* CoreGraphics CGEventFlags masks (CoreGraphics/CGEventTypes.h). */
#define EDEN_CG_FLAG_ALPHA_SHIFT 0x00010000ULL
#define EDEN_CG_FLAG_SHIFT       0x00020000ULL
#define EDEN_CG_FLAG_CONTROL     0x00040000ULL
#define EDEN_CG_FLAG_ALTERNATE   0x00080000ULL
#define EDEN_CG_FLAG_COMMAND     0x00100000ULL

static pthread_mutex_t s_tis_lock = PTHREAD_MUTEX_INITIALIZER;
static CFStringRef s_current_source_id = NULL;
static CFStringRef s_ascii_source_id = NULL;
static CFDataRef s_us_uchr_data = NULL;
static CFArrayRef s_langs_en = NULL;
static CFArrayRef s_langs_fr = NULL;
static CFArrayRef s_langs_de = NULL;
static CFArrayRef s_langs_ja = NULL;

static CFStringRef tis_default_ascii_id(void)
{
    return CFSTR("com.apple.keylayout.US");
}

static CFArrayRef tis_cached_lang_array(CFArrayRef *slot, CFStringRef code)
{
    pthread_mutex_lock(&s_tis_lock);
    if (*slot == NULL) {
        const void *vals[1] = { code };
        *slot = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
    }
    CFArrayRef result = *slot;
    pthread_mutex_unlock(&s_tis_lock);
    return result;
}

/* Standard ANSI keyboard type on macOS (ISO=41, JIS=42, ANSI=40). */
uint8_t LMGetKbdType(void)
{
    return 40;
}

/* Returns current hardware keyboard modifier state using Carbon Events.h bits. */
uint32_t GetCurrentKeyModifiers(void)
{
    typedef uint64_t (*cg_flags_state_fn)(int32_t);
    cg_flags_state_fn fn = (cg_flags_state_fn)dlsym(RTLD_DEFAULT, "CGEventSourceFlagsState");
    if (fn == NULL) {
        return 0;
    }
    /* kCGEventSourceStateCombinedSessionState == 0 */
    uint64_t flags = fn(0);
    uint32_t mods = 0;
    if (flags & EDEN_CG_FLAG_COMMAND) {
        mods |= EDEN_CARBON_CMD_KEY;
    }
    if (flags & EDEN_CG_FLAG_SHIFT) {
        mods |= EDEN_CARBON_SHIFT_KEY;
    }
    if (flags & EDEN_CG_FLAG_ALPHA_SHIFT) {
        mods |= EDEN_CARBON_ALPHA_LOCK;
    }
    if (flags & EDEN_CG_FLAG_ALTERNATE) {
        mods |= EDEN_CARBON_OPTION_KEY;
    }
    if (flags & EDEN_CG_FLAG_CONTROL) {
        mods |= EDEN_CARBON_CONTROL_KEY;
    }
    return mods;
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

void *TISCopyCurrentASCIICapableKeyboardLayoutInputSource(void)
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

void *TISGetInputSourceProperty(void *inputSource, CFStringRef propertyKey)
{
    if (inputSource == NULL || propertyKey == NULL) {
        return NULL;
    }
    if (CFGetTypeID(inputSource) != CFStringGetTypeID() ||
        CFGetTypeID(propertyKey) != CFStringGetTypeID()) {
        return NULL;
    }

    CFStringRef src = (CFStringRef)inputSource;
    Boolean is_layout = CFStringHasPrefix(src, CFSTR("com.apple.keylayout."));

    if (CFEqual(propertyKey, kTISPropertyInputSourceID)) {
        return inputSource;
    }
    if (CFEqual(propertyKey, kTISPropertyUnicodeKeyLayoutData)) {
        pthread_mutex_lock(&s_tis_lock);
        if (s_us_uchr_data == NULL) {
            s_us_uchr_data = CFDataCreateWithBytesNoCopy(
                kCFAllocatorDefault,
                s_us_uchr_stub,
                (CFIndex)sizeof(s_us_uchr_stub),
                kCFAllocatorNull);
        }
        CFDataRef data = s_us_uchr_data;
        pthread_mutex_unlock(&s_tis_lock);
        return (void *)data;
    }
    if (CFEqual(propertyKey, kTISPropertyInputSourceIsASCIICapable)) {
        return (void *)(is_layout ? kCFBooleanTrue : kCFBooleanFalse);
    }
    if (CFEqual(propertyKey, kTISPropertyInputSourceIsEnabled)) {
        return (void *)kCFBooleanTrue;
    }
    if (CFEqual(propertyKey, kTISPropertyInputSourceCategory)) {
        return (void *)CFSTR("TISCategoryKeyboardInputSource");
    }
    if (CFEqual(propertyKey, kTISPropertyInputSourceType)) {
        return (void *)(is_layout ? CFSTR("TISTypeKeyboardLayout")
                                  : CFSTR("TISTypeKeyboardInputMethodModeEnabled"));
    }
    if (CFEqual(propertyKey, kTISPropertyBundleID)) {
        return (void *)(is_layout ? CFSTR("com.apple.keyboardlayout.all")
                                  : CFSTR("com.apple.inputmethod.Kotoeri"));
    }
    if (CFEqual(propertyKey, kTISPropertyLocalizedName)) {
        if (CFEqual(src, CFSTR("com.apple.keylayout.US"))) {
            return (void *)CFSTR("U.S.");
        }
        if (CFEqual(src, CFSTR("com.apple.keylayout.French"))) {
            return (void *)CFSTR("French");
        }
        if (CFEqual(src, CFSTR("com.apple.keylayout.German"))) {
            return (void *)CFSTR("German");
        }
        if (CFStringHasPrefix(src, CFSTR("com.apple.inputmethod.Kotoeri"))) {
            return (void *)CFSTR("Romaji");
        }
        return (void *)src;
    }
    if (CFEqual(propertyKey, kTISPropertyInputSourceLanguages)) {
        if (CFEqual(src, CFSTR("com.apple.keylayout.French"))) {
            return (void *)tis_cached_lang_array(&s_langs_fr, CFSTR("fr"));
        }
        if (CFEqual(src, CFSTR("com.apple.keylayout.German"))) {
            return (void *)tis_cached_lang_array(&s_langs_de, CFSTR("de"));
        }
        if (CFStringHasPrefix(src, CFSTR("com.apple.inputmethod.Kotoeri"))) {
            return (void *)tis_cached_lang_array(&s_langs_ja, CFSTR("ja"));
        }
        return (void *)tis_cached_lang_array(&s_langs_en, CFSTR("en"));
    }
    return NULL;
}
