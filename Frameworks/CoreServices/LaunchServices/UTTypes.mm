/*
 * ravynOS LaunchServices - unified types functions
 *
 * Copyright (C) 2021-2022 Zoe Knox <zoe@pixin.net>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#import <Foundation/Foundation.h>
#import "LaunchServices.h"
#import "UTTypes.h"
#import "UTTypes-private.h"
#include <ctype.h>
#include <sqlite3.h>
#include <string.h>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

enum UTTagClassKind {
    kUTTagKindUnknown = 0,
    kUTTagKindExtension,
    kUTTagKindMIMEType,
    kUTTagKindOSType,
    kUTTagKindNSPboardType
};

struct CoreUTIEntry {
    const char *uti;
    const char *conforms[3];
    const char *extensions[5];
    const char *mimeTypes[3];
    const char *description;
};

static const CoreUTIEntry kCoreUTITable[] = {
    { "public.item", { nullptr }, { nullptr }, { nullptr }, "item" },
    { "public.content", { nullptr }, { nullptr }, { nullptr }, "content" },
    { "public.composite-content", { "public.content", nullptr }, { nullptr }, { nullptr },
      "composite content" },
    { "public.data", { "public.item", nullptr }, { nullptr }, { nullptr }, "data" },
    { "public.directory", { "public.item", nullptr }, { nullptr }, { nullptr }, "directory" },
    { "public.folder", { "public.directory", nullptr }, { nullptr }, { nullptr }, "folder" },
    { "public.text", { "public.data", "public.content", nullptr }, { nullptr }, { nullptr },
      "text" },
    { "public.plain-text", { "public.text", nullptr }, { "txt", "text", nullptr },
      { "text/plain", nullptr }, "plain text" },
    { "public.utf8-plain-text", { "public.plain-text", nullptr }, { nullptr }, { nullptr },
      "UTF-8 plain text" },
    { "public.html", { "public.text", nullptr }, { "html", "htm", "shtml", "shtm", nullptr },
      { "text/html", nullptr }, "HTML document" },
    { "public.xml", { "public.text", nullptr }, { "xml", nullptr },
      { "application/xml", "text/xml", nullptr }, "XML document" },
    { "public.json", { "public.text", nullptr }, { "json", nullptr },
      { "application/json", nullptr }, "JSON" },
    { "public.image", { "public.data", "public.content", nullptr }, { nullptr }, { nullptr },
      "image" },
    { "public.png", { "public.image", nullptr }, { "png", nullptr }, { "image/png", nullptr },
      "Portable Network Graphics image" },
    { "public.jpeg", { "public.image", nullptr }, { "jpeg", "jpg", "jpe", nullptr },
      { "image/jpeg", nullptr }, "JPEG image" },
    { "com.adobe.pdf", { "public.data", "public.composite-content", nullptr }, { "pdf", nullptr },
      { "application/pdf", nullptr }, "Portable Document Format (PDF)" },
    { "public.source-code", { "public.plain-text", nullptr }, { nullptr }, { nullptr },
      "source code" },
    { "public.c-source", { "public.source-code", nullptr }, { "c", nullptr },
      { "text/x-c", nullptr }, "C source" },
    { "public.c-header", { "public.source-code", nullptr }, { "h", nullptr },
      { "text/x-c-header", nullptr }, "C header" },
};

static std::string to_lower_ascii(const std::string &in)
{
    std::string out = in;
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = (char)tolower((unsigned char)out[i]);
    }
    return out;
}

static bool ascii_iequals(const char *a, const char *b)
{
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static bool uti_to_utf8(CFStringRef str, std::string &out)
{
    if (str == nullptr) {
        out.clear();
        return false;
    }
    const char *ptr = CFStringGetCStringPtr(str, kCFStringEncodingUTF8);
    if (ptr != nullptr) {
        out.assign(ptr);
        return true;
    }
    CFIndex len = CFStringGetLength(str);
    CFIndex max_size = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    if (max_size <= 0) {
        out.clear();
        return false;
    }
    std::vector<char> buf((size_t)max_size);
    if (!CFStringGetCString(str, buf.data(), max_size, kCFStringEncodingUTF8)) {
        out.clear();
        return false;
    }
    out.assign(buf.data());
    return true;
}

static UTTagClassKind classify_tag_class(CFStringRef tagClass)
{
    if (tagClass == nullptr) {
        return kUTTagKindUnknown;
    }
    if (CFStringCompare(tagClass, kUTTagClassFilenameExtension, kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo ||
        CFStringCompare(tagClass, CFSTR("public.filename-extension"), kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo) {
        return kUTTagKindExtension;
    }
    if (CFStringCompare(tagClass, kUTTagClassMIMEType, kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo ||
        CFStringCompare(tagClass, CFSTR("public.mime-type"), kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo) {
        return kUTTagKindMIMEType;
    }
    if (CFStringCompare(tagClass, kUTTagClassOSType, kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo ||
        CFStringCompare(tagClass, CFSTR("com.apple.ostype"), kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo) {
        return kUTTagKindOSType;
    }
    if (CFStringCompare(tagClass, kUTTagClassNSPboardType, kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo ||
        CFStringCompare(tagClass, CFSTR("com.apple.nspboard-type"), kCFCompareCaseInsensitive) ==
            kCFCompareEqualTo) {
        return kUTTagKindNSPboardType;
    }
    return kUTTagKindUnknown;
}

static const char *db_column_for_tag_class(UTTagClassKind kind)
{
    switch (kind) {
    case kUTTagKindExtension:
        return "extensions";
    case kUTTagKindMIMEType:
        return "mimetypes";
    case kUTTagKindOSType:
        return "ostypes";
    case kUTTagKindNSPboardType:
    case kUTTagKindUnknown:
    default:
        return "pboards";
    }
}

static const CoreUTIEntry *find_core_uti(const std::string &uti)
{
    for (size_t i = 0; i < sizeof(kCoreUTITable) / sizeof(kCoreUTITable[0]); ++i) {
        if (ascii_iequals(kCoreUTITable[i].uti, uti.c_str())) {
            return &kCoreUTITable[i];
        }
    }
    return nullptr;
}

static sqlite3 *open_ls_db(void)
{
    NSString *path = [LaunchServices database];
    if (path == nil || [path length] == 0) {
        return nullptr;
    }
    sqlite3 *pDB = nullptr;
    if (sqlite3_open_v2([path UTF8String], &pDB, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (pDB != nullptr) {
            sqlite3_close(pDB);
        }
        return nullptr;
    }
    return pDB;
}

static void hex_encode(const std::string &in, std::string &out)
{
    static const char kHex[] = "0123456789abcdef";
    for (size_t i = 0; i < in.size(); ++i) {
        unsigned char c = (unsigned char)in[i];
        out.push_back(kHex[(c >> 4) & 0x0f]);
        out.push_back(kHex[c & 0x0f]);
    }
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

static bool hex_decode(const char *s, size_t len, std::string &out)
{
    if ((len & 1u) != 0) {
        return false;
    }
    out.clear();
    out.reserve(len / 2);
    for (size_t i = 0; i < len; i += 2) {
        int hi = hex_nibble(s[i]);
        int lo = hex_nibble(s[i + 1]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        out.push_back((char)((hi << 4) | lo));
    }
    return true;
}

struct DynamicUTIDecoded {
    UTTagClassKind kind;
    std::string customTagClass;
    std::string tag;
    std::string conformsTo;
};

static CFStringRef create_dynamic_uti(CFStringRef inTagClass, CFStringRef inTag,
                                      CFStringRef inConformingToUTI)
{
    std::string tag;
    if (!uti_to_utf8(inTag, tag) || tag.empty()) {
        return nullptr;
    }
    UTTagClassKind kind = classify_tag_class(inTagClass);
    std::string encoded = "dyn.e";
    if (kind == kUTTagKindExtension) {
        encoded.push_back('0');
        hex_encode(to_lower_ascii(tag), encoded);
    } else if (kind == kUTTagKindMIMEType) {
        encoded.push_back('1');
        hex_encode(to_lower_ascii(tag), encoded);
    } else if (kind == kUTTagKindOSType) {
        encoded.push_back('2');
        hex_encode(tag, encoded);
    } else if (kind == kUTTagKindNSPboardType) {
        encoded.push_back('3');
        hex_encode(tag, encoded);
    } else {
        std::string cls;
        if (!uti_to_utf8(inTagClass, cls) || cls.empty()) {
            return nullptr;
        }
        encoded.push_back('9');
        hex_encode(cls, encoded);
        encoded.append("-t");
        hex_encode(tag, encoded);
    }

    if (inConformingToUTI != nullptr) {
        std::string conf;
        if (uti_to_utf8(inConformingToUTI, conf) && !conf.empty()) {
            encoded.append("-c");
            hex_encode(to_lower_ascii(conf), encoded);
        }
    }

    return CFStringCreateWithCString(nullptr, encoded.c_str(), kCFStringEncodingUTF8);
}

static bool decode_dynamic_uti(CFStringRef inUTI, DynamicUTIDecoded &out)
{
    std::string s;
    if (!uti_to_utf8(inUTI, s)) {
        return false;
    }
    std::string lower = to_lower_ascii(s);
    if (lower.size() < 7 || lower.compare(0, 5, "dyn.e") != 0) {
        return false;
    }

    out.kind = kUTTagKindUnknown;
    out.customTagClass.clear();
    out.tag.clear();
    out.conformsTo.clear();

    char code = lower[5];
    size_t pos = 6;
    size_t cpos = lower.find("-c", pos);
    size_t payload_end = (cpos == std::string::npos) ? lower.size() : cpos;

    if (code >= '0' && code <= '3') {
        if (code == '0') {
            out.kind = kUTTagKindExtension;
        } else if (code == '1') {
            out.kind = kUTTagKindMIMEType;
        } else if (code == '2') {
            out.kind = kUTTagKindOSType;
        } else {
            out.kind = kUTTagKindNSPboardType;
        }
        if (payload_end <= pos || !hex_decode(lower.c_str() + pos, payload_end - pos, out.tag)) {
            return false;
        }
    } else if (code == '9') {
        size_t tpos = lower.find("-t", pos);
        if (tpos == std::string::npos || tpos >= payload_end) {
            return false;
        }
        if (!hex_decode(lower.c_str() + pos, tpos - pos, out.customTagClass)) {
            return false;
        }
        size_t tag_start = tpos + 2;
        if (payload_end <= tag_start ||
            !hex_decode(lower.c_str() + tag_start, payload_end - tag_start, out.tag)) {
            return false;
        }
    } else {
        return false;
    }

    if (cpos != std::string::npos) {
        size_t conf_start = cpos + 2;
        if (lower.size() <= conf_start ||
            !hex_decode(lower.c_str() + conf_start, lower.size() - conf_start, out.conformsTo)) {
            return false;
        }
    }

    return !out.tag.empty();
}

static bool array_contains_ci(CFArrayRef arr, CFStringRef value)
{
    if (arr == nullptr || value == nullptr) {
        return false;
    }
    CFIndex count = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < count; ++i) {
        CFStringRef item = (CFStringRef)CFArrayGetValueAtIndex(arr, i);
        if (item != nullptr &&
            CFStringCompare(item, value, kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
            return true;
        }
    }
    return false;
}

static void append_unique_cstr(CFMutableArrayRef arr, std::unordered_set<std::string> &seen,
                               const char *val)
{
    if (val == nullptr || val[0] == '\0') {
        return;
    }
    std::string key = to_lower_ascii(std::string(val));
    if (seen.find(key) != seen.end()) {
        return;
    }
    CFStringRef cf = CFStringCreateWithCString(nullptr, val, kCFStringEncodingUTF8);
    if (cf != nullptr) {
        seen.insert(key);
        CFArrayAppendValue(arr, cf);
        CFRelease(cf);
    }
}

static void append_csv_tokens(CFMutableArrayRef arr, std::unordered_set<std::string> &seen,
                              const char *csv)
{
    if (csv == nullptr || csv[0] == '\0') {
        return;
    }
    const char *p = csv;
    while (*p != '\0') {
        const char *comma = strchr(p, ',');
        size_t len = (comma != nullptr) ? (size_t)(comma - p) : strlen(p);
        while (len > 0 && (*p == ' ' || *p == '\t')) {
            ++p;
            --len;
        }
        while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t')) {
            --len;
        }
        if (len > 0) {
            std::string tok(p, len);
            append_unique_cstr(arr, seen, tok.c_str());
        }
        if (comma == nullptr) {
            break;
        }
        p = comma + 1;
    }
}

static bool dynamic_matches_declared(CFStringRef dynUTI, CFStringRef otherUTI)
{
    DynamicUTIDecoded dec;
    if (decode_dynamic_uti(dynUTI, dec) && !dec.conformsTo.empty()) {
        CFStringRef confCF =
            CFStringCreateWithCString(nullptr, dec.conformsTo.c_str(), kCFStringEncodingUTF8);
        bool ok = (confCF != nullptr) && UTTypeConformsTo(otherUTI, confCF);
        if (confCF != nullptr) {
            CFRelease(confCF);
        }
        if (!ok) {
            return false;
        }
    }

    CFMutableArrayRef allTags1 = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef allTags2 = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
    if (allTags1 == nullptr || allTags2 == nullptr) {
        if (allTags1 != nullptr) {
            CFRelease(allTags1);
        }
        if (allTags2 != nullptr) {
            CFRelease(allTags2);
        }
        return false;
    }

    CFStringRef classes[2] = { kUTTagClassFilenameExtension, kUTTagClassMIMEType };
    for (int i = 0; i < 2; ++i) {
        CFArrayRef tags1 = UTTypeCopyAllTagsWithClass(dynUTI, classes[i]);
        if (tags1 != nullptr) {
            CFArrayAppendArray(allTags1, tags1, CFRangeMake(0, CFArrayGetCount(tags1)));
            CFRelease(tags1);
        }
        CFArrayRef tags2 = UTTypeCopyAllTagsWithClass(otherUTI, classes[i]);
        if (tags2 != nullptr) {
            CFArrayAppendArray(allTags2, tags2, CFRangeMake(0, CFArrayGetCount(tags2)));
            CFRelease(tags2);
        }
    }

    CFIndex count1 = CFArrayGetCount(allTags1);
    CFIndex count2 = CFArrayGetCount(allTags2);
    bool equal = (count1 > 0 && count1 <= count2);
    for (CFIndex x = 0; equal && x < count1; ++x) {
        CFStringRef dyntag = (CFStringRef)CFArrayGetValueAtIndex(allTags1, x);
        if (!array_contains_ci(allTags2, dyntag)) {
            equal = false;
        }
    }

    CFRelease(allTags1);
    CFRelease(allTags2);
    return equal;
}

} // namespace

Boolean UTTypeIsDynamic(CFStringRef inUTI)
{
    if (inUTI == nullptr || CFStringGetLength(inUTI) <= 4) {
        return false;
    }
    CFRange prefixRange = CFRangeMake(0, 4);
    return CFStringCompareWithOptions(inUTI, CFSTR("dyn."), prefixRange,
                                      kCFCompareCaseInsensitive) == kCFCompareEqualTo;
}

Boolean UTTypeIsDeclared(CFStringRef inUTI)
{
    if (inUTI == nullptr || CFStringGetLength(inUTI) == 0 || UTTypeIsDynamic(inUTI)) {
        return false;
    }

    std::string uti;
    if (!uti_to_utf8(inUTI, uti) || uti.empty()) {
        return false;
    }
    if (find_core_uti(uti) != nullptr) {
        return true;
    }

    sqlite3 *pDB = open_ls_db();
    if (pDB == nullptr) {
        return false;
    }

    const char *query = "SELECT 1 FROM types WHERE lower(uti) = lower(?) LIMIT 1";
    sqlite3_stmt *stmt = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(pDB, query, -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_bind_text(stmt, 1, uti.c_str(), (int)uti.size(), SQLITE_TRANSIENT) ==
            SQLITE_OK) {
            found = (sqlite3_step(stmt) == SQLITE_ROW);
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_close(pDB);
    return found;
}

Boolean UTTypeEqual(CFStringRef inUTI1, CFStringRef inUTI2)
{
    if (inUTI1 == nullptr || inUTI2 == nullptr) {
        return false;
    }
    if (CFStringCompare(inUTI1, inUTI2, kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
        return true;
    }

    bool dyn1 = UTTypeIsDynamic(inUTI1);
    bool dyn2 = UTTypeIsDynamic(inUTI2);
    if (dyn1 && dyn2) {
        DynamicUTIDecoded d1;
        DynamicUTIDecoded d2;
        if (!decode_dynamic_uti(inUTI1, d1) || !decode_dynamic_uti(inUTI2, d2)) {
            return false;
        }
        if (d1.kind != d2.kind) {
            return false;
        }
        if (d1.kind == kUTTagKindUnknown &&
            !ascii_iequals(d1.customTagClass.c_str(), d2.customTagClass.c_str())) {
            return false;
        }
        bool tagMatch = (d1.kind == kUTTagKindExtension || d1.kind == kUTTagKindMIMEType)
                            ? ascii_iequals(d1.tag.c_str(), d2.tag.c_str())
                            : (d1.tag == d2.tag);
        if (!tagMatch) {
            return false;
        }
        return ascii_iequals(d1.conformsTo.c_str(), d2.conformsTo.c_str());
    }
    if (dyn1) {
        return dynamic_matches_declared(inUTI1, inUTI2);
    }
    if (dyn2) {
        return dynamic_matches_declared(inUTI2, inUTI1);
    }
    return false;
}

CFArrayRef UTTypeCopyConformsTo(CFStringRef inUTI)
{
    if (inUTI == nullptr || CFStringGetLength(inUTI) == 0) {
        return nullptr;
    }

    CFMutableArrayRef result = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
    if (result == nullptr) {
        return nullptr;
    }
    std::unordered_set<std::string> seen;

    if (UTTypeIsDynamic(inUTI)) {
        DynamicUTIDecoded dec;
        if (decode_dynamic_uti(inUTI, dec) && !dec.conformsTo.empty()) {
            append_unique_cstr(result, seen, dec.conformsTo.c_str());
        }
        return result;
    }

    std::string uti;
    if (!uti_to_utf8(inUTI, uti) || uti.empty()) {
        CFRelease(result);
        return nullptr;
    }

    const CoreUTIEntry *entry = find_core_uti(uti);
    if (entry != nullptr) {
        for (size_t i = 0; entry->conforms[i] != nullptr; ++i) {
            append_unique_cstr(result, seen, entry->conforms[i]);
        }
    }

    sqlite3 *pDB = open_ls_db();
    if (pDB != nullptr) {
        const char *query = "SELECT conforms FROM types WHERE lower(uti) = lower(?)";
        sqlite3_stmt *stmt = nullptr;
        if (sqlite3_prepare_v2(pDB, query, -1, &stmt, nullptr) == SQLITE_OK) {
            if (sqlite3_bind_text(stmt, 1, uti.c_str(), (int)uti.size(), SQLITE_TRANSIENT) ==
                SQLITE_OK) {
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char *col = (const char *)sqlite3_column_text(stmt, 0);
                    append_csv_tokens(result, seen, col);
                }
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(pDB);
    }

    return result;
}

Boolean UTTypeConformsTo(CFStringRef inUTI1, CFStringRef inUTI2)
{
    if (inUTI1 == nullptr || inUTI2 == nullptr) {
        return false;
    }
    if (CFStringGetLength(inUTI1) == 0 || CFStringGetLength(inUTI2) == 0) {
        return false;
    }
    if (UTTypeEqual(inUTI1, inUTI2)) {
        return true;
    }

    std::string start;
    if (!uti_to_utf8(inUTI1, start) || start.empty()) {
        return false;
    }

    std::unordered_set<std::string> visited;
    std::vector<std::string> queue;
    std::string startLower = to_lower_ascii(start);
    visited.insert(startLower);
    queue.push_back(start);

    for (size_t head = 0; head < queue.size(); ++head) {
        CFStringRef curCF =
            CFStringCreateWithCString(nullptr, queue[head].c_str(), kCFStringEncodingUTF8);
        if (curCF == nullptr) {
            continue;
        }
        CFArrayRef parents = UTTypeCopyConformsTo(curCF);
        CFRelease(curCF);
        if (parents == nullptr) {
            continue;
        }

        CFIndex count = CFArrayGetCount(parents);
        for (CFIndex i = 0; i < count; ++i) {
            CFStringRef parent = (CFStringRef)CFArrayGetValueAtIndex(parents, i);
            if (parent == nullptr) {
                continue;
            }
            if (CFStringCompare(parent, inUTI2, kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
                CFRelease(parents);
                return true;
            }
            std::string parentStr;
            if (uti_to_utf8(parent, parentStr) && !parentStr.empty()) {
                std::string parentLower = to_lower_ascii(parentStr);
                if (visited.find(parentLower) == visited.end()) {
                    visited.insert(parentLower);
                    queue.push_back(parentStr);
                }
            }
        }
        CFRelease(parents);
    }

    return false;
}

CFArrayRef UTTypeCreateAllIdentifiersForTag(CFStringRef inTagClass, CFStringRef inTag,
                                            CFStringRef inConformingToUTI)
{
    if (inTagClass == nullptr || inTag == nullptr || CFStringGetLength(inTag) == 0) {
        return nullptr;
    }

    std::string tag;
    if (!uti_to_utf8(inTag, tag) || tag.empty()) {
        return nullptr;
    }

    CFMutableArrayRef result = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
    if (result == nullptr) {
        return nullptr;
    }

    std::unordered_set<std::string> seen;
    UTTagClassKind kind = classify_tag_class(inTagClass);

    auto maybe_add_uti = [&](const char *candidate) {
        if (candidate == nullptr || candidate[0] == '\0') {
            return;
        }
        std::string key = to_lower_ascii(std::string(candidate));
        if (seen.find(key) != seen.end()) {
            return;
        }
        CFStringRef cf = CFStringCreateWithCString(nullptr, candidate, kCFStringEncodingUTF8);
        if (cf == nullptr) {
            return;
        }
        if (inConformingToUTI == nullptr || UTTypeConformsTo(cf, inConformingToUTI)) {
            seen.insert(key);
            CFArrayAppendValue(result, cf);
        }
        CFRelease(cf);
    };

    if (kind == kUTTagKindExtension || kind == kUTTagKindMIMEType) {
        for (size_t i = 0; i < sizeof(kCoreUTITable) / sizeof(kCoreUTITable[0]); ++i) {
            const char *const *list = (kind == kUTTagKindExtension) ? kCoreUTITable[i].extensions
                                                                    : kCoreUTITable[i].mimeTypes;
            for (size_t j = 0; list[j] != nullptr; ++j) {
                if (ascii_iequals(list[j], tag.c_str())) {
                    maybe_add_uti(kCoreUTITable[i].uti);
                    break;
                }
            }
        }
    }

    sqlite3 *pDB = open_ls_db();
    if (pDB != nullptr) {
        const char *column = db_column_for_tag_class(kind);
        std::string query = std::string("SELECT uti FROM types WHERE ") + column +
                            " LIKE ? || ',%' OR " + column + " LIKE '%,' || ? OR " + column +
                            " LIKE '%,' || ? || ',%' OR lower(" + column + ") = lower(?)";
        sqlite3_stmt *stmt = nullptr;
        if (sqlite3_prepare_v2(pDB, query.c_str(), (int)query.size(), &stmt, nullptr) ==
            SQLITE_OK) {
            if (sqlite3_bind_text(stmt, 1, tag.c_str(), (int)tag.size(), SQLITE_TRANSIENT) ==
                    SQLITE_OK &&
                sqlite3_bind_text(stmt, 2, tag.c_str(), (int)tag.size(), SQLITE_TRANSIENT) ==
                    SQLITE_OK &&
                sqlite3_bind_text(stmt, 3, tag.c_str(), (int)tag.size(), SQLITE_TRANSIENT) ==
                    SQLITE_OK &&
                sqlite3_bind_text(stmt, 4, tag.c_str(), (int)tag.size(), SQLITE_TRANSIENT) ==
                    SQLITE_OK) {
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char *utiCol = (const char *)sqlite3_column_text(stmt, 0);
                    maybe_add_uti(utiCol);
                }
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(pDB);
    }

    if (CFArrayGetCount(result) == 0) {
        CFStringRef dyn = create_dynamic_uti(inTagClass, inTag, inConformingToUTI);
        if (dyn != nullptr) {
            CFArrayAppendValue(result, dyn);
            CFRelease(dyn);
        }
    }

    return result;
}

CFStringRef UTTypeCreatePreferredIdentifierForTag(CFStringRef inTagClass, CFStringRef inTag,
                                                  CFStringRef inConformingToUTI)
{
    if (inTagClass == nullptr || inTag == nullptr || CFStringGetLength(inTag) == 0) {
        return nullptr;
    }

    CFArrayRef result = UTTypeCreateAllIdentifiersForTag(inTagClass, inTag, inConformingToUTI);
    if (result != nullptr && CFArrayGetCount(result) > 0) {
        CFStringRef uti = CFStringCreateCopy(nullptr, (CFStringRef)CFArrayGetValueAtIndex(result, 0));
        CFRelease(result);
        return uti;
    }
    if (result != nullptr) {
        CFRelease(result);
    }

    return create_dynamic_uti(inTagClass, inTag, inConformingToUTI);
}

CFArrayRef UTTypeCopyAllTagsWithClass(CFStringRef inUTI, CFStringRef inTagClass)
{
    if (inUTI == nullptr || inTagClass == nullptr || CFStringGetLength(inUTI) == 0) {
        return nullptr;
    }

    UTTagClassKind kind = classify_tag_class(inTagClass);
    CFMutableArrayRef result = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
    if (result == nullptr) {
        return nullptr;
    }
    std::unordered_set<std::string> seen;

    if (UTTypeIsDynamic(inUTI)) {
        DynamicUTIDecoded dec;
        if (decode_dynamic_uti(inUTI, dec)) {
            bool match = false;
            if (dec.kind != kUTTagKindUnknown) {
                match = (dec.kind == kind);
            } else {
                std::string reqClass;
                if (uti_to_utf8(inTagClass, reqClass)) {
                    match = ascii_iequals(dec.customTagClass.c_str(), reqClass.c_str());
                }
            }
            if (match && !dec.tag.empty()) {
                append_unique_cstr(result, seen, dec.tag.c_str());
            }
        }
        if (CFArrayGetCount(result) == 0) {
            CFRelease(result);
            return nullptr;
        }
        return result;
    }

    std::string uti;
    if (!uti_to_utf8(inUTI, uti) || uti.empty()) {
        CFRelease(result);
        return nullptr;
    }

    const CoreUTIEntry *entry = find_core_uti(uti);
    if (entry != nullptr) {
        const char *const *list = nullptr;
        if (kind == kUTTagKindExtension) {
            list = entry->extensions;
        } else if (kind == kUTTagKindMIMEType) {
            list = entry->mimeTypes;
        }
        if (list != nullptr) {
            for (size_t i = 0; list[i] != nullptr; ++i) {
                append_unique_cstr(result, seen, list[i]);
            }
        }
    }

    sqlite3 *pDB = open_ls_db();
    if (pDB != nullptr) {
        const char *column = db_column_for_tag_class(kind);
        std::string query = std::string("SELECT ") + column +
                            " FROM types WHERE lower(uti) = lower(?)";
        sqlite3_stmt *stmt = nullptr;
        if (sqlite3_prepare_v2(pDB, query.c_str(), (int)query.size(), &stmt, nullptr) ==
            SQLITE_OK) {
            if (sqlite3_bind_text(stmt, 1, uti.c_str(), (int)uti.size(), SQLITE_TRANSIENT) ==
                SQLITE_OK) {
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char *col = (const char *)sqlite3_column_text(stmt, 0);
                    append_csv_tokens(result, seen, col);
                }
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(pDB);
    }

    if (CFArrayGetCount(result) == 0) {
        CFRelease(result);
        return nullptr;
    }
    return result;
}

CFStringRef UTTypeCopyPreferredTagWithClass(CFStringRef inUTI, CFStringRef inTagClass)
{
    if (inUTI == nullptr || inTagClass == nullptr) {
        return nullptr;
    }
    CFArrayRef tags = UTTypeCopyAllTagsWithClass(inUTI, inTagClass);
    if (tags == nullptr) {
        return nullptr;
    }
    CFStringRef result = nullptr;
    if (CFArrayGetCount(tags) > 0) {
        result = CFStringCreateCopy(nullptr, (CFStringRef)CFArrayGetValueAtIndex(tags, 0));
    }
    CFRelease(tags);
    return result;
}

CFStringRef UTTypeCopyDescription(CFStringRef inUTI)
{
    if (inUTI == nullptr || CFStringGetLength(inUTI) == 0 || UTTypeIsDynamic(inUTI)) {
        return nullptr;
    }

    std::string uti;
    if (!uti_to_utf8(inUTI, uti) || uti.empty()) {
        return nullptr;
    }

    const CoreUTIEntry *entry = find_core_uti(uti);
    if (entry != nullptr && entry->description != nullptr) {
        return CFStringCreateWithCString(nullptr, entry->description, kCFStringEncodingUTF8);
    }

    sqlite3 *pDB = open_ls_db();
    if (pDB != nullptr) {
        const char *query = "SELECT description FROM types WHERE lower(uti) = lower(?) LIMIT 1";
        sqlite3_stmt *stmt = nullptr;
        CFStringRef desc = nullptr;
        if (sqlite3_prepare_v2(pDB, query, -1, &stmt, nullptr) == SQLITE_OK) {
            if (sqlite3_bind_text(stmt, 1, uti.c_str(), (int)uti.size(), SQLITE_TRANSIENT) ==
                SQLITE_OK) {
                if (sqlite3_step(stmt) == SQLITE_ROW) {
                    const char *col = (const char *)sqlite3_column_text(stmt, 0);
                    if (col != nullptr && col[0] != '\0') {
                        desc = CFStringCreateWithCString(nullptr, col, kCFStringEncodingUTF8);
                    }
                }
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_close(pDB);
        if (desc != nullptr) {
            return desc;
        }
    }

    return nullptr;
}
