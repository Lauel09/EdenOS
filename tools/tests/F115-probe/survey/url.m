// SPDX-License-Identifier: MPL-2.0
// CF-only survey: CFURL parsing/components/escapes/relative resolution.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static void dump(const char *tag, CFURLRef u) {
    if (!u) { printf("%s NULL\n", tag); return; }
    CFStringRef s = CFURLGetString(u);
    char buf[512] = {0};
    if (s) CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s [%s]", tag, buf);
    CFStringRef parts[6] = { CFURLCopyScheme(u), CFURLCopyHostName(u), CFURLCopyPath(u),
        CFURLCopyQueryString(u, NULL), CFURLCopyFragment(u, NULL), CFURLCopyResourceSpecifier(u) };
    const char *labels[6] = { "scheme", "host", "path", "query", "frag", "res" };
    for (int i = 0; i < 6; i++) {
        char b2[256] = "(null)";
        if (parts[i]) { CFStringGetCString(parts[i], b2, sizeof(b2), kCFStringEncodingUTF8); CFRelease(parts[i]); }
        printf(" %s=[%s]", labels[i], b2);
    }
    printf(" dir=%d\n", (int)CFURLHasDirectoryPath(u));
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *strs[] = {
        "https://user:pw@example.com:8080/a/b/../c?q=1&r=hello%20world#frag",
        "http://[2001:db8::1]:81/x",
        "file:///tmp/a%20b.txt",
        "/just/a/path",
        "relative/path",
        "?query-only",
        "#frag-only",
        "",
        "ht tp://bad url",
        "http://exa mple.com/",
        "http://example.com/%zz",
        "http://example.com/%41",
        "mailto:a@b.c",
        "data:text/plain;base64,SGVsbG8=",
        "http://example.com",
        "http://example.com/",
        "file:/tmp/x",
        "file://localhost/tmp/x",
        "//host/path",
    };
    for (unsigned i = 0; i < sizeof(strs)/sizeof(strs[0]); i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, strs[i], kCFStringEncodingUTF8);
        CFURLRef u = CFURLCreateWithString(NULL, s, NULL);
        char tag[32]; snprintf(tag, sizeof(tag), "u%02u", i);
        dump(tag, u);
        if (u) CFRelease(u);
        CFRelease(s);
    }

    CFURLRef base = CFURLCreateWithString(NULL, CFSTR("https://ex.com/a/b/c"), NULL);
    const char *rels[] = { "../up", "./here", "/root", "d", "?q", "#f", "", "//other/x" };
    for (unsigned i = 0; i < sizeof(rels)/sizeof(rels[0]); i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, rels[i], kCFStringEncodingUTF8);
        CFURLRef r = CFURLCreateWithString(NULL, s, base);
        CFURLRef abs = r ? CFURLCopyAbsoluteURL(r) : NULL;
        char tag[32]; snprintf(tag, sizeof(tag), "rel%u", i);
        dump(tag, abs);
        if (abs) CFRelease(abs);
        if (r) CFRelease(r);
        CFRelease(s);
    }
    CFRelease(base);

    CFURLRef f = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/tmp/dir/sub/file.tar.gz", strlen("/tmp/dir/sub/file.tar.gz"), false);
    dump("fs", f);
    CFStringRef last = CFURLCopyLastPathComponent(f);
    CFStringRef ext = CFURLCopyPathExtension(f);
    char b1[128] = "(null)", b2[128] = "(null)";
    if (last) { CFStringGetCString(last, b1, sizeof(b1), kCFStringEncodingUTF8); CFRelease(last); }
    if (ext) { CFStringGetCString(ext, b2, sizeof(b2), kCFStringEncodingUTF8); CFRelease(ext); }
    printf("file last=[%s] ext=[%s]\n", b1, b2);
    CFURLRef app = CFURLCreateCopyAppendingPathComponent(NULL, f, CFSTR("x y.txt"), false);
    dump("append", app);
    CFURLRef del = CFURLCreateCopyDeletingLastPathComponent(NULL, f);
    dump("dellast", del);
    CFURLRef delext = CFURLCreateCopyDeletingPathExtension(NULL, f);
    dump("delext", delext);
    CFURLRef appext = CFURLCreateCopyAppendingPathExtension(NULL, f, CFSTR("zz"));
    dump("appendext", appext);
    UInt8 fsbuf[256];
    Boolean fsok = CFURLGetFileSystemRepresentation(f, true, fsbuf, sizeof(fsbuf));
    printf("fsrep %d [%s]\n", fsok, fsbuf);
    if (app) CFRelease(app);
    if (del) CFRelease(del);
    if (delext) CFRelease(delext);
    if (appext) CFRelease(appext);
    CFRelease(f);

    CFStringRef raw = CFSTR("a b/c?d=e&f#g%h");
    CFStringRef esc = CFURLCreateStringByAddingPercentEscapes(NULL, raw, CFSTR("/?=&"), CFSTR("#%"), kCFStringEncodingUTF8);
    char eb[256] = "(null)";
    if (esc) { CFStringGetCString(esc, eb, sizeof(eb), kCFStringEncodingUTF8); CFRelease(esc); }
    printf("escape [%s]\n", eb);
    CFStringRef unesc = CFURLCreateStringByReplacingPercentEscapes(NULL, CFSTR("a%20b%2Fc%zz%41"), CFSTR(""));
    char ub[256] = "(null)";
    if (unesc) { CFStringGetCString(unesc, ub, sizeof(ub), kCFStringEncodingUTF8); CFRelease(unesc); }
    printf("unescape [%s]\n", ub);
    CFStringRef unesc2 = CFURLCreateStringByReplacingPercentEscapesUsingEncoding(NULL, CFSTR("a%20b%41"), CFSTR(""), kCFStringEncodingUTF8);
    char ub2[256] = "(null)";
    if (unesc2) { CFStringGetCString(unesc2, ub2, sizeof(ub2), kCFStringEncodingUTF8); CFRelease(unesc2); }
    printf("unescapeEnc [%s]\n", ub2);

    CFURLRef hfs = CFURLCreateWithFileSystemPath(NULL, CFSTR(":a:b"), kCFURLHFSPathStyle, false);
    dump("hfs", hfs);
    if (hfs) CFRelease(hfs);
    CFURLRef posix = CFURLCreateWithFileSystemPath(NULL, CFSTR("/x/y/"), kCFURLPOSIXPathStyle, true);
    dump("posixdir", posix);
    if (posix) CFRelease(posix);
    return 0;
}
