// SPDX-License-Identifier: MPL-2.0
// F121: NSFileManager URL/directory/attributes interop + NSURL file helpers.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>

static NSString *basePath;
static NSString *homePath;
static NSString *cwdPath;

static NSString *norm(NSString *s) {
    if (s == nil) return @"nil";
    if (cwdPath != nil && [cwdPath length] > 1)
        s = [s stringByReplacingOccurrencesOfString:cwdPath withString:@"<CWD>"];
    if (basePath != nil)
        s = [s stringByReplacingOccurrencesOfString:basePath withString:@"<TMP>"];
    if (homePath != nil && [homePath length] > 1)
        s = [s stringByReplacingOccurrencesOfString:homePath withString:@"<HOME>"];
    return s;
}

static void emit(NSString *label, NSString *value) {
    printf("%s: %s\n", [label UTF8String], [(value ?: @"nil") UTF8String]);
}

static NSString *bs(BOOL v) { return v ? @"YES" : @"NO"; }

static NSString *errs(NSError *e) {
    if (e == nil) return @"nil";
    return [NSString stringWithFormat:@"%@ %ld", [e domain], (long)[e code]];
}

static NSString *hexs(const unsigned char *p, NSUInteger n) {
    NSMutableString *r = [NSMutableString string];
    NSUInteger i;
    for (i = 0; i < n; i++) [r appendFormat:@"%02x", (unsigned)p[i]];
    return r;
}

static NSString *names(NSArray *urls) {
    NSMutableArray *a = [NSMutableArray array];
    NSUInteger i;
    for (i = 0; i < [urls count]; i++) {
        NSURL *u = [urls objectAtIndex:i];
        NSString *n = [u lastPathComponent];
        [a addObject:(n ?: @"nil")];
    }
    [a sortUsingSelector:@selector(compare:)];
    return [a componentsJoinedByString:@" "];
}

static NSURL *furlish(NSString *p, BOOL isDir) {
    NSURL *u;
    if ([NSURL respondsToSelector:@selector(fileURLWithPath:isDirectory:)])
        u = [NSURL fileURLWithPath:p isDirectory:isDir];
    else
        u = [NSURL fileURLWithPath:p];
    return u;
}

static void fsrCheck(NSString *label, NSURL *u, NSUInteger maxLen) {
    char buf[4096];
    BOOL ok;
    size_t prefix, i;
    NSMutableString *tail = [NSMutableString string];
    memset(buf, 0x7f, sizeof(buf));
    ok = [u getFileSystemRepresentation:buf maxLength:maxLen];
    if (!ok) {
        emit(label, @"NO");
        return;
    }
    prefix = strlen([[basePath decomposedStringWithCanonicalMapping] UTF8String]);
    for (i = 0; i < 12 && prefix + i < sizeof(buf); i++) {
        unsigned char c = (unsigned char)buf[prefix + i];
        [tail appendFormat:@"%02x", c];
        if (c == 0) break;
    }
    emit(label, [NSString stringWithFormat:@"YES tail=%@", tail]);
}

static void contentsCheck(NSString *label, NSURL *u, NSArray *keys, NSDirectoryEnumerationOptions opts) {
    NSError *e = nil;
    NSArray *r = [[NSFileManager defaultManager] contentsOfDirectoryAtURL:u includingPropertiesForKeys:keys options:opts error:&e];
    if (r == nil) {
        emit(label, [NSString stringWithFormat:@"nil err=%@", errs(e)]);
        return;
    }
    NSMutableArray *parts = [NSMutableArray array];
    NSUInteger i;
    for (i = 0; i < [r count]; i++) {
        NSURL *x = [r objectAtIndex:i];
        NSString *n = [x lastPathComponent];
        NSString *slash = [[x absoluteString] hasSuffix:@"/"] ? @"S" : @"F";
        NSString *d = @"?";
        if (keys != nil) {
            NSError *ke = nil;
            NSDictionary *v = [x resourceValuesForKeys:keys error:&ke];
            id isDir = [v objectForKey:@"NSURLIsDirectoryKey"];
            if (isDir != nil) d = [isDir boolValue] ? @"D" : @"N";
            else d = [NSString stringWithFormat:@"ERR(%@)", errs(ke)];
        }
        [parts addObject:[NSString stringWithFormat:@"%@:%@:%@", (n ?: @"nil"), slash, d]];
    }
    [parts sortUsingSelector:@selector(compare:)];
    emit(label, [NSString stringWithFormat:@"[%@]", [parts componentsJoinedByString:@" "]]);
}

static void attrsCheck(NSString *label, NSString *path) {
    NSError *e = nil;
    NSDictionary *d = [[NSFileManager defaultManager] attributesOfFileSystemForPath:path error:&e];
    if (d == nil) {
        emit(label, [NSString stringWithFormat:@"nil err=%@", errs(e)]);
        return;
    }
    NSArray *keys = [[d allKeys] sortedArrayUsingSelector:@selector(compare:)];
    NSMutableArray *parts = [NSMutableArray array];
    NSUInteger i;
    for (i = 0; i < [keys count]; i++) {
        NSString *k = [keys objectAtIndex:i];
        id v = [d objectForKey:k];
        NSString *cls = [v isKindOfClass:[NSNumber class]] ? @"N" : ([v isKindOfClass:[NSString class]] ? @"S" : @"?");
        [parts addObject:[NSString stringWithFormat:@"%@=%@", k, cls]];
    }
    emit(label, [NSString stringWithFormat:@"[%@]", [parts componentsJoinedByString:@" "]]);
}

static void subpathsCheck(NSString *label, NSString *path) {
    NSError *e = nil;
    NSArray *r = [[NSFileManager defaultManager] subpathsOfDirectoryAtPath:path error:&e];
    if (r == nil) {
        emit(label, [NSString stringWithFormat:@"nil err=%@", errs(e)]);
        return;
    }
    NSArray *sorted = [r sortedArrayUsingSelector:@selector(compare:)];
    emit(label, [NSString stringWithFormat:@"[%@]", [sorted componentsJoinedByString:@" "]]);
}

static void linkCheck(NSString *label, NSString *src, NSString *dst) {
    NSError *e = nil;
    BOOL ok = [[NSFileManager defaultManager] linkItemAtPath:src toPath:dst error:&e];
    emit(label, [NSString stringWithFormat:@"%@ err=%@", bs(ok), errs(e)]);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        NSFileManager *fm = [NSFileManager defaultManager];
        char tmpl[] = "/tmp/F121-probe-XXXXXX";
        char *mk = mkdtemp(tmpl);
        if (mk == NULL) { printf("mkdtemp failed\n"); return 1; }
        if (chdir(mk) != 0) { printf("chdir failed\n"); return 1; }
        basePath = [[NSString stringWithUTF8String:mk] retain];
        homePath = [NSHomeDirectory() retain];
        cwdPath = [[fm currentDirectoryPath] retain];

        NSString *d1 = [basePath stringByAppendingPathComponent:@"d1"];
        NSString *sub = [d1 stringByAppendingPathComponent:@"sub"];
        NSString *hidden = [d1 stringByAppendingPathComponent:@".h.txt"];
        NSString *a = [d1 stringByAppendingPathComponent:@"a.txt"];
        NSString *bb = [d1 stringByAppendingPathComponent:@"b.dat"];
        NSString *c = [sub stringByAppendingPathComponent:@"c.txt"];
        NSString *empty = [basePath stringByAppendingPathComponent:@"empty"];
        NSString *link = [basePath stringByAppendingPathComponent:@"link"];
        NSString *dangling = [basePath stringByAppendingPathComponent:@"dangling"];

        [fm createDirectoryAtPath:sub withIntermediateDirectories:YES attributes:nil error:NULL];
        [fm createDirectoryAtPath:empty withIntermediateDirectories:YES attributes:nil error:NULL];
        [[NSData dataWithBytes:"aaaa" length:4] writeToFile:a atomically:NO];
        [[NSData dataWithBytes:"bbbb" length:4] writeToFile:bb atomically:NO];
        [[NSData dataWithBytes:"cccc" length:4] writeToFile:hidden atomically:NO];
        [[NSData dataWithBytes:"dddd" length:4] writeToFile:c atomically:NO];
        symlink([a fileSystemRepresentation], [link fileSystemRepresentation]);
        symlink("/nonexistent-target", [dangling fileSystemRepresentation]);

        // ---- NSURL fileURLWithPath:isDirectory:
        NSURL *uFile = furlish(a, NO);
        NSURL *uDir = furlish(d1, YES);
        NSURL *uDirNo = furlish(d1, NO);
        NSURL *uFileYes = furlish(a, YES);
        emit(@"url.file.abs", norm([uFile absoluteString]));
        emit(@"url.file.path", norm([uFile path]));
        emit(@"url.dir.abs", norm([uDir absoluteString]));
        emit(@"url.dir.path", norm([uDir path]));
        emit(@"url.dirNo.abs", norm([uDirNo absoluteString]));
        emit(@"url.fileYes.abs", norm([uFileYes absoluteString]));
        emit(@"url.dir.isfileurl", bs([uDir isFileURL]));
        NSURL *uRel = furlish(@"relname", NO);
        emit(@"url.rel.abs", norm([uRel absoluteString]));
        NSURL *uSlash = furlish([d1 stringByAppendingString:@"/"], NO);
        emit(@"url.trailing.abs", norm([uSlash absoluteString]));
        NSURL *uEmpty = furlish(@"", NO);
        emit(@"url.empty.abs", norm([uEmpty absoluteString]));
        emit(@"url.empty.path", norm([uEmpty path]));

        // ---- NSURL getFileSystemRepresentation:maxLength:
        NSString *nfc = [basePath stringByAppendingPathComponent:@"caf\u00e9"];
        NSURL *uNfc = furlish(nfc, NO);
        fsrCheck(@"fsr.nfc.exact", uNfc, 4096);
        fsrCheck(@"fsr.nfc.small", uNfc, [nfc lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
        fsrCheck(@"fsr.nfc.zero", uNfc, 0);
        NSURL *uEmpty2 = furlish(@"", NO);
        fsrCheck(@"fsr.empty", uEmpty2, 64);
        fsrCheck(@"fsr.file", uFile, 4096);

        // ---- NSURL checkResourceIsReachableAndReturnError:
        NSError *e = nil;
        BOOL rch;
        rch = [uFile checkResourceIsReachableAndReturnError:&e];
        emit(@"reach.file", [NSString stringWithFormat:@"%@ err=%@", bs(rch), errs(e)]);
        e = nil;
        rch = [uDir checkResourceIsReachableAndReturnError:&e];
        emit(@"reach.dir", [NSString stringWithFormat:@"%@ err=%@", bs(rch), errs(e)]);
        e = nil;
        rch = [furlish([basePath stringByAppendingPathComponent:@"missing"], NO) checkResourceIsReachableAndReturnError:&e];
        emit(@"reach.missing", [NSString stringWithFormat:@"%@ err=%@", bs(rch), errs(e)]);
        e = nil;
        rch = [[NSURL URLWithString:@"http://example.com/"] checkResourceIsReachableAndReturnError:&e];
        emit(@"reach.http", [NSString stringWithFormat:@"%@ err=%@", bs(rch), errs(e)]);

        // ---- contentsOfDirectoryAtURL:includingPropertiesForKeys:options:error:
        contentsCheck(@"contents.dir", uDir, nil, 0);
        contentsCheck(@"contents.dir.keys", uDir, [NSArray arrayWithObjects:@"NSURLIsDirectoryKey", @"NSURLNameKey", nil], 0);
        contentsCheck(@"contents.dir.nohidden", uDir, nil, NSDirectoryEnumerationSkipsHiddenFiles);
        contentsCheck(@"contents.dir.norecurse", uDir, nil, NSDirectoryEnumerationSkipsSubdirectoryDescendants);
        contentsCheck(@"contents.empty", furlish(empty, YES), nil, 0);
        contentsCheck(@"contents.missing", furlish([basePath stringByAppendingPathComponent:@"missing"], YES), nil, 0);
        contentsCheck(@"contents.file", uFile, nil, 0);
        contentsCheck(@"contents.rel", furlish(@"relative-dir", YES), nil, 0);

        // ---- attributesOfFileSystemForPath:error:
        attrsCheck(@"fsattrs.dir", d1);
        attrsCheck(@"fsattrs.file", a);
        attrsCheck(@"fsattrs.missing", [basePath stringByAppendingPathComponent:@"missing"]);

        // ---- stringWithFileSystemRepresentation:length:
        emit(@"sfr.ascii", [fm stringWithFileSystemRepresentation:"abc" length:3]);
        emit(@"sfr.zero", [fm stringWithFileSystemRepresentation:"abc" length:0]);
        {
            const char nfd[] = { (char)0x65, (char)0xcc, (char)0x81 };
            NSString *s = [fm stringWithFileSystemRepresentation:nfd length:3];
            NSUInteger i, n = [s length];
            NSMutableString *h = [NSMutableString string];
            for (i = 0; i < n; i++) [h appendFormat:@"%04x", (unsigned)[s characterAtIndex:i]];
            emit(@"sfr.nfd", (s ? h : @"nil"));
        }
        emit(@"sfr.nul", [fm stringWithFileSystemRepresentation:"a\0b" length:3]);
        {
            const char bad[] = { (char)0xff, (char)0xfe };
            emit(@"sfr.bad", [fm stringWithFileSystemRepresentation:bad length:2]);
        }

        // ---- subpathsOfDirectoryAtPath:error:
        subpathsCheck(@"subpaths.d1", d1);
        subpathsCheck(@"subpaths.empty", empty);
        subpathsCheck(@"subpaths.missing", [basePath stringByAppendingPathComponent:@"missing"]);
        subpathsCheck(@"subpaths.file", a);
        subpathsCheck(@"subpaths.link", link);

        // ---- linkItemAtPath:toPath:error:
        NSString *hard = [basePath stringByAppendingPathComponent:@"hard.txt"];
        linkCheck(@"link.ok", a, hard);
        {
            NSDictionary *at = [fm attributesOfItemAtPath:hard error:NULL];
            emit(@"link.refcount", [NSString stringWithFormat:@"refcount=%@ size=%@",
                [at objectForKey:NSFileReferenceCount], [at objectForKey:NSFileSize]]);
        }
        linkCheck(@"link.exists", a, hard);
        linkCheck(@"link.missing", [basePath stringByAppendingPathComponent:@"missing"], [basePath stringByAppendingPathComponent:@"x"]);

        // cleanup
        [fm removeItemAtPath:basePath error:NULL];
    }
    return 0;
}
