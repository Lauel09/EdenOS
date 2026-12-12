/* F5 probe: libobjc +initialize / class-name paths that crashed in the guest.

   The guest crash was: object_getClassName(cfObject) -> class_getName ->
   objc_class::demangledName -> class_rw_t::ro -> bad class_rw_ext_t pointer.
   This probe exercises the same entry points deterministically and prints
   only facts that are identical on macOS and ravynOS (no private class
   names, no paths).

   Host build+run: tools/tests/objc-initialize/build-run-host.sh
   Guest: BULKTEST runs /usr/local/bin/objcinitprobe. */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <stdio.h>

static int diag;

static void namecheck(const char *what, id obj)
{
    if (diag) {
        uintptr_t objp = (uintptr_t)obj;
        if (objp & 7) {
            printf("DIAG %s obj=%p tagged\n", what, obj);
        } else {
            uintptr_t isa = *(uintptr_t *)obj;
            Dl_info dl = {};
            const char *img = dladdr((void *)isa, &dl) ? dl.dli_fname : "-";
            printf("DIAG %s obj=%p isa=%p img=%s off=%p\n", what, obj, (void *)isa, img,
                   dl.dli_fbase ? (void *)(isa - (uintptr_t)dl.dli_fbase) : (void *)0);
        }
        fflush(stdout);
    }
    const char *n1 = object_getClassName(obj);
    const char *n2 = class_getName(object_getClass(obj));
    printf("%s nonnull=%d same=%d\n", what, n1 != NULL, n1 == n2);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    diag = getenv("EDEN_OBJC_DIAG") != NULL;
    @autoreleasepool {
        printf("OBJCINIT-BEGIN\n");

        /* +[NSBundle initialize] */
        NSBundle *b = [NSBundle bundleForClass:[NSString class]];
        printf("nsbundle exists=%d classname-nonnull=%d\n", b != nil,
               class_getName(object_getClass(b)) != NULL);

        /* +[NSMutableArray initialize] and friends */
        NSMutableArray *a = [NSMutableArray new];
        [a addObject:@"x"];
        printf("mutablearray count=%lu\n", (unsigned long)[a count]);

        /* Foundation object names */
        namecheck("nsobject", [[NSObject alloc] init]);
        namecheck("nsstring", @"hello");
        namecheck("nsarray", a);

        /* CF objects: toll-free bridged and pure CF */
        CFMutableArrayRef ma = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(ma, CFSTR("one"));
        namecheck("cfarray", (id)ma);

        CFMutableDictionaryRef md = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(md, CFSTR("k"), CFSTR("v"));
        namecheck("cfdict", (id)md);

        CFStringRef cs = CFStringCreateWithCString(NULL, "hello", kCFStringEncodingUTF8);
        namecheck("cfstring", (id)cs);

        CFNumberRef cn = CFNumberCreate(NULL, kCFNumberIntType, &(int){42});
        namecheck("cfnumber", (id)cn);

        /* NSStringFromClass on public classes must give their public names */
        printf("NSStringFromClass NSArray=%s NSObject=%s\n",
               [NSStringFromClass([NSArray class]) UTF8String],
               [NSStringFromClass([NSObject class]) UTF8String]);

        /* isKindOfClass on plain Foundation objects */
        printf("nsarray kindNSArray=%d kindNSObject=%d\n",
               (int)[a isKindOfClass:[NSArray class]],
               (int)[a isKindOfClass:[NSObject class]]);

        printf("OBJCINIT-END\n");
    }
    return 0;
}
