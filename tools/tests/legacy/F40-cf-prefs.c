/* SPDX-License-Identifier: MPL-2.0 */
/* F40 CFPreferences differential probe: host CoreFoundation vs EdenOS. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>
#include <dirent.h>
#include <sys/stat.h>

static const char *home_dir(void) {
    static char buf[1024];
    struct passwd *pw = getpwuid(getuid());
    snprintf(buf, sizeof buf, "%s", pw && pw->pw_dir ? pw->pw_dir : "?");
    return buf;
}

static void norm(const char *in, char *out, size_t n) {
    const char *h = home_dir();
    size_t hl = strlen(h);
    const char *p = in;
    size_t o = 0;
    while (*p && o + 1 < n) {
        if (hl && strncmp(p, h, hl) == 0) { o += snprintf(out + o, n - o, "HOME"); p += hl; }
        else out[o++] = *p++;
    }
    out[o] = 0;
}

static void P(const char *name, CFTypeRef v) {
    if (!v) { printf("%s = NULL\n", name); return; }
    CFStringRef d = CFCopyDescription(v);
    char buf[2048]; buf[0] = 0;
    if (d) { CFStringGetCString(d, buf, sizeof buf, kCFStringEncodingUTF8); CFRelease(d); }
    char nb[2048]; norm(buf, nb, sizeof nb);
    printf("%s = %s\n", name, nb);
}

static void PS(const char *name, CFStringRef s) {
    if (!s) { printf("%s = NULL\n", name); return; }
    char buf[1024]; buf[0] = 0;
    CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
    char nb[1024]; norm(buf, nb, sizeof nb);
    printf("%s = %s\n", name, nb);
}

static void print_const(const char *name, CFStringRef s) { PS(name, s); }

static int file_exists(const char *path) { struct stat st; return stat(path, &st) == 0; }

static int byhost_count(const char *domain) {
    char dir[1024]; snprintf(dir, sizeof dir, "%s/Library/Preferences/ByHost", home_dir());
    DIR *d = opendir(dir); if (!d) return 0;
    struct dirent *e; int n = 0; size_t dl = strlen(domain);
    while ((e = readdir(d))) if (strncmp(e->d_name, domain, dl) == 0) n++;
    closedir(d); return n;
}

static void print_plist_kind(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) { printf("plist.kind = ABSENT\n"); return; }
    char m[8] = {0}; size_t r = fread(m, 1, 8, f); fclose(f);
    if (r >= 6 && memcmp(m, "bplist", 6) == 0) printf("plist.kind = BINARY\n");
    else if (r >= 5 && memcmp(m, "<?xml", 5) == 0) printf("plist.kind = XML\n");
    else printf("plist.kind = OTHER\n");
}

int main(void) {
    printf("cf.version = %s\n", CFStringGetCStringPtr(CFSTR("x"), 0) ? "ok" : "ok");
    print_const("const.AnyApplication", kCFPreferencesAnyApplication);
    print_const("const.AnyHost", kCFPreferencesAnyHost);
    print_const("const.AnyUser", kCFPreferencesAnyUser);
    print_const("const.CurrentApplication", kCFPreferencesCurrentApplication);
    print_const("const.CurrentHost", kCFPreferencesCurrentHost);
    print_const("const.CurrentUser", kCFPreferencesCurrentUser);

    CFStringRef dom = CFSTR("com.eden.f40.prefs");
    P("missing.copy", CFPreferencesCopyAppValue(CFSTR("nokey"), dom));
    P("getbool.missing", (CFTypeRef)(intptr_t)CFPreferencesGetAppBooleanValue(CFSTR("nokey"), dom, NULL));

    CFPreferencesSetAppValue(CFSTR("str"), CFSTR("hello"), dom);
    P("setget.str", CFPreferencesCopyAppValue(CFSTR("str"), dom));
    CFPreferencesSetAppValue(CFSTR("bools"), CFSTR("YES"), dom);
    Boolean valid = 0;
    int bv = CFPreferencesGetAppBooleanValue(CFSTR("bools"), dom, &valid);
    printf("getbool.YES = %d valid=%d\n", bv, (int)valid);
    CFPreferencesSetAppValue(CFSTR("boolt"), CFSTR("true"), dom);
    printf("getbool.true = %d\n", CFPreferencesGetAppBooleanValue(CFSTR("boolt"), dom, NULL));
    CFPreferencesSetAppValue(CFSTR("bool1"), CFSTR("1"), dom);
    printf("getbool.1 = %d\n", CFPreferencesGetAppBooleanValue(CFSTR("bool1"), dom, NULL));
    CFPreferencesSetAppValue(CFSTR("boolno"), CFSTR("no"), dom);
    printf("getbool.no = %d\n", CFPreferencesGetAppBooleanValue(CFSTR("boolno"), dom, NULL));
    CFPreferencesSetAppValue(CFSTR("booljunk"), CFSTR("junk"), dom);
    printf("getbool.junk = %d\n", CFPreferencesGetAppBooleanValue(CFSTR("booljunk"), dom, NULL));
    CFPreferencesSetAppValue(CFSTR("num"), CFNumberCreate(NULL, kCFNumberIntType, (int[]){42}), dom);
    valid = 0;
    long iv = CFPreferencesGetAppIntegerValue(CFSTR("num"), dom, &valid);
    printf("getint.num = %ld valid=%d\n", iv, (int)valid);
    valid = 0;
    iv = CFPreferencesGetAppIntegerValue(CFSTR("nokey"), dom, &valid);
    printf("getint.missing = %ld valid=%d\n", iv, (int)valid);

    CFArrayRef kl = CFPreferencesCopyKeyList(dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    P("keylist", kl); if (kl) CFRelease(kl);

    CFMutableDictionaryRef md = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(md, CFSTR("multi.a"), CFSTR("A"));
    CFDictionarySetValue(md, CFSTR("multi.b"), CFSTR("B"));
    CFPreferencesSetMultiple(md, NULL, dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFArrayRef keys = CFArrayCreate(NULL, (const void *[]){CFSTR("multi.a"), CFSTR("multi.b"), CFSTR("str")}, 3, &kCFTypeArrayCallBacks);
    CFDictionaryRef cm = CFPreferencesCopyMultiple(keys, dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    P("multiple", cm);
    P("multiple.nullkeys", CFPreferencesCopyMultiple(NULL, dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost));
    if (cm) CFRelease(cm);
    CFPreferencesSetMultiple(NULL, keys, dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    P("multi.after.remove", CFPreferencesCopyAppValue(CFSTR("multi.a"), dom));

    printf("sync.current = %d\n", (int)CFPreferencesAppSynchronize(dom));
    char user_plist[1200];
    snprintf(user_plist, sizeof user_plist, "%s/Library/Preferences/%s.plist", home_dir(), "com.eden.f40.prefs");
    printf("file.user = %d\n", file_exists(user_plist));
    print_plist_kind(user_plist);
    printf("byhost.count = %d\n", byhost_count("com.eden.f40.prefs"));

    CFPreferencesSetValue(CFSTR("hostkey"), CFSTR("hostval"), dom, kCFPreferencesCurrentUser, kCFPreferencesCurrentHost);
    CFPreferencesSynchronize(dom, kCFPreferencesCurrentUser, kCFPreferencesCurrentHost);
    printf("byhost.after = %d\n", byhost_count("com.eden.f40.prefs"));
    P("hostkey.read", CFPreferencesCopyValue(CFSTR("hostkey"), dom, kCFPreferencesCurrentUser, kCFPreferencesCurrentHost));
    P("hostkey.read.anyhost", CFPreferencesCopyValue(CFSTR("hostkey"), dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost));

    CFArrayRef al = CFPreferencesCopyApplicationList(kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    int found = 0;
    if (al) { CFIndex n = CFArrayGetCount(al); for (CFIndex i = 0; i < n; i++) { CFStringRef s = CFArrayGetValueAtIndex(al, i); if (CFEqual(s, dom)) found = 1; } CFRelease(al); }
    printf("applist.has = %d\n", found);

    P("anyuser.read", CFPreferencesCopyValue(CFSTR("str"), dom, kCFPreferencesAnyUser, kCFPreferencesAnyHost));

    CFPreferencesSetValue(CFSTR("suite.k"), CFSTR("suite.v"), CFSTR("com.eden.f40.suite"), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR("com.eden.f40.suite"), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesAddSuitePreferencesToApp(dom, CFSTR("com.eden.f40.suite"));
    P("suite.read", CFPreferencesCopyAppValue(CFSTR("suite.k"), dom));
    CFPreferencesRemoveSuitePreferencesFromApp(dom, CFSTR("com.eden.f40.suite"));
    P("suite.after.remove", CFPreferencesCopyAppValue(CFSTR("suite.k"), dom));
    printf("forced = %d\n", (int)CFPreferencesAppValueIsForced(CFSTR("str"), dom));

    CFStringRef all[] = {CFSTR("str"), CFSTR("bools"), CFSTR("boolt"), CFSTR("bool1"), CFSTR("boolno"), CFSTR("booljunk"), CFSTR("num"), CFSTR("hostkey")};
    CFArrayRef allk = CFArrayCreate(NULL, (const void **)all, 8, &kCFTypeArrayCallBacks);
    CFPreferencesSetMultiple(NULL, allk, dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSetMultiple(NULL, allk, dom, kCFPreferencesCurrentUser, kCFPreferencesCurrentHost);
    CFPreferencesSynchronize(dom, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesAppSynchronize(dom);
    unlink(user_plist);
    printf("file.user.after = %d\n", file_exists(user_plist));
    printf("done = 1\n");
    return 0;
}
