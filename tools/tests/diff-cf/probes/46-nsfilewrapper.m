#import <Foundation/Foundation.h>
#include <stdio.h>

static NSString *str(NSData *d) {
    if (!d) return nil;
    return [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease];
}
static void show(const char *l, NSFileWrapper *w) {
    if (!w) { printf("%s (nil)\n", l); return; }
    @try {
        int isDir = w.isDirectory;
        int isReg = w.isRegularFile;
        NSDictionary *attrs = w.fileAttributes;
        id perms = attrs[NSFilePosixPermissions];
        id type = attrs[NSFileType];
        int modPresent = attrs[NSFileModificationDate] != nil;
        NSString *contentsStr = isReg ? str(w.regularFileContents) : nil;
        BOOL ser = w.serializedRepresentation != nil;
        printf("%s dir=%d reg=%d link=%d pref=%s fname=%s perms=%s type=%s modPresent=%d contents=[%s] serNonNil=%d\n",
            l, isDir, isReg, w.isSymbolicLink,
            w.preferredFilename ? [w.preferredFilename UTF8String] : "(nil)",
            w.filename ? [w.filename UTF8String] : "(nil)",
            [[perms description] UTF8String],
            [[type description] UTF8String],
            modPresent,
            w.isRegularFile ? [contentsStr UTF8String] : "-",
            ser);
    } @catch (NSException *e) {
        printf("%s EXC %s\n", l, [e.name UTF8String]);
    }
}
#define TRYEXC(l, expr) @try { expr; printf("%s ok\n", l); } @catch (NSException *e) { printf("%s EXC %s\n", l, [e.name UTF8String]); }

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    @autoreleasepool {
        NSFileWrapper *f = [[NSFileWrapper alloc] initRegularFileWithContents:[@"hello" dataUsingEncoding:NSUTF8StringEncoding]];
        show("regular", f);
        TRYEXC("regular-fileWrappers", (void)f.fileWrappers);
        TRYEXC("regular-linkDest", (void)f.symbolicLinkDestinationURL);
        NSFileWrapper *nilc = [[NSFileWrapper alloc] initRegularFileWithContents:nil];
        printf("nil-contents len=%lu nil=%d\n", (unsigned long)[nilc.regularFileContents length], nilc.regularFileContents == nil);

        NSFileWrapper *child1 = [[NSFileWrapper alloc] initRegularFileWithContents:[@"one" dataUsingEncoding:NSUTF8StringEncoding]];
        NSFileWrapper *child2 = [[NSFileWrapper alloc] initRegularFileWithContents:[@"two" dataUsingEncoding:NSUTF8StringEncoding]];
        [child2 setPreferredFilename:@"two.txt"];
        NSFileWrapper *dir = [[NSFileWrapper alloc] initDirectoryWithFileWrappers:@{@"one.txt": child1, @"whatever": child2}];
        show("dir", dir);
        TRYEXC("dir-contents", (void)dir.regularFileContents);
        printf("dir-keys=%s child1pref=%s key2=%s keyDir=%s\n",
            [[[dir.fileWrappers allKeys] sortedArrayUsingSelector:@selector(compare:)] description].UTF8String,
            [child1.preferredFilename UTF8String],
            [dir keyForFileWrapper:child2].UTF8String,
            [dir keyForFileWrapper:dir] ? "set" : "(nil)");

        NSFileWrapper *dir2 = [[NSFileWrapper alloc] initDirectoryWithFileWrappers:@{}];
        printf("dirempty-children-count=%lu\n", (unsigned long)[dir2.fileWrappers count]);
        TRYEXC("add-nopref", (void)[dir2 addFileWrapper:[[NSFileWrapper alloc] initRegularFileWithContents:[@"x" dataUsingEncoding:NSUTF8StringEncoding]]]);
        NSFileWrapper *named = [[NSFileWrapper alloc] initRegularFileWithContents:[@"y" dataUsingEncoding:NSUTF8StringEncoding]];
        [named setPreferredFilename:@"named.txt"];
        printf("add-named key=%s count=%lu\n", [[dir2 addFileWrapper:named] UTF8String], (unsigned long)[dir2.fileWrappers count]);
        printf("add-regular key=%s\n", [[dir2 addRegularFileWithContents:[@"z" dataUsingEncoding:NSUTF8StringEncoding] preferredFilename:@"z.txt"] UTF8String]);
        NSFileWrapper *dup = [[NSFileWrapper alloc] initRegularFileWithContents:[@"dup" dataUsingEncoding:NSUTF8StringEncoding]];
        [dup setPreferredFilename:@"named.txt"];
        NSString *dupKey = [dir2 addFileWrapper:dup];
        printf("add-dup1 key=%s\n", [dupKey UTF8String]);
        NSFileWrapper *dup2 = [[NSFileWrapper alloc] initRegularFileWithContents:[@"dup" dataUsingEncoding:NSUTF8StringEncoding]];
        [dup2 setPreferredFilename:@"named.txt"];
        NSString *dup2Key = [dir2 addFileWrapper:dup2];
        printf("add-dup2 key=%s count=%lu\n", [dup2Key UTF8String], (unsigned long)[dir2.fileWrappers count]);
        [dir2 removeFileWrapper:named];
        printf("after-remove count=%lu keyNamed=%s\n", (unsigned long)[dir2.fileWrappers count], [dir2 keyForFileWrapper:named] ? "set" : "(nil)");
        TRYEXC("add-to-regular", (void)[f addFileWrapper:child1]);
        TRYEXC("add-regular-nilpref", (void)[dir2 addRegularFileWithContents:[@"n" dataUsingEncoding:NSUTF8StringEncoding] preferredFilename:nil]);
        TRYEXC("setpref-empty", [f setPreferredFilename:@""]);
        TRYEXC("setpref-nil", [f setPreferredFilename:nil]);

        NSFileWrapper *link = [[NSFileWrapper alloc] initSymbolicLinkWithDestinationURL:[NSURL fileURLWithPath:@"/tmp/target.txt"]];
        show("symlink", link);
        printf("link-dest=%s\n", [[link.symbolicLinkDestinationURL absoluteString] UTF8String]);
        TRYEXC("link-contents", (void)link.regularFileContents);

        f.preferredFilename = @"greeting.txt";
        NSFileWrapper *rt = [[NSFileWrapper alloc] initWithSerializedRepresentation:f.serializedRepresentation];
        show("roundtrip-regular", rt);
        NSFileWrapper *rtDir = [[NSFileWrapper alloc] initWithSerializedRepresentation:dir.serializedRepresentation];
        printf("roundtrip-dir children=%lu one=%s two=%s\n", (unsigned long)[rtDir.fileWrappers count],
            [str(((NSFileWrapper *)rtDir.fileWrappers[@"one.txt"]).regularFileContents) UTF8String],
            [str(((NSFileWrapper *)rtDir.fileWrappers[@"two.txt"]).regularFileContents) UTF8String]);
        NSFileWrapper *bad = [[NSFileWrapper alloc] initWithSerializedRepresentation:[@"garbage" dataUsingEncoding:NSUTF8StringEncoding]];
        printf("badser-nil=%d\n", bad == nil);

        TRYEXC("attrs-set-empty", [f setFileAttributes:@{}]);
        TRYEXC("attrs-set-nil", [f setFileAttributes:nil]);
        @try {
            [f setFileAttributes:@{NSFileType: NSFileTypeRegular, NSFilePosixPermissions: @420, NSFileModificationDate: [NSDate dateWithTimeIntervalSince1970:1700000000]}];
            printf("attrs-set-valid ok\n");
        } @catch (NSException *e) {
            printf("attrs-set-valid EXC %s\n", [e.name UTF8String]);
        }
        printf("attrs-valid perms=%s mod=%s\n", [[f.fileAttributes[NSFilePosixPermissions] description] UTF8String],
            [[f.fileAttributes[NSFileModificationDate] description] UTF8String]);

        NSString *tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:@"f12fwprobe46"];
        [[NSFileManager defaultManager] removeItemAtPath:tmp error:nil];
        [[NSFileManager defaultManager] createDirectoryAtPath:tmp withIntermediateDirectories:YES attributes:nil error:nil];
        NSError *err = nil;
        NSURL *outDir = [NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"outdir"]];
        BOOL ok = [dir writeToURL:outDir options:NSFileWrapperWritingAtomic originalContentsURL:nil error:&err];
        NSString *c1 = [NSString stringWithContentsOfFile:[tmp stringByAppendingPathComponent:@"outdir/one.txt"] encoding:NSUTF8StringEncoding error:nil];
        printf("write-dir ok=%d errNil=%d content1=%s fname=%s\n", ok, err == nil, [c1 UTF8String], dir.filename ? [dir.filename UTF8String] : "(nil)");
        printf("dir-matches-inmemory=%d\n", [dir matchesContentsOfURL:outDir]);

        NSFileWrapper *readDir = [[NSFileWrapper alloc] initWithURL:outDir options:0 error:&err];
        show("read-dir", readDir);
        printf("read-dir children=%lu matches-self=%d childContent=%s\n", (unsigned long)[readDir.fileWrappers count],
            [readDir matchesContentsOfURL:outDir], [str([readDir.fileWrappers valueForKeyPath:@"one.txt.regularFileContents"]) UTF8String]);

        NSFileWrapper *sf = [[NSFileWrapper alloc] initRegularFileWithContents:[@"hello" dataUsingEncoding:NSUTF8StringEncoding]];
        NSURL *deepURL = [NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"nope/deep/f.txt"]];
        err = nil;
        ok = [sf writeToURL:deepURL options:0 originalContentsURL:nil error:&err];
        printf("write-missing-parent ok=%d domain=%s code=%ld underCode=%ld\n", ok, [err.domain UTF8String], (long)err.code, (long)[err.userInfo[NSUnderlyingErrorKey] code]);
        NSURL *fileOut = [NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"single.txt"]];
        err = nil;
        ok = [sf writeToURL:fileOut options:NSFileWrapperWritingWithNameUpdating originalContentsURL:nil error:&err];
        printf("write-file ok=%d fname=%s matches=%d\n", ok, sf.filename ? [sf.filename UTF8String] : "(nil)", [sf matchesContentsOfURL:fileOut]);
        [@"changed!" writeToFile:[tmp stringByAppendingPathComponent:@"single.txt"] atomically:NO encoding:NSUTF8StringEncoding error:nil];
        [[NSFileManager defaultManager] setAttributes:@{NSFileModificationDate: sf.fileAttributes[NSFileModificationDate]} ofItemAtPath:[tmp stringByAppendingPathComponent:@"single.txt"] error:nil];
        printf("matches-contentChanged-modRestored=%d\n", [sf matchesContentsOfURL:fileOut]);

        [@"target-body" writeToFile:[tmp stringByAppendingPathComponent:@"target.txt"] atomically:NO encoding:NSUTF8StringEncoding error:nil];
        NSFileWrapper *lnk = [[NSFileWrapper alloc] initSymbolicLinkWithDestinationURL:[NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"target.txt"]]];
        [lnk setPreferredFilename:@"lnk"];
        NSURL *linkOut = [NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"lnk"]];
        ok = [lnk writeToURL:linkOut options:0 originalContentsURL:nil error:&err];
        NSFileWrapper *readLink = [[NSFileWrapper alloc] initWithURL:linkOut options:0 error:&err];
        printf("link writeOk=%d readIsLink=%d matches=%d\n", ok, readLink.isSymbolicLink, [readLink matchesContentsOfURL:linkOut]);
        NSFileWrapper *dangle = [[NSFileWrapper alloc] initSymbolicLinkWithDestinationURL:[NSURL fileURLWithPath:@"/nonexistent-xyz/target"]];
        [dangle setPreferredFilename:@"dangle"];
        NSURL *dangleOut = [NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"dangle"]];
        [dangle writeToURL:dangleOut options:0 originalContentsURL:nil error:&err];
        err = nil;
        NSFileWrapper *readDangle = [[NSFileWrapper alloc] initWithURL:dangleOut options:0 error:&err];
        printf("read-dangling nil=%d domain=%s code=%ld\n", readDangle == nil, [err.domain UTF8String], (long)err.code);

        err = nil;
        NSFileWrapper *missing = [[NSFileWrapper alloc] initWithURL:[NSURL fileURLWithPath:@"/nonexistent-f12/nope"] options:0 error:&err];
        printf("read-missing nil=%d domain=%s code=%ld underCode=%ld\n", missing == nil, [err.domain UTF8String], (long)err.code, (long)[err.userInfo[NSUnderlyingErrorKey] code]);

        NSFileWrapper *dirUpd = [[NSFileWrapper alloc] initDirectoryWithFileWrappers:@{}];
        NSURL *dir2Out = [NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"dir2"]];
        NSFileWrapper *kid2 = [[NSFileWrapper alloc] initRegularFileWithContents:[@"zz" dataUsingEncoding:NSUTF8StringEncoding]];
        [kid2 setPreferredFilename:@"kid2.txt"];
        [dir2 addFileWrapper:kid2];
        ok = [dir2 writeToURL:dir2Out options:NSFileWrapperWritingWithNameUpdating originalContentsURL:nil error:&err];
        printf("write-dir2 ok=%d dirFname=%s kidFname=%s\n", ok, dir2.filename ? [dir2.filename UTF8String] : "(nil)", kid2.filename ? [kid2.filename UTF8String] : "(nil)");
        err = nil;
        ok = [dir2 writeToURL:dir2Out options:0 originalContentsURL:nil error:&err];
        printf("rewrite-dir2 ok=%d errNull=%d\n", ok, err == nil);
        err = nil;
        ok = [dirUpd writeToURL:dir2Out options:0 originalContentsURL:nil error:&err];
        printf("write-empty-over-dir2 ok=%d errNull=%d\n", ok, err == nil);
        err = nil;
        ok = [readDir readFromURL:outDir options:NSFileWrapperReadingImmediate error:&err];
        printf("readFromURL ok=%d children=%lu\n", ok, (unsigned long)[readDir.fileWrappers count]);
    }
    return 0;
}
