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
const CFStringRef kTISNotifySelectedKeyboardInputSourceChanged =
    CFSTR("com.apple.Carbon.TISNotifySelectedKeyboardInputSourceChanged");
const CFStringRef kTISNotifyEnabledKeyboardInputSourcesChanged =
    CFSTR("com.apple.Carbon.TISNotifyEnabledKeyboardInputSourcesChanged");

/* Carbon OSStatus error codes (MacErrors.h / CarbonEventsCore.h). */
#define EDEN_NO_ERR                   0
#define EDEN_PARAM_ERR                (-50)
#define EDEN_EVENT_PARAM_NOT_FOUND    (-9870)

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

int32_t GetEventParameter(void *inEvent, uint32_t inName, uint32_t inDesiredType,
                          uint32_t *outActualType, size_t inBufferSize, size_t *outActualSize,
                          void *outData)
{
    (void)inName;
    (void)inDesiredType;
    (void)outActualType;
    (void)inBufferSize;
    (void)outActualSize;
    (void)outData;
    if (inEvent == NULL) {
        return EDEN_PARAM_ERR;
    }
    return EDEN_EVENT_PARAM_NOT_FOUND;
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
