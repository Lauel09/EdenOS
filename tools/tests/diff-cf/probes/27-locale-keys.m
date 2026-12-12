#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <dlfcn.h>

static void show(const char *name) {
    void *p = dlsym(RTLD_DEFAULT, name);
    if (!p) {
        printf("%s nil\n", name);
        return;
    }
    Dl_info info;
    const char *img = "?";
    if (dladdr(p, &info) && info.dli_fname) {
        const char *slash = strrchr(info.dli_fname, '/');
        img = slash ? slash + 1 : info.dli_fname;
    }
    char buf[256] = "";
    CFStringRef s = (CFStringRef)*(void **)p;
    if (s && CFGetTypeID(s) == CFStringGetTypeID()) {
        CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    } else {
        snprintf(buf, sizeof(buf), "<not-cfstring>");
    }
    printf("%s %s %s\n", name, img, buf);
}

int main(void) {
    @autoreleasepool {
        const char *names[] = {
            "NSLocaleIdentifier", "NSLocaleLanguageCode", "NSLocaleCountryCode",
            "NSLocaleScriptCode", "NSLocaleVariantCode", "NSLocaleExemplarCharacterSet",
            "NSLocaleCalendar", "NSLocaleCollationIdentifier", "NSLocaleUsesMetricSystem",
            "NSLocaleMeasurementSystem", "NSLocaleDecimalSeparator",
            "NSLocaleGroupingSeparator", "NSLocaleCurrencySymbol", "NSLocaleCurrencyCode",
            "kCFLocaleIdentifier", "kCFLocaleLanguageCode", "kCFLocaleCountryCode",
            "kCFLocaleScriptCode", "kCFLocaleVariantCode", "kCFLocaleExemplarCharacterSet",
            "kCFLocaleCalendarIdentifier", "kCFLocaleCalendar", "kCFLocaleCollationIdentifier",
            "kCFLocaleUsesMetricSystem", "kCFLocaleMeasurementSystem",
            "kCFLocaleDecimalSeparator", "kCFLocaleGroupingSeparator",
            "kCFLocaleCurrencySymbol", "kCFLocaleCurrencyCode",
            "kCFLocaleCurrentLocaleDidChangeNotification",
        };
        for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) show(names[i]);
    }
    return 0;
}
