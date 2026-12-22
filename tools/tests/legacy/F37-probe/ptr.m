/* SPDX-License-Identifier: MPL-2.0 */
/* F37 host probe: NSPointerFunctions and NSPointerArray.
   Build: clang -fobjc-arc -framework Foundation ptr.m -o ptr
   Output is stable text; the guest run must match ptr.host.txt. */

#import <Foundation/Foundation.h>

static NSString *norm(NSString *s) {
    if (s == nil) return @"<nil>";
    s = [s stringByReplacingOccurrencesOfString:@"NSConcretePointerArray" withString:@"NSPointerArray"];
    s = [s stringByReplacingOccurrencesOfString:@"NSConcretePointerFunctions" withString:@"NSPointerFunctions"];
    NSRegularExpression *re = [NSRegularExpression regularExpressionWithPattern:@"0x[0-9a-fA-F]+" options:0 error:NULL];
    return [re stringByReplacingMatchesInString:s options:0 range:NSMakeRange(0, [s length]) withTemplate:@"0xADDR"];
}

static void show(NSString *tag, id v) {
    printf("%s=%s\n", [tag UTF8String], [norm(v ? [v description] : @"nil") UTF8String]);
}

static void dumpFunctions(NSString *tag, NSPointerFunctions *pf, int kind) {
    NSUInteger (*hash)(const void *, NSUInteger (*)(const void *)) = [pf hashFunction];
    BOOL (*eq)(const void *, const void *, NSUInteger (*)(const void *)) = [pf isEqualFunction];
    NSUInteger (*size)(const void *) = [pf sizeFunction];
    NSString *(*desc)(const void *) = [pf descriptionFunction];
    printf("%s hash-set=%d eq-set=%d size-set=%d desc-set=%d strongbar=%d weakbar=%d\n",
           [tag UTF8String], hash != NULL, eq != NULL, size != NULL, desc != NULL,
           [pf usesStrongWriteBarrier], [pf usesWeakReadAndWriteBarriers]);
    if (hash && eq) {
        const void *a = kind == 1 ? (const void *)"abc" : kind == 2 ? (const void *)(NSUInteger)1234 : (const void *)@"abc";
        const void *b = kind == 1 ? (const void *)"abd" : kind == 2 ? (const void *)(NSUInteger)1235 : (const void *)@"abd";
        printf("%s hash-eq=%d hash-ne=%d\n", [tag UTF8String],
               hash(a, size) == hash(a, size), hash(a, size) == hash(b, size));
        printf("%s eq-same=%d eq-diff=%d\n", [tag UTF8String],
               eq(a, a, size), eq(a, b, size));
    }
    if (desc) {
        const void *v = kind == 1 ? (const void *)"abc" : kind == 2 ? (const void *)(NSUInteger)1234 : (__bridge const void *)@"abc";
        show([tag stringByAppendingString:@".desc"], desc(v));
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        NSPointerFunctions *strongObj = [NSPointerFunctions pointerFunctionsWithOptions:
            NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPersonality];
        dumpFunctions(@"pf.strongObj", strongObj, 0);
        NSPointerFunctions *opaque = [NSPointerFunctions pointerFunctionsWithOptions:
            NSPointerFunctionsOpaqueMemory | NSPointerFunctionsOpaquePersonality];
        dumpFunctions(@"pf.opaque", opaque, 0);
        NSPointerFunctions *cstrCopy = [NSPointerFunctions pointerFunctionsWithOptions:
            NSPointerFunctionsMallocMemory | NSPointerFunctionsCStringPersonality | NSPointerFunctionsCopyIn];
        dumpFunctions(@"pf.cstrCopy", cstrCopy, 1);
        NSPointerFunctions *cstrNo = [NSPointerFunctions pointerFunctionsWithOptions:
            NSPointerFunctionsOpaqueMemory | NSPointerFunctionsCStringPersonality];
        dumpFunctions(@"pf.cstr", cstrNo, 1);
        NSPointerFunctions *integer = [NSPointerFunctions pointerFunctionsWithOptions:
            NSPointerFunctionsOpaqueMemory | NSPointerFunctionsIntegerPersonality];
        dumpFunctions(@"pf.int", integer, 2);

        void *(*acq)(const void *, NSUInteger (*)(const void *), BOOL) = [cstrCopy acquireFunction];
        void (*rel)(const void *, NSUInteger (*)(const void *)) = [cstrCopy relinquishFunction];
        printf("acq.set=%d rel.set=%d\n", acq != NULL, rel != NULL);
        if (acq && rel) {
            const char *src = "hello";
            char *got = acq(src, [cstrCopy sizeFunction], YES);
            printf("acq.copy-differs=%d acq.str=%s\n", got != src, got);
            if (got != src)
                rel(got, [cstrCopy sizeFunction]);
        }
        void *(*acqNo)(const void *, NSUInteger (*)(const void *), BOOL) = [cstrNo acquireFunction];
        if (acqNo) {
            const char *src = "hello";
            char *nocopy = acqNo(src, [cstrNo sizeFunction], NO);
            printf("acq.nocopy-same=%d\n", nocopy == (char *)src);
        }

        NSPointerArray *pa = [NSPointerArray strongObjectsPointerArray];
        show(@"pa.count0", @([pa count]));
        [pa addPointer:@"a"];
        [pa addPointer:NULL];
        [pa addPointer:@"c"];
        show(@"pa.count3", @([pa count]));
        show(@"pa.0", [pa pointerAtIndex:0]);
        show(@"pa.1", [pa pointerAtIndex:1] ? @(1) : @(0));
        show(@"pa.all", [pa allObjects]);
        [pa compact];
        show(@"pa.compact-count", @([pa count]));
        show(@"pa.compact-all", [pa allObjects]);
        [pa insertPointer:@"z" atIndex:0];
        show(@"pa.insert", [pa allObjects]);
        [pa replacePointerAtIndex:1 withPointer:@"y"];
        show(@"pa.replace", [pa allObjects]);
        [pa removePointerAtIndex:0];
        show(@"pa.remove", [pa allObjects]);
        [pa setCount:4];
        show(@"pa.setcount", [pa allObjects]);
        [pa setCount:1];
        show(@"pa.shrink", [pa allObjects]);
        NSMutableString *fa = [NSMutableString string];
        for (id o in pa) [fa appendFormat:@"[%@]", o ? o : @"nil"];
        show(@"pa.fast", fa);
        NSPointerArray *cp = [pa copy];
        show(@"pa.copy-count", @([cp count]));
        show(@"pa.copy-pf", [[cp pointerFunctions] class]);

        NSPointerArray *weak = [NSPointerArray weakObjectsPointerArray];
        NSObject *tmp = [[NSObject alloc] init];
        [weak addPointer:(__bridge void *)tmp];
        [weak addPointer:@"kept"];
        tmp = nil;
        show(@"weak.after", @([weak pointerAtIndex:0] == NULL));
        show(@"weak.kept", [weak pointerAtIndex:1]);

        NSPointerArray *ints = [NSPointerArray pointerArrayWithOptions:
            NSPointerFunctionsOpaqueMemory | NSPointerFunctionsIntegerPersonality];
        [ints addPointer:(void *)1234];
        show(@"ints.0", @((NSUInteger)[ints pointerAtIndex:0]));

        @try {
            [pa pointerAtIndex:99];
            printf("oob=none\n");
        } @catch (NSException *e) {
            printf("oob exc=%s reason=%s\n", [[e name] UTF8String], [norm([e reason]) UTF8String]);
        }
        @try {
            [pa replacePointerAtIndex:99 withPointer:@"x"];
            printf("oob-replace=none\n");
        } @catch (NSException *e) {
            printf("oob-replace exc=%s reason=%s\n", [[e name] UTF8String], [norm([e reason]) UTF8String]);
        }

        NSData *data = [NSKeyedArchiver archivedDataWithRootObject:pa requiringSecureCoding:NO error:NULL];
        id plist = [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:NULL];
        show(@"pa.archive", plist[@"$archiver"]);
        id back = [NSKeyedUnarchiver unarchiveObjectWithData:data];
        show(@"pa.unarch", [back allObjects]);
        show(@"pa.unarch-count", @([back count]));
    }
    return 0;
}
