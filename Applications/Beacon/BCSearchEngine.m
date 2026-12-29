/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#import "BCSearchEngine.h"
#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

extern char **environ;

static const int kBCMaxSearchDepth = 3;
static const int kBCMaxVisitedEntries = 400;
static const NSUInteger kBCMaxFileResults = 12;
static const NSUInteger kBCMaxTotalResults = 24;

@implementation BCSearchResult
@end

/* ---- Safe Recursive-Descent Arithmetic Evaluator ---- */

typedef struct {
    const char *p;
    int depth;
    int hasOp;
    int error;
} BCCalcParser;

static void BCSkipWS(BCCalcParser *ctx) {
    while (*ctx->p && isspace((unsigned char)*ctx->p)) {
        ctx->p++;
    }
}

static double BCParseExpr(BCCalcParser *ctx);

static double BCParsePrimary(BCCalcParser *ctx) {
    if (ctx->error || ctx->depth > 32) {
        ctx->error = 1;
        return 0.0;
    }
    BCSkipWS(ctx);
    if (*ctx->p == '+') {
        ctx->p++;
        ctx->hasOp = 1;
        return BCParsePrimary(ctx);
    }
    if (*ctx->p == '-') {
        ctx->p++;
        ctx->hasOp = 1;
        return -BCParsePrimary(ctx);
    }
    if (*ctx->p == '(') {
        ctx->p++;
        ctx->depth++;
        double val = BCParseExpr(ctx);
        ctx->depth--;
        BCSkipWS(ctx);
        if (*ctx->p != ')') {
            ctx->error = 1;
            return 0.0;
        }
        ctx->p++;
        return val;
    }
    if (isdigit((unsigned char)*ctx->p) || *ctx->p == '.') {
        char *endPtr = NULL;
        double val = strtod(ctx->p, &endPtr);
        if (endPtr == ctx->p || !isfinite(val)) {
            ctx->error = 1;
            return 0.0;
        }
        ctx->p = endPtr;
        return val;
    }
    ctx->error = 1;
    return 0.0;
}

static double BCParseTerm(BCCalcParser *ctx) {
    double lhs = BCParsePrimary(ctx);
    while (!ctx->error) {
        BCSkipWS(ctx);
        char op = *ctx->p;
        if (op != '*' && op != '/' && op != '%') {
            break;
        }
        ctx->p++;
        ctx->hasOp = 1;
        double rhs = BCParsePrimary(ctx);
        if (ctx->error) {
            return 0.0;
        }
        if (op == '*') {
            lhs *= rhs;
        } else if (op == '/') {
            if (fabs(rhs) < 1e-15) {
                ctx->error = 1;
                return 0.0;
            }
            lhs /= rhs;
        } else {
            if (fabs(rhs) < 1e-15) {
                ctx->error = 1;
                return 0.0;
            }
            lhs = fmod(lhs, rhs);
        }
        if (!isfinite(lhs)) {
            ctx->error = 1;
            return 0.0;
        }
    }
    return lhs;
}

static double BCParseExpr(BCCalcParser *ctx) {
    double lhs = BCParseTerm(ctx);
    while (!ctx->error) {
        BCSkipWS(ctx);
        char op = *ctx->p;
        if (op != '+' && op != '-') {
            break;
        }
        ctx->p++;
        ctx->hasOp = 1;
        double rhs = BCParseTerm(ctx);
        if (ctx->error) {
            return 0.0;
        }
        lhs = (op == '+') ? (lhs + rhs) : (lhs - rhs);
        if (!isfinite(lhs)) {
            ctx->error = 1;
            return 0.0;
        }
    }
    return lhs;
}

@implementation BCSearchEngine

+ (BOOL)isBackgroundIndexingEnabled {
    CFPreferencesSynchronize(CFSTR("org.edenos.Beacon"), kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef val =
        CFPreferencesCopyValue(CFSTR("backgroundIndexingEnabled"), CFSTR("org.edenos.Beacon"),
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    BOOL enabled = NO;
    if (val) {
        if (CFGetTypeID(val) == CFBooleanGetTypeID()) {
            enabled = CFBooleanGetValue((CFBooleanRef)val) ? YES : NO;
        }
        CFRelease(val);
    }
    return enabled;
}

+ (int)openNetworkSocketCount {
    int count = 0;
    for (int fd = 0; fd < 64; fd++) {
        struct sockaddr_storage ss;
        socklen_t len = sizeof(ss);
        if (getsockname(fd, (struct sockaddr *)&ss, &len) == 0) {
            if (ss.ss_family == AF_INET || ss.ss_family == AF_INET6) {
                count++;
            }
        }
    }
    return count;
}

+ (BOOL)evaluateExpression:(NSString *)expr outValue:(double *)outValue {
    if (!expr || expr.length == 0 || expr.length > 256) {
        return NO;
    }
    const char *cstr = [expr UTF8String];
    if (!cstr) {
        return NO;
    }
    BCCalcParser ctx = {cstr, 0, 0, 0};
    double val = BCParseExpr(&ctx);
    BCSkipWS(&ctx);
    if (ctx.error || *ctx.p != '\0' || !ctx.hasOp || !isfinite(val)) {
        return NO;
    }
    if (outValue) {
        *outValue = val;
    }
    return YES;
}

+ (NSString *)formatCalcNumber:(double)value {
    if (fabs(value - llround(value)) < 1e-9 && fabs(value) < 1e15) {
        return [NSString stringWithFormat:@"%lld", (long long)llround(value)];
    }
    NSString *s = [NSString stringWithFormat:@"%.6f", value];
    while ([s hasSuffix:@"0"]) {
        s = [s substringToIndex:(s.length - 1)];
    }
    if ([s hasSuffix:@"."]) {
        s = [s substringToIndex:(s.length - 1)];
    }
    return s;
}

- (instancetype)init {
    return [self initWithAppDirectories:@[
        @"/Applications", @"/System/Applications", @"/System/Applications/Utilities",
        @"/System/Library/CoreServices"
    ]
                          homeDirectory:NSHomeDirectory()];
}

- (instancetype)initWithAppDirectories:(NSArray<NSString *> *)appDirs
                         homeDirectory:(NSString *)homeDir {
    self = [super init];
    if (self) {
        _appDirectories =
            appDirs ? [appDirs copy]
                    : @[
                          @"/Applications", @"/System/Applications",
                          @"/System/Applications/Utilities", @"/System/Library/CoreServices"
                      ];
        _homeDirectory = [homeDir copy] ?: @"";
    }
    return self;
}

- (NSString *)_displayNameForAppBundle:(NSString *)bundlePath stem:(NSString *)stem {
    NSString *plistPath = [bundlePath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSDictionary *dict = [NSDictionary dictionaryWithContentsOfFile:plistPath];
    if ([dict isKindOfClass:[NSDictionary class]]) {
        NSString *dn = dict[@"CFBundleDisplayName"];
        if ([dn isKindOfClass:[NSString class]] && dn.length > 0) {
            return dn;
        }
        NSString *bn = dict[@"CFBundleName"];
        if ([bn isKindOfClass:[NSString class]] && bn.length > 0) {
            return bn;
        }
    }
    return stem;
}

- (void)_searchAppsForQuery:(NSString *)lowerQuery
                intoResults:(NSMutableArray<BCSearchResult *> *)results {
    NSMutableSet<NSString *> *seenPaths = [NSMutableSet set];
    NSMutableDictionary<NSString *, BCSearchResult *> *byDisplayName =
        [NSMutableDictionary dictionary];
    for (NSString *dirPath in self.appDirectories) {
        DIR *d = opendir([dirPath fileSystemRepresentation]);
        if (!d)
            continue;
        struct dirent *ent = NULL;
        while ((ent = readdir(d)) != NULL) {
            const char *cname = ent->d_name;
            if (cname[0] == '.')
                continue;
            size_t len = strlen(cname);
            if (len <= 4 || strcmp(cname + len - 4, ".app") != 0)
                continue;

            NSString *entryName = [NSString stringWithUTF8String:cname];
            if (!entryName)
                continue;
            NSString *fullPath = [dirPath stringByAppendingPathComponent:entryName];
            if ([seenPaths containsObject:fullPath])
                continue;
            struct stat st;
            if (stat([fullPath fileSystemRepresentation], &st) != 0 || !S_ISDIR(st.st_mode))
                continue;
            NSString *plistPath = [fullPath stringByAppendingPathComponent:@"Contents/Info.plist"];
            NSString *macosPath = [fullPath stringByAppendingPathComponent:@"Contents/MacOS"];
            struct stat plistSt;
            struct stat macosSt;
            BOOL hasPlist = (stat([plistPath fileSystemRepresentation], &plistSt) == 0 &&
                             S_ISREG(plistSt.st_mode));
            BOOL hasMacOS = (stat([macosPath fileSystemRepresentation], &macosSt) == 0 &&
                             S_ISDIR(macosSt.st_mode));
            if (!hasPlist && !hasMacOS)
                continue;
            [seenPaths addObject:fullPath];

            NSString *stem = [entryName substringToIndex:(entryName.length - 4)];
            NSString *displayName = [self _displayNameForAppBundle:fullPath stem:stem];
            NSString *lStem = [stem lowercaseString];
            NSString *lDisp = [displayName lowercaseString];

            NSInteger score = 0;
            if (lowerQuery.length == 0) {
                if ([lDisp isEqualToString:@"pulse"] ||
                    [lDisp isEqualToString:@"system settings"] ||
                    [lDisp isEqualToString:@"atlas"] || [lDisp isEqualToString:@"alacritty"]) {
                    score = 920;
                } else if ([dirPath hasSuffix:@"/Applications"]) {
                    score = 860;
                } else {
                    score = 800;
                }
            } else if ([lDisp isEqualToString:lowerQuery] || [lStem isEqualToString:lowerQuery]) {
                score = 1000;
            } else if ([lDisp hasPrefix:lowerQuery] || [lStem hasPrefix:lowerQuery]) {
                score = 900;
            } else if ([lDisp containsString:lowerQuery] || [lStem containsString:lowerQuery]) {
                score = 700;
            }

            if (score > 0) {
                BCSearchResult *existing = byDisplayName[lDisp];
                BOOL stemMatchesDisplay = [lStem isEqualToString:lDisp];
                if (existing) {
                    NSString *existingStem = [[[existing.path lastPathComponent]
                        stringByDeletingPathExtension] lowercaseString];
                    BOOL existingMatches = [existingStem isEqualToString:lDisp];
                    if (existingMatches && !stemMatchesDisplay) {
                        continue;
                    }
                    if (!stemMatchesDisplay && existing.rankScore >= score) {
                        continue;
                    }
                }
                BCSearchResult *r = [[BCSearchResult alloc] init];
                r.category = BCResultCategoryApp;
                r.categoryBadge = @"App";
                r.title = displayName;
                r.subtitle = fullPath;
                r.path = fullPath;
                r.rankScore = score;
                byDisplayName[lDisp] = r;
            }
        }
        closedir(d);
    }
    [results addObjectsFromArray:[byDisplayName allValues]];
}

- (void)_scanDir:(NSString *)dirPath
           depth:(int)depth
      lowerQuery:(NSString *)lowerQuery
         visited:(int *)visited
     fileResults:(NSMutableArray<BCSearchResult *> *)fileResults {
    if (depth > kBCMaxSearchDepth || *visited >= kBCMaxVisitedEntries ||
        fileResults.count >= kBCMaxFileResults) {
        return;
    }
    DIR *d = opendir([dirPath fileSystemRepresentation]);
    if (!d)
        return;

    struct dirent *ent = NULL;
    while ((ent = readdir(d)) != NULL) {
        if (*visited >= kBCMaxVisitedEntries || fileResults.count >= kBCMaxFileResults) {
            break;
        }
        const char *cname = ent->d_name;
        if (cname[0] == '.')
            continue;
        (*visited)++;

        NSString *name = [NSString stringWithUTF8String:cname];
        if (!name)
            continue;
        NSString *fullPath = [dirPath stringByAppendingPathComponent:name];
        struct stat st;
        if (lstat([fullPath fileSystemRepresentation], &st) != 0)
            continue;
        if (S_ISLNK(st.st_mode))
            continue;

        NSString *lName = [name lowercaseString];
        NSInteger score = 0;
        if ([lName isEqualToString:lowerQuery] || [lName hasPrefix:lowerQuery]) {
            score = 500;
        } else if ([lName containsString:lowerQuery]) {
            score = 400;
        }
        if (score > 0) {
            BCSearchResult *r = [[BCSearchResult alloc] init];
            r.category = BCResultCategoryFile;
            r.categoryBadge = @"File";
            r.title = name;
            r.subtitle = fullPath;
            r.path = fullPath;
            r.rankScore = score;
            [fileResults addObject:r];
        }

        if (S_ISDIR(st.st_mode) && depth < kBCMaxSearchDepth) {
            /* Skip bundle directories so user file scan stays fast and focused. */
            if ([name hasSuffix:@".app"] || [name hasSuffix:@".framework"] ||
                [name hasSuffix:@".bundle"] || [name isEqualToString:@"Library"]) {
                continue;
            }
            [self _scanDir:fullPath
                      depth:(depth + 1)
                 lowerQuery:lowerQuery
                    visited:visited
                fileResults:fileResults];
        }
    }
    closedir(d);
}

- (NSArray<BCSearchResult *> *)searchForQuery:(NSString *)query {
    NSString *trimmed = [query ?: @""
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSString *lower = [trimmed lowercaseString];

    NSMutableArray<BCSearchResult *> *results = [NSMutableArray array];
    [self _searchAppsForQuery:lower intoResults:results];

    if (lower.length > 0 && self.homeDirectory.length > 0) {
        int visited = 0;
        NSMutableArray<BCSearchResult *> *files = [NSMutableArray array];
        [self _scanDir:self.homeDirectory
                  depth:0
             lowerQuery:lower
                visited:&visited
            fileResults:files];
        [results addObjectsFromArray:files];
    }

    double calcVal = 0.0;
    if (trimmed.length > 0 && [BCSearchEngine evaluateExpression:trimmed outValue:&calcVal]) {
        NSString *formatted = [BCSearchEngine formatCalcNumber:calcVal];
        BCSearchResult *calc = [[BCSearchResult alloc] init];
        calc.category = BCResultCategoryCalc;
        calc.categoryBadge = @"Calc";
        calc.title = [NSString stringWithFormat:@"= %@", formatted];
        calc.subtitle = trimmed;
        calc.calcValueString = formatted;
        calc.rankScore = 300;
        [results addObject:calc];
    }

    [results sortUsingComparator:^NSComparisonResult(BCSearchResult *a, BCSearchResult *b) {
        if (a.rankScore != b.rankScore) {
            return (a.rankScore > b.rankScore) ? NSOrderedAscending : NSOrderedDescending;
        }
        NSComparisonResult cmp = [a.title localizedCaseInsensitiveCompare:b.title];
        if (cmp != NSOrderedSame)
            return cmp;
        return [a.path ?: @"" compare:(b.path ?: @"")];
    }];

    if (results.count > kBCMaxTotalResults) {
        return [results subarrayWithRange:NSMakeRange(0, kBCMaxTotalResults)];
    }
    return results;
}

- (BOOL)_spawnAppBundle:(NSString *)bundlePath error:(NSString **)outError {
    NSString *plistPath = [bundlePath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSDictionary *dict = [NSDictionary dictionaryWithContentsOfFile:plistPath];
    NSString *execName = nil;
    if ([dict isKindOfClass:[NSDictionary class]]) {
        execName = dict[@"CFBundleExecutable"];
    }
    if (![execName isKindOfClass:[NSString class]] || execName.length == 0) {
        execName = [[bundlePath lastPathComponent] stringByDeletingPathExtension];
    }
    NSString *execPath = [[bundlePath stringByAppendingPathComponent:@"Contents/MacOS"]
        stringByAppendingPathComponent:execName];
    const char *cpath = [execPath fileSystemRepresentation];
    if (access(cpath, X_OK) != 0) {
        if (outError) {
            *outError = [NSString stringWithFormat:@"Executable not found: %@", execPath];
        }
        return NO;
    }
    char *argv[] = {(char *)cpath, NULL};
    pid_t child = 0;
    int rc = posix_spawn(&child, cpath, NULL, NULL, argv, environ);
    if (rc != 0) {
        if (outError) {
            *outError = [NSString stringWithFormat:@"posix_spawn failed: %s", strerror(rc)];
        }
        return NO;
    }
    return YES;
}

- (BOOL)activateResult:(BCSearchResult *)result error:(NSString **)outError {
    if (!result)
        return NO;
    if (result.category == BCResultCategoryCalc) {
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        [pb setString:(result.calcValueString ?: @"") forType:NSPasteboardTypeString];
        return YES;
    }
    if (result.category == BCResultCategoryApp && result.path.length > 0) {
        if ([[NSWorkspace sharedWorkspace] launchApplication:result.path]) {
            return YES;
        }
        return [self _spawnAppBundle:result.path error:outError];
    }
    if (result.category == BCResultCategoryFile && result.path.length > 0) {
        if ([[NSWorkspace sharedWorkspace] openFile:result.path]) {
            return YES;
        }
        if (outError) {
            *outError = [NSString stringWithFormat:@"Could not open %@", result.path];
        }
        return NO;
    }
    return NO;
}

@end
