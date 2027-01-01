/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockStackScanner.m -- folder scanning for Dock stacks.
 *
 * Sorting domains mirror DOCKFolder -arrange:
 *   1 name, 2 date added, 3 date modified, 4 date created, 5 kind.
 * "Date added" has no metadata service on EdenOS; the file's creation date
 * (birth time) is the best available proxy and is documented as a known gap.
 */

#import "DockStackScanner.h"
#import <dirent.h>
#import <sys/stat.h>
#import <unistd.h>

@implementation DockStackEntry
@end

static NSInteger dock_stack_cmp_name(DockStackEntry *a, DockStackEntry *b) {
    return [a.name localizedCaseInsensitiveCompare:b.name];
}

static NSComparisonResult dock_stack_sort(id aa, id bb, void *ctx) {
    NSInteger arrangement = *(NSInteger *)ctx;
    DockStackEntry *a = (DockStackEntry *)aa;
    DockStackEntry *b = (DockStackEntry *)bb;
    /* Directories before files inside the same sort key, as macOS stacks do. */
    NSComparisonResult result = NSOrderedSame;
    switch (arrangement) {
    case 2: /* date added (proxy: birth time) */
    case 4: /* date created */
        if (a.created > b.created) result = NSOrderedAscending;
        else if (a.created < b.created) result = NSOrderedDescending;
        break;
    case 3: /* date modified */
        if (a.modified > b.modified) result = NSOrderedAscending;
        else if (a.modified < b.modified) result = NSOrderedDescending;
        break;
    case 5: { /* kind */
        NSString *ea = [a.name pathExtension];
        NSString *eb = [b.name pathExtension];
        result = [ea localizedCaseInsensitiveCompare:eb];
        break;
    }
    default: /* 1 name */
        break;
    }
    if (result == NSOrderedSame) {
        result = dock_stack_cmp_name(a, b);
    }
    return result;
}

static void dock_scan_one_dir(NSString *dirPath, NSMutableArray *all, NSMutableSet *seen) {
    DIR *d = opendir([dirPath fileSystemRepresentation]);
    if (d == NULL) {
        return;
    }
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') {
            continue; /* "." ".." and hidden dotfiles */
        }
        NSString *name = [NSString stringWithUTF8String:de->d_name];
        if (name == nil || [seen containsObject:name]) {
            continue;
        }
        NSString *full = [dirPath stringByAppendingPathComponent:name];
        struct stat st;
        if (lstat([full fileSystemRepresentation], &st) != 0) {
            continue;
        }
        [seen addObject:name];
        DockStackEntry *e = [[DockStackEntry alloc] init];
        e.name = name;
        e.path = full;
        e.isDirectory = S_ISDIR(st.st_mode);
        e.isApplication = e.isDirectory && [[name pathExtension] caseInsensitiveCompare:@"app"] == NSOrderedSame;
        e.modified = (double)st.st_mtimespec.tv_sec + (double)st.st_mtimespec.tv_nsec / 1e9;
        e.created = (double)st.st_birthtimespec.tv_sec + (double)st.st_birthtimespec.tv_nsec / 1e9;
        [all addObject:e];
    }
    closedir(d);
}

static NSArray<DockStackEntry *> *dock_scan_sync(NSString *path, NSInteger arrangement,
                                                 NSInteger maxItems, BOOL *outHasMore) {
    if (outHasMore != NULL) {
        *outHasMore = NO;
    }
    if (path.length == 0) {
        return @[];
    }
    NSMutableArray *all = [NSMutableArray array];
    NSMutableSet *seen = [NSMutableSet set];
    dock_scan_one_dir(path, all, seen);

    /* Like macOS Finder/Dock Applications view, merge /System/Applications and
     * /System/Applications/Utilities when viewing /Applications. */
    NSString *trimmed = [path stringByStandardizingPath];
    if ([trimmed isEqualToString:@"/Applications"]) {
        dock_scan_one_dir(@"/System/Applications", all, seen);
        dock_scan_one_dir(@"/System/Applications/Utilities", all, seen);
    }

    NSInteger arr = arrangement;
    if (arr < 1 || arr > 5) {
        arr = 1;
    }
    [all sortUsingFunction:dock_stack_sort context:&arr];

    NSInteger maxN = maxItems;
    if (maxN <= 0) {
        maxN = 200;
    }
    if (maxN > 1000) {
        maxN = 1000;
    }
    BOOL hasMore = (NSInteger)[all count] > maxN;
    if (outHasMore != NULL) {
        *outHasMore = hasMore;
    }
    if (hasMore) {
        return [all subarrayWithRange:NSMakeRange(0, (NSUInteger)maxN)];
    }
    return all;
}

@implementation DockStackScanner

+ (NSArray<DockStackEntry *> *)scanFolderSync:(NSString *)path
                                  arrangement:(NSInteger)arrangement
                                     maxItems:(NSInteger)maxItems
                                      hasMore:(BOOL *)hasMore {
    BOOL more = NO;
    NSArray *result = dock_scan_sync(path, arrangement, maxItems, &more);
    if (hasMore != NULL) {
        *hasMore = more;
    }
    return result;
}

+ (void)scanFolderAtPath:(NSString *)path
             arrangement:(NSInteger)arrangement
                maxItems:(NSInteger)maxItems
              completion:(void (^)(NSArray<DockStackEntry *> *entries, BOOL hasMore))completion {
    if (completion == nil) {
        return;
    }
    NSString *pathCopy = [path copy];
    void (^done)(NSArray *, BOOL) = completion;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        BOOL more = NO;
        NSArray *result = dock_scan_sync(pathCopy, arrangement, maxItems, &more);
        dispatch_async(dispatch_get_main_queue(), ^{
            done(result, more);
        });
    });
}

+ (NSInteger)itemCountForFolderAtPath:(NSString *)path {
    if (path.length == 0) {
        return 0;
    }
    DIR *d = opendir([path fileSystemRepresentation]);
    if (d == NULL) {
        return 0;
    }
    NSInteger count = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') {
            continue;
        }
        count++;
    }
    closedir(d);
    return count;
}

@end
