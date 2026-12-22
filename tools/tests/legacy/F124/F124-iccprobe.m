/* SPDX-License-Identifier: MPL-2.0 */
/* F124 CoreGraphics/Onyx2D offscreen breadth 10 differential probe: ICC and
   ColorSync color spaces (create from ICC data/profile/provider, copy ICC
   data/profile, property-list copy and round trip, ICCBased parameters).
   Every gated line is a host fact compared against the host golden; lines
   starting with "var " are measurements the gate counts but does not fail
   (the host recognizes standard ICC profiles as named spaces, computes
   wide-gamut from the profile and canonicalizes Lab profiles; this build
   does not reproduce those ColorSync-level analyses). The ICC profile files
   are named on the command line and are identical on host and guest. */

#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const char *profileNames[] = {
    "sRGB.icc",
    "DisplayP3.icc",
    "GenericGray.icc",
    "GenericCMYK.icc",
    "GenericLab.icc",
    "ITU-2020.icc",
};
#define NPROFILES (sizeof(profileNames) / sizeof(profileNames[0]))

static uint64_t fnv64(const unsigned char *p, size_t n) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static CFDataRef dataForFile(const char *dir, const char *name) {
    char path[4096];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *bytes = (unsigned char *)malloc(len > 0 ? (size_t)len : 1);
    if (fread(bytes, 1, (size_t)len, f) != (size_t)len) {
        fclose(f);
        free(bytes);
        return NULL;
    }
    fclose(f);
    CFDataRef data = CFDataCreate(NULL, bytes, len);
    free(bytes);
    return data;
}

static const char *cstr(CFStringRef s, char *buf, size_t cap) {
    if (s == NULL)
        return "<null>";
    if (!CFStringGetCString(s, buf, cap, kCFStringEncodingUTF8))
        snprintf(buf, cap, "<unconvertible>");
    return buf;
}

static void printProps(const char *label, CGColorSpaceRef space) {
    if (space == NULL) {
        printf("%s null\n", label);
        return;
    }
    printf("%s model=%d comps=%ld out=%d ext=%d hdr=%d hlg=%d pq=%d itur=%d\n",
           label, (int)CGColorSpaceGetModel(space), (long)CGColorSpaceGetNumberOfComponents(space),
           CGColorSpaceSupportsOutput(space) ? 1 : 0,
           CGColorSpaceUsesExtendedRange(space) ? 1 : 0,
           CGColorSpaceIsHDR(space) ? 1 : 0,
           CGColorSpaceIsHLGBased(space) ? 1 : 0,
           CGColorSpaceIsPQBased(space) ? 1 : 0,
           CGColorSpaceUsesITUR_2100TF(space) ? 1 : 0);
}

static void printWide(const char *label, CGColorSpaceRef space, int measured) {
    if (space == NULL) {
        printf("%s wide null\n", label);
        return;
    }
    printf("%s%s wide=%d\n", measured ? "var " : "", label,
           CGColorSpaceIsWideGamutRGB(space) ? 1 : 0);
}

static void printName(const char *label, CGColorSpaceRef space, int measured) {
    char nb[1024], gb[1024];
    if (space == NULL) {
        printf("%s%s name null\n", measured ? "var " : "", label);
        return;
    }
    CFStringRef n = CGColorSpaceCopyName(space);
    CFStringRef g = CGColorSpaceGetName(space);
    printf("%s%s name %s|%s\n", measured ? "var " : "", label,
           cstr(n, nb, sizeof nb), cstr(g, gb, sizeof gb));
    if (n != NULL)
        CFRelease(n);
}

static void printData(const char *label, CFDataRef d, int measured) {
    if (d == NULL) {
        printf("%s%s null\n", measured ? "var " : "", label);
        return;
    }
    CFIndex n = CFDataGetLength(d);
    printf("%s%s len=%ld fnv=%016llx\n", measured ? "var " : "", label, (long)n,
           (unsigned long long)fnv64(CFDataGetBytePtr(d), (size_t)n));
}

static void printDataSame(const char *label, CFDataRef out, CFDataRef in, int measured) {
    if (out == NULL) {
        printf("%s%s null\n", measured ? "var " : "", label);
        return;
    }
    CFIndex n = CFDataGetLength(out);
    int same = 0;
    if (in != NULL && CFDataGetLength(in) == n)
        same = memcmp(CFDataGetBytePtr(out), CFDataGetBytePtr(in), (size_t)n) == 0;
    if (measured && !same) {
        /* Apple canonicalizes some profiles per call (profile id changes), so
           the measured bytes are not reproducible: pin the length only. */
        printf("var %s len=%ld\n", label, (long)n);
        return;
    }
    printf("%s%s len=%ld fnv=%016llx same=%d\n", measured ? "var " : "", label, (long)n,
           (unsigned long long)fnv64(CFDataGetBytePtr(out), (size_t)n), same);
}

static void printPlistType(const char *label, CFPropertyListRef pl, int measured) {
    const char *prefix = measured ? "var " : "";
    if (pl == NULL) {
        printf("%s%s null\n", prefix, label);
        return;
    }
    CFTypeID tid = CFGetTypeID(pl);
    if (tid == CFStringGetTypeID()) {
        char b[1024];
        printf("%s%s string:%s\n", prefix, label, cstr((CFStringRef)pl, b, sizeof b));
    } else if (tid == CFDataGetTypeID()) {
        CFIndex n = CFDataGetLength((CFDataRef)pl);
        printf("%s%s data:%ld:%016llx\n", prefix, label, (long)n,
               (unsigned long long)fnv64(CFDataGetBytePtr((CFDataRef)pl), (size_t)n));
    } else {
        CFStringRef d = CFCopyTypeIDDescription(tid);
        char b[256];
        printf("%s%s type:%s\n", prefix, label, cstr(d, b, sizeof b));
        if (d != NULL)
            CFRelease(d);
    }
}

/* One ICC-derived space: exact structural facts, measured name/wide/plist. */
static void probeICC(const char *label, CGColorSpaceRef space, CFDataRef input,
                     int dataExact) {
    char line[512];
    printProps(label, space);
    printWide(label, space, 1);
    printName(label, space, 1);
    if (space == NULL)
        return;
    char sub[600];
    snprintf(sub, sizeof sub, "%s iccdata", label);
    printDataSame(sub, CGColorSpaceCopyICCData(space), input, !dataExact);
    snprintf(sub, sizeof sub, "%s iccprofile", label);
    printDataSame(sub, CGColorSpaceCopyICCProfile(space), input, !dataExact);
    CFPropertyListRef plist = CGColorSpaceCopyPropertyList(space);
    snprintf(sub, sizeof sub, "%s plist", label);
    printPlistType(sub, plist, 1);
    if (plist != NULL) {
        CGColorSpaceRef back = CGColorSpaceCreateWithPropertyList(plist);
        char backLabel[512];
        snprintf(backLabel, sizeof backLabel, "%s plistback", label);
        printProps(backLabel, back);
        if (back != NULL) {
            snprintf(backLabel, sizeof backLabel, "%s plistback iccdata", label);
            printDataSame(backLabel, CGColorSpaceCopyICCData(back), input, !dataExact);
            CGColorSpaceRelease(back);
        }
        CFRelease(plist);
    }
    (void)line;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <icc-profile-dir>\n", argv[0]);
        return 2;
    }
    const char *dir = argv[1];

    for (size_t i = 0; i < NPROFILES; i++) {
        const char *pname = profileNames[i];
        CFDataRef data = dataForFile(dir, pname);
        printf("profile %s present=%d\n", pname, data != NULL ? 1 : 0);
        if (data == NULL)
            continue;
        int exact = strcmp(pname, "GenericLab.icc") != 0;
        char label[256], line[512];

        snprintf(label, sizeof label, "icc[%s] a", pname);
        CGColorSpaceRef a = CGColorSpaceCreateWithICCData(data);
        probeICC(label, a, data, exact);

        snprintf(label, sizeof label, "icc[%s] b", pname);
        CGColorSpaceRef b = CGColorSpaceCreateWithICCProfile(data);
        printProps(label, b);
        if (b != NULL) {
            char sub[600];
            snprintf(sub, sizeof sub, "%s iccdata", label);
            printDataSame(sub, CGColorSpaceCopyICCData(b), data, !exact);
        }

        int model = b != NULL ? (int)CGColorSpaceGetModel(b) : -1;
        if (model != 0 && model != 1 && model != 2) {
            printf("icc[%s] c skip-model=%d\n", pname, model);
            if (a != NULL)
                CGColorSpaceRelease(a);
            if (b != NULL)
                CGColorSpaceRelease(b);
            CFRelease(data);
            continue;
        }
        CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
        size_t ncomp = b != NULL ? CGColorSpaceGetNumberOfComponents(b) : 3;
        CGColorSpaceRef alt = NULL;
        if (ncomp == 4)
            alt = CGColorSpaceCreateDeviceCMYK();
        else if (ncomp == 3)
            alt = CGColorSpaceCreateDeviceRGB();
        else if (ncomp == 1)
            alt = CGColorSpaceCreateDeviceGray();
        snprintf(label, sizeof label, "icc[%s] c", pname);
        CGColorSpaceRef c = CGColorSpaceCreateICCBased(ncomp, NULL, provider, alt);
        printProps(label, c);
        if (c != NULL) {
            char sub[600];
            snprintf(sub, sizeof sub, "%s iccdata", label);
            printDataSame(sub, CGColorSpaceCopyICCData(c), data, !exact);
        }
        if (alt != NULL)
            CGColorSpaceRelease(alt);
        CGDataProviderRelease(provider);
        if (a != NULL)
            CGColorSpaceRelease(a);
        if (b != NULL)
            CGColorSpaceRelease(b);
        if (c != NULL)
            CGColorSpaceRelease(c);
        CFRelease(data);
    }

    /* Device and named spaces. */
    CGColorSpaceRef devRGB = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef devGray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef namedSRGB = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    printProps("device RGB", devRGB);
    printWide("device RGB", devRGB, 0);
    printName("device RGB", devRGB, 0);
    printf("device RGB iccdata ");
    printData("", CGColorSpaceCopyICCData(devRGB), 0);
    printPlistType("device RGB plist", CGColorSpaceCopyPropertyList(devRGB), 1);
    printProps("device Gray", devGray);
    printPlistType("device Gray plist", CGColorSpaceCopyPropertyList(devGray), 1);
    printProps("named SRGB", namedSRGB);
    printWide("named SRGB", namedSRGB, 0);
    printName("named SRGB", namedSRGB, 0);
    printPlistType("named SRGB plist", CGColorSpaceCopyPropertyList(namedSRGB), 0);
    printf("var named SRGB iccdata ");
    printData("", CGColorSpaceCopyICCData(namedSRGB), 0);

    CGColorSpaceRef back = CGColorSpaceCreateWithPropertyList(CFSTR("kCGColorSpaceSRGB"));
    printProps("plistback string-srgb", back);
    printWide("plistback string-srgb", back, 0);
    printName("plistback string-srgb", back, 0);
    if (back != NULL)
        CGColorSpaceRelease(back);
    back = CGColorSpaceCreateWithPropertyList(CFSTR("kCGColorSpaceNoSuchName"));
    printProps("plistback string-unknown", back);
    if (back != NULL)
        CGColorSpaceRelease(back);
    int number = 42;
    CFNumberRef num = CFNumberCreate(NULL, kCFNumberIntType, &number);
    back = CGColorSpaceCreateWithPropertyList(num);
    printProps("plistback number", back);
    if (back != NULL)
        CGColorSpaceRelease(back);
    CFRelease(num);
    CFDictionaryRef dict = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                              &kCFTypeDictionaryValueCallBacks);
    back = CGColorSpaceCreateWithPropertyList(dict);
    printProps("plistback empty-dict", back);
    if (back != NULL)
        CGColorSpaceRelease(back);
    CFRelease(dict);
    back = CGColorSpaceCreateWithPropertyList(NULL);
    printProps("plistback null", back);
    if (back != NULL)
        CGColorSpaceRelease(back);
    printf("plist null ");
    printPlistType("", CGColorSpaceCopyPropertyList(NULL), 0);

    /* Edge cases of the ICC data entry points. */
    {
        CFDataRef sdata = dataForFile(dir, profileNames[0]);
        CFDataRef empty = CFDataCreate(NULL, (const UInt8 *)"", 0);
        unsigned char garbage[256];
        for (size_t i = 0; i < sizeof garbage; i++)
            garbage[i] = (unsigned char)(i * 37 + 11);
        CFDataRef gd = CFDataCreate(NULL, garbage, sizeof garbage);
        CFDataRef headerOnly = NULL, half = NULL;
        if (sdata != NULL) {
            headerOnly = CFDataCreate(NULL, CFDataGetBytePtr(sdata), 128);
            half = CFDataCreate(NULL, CFDataGetBytePtr(sdata), CFDataGetLength(sdata) / 2);
        }
        struct { const char *label; CFTypeRef data; } edges[] = {
            {"edge null", NULL},
            {"edge empty", empty},
            {"edge garbage", gd},
            {"edge header128", headerOnly},
            {"edge half", half},
            {"edge string", CFSTR("not a profile")},
        };
        for (size_t i = 0; i < sizeof edges / sizeof edges[0]; i++) {
            CGColorSpaceRef space = CGColorSpaceCreateWithICCData(edges[i].data);
            printProps(edges[i].label, space);
            if (space != NULL)
                CGColorSpaceRelease(space);
        }
        if (sdata != NULL) {
            CGDataProviderRef prov = CGDataProviderCreateWithCFData(sdata);
            CGColorSpaceRef space = CGColorSpaceCreateWithICCData(prov);
            printProps("edge provider", space);
            if (space != NULL) {
                printf("edge provider iccdata ");
                printDataSame("", CGColorSpaceCopyICCData(space), sdata, 0);
                CGColorSpaceRelease(space);
            }
            CGDataProviderRelease(prov);
        }
        if (headerOnly != NULL)
            CFRelease(headerOnly);
        if (half != NULL)
            CFRelease(half);
        CFRelease(gd);
        CFRelease(empty);
        if (sdata != NULL)
            CFRelease(sdata);
    }

    /* ICCBased parameter variants. */
    {
        CFDataRef sdata = dataForFile(dir, profileNames[0]);
        CFDataRef gdata = dataForFile(dir, profileNames[2]);
        CFDataRef cdata = dataForFile(dir, profileNames[3]);
        if (sdata != NULL) {
            CGDataProviderRef ps = CGDataProviderCreateWithCFData(sdata);
            CGDataProviderRef pg = gdata != NULL ? CGDataProviderCreateWithCFData(gdata) : NULL;
            CGDataProviderRef pc = cdata != NULL ? CGDataProviderCreateWithCFData(cdata) : NULL;
            CGColorSpaceRef altRGB = CGColorSpaceCreateDeviceRGB();
            CGColorSpaceRef altCMYK = CGColorSpaceCreateDeviceCMYK();
            CGFloat range3[6] = {0.0, 1.0, 0.0, 1.0, 0.0, 1.0};
            struct { const char *label; size_t n; const CGFloat *range; CGDataProviderRef p; CGColorSpaceRef alt; CFDataRef in; } vars[] = {
                {"iccbased 3-null", 3, NULL, ps, NULL, sdata},
                {"iccbased 3-range", 3, range3, ps, NULL, sdata},
                {"iccbased 3-alt", 3, NULL, ps, altRGB, sdata},
                {"iccbased 1-alt", 1, NULL, pg, NULL, gdata},
                {"iccbased 4-alt", 4, NULL, pc, altCMYK, cdata},
                {"iccbased 2-null", 2, NULL, ps, NULL, sdata},
                {"iccbased 0-null", 0, NULL, ps, NULL, sdata},
            };
            for (size_t i = 0; i < sizeof vars / sizeof vars[0]; i++) {
                CGColorSpaceRef space = CGColorSpaceCreateICCBased(vars[i].n, vars[i].range, vars[i].p, vars[i].alt);
                printProps(vars[i].label, space);
                if (space != NULL) {
                    char dlabel[128];
                snprintf(dlabel, sizeof dlabel, "%s iccdata", vars[i].label);
                printDataSame(dlabel, CGColorSpaceCopyICCData(space), vars[i].in, 0);
                    CGColorSpaceRelease(space);
                }
            }
            CGColorSpaceRelease(altRGB);
            CGColorSpaceRelease(altCMYK);
            CGDataProviderRelease(ps);
            if (pg != NULL)
                CGDataProviderRelease(pg);
            if (pc != NULL)
                CGDataProviderRelease(pc);
        }
        if (gdata != NULL)
            CFRelease(gdata);
        if (cdata != NULL)
            CFRelease(cdata);
        if (sdata != NULL)
            CFRelease(sdata);
    }

    /* ColorSync profile entry point with a NULL profile. */
    CGColorSpaceRef cs = CGColorSpaceCreateWithColorSyncProfile(NULL, NULL);
    printf("colorsync null %s\n", cs == NULL ? "null" : "nonnull");
    if (cs != NULL)
        CGColorSpaceRelease(cs);

    CGColorSpaceRelease(devRGB);
    CGColorSpaceRelease(devGray);
    CGColorSpaceRelease(namedSRGB);
    printf("probe done\n");
    return 0;
}
