/* SPDX-License-Identifier: MPL-2.0 */
/* F40 differential probe: CFPreferences(GetApp)BooleanValue string parsing. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

int main(void) {
    const char *vals[] = {"1", "0", "2", "-1", "true", "TRUE", "True", "yes", "YES",
                          "no", "NO", "false", "t", "y", "01", " 1", "1 ", "1.0", "0.0", "", NULL};
    CFStringRef d = CFSTR("com.eden.f40.bools");
    int i;
    for (i = 0; vals[i]; i++) {
        CFStringRef v = CFStringCreateWithCString(NULL, vals[i], kCFStringEncodingUTF8);
        CFPreferencesSetAppValue(CFSTR("k"), v, d);
        Boolean valid = 0;
        int b = CFPreferencesGetAppBooleanValue(CFSTR("k"), d, &valid);
        printf("[%s] -> %d valid=%d\n", vals[i], b, (int)valid);
        CFRelease(v);
    }
    {
        int n = 5;
        CFNumberRef num = CFNumberCreate(NULL, kCFNumberIntType, &n);
        Boolean valid = 0;
        CFPreferencesSetAppValue(CFSTR("n"), num, d);
        printf("num5 -> %d valid=%d\n", CFPreferencesGetAppBooleanValue(CFSTR("n"), d, &valid), (int)valid);
        CFRelease(num);
    }
    CFPreferencesSetAppValue(CFSTR("k"), NULL, d);
    CFPreferencesSetAppValue(CFSTR("n"), NULL, d);
    CFPreferencesAppSynchronize(d);
    return 0;
}
