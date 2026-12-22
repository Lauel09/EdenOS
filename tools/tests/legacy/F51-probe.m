// SPDX-License-Identifier: MPL-2.0
// F51 umbrella re-export probe: links against ONLY Cocoa and ApplicationServices
// and resolves representative symbols through the framework re-export chains.
// AppKit and CoreData headers are not usable from the sysroot yet, so their
// classes are forward-declared; the class symbols still bind through Cocoa.
// Default build references every symbol at link time (the host proof); the
// F51_RUNTIME_LOOKUP build resolves them by name so one missing implementation
// does not hide the others in the guest.

#import <Foundation/Foundation.h>
#import <ApplicationServices/ApplicationServices.h>

#include <stdio.h>
#include <string.h>
#include <objc/runtime.h>

#ifdef F51_RUNTIME_LOOKUP
#include <dlfcn.h>
#define F51_CLASS(n) ((Class)objc_getClass(#n))
#define F51_FUNC(n) dlsym(RTLD_DEFAULT, #n)
#define F51_CONST(n) dlsym(RTLD_DEFAULT, #n)
#else
#define F51_CLASS(n) [n class]
#define F51_FUNC(n) ((const void *)&n)
#define F51_CONST(n) ((const void *)&n)
#endif

@class NSApplication, NSView, NSManagedObject;

static int failures;
static int skips;

static void report(const char *kind, const char *label, const char *got,
    const char *want, int placeholder)
{
    const char *verdict;
    if (got && strcmp(got, want) == 0)
        verdict = "OK";
    else if (placeholder) {
        verdict = "SKIP";
        skips++;
    } else {
        verdict = "FAIL";
        failures++;
    }
    printf("%-5s %-28s %-24s %s\n", kind, label, got ? got : "missing", verdict);
}

static void cls(const char *label, Class c, const char *want)
{
    report("CLASS", label, c ? class_getName(c) : NULL, want, 0);
}

static void fn(const char *label, const void *p, int placeholder)
{
    report("FUNC", label, p ? "resolved" : NULL, "resolved", placeholder);
}

static void cnst(const char *label, const void *p, int placeholder)
{
    report("CONST", label, p ? "resolved" : NULL, "resolved", placeholder);
}

int main(void)
{
    cls("NSObject", F51_CLASS(NSObject), "NSObject");
    cls("NSString", F51_CLASS(NSString), "NSString");
    cls("NSArray", F51_CLASS(NSArray), "NSArray");
    cls("NSApplication", F51_CLASS(NSApplication), "NSApplication");
    cls("NSView", F51_CLASS(NSView), "NSView");
    cls("NSManagedObject", F51_CLASS(NSManagedObject), "NSManagedObject");

    fn("CFStringCreateWithCString", F51_FUNC(CFStringCreateWithCString), 0);
    fn("CGContextScaleCTM", F51_FUNC(CGContextScaleCTM), 0);
    fn("CGColorSpaceCreateDeviceRGB", F51_FUNC(CGColorSpaceCreateDeviceRGB), 0);
    fn("CTFontCreateWithName", F51_FUNC(CTFontCreateWithName), 0);
    fn("CGImageSourceCreateWithData", F51_FUNC(CGImageSourceCreateWithData), 0);
    fn("ColorSyncProfileCreate", F51_FUNC(ColorSyncProfileCreate), 1);

    cnst("kCGColorSpaceSRGB", F51_CONST(kCGColorSpaceSRGB), 0);

    printf("F51-PROBE %s failures=%d skipped=%d\n",
        failures ? "FAIL" : "PASS", failures, skips);
    return failures ? 1 : 0;
}
