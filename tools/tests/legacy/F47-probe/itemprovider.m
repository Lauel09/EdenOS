// SPDX-License-Identifier: MPL-2.0
// F47 differential probe: NSItemProvider public API behaviour.
// Runs on the macOS host and in the guest; output must match line for line.
#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdarg.h>

static void out(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSString *s = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    printf("%s\n", [s UTF8String]);
    fflush(stdout);
}

static NSString *errStr(NSError *e) {
    if (e == nil) return @"nil";
    return [NSString stringWithFormat:@"%@/%ld", [e domain], (long)[e code]];
}

static BOOL waitFor(dispatch_semaphore_t s) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5];
    while ([deadline timeIntervalSinceNow] > 0) {
        if (dispatch_semaphore_wait(s, DISPATCH_TIME_NOW) == 0) return YES;
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    return dispatch_semaphore_wait(s, DISPATCH_TIME_NOW) == 0;
}

static NSString *types(NSItemProvider *p) {
    NSArray *a = [p registeredTypeIdentifiers];
    return [a count] ? [a componentsJoinedByString:@","] : @"[]";
}

@interface F47Writable : NSObject <NSItemProviderWriting>
@end

@implementation F47Writable
+ (NSArray *)writableTypeIdentifiersForItemProvider {
    return [NSArray arrayWithObjects:@"public.data", @"public.utf8-plain-text", nil];
}
- (NSProgress *)loadDataWithTypeIdentifier:(NSString *)typeIdentifier forItemProviderCompletionHandler:(void (^)(NSData *, NSError *))handler {
    handler([@"obj-payload" dataUsingEncoding:NSUTF8StringEncoding], nil);
    return nil;
}
@end

@interface F47Readable : NSObject <NSItemProviderReading>
@property (copy) NSString *text;
@end

@implementation F47Readable
+ (NSArray *)readableTypeIdentifiersForItemProvider {
    return [NSArray arrayWithObject:@"public.utf8-plain-text"];
}
+ (instancetype)objectWithItemProviderData:(NSData *)data typeIdentifier:(NSString *)typeIdentifier error:(NSError **)outError {
    F47Readable *r = [[[self alloc] init] autorelease];
    r.text = [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
    return r;
}
@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    out(@"== init ==");
    NSItemProvider *p0 = [[NSItemProvider alloc] init];
    out(@"I init types=%@ name=%@", types(p0), [p0 suggestedName] ?: @"nil");
    [p0 setSuggestedName:@"hello.txt"];
    out(@"I name-set %@", [p0 suggestedName]);

    out(@"== initWithItem ==");
    NSData *hello = [@"hello" dataUsingEncoding:NSUTF8StringEncoding];
    NSItemProvider *p1 = [[NSItemProvider alloc] initWithItem:hello typeIdentifier:@"public.data"];
    out(@"I item types=%@ has-data=%d has-text=%d has-bogus=%d",
        types(p1), [p1 hasItemConformingToTypeIdentifier:@"public.data"],
        [p1 hasItemConformingToTypeIdentifier:@"public.text"],
        [p1 hasItemConformingToTypeIdentifier:@"com.example.bogus"]);

    dispatch_semaphore_t s = dispatch_semaphore_create(0);
    __block id got = nil;
    __block NSError *gerr = nil;
    [p1 loadItemForTypeIdentifier:@"public.data" options:nil completionHandler:^(id item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    BOOL ok = waitFor(s);
    out(@"I load-id timeout=%d isData=%d len=%d err=%@", !ok, [got isKindOfClass:[NSData class]], (int)[got length], errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    [p1 loadItemForTypeIdentifier:@"public.data" options:nil completionHandler:^(NSData *item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I load-data timeout=%d isData=%d len=%d err=%@", !ok, [got isKindOfClass:[NSData class]], (int)[got length], errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    [p1 loadItemForTypeIdentifier:@"com.example.bogus" options:nil completionHandler:^(id item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I load-bogus timeout=%d item=%s err=%@", !ok, got ? "non-nil" : "nil", errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    [p1 loadItemForTypeIdentifier:@"public.data" options:nil completionHandler:^(NSString *item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I load-wrongclass timeout=%d item=%s err=%@", !ok, got ? object_getClassName(got) : "nil", errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    out(@"== registerItem ==");
    NSItemProvider *p2 = [[NSItemProvider alloc] init];
    [p2 registerItemForTypeIdentifier:@"com.example.one" loadHandler:^(NSItemProviderCompletionHandler ch, Class expected, NSDictionary *options) {
        ch(@"one-value", nil);
    }];
    [p2 registerItemForTypeIdentifier:@"com.example.two" loadHandler:^(NSItemProviderCompletionHandler ch, Class expected, NSDictionary *options) {
        ch([NSData dataWithBytes:"two" length:3], nil);
    }];
    out(@"I reg types=%@", types(p2));
    [p2 loadItemForTypeIdentifier:@"com.example.one" options:nil completionHandler:^(id item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I reg-one timeout=%d isString=%d val=%@ err=%@", !ok, [got isKindOfClass:[NSString class]], got ?: @"nil", errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    [p2 loadItemForTypeIdentifier:@"com.example.two" options:nil completionHandler:^(NSData *item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I reg-two timeout=%d isData=%d len=%d err=%@", !ok, [got isKindOfClass:[NSData class]], (int)[got length], errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    [p2 registerItemForTypeIdentifier:@"com.example.one" loadHandler:^(NSItemProviderCompletionHandler ch, Class expected, NSDictionary *options) {
        ch(@"one-replaced", nil);
    }];
    out(@"I reg-again types=%@", types(p2));
    [p2 loadItemForTypeIdentifier:@"com.example.one" options:nil completionHandler:^(id item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I reg-one2 timeout=%d val=%@ err=%@", !ok, got ?: @"nil", errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    out(@"== data representation ==");
    NSItemProvider *p3 = [[NSItemProvider alloc] init];
    [p3 registerDataRepresentationForTypeIdentifier:@"com.example.data" visibility:NSItemProviderRepresentationVisibilityAll loadHandler:^NSProgress *(void (^ch)(NSData *, NSError *)) {
        ch([NSData dataWithBytes:"abcd" length:4], nil);
        return nil;
    }];
    out(@"I has-rep data-data=%d data-openinplace=%d",
        [p3 hasRepresentationConformingToTypeIdentifier:@"com.example.data" fileOptions:0],
        [p3 hasRepresentationConformingToTypeIdentifier:@"com.example.data" fileOptions:NSItemProviderFileOptionOpenInPlace]);
    out(@"I data types=%@ fileopts=%d has=%d has-text=%d",
        types(p3), (int)[[p3 registeredTypeIdentifiersWithFileOptions:NSItemProviderFileOptionOpenInPlace] count],
        [p3 hasItemConformingToTypeIdentifier:@"com.example.data"],
        [p3 hasItemConformingToTypeIdentifier:@"com.example.other"]);
    NSProgress *prog = [p3 loadDataRepresentationForTypeIdentifier:@"com.example.data" completionHandler:^(NSData *item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I data-load timeout=%d len=%d err=%@ progress=%s", !ok, (int)[got length], errStr(gerr), prog ? "non-nil" : "nil");
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    prog = [p3 loadDataRepresentationForTypeIdentifier:@"com.example.other" completionHandler:^(NSData *item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I data-miss timeout=%d item=%s err=%@ progress=%s", !ok, got ? "non-nil" : "nil", errStr(gerr), prog ? "non-nil" : "nil");
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    out(@"== file representation ==");
    NSString *tmpdir = [NSTemporaryDirectory() stringByAppendingPathComponent:@"f47ip"];
    [[NSFileManager defaultManager] removeItemAtPath:tmpdir error:NULL];
    [[NSFileManager defaultManager] createDirectoryAtPath:tmpdir withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *src = [tmpdir stringByAppendingPathComponent:@"src.txt"];
    [@"file-payload" writeToFile:src atomically:NO encoding:NSUTF8StringEncoding error:NULL];
    NSItemProvider *p4 = [[NSItemProvider alloc] init];
    [p4 registerFileRepresentationForTypeIdentifier:@"com.example.file" fileOptions:0 visibility:NSItemProviderRepresentationVisibilityAll loadHandler:^NSProgress *(void (^ch)(NSURL *, BOOL, NSError *)) {
        ch([NSURL fileURLWithPath:src], NO, nil);
        return nil;
    }];
    [p4 registerFileRepresentationForTypeIdentifier:@"com.example.inplace" fileOptions:NSItemProviderFileOptionOpenInPlace visibility:NSItemProviderRepresentationVisibilityAll loadHandler:^NSProgress *(void (^ch)(NSURL *, BOOL, NSError *)) {
        ch([NSURL fileURLWithPath:src], NO, nil);
        return nil;
    }];
    out(@"I file types=%@ opts=%d", types(p4), (int)[[p4 registeredTypeIdentifiersWithFileOptions:NSItemProviderFileOptionOpenInPlace] count]);
    __block BOOL inplace = NO;
    __block NSString *ipath = nil;
    prog = [p4 loadInPlaceFileRepresentationForTypeIdentifier:@"com.example.inplace" completionHandler:^(NSURL *url, BOOL isInPlace, NSError *error) {
        inplace = isInPlace;
        ipath = [[url path] copy];
        gerr = [error retain];
        dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I inplace timeout=%d same=%d isInPlace=%d err=%@", !ok, ipath ? [ipath isEqualToString:src] : 0, inplace, errStr(gerr));
    [ipath release]; [gerr release]; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    out(@"== object protocols ==");
    F47Writable *w = [[[F47Writable alloc] init] autorelease];
    NSItemProvider *p5 = [[NSItemProvider alloc] initWithObject:w];
    out(@"I obj types=%@", types(p5));
    [p5 loadDataRepresentationForTypeIdentifier:@"public.utf8-plain-text" completionHandler:^(NSData *item, NSError *error) {
        got = [item retain]; gerr = [error retain]; dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I obj load-data timeout=%d len=%d err=%@", !ok, (int)[got length], errStr(gerr));
    [got release]; [gerr release]; got = nil; gerr = nil; dispatch_release(s); s = dispatch_semaphore_create(0);

    out(@"I str-readable=%@", [[NSString readableTypeIdentifiersForItemProvider] componentsJoinedByString:@","]);
    out(@"I str-writable=%@", [[NSString writableTypeIdentifiersForItemProvider] componentsJoinedByString:@","]);
    out(@"I can-load readable=%d writable=%d", [p5 canLoadObjectOfClass:[F47Readable class]], [p5 canLoadObjectOfClass:[NSString class]]);
    __block id loaded = nil;
    [p5 loadObjectOfClass:[F47Readable class] completionHandler:^(id<NSItemProviderReading> object, NSError *error) {
        loaded = [object retain];
        dispatch_semaphore_signal(s);
    }];
    ok = waitFor(s);
    out(@"I load-object timeout=%d readable=%d text=%@", !ok, [loaded isKindOfClass:[F47Readable class]], [loaded text] ?: @"nil");
    [loaded release]; dispatch_release(s); s = dispatch_semaphore_create(0);

    NSItemProvider *p6 = [[NSItemProvider alloc] init];
    [p6 registerObject:w visibility:NSItemProviderRepresentationVisibilityAll];
    out(@"I reg-obj types=%@", types(p6));

    out(@"== copy ==");
    NSItemProvider *p7 = [p1 copy];
    out(@"I copy types=%@ has=%d", types(p7), [p7 hasItemConformingToTypeIdentifier:@"public.data"]);
    [p7 registerItemForTypeIdentifier:@"com.example.extra" loadHandler:^(NSItemProviderCompletionHandler ch, Class e, NSDictionary *o) { ch(@"x", nil); }];
    out(@"I copy-after types=%@ orig=%@", types(p7), types(p1));

    [p0 release]; [p1 release]; [p2 release]; [p3 release]; [p4 release]; [p5 release]; [p6 release]; [p7 release];
    [[NSFileManager defaultManager] removeItemAtPath:tmpdir error:NULL];
    [pool release];
    return 0;
}
