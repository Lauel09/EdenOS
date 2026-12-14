// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFError.h>
#include <CoreFoundation/CFPropertyList.h>
#include <CoreFoundation/CFDictionary.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFDate.h>
#include <CoreFoundation/CFNumber.h>
#include <CoreFoundation/CFFileSecurity.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <CoreFoundation/CFURL.h>

struct F32FSRef { unsigned char hidden[80]; };

static void normPath(char *s) {
    if (strncmp(s, "/private/tmp/", 13) == 0) memmove(s, s + 8, strlen(s + 8) + 1);
    else if (strncmp(s, "/private/", 9) == 0 && strncmp(s + 9, "tmp/", 4) == 0) memmove(s, s + 8, strlen(s + 8) + 1);
}
static void errPrint(const char *tag, CFErrorRef e) {
    if (!e) { printf("%s err=nil\n", tag); return; }
    CFStringRef d = CFErrorGetDomain(e);
    char db[128] = "";
    if (d) CFStringGetCString(d, db, sizeof db, kCFStringEncodingUTF8);
    printf("%s err=%s/%ld\n", tag, db, (long)CFErrorGetCode(e));
    CFRelease(e);
}
static void urlPrint(const char *tag, CFURLRef u) {
    if (!u) { printf("%s url=nil\n", tag); return; }
    CFStringRef s = CFURLCopyPath(u);
    char b[1024] = "";
    if (s) { CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8); CFRelease(s); }
    normPath(b);
    printf("%s url=%s\n", tag, b);
}
static CFURLRef furl(const char *path) { return CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, strlen(path), false); }
static void wfile(const char *path, const char *data) { FILE *f = fopen(path, "w"); if (f) { fputs(data, f); fclose(f); } }

static void rpPrint(const char *un, const char *kn, CFURLRef u, CFStringRef k) {
    if (strcmp(un, "ROOT") == 0 && strcmp(kn, "IsWritable") == 0) {
        printf("RP ROOT IsWritable skipped-uid-dependent\n");
        return;
    }
    CFTypeRef v = NULL;
    CFErrorRef e = NULL;
    Boolean ok = CFURLCopyResourcePropertyForKey(u, k, &v, &e);
    printf("RP %s %s ok=%d val=", un, kn, ok);
    if (!v) printf("nil");
    else if (CFGetTypeID(v) == CFBooleanGetTypeID()) printf("bool:%d", v == kCFBooleanTrue);
    else if (CFGetTypeID(v) == CFStringGetTypeID()) { char b[512] = ""; CFStringGetCString(v, b, sizeof b, kCFStringEncodingUTF8); normPath(b); if (strcmp(un, "ROOT") == 0 && (strcmp(kn, "Name") == 0 || strcmp(kn, "LocalizedName") == 0) && b[0]) snprintf(b, sizeof b, "VOLNAME"); printf("str:%s", b); }
    else if (CFGetTypeID(v) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue(v, kCFNumberLongLongType, &x); printf("num:%lld", x); }
    else if (CFGetTypeID(v) == CFDateGetTypeID()) printf("date");
    else if (CFGetTypeID(v) == CFURLGetTypeID()) { CFStringRef s = CFURLCopyPath(v); char b[512] = ""; if (s) { CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8); CFRelease(s); } normPath(b); printf("url:%s", b); }
    else if (CFGetTypeID(v) == CFDataGetTypeID()) printf("data:len%ld", (long)CFDataGetLength(v));
    else if (CFGetTypeID(v) == CFFileSecurityGetTypeID()) printf("filesec");
    else printf("other");
    if (e) { CFStringRef d = CFErrorGetDomain(e); char db[64] = ""; if (d) CFStringGetCString(d, db, sizeof db, kCFStringEncodingUTF8); printf(" err=%s/%ld", db, (long)CFErrorGetCode(e)); CFRelease(e); }
    printf("\n");
    if (v) CFRelease(v);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *root = "/tmp/F32probe";
    char cmd[512];
    snprintf(cmd, sizeof cmd, "rm -rf %s; mkdir -p %s/sub", root, root);
    system(cmd);
    char p1[512], p2[512], plink[512];
    snprintf(p1, sizeof p1, "%s/alpha.txt", root); wfile(p1, "hello\n");
    snprintf(p2, sizeof p2, "%s/sub/beta.txt", root); wfile(p2, "world\n");
    snprintf(plink, sizeof plink, "%s/link.txt", root); symlink(p1, plink);
    CFURLRef u1 = furl(p1), u2 = furl(p2), ulink = furl(plink), udir = furl(root);
    CFURLRef umiss = furl("/tmp/F32probe/nope.txt");
    CFURLRef uhttp = CFURLCreateWithString(kCFAllocatorDefault, CFSTR("https://example.com/x"), NULL);
    CFURLRef urootfs = furl("/");

    CFErrorRef e = NULL;
    CFDataRef bm = CFURLCreateBookmarkData(kCFAllocatorDefault, u1, 0, NULL, NULL, &e);
    printf("BM create=%s\n", bm ? "nonnil" : "nil"); errPrint("BM", e); e = NULL;
    CFDataRef bmMin = CFURLCreateBookmarkData(kCFAllocatorDefault, u1, kCFURLBookmarkCreationMinimalBookmarkMask, NULL, NULL, &e);
    printf("BMMIN create=%s\n", bmMin ? "nonnil" : "nil"); errPrint("BMMIN", e); e = NULL;
    CFDataRef bmSuit = CFURLCreateBookmarkData(kCFAllocatorDefault, u1, kCFURLBookmarkCreationSuitableForBookmarkFile, NULL, NULL, &e);
    printf("BMSUIT create=%s\n", bmSuit ? "nonnil" : "nil"); errPrint("BMSUIT", e); e = NULL;
    CFDataRef bmSec = CFURLCreateBookmarkData(kCFAllocatorDefault, u1, kCFURLBookmarkCreationWithSecurityScope, NULL, NULL, &e);
    printf("BMSEC create=%s\n", bmSec ? "nonnil" : "nil"); errPrint("BMSEC", e); e = NULL;
    CFDataRef bmMiss = CFURLCreateBookmarkData(kCFAllocatorDefault, umiss, 0, NULL, NULL, &e);
    printf("BMMISS create=%s\n", bmMiss ? "nonnil" : "nil"); errPrint("BMMISS", e); e = NULL;
    CFURLRef rootURL = furl(root);
    CFDataRef bmRel = CFURLCreateBookmarkData(kCFAllocatorDefault, u2, 0, NULL, rootURL, &e);
    printf("BMREL create=%s\n", bmRel ? "nonnil" : "nil"); errPrint("BMREL", e); e = NULL;
    CFDataRef bmHttp = CFURLCreateBookmarkData(kCFAllocatorDefault, uhttp, 0, NULL, NULL, &e);
    printf("BMHTTP create=%s\n", bmHttp ? "nonnil" : "nil"); errPrint("BMHTTP", e); e = NULL;
    CFDataRef bmDir = CFURLCreateBookmarkData(kCFAllocatorDefault, udir, 0, NULL, NULL, &e);
    CFDataRef bmLink = CFURLCreateBookmarkData(kCFAllocatorDefault, ulink, 0, NULL, NULL, &e);

    Boolean stale = true;
    CFURLRef r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bm, 0, NULL, NULL, &stale, &e);
    urlPrint("RES", r); printf("RES stale=%d\n", stale); errPrint("RES", e); e = NULL; if (r) CFRelease(r);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bmRel, 0, rootURL, NULL, &stale, &e);
    urlPrint("RESREL", r); printf("RESREL stale=%d\n", stale); errPrint("RESREL", e); e = NULL; if (r) CFRelease(r);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bmRel, 0, NULL, NULL, &stale, &e);
    urlPrint("RESRELNIL", r); printf("RESRELNIL stale=%d\n", stale); errPrint("RESRELNIL", e); e = NULL; if (r) CFRelease(r);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bmDir, 0, NULL, NULL, &stale, &e);
    urlPrint("RESDIR", r); printf("RESDIR stale=%d\n", stale); errPrint("RESDIR", e); e = NULL; if (r) CFRelease(r);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bmLink, 0, NULL, NULL, &stale, &e);
    urlPrint("RESLINK", r); printf("RESLINK stale=%d\n", stale); errPrint("RESLINK", e); e = NULL; if (r) CFRelease(r);
    stale = true;
    r = bmHttp ? CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bmHttp, 0, NULL, NULL, &stale, &e) : NULL;
    if (r) { CFStringRef a = CFURLGetString(r); char ab[512] = ""; if (a) CFStringGetCString(a, ab, sizeof ab, kCFStringEncodingUTF8); printf("RESHTTP abs=%s stale=%d\n", ab, stale); }
    else printf("RESHTTP nil stale=%d\n", stale);
    errPrint("RESHTTP", e); e = NULL; if (r) CFRelease(r);

    CFDataRef garb = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)"garbage-data", 12);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, garb, 0, NULL, NULL, &stale, &e);
    printf("RESGARB url=%s stale=%d\n", r ? "nonnil" : "nil", stale); errPrint("RESGARB", e); e = NULL; if (r) CFRelease(r);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, NULL, 0, NULL, NULL, &stale, &e);
    printf("RESNULL url=%s stale=%d\n", r ? "nonnil" : "nil", stale); errPrint("RESNULL", e); e = NULL; if (r) CFRelease(r);
    CFDataRef empty = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)"", 0);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, empty, 0, NULL, NULL, &stale, &e);
    printf("RESEMPTY url=%s stale=%d\n", r ? "nonnil" : "nil", stale); errPrint("RESEMPTY", e); e = NULL; if (r) CFRelease(r);

    char p1r[512]; snprintf(p1r, sizeof p1r, "%s/alpha-renamed.txt", root); rename(p1, p1r);
    stale = false;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bm, 0, NULL, NULL, &stale, &e);
    urlPrint("RESRENAMED", r); printf("RESRENAMED stale=%d\n", stale); errPrint("RESRENAMED", e); e = NULL; if (r) CFRelease(r);
    rename(p1r, p1);
    unlink(p1);
    stale = true;
    r = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bm, 0, NULL, NULL, &stale, &e);
    printf("RESDELETED url=%s stale=%d\n", r ? "nonnil" : "nil", stale); errPrint("RESDELETED", e); e = NULL; if (r) CFRelease(r);
    wfile(p1, "hello\n");

    CFArrayRef keys = CFArrayCreate(kCFAllocatorDefault, (const void *[]){ kCFURLNameKey, kCFURLPathKey, kCFURLIsRegularFileKey, kCFURLIsDirectoryKey }, 4, &kCFTypeArrayCallBacks);
    CFDictionaryRef rp = CFURLCreateResourcePropertiesForKeysFromBookmarkData(kCFAllocatorDefault, keys, bm);
    printf("BMRP dict=%s count=%ld\n", rp ? "nonnil" : "nil", rp ? (long)CFDictionaryGetCount(rp) : -1L);
    if (rp) {
        CFStringRef kk[] = { kCFURLNameKey, kCFURLPathKey, kCFURLIsRegularFileKey, kCFURLIsDirectoryKey };
        const char *kn[] = { "Name", "Path", "IsRegularFile", "IsDirectory" };
        for (int i = 0; i < 4; i++) {
            CFTypeRef v = CFDictionaryGetValue(rp, kk[i]);
            if (!v) { printf("BMRP %s=nil\n", kn[i]); continue; }
            if (CFGetTypeID(v) == CFStringGetTypeID()) { char b[512] = ""; CFStringGetCString(v, b, sizeof b, kCFStringEncodingUTF8); normPath(b); printf("BMRP %s=str:%s\n", kn[i], b); }
            else if (CFGetTypeID(v) == CFBooleanGetTypeID()) printf("BMRP %s=bool:%d\n", kn[i], v == kCFBooleanTrue);
            else printf("BMRP %s=other\n", kn[i]);
        }
        CFRelease(rp);
    }
    CFStringRef one = CFURLCreateResourcePropertyForKeyFromBookmarkData(kCFAllocatorDefault, kCFURLNameKey, bm);
    char ob[256] = ""; if (one) CFStringGetCString(one, ob, sizeof ob, kCFStringEncodingUTF8);
    printf("BMRP1 name=%s\n", one ? ob : "nil"); if (one) CFRelease(one);
    CFStringRef oneBad = CFURLCreateResourcePropertyForKeyFromBookmarkData(kCFAllocatorDefault, CFSTR("BogusKeyXYZ"), bm);
    printf("BMRP1 bogus=%s\n", oneBad ? "nonnil" : "nil"); if (oneBad) CFRelease(oneBad);
    CFStringRef oneGarb = CFURLCreateResourcePropertyForKeyFromBookmarkData(kCFAllocatorDefault, kCFURLNameKey, garb);
    printf("BMRP1 garb=%s\n", oneGarb ? "nonnil" : "nil"); if (oneGarb) CFRelease(oneGarb);
    CFDictionaryRef rpG = CFURLCreateResourcePropertiesForKeysFromBookmarkData(kCFAllocatorDefault, keys, garb);
    printf("BMRP garbDict=%s\n", rpG ? "nonnil" : "nil"); if (rpG) CFRelease(rpG);
    CFDictionaryRef rpNull = CFURLCreateResourcePropertiesForKeysFromBookmarkData(kCFAllocatorDefault, NULL, bm);
    printf("BMRP nullKeysDict=%s\n", rpNull ? "nonnil" : "nil"); if (rpNull) CFRelease(rpNull);

    char pb[512]; snprintf(pb, sizeof pb, "%s/alpha.bookmark", root); CFURLRef ubm = furl(pb);
    Boolean okb = CFURLWriteBookmarkDataToFile(bm, ubm, 0, &e);
    printf("WRBM-UNSUIT ok=%d\n", okb); errPrint("WRBM-UNSUIT", e); e = NULL;
    okb = CFURLWriteBookmarkDataToFile(bmSuit, ubm, 0, &e);
    printf("WRBM ok=%d\n", okb); errPrint("WRBM", e); e = NULL;
    CFDataRef bmF = CFURLCreateBookmarkDataFromFile(kCFAllocatorDefault, ubm, &e);
    printf("BMFROMFILE data=%s\n", bmF ? "nonnil" : "nil"); errPrint("BMFROMFILE", e); e = NULL;
    stale = true;
    r = bmF ? CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, bmF, 0, NULL, NULL, &stale, &e) : NULL;
    urlPrint("RESFROMFILE", r); printf("RESFROMFILE stale=%d\n", stale); errPrint("RESFROMFILE", e); e = NULL; if (r) CFRelease(r);
    if (bmF) CFRelease(bmF);
    CFDataRef bmTxt = CFURLCreateBookmarkDataFromFile(kCFAllocatorDefault, u1, &e);
    printf("BMFROMFILE-TXT data=%s\n", bmTxt ? "nonnil" : "nil"); errPrint("BMFROMFILE-TXT", e); e = NULL; if (bmTxt) CFRelease(bmTxt);
    CFDataRef bmMissF = CFURLCreateBookmarkDataFromFile(kCFAllocatorDefault, umiss, &e);
    printf("BMFROMFILE-MISS data=%s\n", bmMissF ? "nonnil" : "nil"); errPrint("BMFROMFILE-MISS", e); e = NULL; if (bmMissF) CFRelease(bmMissF);
    CFDataRef al = CFURLCreateBookmarkDataFromAliasRecord(kCFAllocatorDefault, garb);
    printf("ALIAS garb=%s\n", al ? "nonnil" : "nil"); if (al) CFRelease(al);
    CFDataRef al2 = CFURLCreateBookmarkDataFromAliasRecord(kCFAllocatorDefault, NULL);
    printf("ALIAS null=%s\n", al2 ? "nonnil" : "nil"); if (al2) CFRelease(al2);
    printf("ALIAS note=resolve-of-alias-garbage crashes host in full context, unpinnable\n");

    printf("SEC file=%d dir=%d miss=%d http=%d null=%d\n",
           CFURLStartAccessingSecurityScopedResource(u1),
           CFURLStartAccessingSecurityScopedResource(udir),
           CFURLStartAccessingSecurityScopedResource(umiss),
           CFURLStartAccessingSecurityScopedResource(uhttp),
           CFURLStartAccessingSecurityScopedResource(NULL));
    CFURLStopAccessingSecurityScopedResource(u1);
    printf("SEC stopped ok\n");

    CFURLRef urls[] = { u1, udir, ulink, umiss, uhttp, urootfs };
    const char *unames[] = { "FILE", "DIR", "LINK", "MISS", "HTTP", "ROOT" };
    CFStringRef rkeys[] = { kCFURLNameKey, kCFURLLocalizedNameKey, kCFURLPathKey, kCFURLCanonicalPathKey, kCFURLIsRegularFileKey, kCFURLIsDirectoryKey, kCFURLIsSymbolicLinkKey, kCFURLIsVolumeKey, kCFURLIsPackageKey, kCFURLIsHiddenKey, kCFURLHasHiddenExtensionKey, kCFURLIsExecutableKey, kCFURLIsReadableKey, kCFURLIsWritableKey, kCFURLFileSizeKey, kCFURLTotalFileSizeKey, kCFURLFileAllocatedSizeKey, kCFURLPreferredIOBlockSizeKey, kCFURLLinkCountKey, kCFURLCreationDateKey, kCFURLContentModificationDateKey, kCFURLContentAccessDateKey, kCFURLAttributeModificationDateKey, kCFURLParentDirectoryURLKey, kCFURLVolumeURLKey, kCFURLFileSecurityKey, kCFURLIsSystemImmutableKey, kCFURLIsUserImmutableKey, kCFURLIsExcludedFromBackupKey, kCFURLFileResourceIdentifierKey, kCFURLVolumeIdentifierKey, kCFURLGenerationIdentifierKey, kCFURLDocumentIdentifierKey, kCFURLAddedToDirectoryDateKey, kCFURLLabelNumberKey, kCFURLLocalizedLabelKey, kCFURLCustomIconKey, kCFURLEffectiveIconKey, kCFURLTagNamesKey, kCFURLQuarantinePropertiesKey, CFSTR("BogusKeyXYZ") };
    const char *kn2[] = { "Name", "LocalizedName", "Path", "CanonicalPath", "IsRegular", "IsDirectory", "IsSymlink", "IsVolume", "IsPackage", "IsHidden", "HasHiddenExt", "IsExecutable", "IsReadable", "IsWritable", "FileSize", "TotalFileSize", "FileAllocatedSize", "PrefIOBlockSize", "LinkCount", "CreationDate", "ContentModDate", "ContentAccessDate", "AttrModDate", "ParentDirURL", "VolumeURL", "FileSecurity", "IsSystemImmutable", "IsUserImmutable", "IsExcludedFromBackup", "FileResourceId", "VolumeId", "GenerationId", "DocumentId", "AddedToDirDate", "LabelNumber", "LocalizedLabel", "CustomIcon", "EffectiveIcon", "TagNames", "QuarantineProps", "Bogus" };
    int nk = (int)(sizeof(rkeys) / sizeof(rkeys[0]));
    for (int u = 0; u < 6; u++) {
        printf("-- %s\n", unames[u]);
        for (int i = 0; i < nk; i++) rpPrint(unames[u], kn2[i], urls[u], rkeys[i]);
    }

    Boolean sok = CFURLSetResourcePropertyForKey(u1, kCFURLIsHiddenKey, kCFBooleanTrue, &e);
    printf("SET hidden=%d\n", sok); errPrint("SET", e); e = NULL;
    CFTypeRef hv = NULL; CFURLCopyResourcePropertyForKey(u1, kCFURLIsHiddenKey, &hv, NULL);
    printf("SET hiddenNow=%d\n", hv == kCFBooleanTrue); if (hv) CFRelease(hv);
    sok = CFURLSetResourcePropertyForKey(u1, kCFURLIsHiddenKey, kCFBooleanFalse, NULL);
    hv = NULL; CFURLCopyResourcePropertyForKey(u1, kCFURLIsHiddenKey, &hv, NULL);
    printf("SET unhidden ok=%d now=%d\n", sok, hv == kCFBooleanTrue); if (hv) CFRelease(hv);
    long long big = 999;
    CFNumberRef bignum = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &big);
    sok = CFURLSetResourcePropertyForKey(u1, kCFURLFileSizeKey, bignum, &e);
    printf("SET readonlyFileSize=%d\n", sok); errPrint("SETRO", e); e = NULL; CFRelease(bignum);
    sok = CFURLSetResourcePropertyForKey(umiss, kCFURLIsHiddenKey, kCFBooleanTrue, &e);
    printf("SETMISS=%d\n", sok); errPrint("SETMISS", e); e = NULL;
    sok = CFURLSetResourcePropertyForKey(uhttp, kCFURLIsHiddenKey, kCFBooleanTrue, &e);
    printf("SETHTTP=%d\n", sok); errPrint("SETHTTP", e); e = NULL;

    CFMutableDictionaryRef sd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(sd, kCFURLIsHiddenKey, kCFBooleanTrue);
    sok = CFURLSetResourcePropertiesForKeys(u1, sd, &e);
    printf("SETPLURAL file=%d\n", sok); errPrint("SETPLURAL", e); e = NULL;
    CFURLSetResourcePropertyForKey(u1, kCFURLIsHiddenKey, kCFBooleanFalse, NULL);
    sok = CFURLSetResourcePropertiesForKeys(umiss, sd, &e);
    printf("SETPLURAL miss=%d\n", sok); errPrint("SETPLURAL", e); e = NULL;
    if (e) { /* already released */ }
    CFRelease(sd);

    CFURLSetTemporaryResourcePropertyForKey(u1, CFSTR("com.example.temp"), CFSTR("tempval"));
    CFTypeRef tv = NULL; Boolean tok = CFURLCopyResourcePropertyForKey(u1, CFSTR("com.example.temp"), &tv, NULL);
    char tb[128] = ""; if (tv && CFGetTypeID(tv) == CFStringGetTypeID()) CFStringGetCString(tv, tb, sizeof tb, kCFStringEncodingUTF8);
    printf("TEMP ok=%d val=%s\n", tok, tv ? tb : "nil"); if (tv) CFRelease(tv);
    CFURLClearResourcePropertyCacheForKey(u1, CFSTR("com.example.temp"));
    tv = NULL; tok = CFURLCopyResourcePropertyForKey(u1, CFSTR("com.example.temp"), &tv, NULL);
    printf("TEMP afterClear ok=%d val=%s\n", tok, tv ? "nonnil" : "nil"); if (tv) CFRelease(tv);
    CFURLSetTemporaryResourcePropertyForKey(u1, CFSTR("com.example.temp2"), CFSTR("v2"));
    CFURLClearResourcePropertyCache(u1);
    tv = NULL; tok = CFURLCopyResourcePropertyForKey(u1, CFSTR("com.example.temp2"), &tv, NULL);
    printf("TEMP afterClearAll ok=%d val=%s\n", tok, tv ? "nonnil" : "nil"); if (tv) CFRelease(tv);

    CFArrayRef ckeys = CFArrayCreate(kCFAllocatorDefault, (const void *[]){ kCFURLNameKey, kCFURLFileSizeKey, CFSTR("BogusKeyXYZ") }, 3, &kCFTypeArrayCallBacks);
    CFDictionaryRef dd = CFURLCopyResourcePropertiesForKeys(umiss, ckeys, &e);
    printf("CPPMISS dict=%s\n", dd ? "nonnil" : "nil"); errPrint("CPPMISS", e); e = NULL; if (dd) CFRelease(dd);
    dd = CFURLCopyResourcePropertiesForKeys(uhttp, ckeys, &e);
    printf("CPPHTTP dict=%s count=%ld\n", dd ? "nonnil" : "nil", dd ? (long)CFDictionaryGetCount(dd) : -1L); errPrint("CPPHTTP", e); e = NULL; if (dd) CFRelease(dd);
    dd = CFURLCopyResourcePropertiesForKeys(u1, ckeys, &e);
    printf("CPPFILE dict=%s count=%ld\n", dd ? "nonnil" : "nil", dd ? (long)CFDictionaryGetCount(dd) : -1L); errPrint("CPPFILE", e); e = NULL; if (dd) CFRelease(dd);
    dd = CFURLCopyResourcePropertiesForKeys(u1, NULL, &e);
    printf("CPPNULLKEYS dict=%s\n", dd ? "nonnil" : "nil"); errPrint("CPPNULLKEYS", e); e = NULL; if (dd) CFRelease(dd);

    struct F32FSRef ref1, ref2;
    memset(&ref1, 0, sizeof ref1); memset(&ref2, 0, sizeof ref2);
    Boolean fg1 = CFURLGetFSRef(u1, (struct FSRef *)&ref1);
    Boolean fg2 = CFURLGetFSRef(u1, (struct FSRef *)&ref2);
    printf("FSREF get=%d get2=%d equal=%d\n", fg1, fg2, memcmp(&ref1, &ref2, sizeof ref1) == 0);
    CFURLRef fu = fg1 ? CFURLCreateFromFSRef(kCFAllocatorDefault, (struct FSRef *)&ref1) : NULL;
    urlPrint("FSREF url", fu); if (fu) CFRelease(fu);
    printf("FSREF http=%d null=%d miss=%d dir=%d\n",
           CFURLGetFSRef(uhttp, (struct FSRef *)&ref1),
           CFURLGetFSRef(NULL, (struct FSRef *)&ref1),
           CFURLGetFSRef(umiss, (struct FSRef *)&ref1),
           CFURLGetFSRef(udir, (struct FSRef *)&ref1));
    struct F32FSRef zref; memset(&zref, 0, sizeof zref);
    CFURLRef zu = CFURLCreateFromFSRef(kCFAllocatorDefault, (struct FSRef *)&zref);
    printf("FSREF zero url=%s\n", zu ? "nonnil" : "nil"); if (zu) CFRelease(zu);

    if (bm) CFRelease(bm);
    if (bmMin) CFRelease(bmMin);
    if (bmSuit) CFRelease(bmSuit);
    if (bmSec) CFRelease(bmSec);
    if (bmMiss) CFRelease(bmMiss);
    if (bmRel) CFRelease(bmRel);
    if (bmHttp) CFRelease(bmHttp);
    if (bmDir) CFRelease(bmDir);
    if (bmLink) CFRelease(bmLink);
    CFRelease(garb); CFRelease(empty); CFRelease(keys); CFRelease(ckeys);
    CFRelease(u1); CFRelease(u2); CFRelease(ulink); CFRelease(udir); CFRelease(umiss); CFRelease(uhttp); CFRelease(urootfs); CFRelease(rootURL);
    return 0;
}
