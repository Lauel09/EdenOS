// SPDX-License-Identifier: MPL-2.0
/* B80: SecFrameworkIsDNSName, SecFrameworkIsIPAddress and
 * SecFrameworkCopyIPAddressData. Behavior is pinned by the host probe
 * tools/tests/B80-probe.c: RFC 1035 name syntax (255/63 length limits,
 * '*' allowed as a letter, last label needs a letter) and the address
 * parsers (IPv4 7..15 chars, four atoi fields <= 255; IPv6 2..41 chars,
 * optional brackets, 3..8 colon fields, one '::' expansion, fields longer
 * than 4 hex digits are ignored, result must be 16 bytes). */
#include "SecEden.h"
#include "Security.h"
#include <string.h>

static bool
b80_ascii(CFStringRef s, char *buf, size_t size)
{
    CFIndex n = CFStringGetLength(s);
    if (s == NULL || n <= 0 || (size_t)n >= size)
        return false;
    if (!CFStringGetCString(s, buf, (CFIndex)size, kCFStringEncodingUTF8))
        return false;
    /* Non-ASCII or embedded NUL: the code-unit count and the byte count
     * differ, and the host rejects both through its character sets. */
    return (CFIndex)strlen(buf) == n;
}

static bool
b80_ipv4(CFStringRef s, CFDataRef *out)
{
    CFIndex n = CFStringGetLength(s);
    if (n < 7 || n > 15)
        return false;
    char buf[32];
    if (!b80_ascii(s, buf, sizeof(buf)))
        return false;

    uint8_t octets[4];
    unsigned value = 0;
    bool have_digit = false;
    int parts = 0;
    for (const char *p = buf;; p++) {
        if (*p >= '0' && *p <= '9') {
            value = value * 10 + (unsigned)(*p - '0');
            if (value > 255)
                return false;
            have_digit = true;
        } else if (*p == '.' || *p == '\0') {
            if (parts == 4)
                return false;
            octets[parts++] = have_digit ? (uint8_t)value : 0;
            value = 0;
            have_digit = false;
            if (*p == '\0')
                break;
        } else {
            return false;
        }
    }
    if (parts != 4)
        return false;
    if (out)
        *out = CFDataCreate(NULL, octets, sizeof(octets));
    return true;
}

static bool
b80_ipv6(CFStringRef s, CFDataRef *out)
{
    CFIndex n = CFStringGetLength(s);
    if (n < 2 || n > 41)
        return false;
    char buf[64];
    if (!b80_ascii(s, buf, sizeof(buf)))
        return false;

    const char *p = buf;
    size_t len = strlen(buf);
    if (len >= 2 && p[0] == '[' && p[len - 1] == ']') {
        p++;
        len -= 2;
    }

    char text[64];
    size_t i;
    for (i = 0; i < len; i++) {
        char c = p[i];
        if (c >= 'a' && c <= 'f')
            c = (char)(c - 'a' + 'A');
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || c == ':'))
            return false;
        text[i] = c;
    }
    text[len] = '\0';

    int fields = 1;
    for (i = 0; i < len; i++)
        if (text[i] == ':')
            fields++;
    if (fields < 3 || fields > 8)
        return false;

    uint8_t data[16];
    size_t total = 0;
    const char *field = text;
    for (int f = 0; f < fields; f++) {
        const char *end = strchr(field, ':');
        size_t flen = end ? (size_t)(end - field) : strlen(field);
        if (flen == 0) {
            int zeros = (f == 0 || f == fields - 1) ? 1 : (8 - fields) + 1;
            for (int z = 0; z < zeros; z++) {
                if (total + 2 <= sizeof(data)) {
                    data[total] = 0;
                    data[total + 1] = 0;
                }
                total += 2;
            }
        } else if (flen <= 4) {
            unsigned value = 0;
            for (size_t k = 0; k < flen; k++) {
                char c = field[k];
                value = value * 16 + (unsigned)(c <= '9' ? c - '0' : c - 'A' + 10);
            }
            if (total + 2 <= sizeof(data)) {
                data[total] = (uint8_t)(value >> 8);
                data[total + 1] = (uint8_t)value;
            }
            total += 2;
        }
        field = end ? end + 1 : field + flen;
    }
    if (total != sizeof(data))
        return false;
    if (out)
        *out = CFDataCreate(NULL, data, sizeof(data));
    return true;
}

static bool
b80_ip(CFStringRef s, CFDataRef *out)
{
    if (s == NULL)
        return false;
    if (b80_ipv4(s, out))
        return true;
    return b80_ipv6(s, out);
}

static bool
b80_is_alpha(UniChar ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '*';
}

static bool
b80_is_digit(UniChar ch)
{
    return ch >= '0' && ch <= '9';
}

bool
SecFrameworkIsDNSName(CFStringRef string)
{
    if (string == NULL)
        return false;
    CFIndex n = CFStringGetLength(string);
    if (n > 255)
        return false;
    enum { kStart, kAfterAlpha, kAfterDigit, kAfterDash } state = kStart;
    CFIndex label_len = 0;
    bool label_alpha = false;
    for (CFIndex i = 0; i < n; i++) {
        UniChar ch = CFStringGetCharacterAtIndex(string, i);
        label_len++;
        if (ch == '.') {
            if (label_len > 64 || (state != kAfterAlpha && state != kAfterDigit))
                return false;
            state = kStart;
            label_len = 0;
            label_alpha = false;
        } else if (b80_is_alpha(ch)) {
            state = kAfterAlpha;
            label_alpha = true;
        } else if (b80_is_digit(ch)) {
            state = kAfterDigit;
        } else if (ch == '_') {
            /* The host accepts '_' anywhere in a label and lets it end a
             * label, but it does not count as a letter for the last-label
             * check ("_" alone is not a DNS name). */
            state = kAfterDigit;
        } else if (ch == '-') {
            if (state != kAfterAlpha && state != kAfterDigit && state != kAfterDash)
                return false;
            state = kAfterDash;
        } else {
            return false;
        }
    }
    return label_len <= 63 && (state == kAfterAlpha || state == kAfterDigit) &&
        label_alpha;
}

bool
SecFrameworkIsIPAddress(CFStringRef string)
{
    return b80_ip(string, NULL);
}

CFDataRef
SecFrameworkCopyIPAddressData(CFStringRef string)
{
    CFDataRef data = NULL;
    if (!b80_ip(string, &data))
        return NULL;
    return data;
}
