// SPDX-License-Identifier: MPL-2.0
/* B77 probe: SecCodeSetDetachedSignature (SPI, SecCodePriv.h). Pins the
 * argument errors, the reference-count behavior, and the SuperBlob structure
 * check for EmbeddedSignatureBlob and DetachedSignatureBlob inputs. Only
 * stable values are printed (status codes, retain counts, booleans).
 * Host golden: tools/tests/B77-probe.host.txt (two identical runs). */
#include <Security/SecCode.h>
#include <Security/SecStaticCode.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

extern OSStatus SecCodeSetDetachedSignature(SecStaticCodeRef code, CFDataRef signature, SecCSFlags flags);

#if defined(__arm64__)
#define NATIVE_CPU 0x0100000cu
#define OTHER_CPU  0x01000007u
#else
#define NATIVE_CPU 0x01000007u
#define OTHER_CPU  0x0100000cu
#endif

static void put32(unsigned char *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static CFDataRef make_cc0(unsigned length, unsigned count, unsigned ixType, unsigned ixOff, unsigned subMagic, unsigned subLen) {
    unsigned char b[64];
    memset(b, 0, sizeof b);
    put32(b, 0xfade0cc0); put32(b + 4, length); put32(b + 8, count);
    if (count > 0) { put32(b + 12, ixType); put32(b + 16, ixOff); }
    if (subMagic && ixOff + 8 <= sizeof b) { put32(b + ixOff, subMagic); put32(b + ixOff + 4, subLen); }
    return CFDataCreate(NULL, b, length <= sizeof b ? length : sizeof b);
}

static CFDataRef make_cc1(unsigned archType, bool withGlobal) {
    unsigned char b[64];
    memset(b, 0, sizeof b);
    unsigned count = withGlobal ? 2 : 1;
    unsigned len = 12 + 8 * count + 12 * count;
    put32(b, 0xfade0cc1); put32(b + 4, len); put32(b + 8, count);
    unsigned off = 12 + 8 * count;
    put32(b + 12, archType); put32(b + 16, off);
    put32(b + off, 0xfade0cc0); put32(b + off + 4, 12); put32(b + off + 8, 0);
    off += 12;
    if (withGlobal) {
        put32(b + 20, 0); put32(b + 24, off);
        put32(b + off, 0xfade0cc0); put32(b + off + 4, 12); put32(b + off + 8, 0);
    }
    return CFDataCreate(NULL, b, len);
}

int main(void) {
    OSStatus st;
    CFURLRef url = CFURLCreateWithFileSystemPath(NULL, CFSTR("/bin/ls"), kCFURLPOSIXPathStyle, false);
    SecStaticCodeRef code = NULL;
    st = SecStaticCodeCreateWithPath(url, 0, &code);
    printf("create ls st=%d code=%d\n", (int)st, code != NULL);

    unsigned char raw[4] = {'a', 'b', 'c', 'd'};
    CFDataRef d = CFDataCreate(NULL, raw, 4);
    printf("garbage4 st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    d = make_cc0(12, 0, 0, 0, 0, 0);
    printf("cc0 empty st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    printf("rc after set=%ld\n", (long)CFGetRetainCount(d));
    printf("cc0 empty again st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    printf("rc after set again=%ld\n", (long)CFGetRetainCount(d));
    st = SecCodeSetDetachedSignature(code, NULL, 0);
    printf("clear st=%d rc=%ld\n", (int)st, (long)CFGetRetainCount(d));
    st = SecCodeSetDetachedSignature(code, NULL, 0);
    printf("clear again st=%d rc=%ld\n", (int)st, (long)CFGetRetainCount(d));
    printf("flags -1 st=%d\n", (int)SecCodeSetDetachedSignature(code, d, (SecCSFlags)-1));
    printf("flags 2 st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 2));
    printf("rc after flag errors=%ld\n", (long)CFGetRetainCount(d));
    CFRelease(d);

    d = make_cc0(12, 1, 0, 0, 0, 0);
    printf("cc0 len12 count1 st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    d = make_cc0(20, 1, 0, 20, 0, 0);
    printf("cc0 len20 ix20 st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    d = make_cc0(28, 1, 0, 20, 0xfade0c02, 8);
    printf("cc0 len28 ok st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    d = make_cc0(28, 1, 0, 22, 0xfade0c02, 8);
    printf("cc0 len28 ix22 st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    d = make_cc0(20, 1, 0, 0, 0, 0);
    printf("cc0 null slot st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);

    d = make_cc1(NATIVE_CPU, true);
    printf("cc1 native+global st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    d = make_cc1(OTHER_CPU, true);
    printf("cc1 other+global st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    d = make_cc1(NATIVE_CPU, false);
    printf("cc1 native only st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
    CFRelease(d);
    {
        unsigned char b[64];
        memset(b, 0, sizeof b);
        put32(b, 0xfade0cc1); put32(b + 4, 44); put32(b + 8, 2);
        put32(b + 12, NATIVE_CPU); put32(b + 16, 28);
        put32(b + 20, 0); put32(b + 24, 40);
        put32(b + 28, 0xfade0c02); put32(b + 32, 12); put32(b + 36, 0);
        put32(b + 40, 0xfade0cc0); put32(b + 44, 12); put32(b + 48, 0);
        d = CFDataCreate(NULL, b, 52);
        printf("cc1 bad sub magic st=%d\n", (int)SecCodeSetDetachedSignature(code, d, 0));
        CFRelease(d);
    }

    printf("null code st=%d\n", (int)SecCodeSetDetachedSignature(NULL, NULL, 0));
    d = make_cc0(12, 0, 0, 0, 0, 0);
    printf("null code data st=%d\n", (int)SecCodeSetDetachedSignature(NULL, d, 0));
    printf("null code flags st=%d\n", (int)SecCodeSetDetachedSignature(NULL, NULL, 1));
    CFRelease(d);

    SecCodeRef dyn = NULL;
    st = SecCodeCopySelf(0, &dyn);
    printf("copyself st=%d dyn=%d\n", (int)st, dyn != NULL);
    printf("dyn null st=%d\n", (int)SecCodeSetDetachedSignature((SecStaticCodeRef)dyn, NULL, 0));
    d = make_cc0(12, 0, 0, 0, 0, 0);
    printf("dyn cc0 st=%d\n", (int)SecCodeSetDetachedSignature((SecStaticCodeRef)dyn, d, 0));
    CFRelease(d);
    d = make_cc1(NATIVE_CPU, true);
    printf("dyn cc1 st=%d\n", (int)SecCodeSetDetachedSignature((SecStaticCodeRef)dyn, d, 0));
    if (dyn) CFRelease(dyn);
    printf("after dyn release rc=%ld\n", (long)CFGetRetainCount(d));
    CFRelease(d);

    if (code) CFRelease(code);
    CFRelease(url);
    return 0;
}
