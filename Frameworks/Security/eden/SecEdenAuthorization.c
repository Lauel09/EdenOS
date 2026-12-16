// SPDX-License-Identifier: MPL-2.0
#include "SecEden.h"
#include <CoreFoundation/CFBundle.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/wait.h>

typedef const struct AuthorizationOpaqueRef *AuthorizationRef;
typedef const char *AuthorizationString;
typedef struct AuthorizationItem { AuthorizationString name; size_t valueLength; void *value; uint32_t flags; } AuthorizationItem;
typedef struct AuthorizationItemSet { uint32_t count; AuthorizationItem *items; } AuthorizationItemSet;
typedef AuthorizationItemSet AuthorizationRights;
typedef AuthorizationItemSet AuthorizationEnvironment;
typedef uint32_t AuthorizationFlags;
typedef struct AuthorizationExternalForm { char bytes[32]; } AuthorizationExternalForm;

enum {
    kAuthorizationFlagDefaults = 0,
    kAuthorizationFlagInteractionAllowed = 1,
    kAuthorizationFlagExtendRights = 2,
    kAuthorizationFlagPartialRights = 4,
    kAuthorizationFlagDestroyRights = 8,
    kAuthorizationFlagPreAuthorize = 16,
    kAuthorizationFlagCanNotPreAuthorize = 1
};

#define AUTH_MAGIC 0x41757431u
#define AUTH_MAX 64
#define AUTH_EXT_LEN 32

struct AuthorizationOpaqueRef {
    uint32_t magic;
    AuthorizationItemSet *set;
};

typedef struct { uint64_t id; AuthorizationRef owner; AuthorizationItemSet *snapshot; } ExtEntry;

static struct AuthorizationOpaqueRef *g_live[AUTH_MAX];
static int g_live_count;
static ExtEntry g_ext[AUTH_MAX];
static int g_ext_count;
static uint64_t g_ext_next = 1;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static void itemset_release(AuthorizationItemSet *set) {
    if (!set) return;
    for (uint32_t i = 0; i < set->count; i++) {
        free((void *)set->items[i].name);
        free(set->items[i].value);
    }
    free(set->items);
    free(set);
}
static AuthorizationItemSet *itemset_copy(const AuthorizationItemSet *src) {
    AuthorizationItemSet *set = calloc(1, sizeof *set);
    if (!set) return NULL;
    if (!src || src->count == 0 || !src->items) return set;
    set->items = calloc(src->count, sizeof(AuthorizationItem));
    if (!set->items) { free(set); return NULL; }
    uint32_t n = 0;
    for (uint32_t i = 0; i < src->count; i++) {
        if (!src->items[i].name) continue;
        AuthorizationItem *d = &set->items[n];
        size_t nl = strlen(src->items[i].name) + 1;
        d->name = malloc(nl);
        if (!d->name) continue;
        memcpy((void *)d->name, src->items[i].name, nl);
        d->valueLength = src->items[i].valueLength;
        if (src->items[i].value && src->items[i].valueLength) {
            d->value = malloc(src->items[i].valueLength);
            if (d->value) memcpy(d->value, src->items[i].value, src->items[i].valueLength);
            else d->valueLength = 0;
        }
        d->flags = src->items[i].flags;
        n++;
    }
    set->count = n;
    return set;
}
static AuthorizationItemSet *itemset_filter(const AuthorizationItemSet *src, const char *tag) {
    AuthorizationItemSet *set = calloc(1, sizeof *set);
    if (!set) return NULL;
    if (!src || src->count == 0 || !src->items || !tag) return set;
    set->items = calloc(src->count, sizeof(AuthorizationItem));
    if (!set->items) { free(set); return NULL; }
    uint32_t n = 0;
    size_t tl = strlen(tag);
    for (uint32_t i = 0; i < src->count; i++) {
        if (!src->items[i].name || strncmp(src->items[i].name, tag, tl) != 0) continue;
        AuthorizationItem *d = &set->items[n];
        size_t nl = strlen(src->items[i].name) + 1;
        d->name = malloc(nl);
        if (!d->name) continue;
        memcpy((void *)d->name, src->items[i].name, nl);
        d->valueLength = src->items[i].valueLength;
        if (src->items[i].value && src->items[i].valueLength) {
            d->value = malloc(src->items[i].valueLength);
            if (d->value) memcpy(d->value, src->items[i].value, src->items[i].valueLength);
            else d->valueLength = 0;
        }
        d->flags = src->items[i].flags;
        n++;
    }
    set->count = n;
    return set;
}
static AuthorizationRef auth_new(const AuthorizationItemSet *rights) {
    struct AuthorizationOpaqueRef *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->magic = AUTH_MAGIC;
    a->set = itemset_copy(rights);
    if (!a->set) { free(a); return NULL; }
    pthread_mutex_lock(&g_lock);
    if (g_live_count >= AUTH_MAX) {
        pthread_mutex_unlock(&g_lock);
        itemset_release(a->set);
        free(a);
        return NULL;
    }
    g_live[g_live_count++] = a;
    pthread_mutex_unlock(&g_lock);
    return (AuthorizationRef)a;
}
static bool auth_valid(AuthorizationRef authorization) {
    if (!authorization || authorization->magic != AUTH_MAGIC) return false;
    bool found = false;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < g_live_count; i++) if (g_live[i] == authorization) { found = true; break; }
    pthread_mutex_unlock(&g_lock);
    return found;
}

OSStatus AuthorizationCreate(const AuthorizationRights *rights, const AuthorizationEnvironment *environment, AuthorizationFlags flags, AuthorizationRef *authorization) {
    (void)environment;
    if (rights && rights->count && !rights->items) return -60001;
    if (authorization) *authorization = NULL;
    AuthorizationRef a = auth_new(rights);
    if (!a) return -60008;
    if (flags & kAuthorizationFlagDestroyRights) {
        pthread_mutex_lock(&g_lock);
        itemset_release(((struct AuthorizationOpaqueRef *)a)->set);
        ((struct AuthorizationOpaqueRef *)a)->set = itemset_copy(NULL);
        pthread_mutex_unlock(&g_lock);
    }
    if (authorization) *authorization = a;
    return 0;
}
OSStatus AuthorizationFree(AuthorizationRef authorization, AuthorizationFlags flags) {
    if (!authorization) return -60002;
    pthread_mutex_lock(&g_lock);
    int idx = -1;
    for (int i = 0; i < g_live_count; i++) if (g_live[i] == authorization) { idx = i; break; }
    if (idx < 0) { pthread_mutex_unlock(&g_lock); return -60002; }
    if (authorization->magic != AUTH_MAGIC) { pthread_mutex_unlock(&g_lock); return -60002; }
    for (int i = g_live_count - 1; i > idx; i--) g_live[i - 1] = g_live[i];
    g_live_count--;
    for (int i = g_ext_count - 1; i >= 0; i--) {
        if (g_ext[i].owner != authorization) continue;
        itemset_release(g_ext[i].snapshot);
        g_ext[i] = g_ext[g_ext_count - 1];
        g_ext_count--;
    }
    struct AuthorizationOpaqueRef *a = (struct AuthorizationOpaqueRef *)authorization;
    if (flags & kAuthorizationFlagDestroyRights) {
        itemset_release(a->set);
        a->set = itemset_copy(NULL);
    }
    a->magic = 0;
    pthread_mutex_unlock(&g_lock);
    itemset_release(a->set);
    free(a);
    return 0;
}
OSStatus AuthorizationCopyRights(AuthorizationRef authorization, const AuthorizationRights *rights, const AuthorizationEnvironment *environment, AuthorizationFlags flags, AuthorizationRights **authorizedRights) {
    (void)environment; (void)flags;
    if (!auth_valid(authorization)) return -60002;
    if (rights && rights->count && !rights->items) return -60001;
    if (authorizedRights) {
        *authorizedRights = itemset_copy(rights ? rights : authorization->set);
        if (!*authorizedRights) return -60004;
    }
    return 0;
}
OSStatus AuthorizationCopyInfo(AuthorizationRef authorization, AuthorizationString tag, AuthorizationItemSet **info) {
    if (!auth_valid(authorization)) return -60001;
    if (!info) return -60004;
    *info = tag ? itemset_filter(authorization->set, tag) : itemset_copy(authorization->set);
    return *info ? 0 : -60004;
}
OSStatus AuthorizationMakeExternalForm(AuthorizationRef authorization, AuthorizationExternalForm *extForm) {
    if (!authorization && !extForm) return -60004;
    if (!auth_valid(authorization)) return -60002;
    if (!extForm) return -60004;
    pthread_mutex_lock(&g_lock);
    if (g_ext_count >= AUTH_MAX) { pthread_mutex_unlock(&g_lock); return -60009; }
    ExtEntry *e = &g_ext[g_ext_count];
    e->id = g_ext_next++;
    e->owner = authorization;
    e->snapshot = itemset_copy(authorization->set);
    if (!e->snapshot) { pthread_mutex_unlock(&g_lock); return -60009; }
    g_ext_count++;
    uint64_t id = e->id;
    pthread_mutex_unlock(&g_lock);
    memset(extForm->bytes, 0, sizeof extForm->bytes);
    memcpy(extForm->bytes, "EDENAU01", 8);
    for (int i = 0; i < 8; i++) extForm->bytes[8 + i] = (char)(id >> (8 * i));
    return 0;
}
OSStatus AuthorizationCreateFromExternalForm(const AuthorizationExternalForm *extForm, AuthorizationRef *authorization) {
    if (!extForm) return -60004;
    if (!authorization) return -60004;
    *authorization = NULL;
    if (memcmp(extForm->bytes, "EDENAU01", 8) != 0) return -60005;
    uint64_t id = 0;
    for (int i = 0; i < 8; i++) id |= (uint64_t)(uint8_t)extForm->bytes[8 + i] << (8 * i);
    AuthorizationItemSet *snap = NULL;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < g_ext_count; i++) if (g_ext[i].id == id) { snap = g_ext[i].snapshot; break; }
    pthread_mutex_unlock(&g_lock);
    if (!snap) return -60010;
    AuthorizationRef a = auth_new(snap);
    if (!a) return -60008;
    *authorization = a;
    return 0;
}
OSStatus AuthorizationFreeItemSet(AuthorizationItemSet *set) {
    if (!set) return 0;
    itemset_release(set);
    return 0;
}
OSStatus AuthorizationCopyPrivilegedReference(AuthorizationRef *authorization, AuthorizationFlags flags) {
    if (!authorization) return -60004;
    return AuthorizationCreate(NULL, NULL, flags, authorization);
}
/* Rights database: XML plist at /etc/authorization.plist, like macOS's
 * /etc/authorization. Writes need root; reads are allowed for everyone. */
#define AUTHZ_DB "/etc/authorization.plist"

static CFMutableDictionaryRef rights_load(void) {
    CFMutableDictionaryRef db = NULL;
    FILE *f = fopen(AUTHZ_DB, "rb");
    if (f) {
        long n = -1;
        if (fseek(f, 0, SEEK_END) == 0) { n = ftell(f); rewind(f); }
        if (n > 0) {
            uint8_t *buf = malloc((size_t)n);
            if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) {
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, n);
                if (d) {
                    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, d, kCFPropertyListImmutable, NULL, NULL);
                    if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID())
                        db = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, pl);
                    if (pl) CFRelease(pl);
                    CFRelease(d);
                }
            }
            free(buf);
        }
        fclose(f);
    }
    if (!db) db = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return db;
}

static bool rights_save(CFDictionaryRef db) {
    CFDataRef d = CFPropertyListCreateData(kCFAllocatorDefault, db, kCFPropertyListXMLFormat_v1_0, 0, NULL);
    if (!d) return false;
    char tmp[128];
    snprintf(tmp, sizeof tmp, AUTHZ_DB ".tmp.%d", (int)getpid());
    bool ok = false;
    FILE *f = fopen(tmp, "wb");
    if (f) {
        ok = fwrite(CFDataGetBytePtr(d), 1, (size_t)CFDataGetLength(d), f) == (size_t)CFDataGetLength(d);
        if (fclose(f) != 0) ok = false;
        if (ok) ok = rename(tmp, AUTHZ_DB) == 0;
        if (!ok) unlink(tmp);
    }
    CFRelease(d);
    return ok;
}

OSStatus AuthorizationRightGet(const char *rightName, CFDictionaryRef *rightDefinition) {
    if (!rightName) return -60004;
    CFMutableDictionaryRef db = rights_load();
    if (!db) return -60005;
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, rightName, kCFStringEncodingUTF8);
    CFTypeRef v = key ? CFDictionaryGetValue(db, key) : NULL;
    OSStatus st = -60005;
    if (v && !rightDefinition) st = 0;
    else if (v) {
        if (CFGetTypeID(v) == CFDictionaryGetTypeID()) {
            *rightDefinition = (CFDictionaryRef)CFRetain(v);
            st = 0;
        } else if (CFGetTypeID(v) == CFStringGetTypeID()) {
            CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFStringRef ck = CFStringCreateWithCString(kCFAllocatorDefault, "class", kCFStringEncodingUTF8);
            if (d && ck) { CFDictionarySetValue(d, ck, v); *rightDefinition = d; st = 0; }
            else { if (d) CFRelease(d); st = -60004; }
            if (ck) CFRelease(ck);
        } else {
            st = -60004;
        }
    }
    if (key) CFRelease(key);
    CFRelease(db);
    return st;
}

OSStatus AuthorizationRightSet(AuthorizationRef authorization, const char *rightName, CFTypeRef rightDefinition, CFStringRef description, CFBundleRef bundle, CFStringRef tableName) {
    (void)description; (void)bundle; (void)tableName;
    if (!auth_valid(authorization)) return -60002;
    if (!rightName || !rightDefinition) return -60004;
    CFTypeID t = CFGetTypeID(rightDefinition);
    if (t != CFDictionaryGetTypeID() && t != CFStringGetTypeID()) return -60004;
    if (geteuid() != 0) return -60005;
    CFMutableDictionaryRef db = rights_load();
    if (!db) return -60005;
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, rightName, kCFStringEncodingUTF8);
    if (!key) { CFRelease(db); return -60004; }
    CFDictionarySetValue(db, key, rightDefinition);
    OSStatus st = rights_save(db) ? 0 : -60005;
    CFRelease(key);
    CFRelease(db);
    return st;
}

OSStatus AuthorizationRightRemove(AuthorizationRef authorization, const char *rightName) {
    if (!auth_valid(authorization)) return -60002;
    if (!rightName) return -60004;
    CFMutableDictionaryRef db = rights_load();
    if (!db) return -60005;
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, rightName, kCFStringEncodingUTF8);
    if (!key) { CFRelease(db); return -60004; }
    OSStatus st = 0;
    if (CFDictionaryContainsKey(db, key)) {
        if (geteuid() != 0) {
            st = -60005;
        } else {
            CFDictionaryRemoveValue(db, key);
            if (!rights_save(db)) st = -60005;
        }
    }
    CFRelease(key);
    CFRelease(db);
    return st;
}

#ifdef __BLOCKS__
typedef void (^AuthorizationAsyncCallback)(OSStatus, AuthorizationItemSet *);
void AuthorizationCopyRightsAsync(AuthorizationRef authorization, const AuthorizationRights *rights, const AuthorizationEnvironment *environment, AuthorizationFlags flags, AuthorizationAsyncCallback callbackBlock) {
    AuthorizationItemSet *granted = NULL;
    OSStatus st = AuthorizationCopyRights(authorization, rights, environment, flags, &granted);
    if (callbackBlock) callbackBlock(st, granted);
    else if (granted) AuthorizationFreeItemSet(granted);
}
#endif
OSStatus AuthorizationExecuteWithPrivileges(AuthorizationRef authorization, const char *pathToTool, AuthorizationFlags options, char *const *arguments, FILE **communicationsPipe) {
    (void)authorization; (void)options;
    if (!pathToTool) return -60031;
    if (communicationsPipe) *communicationsPipe = NULL;
    if (geteuid() != 0) {
        sec_unimpl_once("AuthorizationExecuteWithPrivileges without root");
        return -60031;
    }
    int fds[2];
    if (pipe(fds) != 0) return -60031;
    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return -60031; }
    if (pid == 0) {
        dup2(fds[1], 1);
        close(fds[0]);
        close(fds[1]);
        int argc = 0;
        while (arguments && arguments[argc]) argc++;
        char **argv = calloc((size_t)argc + 2, sizeof(char *));
        if (!argv) _exit(127);
        argv[0] = (char *)pathToTool;
        for (int i = 0; i < argc; i++) argv[i + 1] = arguments[i];
        execv(pathToTool, argv);
        _exit(127);
    }
    close(fds[1]);
    if (communicationsPipe) *communicationsPipe = fdopen(fds[0], "r");
    else close(fds[0]);
    return 0;
}
