#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/runtime.h>
#import "probeutil.h"
int main(void) {
    @autoreleasepool {
        CFMutableArrayRef ma = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(ma, CFSTR("one"));
        CFArrayAppendValue(ma, (CFTypeRef)@(2));
        NSArray *na = (NSArray *)ma;
        printf("array class %s super %s count %lu item %s %lld isNSArray %d\n", canonClass(na),
            class_getName(class_getSuperclass(object_getClass(na))), (unsigned long)[na count],
            [[[na objectAtIndex:0] description] UTF8String], [[na objectAtIndex:1] longLongValue], [na isKindOfClass:[NSArray class]]);
        CFMutableDictionaryRef md = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(md, CFSTR("k"), @(9));
        NSDictionary *nd = (NSDictionary *)md;
        printf("dict class %s count %lu val %lld\n", canonClass(nd), (unsigned long)[nd count], [[nd objectForKey:@"k"] longLongValue]);
        CFStringRef cs = CFStringCreateWithCString(NULL, "héllo", kCFStringEncodingUTF8);
        NSString *ns = (NSString *)cs;
        printf("string class %s len %lu isNSString %d\n", canonClass(ns), (unsigned long)[ns length], [ns isKindOfClass:[NSString class]]);
        CFDataRef cd = CFDataCreate(NULL, (const UInt8 *)"bytes", 5);
        NSData *ndata = (NSData *)cd;
        printf("data class %s len %lu bytes %s\n", canonClass(ndata), (unsigned long)[ndata length], [[NSString alloc] initWithData:ndata encoding:NSUTF8StringEncoding] ? "ok" : "bad");
        CFMutableStringRef ms = CFStringCreateMutable(NULL, 0);
        CFStringAppendCString(ms, "abc", kCFStringEncodingUTF8);
        printf("mutstring class %s len %lu\n", canonClass(ms), (unsigned long)[(NSString *)ms length]);
        CFSetRef set = CFSetCreate(NULL, (const void *[]){CFSTR("a"), CFSTR("b")}, 2, &kCFTypeSetCallBacks);
        printf("set class %s count %ld contains %d\n", canonClass(set), (long)CFSetGetCount(set), CFSetContainsValue(set, CFSTR("a")));
        printf("setIsNSSet %d\n", [(id)set isKindOfClass:[NSSet class]]);
    }
    return 0;
}
