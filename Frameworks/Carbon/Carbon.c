/* SPDX-License-Identifier: MPL-2.0
 * Carbon.c -- Carbon/HIToolbox Text Input Source (TIS), Secure Event Input,
 * TSM document properties, Carbon Event targets/handlers/hotkeys, and hardware
 * key modifier compatibility exports required by unmodified macOS apps
 * (e.g. Alacritty, MacVim, Sublime Text, Transmission, Firefox, iTerm2, VSCodium).
 */
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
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
const CFStringRef kTISCategoryKeyboardInputSource = CFSTR("TISCategoryKeyboardInputSource");
const CFStringRef kTISTypeKeyboardLayout = CFSTR("TISTypeKeyboardLayout");
const CFStringRef kTISTypeKeyboardInputMode = CFSTR("TISTypeKeyboardInputMode");
const CFStringRef kTISTypeKeyboardInputMethodModeEnabled =
    CFSTR("TISTypeKeyboardInputMethodModeEnabled");
const CFStringRef kTISTypeKeyboardInputMethodWithoutModes =
    CFSTR("TISTypeKeyboardInputMethodWithoutModes");
const CFStringRef kTISNotifySelectedKeyboardInputSourceChanged =
    CFSTR("com.apple.Carbon.TISNotifySelectedKeyboardInputSourceChanged");
const CFStringRef kTISNotifyEnabledKeyboardInputSourcesChanged =
    CFSTR("com.apple.Carbon.TISNotifyEnabledKeyboardInputSourcesChanged");

/* Carbon OSStatus error codes (MacErrors.h / CarbonEventsCore.h). */
#define EDEN_NO_ERR                   0
#define EDEN_PARAM_ERR                (-50)
#define EDEN_ERR_AE_COERCION_FAIL     (-1700)
#define EDEN_ERR_AE_EVENT_NOT_HANDLED (-1708)
#define EDEN_EVENT_PARAM_NOT_FOUND    (-9870)
#define EDEN_EVENT_NOT_HANDLED_ERR    (-9874)
#define EDEN_EVENT_LOOP_TIMED_OUT_ERR (-9875)

/* Carbon Event parameter & keyboard constants (AEDataModel.h / CarbonEvents*.h). */
#define EDEN_TYPE_WILD_CARD            0x2a2a2a2aU /* '****' */
#define EDEN_EVENT_PARAM_DIRECT_OBJECT 0x2d2d2d2dU /* '----' */
#define EDEN_TYPE_EVENT_HOT_KEY_ID     0x686b6964U /* 'hkid' */
#define EDEN_EVENT_CLASS_KEYBOARD      0x6b657962U /* 'keyb' */
#define EDEN_EVENT_HOT_KEY_PRESSED     5U

/* PhysicalKeyboardLayoutType FourCC values (HIToolbox/Keyboards.h). */
#define EDEN_KBD_ANSI    0x414e5349U /* 'ANSI' */
#define EDEN_KBD_ISO     0x49534f20U /* 'ISO ' */
#define EDEN_KBD_JIS     0x4a495320U /* 'JIS ' */
#define EDEN_KBD_UNKNOWN 0x3f3f3f3fU /* '????' */

/* AppleEvent Carbon event class/kind (HIToolbox/CarbonEvents.h). */
#define EDEN_EVENT_CLASS_APPLE_EVENT 0x65707063U /* 'eppc' */
#define EDEN_EVENT_KIND_APPLE_EVENT  1U

/* HITheme / Appearance button constants (HIToolbox/Appearance.h). */
#define EDEN_THEME_STATE_INACTIVE   0U
#define EDEN_THEME_STATE_ACTIVE     1U
#define EDEN_THEME_STATE_PRESSED    2U
#define EDEN_THEME_CHECK_BOX        1U
#define EDEN_THEME_RADIO_BUTTON     2U
#define EDEN_THEME_CHECK_BOX_SMALL  21U
#define EDEN_THEME_RADIO_BTN_SMALL  22U
#define EDEN_THEME_CHECK_BOX_MINI   25U
#define EDEN_THEME_RADIO_BTN_MINI   26U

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

/* Carbon EventHotKeyID / EventTypeSpec ABI-matching structs. */
typedef struct EdenEventHotKeyID {
    uint32_t signature;
    uint32_t id;
} EdenEventHotKeyID;

typedef struct EdenEventTypeSpec {
    uint32_t eventClass;
    uint32_t eventKind;
} EdenEventTypeSpec;

typedef struct EdenTsmPropNode {
    uint32_t tag;
    uint32_t size;
    void *data;
    struct EdenTsmPropNode *next;
} EdenTsmPropNode;

typedef struct EdenEventHandlerNode {
    void *target;
    void *handler;
    void *user_data;
    size_t num_types;
    EdenEventTypeSpec *types;
    struct EdenEventHandlerNode *next;
} EdenEventHandlerNode;

typedef struct EdenEventHotKeyNode {
    uint32_t key_code;
    uint32_t modifiers;
    EdenEventHotKeyID hotkey_id;
    void *target;
    uint32_t options;
    struct EdenEventHotKeyNode *next;
} EdenEventHotKeyNode;

typedef struct EdenEventParamNode {
    uint32_t name;
    uint32_t type;
    size_t size;
    void *data;
    struct EdenEventParamNode *next;
} EdenEventParamNode;

typedef struct EdenCarbonEventNode {
    uint32_t event_class;
    uint32_t event_kind;
    double timestamp;
    uint32_t attributes;
    uint32_t refcount;
    Boolean queued;
    EdenEventParamNode *params;
    struct EdenCarbonEventNode *next;
} EdenCarbonEventNode;

typedef int32_t (*EdenEventHandlerProc)(void *inCallRef, void *inEvent, void *inUserData);

typedef struct EdenDispatchEntry {
    void *handler_ref;
    EdenEventHandlerProc proc;
    void *user_data;
} EdenDispatchEntry;

typedef struct EdenHandlerCallContext {
    void *target;
    EdenDispatchEntry *entries;
    size_t count;
    size_t next_index;
} EdenHandlerCallContext;

typedef struct EdenHIRect {
    double x;
    double y;
    double width;
    double height;
} EdenHIRect;

#pragma pack(push, 2)
typedef struct EdenHIThemeButtonDrawInfo {
    uint32_t version;
    uint32_t state;
    uint16_t kind;
    uint16_t value;
    uint16_t adornment;
    uint8_t animation[16];
} EdenHIThemeButtonDrawInfo;
#pragma pack(pop)

static pthread_mutex_t s_tis_lock = PTHREAD_MUTEX_INITIALIZER;
static CFStringRef s_current_source_id = NULL;
static CFStringRef s_ascii_source_id = NULL;
static CFDataRef s_us_uchr_data = NULL;
static CFArrayRef s_langs_en = NULL;
static CFArrayRef s_langs_fr = NULL;
static CFArrayRef s_langs_de = NULL;
static CFArrayRef s_langs_ja = NULL;

static pthread_mutex_t s_carbon_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t s_secure_input_count = 0;
static int s_tsm_active_doc_sentinel = 1;
static EdenTsmPropNode *s_tsm_props = NULL;
static int s_app_event_target_sentinel = 1;
static int s_dispatcher_event_target_sentinel = 2;
static EdenEventHandlerNode *s_event_handlers = NULL;
static EdenEventHotKeyNode *s_hotkeys = NULL;
static EdenCarbonEventNode *s_carbon_events = NULL;

void *TISGetInputSourceProperty(void *inputSource, CFStringRef propertyKey);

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

uint8_t LMGetKbdLast(void)
{
    return LMGetKbdType();
}

uint32_t KBGetLayoutType(int16_t iKeyboardType)
{
    /* Matches macOS HIToolbox KBGetLayoutType mapping for legacy & USB IDs. */
    static const uint32_t k_legacy_map[28] = {
        EDEN_KBD_UNKNOWN, /* 0 */
        EDEN_KBD_ANSI,    /* 1 */
        EDEN_KBD_ANSI,    /* 2 */
        EDEN_KBD_ANSI,    /* 3 */
        EDEN_KBD_ISO,     /* 4 */
        EDEN_KBD_ISO,     /* 5 */
        EDEN_KBD_ANSI,    /* 6 */
        EDEN_KBD_ISO,     /* 7 */
        EDEN_KBD_ANSI,    /* 8 */
        EDEN_KBD_ISO,     /* 9 */
        EDEN_KBD_UNKNOWN, /* 10 */
        EDEN_KBD_UNKNOWN, /* 11 */
        EDEN_KBD_ANSI,    /* 12 */
        EDEN_KBD_ISO,     /* 13 */
        EDEN_KBD_UNKNOWN, /* 14 */
        EDEN_KBD_UNKNOWN, /* 15 */
        EDEN_KBD_ANSI,    /* 16 */
        EDEN_KBD_ISO,     /* 17 */
        EDEN_KBD_JIS,     /* 18 */
        EDEN_KBD_UNKNOWN, /* 19 */
        EDEN_KBD_ISO,     /* 20 */
        EDEN_KBD_JIS,     /* 21 */
        EDEN_KBD_JIS,     /* 22 */
        EDEN_KBD_JIS,     /* 23 */
        EDEN_KBD_ANSI,    /* 24 */
        EDEN_KBD_ISO,     /* 25 */
        EDEN_KBD_JIS,     /* 26 */
        EDEN_KBD_ANSI     /* 27 */
    };
    if (iKeyboardType <= 0) {
        return EDEN_KBD_UNKNOWN;
    }
    if (iKeyboardType < 28) {
        return k_legacy_map[iKeyboardType];
    }
    switch ((iKeyboardType - 28) % 3) {
    case 0:
        return EDEN_KBD_ANSI;
    case 1:
        return EDEN_KBD_ISO;
    default:
        return EDEN_KBD_JIS;
    }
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

uint32_t GetCurrentEventKeyModifiers(void)
{
    return GetCurrentKeyModifiers();
}

/* -------------------------------------------------------------------------
 * Secure Event Input (ref-counted, thread-safe)
 * ------------------------------------------------------------------------- */

int32_t EnableSecureEventInput(void)
{
    pthread_mutex_lock(&s_carbon_lock);
    if (s_secure_input_count < UINT32_MAX) {
        s_secure_input_count++;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return EDEN_NO_ERR;
}

int32_t DisableSecureEventInput(void)
{
    int32_t status = EDEN_NO_ERR;
    pthread_mutex_lock(&s_carbon_lock);
    if (s_secure_input_count == 0) {
        status = EDEN_PARAM_ERR;
    } else {
        s_secure_input_count--;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return status;
}

Boolean IsSecureEventInputEnabled(void)
{
    pthread_mutex_lock(&s_carbon_lock);
    Boolean enabled = (s_secure_input_count > 0) ? TRUE : FALSE;
    pthread_mutex_unlock(&s_carbon_lock);
    return enabled;
}

/* -------------------------------------------------------------------------
 * Text Input Sources (TIS)
 * ------------------------------------------------------------------------- */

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

void *TISCopyInputMethodKeyboardLayoutOverride(void)
{
    /* No IME keyboard layout override is active by default (matches macOS). */
    return NULL;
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
        return EDEN_PARAM_ERR;
    }
    CFStringRef src = (CFStringRef)inputSource;
    if (CFGetTypeID(src) != CFStringGetTypeID()) {
        return EDEN_PARAM_ERR;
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
    return EDEN_NO_ERR;
}

#include "us_uchr_layout.h"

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
                (const UInt8 *)&s_us_uchr_layout,
                (CFIndex)sizeof(s_us_uchr_layout),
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
        return (void *)kTISCategoryKeyboardInputSource;
    }
    if (CFEqual(propertyKey, kTISPropertyInputSourceType)) {
        return (void *)(is_layout ? kTISTypeKeyboardLayout : kTISTypeKeyboardInputMode);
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

static Boolean tis_source_matches_filter(CFStringRef src, CFDictionaryRef properties)
{
    if (properties == NULL) {
        return TRUE;
    }
    CFIndex count = CFDictionaryGetCount(properties);
    if (count == 0) {
        return TRUE;
    }
    const void **keys = (const void **)malloc((size_t)count * sizeof(void *));
    const void **vals = (const void **)malloc((size_t)count * sizeof(void *));
    if (keys == NULL || vals == NULL) {
        free(keys);
        free(vals);
        return FALSE;
    }
    CFDictionaryGetKeysAndValues(properties, keys, vals);
    Boolean matched = TRUE;
    for (CFIndex i = 0; i < count; i++) {
        CFStringRef key = (CFStringRef)keys[i];
        CFTypeRef want = (CFTypeRef)vals[i];
        if (key == NULL || CFGetTypeID(key) != CFStringGetTypeID() || want == NULL) {
            matched = FALSE;
            break;
        }
        void *got = TISGetInputSourceProperty((void *)src, key);
        if (got == NULL) {
            matched = FALSE;
            break;
        }
        if (CFEqual(key, kTISPropertyInputSourceLanguages) &&
            CFGetTypeID(want) == CFStringGetTypeID() &&
            CFGetTypeID(got) == CFArrayGetTypeID()) {
            CFArrayRef arr = (CFArrayRef)got;
            CFIndex n = CFArrayGetCount(arr);
            Boolean found = FALSE;
            for (CFIndex j = 0; j < n; j++) {
                if (CFEqual(CFArrayGetValueAtIndex(arr, j), want)) {
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                matched = FALSE;
                break;
            }
        } else if (!CFEqual((CFTypeRef)got, want)) {
            matched = FALSE;
            break;
        }
    }
    free(keys);
    free(vals);
    return matched;
}

CFArrayRef TISCreateInputSourceList(CFDictionaryRef properties, Boolean includeAllInstalled)
{
    CFStringRef candidates[5];
    CFIndex ncand = 0;

    candidates[ncand++] = CFSTR("com.apple.keylayout.US");
    if (includeAllInstalled) {
        candidates[ncand++] = CFSTR("com.apple.keylayout.French");
        candidates[ncand++] = CFSTR("com.apple.keylayout.German");
        candidates[ncand++] = CFSTR("com.apple.inputmethod.Kotoeri.RomajiTyping.Japanese");
    }

    CFStringRef cur_copy = NULL;
    pthread_mutex_lock(&s_tis_lock);
    if (s_current_source_id != NULL) {
        cur_copy = (CFStringRef)CFRetain(s_current_source_id);
    }
    pthread_mutex_unlock(&s_tis_lock);

    if (cur_copy != NULL) {
        Boolean exists = FALSE;
        for (CFIndex i = 0; i < ncand; i++) {
            if (CFEqual(candidates[i], cur_copy)) {
                exists = TRUE;
                break;
            }
        }
        if (!exists && ncand < 5) {
            candidates[ncand++] = cur_copy;
        }
    }

    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, ncand, &kCFTypeArrayCallBacks);
    if (out != NULL) {
        for (CFIndex i = 0; i < ncand; i++) {
            if (tis_source_matches_filter(candidates[i], properties)) {
                CFArrayAppendValue(out, candidates[i]);
            }
        }
    }
    if (cur_copy != NULL) {
        CFRelease(cur_copy);
    }
    if (out == NULL || CFArrayGetCount(out) == 0) {
        if (out != NULL) {
            CFRelease(out);
        }
        /* macOS returns NULL when no input sources match the filter. */
        return NULL;
    }
    return out;
}

CFArrayRef TISCreateASCIICapableInputSourceList(void)
{
    const void *k = kTISPropertyInputSourceIsASCIICapable;
    const void *v = kCFBooleanTrue;
    CFDictionaryRef filter = CFDictionaryCreate(
        kCFAllocatorDefault, &k, &v, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (filter == NULL) {
        return NULL;
    }
    CFArrayRef result = TISCreateInputSourceList(filter, FALSE);
    CFRelease(filter);
    return result;
}

/* -------------------------------------------------------------------------
 * Text Services Manager (TSM) Active Document & Property Store
 * ------------------------------------------------------------------------- */

void *TSMGetActiveDocument(void)
{
    return (void *)&s_tsm_active_doc_sentinel;
}

int32_t TSMSetDocumentProperty(void *docID, uint32_t propertyTag, uint32_t propertySize,
                               void *propertyData)
{
    (void)docID;
    if (propertySize > 0 && propertyData == NULL) {
        return EDEN_PARAM_ERR;
    }

    void *copy = NULL;
    if (propertySize > 0) {
        copy = malloc((size_t)propertySize);
        if (copy == NULL) {
            return EDEN_PARAM_ERR;
        }
        memcpy(copy, propertyData, (size_t)propertySize);
    }

    pthread_mutex_lock(&s_carbon_lock);
    EdenTsmPropNode *node = s_tsm_props;
    while (node != NULL) {
        if (node->tag == propertyTag) {
            free(node->data);
            node->data = copy;
            node->size = propertySize;
            pthread_mutex_unlock(&s_carbon_lock);
            return EDEN_NO_ERR;
        }
        node = node->next;
    }

    EdenTsmPropNode *fresh = (EdenTsmPropNode *)malloc(sizeof(*fresh));
    if (fresh == NULL) {
        pthread_mutex_unlock(&s_carbon_lock);
        free(copy);
        return EDEN_PARAM_ERR;
    }
    fresh->tag = propertyTag;
    fresh->size = propertySize;
    fresh->data = copy;
    fresh->next = s_tsm_props;
    s_tsm_props = fresh;
    pthread_mutex_unlock(&s_carbon_lock);
    return EDEN_NO_ERR;
}

int32_t TSMRemoveDocumentProperty(void *docID, uint32_t propertyTag)
{
    (void)docID;
    pthread_mutex_lock(&s_carbon_lock);
    EdenTsmPropNode **pp = &s_tsm_props;
    while (*pp != NULL) {
        if ((*pp)->tag == propertyTag) {
            EdenTsmPropNode *dead = *pp;
            *pp = dead->next;
            free(dead->data);
            free(dead);
            break;
        }
        pp = &(*pp)->next;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return EDEN_NO_ERR;
}

/* -------------------------------------------------------------------------
 * Carbon Event Targets, Handlers, Parameters & HotKeys
 * ------------------------------------------------------------------------- */

void *GetApplicationEventTarget(void)
{
    return (void *)&s_app_event_target_sentinel;
}

void *GetEventDispatcherTarget(void)
{
    return (void *)&s_dispatcher_event_target_sentinel;
}

int32_t InstallEventHandler(void *inTarget, void *inHandler, size_t inNumTypes,
                            const EdenEventTypeSpec *inList, void *inUserData, void **outRef)
{
    if (inTarget == NULL || inHandler == NULL || (inNumTypes > 0 && inList == NULL)) {
        return EDEN_PARAM_ERR;
    }

    EdenEventHandlerNode *node = (EdenEventHandlerNode *)calloc(1, sizeof(*node));
    if (node == NULL) {
        return EDEN_PARAM_ERR;
    }
    if (inNumTypes > 0) {
        node->types = (EdenEventTypeSpec *)malloc(inNumTypes * sizeof(EdenEventTypeSpec));
        if (node->types == NULL) {
            free(node);
            return EDEN_PARAM_ERR;
        }
        memcpy(node->types, inList, inNumTypes * sizeof(EdenEventTypeSpec));
    }
    node->target = inTarget;
    node->handler = inHandler;
    node->user_data = inUserData;
    node->num_types = inNumTypes;

    pthread_mutex_lock(&s_carbon_lock);
    node->next = s_event_handlers;
    s_event_handlers = node;
    pthread_mutex_unlock(&s_carbon_lock);

    if (outRef != NULL) {
        *outRef = (void *)node;
    }
    return EDEN_NO_ERR;
}

int32_t RemoveEventHandler(void *inHandlerRef)
{
    if (inHandlerRef == NULL) {
        return EDEN_PARAM_ERR;
    }

    int32_t status = EDEN_PARAM_ERR;
    pthread_mutex_lock(&s_carbon_lock);
    EdenEventHandlerNode **pp = &s_event_handlers;
    while (*pp != NULL) {
        if ((void *)(*pp) == inHandlerRef) {
            EdenEventHandlerNode *dead = *pp;
            *pp = dead->next;
            free(dead->types);
            free(dead);
            status = EDEN_NO_ERR;
            break;
        }
        pp = &(*pp)->next;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return status;
}

static Boolean carbon_event_matches_list(const EdenCarbonEventNode *ev, size_t num_types,
                                         const EdenEventTypeSpec *list);
void ReleaseEvent(void *inEvent);

static EdenCarbonEventNode *carbon_find_event_locked(void *inEvent)
{
    EdenCarbonEventNode *node = s_carbon_events;
    while (node != NULL) {
        if ((void *)node == inEvent) {
            return node;
        }
        node = node->next;
    }
    return NULL;
}

static Boolean carbon_handler_installed_locked(void *handler_ref)
{
    EdenEventHandlerNode *node = s_event_handlers;
    while (node != NULL) {
        if ((void *)node == handler_ref) {
            return TRUE;
        }
        node = node->next;
    }
    return FALSE;
}

static void carbon_free_event_params(EdenCarbonEventNode *ev)
{
    EdenEventParamNode *p = ev->params;
    ev->params = NULL;
    while (p != NULL) {
        EdenEventParamNode *next = p->next;
        free(p->data);
        free(p);
        p = next;
    }
}

int32_t CreateEvent(CFAllocatorRef inAllocator, uint32_t inClassID, uint32_t inKind,
                    double inWhen, uint32_t inAttributes, void **outEvent)
{
    (void)inAllocator;
    if (outEvent == NULL) {
        return EDEN_PARAM_ERR;
    }
    *outEvent = NULL;

    EdenCarbonEventNode *ev = (EdenCarbonEventNode *)calloc(1, sizeof(*ev));
    if (ev == NULL) {
        return EDEN_PARAM_ERR;
    }
    ev->event_class = inClassID;
    ev->event_kind = inKind;
    ev->timestamp = inWhen;
    ev->attributes = inAttributes;
    ev->refcount = 1;
    ev->queued = FALSE;
    ev->params = NULL;

    pthread_mutex_lock(&s_carbon_lock);
    ev->next = s_carbon_events;
    s_carbon_events = ev;
    pthread_mutex_unlock(&s_carbon_lock);

    *outEvent = (void *)ev;
    return EDEN_NO_ERR;
}

void *RetainEvent(void *inEvent)
{
    if (inEvent == NULL) {
        return NULL;
    }
    void *result = NULL;
    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *ev = carbon_find_event_locked(inEvent);
    if (ev != NULL) {
        if (ev->refcount < UINT32_MAX) {
            ev->refcount++;
        }
        result = inEvent;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return result;
}

size_t GetEventRetainCount(void *inEvent)
{
    if (inEvent == NULL) {
        return 0;
    }
    size_t count = 0;
    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *ev = carbon_find_event_locked(inEvent);
    if (ev != NULL) {
        count = (size_t)ev->refcount;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return count;
}

uint32_t GetEventClass(void *inEvent)
{
    if (inEvent == NULL) {
        return 0;
    }
    uint32_t cls = 0;
    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *ev = carbon_find_event_locked(inEvent);
    if (ev != NULL) {
        cls = ev->event_class;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return cls;
}

uint32_t GetEventKind(void *inEvent)
{
    if (inEvent == NULL) {
        return 0;
    }
    uint32_t kind = 0;
    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *ev = carbon_find_event_locked(inEvent);
    if (ev != NULL) {
        kind = ev->event_kind;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return kind;
}

int32_t SetEventParameter(void *inEvent, uint32_t inName, uint32_t inType, size_t inSize,
                          const void *inDataPtr)
{
    if (inEvent == NULL || (inSize > 0 && inDataPtr == NULL)) {
        return EDEN_PARAM_ERR;
    }

    void *copy = NULL;
    if (inSize > 0) {
        copy = malloc(inSize);
        if (copy == NULL) {
            return EDEN_PARAM_ERR;
        }
        memcpy(copy, inDataPtr, inSize);
    }

    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *ev = carbon_find_event_locked(inEvent);
    if (ev == NULL) {
        pthread_mutex_unlock(&s_carbon_lock);
        free(copy);
        return EDEN_PARAM_ERR;
    }

    EdenEventParamNode *node = ev->params;
    while (node != NULL) {
        if (node->name == inName) {
            free(node->data);
            node->type = inType;
            node->size = inSize;
            node->data = copy;
            pthread_mutex_unlock(&s_carbon_lock);
            return EDEN_NO_ERR;
        }
        node = node->next;
    }

    EdenEventParamNode *fresh = (EdenEventParamNode *)calloc(1, sizeof(*fresh));
    if (fresh == NULL) {
        pthread_mutex_unlock(&s_carbon_lock);
        free(copy);
        return EDEN_PARAM_ERR;
    }
    fresh->name = inName;
    fresh->type = inType;
    fresh->size = inSize;
    fresh->data = copy;
    fresh->next = ev->params;
    ev->params = fresh;
    pthread_mutex_unlock(&s_carbon_lock);
    return EDEN_NO_ERR;
}

int32_t GetEventParameter(void *inEvent, uint32_t inName, uint32_t inDesiredType,
                          uint32_t *outActualType, size_t inBufferSize, size_t *outActualSize,
                          void *outData)
{
    if (inEvent == NULL) {
        return EDEN_PARAM_ERR;
    }
    if (outData == NULL && inBufferSize > 0) {
        return EDEN_PARAM_ERR;
    }
    if (inDesiredType == EDEN_TYPE_WILD_CARD && outData != NULL) {
        return EDEN_PARAM_ERR;
    }

    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *ev = carbon_find_event_locked(inEvent);
    if (ev == NULL) {
        pthread_mutex_unlock(&s_carbon_lock);
        return EDEN_PARAM_ERR;
    }

    EdenEventParamNode *node = ev->params;
    while (node != NULL) {
        if (node->name == inName) {
            if (inDesiredType != EDEN_TYPE_WILD_CARD && inDesiredType != node->type) {
                pthread_mutex_unlock(&s_carbon_lock);
                return EDEN_ERR_AE_COERCION_FAIL;
            }
            if (outActualType != NULL) {
                *outActualType = node->type;
            }
            if (outActualSize != NULL) {
                *outActualSize = node->size;
            }
            if (outData != NULL && inBufferSize > 0 && node->size > 0 && node->data != NULL) {
                size_t to_copy = (node->size < inBufferSize) ? node->size : inBufferSize;
                memcpy(outData, node->data, to_copy);
            }
            pthread_mutex_unlock(&s_carbon_lock);
            return EDEN_NO_ERR;
        }
        node = node->next;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return EDEN_EVENT_PARAM_NOT_FOUND;
}

int32_t CallNextEventHandler(void *inCallRef, void *inEvent)
{
    if (inCallRef == NULL || inEvent == NULL) {
        return EDEN_EVENT_NOT_HANDLED_ERR;
    }

    EdenHandlerCallContext *ctx = (EdenHandlerCallContext *)inCallRef;
    while (ctx->next_index < ctx->count) {
        EdenDispatchEntry entry = ctx->entries[ctx->next_index++];

        pthread_mutex_lock(&s_carbon_lock);
        Boolean alive = carbon_handler_installed_locked(entry.handler_ref);
        pthread_mutex_unlock(&s_carbon_lock);

        if (!alive || entry.proc == NULL) {
            continue;
        }

        int32_t rc = entry.proc(inCallRef, inEvent, entry.user_data);
        if (rc != EDEN_EVENT_NOT_HANDLED_ERR) {
            return rc;
        }
    }
    return EDEN_EVENT_NOT_HANDLED_ERR;
}

int32_t SendEventToEventTarget(void *inEvent, void *inTarget)
{
    if (inTarget == NULL) {
        return EDEN_PARAM_ERR;
    }
    if (inEvent == NULL) {
        return EDEN_EVENT_NOT_HANDLED_ERR;
    }

    EdenDispatchEntry *entries = NULL;
    size_t count = 0;

    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *ev = carbon_find_event_locked(inEvent);
    if (ev == NULL) {
        pthread_mutex_unlock(&s_carbon_lock);
        return EDEN_EVENT_NOT_HANDLED_ERR;
    }

    EdenEventHandlerNode *h = s_event_handlers;
    while (h != NULL) {
        if (h->target == inTarget && carbon_event_matches_list(ev, h->num_types, h->types)) {
            count++;
        }
        h = h->next;
    }

    if (count == 0) {
        pthread_mutex_unlock(&s_carbon_lock);
        return EDEN_EVENT_NOT_HANDLED_ERR;
    }

    entries = (EdenDispatchEntry *)malloc(count * sizeof(*entries));
    if (entries == NULL) {
        pthread_mutex_unlock(&s_carbon_lock);
        return EDEN_PARAM_ERR;
    }

    size_t idx = 0;
    h = s_event_handlers;
    while (h != NULL && idx < count) {
        if (h->target == inTarget && carbon_event_matches_list(ev, h->num_types, h->types)) {
            entries[idx].handler_ref = (void *)h;
            entries[idx].proc = (EdenEventHandlerProc)h->handler;
            entries[idx].user_data = h->user_data;
            idx++;
        }
        h = h->next;
    }
    if (ev->refcount < UINT32_MAX) {
        ev->refcount++;
    }
    pthread_mutex_unlock(&s_carbon_lock);

    EdenHandlerCallContext ctx;
    ctx.target = inTarget;
    ctx.entries = entries;
    ctx.count = idx;
    ctx.next_index = 0;

    int32_t status = CallNextEventHandler((void *)&ctx, inEvent);
    free(entries);
    ReleaseEvent(inEvent);
    return status;
}

int32_t RegisterEventHotKey(uint32_t inHotKeyCode, uint32_t inHotKeyModifiers,
                            EdenEventHotKeyID inHotKeyID, void *inTarget, uint32_t inOptions,
                            void **outRef)
{
    if (inTarget == NULL || outRef == NULL) {
        return EDEN_PARAM_ERR;
    }

    EdenEventHotKeyNode *node = (EdenEventHotKeyNode *)calloc(1, sizeof(*node));
    if (node == NULL) {
        return EDEN_PARAM_ERR;
    }
    node->key_code = inHotKeyCode;
    node->modifiers = inHotKeyModifiers;
    node->hotkey_id = inHotKeyID;
    node->target = inTarget;
    node->options = inOptions;

    pthread_mutex_lock(&s_carbon_lock);
    node->next = s_hotkeys;
    s_hotkeys = node;
    pthread_mutex_unlock(&s_carbon_lock);

    *outRef = (void *)node;
    return EDEN_NO_ERR;
}

int32_t UnregisterEventHotKey(void *inHotKey)
{
    if (inHotKey == NULL) {
        return EDEN_PARAM_ERR;
    }

    int32_t status = EDEN_PARAM_ERR;
    pthread_mutex_lock(&s_carbon_lock);
    EdenEventHotKeyNode **pp = &s_hotkeys;
    while (*pp != NULL) {
        if ((void *)(*pp) == inHotKey) {
            EdenEventHotKeyNode *dead = *pp;
            *pp = dead->next;
            free(dead);
            status = EDEN_NO_ERR;
            break;
        }
        pp = &(*pp)->next;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return status;
}

/* ------------------------------------------------------------------------- */
/* Carbon Event Queue, Refcounting & AppleEvent Dispatch                     */
/* ------------------------------------------------------------------------- */

static Boolean carbon_event_matches_list(const EdenCarbonEventNode *ev, size_t num_types,
                                         const EdenEventTypeSpec *list)
{
    if (num_types == 0 || list == NULL) {
        return TRUE;
    }
    for (size_t i = 0; i < num_types; i++) {
        if (list[i].eventClass == ev->event_class && list[i].eventKind == ev->event_kind) {
            return TRUE;
        }
    }
    return FALSE;
}

int32_t ReceiveNextEvent(size_t inNumTypes, const EdenEventTypeSpec *inList, double inTimeout,
                         Boolean inPullEvent, void **outEvent)
{
    if (outEvent == NULL) {
        return EDEN_PARAM_ERR;
    }
    *outEvent = NULL;

    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *node = s_carbon_events;
    while (node != NULL) {
        if (node->queued && carbon_event_matches_list(node, inNumTypes, inList)) {
            if (inPullEvent) {
                node->queued = FALSE;
            }
            node->refcount++;
            *outEvent = (void *)node;
            pthread_mutex_unlock(&s_carbon_lock);
            return EDEN_NO_ERR;
        }
        node = node->next;
    }
    pthread_mutex_unlock(&s_carbon_lock);

    if (inTimeout > 0.0 && inTimeout <= 0.25) {
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = (long)(inTimeout * 1000000000.0);
        if (ts.tv_nsec > 0) {
            nanosleep(&ts, NULL);
        }
    }
    return EDEN_EVENT_LOOP_TIMED_OUT_ERR;
}

void ReleaseEvent(void *inEvent)
{
    if (inEvent == NULL) {
        return;
    }
    EdenCarbonEventNode *to_free = NULL;
    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode **pp = &s_carbon_events;
    while (*pp != NULL) {
        if ((void *)(*pp) == inEvent) {
            EdenCarbonEventNode *ev = *pp;
            if (ev->refcount > 1) {
                ev->refcount--;
            } else {
                *pp = ev->next;
                to_free = ev;
            }
            break;
        }
        pp = &(*pp)->next;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    if (to_free != NULL) {
        carbon_free_event_params(to_free);
        free(to_free);
    }
}

int32_t AEProcessEvent(void *inEvent)
{
    if (inEvent == NULL) {
        return EDEN_PARAM_ERR;
    }
    int32_t status = EDEN_PARAM_ERR;
    pthread_mutex_lock(&s_carbon_lock);
    EdenCarbonEventNode *node = s_carbon_events;
    while (node != NULL) {
        if ((void *)node == inEvent) {
            if (node->event_class == EDEN_EVENT_CLASS_APPLE_EVENT &&
                node->event_kind == EDEN_EVENT_KIND_APPLE_EVENT) {
                status = EDEN_ERR_AE_EVENT_NOT_HANDLED;
            }
            break;
        }
        node = node->next;
    }
    pthread_mutex_unlock(&s_carbon_lock);
    return status;
}

/* ------------------------------------------------------------------------- */
/* HITheme Metrics & Button Drawing                                          */
/* ------------------------------------------------------------------------- */

/* Standard macOS ThemeMetric table (indices 0..141 from HIToolbox/HITheme.h). */
static const int32_t s_theme_metrics[142] = {
    15, 11, 18, 18,  2,  1,  1,  4,  3,  0, /*   0..  9 */
    23, 12,  3, -1,  1, 19, 10, 20, 20, 20, /*  10.. 19 */
    17, 16, 21, 18, 19, 13, 13, 21, 13,  9, /*  20.. 29 */
    20, 17, 16, 20, 17, 17, 15, 10, 15, 11, /*  30.. 39 */
    25, 22,  5, 15,  4, 22,  5, 15,  4, 13, /*  40.. 49 */
    18, 14, 18, 14, 13, 14,  6,  6, 12,  4, /*  50.. 59 */
     2,  1,  1, 18,  9,  3,  0, 22, 12,  6, /*  60.. 69 */
     2,  2,  1,  2, 17, 14, 13, 13,  2,  3, /*  70.. 79 */
    17,  0, 15,  0, 15, 11, 18, 12, 11, 10, /*  80.. 89 */
    15, 19, 12, 11,  4,  5, 15, 15, 16, 11, /*  90.. 99 */
    10,  8,  2, 15,  0, 11,  5,  4, 12, 25, /* 100..109 */
    23, 10,  2, 11, 11,  3, 21, 16, 14,  2, /* 110..119 */
    12, 12,  3, 24, 20,  2,  0,  7,  9,  9, /* 120..129 */
    19, 20, 26, 26, 20, 20, 18, 17,  1, 21, /* 130..139 */
    18, 25                                   /* 140..141 */
};

int32_t GetThemeMetric(uint32_t inMetric, int32_t *outMetric)
{
    if (outMetric == NULL) {
        return EDEN_PARAM_ERR;
    }
    if (inMetric >= (uint32_t)(sizeof(s_theme_metrics) / sizeof(s_theme_metrics[0]))) {
        *outMetric = 0;
        return EDEN_PARAM_ERR;
    }
    *outMetric = s_theme_metrics[inMetric];
    return EDEN_NO_ERR;
}

int32_t HIThemeDrawButton(const EdenHIRect *inBounds, const EdenHIThemeButtonDrawInfo *inDrawInfo,
                          void *inContext, uint32_t inOrientation, EdenHIRect *outLabelRect)
{
    typedef void (*cg_void_fn)(void *);
    typedef void (*cg_color_fn)(void *, double, double, double, double);
    typedef void (*cg_width_fn)(void *, double);
    typedef void (*cg_rect_fn)(void *, EdenHIRect);

    (void)inOrientation;
    if (inBounds == NULL || inDrawInfo == NULL || inContext == NULL) {
        return EDEN_PARAM_ERR;
    }

    if (outLabelRect != NULL) {
        Boolean is_choice = (inDrawInfo->kind == EDEN_THEME_CHECK_BOX ||
                             inDrawInfo->kind == EDEN_THEME_RADIO_BUTTON ||
                             inDrawInfo->kind == EDEN_THEME_CHECK_BOX_SMALL ||
                             inDrawInfo->kind == EDEN_THEME_RADIO_BTN_SMALL ||
                             inDrawInfo->kind == EDEN_THEME_CHECK_BOX_MINI ||
                             inDrawInfo->kind == EDEN_THEME_RADIO_BTN_MINI);
        if (is_choice) {
            double inset = (inDrawInfo->kind == EDEN_THEME_CHECK_BOX ||
                            inDrawInfo->kind == EDEN_THEME_RADIO_BUTTON)
                               ? 20.0
                               : 16.0;
            outLabelRect->x = inBounds->x + inset;
            outLabelRect->y = inBounds->y;
            outLabelRect->width = (inBounds->width > inset) ? (inBounds->width - inset) : 0.0;
            outLabelRect->height = inBounds->height;
        } else {
            outLabelRect->x = inBounds->x + 2.0;
            outLabelRect->y = inBounds->y + 2.0;
            outLabelRect->width = (inBounds->width > 4.0) ? (inBounds->width - 4.0) : 0.0;
            outLabelRect->height = (inBounds->height > 4.0) ? (inBounds->height - 4.0) : 0.0;
        }
    }

    cg_void_fn save_gstate = (cg_void_fn)dlsym(RTLD_DEFAULT, "CGContextSaveGState");
    cg_void_fn restore_gstate = (cg_void_fn)dlsym(RTLD_DEFAULT, "CGContextRestoreGState");
    cg_color_fn set_fill = (cg_color_fn)dlsym(RTLD_DEFAULT, "CGContextSetRGBFillColor");
    cg_color_fn set_stroke = (cg_color_fn)dlsym(RTLD_DEFAULT, "CGContextSetRGBStrokeColor");
    cg_width_fn set_lw = (cg_width_fn)dlsym(RTLD_DEFAULT, "CGContextSetLineWidth");
    cg_rect_fn fill_rect = (cg_rect_fn)dlsym(RTLD_DEFAULT, "CGContextFillRect");
    cg_rect_fn stroke_rect = (cg_rect_fn)dlsym(RTLD_DEFAULT, "CGContextStrokeRect");

    if (save_gstate != NULL) {
        save_gstate(inContext);
    }
    if (set_fill != NULL && fill_rect != NULL) {
        double fill_gray = 0.94;
        if (inDrawInfo->state == EDEN_THEME_STATE_PRESSED) {
            fill_gray = 0.80;
        } else if (inDrawInfo->state == EDEN_THEME_STATE_INACTIVE) {
            fill_gray = 0.96;
        }
        set_fill(inContext, fill_gray, fill_gray, fill_gray, 1.0);
        fill_rect(inContext, *inBounds);
    }
    if (set_stroke != NULL && stroke_rect != NULL) {
        if (set_lw != NULL) {
            set_lw(inContext, 1.0);
        }
        double stroke_gray = (inDrawInfo->state == EDEN_THEME_STATE_INACTIVE) ? 0.78 : 0.62;
        set_stroke(inContext, stroke_gray, stroke_gray, stroke_gray, 1.0);
        stroke_rect(inContext, *inBounds);
    }
    if (restore_gstate != NULL) {
        restore_gstate(inContext);
    }
    return EDEN_NO_ERR;
}

/* =========================================================================
 * Help Manager, AppleEvent suspend/resume, and Process visibility
 * ========================================================================= */

typedef struct EdenCarbonAEDesc {
    uint32_t descriptorType;
    void    *dataHandle;
} EdenCarbonAEDesc;

typedef int16_t (*EdenCarbonAEDispatcher)(const EdenCarbonAEDesc *event,
                                          EdenCarbonAEDesc *reply,
                                          void *refcon);

typedef struct EdenCarbonPSN {
    uint32_t highLongOfPSN;
    uint32_t lowLongOfPSN;
} EdenCarbonPSN;

static pthread_mutex_t sHelpBookLock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableArrayRef sHelpBooks = NULL;

int32_t AHRegisterHelpBookWithURL(CFURLRef applicationURL)
{
    if (applicationURL == NULL) {
        return EDEN_PARAM_ERR;
    }
    char path[4096];
    if (!CFURLGetFileSystemRepresentation(applicationURL, true,
                                          (UInt8 *)path, sizeof(path)) ||
        path[0] == '\0') {
        return EDEN_PARAM_ERR;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        return EDEN_PARAM_ERR;
    }
    CFStringRef s = CFStringCreateWithFileSystemRepresentation(kCFAllocatorDefault, path);
    if (s != NULL) {
        pthread_mutex_lock(&sHelpBookLock);
        if (sHelpBooks == NULL) {
            sHelpBooks = CFArrayCreateMutable(kCFAllocatorDefault, 0,
                                              &kCFTypeArrayCallBacks);
        }
        if (sHelpBooks != NULL) {
            CFIndex n = CFArrayGetCount(sHelpBooks);
            bool found = false;
            for (CFIndex i = 0; i < n; i++) {
                CFStringRef existing = (CFStringRef)CFArrayGetValueAtIndex(sHelpBooks, i);
                if (existing && CFStringCompare(existing, s, 0) == kCFCompareEqualTo) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                CFArrayAppendValue(sHelpBooks, s);
            }
        }
        pthread_mutex_unlock(&sHelpBookLock);
        CFRelease(s);
    }
    return EDEN_NO_ERR;
}

int16_t AESuspendTheCurrentEvent(const EdenCarbonAEDesc *theAppleEvent)
{
    if (theAppleEvent == NULL) {
        return (int16_t)EDEN_PARAM_ERR;
    }
    return (int16_t)EDEN_NO_ERR;
}

int16_t AEResumeTheCurrentEvent(const EdenCarbonAEDesc *theAppleEvent,
                                const EdenCarbonAEDesc *reply,
                                EdenCarbonAEDispatcher dispatcher,
                                void *handlerRefcon)
{
    if (theAppleEvent == NULL) {
        return (int16_t)EDEN_PARAM_ERR;
    }
    if (dispatcher != NULL && (intptr_t)dispatcher != (intptr_t)-1) {
        return dispatcher(theAppleEvent, (EdenCarbonAEDesc *)reply, handlerRefcon);
    }
    return (int16_t)EDEN_NO_ERR;
}

static uint32_t eden_psn_pid(const EdenCarbonPSN *psn)
{
    if (psn->highLongOfPSN != 0) {
        return 0;
    }
    if (psn->lowLongOfPSN == 2) { /* kCurrentProcess */
        return (uint32_t)getpid();
    }
    if (psn->lowLongOfPSN == 1) { /* kSystemProcess */
        return 1U;
    }
    return psn->lowLongOfPSN;
}

typedef void (*eden_set_visible_fn)(uint32_t pid, int visible);

int16_t ShowHideProcess(const EdenCarbonPSN *psn, uint8_t visible)
{
    if (psn == NULL) {
        return (int16_t)EDEN_PARAM_ERR;
    }
    uint32_t pid = eden_psn_pid(psn);
    if (pid != 0) {
        eden_set_visible_fn setter =
            (eden_set_visible_fn)dlsym(RTLD_DEFAULT, "EdenProcessSetVisiblePid");
        if (setter != NULL) {
            setter(pid, visible ? 1 : 0);
        }
    }
    return (int16_t)EDEN_NO_ERR;
}
