/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Modified for EdenOS (SPDX-License-Identifier: MPL-2.0) — SQLite RFC 6265 cookie jar persistence. */
#import <Foundation/NSHTTPCookieStorage.h>
#import <Foundation/NSHTTPCookie.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <sqlite3.h>
#import <stdlib.h>

@interface NSHTTPCookie (EdenInternal)
-(BOOL)isHTTPOnly;
@end

static NSHTTPCookieStorage *g_sharedCookieStorage = nil;

static BOOL _eden_domain_matches(NSString *reqHost, NSString *cookieDomain) {
    if (!reqHost || !cookieDomain || [cookieDomain length] == 0) return NO;
    NSString *h = [reqHost lowercaseString];
    NSString *d = [cookieDomain lowercaseString];
    if ([d hasPrefix:@"."]) {
        NSString *bare = [d substringFromIndex:1];
        if ([h isEqualToString:bare]) return YES;
        return [h hasSuffix:d];
    }
    return [h isEqualToString:d];
}

static BOOL _eden_path_matches(NSString *reqPath, NSString *cookiePath) {
    if (!cookiePath || [cookiePath length] == 0 || [cookiePath isEqualToString:@"/"]) return YES;
    NSString *rp = (reqPath && [reqPath length] > 0) ? reqPath : @"/";
    if ([rp isEqualToString:cookiePath]) return YES;
    if ([rp hasPrefix:cookiePath]) {
        if ([cookiePath hasSuffix:@"/"]) return YES;
        if ([rp length] > [cookiePath length] && [rp characterAtIndex:[cookiePath length]] == '/') return YES;
    }
    return NO;
}

@implementation NSHTTPCookieStorage {
    sqlite3 *_db;
    NSString *_dbPath;
    NSMutableArray *_sessionCookies;
    NSHTTPCookieAcceptPolicy _policy;
}

static NSString *_eden_cookie_db_path(void) {
    const char *env = getenv("EDEN_COOKIE_DB");
    if (env && env[0]) {
        return [NSString stringWithUTF8String:env];
    }
    NSString *home = NSHomeDirectory();
    if (!home || [home length] == 0) home = @"/tmp";
    NSString *proc = [[NSProcessInfo processInfo] processName];
    if (!proc || [proc length] == 0) proc = @"default";
    NSString *dir = [[home stringByAppendingPathComponent:@"Library/HTTPStorages"]
        stringByAppendingPathComponent:proc];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:NULL];
    return [dir stringByAppendingPathComponent:@"Cookies.sqlite"];
}

-(void)_openDatabase {
    if (_db) return;
    _dbPath = [_eden_cookie_db_path() copy];
    NSString *parent = [_dbPath stringByDeletingLastPathComponent];
    if ([parent length] > 0) {
        [[NSFileManager defaultManager] createDirectoryAtPath:parent
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:NULL];
    }
    if (sqlite3_open([_dbPath UTF8String], &_db) != SQLITE_OK) {
        if (_db) { sqlite3_close(_db); _db = NULL; }
        return;
    }
    sqlite3_busy_timeout(_db, 3000);
    const char *schema =
        "PRAGMA journal_mode=WAL;"
        "CREATE TABLE IF NOT EXISTS cookies ("
        "  name TEXT NOT NULL,"
        "  value TEXT NOT NULL,"
        "  domain TEXT NOT NULL,"
        "  path TEXT NOT NULL,"
        "  expires REAL NOT NULL,"
        "  is_secure INTEGER NOT NULL,"
        "  is_httponly INTEGER NOT NULL,"
        "  version INTEGER NOT NULL,"
        "  PRIMARY KEY (name, domain, path)"
        ");";
    sqlite3_exec(_db, schema, NULL, NULL, NULL);
}

-init {
    if ((self = [super init])) {
        _sessionCookies = [[NSMutableArray alloc] init];
        _policy = NSHTTPCookieAcceptPolicyAlways;
        [self _openDatabase];
    }
    return self;
}

-(void)dealloc {
    if (_db) { sqlite3_close(_db); _db = NULL; }
    [_dbPath release];
    [_sessionCookies release];
    [super dealloc];
}

+(NSHTTPCookieStorage *)sharedHTTPCookieStorage {
    @synchronized(self) {
        if (g_sharedCookieStorage == nil) {
            g_sharedCookieStorage = [[NSHTTPCookieStorage alloc] init];
        }
    }
    return g_sharedCookieStorage;
}

-(NSHTTPCookieAcceptPolicy)cookieAcceptPolicy {
    @synchronized(self) {
        return _policy;
    }
}

-(void)setCookieAcceptPolicy:(NSHTTPCookieAcceptPolicy)value {
    @synchronized(self) {
        _policy = value;
    }
}

-(void)_pruneExpiredLocked {
    double now = [[NSDate date] timeIntervalSince1970];
    if (_db) {
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(_db, "DELETE FROM cookies WHERE expires > 0 AND expires <= ?;", -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_double(stmt, 1, now);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }
}

-(NSArray *)_loadPersistentCookiesLocked {
    NSMutableArray *list = [NSMutableArray array];
    if (!_db) return list;
    [self _pruneExpiredLocked];
    sqlite3_stmt *stmt = NULL;
    const char *sql = "SELECT name, value, domain, path, expires, is_secure, is_httponly, version FROM cookies;";
    if (sqlite3_prepare_v2(_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char *cname = sqlite3_column_text(stmt, 0);
            const unsigned char *cval  = sqlite3_column_text(stmt, 1);
            const unsigned char *cdom  = sqlite3_column_text(stmt, 2);
            const unsigned char *cpath = sqlite3_column_text(stmt, 3);
            double exp = sqlite3_column_double(stmt, 4);
            int sec = sqlite3_column_int(stmt, 5);
            int httponly = sqlite3_column_int(stmt, 6);
            int ver = sqlite3_column_int(stmt, 7);
            if (!cname || !cdom || !cpath) continue;

            NSMutableDictionary *props = [NSMutableDictionary dictionary];
            [props setObject:[NSString stringWithUTF8String:(const char *)cname] forKey:NSHTTPCookieName];
            [props setObject:[NSString stringWithUTF8String:(const char *)(cval ? cval : (const unsigned char *)"")] forKey:NSHTTPCookieValue];
            [props setObject:[NSString stringWithUTF8String:(const char *)cdom] forKey:NSHTTPCookieDomain];
            [props setObject:[NSString stringWithUTF8String:(const char *)cpath] forKey:NSHTTPCookiePath];
            [props setObject:[NSDate dateWithTimeIntervalSince1970:exp] forKey:NSHTTPCookieExpires];
            if (sec) [props setObject:@"TRUE" forKey:NSHTTPCookieSecure];
            if (httponly) [props setObject:@"TRUE" forKey:@"HttpOnly"];
            [props setObject:[NSString stringWithFormat:@"%d", ver] forKey:NSHTTPCookieVersion];

            NSHTTPCookie *c = [NSHTTPCookie cookieWithProperties:props];
            if (c) [list addObject:c];
        }
        sqlite3_finalize(stmt);
    }
    return list;
}

-(NSArray *)cookies {
    @synchronized(self) {
        NSMutableArray *all = [NSMutableArray array];
        [all addObjectsFromArray:[self _loadPersistentCookiesLocked]];
        [all addObjectsFromArray:_sessionCookies];
        return all;
    }
}

-(NSArray *)cookiesForURL:(NSURL *)url {
    if (!url) return [NSArray array];
    NSString *host = [[url host] lowercaseString];
    NSString *path = [url path];
    NSString *scheme = [[url scheme] lowercaseString];
    BOOL isSecureURL = ([scheme isEqualToString:@"https"] || [scheme isEqualToString:@"wss"]);
    NSTimeInterval now = [[NSDate date] timeIntervalSince1970];

    @synchronized(self) {
        NSArray *all = [self cookies];
        NSMutableArray *matched = [NSMutableArray array];
        for (NSHTTPCookie *c in all) {
            if ([c isSecure] && !isSecureURL) continue;
            NSDate *exp = [c expiresDate];
            if (exp && [exp timeIntervalSince1970] <= now) continue;
            if (!_eden_domain_matches(host, [c domain])) continue;
            if (!_eden_path_matches(path, [c path])) continue;
            [matched addObject:c];
        }
        /* RFC 6265: longer paths first */
        [matched sortUsingComparator:^NSComparisonResult(NSHTTPCookie *a, NSHTTPCookie *b) {
            NSUInteger la = [[a path] length];
            NSUInteger lb = [[b path] length];
            if (la > lb) return NSOrderedAscending;
            if (la < lb) return NSOrderedDescending;
            return NSOrderedSame;
        }];
        return matched;
    }
}

-(void)setCookie:(NSHTTPCookie *)cookie {
    if (!cookie) return;
    @synchronized(self) {
        if (_policy == NSHTTPCookieAcceptPolicyNever) return;
        NSString *name = [cookie name];
        NSString *domain = [[cookie domain] lowercaseString];
        NSString *path = [cookie path];
        if (!name || !domain || !path) return;

        /* Remove any existing matching cookie from session list */
        for (NSInteger i = (NSInteger)[_sessionCookies count] - 1; i >= 0; i--) {
            NSHTTPCookie *ex = [_sessionCookies objectAtIndex:(NSUInteger)i];
            if ([[ex name] isEqualToString:name] &&
                [[ex domain] caseInsensitiveCompare:domain] == NSOrderedSame &&
                [[ex path] isEqualToString:path]) {
                [_sessionCookies removeObjectAtIndex:(NSUInteger)i];
            }
        }

        NSDate *exp = [cookie expiresDate];
        double now = [[NSDate date] timeIntervalSince1970];
        if (exp && [exp timeIntervalSince1970] <= now) {
            /* Expired -> delete from SQLite too */
            if (_db) {
                sqlite3_stmt *stmt = NULL;
                if (sqlite3_prepare_v2(_db, "DELETE FROM cookies WHERE name=? AND domain=? AND path=?;", -1, &stmt, NULL) == SQLITE_OK) {
                    sqlite3_bind_text(stmt, 1, [name UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 2, [domain UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 3, [path UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_step(stmt);
                    sqlite3_finalize(stmt);
                }
            }
            return;
        }

        if ([cookie isSessionOnly] || exp == nil) {
            /* Remove persistent copy if replaced by session cookie */
            if (_db) {
                sqlite3_stmt *stmt = NULL;
                if (sqlite3_prepare_v2(_db, "DELETE FROM cookies WHERE name=? AND domain=? AND path=?;", -1, &stmt, NULL) == SQLITE_OK) {
                    sqlite3_bind_text(stmt, 1, [name UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 2, [domain UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 3, [path UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_step(stmt);
                    sqlite3_finalize(stmt);
                }
            }
            [_sessionCookies addObject:cookie];
        } else {
            if (_db) {
                sqlite3_stmt *stmt = NULL;
                const char *sql =
                    "INSERT OR REPLACE INTO cookies (name, value, domain, path, expires, is_secure, is_httponly, version) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?, ?);";
                if (sqlite3_prepare_v2(_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
                    sqlite3_bind_text(stmt, 1, [name UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 2, [[cookie value] UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 3, [domain UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmt, 4, [path UTF8String], -1, SQLITE_TRANSIENT);
                    sqlite3_bind_double(stmt, 5, [exp timeIntervalSince1970]);
                    sqlite3_bind_int(stmt, 6, [cookie isSecure] ? 1 : 0);
                    sqlite3_bind_int(stmt, 7, [cookie isHTTPOnly] ? 1 : 0);
                    sqlite3_bind_int(stmt, 8, (int)[cookie version]);
                    sqlite3_step(stmt);
                    sqlite3_finalize(stmt);
                }
            }
        }
    }
}

-(void)setCookies:(NSArray *)cookies forURL:(NSURL *)url mainDocumentURL:(NSURL *)mainDocumentURL {
    if (!cookies) return;
    @synchronized(self) {
        if (_policy == NSHTTPCookieAcceptPolicyNever) return;
        if (_policy == NSHTTPCookieAcceptPolicyOnlyFromMainDocumentDomain && url && mainDocumentURL) {
            NSString *uhost = [[url host] lowercaseString];
            NSString *mhost = [[mainDocumentURL host] lowercaseString];
            if (uhost && mhost && ![uhost isEqualToString:mhost] &&
                ![uhost hasSuffix:[@"." stringByAppendingString:mhost]]) {
                return;
            }
        }
        for (NSHTTPCookie *c in cookies) {
            [self setCookie:c];
        }
    }
}

-(void)deleteCookie:(NSHTTPCookie *)cookie {
    if (!cookie) return;
    @synchronized(self) {
        NSString *name = [cookie name];
        NSString *domain = [[cookie domain] lowercaseString];
        NSString *path = [cookie path];
        for (NSInteger i = (NSInteger)[_sessionCookies count] - 1; i >= 0; i--) {
            NSHTTPCookie *ex = [_sessionCookies objectAtIndex:(NSUInteger)i];
            if ([[ex name] isEqualToString:name] &&
                [[ex domain] caseInsensitiveCompare:domain] == NSOrderedSame &&
                [[ex path] isEqualToString:path]) {
                [_sessionCookies removeObjectAtIndex:(NSUInteger)i];
            }
        }
        if (_db && name && domain && path) {
            sqlite3_stmt *stmt = NULL;
            if (sqlite3_prepare_v2(_db, "DELETE FROM cookies WHERE name=? AND domain=? AND path=?;", -1, &stmt, NULL) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, [name UTF8String], -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, [domain UTF8String], -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 3, [path UTF8String], -1, SQLITE_TRANSIENT);
                sqlite3_step(stmt);
                sqlite3_finalize(stmt);
            }
        }
    }
}

@end
