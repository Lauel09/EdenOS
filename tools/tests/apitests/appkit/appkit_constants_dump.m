/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Dump the values of AppKit data constants named in a TSV file.
 * Usage: constants_dump names.tsv [dylib] > values.tsv */
#import <Foundation/Foundation.h>
#import <dlfcn.h>
#import <mach/mach.h>
#import <mach/mach_vm.h>

extern int __CFConstantStringClassReference[];

static NSString *escape_value(NSString *value) {
    NSMutableString *out = [NSMutableString string];
    for (NSUInteger i = 0; i < value.length; i++) {
        unichar c = [value characterAtIndex:i];
        if (c == '\\')
            [out appendString:@"\\\\"];
        else if (c == '\n')
            [out appendString:@"\\n"];
        else if (c == '\t')
            [out appendString:@"\\t"];
        else if (c < 0x20 || c > 0x7e)
            [out appendFormat:@"\\u%04x", c];
        else
            [out appendFormat:@"%C", c];
    }
    return out;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2)
            return 2;
        void *handle = argc > 2 ? dlopen(argv[2], RTLD_NOW) : RTLD_DEFAULT;
        if (argc > 2 && handle == NULL) {
            fprintf(stderr, "dlopen %s: %s\n", argv[2], dlerror());
            return 1;
        }
        NSString *list = [NSString stringWithContentsOfFile:[NSString stringWithUTF8String:argv[1]]
                                                   encoding:NSUTF8StringEncoding
                                                      error:NULL];
        int found_any = 0, kept_any = 0;
        for (NSString *line in [list componentsSeparatedByString:@"\n"]) {
            NSArray *fields = [line componentsSeparatedByString:@"\t"];
            if (fields.count < 2)
                continue;
            void *symbol = dlsym(handle, [fields[0] UTF8String]);
            if (symbol == NULL)
                continue;
            if ([fields[1] isEqualToString:@"any"]) {
                found_any++;
                uintptr_t address = (uintptr_t)*(void **)symbol & 0x00007fffffffffffULL;
                uintptr_t isa = 0;
                mach_vm_size_t got = 0;
                if (address < 0x1000 ||
                    mach_vm_read_overwrite(mach_task_self(), address, sizeof isa,
                                           (mach_vm_address_t)&isa, &got) != KERN_SUCCESS ||
                    got != sizeof isa)
                    continue;
                if ((isa & 0x00007fffffffffffULL) != (uintptr_t)&__CFConstantStringClassReference)
                    continue;
                kept_any++;
                fields = @[ fields[0], @"string" ];
            }
            if ([fields[1] isEqualToString:@"double"]) {
                printf("%s\tdouble\t%.17g\n", [fields[0] UTF8String], *(double *)symbol);
            } else {
                id value = (__bridge id) * (void **)symbol;
                if (![value isKindOfClass:[NSString class]]) {
                    printf("%s\tstring\t<not a string>\n", [fields[0] UTF8String]);
                    continue;
                }
                printf("%s\tstring\t%s\n", [fields[0] UTF8String],
                       [escape_value(value) UTF8String]);
            }
        }
        fprintf(stderr, "any: found %d, kept %d\n", found_any, kept_any);
    }
    return 0;
}
