// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// Compact host unit test for FLFileOps file operations.

#import <Cocoa/Cocoa.h>
#import "../FLFileModel.h"
#import "../FLFileOps.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int g_checks = 0;
static int g_failures = 0;

static void check(BOOL cond, const char *name) {
    g_checks++;
    if (!cond) {
        g_failures++;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

int main(void) {
    @autoreleasepool {
        NSFileManager *fm = [NSFileManager defaultManager];
        NSString *root = [NSString stringWithFormat:@"/tmp/test-flfileops-%d", (int)getpid()];
        [fm removeItemAtPath:root error:nil];
        NSError *err = nil;
        check([fm createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:&err],
              "create temp root");

        /* 1. Unique folder creation */
        NSString *dirA = nil;
        NSString *dirA2 = nil;
        check([FLFileOps createNewFolderInDirectory:root baseName:@"Alpha" createdPath:&dirA error:&err],
              "create Alpha");
        check([FLFileOps createNewFolderInDirectory:root baseName:@"Alpha" createdPath:&dirA2 error:&err],
              "create Alpha 2");
        check(dirA != nil && dirA2 != nil && ![dirA isEqualToString:dirA2], "unique folder names");
        check([[dirA2 lastPathComponent] isEqualToString:@"Alpha 2"], "Alpha 2 suffix");

        /* 2. Duplicate & rename */
        NSString *file1 = [root stringByAppendingPathComponent:@"note.txt"];
        check([@"hello" writeToFile:file1 atomically:YES encoding:NSUTF8StringEncoding error:&err],
              "write note.txt");
        NSString *dupPath = nil;
        check([FLFileOps duplicateItemAtPath:file1 newPath:&dupPath error:&err], "duplicate note.txt");
        check(dupPath != nil && [[dupPath lastPathComponent] isEqualToString:@"note copy.txt"],
              "duplicate naming");
        NSString *renPath = nil;
        check([FLFileOps renameItemAtPath:dupPath toNewName:@"moved.txt" newPath:&renPath error:&err],
              "rename duplicate");
        check(renPath != nil && [fm fileExistsAtPath:renPath] && ![fm fileExistsAtPath:dupPath],
              "rename moved file");

        /* 3. Pasteboard copy + paste */
        [FLFileOps copyPathsToPasteboard:@[ file1 ] cut:NO];
        check([FLFileOps hasPasteboardFiles], "pasteboard has files after copy");
        NSArray<NSString *> *pasted = nil;
        check([FLFileOps pasteItemsIntoDirectory:dirA createdPaths:&pasted error:&err],
              "paste copy into Alpha");
        check(pasted.count == 1 && [fm fileExistsAtPath:pasted[0]] && [fm fileExistsAtPath:file1],
              "paste copy preserves source");

        /* 4. Pasteboard cut + paste */
        NSString *cutSrc = [root stringByAppendingPathComponent:@"cutme.txt"];
        check([@"cut" writeToFile:cutSrc atomically:YES encoding:NSUTF8StringEncoding error:&err],
              "write cutme.txt");
        [FLFileOps copyPathsToPasteboard:@[ cutSrc ] cut:YES];
        NSArray<NSString *> *cutPasted = nil;
        check([FLFileOps pasteItemsIntoDirectory:dirA createdPaths:&cutPasted error:&err],
              "paste cut into Alpha");
        check(cutPasted.count == 1 && [fm fileExistsAtPath:cutPasted[0]] && ![fm fileExistsAtPath:cutSrc],
              "paste cut moves source");

        /* 5. moveItemsAtPaths conflict handling (Alpha already contains note.txt) */
        NSString *conflictSrc = [root stringByAppendingPathComponent:@"note.txt"];
        NSArray<NSString *> *moved = nil;
        err = nil;
        check([FLFileOps moveItemsAtPaths:@[ conflictSrc, renPath ]
                              toDirectory:dirA
                               movedPaths:&moved
                                    error:&err],
              "moveItemsAtPaths multi with conflict");
        check(moved.count == 2, "moved 2 items");
        check(moved.count == 2 && [[moved[0] lastPathComponent] isEqualToString:@"note 2.txt"],
              "conflict resolved to note 2.txt");
        check(![fm fileExistsAtPath:conflictSrc] && ![fm fileExistsAtPath:renPath],
              "sources removed after move");

        /* 6. moveItemsAtPaths rejects moving dir into itself */
        NSString *subDir = [dirA stringByAppendingPathComponent:@"Sub"];
        check([fm createDirectoryAtPath:subDir withIntermediateDirectories:YES attributes:nil error:&err],
              "create subdir");
        err = nil;
        check(![FLFileOps moveItemsAtPaths:@[ dirA ] toDirectory:subDir movedPaths:NULL error:&err],
              "reject move into self subdir");
        check(err != nil, "self-move sets error");

        /* 7. moveItemsAtPaths rejects non-directory destination */
        NSString *notDir = [root stringByAppendingPathComponent:@"notdir.txt"];
        check([@"x" writeToFile:notDir atomically:YES encoding:NSUTF8StringEncoding error:&err],
              "write notdir.txt");
        err = nil;
        check(![FLFileOps moveItemsAtPaths:@[ notDir ] toDirectory:notDir movedPaths:NULL error:&err],
              "reject file as destination");
        check(err != nil, "non-dir dest sets error");

        /* 8. applicationURLsForItemAtPath returns at least one app */
        NSArray<NSURL *> *apps = [FLFileOps applicationURLsForItemAtPath:notDir];
        check(apps.count > 0, "applicationURLsForItemAtPath non-empty");

        /* 9. moveItemToTrash + cleanup */
        NSString *trashSrc = [root stringByAppendingPathComponent:@"trashme.txt"];
        check([@"bye" writeToFile:trashSrc atomically:YES encoding:NSUTF8StringEncoding error:&err],
              "write trashme.txt");
        NSString *trashedPath = nil;
        err = nil;
        BOOL trashOk = [FLFileOps moveItemToTrash:trashSrc trashedPath:&trashedPath error:&err];
        if (!trashOk && err) {
            fprintf(stderr, "NOTE: moveItemToTrash error: %s\n",
                    [[err localizedDescription] UTF8String] ?: "");
        }
        check(trashOk, "moveItemToTrash succeeds");
        check(trashedPath != nil && [fm fileExistsAtPath:trashedPath] && ![fm fileExistsAtPath:trashSrc],
              "trashed file exists and source removed");
        if (trashedPath) {
            [fm removeItemAtPath:trashedPath error:nil];
        }

        [fm removeItemAtPath:root error:nil];
        printf("test_flfileops: %d checks, %d failures\n", g_checks, g_failures);
        return (g_failures == 0) ? 0 : 1;
    }
}
