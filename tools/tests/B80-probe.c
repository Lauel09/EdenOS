// SPDX-License-Identifier: MPL-2.0
/* B80 probe: SecFrameworkIsDNSName, SecFrameworkIsIPAddress,
 * SecFrameworkCopyIPAddressData. Deterministic output only. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

extern bool SecFrameworkIsDNSName(CFStringRef string);
extern bool SecFrameworkIsIPAddress(CFStringRef string);
extern CFDataRef SecFrameworkCopyIPAddressData(CFStringRef string);

static void
print_string(CFStringRef s)
{
    char buf[1024];
    if (s == NULL) {
        fputs("<null>", stdout);
        return;
    }
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        fputs("<unconvertible>", stdout);
        return;
    }
    for (const unsigned char *p = (const unsigned char *)buf; *p; p++) {
        if (*p == '\\' || *p == '"')
            printf("\\%c", *p);
        else if (*p >= 0x20 && *p < 0x7f)
            putchar(*p);
        else
            printf("\\x%02x", *p);
    }
}

static void
print_data(CFDataRef d)
{
    if (d == NULL) {
        putchar('-');
        return;
    }
    const UInt8 *p = CFDataGetBytePtr(d);
    for (CFIndex i = 0; i < CFDataGetLength(d); i++)
        printf("%02x", p[i]);
}

static void
print_cstr(const char *s)
{
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '\\' || *p == '"')
            printf("\\%c", *p);
        else if (*p >= 0x20 && *p < 0x7f)
            putchar(*p);
        else
            printf("\\x%02x", *p);
    }
}

static void
probe(const char *utf8)
{
    CFStringRef s = CFStringCreateWithCString(NULL, utf8,
        kCFStringEncodingUTF8);
    if (s == NULL) {
        printf("skip \"");
        print_cstr(utf8);
        printf("\" (no CFString)\n");
        return;
    }
    fputs("dns \"", stdout);
    print_cstr(utf8);
    printf("\" -> %d\n", SecFrameworkIsDNSName(s) ? 1 : 0);
    fputs("ip \"", stdout);
    print_cstr(utf8);
    printf("\" -> %d\n", SecFrameworkIsIPAddress(s) ? 1 : 0);
    fputs("data \"", stdout);
    print_cstr(utf8);
    fputs("\" -> ", stdout);
    CFDataRef d = SecFrameworkCopyIPAddressData(s);
    print_data(d);
    putchar('\n');
    if (d)
        CFRelease(d);
    CFRelease(s);
}

int
main(void)
{
    static const char *vectors[] = {
        "", "a", ".", "..", "....",
        "0.0.0.0", "1.2.3.4", "255.255.255.255", "162.159.132.53",
        "256.1.1.1", "1.2.3", "1.2.3.4.5", "1..2.3", "1.2.3.", ".1.2.3",
        "-1.2.3.4", "1.2.3.256", "01.02.03.04", "1.2.3.04", "999.1.1.1",
        "1.2.3.4 ", " 1.2.3.4", "1.2.3.a", "1.2.3.4\n", "1111.1.1.1",
        "111.111.111.111",
        "::", "::1", "1::", "2001:db8::1", "fe80::1", "::ffff:1.2.3.4",
        "[::1]", "[2001:db8::1]", "1:2:3:4:5:6:7:8", "::2:3:4:5:6:7:8",
        "1:2:3:4:5:6:7::", "FFFF::1", "abcd::1", "[::]", "[]", "[::1",
        "::1]", ":::", "1::2::3", "gggg::1", "1:2:3", "12345::",
        "fe80::1%en0", " ::1", "::1 ", "0:0:0:0:0:0:0:0",
        "1:2:3:4:5:6:7:8:9", "00001:2:3:4:5:6:7:8",
        "example.com", "localhost", "www.example.com", "a.b",
        "xn--bcher-kva.example", "*", "*.example.com", "a-b.example.com",
        "a--b.com", "1example.com", "example1.com", "ex_ample.com",
        "-example.com", "example-.com", "example.com.", "example..com",
        "127.0.0.1", "example.123", "a.1a", "*.*", "b\xc3\xbc" "cher.example",
        "sample_host.example.com",
        "_", "_.com", "_a.com", "a_.com", "a_b.com", "a._b.com", "a.b_",
        "a._", "_._", "a-_.com", "a._-.com", "1_2.com", "_1.com",
        "a_.1", "a.1_", "a*_b.com", "_*.com", "a_.b_.c", "a._1",
        "a_.-b", "a-._b", "a__b", "a. _b",
        "a_-.com", "a._b", "*_", "_.*", "-_a.com", "a._-_b",
    };
    char big[300];

    for (size_t i = 0; i < sizeof(vectors) / sizeof(vectors[0]); i++)
        probe(vectors[i]);

    printf("ip <null> -> %d\n", SecFrameworkIsIPAddress(NULL) ? 1 : 0);
    CFDataRef nd = SecFrameworkCopyIPAddressData(NULL);
    printf("data <null> -> ");
    print_data(nd);
    putchar('\n');

    memset(big, 'a', 63);
    strcpy(big + 63, ".com");
    probe(big);
    memset(big, 'a', 64);
    strcpy(big + 64, ".com");
    probe(big);
    for (int i = 0; i < 127; i++) {
        big[2 * i] = 'a';
        big[2 * i + 1] = '.';
    }
    big[254] = 'a';
    big[255] = 0;
    probe(big);
    big[254] = 'a';
    big[255] = 'a';
    big[256] = 0;
    probe(big);
    return 0;
}
