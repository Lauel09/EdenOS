/*
 * cftest - prove CoreFoundation can parse an XML property list in the guest.
 *
 * D9a gate for the Apple launchctl port: launchctl reads its jobs from XML
 * plists through CFPropertyListCreateWithData(), so this test exercises the
 * same public path with an embedded document.  It exits nonzero on any
 * failure and prints:
 *
 *     CF-PLIST-OK <string> <integer>
 */

#include <CoreFoundation/CoreFoundation.h>

#include <stdio.h>
#include <string.h>

static const char kPlist[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "  <key>CFTestString</key>\n"
    "  <string>ravynos-d9a</string>\n"
    "  <key>CFTestInteger</key>\n"
    "  <integer>42</integer>\n"
    "</dict>\n"
    "</plist>\n";

static void print_error(CFErrorRef error)
{
    if (error == NULL) {
        fprintf(stderr, "cftest: parse failed without an error\n");
        return;
    }

    CFStringRef description = CFErrorCopyDescription(error);
    char buffer[512];

    if (description != NULL &&
        CFStringGetCString(description, buffer, sizeof(buffer),
                           kCFStringEncodingUTF8)) {
        fprintf(stderr, "cftest: %s\n", buffer);
    } else {
        fprintf(stderr, "cftest: CFError domain %ld code %ld\n",
                (long)CFErrorGetDomain(error), (long)CFErrorGetCode(error));
    }
    if (description != NULL) {
        CFRelease(description);
    }
}

int main(void)
{
    CFDataRef data;
    CFPropertyListRef plist;
    CFErrorRef error = NULL;
    CFStringRef string;
    CFNumberRef number;
    char string_buffer[256];
    long long integer_value;
    int status = 1;

    data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)kPlist,
                        (CFIndex)strlen(kPlist));
    if (data == NULL) {
        fprintf(stderr, "cftest: CFDataCreate failed\n");
        return 1;
    }

    plist = CFPropertyListCreateWithData(kCFAllocatorDefault, data,
                                         kCFPropertyListImmutable, NULL,
                                         &error);
    CFRelease(data);
    if (plist == NULL) {
        print_error(error);
        if (error != NULL) {
            CFRelease(error);
        }
        return 1;
    }
    if (error != NULL) {
        CFRelease(error);
    }

    if (CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
        fprintf(stderr, "cftest: top-level object is not a dictionary\n");
        goto out;
    }

    string = (CFStringRef)CFDictionaryGetValue(
        (CFDictionaryRef)plist, CFSTR("CFTestString"));
    if (string == NULL || CFGetTypeID(string) != CFStringGetTypeID()) {
        fprintf(stderr, "cftest: CFTestString is missing or not a string\n");
        goto out;
    }
    if (!CFStringGetCString(string, string_buffer, sizeof(string_buffer),
                            kCFStringEncodingUTF8)) {
        fprintf(stderr, "cftest: CFTestString is not valid UTF-8\n");
        goto out;
    }

    number = (CFNumberRef)CFDictionaryGetValue(
        (CFDictionaryRef)plist, CFSTR("CFTestInteger"));
    if (number == NULL || CFGetTypeID(number) != CFNumberGetTypeID()) {
        fprintf(stderr, "cftest: CFTestInteger is missing or not a number\n");
        goto out;
    }
    if (!CFNumberGetValue(number, kCFNumberLongLongType, &integer_value)) {
        fprintf(stderr, "cftest: CFTestInteger cannot be read as an integer\n");
        goto out;
    }

    if (strcmp(string_buffer, "ravynos-d9a") != 0) {
        fprintf(stderr, "cftest: unexpected string '%s'\n", string_buffer);
        goto out;
    }
    if (integer_value != 42) {
        fprintf(stderr, "cftest: unexpected integer %lld\n", integer_value);
        goto out;
    }

    printf("CF-PLIST-OK %s %lld\n", string_buffer, integer_value);
    status = 0;

out:
    CFRelease(plist);
    return status;
}
