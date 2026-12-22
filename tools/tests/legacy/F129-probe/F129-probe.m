// SPDX-License-Identifier: MPL-2.0
// F129: NSDictionary family breadth - the NSFileAttributes category, the
// URL/error property-list APIs and shared key sets. Differential probe:
// the golden is two identical host runs.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>

// NSSharedKeySet is private: its accessors are declared nowhere public.
@interface NSObject (F129SharedKeySet)
- (NSUInteger)count;
- (NSUInteger)indexForKey:(id)key;
- (id)keyAtIndex:(NSUInteger)index;
@end

static void p(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n");
}

// printf has no %@: print object descriptions through %s.
static const char *str(id o) {
    return o ? [[o description] UTF8String] : "nil";
}

static NSString *sortedPairs(NSDictionary *d) {
    NSArray *keys = [[d allKeys] sortedArrayUsingSelector:@selector(compare:)];
    NSMutableString *m = [NSMutableString string];
    for (NSUInteger i = 0; i < [keys count]; i++) {
        id k = [keys objectAtIndex:i];
        if (i) [m appendString:@" "];
        [m appendFormat:@"%@=%@", k, [d objectForKey:k]];
    }
    return m;
}

static void printError(NSError *e) {
    if (!e) { p("  err=nil"); return; }
    p("  err=%s/%ld", str([e domain]), (long)[e code]);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        // ---------- NSFileAttributes category ----------
        NSDate *creation = [NSDate dateWithTimeIntervalSince1970:1000];
        NSNumber *owner = [NSNumber numberWithInt:501];
        NSNumber *group = [NSNumber numberWithInt:20];
        NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
            [NSNumber numberWithLongLong:12345], NSFileSystemNumber,
            [NSNumber numberWithUnsignedLongLong:678], NSFileSystemFileNumber,
            [NSNumber numberWithBool:YES], NSFileExtensionHidden,
            [NSNumber numberWithUnsignedLong:0x74787421], NSFileHFSCreatorCode,
            [NSNumber numberWithUnsignedLong:0x54455854], NSFileHFSTypeCode,
            [NSNumber numberWithBool:YES], NSFileImmutable,
            [NSNumber numberWithBool:YES], NSFileAppendOnly,
            creation, NSFileCreationDate,
            owner, NSFileOwnerAccountID,
            group, NSFileGroupOwnerAccountID,
            [NSNumber numberWithLongLong:-2], NSFileSize,
            [NSNumber numberWithUnsignedInt:0644], NSFilePosixPermissions,
            nil];
        p("attrs fsNumber=%ld", (long)[d fileSystemNumber]);
        p("attrs fsFileNumber=%lu", (unsigned long)[d fileSystemFileNumber]);
        p("attrs extHidden=%d", (int)[d fileExtensionHidden]);
        p("attrs hfsCreator=0x%lx", (unsigned long)[d fileHFSCreatorCode]);
        p("attrs hfsType=0x%lx", (unsigned long)[d fileHFSTypeCode]);
        p("attrs immutable=%d", (int)[d fileIsImmutable]);
        p("attrs appendOnly=%d", (int)[d fileIsAppendOnly]);
        p("attrs creationSame=%d creation=%.1f", (int)([d fileCreationDate] == creation),
          [[d fileCreationDate] timeIntervalSince1970]);
        p("attrs ownerSame=%d owner=%d", (int)([d fileOwnerAccountID] == owner),
          [[d fileOwnerAccountID] intValue]);
        p("attrs groupSame=%d group=%d", (int)([d fileGroupOwnerAccountID] == group),
          [[d fileGroupOwnerAccountID] intValue]);
        p("attrs size=%lld", (long long)[d fileSize]);
        p("attrs posix=%lu", (unsigned long)[d filePosixPermissions]);

        NSDictionary *empty = [NSDictionary dictionary];
        p("empty fsNumber=%ld fsFileNumber=%lu extHidden=%d", (long)[empty fileSystemNumber],
          (unsigned long)[empty fileSystemFileNumber], (int)[empty fileExtensionHidden]);
        p("empty hfsCreator=0x%lx hfsType=0x%lx immutable=%d appendOnly=%d",
          (unsigned long)[empty fileHFSCreatorCode], (unsigned long)[empty fileHFSTypeCode],
          (int)[empty fileIsImmutable], (int)[empty fileIsAppendOnly]);
        p("empty creation=%s owner=%s group=%s size=%lld", [empty fileCreationDate] ? "set" : "nil",
          [empty fileOwnerAccountID] ? "set" : "nil", [empty fileGroupOwnerAccountID] ? "set" : "nil",
          (long long)[empty fileSize]);

        // string values pin the conversion selectors (host: integerValue,
        // boolValue, longLongValue; values a real attributes dict can hold).
        NSDictionary *s = [NSDictionary dictionaryWithObjectsAndKeys:
            @"99", NSFileSystemNumber, @"1", NSFileExtensionHidden,
            @"123", NSFileSize, @"yes", NSFileImmutable, nil];
        p("str fsNumber=%ld extHidden=%d size=%lld immutable=%d", (long)[s fileSystemNumber],
          (int)[s fileExtensionHidden], (long long)[s fileSize], (int)[s fileIsImmutable]);

        // ---------- URL/error property list APIs ----------
        NSString *dir = [NSString stringWithFormat:@"/tmp/f129probe.%d", getpid()];
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
        NSString *good = [dir stringByAppendingPathComponent:@"good.plist"];
        NSDictionary *plist = [NSDictionary dictionaryWithObjectsAndKeys:
            @"v", @"k", [NSNumber numberWithInt:3], @"n", nil];
        NSError *err = nil;
        BOOL w = [plist writeToURL:[NSURL fileURLWithPath:good] error:&err];
        p("write good=%d", (int)w);
        printError(err);
        NSData *raw = [NSData dataWithContentsOfFile:good];
        p("written len>0=%d xml=%d", (int)([raw length] > 0),
          (int)([[[NSString alloc] initWithData:raw encoding:NSUTF8StringEncoding] hasPrefix:@"<?xml"]));
        NSDictionary *rt = [NSPropertyListSerialization propertyListWithData:raw options:0 format:NULL error:NULL];
        p("written roundtrip=%s", str(sortedPairs(rt)));

        err = nil;
        NSDictionary *r = [NSDictionary dictionaryWithContentsOfURL:[NSURL fileURLWithPath:good] error:&err];
        p("read good count=%lu k=%s", (unsigned long)[r count], str([r objectForKey:@"k"]));
        printError(err);

        NSString *missing = [dir stringByAppendingPathComponent:@"missing.plist"];
        err = nil;
        r = [NSDictionary dictionaryWithContentsOfURL:[NSURL fileURLWithPath:missing] error:&err];
        p("read missing r=%s", r ? "set" : "nil");
        printError(err);

        NSString *bad = [dir stringByAppendingPathComponent:@"bad.plist"];
        [@"not a plist {{{" writeToFile:bad atomically:NO encoding:NSUTF8StringEncoding error:NULL];
        err = nil;
        r = [NSDictionary dictionaryWithContentsOfURL:[NSURL fileURLWithPath:bad] error:&err];
        p("read bad r=%s", r ? "set" : "nil");
        printError(err);

        NSString *arr = [dir stringByAppendingPathComponent:@"array.plist"];
        [[NSArray arrayWithObject:@"x"] writeToFile:arr atomically:NO];
        err = nil;
        r = [NSDictionary dictionaryWithContentsOfURL:[NSURL fileURLWithPath:arr] error:&err];
        p("read array r=%s", r ? "set" : "nil");
        printError(err);

        err = nil;
        w = [plist writeToURL:[NSURL URLWithString:@"http://example.invalid/x.plist"] error:&err];
        p("write http=%d", (int)w);
        printError(err);

        err = nil;
        w = [plist writeToURL:[NSURL fileURLWithPath:@"/nonexistent-dir/x.plist"] error:&err];
        p("write nodir=%d", (int)w);
        printError(err);

        err = nil;
        NSDictionary *r2 = [[NSDictionary alloc] initWithContentsOfURL:[NSURL fileURLWithPath:good] error:&err];
        p("init read count=%lu", (unsigned long)[r2 count]);
        printError(err);
        [r2 release];
        [fm removeItemAtPath:dir error:NULL];

        // ---------- shared key sets ----------
        NSArray *keys = [NSArray arrayWithObjects:@"a", @"b", @"c", nil];
        id ks = [NSDictionary sharedKeySetForKeys:keys];
        p("ks class=%s count=%lu", str([ks class]), (unsigned long)[ks count]);
        NSMutableArray *indices = [NSMutableArray array];
        for (NSUInteger i = 0; i < [keys count]; i++) {
            id k = [keys objectAtIndex:i];
            NSUInteger idx = [ks indexForKey:k];
            p("ks key=%s inrange=%d roundtrip=%d", str(k), (int)(idx < [ks count]),
              (int)(idx < [ks count] && [[ks keyAtIndex:idx] isEqual:k]));
            [indices addObject:[NSNumber numberWithUnsignedInteger:idx]];
        }
        [indices sortUsingSelector:@selector(compare:)];
        p("ks distinct=%d dense=%d", (int)([[NSSet setWithArray:indices] count] == [keys count]),
          (int)([[indices objectAtIndex:0] unsignedIntegerValue] == 0 &&
               [[indices objectAtIndex:[indices count] - 1] unsignedIntegerValue] == [keys count] - 1));
        p("ks absent=%d", (int)([ks indexForKey:@"z"] == NSNotFound));

        NSMutableDictionary *md = [NSMutableDictionary dictionaryWithSharedKeySet:ks];
        p("md mutable=%d count=%lu", (int)[md isKindOfClass:[NSMutableDictionary class]],
          (unsigned long)[md count]);
        [md setObject:@"A" forKey:@"a"];
        [md setObject:@"Z" forKey:@"z"];
        p("md count=%lu a=%s z=%s b=%s", (unsigned long)[md count], str([md objectForKey:@"a"]),
          str([md objectForKey:@"z"]), [md objectForKey:@"b"] ? "set" : "nil");
        [md removeObjectForKey:@"a"];
        p("md removed count=%lu a=%s", (unsigned long)[md count], [md objectForKey:@"a"] ? "set" : "nil");

        id emptyKs = [NSDictionary sharedKeySetForKeys:[NSArray array]];
        p("emptyks count=%lu absent=%d", (unsigned long)[emptyKs count],
          (int)([emptyKs indexForKey:@"a"] == NSNotFound));

        id dupKs = [NSDictionary sharedKeySetForKeys:[NSArray arrayWithObjects:@"a", @"a", @"b", nil]];
        NSUInteger da = [dupKs indexForKey:@"a"], db = [dupKs indexForKey:@"b"];
        p("dupks count=%lu a=%d b=%d", (unsigned long)[dupKs count],
          (int)(da < [dupKs count] && [[dupKs keyAtIndex:da] isEqual:@"a"]),
          (int)(db < [dupKs count] && [[dupKs keyAtIndex:db] isEqual:@"b"]));
    }
    return 0;
}
