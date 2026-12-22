/*
 * SPDX-License-Identifier: MPL-2.0
 * F58 differential probe: private-but-declared CoreFoundation surface.
 * Host golden: F58-cf-private.host.txt (two identical host runs).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern CFIndex CFUniCharCompatibilityDecompose(uint32_t *chars, CFIndex length, CFIndex maxBufferLength);
extern CFIndex CFUniCharDecomposeCharacter(uint32_t character, uint32_t *convertedChars, CFIndex maxBufferLength);
extern const CFStringRef _kCFStreamPropertyFileNativeHandle;

static void unichar_sweep(void) {
    uint32_t buf[64], check[64];
    long examined = 0, converted = 0, notFullyDecomposed = 0, notIdempotent = 0, overflow = 0;
    for (uint32_t cp = 0; cp <= 0x10FFFF; cp++) {
        if (cp >= 0xD800 && cp <= 0xDFFF) continue;
        examined++;
        buf[0] = cp;
        CFIndex n = CFUniCharCompatibilityDecompose(buf, 1, 32);
        if (n == 0) { overflow++; continue; }
        if (n == 1 && buf[0] == cp) continue;
        converted++;
        int full = 1;
        for (CFIndex i = 0; i < n; i++) {
            CFIndex m = CFUniCharDecomposeCharacter(buf[i], check, 32);
            if (!(m == 0 || (m == 1 && check[0] == buf[i]))) full = 0;
        }
        if (!full && ++notFullyDecomposed <= 8) {
            printf("not-fully-decomposed U+%04X:", cp);
            for (CFIndex i = 0; i < n; i++) printf(" U+%04X", buf[i]);
            printf("\n");
        }
        uint32_t again[64];
        memcpy(again, buf, (size_t)n * 4);
        CFIndex m = CFUniCharCompatibilityDecompose(again, n, 32);
        if (!(m == n && memcmp(again, buf, (size_t)n * 4) == 0)) {
            if (++notIdempotent <= 8) printf("not-idempotent U+%04X\n", cp);
        }
    }
    printf("unichar examined=%ld overflow=%ld not-fully-decomposed=%ld not-idempotent=%ld\n",
           examined, overflow, notFullyDecomposed, notIdempotent);

    static const uint32_t stable[] = {
        0x00A0, 0x00A8, 0x00C5, 0x00E5, 0x01C4, 0x01C6, 0x01F0, 0x02B0,
        0x0958, 0x0F73, 0x0F77, 0x1E9B, 0x1F82, 0x2126, 0x212A, 0x212B,
        0x2163, 0x2474, 0x3131, 0x33C2, 0xFB2C, 0xF900, 0xFA0C, 0xAC01,
        0xAC00, 0x2F800, 0x1D15E, 0x1D400, 0x1EE00,
    };
    for (size_t i = 0; i < sizeof(stable) / sizeof(stable[0]); i++) {
        buf[0] = stable[i];
        CFIndex n = CFUniCharCompatibilityDecompose(buf, 1, 32);
        printf("stable U+%04X n=%ld:", stable[i], (long)n);
        for (CFIndex j = 0; j < n; j++) printf(" U+%04X", buf[j]);
        printf("\n");
    }

    static const CFIndex caps[] = {0, 1, 2, 3, 4};
    for (size_t c = 0; c < sizeof(caps) / sizeof(caps[0]); c++) {
        uint32_t b[64];
        b[0] = 0x00A8;
        for (int i = 1; i < 64; i++) b[i] = 0;
        CFIndex n = CFUniCharCompatibilityDecompose(b, 1, caps[c]);
        printf("cap %ld -> n=%ld out=U+%04X U+%04X\n", (long)caps[c], (long)n, b[0], b[1]);
    }
}

static void native_handle_probe(void) {
    char path[] = "/tmp/F58-native-handle.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("native-handle no-temp-file\n"); return; }
    write(fd, "abc", 3);
    lseek(fd, 0, SEEK_SET);
    close(fd);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CFReadStreamRef s = CFReadStreamCreateWithFile(NULL, url);
    Boolean opened = CFReadStreamOpen(s);
    CFTypeRef v = CFReadStreamCopyProperty(s, _kCFStreamPropertyFileNativeHandle);
    printf("native-handle key=%s opened=%d type=%s\n",
           _kCFStreamPropertyFileNativeHandle ? "nonnull" : "null", opened ? 1 : 0,
           !v ? "NULL" : (CFGetTypeID(v) == CFDataGetTypeID() ? "CFData" : "other"));
    if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
        CFDataRef d = (CFDataRef)v;
        int nfd = -1;
        if (CFDataGetLength(d) == sizeof(nfd)) memcpy(&nfd, CFDataGetBytePtr(d), sizeof(nfd));
        printf("native-handle data len=%ld fdvalid=%d\n", (long)CFDataGetLength(d),
               nfd >= 0 && fcntl(nfd, F_GETFD) != -1);
    }
    if (v) CFRelease(v);
    CFReadStreamClose(s);
    CFRelease(s);
    CFRelease(url);
    unlink(path);
}

int main(void) {
    unichar_sweep();
    native_handle_probe();
    return 0;
}
