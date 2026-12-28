/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * Spotlight Metadata (MDItem) and Metadata Query (MDQuery) backed by real
 * filesystem metadata, Uniform Type Identifiers and bundle Info.plist data.
 * Queries are evaluated by a small recursive-descent parser supporting the
 * common Spotlight comparison/boolean syntax over the attributes exposed by
 * MDItem.
 */
#include "CoreServices.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFRuntime.h>
#include <ctype.h>
#include <dirent.h>
#include <libgen.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

extern CFStringRef UTTypeCreatePreferredIdentifierForTag(CFStringRef inTagClass,
                                                         CFStringRef inTag,
                                                         CFStringRef inConformingToUTI);
extern Boolean UTTypeConformsTo(CFStringRef inUTI, CFStringRef inConformsToUTI);
extern const CFStringRef kUTTagClassFilenameExtension;

static CFStringRef md_string_from_utf8(const char *s)
{
    if (s == NULL) {
        return NULL;
    }
    return CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
}

static CFStringRef md_content_type_for_path(const char *canon, const char *base,
                                            const struct stat *st)
{
    if (S_ISDIR(st->st_mode)) {
        size_t blen = strlen(base);
        if (blen > 4 && strcmp(base + blen - 4, ".app") == 0) {
            return CFStringCreateCopy(kCFAllocatorDefault,
                                      CFSTR("com.apple.application-bundle"));
        }
        return CFStringCreateCopy(kCFAllocatorDefault, CFSTR("public.folder"));
    }
    const char *dot = strrchr(base, '.');
    if (dot != NULL && dot != base && dot[1] != '\0') {
        CFStringRef ext = md_string_from_utf8(dot + 1);
        if (ext != NULL) {
            CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(
                kUTTagClassFilenameExtension, ext, NULL);
            CFRelease(ext);
            if (uti != NULL) {
                return uti;
            }
        }
    }
    if (S_ISREG(st->st_mode) && access(canon, X_OK) == 0) {
        return CFStringCreateCopy(kCFAllocatorDefault, CFSTR("public.unix-executable"));
    }
    return CFStringCreateCopy(kCFAllocatorDefault, CFSTR("public.data"));
}

static const char *const kMDTypeTreeCandidates[] = {
    "public.item",
    "public.content",
    "public.data",
    "public.directory",
    "public.package",
    "public.folder",
    "public.archive",
    "public.text",
    "public.source-code",
    "public.plain-text",
    "public.utf8-plain-text",
    "public.rtf",
    "public.html",
    "public.xml",
    "public.json",
    "public.script",
    "public.shell-script",
    "public.composite-content",
    "com.adobe.pdf",
    "public.image",
    "public.audiovisual-content",
    "public.movie",
    "public.audio",
    "public.executable",
    "public.unix-executable",
    "com.apple.package",
    "com.apple.bundle",
    "com.apple.application",
    "com.apple.application-bundle",
    NULL
};

static CFArrayRef md_content_type_tree(CFStringRef uti)
{
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0,
                                                 &kCFTypeArrayCallBacks);
    if (arr == NULL || uti == NULL) {
        if (arr) CFRelease(arr);
        return arr;
    }
    char utiStr[512] = {0};
    CFStringGetCString(uti, utiStr, sizeof(utiStr), kCFStringEncodingUTF8);
    for (size_t i = 0; kMDTypeTreeCandidates[i] != NULL; i++) {
        if (strcasecmp(utiStr, kMDTypeTreeCandidates[i]) == 0) {
            continue;
        }
        CFStringRef cand = md_string_from_utf8(kMDTypeTreeCandidates[i]);
        if (cand == NULL) continue;
        if (UTTypeConformsTo(uti, cand)) {
            CFArrayAppendValue(arr, cand);
        }
        CFRelease(cand);
    }
    bool hasSelf = false;
    for (CFIndex i = 0; i < CFArrayGetCount(arr); i++) {
        CFStringRef v = (CFStringRef)CFArrayGetValueAtIndex(arr, i);
        if (CFStringCompare(v, uti, kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
            hasSelf = true;
            break;
        }
    }
    if (!hasSelf) {
        CFArrayAppendValue(arr, uti);
    }
    return arr;
}

static CFStringRef md_kind_for_type(CFStringRef uti, bool isDir)
{
    if (uti != NULL) {
        CFStringRef desc = UTTypeCopyDescription(uti);
        if (desc != NULL && CFStringGetLength(desc) > 0) {
            return desc;
        }
        if (desc != NULL) {
            CFRelease(desc);
        }
    }
    return CFStringCreateCopy(kCFAllocatorDefault, isDir ? CFSTR("Folder") : CFSTR("Document"));
}

static CFStringRef md_bundle_identifier(const char *canon, bool isDir)
{
    if (!isDir) {
        return NULL;
    }
    size_t blen = strlen(canon);
    if (blen <= 4 || strcmp(canon + blen - 4, ".app") != 0) {
        return NULL;
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)canon, (CFIndex)blen, true);
    if (url == NULL) {
        return NULL;
    }
    CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, url);
    CFRelease(url);
    if (bundle == NULL) {
        return NULL;
    }
    CFStringRef ident = CFBundleGetIdentifier(bundle);
    CFStringRef result = (ident != NULL) ? CFStringCreateCopy(kCFAllocatorDefault, ident) : NULL;
    CFRelease(bundle);
    return result;
}

MDItemRef MDItemCreate(CFAllocatorRef allocator, CFStringRef path)
{
    if (path == NULL) {
        return NULL;
    }
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    if (CFGetTypeID(path) != CFStringGetTypeID()) {
        return NULL;
    }
    char raw[PATH_MAX];
    if (!CFStringGetFileSystemRepresentation(path, raw, (CFIndex)sizeof(raw)) ||
        raw[0] == '\0') {
        return NULL;
    }
    char canon[PATH_MAX];
    if (realpath(raw, canon) == NULL) {
        return NULL;
    }
    struct stat st;
    if (stat(canon, &st) != 0) {
        return NULL;
    }

    char baseBuf[PATH_MAX];
    strlcpy(baseBuf, canon, sizeof(baseBuf));
    const char *base = basename(baseBuf);
    if (base == NULL || base[0] == '\0') {
        base = canon;
    }

    CFStringRef pathStr = md_string_from_utf8(canon);
    CFStringRef nameStr = md_string_from_utf8(base);
    CFStringRef uti = md_content_type_for_path(canon, base, &st);
    CFArrayRef tree = md_content_type_tree(uti);
    CFStringRef kind = md_kind_for_type(uti, S_ISDIR(st.st_mode));
    long long fsize = (long long)st.st_size;
    CFNumberRef sizeNum = CFNumberCreate(alloc, kCFNumberLongLongType, &fsize);
    CFAbsoluteTime mtime = (CFAbsoluteTime)st.st_mtimespec.tv_sec - 978307200.0 +
                           (CFAbsoluteTime)st.st_mtimespec.tv_nsec / 1e9;
    CFDateRef mdate = CFDateCreate(alloc, mtime);

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        alloc, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL) {
        if (pathStr) CFRelease(pathStr);
        if (nameStr) CFRelease(nameStr);
        if (uti) CFRelease(uti);
        if (tree) CFRelease(tree);
        if (kind) CFRelease(kind);
        if (sizeNum) CFRelease(sizeNum);
        if (mdate) CFRelease(mdate);
        return NULL;
    }
    if (pathStr) CFDictionarySetValue(dict, kMDItemPath, pathStr);
    if (nameStr) {
        CFDictionarySetValue(dict, kMDItemFSName, nameStr);
        CFDictionarySetValue(dict, kMDItemDisplayName, nameStr);
    }
    if (uti) CFDictionarySetValue(dict, kMDItemContentType, uti);
    if (tree) CFDictionarySetValue(dict, kMDItemContentTypeTree, tree);
    if (kind) CFDictionarySetValue(dict, kMDItemKind, kind);
    if (sizeNum) CFDictionarySetValue(dict, kMDItemFSSize, sizeNum);
    if (mdate) CFDictionarySetValue(dict, kMDItemContentModificationDate, mdate);

    CFStringRef bundleId = md_bundle_identifier(canon, S_ISDIR(st.st_mode));
    if (bundleId != NULL) {
        CFDictionarySetValue(dict, kMDItemCFBundleIdentifier, bundleId);
        CFRelease(bundleId);
    }

    if (pathStr) CFRelease(pathStr);
    if (nameStr) CFRelease(nameStr);
    if (uti) CFRelease(uti);
    if (tree) CFRelease(tree);
    if (kind) CFRelease(kind);
    if (sizeNum) CFRelease(sizeNum);
    if (mdate) CFRelease(mdate);
    return (MDItemRef)dict;
}

MDItemRef MDItemCreateWithURL(CFAllocatorRef allocator, CFURLRef url)
{
    if (url == NULL) {
        return NULL;
    }
    UInt8 buf[PATH_MAX];
    if (!CFURLGetFileSystemRepresentation(url, true, buf, (CFIndex)sizeof(buf)) ||
        buf[0] == '\0') {
        return NULL;
    }
    CFStringRef path = CFStringCreateWithFileSystemRepresentation(
        kCFAllocatorDefault, (const char *)buf);
    if (path == NULL) {
        return NULL;
    }
    MDItemRef item = MDItemCreate(allocator, path);
    CFRelease(path);
    return item;
}

CFTypeRef MDItemCopyAttribute(MDItemRef item, CFStringRef name)
{
    if (item == NULL || name == NULL) {
        return NULL;
    }
    CFDictionaryRef dict = (CFDictionaryRef)item;
    if (CFGetTypeID(dict) != CFDictionaryGetTypeID()) {
        return NULL;
    }
    const void *val = CFDictionaryGetValue(dict, name);
    if (val == NULL) {
        return NULL;
    }
    return CFRetain(val);
}

CFDictionaryRef MDItemCopyAttributes(MDItemRef item, CFArrayRef names)
{
    if (item == NULL || names == NULL) {
        return NULL;
    }
    CFDictionaryRef dict = (CFDictionaryRef)item;
    if (CFGetTypeID(dict) != CFDictionaryGetTypeID() ||
        CFGetTypeID(names) != CFArrayGetTypeID()) {
        return NULL;
    }
    CFIndex count = CFArrayGetCount(names);
    CFMutableDictionaryRef out = CFDictionaryCreateMutable(
        kCFAllocatorDefault, count, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    if (out == NULL) {
        return NULL;
    }
    for (CFIndex i = 0; i < count; i++) {
        CFStringRef name = (CFStringRef)CFArrayGetValueAtIndex(names, i);
        if (name == NULL || CFGetTypeID(name) != CFStringGetTypeID()) {
            continue;
        }
        const void *val = CFDictionaryGetValue(dict, name);
        if (val != NULL) {
            CFDictionarySetValue(out, name, val);
        }
    }
    return out;
}

CFArrayRef MDItemCopyAttributeNames(MDItemRef item)
{
    if (item == NULL) {
        return NULL;
    }
    CFDictionaryRef dict = (CFDictionaryRef)item;
    if (CFGetTypeID(dict) != CFDictionaryGetTypeID()) {
        return NULL;
    }
    CFIndex count = CFDictionaryGetCount(dict);
    if (count == 0) {
        return CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    }
    const void **keys = (const void **)malloc((size_t)count * sizeof(void *));
    if (keys == NULL) {
        return NULL;
    }
    CFDictionaryGetKeysAndValues(dict, keys, NULL);
    CFArrayRef arr = CFArrayCreate(kCFAllocatorDefault, keys, count,
                                   &kCFTypeArrayCallBacks);
    free(keys);
    return arr;
}

/* =========================================================================
 * MDQuery: CF object, scope handling, simple query expression engine
 * ========================================================================= */
struct __MDQuery {
    CFRuntimeBase    base;
    CFStringRef      queryString;
    CFArrayRef       valueListAttrs;
    CFArrayRef       sortingAttrs;
    CFMutableArrayRef scopes;
    OptionBits       scopeOptions;
    CFIndex          maxCount;
    Boolean          executed;
    Boolean          stopped;
    Boolean          gatheringComplete;
    Boolean          matchesSupportFiles;
    CFMutableArrayRef results;
    pthread_mutex_t  lock;
    int              lock_initialized;
};

static CFTypeID g_mdquery_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_mdquery_once = PTHREAD_ONCE_INIT;

static void mdquery_finalize(CFTypeRef cf)
{
    struct __MDQuery *q = (struct __MDQuery *)(uintptr_t)cf;
    if (q->lock_initialized) {
        pthread_mutex_destroy(&q->lock);
        q->lock_initialized = 0;
    }
    if (q->queryString) CFRelease(q->queryString);
    if (q->valueListAttrs) CFRelease(q->valueListAttrs);
    if (q->sortingAttrs) CFRelease(q->sortingAttrs);
    if (q->scopes) CFRelease(q->scopes);
    if (q->results) CFRelease(q->results);
}

static CFTypeRef mdquery_copy(CFAllocatorRef allocator, CFTypeRef cf)
{
    struct __MDQuery *q = (struct __MDQuery *)(uintptr_t)cf;
    CFStringRef qs = NULL;
    CFArrayRef vla = NULL, sa = NULL;
    pthread_mutex_lock(&q->lock);
    if (q->queryString) qs = CFRetain(q->queryString);
    if (q->valueListAttrs) vla = CFRetain(q->valueListAttrs);
    if (q->sortingAttrs) sa = CFRetain(q->sortingAttrs);
    pthread_mutex_unlock(&q->lock);
    MDQueryRef copy = MDQueryCreate(allocator, qs, vla, sa);
    if (qs) CFRelease(qs);
    if (vla) CFRelease(vla);
    if (sa) CFRelease(sa);
    return copy;
}

static Boolean mdquery_equal(CFTypeRef cf1, CFTypeRef cf2)
{
    return cf1 == cf2;
}

static CFHashCode mdquery_hash(CFTypeRef cf)
{
    return (CFHashCode)(uintptr_t)cf;
}

static CFStringRef mdquery_copy_desc(CFTypeRef cf)
{
    struct __MDQuery *q = (struct __MDQuery *)(uintptr_t)cf;
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                                    CFSTR("<MDQuery %p %@>"), q,
                                    q->queryString ? q->queryString : CFSTR(""));
}

static const CFRuntimeClass g_mdquery_class = {
    .version = 0,
    .className = "MDQuery",
    .init = NULL,
    .copy = mdquery_copy,
    .finalize = mdquery_finalize,
    .equal = mdquery_equal,
    .hash = mdquery_hash,
    .copyFormattingDesc = NULL,
    .copyDebugDesc = mdquery_copy_desc,
};

static void mdquery_init_type(void)
{
    g_mdquery_type_id = _CFRuntimeRegisterClass(&g_mdquery_class);
}

static CFTypeID mdquery_real_type_id(void)
{
    pthread_once(&g_mdquery_once, mdquery_init_type);
    return g_mdquery_type_id;
}

static bool mdquery_is_query(MDQueryRef query)
{
    return query != NULL && CFGetTypeID((CFTypeRef)query) == mdquery_real_type_id();
}

MDQueryRef MDQueryCreate(CFAllocatorRef allocator, CFStringRef queryString,
                         CFArrayRef valueListAttrs, CFArrayRef sortingAttrs)
{
    if (queryString == NULL) {
        return NULL;
    }
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct __MDQuery *q = (struct __MDQuery *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, mdquery_real_type_id(), sizeof(struct __MDQuery) - sizeof(CFRuntimeBase), NULL);
    if (q == NULL) {
        return NULL;
    }
    if (pthread_mutex_init(&q->lock, NULL) != 0) {
        CFRelease(q);
        return NULL;
    }
    q->lock_initialized = 1;
    q->queryString = CFStringCreateCopy(alloc, queryString);
    q->valueListAttrs = valueListAttrs ? CFArrayCreateCopy(alloc, valueListAttrs) : NULL;
    q->sortingAttrs = sortingAttrs ? CFArrayCreateCopy(alloc, sortingAttrs) : NULL;
    q->scopes = CFArrayCreateMutable(alloc, 0, &kCFTypeArrayCallBacks);
    q->results = CFArrayCreateMutable(alloc, 0, &kCFTypeArrayCallBacks);
    q->maxCount = -1;
    q->scopeOptions = 0;
    q->matchesSupportFiles = false;
    if (q->queryString == NULL || q->scopes == NULL || q->results == NULL) {
        CFRelease(q);
        return NULL;
    }
    return (MDQueryRef)q;
}

void MDQuerySetMaxCount(MDQueryRef query, CFIndex size)
{
    if (!mdquery_is_query(query)) {
        return;
    }
    pthread_mutex_lock(&query->lock);
    if (!query->executed) {
        query->maxCount = (size > 0) ? size : -1;
    }
    pthread_mutex_unlock(&query->lock);
}

void MDQuerySetSearchScope(MDQueryRef query, CFArrayRef scopeDirectories,
                           OptionBits scopeOptions)
{
    if (!mdquery_is_query(query)) {
        return;
    }
    /* Apple documents scopeOptions as reserved: callers must pass 0.  EdenOS
     * has no kernel search-index scopes to adjust, so nonzero option bits are
     * ignored while the requested scope directories still apply. */
    (void)scopeOptions;
    pthread_mutex_lock(&query->lock);
    if (query->executed) {
        pthread_mutex_unlock(&query->lock);
        return;
    }
    CFArrayRemoveAllValues(query->scopes);
    query->scopeOptions = 0;
    if (scopeDirectories != NULL && CFGetTypeID(scopeDirectories) == CFArrayGetTypeID()) {
        CFIndex count = CFArrayGetCount(scopeDirectories);
        for (CFIndex i = 0; i < count; i++) {
            CFArrayAppendValue(query->scopes, CFArrayGetValueAtIndex(scopeDirectories, i));
        }
    }
    pthread_mutex_unlock(&query->lock);
}

void MDQuerySetMatchesSupportFiles(MDQueryRef query, Boolean matchesSupportFiles)
{
    if (!mdquery_is_query(query)) {
        return;
    }
    pthread_mutex_lock(&query->lock);
    if (!query->executed) {
        query->matchesSupportFiles = matchesSupportFiles ? true : false;
    }
    pthread_mutex_unlock(&query->lock);
}

CFStringRef MDQueryCopyQueryString(MDQueryRef query)
{
    if (!mdquery_is_query(query)) {
        return NULL;
    }
    pthread_mutex_lock(&query->lock);
    CFStringRef copy = query->queryString ? CFStringCreateCopy(kCFAllocatorDefault,
                                                               query->queryString) : NULL;
    pthread_mutex_unlock(&query->lock);
    return copy;
}

CFArrayRef MDQueryCopySortingAttributes(MDQueryRef query)
{
    if (!mdquery_is_query(query)) {
        return NULL;
    }
    pthread_mutex_lock(&query->lock);
    CFArrayRef copy = query->sortingAttrs
                          ? CFArrayCreateCopy(kCFAllocatorDefault, query->sortingAttrs)
                          : CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    pthread_mutex_unlock(&query->lock);
    return copy;
}

CFIndex MDQueryGetResultCount(MDQueryRef query)
{
    if (!mdquery_is_query(query)) {
        return 0;
    }
    pthread_mutex_lock(&query->lock);
    CFIndex n = CFArrayGetCount(query->results);
    pthread_mutex_unlock(&query->lock);
    return n;
}

const void *MDQueryGetResultAtIndex(MDQueryRef query, CFIndex idx)
{
    if (!mdquery_is_query(query) || idx < 0) {
        return NULL;
    }
    pthread_mutex_lock(&query->lock);
    const void *result = NULL;
    if (idx < CFArrayGetCount(query->results)) {
        result = CFArrayGetValueAtIndex(query->results, idx);
    }
    pthread_mutex_unlock(&query->lock);
    return result;
}

CFTypeRef MDQueryGetAttributeValueOfResultAtIndex(MDQueryRef query, CFStringRef name,
                                                  CFIndex idx)
{
    if (!mdquery_is_query(query) || name == NULL) {
        return NULL;
    }
    const void *result = MDQueryGetResultAtIndex(query, idx);
    if (result == NULL) {
        return NULL;
    }
    return MDItemCopyAttribute((MDItemRef)result, name);
}

CFIndex MDQueryGetIndexOfResult(MDQueryRef query, const void *result)
{
    if (!mdquery_is_query(query)) {
        return -1;
    }
    pthread_mutex_lock(&query->lock);
    CFIndex count = CFArrayGetCount(query->results);
    CFIndex found = -1;
    for (CFIndex i = 0; i < count; i++) {
        if (CFArrayGetValueAtIndex(query->results, i) == result) {
            found = i;
            break;
        }
    }
    pthread_mutex_unlock(&query->lock);
    return found;
}

CFArrayRef MDQueryCopyValuesOfAttribute(MDQueryRef query, CFStringRef name)
{
    if (!mdquery_is_query(query) || name == NULL) {
        return NULL;
    }
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0,
                                                 &kCFTypeArrayCallBacks);
    if (arr == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&query->lock);
    CFIndex count = CFArrayGetCount(query->results);
    for (CFIndex i = 0; i < count; i++) {
        MDItemRef item = (MDItemRef)CFArrayGetValueAtIndex(query->results, i);
        CFTypeRef val = item ? MDItemCopyAttribute(item, name) : NULL;
        if (val != NULL) {
            CFArrayAppendValue(arr, val);
            CFRelease(val);
        }
    }
    pthread_mutex_unlock(&query->lock);
    return arr;
}

void MDQueryStop(MDQueryRef query)
{
    if (!mdquery_is_query(query)) {
        return;
    }
    pthread_mutex_lock(&query->lock);
    query->stopped = true;
    pthread_mutex_unlock(&query->lock);
}

Boolean MDQueryIsStopped(MDQueryRef query)
{
    if (!mdquery_is_query(query)) {
        return false;
    }
    pthread_mutex_lock(&query->lock);
    Boolean stopped = query->stopped;
    pthread_mutex_unlock(&query->lock);
    return stopped;
}

Boolean MDQueryIsGatheringComplete(MDQueryRef query)
{
    if (!mdquery_is_query(query)) {
        return false;
    }
    pthread_mutex_lock(&query->lock);
    Boolean complete = query->gatheringComplete;
    pthread_mutex_unlock(&query->lock);
    return complete;
}

/* --------------------------- query expression --------------------------- */
enum {
    MDTOK_EOF = 0,
    MDTOK_LPAREN,
    MDTOK_RPAREN,
    MDTOK_AND,
    MDTOK_OR,
    MDTOK_NOT,
    MDTOK_CMP,
    MDTOK_STR,
    MDTOK_NUM,
    MDTOK_IDENT,
    MDTOK_TRUE,
    MDTOK_FALSE
};

enum {
    MDCMP_EQ = 1,
    MDCMP_NE,
    MDCMP_LT,
    MDCMP_LE,
    MDCMP_GT,
    MDCMP_GE
};

typedef struct md_token {
    int    kind;
    int    op;
    int    ci;
    int    isInt;
    long long iVal;
    double dVal;
    char  *text;
} md_token_t;

typedef struct md_lexer {
    const char *p;
    md_token_t  cur;
    bool        failed;
} md_lexer_t;

typedef enum {
    MDVAL_ATTR = 1,
    MDVAL_STR,
    MDVAL_NUM,
    MDVAL_TIME
} md_val_kind_t;

typedef struct md_node {
    int              kind; /* MDNODE_* below */
    int              op;
    int              lkind, rkind;
    int              lci, rci;
    int              lisInt, risInt;
    long long        li, ri;
    double           ld, rd;
    char            *ls, *rs;
    struct md_node  *left, *right;
} md_node_t;

enum {
    MDNODE_TRUE = 1,
    MDNODE_FALSE,
    MDNODE_NOT,
    MDNODE_AND,
    MDNODE_OR,
    MDNODE_CMP
};

static void md_token_clear(md_token_t *t)
{
    free(t->text);
    memset(t, 0, sizeof(*t));
}

static void md_lex_skip_ws(md_lexer_t *lx)
{
    while (*lx->p != '\0' && isspace((unsigned char)*lx->p)) {
        lx->p++;
    }
}

static char *md_strndup(const char *s, size_t n)
{
    char *r = (char *)malloc(n + 1U);
    if (r == NULL) {
        return NULL;
    }
    memcpy(r, s, n);
    r[n] = '\0';
    return r;
}

static bool md_is_ident_char(char c)
{
    return isalnum((unsigned char)c) || c == '_' || c == '.' || c == '#' ||
           c == '@' || c == '$' || c == '-' || c == '+' || c == '*' ||
           c == '/' || c == ':';
}

static void md_lex_next(md_lexer_t *lx, md_token_t *out)
{
    memset(out, 0, sizeof(*out));
    md_lex_skip_ws(lx);
    char c = *lx->p;
    if (c == '\0') {
        out->kind = MDTOK_EOF;
        return;
    }
    if (c == '(') {
        lx->p++;
        out->kind = MDTOK_LPAREN;
        return;
    }
    if (c == ')') {
        lx->p++;
        out->kind = MDTOK_RPAREN;
        return;
    }
    if (c == '&' && lx->p[1] == '&') {
        lx->p += 2;
        out->kind = MDTOK_AND;
        return;
    }
    if (c == '|' && lx->p[1] == '|') {
        lx->p += 2;
        out->kind = MDTOK_OR;
        return;
    }
    if (c == '!' && lx->p[1] != '=') {
        lx->p++;
        out->kind = MDTOK_NOT;
        return;
    }
    if (c == '=' || c == '!' || c == '<' || c == '>') {
        out->kind = MDTOK_CMP;
        if (lx->p[0] == '=' && lx->p[1] == '=') {
            out->op = MDCMP_EQ;
            lx->p += 2;
        } else if (lx->p[0] == '!' && lx->p[1] == '=') {
            out->op = MDCMP_NE;
            lx->p += 2;
        } else if (lx->p[0] == '<' && lx->p[1] == '>') {
            out->op = MDCMP_NE;
            lx->p += 2;
        } else if (lx->p[0] == '<' && lx->p[1] == '=') {
            out->op = MDCMP_LE;
            lx->p += 2;
        } else if (lx->p[0] == '>' && lx->p[1] == '=') {
            out->op = MDCMP_GE;
            lx->p += 2;
        } else if (lx->p[0] == '=') {
            out->op = MDCMP_EQ;
            lx->p += 1;
        } else if (lx->p[0] == '<') {
            out->op = MDCMP_LT;
            lx->p += 1;
        } else if (lx->p[0] == '>') {
            out->op = MDCMP_GT;
            lx->p += 1;
        } else {
            lx->p += 1;
            lx->failed = true;
            out->kind = MDTOK_EOF;
        }
        return;
    }
    if (c == '\'' || c == '"') {
        char quote = c;
        lx->p++;
        const char *start = lx->p;
        size_t cap = 64, len = 0;
        char *buf = (char *)malloc(cap);
        if (buf == NULL) {
            lx->failed = true;
            out->kind = MDTOK_EOF;
            return;
        }
        while (*lx->p != '\0' && *lx->p != quote) {
            char ch = *lx->p++;
            if (ch == '\\' && *lx->p != '\0') {
                ch = *lx->p++;
            }
            if (len + 2U > cap) {
                cap *= 2;
                char *nb = (char *)realloc(buf, cap);
                if (nb == NULL) {
                    free(buf);
                    lx->failed = true;
                    out->kind = MDTOK_EOF;
                    return;
                }
                buf = nb;
            }
            buf[len++] = ch;
        }
        (void)start;
        if (*lx->p != quote) {
            free(buf);
            lx->failed = true;
            out->kind = MDTOK_EOF;
            return;
        }
        lx->p++;
        buf[len] = '\0';
        out->kind = MDTOK_STR;
        out->text = buf;
        if (*lx->p == 'c' || *lx->p == 'C') {
            lx->p++;
            out->ci = 1;
        } else if (lx->p[0] == '[' && (lx->p[1] == 'c' || lx->p[1] == 'C') &&
                   lx->p[2] == ']') {
            lx->p += 3;
            out->ci = 1;
        }
        return;
    }
    if (isdigit((unsigned char)c) ||
        ((c == '-' || c == '+') && isdigit((unsigned char)lx->p[1]))) {
        const char *start = lx->p;
        if (c == '-' || c == '+') lx->p++;
        while (isdigit((unsigned char)*lx->p)) lx->p++;
        bool isFloat = false;
        if (*lx->p == '.') {
            isFloat = true;
            lx->p++;
            while (isdigit((unsigned char)*lx->p)) lx->p++;
        }
        if (*lx->p == 'e' || *lx->p == 'E') {
            isFloat = true;
            lx->p++;
            if (*lx->p == '-' || *lx->p == '+') lx->p++;
            while (isdigit((unsigned char)*lx->p)) lx->p++;
        }
        char *num = md_strndup(start, (size_t)(lx->p - start));
        if (num == NULL) {
            lx->failed = true;
            out->kind = MDTOK_EOF;
            return;
        }
        out->kind = MDTOK_NUM;
        out->text = num;
        if (!isFloat) {
            out->isInt = 1;
            out->iVal = strtoll(num, NULL, 10);
            out->dVal = (double)out->iVal;
        } else {
            out->isInt = 0;
            out->dVal = strtod(num, NULL);
        }
        return;
    }
    if (isalpha((unsigned char)c) || c == '_' || c == '$') {
        const char *start = lx->p;
        if (c == '$') {
            lx->p++;
            while (isalnum((unsigned char)*lx->p) || *lx->p == '_' ||
                   *lx->p == '.') {
                lx->p++;
            }
            if (*lx->p == '(') {
                int depth = 0;
                while (*lx->p != '\0') {
                    if (*lx->p == '(') depth++;
                    else if (*lx->p == ')') {
                        depth--;
                        lx->p++;
                        if (depth == 0) break;
                        continue;
                    }
                    lx->p++;
                }
            }
        } else {
            while (isalnum((unsigned char)*lx->p) || *lx->p == '_' ||
                   *lx->p == '.' || *lx->p == '#' || *lx->p == '@') {
                lx->p++;
            }
        }
        char *id = md_strndup(start, (size_t)(lx->p - start));
        if (id == NULL) {
            lx->failed = true;
            out->kind = MDTOK_EOF;
            return;
        }
        if (strcmp(id, "true") == 0 || strcmp(id, "TRUE") == 0) {
            free(id);
            out->kind = MDTOK_TRUE;
            return;
        }
        if (strcmp(id, "false") == 0 || strcmp(id, "FALSE") == 0) {
            free(id);
            out->kind = MDTOK_FALSE;
            return;
        }
        if (strcasecmp(id, "and") == 0) {
            free(id);
            out->kind = MDTOK_AND;
            return;
        }
        if (strcasecmp(id, "or") == 0) {
            free(id);
            out->kind = MDTOK_OR;
            return;
        }
        if (strcasecmp(id, "not") == 0) {
            free(id);
            out->kind = MDTOK_NOT;
            return;
        }
        out->kind = MDTOK_IDENT;
        out->text = id;
        return;
    }
    lx->p++;
    lx->failed = true;
    out->kind = MDTOK_EOF;
}

static bool md_lex_accept(md_lexer_t *lx, int kind)
{
    if (lx->cur.kind != kind) {
        return false;
    }
    md_token_clear(&lx->cur);
    md_lex_next(lx, &lx->cur);
    return true;
}

static bool md_parse_operand(md_lexer_t *lx, int *kindOut, int *ciOut, int *isInt,
                             long long *iVal, double *dVal, char **text)
{
    md_token_t *t = &lx->cur;
    *kindOut = 0;
    *ciOut = 0;
    *isInt = 0;
    *iVal = 0;
    *dVal = 0;
    *text = NULL;
    if (t->kind == MDTOK_STR) {
        *kindOut = MDVAL_STR;
        *ciOut = t->ci;
        *text = t->text;
        t->text = NULL;
    } else if (t->kind == MDTOK_NUM) {
        *kindOut = MDVAL_NUM;
        *isInt = t->isInt;
        *iVal = t->iVal;
        *dVal = t->dVal;
        free(t->text);
        t->text = NULL;
    } else if (t->kind == MDTOK_IDENT) {
        if (t->text[0] == '$') {
            *kindOut = MDVAL_TIME;
        } else {
            *kindOut = MDVAL_ATTR;
        }
        *text = t->text;
        t->text = NULL;
    } else {
        return false;
    }
    md_lex_next(lx, t);
    return true;
}

static void md_node_free(md_node_t *n)
{
    if (n == NULL) {
        return;
    }
    md_node_free(n->left);
    md_node_free(n->right);
    free(n->ls);
    free(n->rs);
    free(n);
}

static md_node_t *md_parse_or(md_lexer_t *lx);

static md_node_t *md_parse_primary(md_lexer_t *lx)
{
    if (lx->cur.kind == MDTOK_TRUE || lx->cur.kind == MDTOK_FALSE) {
        md_node_t *n = (md_node_t *)calloc(1, sizeof(*n));
        if (n == NULL) {
            lx->failed = true;
            return NULL;
        }
        n->kind = (lx->cur.kind == MDTOK_TRUE) ? MDNODE_TRUE : MDNODE_FALSE;
        md_lex_accept(lx, lx->cur.kind);
        return n;
    }
    if (lx->cur.kind == MDTOK_LPAREN) {
        md_lex_accept(lx, MDTOK_LPAREN);
        md_node_t *inner = md_parse_or(lx);
        if (inner == NULL || lx->cur.kind != MDTOK_RPAREN) {
            md_node_free(inner);
            lx->failed = true;
            return NULL;
        }
        md_lex_accept(lx, MDTOK_RPAREN);
        return inner;
    }
    md_node_t *n = (md_node_t *)calloc(1, sizeof(*n));
    if (n == NULL) {
        lx->failed = true;
        return NULL;
    }
    if (!md_parse_operand(lx, &n->lkind, &n->lci, &n->lisInt, &n->li, &n->ld, &n->ls)) {
        md_node_free(n);
        lx->failed = true;
        return NULL;
    }
    if (lx->cur.kind != MDTOK_CMP) {
        md_node_free(n);
        lx->failed = true;
        return NULL;
    }
    n->kind = MDNODE_CMP;
    n->op = lx->cur.op;
    md_lex_next(lx, &lx->cur);
    if (!md_parse_operand(lx, &n->rkind, &n->rci, &n->risInt, &n->ri, &n->rd, &n->rs)) {
        md_node_free(n);
        lx->failed = true;
        return NULL;
    }
    return n;
}

static md_node_t *md_parse_not(md_lexer_t *lx)
{
    if (lx->cur.kind == MDTOK_NOT) {
        md_lex_accept(lx, MDTOK_NOT);
        md_node_t *child = md_parse_not(lx);
        if (child == NULL) {
            return NULL;
        }
        md_node_t *n = (md_node_t *)calloc(1, sizeof(*n));
        if (n == NULL) {
            md_node_free(child);
            lx->failed = true;
            return NULL;
        }
        n->kind = MDNODE_NOT;
        n->left = child;
        return n;
    }
    return md_parse_primary(lx);
}

static md_node_t *md_parse_and(md_lexer_t *lx)
{
    md_node_t *left = md_parse_not(lx);
    while (left != NULL && lx->cur.kind == MDTOK_AND) {
        md_lex_accept(lx, MDTOK_AND);
        md_node_t *right = md_parse_not(lx);
        if (right == NULL) {
            md_node_free(left);
            return NULL;
        }
        md_node_t *n = (md_node_t *)calloc(1, sizeof(*n));
        if (n == NULL) {
            md_node_free(left);
            md_node_free(right);
            lx->failed = true;
            return NULL;
        }
        n->kind = MDNODE_AND;
        n->left = left;
        n->right = right;
        left = n;
    }
    return left;
}

static md_node_t *md_parse_or(md_lexer_t *lx)
{
    md_node_t *left = md_parse_and(lx);
    while (left != NULL && lx->cur.kind == MDTOK_OR) {
        md_lex_accept(lx, MDTOK_OR);
        md_node_t *right = md_parse_and(lx);
        if (right == NULL) {
            md_node_free(left);
            return NULL;
        }
        md_node_t *n = (md_node_t *)calloc(1, sizeof(*n));
        if (n == NULL) {
            md_node_free(left);
            md_node_free(right);
            lx->failed = true;
            return NULL;
        }
        n->kind = MDNODE_OR;
        n->left = left;
        n->right = right;
        left = n;
    }
    return left;
}

static md_node_t *md_parse_query(CFStringRef queryString)
{
    char buf[8192];
    if (!CFStringGetCString(queryString, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8)) {
        return NULL;
    }
    md_lexer_t lx;
    memset(&lx, 0, sizeof(lx));
    lx.p = buf;
    md_lex_next(&lx, &lx.cur);
    if (lx.failed) {
        md_token_clear(&lx.cur);
        return NULL;
    }
    md_node_t *root = md_parse_or(&lx);
    if (root == NULL || lx.failed || lx.cur.kind != MDTOK_EOF) {
        md_node_free(root);
        md_token_clear(&lx.cur);
        return NULL;
    }
    md_token_clear(&lx.cur);
    return root;
}

static CFTypeRef md_eval_time(const char *expr)
{
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    if (strncmp(expr, "$time.", 6) != 0) {
        return NULL;
    }
    const char *kind = expr + 6;
    double offsetDays = 0.0;
    bool hasArg = false;
    const char *paren = strchr(kind, '(');
    if (paren != NULL) {
        hasArg = true;
        offsetDays = strtod(paren + 1, NULL);
    }
    char nameBuf[64];
    size_t nameLen = paren ? (size_t)(paren - kind) : strlen(kind);
    if (nameLen >= sizeof(nameBuf)) nameLen = sizeof(nameBuf) - 1;
    memcpy(nameBuf, kind, nameLen);
    nameBuf[nameLen] = '\0';

    time_t t = time(NULL);
    if (strcasecmp(nameBuf, "now") == 0) {
        return CFDateCreate(kCFAllocatorDefault, now + offsetDays * 86400.0);
    }
    struct tm tmNow;
    localtime_r(&t, &tmNow);
    if (strcasecmp(nameBuf, "today") == 0) {
        struct tm start = tmNow;
        start.tm_hour = 0;
        start.tm_min = 0;
        start.tm_sec = 0;
        time_t s = mktime(&start);
        CFAbsoluteTime abs = (CFAbsoluteTime)s - 978307200.0 + offsetDays * 86400.0;
        return CFDateCreate(kCFAllocatorDefault, abs);
    }
    if (strcasecmp(nameBuf, "this_week") == 0) {
        struct tm start = tmNow;
        start.tm_hour = 0;
        start.tm_min = 0;
        start.tm_sec = 0;
        int wday = start.tm_wday; /* Sunday=0 */
        start.tm_mday -= wday;
        time_t s = mktime(&start);
        CFAbsoluteTime abs = (CFAbsoluteTime)s - 978307200.0 + offsetDays * 86400.0;
        return CFDateCreate(kCFAllocatorDefault, abs);
    }
    if (strcasecmp(nameBuf, "this_month") == 0) {
        struct tm start = tmNow;
        start.tm_mday = 1;
        start.tm_hour = 0;
        start.tm_min = 0;
        start.tm_sec = 0;
        time_t s = mktime(&start);
        CFAbsoluteTime abs = (CFAbsoluteTime)s - 978307200.0 + offsetDays * 86400.0;
        return CFDateCreate(kCFAllocatorDefault, abs);
    }
    if (strcasecmp(nameBuf, "this_year") == 0) {
        struct tm start = tmNow;
        start.tm_mon = 0;
        start.tm_mday = 1;
        start.tm_hour = 0;
        start.tm_min = 0;
        start.tm_sec = 0;
        time_t s = mktime(&start);
        CFAbsoluteTime abs = (CFAbsoluteTime)s - 978307200.0 + offsetDays * 86400.0;
        return CFDateCreate(kCFAllocatorDefault, abs);
    }
    (void)hasArg;
    return NULL;
}

static CFTypeRef md_eval_operand(MDItemRef item, int kind, int isInt,
                                 long long iVal, double dVal, const char *text)
{
    switch (kind) {
    case MDVAL_ATTR: {
        if (text == NULL) return NULL;
        CFStringRef name = md_string_from_utf8(text);
        if (name == NULL) return NULL;
        CFTypeRef val = MDItemCopyAttribute(item, name);
        CFRelease(name);
        return val;
    }
    case MDVAL_STR:
        return text ? md_string_from_utf8(text) : NULL;
    case MDVAL_NUM:
        if (isInt) {
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &iVal);
        }
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &dVal);
    case MDVAL_TIME:
        return text ? md_eval_time(text) : NULL;
    default:
        return NULL;
    }
}

static bool md_cf_equal(CFTypeRef a, CFTypeRef b, boolean_t ci)
{
    if (a == NULL || b == NULL) {
        return false;
    }
    CFTypeID ta = CFGetTypeID(a), tb = CFGetTypeID(b);
    if (ta == CFStringGetTypeID() && tb == CFStringGetTypeID()) {
        return CFStringCompare((CFStringRef)a, (CFStringRef)b,
                               ci ? kCFCompareCaseInsensitive : 0) == kCFCompareEqualTo;
    }
    if (ta == CFNumberGetTypeID() && tb == CFNumberGetTypeID()) {
        double da = 0, db = 0;
        CFNumberGetValue((CFNumberRef)a, kCFNumberDoubleType, &da);
        CFNumberGetValue((CFNumberRef)b, kCFNumberDoubleType, &db);
        return da == db;
    }
    if (ta == CFDateGetTypeID() && tb == CFDateGetTypeID()) {
        return CFDateGetAbsoluteTime((CFDateRef)a) == CFDateGetAbsoluteTime((CFDateRef)b);
    }
    return CFEqual(a, b);
}

static bool md_compare_order(CFTypeRef a, CFTypeRef b, boolean_t ci, int *order)
{
    if (a == NULL || b == NULL) {
        return false;
    }
    CFTypeID ta = CFGetTypeID(a), tb = CFGetTypeID(b);
    if (ta == CFStringGetTypeID() && tb == CFStringGetTypeID()) {
        CFComparisonResult r = CFStringCompare((CFStringRef)a, (CFStringRef)b,
                                               ci ? kCFCompareCaseInsensitive : 0);
        *order = (r == kCFCompareLessThan) ? -1 : (r == kCFCompareGreaterThan ? 1 : 0);
        return true;
    }
    if (ta == CFNumberGetTypeID() && tb == CFNumberGetTypeID()) {
        double da = 0, db = 0;
        CFNumberGetValue((CFNumberRef)a, kCFNumberDoubleType, &da);
        CFNumberGetValue((CFNumberRef)b, kCFNumberDoubleType, &db);
        *order = (da < db) ? -1 : (da > db ? 1 : 0);
        return true;
    }
    if (ta == CFDateGetTypeID() && tb == CFDateGetTypeID()) {
        CFAbsoluteTime da = CFDateGetAbsoluteTime((CFDateRef)a);
        CFAbsoluteTime db = CFDateGetAbsoluteTime((CFDateRef)b);
        *order = (da < db) ? -1 : (da > db ? 1 : 0);
        return true;
    }
    return false;
}

static bool md_eval_cmp(const md_node_t *n, MDItemRef item)
{
    CFTypeRef lv = md_eval_operand(item, n->lkind, n->lisInt, n->li, n->ld, n->ls);
    CFTypeRef rv = md_eval_operand(item, n->rkind, n->risInt, n->ri, n->rd, n->rs);
    if (lv == NULL || rv == NULL) {
        if (lv) CFRelease(lv);
        if (rv) CFRelease(rv);
        return false;
    }
    boolean_t ci = (n->lci || n->rci) ? true : false;
    bool result = false;

    if (n->op == MDCMP_EQ || n->op == MDCMP_NE) {
        bool eq = false;
        CFTypeID tl = CFGetTypeID(lv), tr = CFGetTypeID(rv);
        if (tl == CFArrayGetTypeID()) {
            CFArrayRef arr = (CFArrayRef)lv;
            CFIndex cnt = CFArrayGetCount(arr);
            for (CFIndex i = 0; i < cnt && !eq; i++) {
                eq = md_cf_equal(CFArrayGetValueAtIndex(arr, i), rv, ci);
            }
        } else if (tr == CFArrayGetTypeID()) {
            CFArrayRef arr = (CFArrayRef)rv;
            CFIndex cnt = CFArrayGetCount(arr);
            for (CFIndex i = 0; i < cnt && !eq; i++) {
                eq = md_cf_equal(lv, CFArrayGetValueAtIndex(arr, i), ci);
            }
        } else {
            eq = md_cf_equal(lv, rv, ci);
        }
        result = (n->op == MDCMP_EQ) ? eq : !eq;
    } else {
        int order = 0;
        if (md_compare_order(lv, rv, ci, &order)) {
            switch (n->op) {
            case MDCMP_LT: result = (order < 0); break;
            case MDCMP_LE: result = (order <= 0); break;
            case MDCMP_GT: result = (order > 0); break;
            case MDCMP_GE: result = (order >= 0); break;
            default: result = false; break;
            }
        }
    }
    CFRelease(lv);
    CFRelease(rv);
    return result;
}

static bool md_eval_node(const md_node_t *n, MDItemRef item)
{
    if (n == NULL) {
        return false;
    }
    switch (n->kind) {
    case MDNODE_TRUE: return true;
    case MDNODE_FALSE: return false;
    case MDNODE_NOT: return !md_eval_node(n->left, item);
    case MDNODE_AND:
        return md_eval_node(n->left, item) && md_eval_node(n->right, item);
    case MDNODE_OR:
        return md_eval_node(n->left, item) || md_eval_node(n->right, item);
    case MDNODE_CMP:
        return md_eval_cmp(n, item);
    default:
        return false;
    }
}

typedef struct md_walk_ctx {
    MDQueryRef query;
    md_node_t *ast;
    size_t visited;
    size_t visitedCap;
} md_walk_ctx_t;

static bool md_is_bundle_dir(const char *path)
{
    size_t len = strlen(path);
    static const char *const suffixes[] = {
        ".app", ".framework", ".bundle", ".kext", ".plugin", ".prefPane",
        ".appex", ".xpc", ".pkg", ".mpkg", NULL
    };
    for (size_t i = 0; suffixes[i] != NULL; i++) {
        size_t sl = strlen(suffixes[i]);
        if (len > sl && strcmp(path + len - sl, suffixes[i]) == 0) {
            return true;
        }
    }
    return false;
}

static bool mdquery_is_stopped(MDQueryRef query)
{
    pthread_mutex_lock(&query->lock);
    bool stopped = query->stopped;
    pthread_mutex_unlock(&query->lock);
    return stopped;
}

static void mdquery_append_result(MDQueryRef query, MDItemRef item)
{
    pthread_mutex_lock(&query->lock);
    if (!query->stopped) {
        CFArrayAppendValue(query->results, item);
    }
    pthread_mutex_unlock(&query->lock);
}

static bool md_entry_is_hidden(const struct dirent *de, const struct stat *st)
{
    if (de->d_name[0] == '.') {
        return true;
    }
#ifdef UF_HIDDEN
    if ((st->st_flags & UF_HIDDEN) != 0) {
        return true;
    }
#else
    (void)st;
#endif
    return false;
}

static void md_walk_directory(md_walk_ctx_t *ctx, const char *dir, int depth)
{
    if (depth > 12 || ctx->visited >= ctx->visitedCap || mdquery_is_stopped(ctx->query)) {
        return;
    }
    DIR *dp = opendir(dir);
    if (dp == NULL) {
        return;
    }
    bool matches_support = ctx->query->matchesSupportFiles;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (mdquery_is_stopped(ctx->query) || ctx->visited >= ctx->visitedCap) {
            break;
        }
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
            continue;
        }
        char path[PATH_MAX];
        int n = snprintf(path, sizeof(path), "%s%s%s", dir,
                         (dir[0] && dir[strlen(dir) - 1] == '/') ? "" : "/",
                         de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(path)) {
            continue;
        }
        struct stat st;
        if (lstat(path, &st) != 0) {
            continue;
        }
        if (!matches_support && md_entry_is_hidden(de, &st)) {
            continue;
        }
        ctx->visited++;
        bool isDir = S_ISDIR(st.st_mode);
        bool isLink = S_ISLNK(st.st_mode);
        bool isBundle = isDir && md_is_bundle_dir(path);
        if (!isDir || isBundle) {
            CFStringRef p = CFStringCreateWithFileSystemRepresentation(kCFAllocatorDefault, path);
            if (p != NULL) {
                MDItemRef item = MDItemCreate(kCFAllocatorDefault, p);
                CFRelease(p);
                if (item != NULL) {
                    if (md_eval_node(ctx->ast, item)) {
                        mdquery_append_result(ctx->query, item);
                    }
                    CFRelease(item);
                }
            }
        }
        if (isDir && !isLink && (!isBundle || matches_support)) {
            md_walk_directory(ctx, path, depth + 1);
        }
    }
    closedir(dp);
}

static void md_add_scope_path(md_walk_ctx_t *ctx, const char *path, int depth)
{
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
        return;
    }
    md_walk_directory(ctx, path, depth);
}

static void md_collect_scope(md_walk_ctx_t *ctx, CFStringRef scope)
{
    if (scope == NULL || CFGetTypeID(scope) != CFStringGetTypeID()) {
        return;
    }
    char s[PATH_MAX];
    if (!CFStringGetFileSystemRepresentation(scope, s, (CFIndex)sizeof(s))) {
        return;
    }
    const char *home = getenv("HOME");
    if (strcmp(s, "kMDQueryScopeHome") == 0) {
        if (home != NULL && home[0]) {
            md_add_scope_path(ctx, home, 0);
        }
        return;
    }
    if (strcmp(s, "kMDQueryScopeComputer") == 0 ||
        strcmp(s, "kMDQueryScopeAllIndexed") == 0 ||
        strcmp(s, "kMDQueryScopeComputerIndexed") == 0) {
        md_add_scope_path(ctx, "/Applications", 0);
        md_add_scope_path(ctx, "/System/Applications", 0);
        md_add_scope_path(ctx, "/Library", 0);
        if (home != NULL && home[0]) {
            md_add_scope_path(ctx, home, 0);
        }
        return;
    }
    if (strcmp(s, "kMDQueryScopeNetwork") == 0 ||
        strcmp(s, "kMDQueryScopeNetworkIndexed") == 0) {
        return;
    }
    md_add_scope_path(ctx, s, 0);
}

static CFComparisonResult md_query_sort_compare(const void *a, const void *b, void *context)
{
    MDItemRef ia = (MDItemRef)a;
    MDItemRef ib = (MDItemRef)b;
    CFDictionaryRef dict = (CFDictionaryRef)context;
    CFStringRef attr = (CFStringRef)CFDictionaryGetValue(dict, CFSTR("attr"));
    CFNumberRef descNum = (CFNumberRef)CFDictionaryGetValue(dict, CFSTR("desc"));
    int desc = 0;
    if (descNum) CFNumberGetValue(descNum, kCFNumberIntType, &desc);
    CFTypeRef va = MDItemCopyAttribute(ia, attr);
    CFTypeRef vb = MDItemCopyAttribute(ib, attr);
    int order = 0;
    bool compared = md_compare_order(va, vb, true, &order);
    if (va) CFRelease(va);
    if (vb) CFRelease(vb);
    if (!compared) {
        return 0;
    }
    return desc ? -order : order;
}

static void md_sort_results(MDQueryRef query)
{
    if (query->sortingAttrs == NULL || CFArrayGetCount(query->sortingAttrs) == 0) {
        return;
    }
    for (CFIndex i = CFArrayGetCount(query->sortingAttrs) - 1; i >= 0; i--) {
        CFStringRef attr = (CFStringRef)CFArrayGetValueAtIndex(query->sortingAttrs, i);
        if (attr == NULL || CFGetTypeID(attr) != CFStringGetTypeID()) {
            continue;
        }
        int desc = 0;
        if (i == 0 && CFStringGetLength(attr) > 0) {
            UniChar last = CFStringGetCharacterAtIndex(attr, CFStringGetLength(attr) - 1);
            if (last == '-') {
                desc = 1;
            }
        }
        CFNumberRef descNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &desc);
        CFDictionaryRef ctxDict = CFDictionaryCreate(kCFAllocatorDefault,
                                                     (const void *[]){ CFSTR("attr"), CFSTR("desc") },
                                                     (const void *[]){ attr, descNum },
                                                     2, &kCFTypeDictionaryKeyCallBacks,
                                                     &kCFTypeDictionaryValueCallBacks);
        if (ctxDict != NULL) {
            CFIndex n = CFArrayGetCount(query->results);
            if (n > 1) {
                CFArraySortValues(query->results, CFRangeMake(0, n),
                                  md_query_sort_compare, (void *)ctxDict);
            }
            CFRelease(ctxDict);
        }
        if (descNum) CFRelease(descNum);
    }
}

static void mdquery_gather(MDQueryRef query)
{
    md_node_t *ast = md_parse_query(query->queryString);
    bool ok = (ast != NULL);
    if (ok) {
        md_walk_ctx_t ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.query = query;
        ctx.ast = ast;
        ctx.visitedCap = 200000;
        if (CFArrayGetCount(query->scopes) == 0) {
            md_add_scope_path(&ctx, "/Applications", 0);
            md_add_scope_path(&ctx, "/System/Applications", 0);
            const char *home = getenv("HOME");
            if (home != NULL && home[0]) {
                char appdir[PATH_MAX];
                snprintf(appdir, sizeof(appdir), "%s/Applications", home);
                md_add_scope_path(&ctx, appdir, 0);
            }
        } else {
            CFIndex count = CFArrayGetCount(query->scopes);
            for (CFIndex i = 0; i < count && !mdquery_is_stopped(query); i++) {
                CFTypeRef scope = CFArrayGetValueAtIndex(query->scopes, i);
                if (scope != NULL && CFGetTypeID(scope) == CFURLGetTypeID()) {
                    UInt8 buf[PATH_MAX];
                    if (CFURLGetFileSystemRepresentation((CFURLRef)scope, true, buf,
                                                         (CFIndex)sizeof(buf))) {
                        CFStringRef s = CFStringCreateWithFileSystemRepresentation(
                            kCFAllocatorDefault, (const char *)buf);
                        if (s != NULL) {
                            md_collect_scope(&ctx, s);
                            CFRelease(s);
                        }
                    }
                } else if (scope != NULL && CFGetTypeID(scope) == CFStringGetTypeID()) {
                    md_collect_scope(&ctx, (CFStringRef)scope);
                }
            }
        }
        md_node_free(ast);
    }
    pthread_mutex_lock(&query->lock);
    if (!query->stopped) {
        md_sort_results(query);
        if (query->maxCount > 0 && CFArrayGetCount(query->results) > query->maxCount) {
            for (CFIndex i = CFArrayGetCount(query->results) - 1; i >= query->maxCount; i--) {
                CFArrayRemoveValueAtIndex(query->results, i);
            }
        }
        query->gatheringComplete = true;
    }
    pthread_mutex_unlock(&query->lock);
    (void)ok;
}

typedef struct mdquery_async_arg {
    MDQueryRef query;
} mdquery_async_arg_t;

static void *mdquery_async_main(void *raw)
{
    mdquery_async_arg_t *arg = (mdquery_async_arg_t *)raw;
    MDQueryRef query = arg->query;
    free(arg);
    mdquery_gather(query);
    CFRelease(query);
    return NULL;
}

Boolean MDQueryExecute(MDQueryRef query, CFOptionFlags optionFlags)
{
    if (!mdquery_is_query(query)) {
        return false;
    }
    /* Only synchronous one-shot execution is implemented.  Other flags are
     * rejected rather than silently ignored. */
    if ((optionFlags & ~(CFOptionFlags)kMDQuerySynchronous) != 0) {
        return false;
    }
    pthread_mutex_lock(&query->lock);
    if (query->executed) {
        pthread_mutex_unlock(&query->lock);
        return false;
    }
    query->executed = true;
    query->stopped = false;
    query->gatheringComplete = false;
    CFArrayRemoveAllValues(query->results);
    pthread_mutex_unlock(&query->lock);

    if (optionFlags & (CFOptionFlags)kMDQuerySynchronous) {
        mdquery_gather(query);
        return true;
    }

    mdquery_async_arg_t *arg = (mdquery_async_arg_t *)calloc(1, sizeof(*arg));
    if (arg == NULL) {
        pthread_mutex_lock(&query->lock);
        query->executed = false;
        pthread_mutex_unlock(&query->lock);
        return false;
    }
    arg->query = (MDQueryRef)CFRetain(query);
    pthread_t thread;
    if (pthread_create(&thread, NULL, mdquery_async_main, arg) != 0) {
        CFRelease(arg->query);
        free(arg);
        pthread_mutex_lock(&query->lock);
        query->executed = false;
        pthread_mutex_unlock(&query->lock);
        return false;
    }
    pthread_detach(thread);
    return true;
}
