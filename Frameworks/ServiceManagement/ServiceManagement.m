/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ServiceManagement.m -- Apple-ABI ServiceManagement.framework over EdenOS launchd.
 *
 * Respects EdenOS Freedom Policy: never blocks unsigned or ad-hoc signed helpers;
 * permits owner/root operations cleanly.
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import "ServiceManagement.h"

#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

#define SM_EXPORT __attribute__((visibility("default")))

/* =========================================================================
 * Exported Domain & Error Constants
 * ========================================================================= */

SM_EXPORT const CFStringRef kSMDomainSystemLaunchd = CFSTR("com.apple.xpc.launchd.domain.system");
SM_EXPORT const CFStringRef kSMDomainUserLaunchd   = CFSTR("com.apple.xpc.launchd.domain.user");
SM_EXPORT const CFStringRef kSMDomainLocalLaunchd  = CFSTR("com.apple.xpc.launchd.domain.local");

SM_EXPORT const CFStringRef kSMErrorDomainIPC       = CFSTR("CFErrorDomainLaunchd");
SM_EXPORT const CFStringRef kSMErrorDomainFramework = CFSTR("CFErrorDomainServiceManagement");
SM_EXPORT const CFStringRef kSMErrorDomainLaunchd   = CFSTR("CFErrorDomainLaunchd");

SM_EXPORT const CFStringRef kSMInfoKeyAuthorizedClients     = CFSTR("SMAuthorizedClients");
SM_EXPORT const CFStringRef kSMInfoKeyPrivilegedExecutables = CFSTR("SMPrivilegedExecutables");

SM_EXPORT NSString * const SMAppServiceErrorDomain = @"SMAppServiceErrorDomain";

/* =========================================================================
 * Internal Helpers
 * ========================================================================= */

static void sm_set_error(CFErrorRef *outError, CFStringRef domain, CFIndex code, NSString *desc) {
    if (!outError) return;
    NSDictionary *userInfo = desc ? @{ NSLocalizedDescriptionKey: desc } : nil;
    NSError *err = [NSError errorWithDomain:(__bridge NSString *)domain code:code userInfo:userInfo];
    *outError = (__bridge_retained CFErrorRef)err;
}

static BOOL sm_is_system_domain(CFStringRef domain) {
    if (!domain) return NO;
    return CFStringCompare(domain, kSMDomainSystemLaunchd, 0) == kCFCompareEqualTo;
}

static NSString *sm_writable_dir_for_domain(CFStringRef domain) {
    NSFileManager *fm = [NSFileManager defaultManager];
    if (sm_is_system_domain(domain)) {
        NSString *sysDir = @"/Library/LaunchDaemons";
        [fm createDirectoryAtPath:sysDir withIntermediateDirectories:YES attributes:nil error:nil];
        return sysDir;
    }

    NSString *home = NSHomeDirectory();
    if (home.length > 0) {
        NSString *userDir = [home stringByAppendingPathComponent:@"Library/LaunchAgents"];
        if ([fm createDirectoryAtPath:userDir withIntermediateDirectories:YES attributes:nil error:nil] &&
            [fm isWritableFileAtPath:userDir]) {
            return userDir;
        }
    }

    NSString *fallback = [NSString stringWithFormat:@"/tmp/eden-launchagents-%u", (unsigned)getuid()];
    [fm createDirectoryAtPath:fallback withIntermediateDirectories:YES attributes:nil error:nil];
    return fallback;
}

static NSArray<NSString *> *sm_search_dirs_for_domain(CFStringRef domain) {
    NSMutableArray<NSString *> *dirs = [NSMutableArray array];
    if (sm_is_system_domain(domain)) {
        [dirs addObject:@"/Library/LaunchDaemons"];
        [dirs addObject:@"/System/Library/LaunchDaemons"];
    } else {
        NSString *home = NSHomeDirectory();
        if (home.length > 0) {
            [dirs addObject:[home stringByAppendingPathComponent:@"Library/LaunchAgents"]];
        }
        [dirs addObject:[NSString stringWithFormat:@"/tmp/eden-launchagents-%u", (unsigned)getuid()]];
        [dirs addObject:@"/Library/LaunchAgents"];
        [dirs addObject:@"/System/Library/LaunchAgents"];
    }
    return dirs;
}

static NSString *sm_sanitized_plist_name(NSString *label) {
    NSString *clean = [label stringByReplacingOccurrencesOfString:@"/" withString:@"_"];
    if ([clean hasSuffix:@".plist"]) return clean;
    return [clean stringByAppendingString:@".plist"];
}

static NSDictionary *sm_load_plist_at_path(NSString *path) {
    NSData *data = [NSData dataWithContentsOfFile:path];
    if (!data) return nil;
    id obj = [NSPropertyListSerialization propertyListWithData:data
                                                       options:NSPropertyListImmutable
                                                        format:NULL
                                                         error:nil];
    return [obj isKindOfClass:[NSDictionary class]] ? (NSDictionary *)obj : nil;
}

static NSString *sm_find_plist_path(CFStringRef domain, NSString *label) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *expectedName = sm_sanitized_plist_name(label);

    for (NSString *dir in sm_search_dirs_for_domain(domain)) {
        NSString *direct = [dir stringByAppendingPathComponent:expectedName];
        if ([fm fileExistsAtPath:direct]) {
            return direct;
        }
        NSArray<NSString *> *entries = [fm contentsOfDirectoryAtPath:dir error:nil];
        for (NSString *entry in entries) {
            if (![entry hasSuffix:@".plist"]) continue;
            NSString *full = [dir stringByAppendingPathComponent:entry];
            NSDictionary *dict = sm_load_plist_at_path(full);
            NSString *plistLabel = dict[@"Label"];
            if ([plistLabel isKindOfClass:[NSString class]] && [plistLabel isEqualToString:label]) {
                return full;
            }
        }
    }
    return nil;
}

static void sm_run_launchctl_best_effort(NSString *subcmd, NSString *plistPath) {
    if (access("/bin/launchctl", X_OK) != 0) return;

    const char *argv[5];
    int idx = 0;
    argv[idx++] = "/bin/launchctl";
    argv[idx++] = [subcmd UTF8String];
    if ([subcmd isEqualToString:@"load"]) {
        argv[idx++] = "-w";
    }
    argv[idx++] = [plistPath UTF8String];
    argv[idx] = NULL;

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    pid_t pid = 0;
    if (posix_spawn(&pid, "/bin/launchctl", &actions, NULL, (char *const *)argv, environ) == 0 && pid > 0) {
        int status = 0;
        (void)waitpid(pid, &status, 0);
    }
    posix_spawn_file_actions_destroy(&actions);
}

static NSString *sm_login_items_store_path(void) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *home = NSHomeDirectory();
    if (home.length > 0) {
        NSString *prefDir = [home stringByAppendingPathComponent:@"Library/Preferences"];
        if ([fm createDirectoryAtPath:prefDir withIntermediateDirectories:YES attributes:nil error:nil] &&
            [fm isWritableFileAtPath:prefDir]) {
            return [prefDir stringByAppendingPathComponent:@"org.edenos.ServiceManagement.loginItems.plist"];
        }
    }
    return [NSString stringWithFormat:@"/tmp/eden-sm-login-items-%u.plist", (unsigned)getuid()];
}

static NSMutableDictionary *sm_load_login_items_store(void) {
    NSDictionary *d = sm_load_plist_at_path(sm_login_items_store_path());
    return d ? [d mutableCopy] : [NSMutableDictionary dictionary];
}

static BOOL sm_save_login_items_store(NSDictionary *dict) {
    NSData *data = [NSPropertyListSerialization dataWithPropertyList:dict
                                                              format:NSPropertyListXMLFormat_v1_0
                                                             options:0
                                                               error:nil];
    if (!data) return NO;
    return [data writeToFile:sm_login_items_store_path() atomically:YES];
}

/* =========================================================================
 * C API Functions
 * ========================================================================= */

SM_EXPORT CFDictionaryRef
SMJobCopyDictionary(CFStringRef domain, CFStringRef jobLabel) {
    if (!jobLabel) return NULL;
    @autoreleasepool {
        NSString *label = (__bridge NSString *)jobLabel;
        NSString *path = sm_find_plist_path(domain, label);
        if (!path) return NULL;
        NSDictionary *dict = sm_load_plist_at_path(path);
        if (!dict) return NULL;
        NSMutableDictionary *copy = [dict mutableCopy];
        if (!copy[@"Label"]) {
            copy[@"Label"] = label;
        }
        return (__bridge_retained CFDictionaryRef)[copy copy];
    }
}

SM_EXPORT CFArrayRef
SMCopyAllJobDictionaries(CFStringRef domain) {
    @autoreleasepool {
        NSFileManager *fm = [NSFileManager defaultManager];
        NSMutableArray<NSDictionary *> *jobs = [NSMutableArray array];
        NSMutableSet<NSString *> *seenLabels = [NSMutableSet set];

        for (NSString *dir in sm_search_dirs_for_domain(domain)) {
            NSArray<NSString *> *entries = [fm contentsOfDirectoryAtPath:dir error:nil];
            for (NSString *entry in entries) {
                if (![entry hasSuffix:@".plist"]) continue;
                NSString *full = [dir stringByAppendingPathComponent:entry];
                NSDictionary *dict = sm_load_plist_at_path(full);
                if (!dict) continue;
                NSString *label = dict[@"Label"];
                if (![label isKindOfClass:[NSString class]] || label.length == 0) continue;
                if ([seenLabels containsObject:label]) continue;
                [seenLabels addObject:label];
                [jobs addObject:dict];
            }
        }
        return (__bridge_retained CFArrayRef)[jobs copy];
    }
}

SM_EXPORT Boolean
SMJobSubmit(CFStringRef domain, CFDictionaryRef job,
            AuthorizationRef auth, CFErrorRef *outError) {
    (void)auth; /* EdenOS Freedom Policy: allow owner/root without Apple notarization gate */
    if (!job) {
        sm_set_error(outError, kSMErrorDomainFramework, kSMErrorInvalidPlist, @"Job dictionary is NULL");
        return false;
    }

    @autoreleasepool {
        NSDictionary *dict = (__bridge NSDictionary *)job;
        if (![dict isKindOfClass:[NSDictionary class]]) {
            sm_set_error(outError, kSMErrorDomainFramework, kSMErrorInvalidPlist, @"Job is not a dictionary");
            return false;
        }
        NSString *label = dict[@"Label"];
        if (![label isKindOfClass:[NSString class]] || label.length == 0) {
            sm_set_error(outError, kSMErrorDomainFramework, kSMErrorInvalidPlist, @"Job dictionary missing Label");
            return false;
        }

        NSError *serErr = nil;
        NSData *plistData = [NSPropertyListSerialization dataWithPropertyList:dict
                                                                       format:NSPropertyListXMLFormat_v1_0
                                                                      options:0
                                                                        error:&serErr];
        if (!plistData) {
            sm_set_error(outError, kSMErrorDomainFramework, kSMErrorInvalidPlist,
                         serErr ? serErr.localizedDescription : @"Failed to serialize job plist");
            return false;
        }

        NSString *dir = sm_writable_dir_for_domain(domain);
        NSString *plistPath = [dir stringByAppendingPathComponent:sm_sanitized_plist_name(label)];
        NSError *writeErr = nil;
        if (![plistData writeToFile:plistPath options:NSDataWritingAtomic error:&writeErr]) {
            sm_set_error(outError, kSMErrorDomainLaunchd, kSMErrorInternalFailure,
                         writeErr ? writeErr.localizedDescription : @"Failed to write job plist");
            return false;
        }

        sm_run_launchctl_best_effort(@"load", plistPath);
        return true;
    }
}

SM_EXPORT Boolean
SMJobRemove(CFStringRef domain, CFStringRef jobLabel,
            AuthorizationRef auth, Boolean wait, CFErrorRef *outError) {
    (void)auth;
    (void)wait;
    if (!jobLabel) {
        sm_set_error(outError, kSMErrorDomainFramework, kSMErrorJobNotFound, @"Job label is NULL");
        return false;
    }

    @autoreleasepool {
        NSString *label = (__bridge NSString *)jobLabel;
        NSString *path = sm_find_plist_path(domain, label);
        if (!path) {
            sm_set_error(outError, kSMErrorDomainLaunchd, kSMErrorJobNotFound,
                         [NSString stringWithFormat:@"Job '%@' not found", label]);
            return false;
        }

        sm_run_launchctl_best_effort(@"unload", path);

        NSError *rmErr = nil;
        if (![[NSFileManager defaultManager] removeItemAtPath:path error:&rmErr]) {
            sm_set_error(outError, kSMErrorDomainLaunchd, kSMErrorInternalFailure,
                         rmErr ? rmErr.localizedDescription : @"Failed to remove job plist");
            return false;
        }
        return true;
    }
}

SM_EXPORT Boolean
SMJobBless(CFStringRef domain, CFStringRef executableLabel,
           AuthorizationRef auth, CFErrorRef *outError) {
    (void)auth; /* EdenOS Freedom Policy: never block unsigned/ad-hoc helpers */
    if (!executableLabel) {
        sm_set_error(outError, kSMErrorDomainFramework, kSMErrorToolNotValid, @"Executable label is NULL");
        return false;
    }

    @autoreleasepool {
        NSString *label = (__bridge NSString *)executableLabel;
        NSFileManager *fm = [NSFileManager defaultManager];

        /* Locate helper in main bundle Contents/Library/LaunchServices/<label> */
        NSString *bundlePath = [[NSBundle mainBundle] bundlePath];
        NSString *srcTool = [[bundlePath stringByAppendingPathComponent:@"Contents/Library/LaunchServices"]
                             stringByAppendingPathComponent:label];
        if (![fm isExecutableFileAtPath:srcTool]) {
            sm_set_error(outError, kSMErrorDomainFramework, kSMErrorToolNotValid,
                         [NSString stringWithFormat:@"Privileged helper tool not found at %@", srcTool]);
            return false;
        }

        NSString *dstDir = @"/Library/PrivilegedHelperTools";
        [fm createDirectoryAtPath:dstDir withIntermediateDirectories:YES attributes:nil error:nil];
        NSString *dstTool = [dstDir stringByAppendingPathComponent:label];
        [fm removeItemAtPath:dstTool error:nil];

        NSError *copyErr = nil;
        if (![fm copyItemAtPath:srcTool toPath:dstTool error:&copyErr]) {
            sm_set_error(outError, kSMErrorDomainFramework, kSMErrorInternalFailure,
                         copyErr ? copyErr.localizedDescription : @"Failed to install privileged helper");
            return false;
        }
        chmod([dstTool UTF8String], 0755);

        NSDictionary *jobPlist = @{
            @"Label": label,
            @"ProgramArguments": @[ dstTool ],
            @"MachServices": @{ label: @YES },
        };
        CFStringRef targetDomain = domain ? domain : kSMDomainSystemLaunchd;
        return SMJobSubmit(targetDomain, (__bridge CFDictionaryRef)jobPlist, auth, outError);
    }
}

SM_EXPORT Boolean
SMLoginItemSetEnabled(CFStringRef identifier, Boolean enabled) {
    if (!identifier) return false;
    @autoreleasepool {
        NSString *ident = (__bridge NSString *)identifier;
        NSMutableDictionary *store = sm_load_login_items_store();
        store[ident] = enabled ? @YES : @NO;
        return sm_save_login_items_store(store) ? true : false;
    }
}

SM_EXPORT Boolean
SMJobIsEnabled(CFStringRef domain, CFStringRef jobLabel) {
    if (!jobLabel) return false;
    @autoreleasepool {
        NSString *label = (__bridge NSString *)jobLabel;
        NSString *path = sm_find_plist_path(domain, label);
        if (!path) return false;
        NSDictionary *dict = sm_load_plist_at_path(path);
        NSNumber *disabled = dict[@"Disabled"];
        return ([disabled isKindOfClass:[NSNumber class]] && [disabled boolValue]) ? false : true;
    }
}

SM_EXPORT Boolean
SMJobSetEnabled(CFStringRef domain, CFStringRef jobLabel, Boolean enabled) {
    if (!jobLabel) return false;
    @autoreleasepool {
        NSString *label = (__bridge NSString *)jobLabel;
        NSString *path = sm_find_plist_path(domain, label);
        if (!path) return false;
        NSDictionary *dict = sm_load_plist_at_path(path);
        if (!dict) return false;
        NSMutableDictionary *mut = [dict mutableCopy];
        mut[@"Disabled"] = enabled ? @NO : @YES;
        NSData *data = [NSPropertyListSerialization dataWithPropertyList:mut
                                                                  format:NSPropertyListXMLFormat_v1_0
                                                                 options:0
                                                                   error:nil];
        if (!data) return false;
        return [data writeToFile:path atomically:YES] ? true : false;
    }
}

/* =========================================================================
 * SMAppService Objective-C Class
 * ========================================================================= */

typedef NS_ENUM(NSInteger, SMServiceKind) {
    SMServiceKindMainApp   = 0,
    SMServiceKindLoginItem = 1,
    SMServiceKindAgent     = 2,
    SMServiceKindDaemon    = 3,
};

SM_EXPORT
@interface SMAppService ()
@property (nonatomic, assign) SMServiceKind kind;
@property (nonatomic, copy) NSString *identifier;
@end

@implementation SMAppService

- (instancetype)initWithKind:(SMServiceKind)kind identifier:(NSString *)identifier {
    self = [super init];
    if (self) {
        _kind = kind;
        _identifier = [identifier copy] ?: @"";
    }
    return self;
}

+ (SMAppService *)mainAppService {
    NSString *bid = [[NSBundle mainBundle] bundleIdentifier] ?: [[NSProcessInfo processInfo] processName];
    return [[self alloc] initWithKind:SMServiceKindMainApp identifier:bid];
}

+ (instancetype)loginItemServiceWithIdentifier:(NSString *)identifier {
    return [[self alloc] initWithKind:SMServiceKindLoginItem identifier:identifier];
}

+ (instancetype)agentServiceWithPlistName:(NSString *)plistName {
    return [[self alloc] initWithKind:SMServiceKindAgent identifier:plistName];
}

+ (instancetype)daemonServiceWithPlistName:(NSString *)plistName {
    return [[self alloc] initWithKind:SMServiceKindDaemon identifier:plistName];
}

- (NSString *)_storeKey {
    return [NSString stringWithFormat:@"%ld:%@", (long)self.kind, self.identifier];
}

- (SMAppServiceStatus)status {
    if (self.kind == SMServiceKindAgent || self.kind == SMServiceKindDaemon) {
        CFStringRef dom = (self.kind == SMServiceKindDaemon) ? kSMDomainSystemLaunchd : kSMDomainUserLaunchd;
        NSString *label = [self.identifier stringByDeletingPathExtension];
        if (sm_find_plist_path(dom, label) != nil) {
            return SMAppServiceStatusEnabled;
        }
    }
    NSDictionary *store = sm_load_login_items_store();
    NSNumber *val = store[[self _storeKey]];
    if ([val isKindOfClass:[NSNumber class]]) {
        return [val boolValue] ? SMAppServiceStatusEnabled : SMAppServiceStatusNotRegistered;
    }
    if (self.kind == SMServiceKindLoginItem) {
        NSNumber *legacy = store[self.identifier];
        if ([legacy isKindOfClass:[NSNumber class]] && [legacy boolValue]) {
            return SMAppServiceStatusEnabled;
        }
    }
    return SMAppServiceStatusNotRegistered;
}

- (BOOL)registerAndReturnError:(NSError * _Nullable __autoreleasing * _Nullable)error {
    NSMutableDictionary *store = sm_load_login_items_store();
    store[[self _storeKey]] = @YES;
    if (!sm_save_login_items_store(store)) {
        if (error) {
            *error = [NSError errorWithDomain:SMAppServiceErrorDomain
                                         code:kSMErrorInternalFailure
                                     userInfo:@{ NSLocalizedDescriptionKey: @"Failed to persist SMAppService registration" }];
        }
        return NO;
    }
    return YES;
}

- (BOOL)unregisterAndReturnError:(NSError * _Nullable __autoreleasing * _Nullable)error {
    NSMutableDictionary *store = sm_load_login_items_store();
    [store removeObjectForKey:[self _storeKey]];
    if (!sm_save_login_items_store(store)) {
        if (error) {
            *error = [NSError errorWithDomain:SMAppServiceErrorDomain
                                         code:kSMErrorInternalFailure
                                     userInfo:@{ NSLocalizedDescriptionKey: @"Failed to persist SMAppService unregistration" }];
        }
        return NO;
    }
    return YES;
}

- (void)unregisterWithCompletionHandler:(void (^)(NSError * _Nullable error))handler {
    NSError *err = nil;
    (void)[self unregisterAndReturnError:&err];
    if (handler) {
        handler(err);
    }
}

+ (SMAppServiceStatus)statusForLegacyURL:(NSURL *)url {
    if (!url || !url.isFileURL) return SMAppServiceStatusNotFound;
    if (![[NSFileManager defaultManager] fileExistsAtPath:url.path]) {
        return SMAppServiceStatusNotFound;
    }
    NSDictionary *dict = sm_load_plist_at_path(url.path);
    if (!dict) return SMAppServiceStatusNotRegistered;
    NSNumber *disabled = dict[@"Disabled"];
    if ([disabled isKindOfClass:[NSNumber class]] && [disabled boolValue]) {
        return SMAppServiceStatusNotRegistered;
    }
    return SMAppServiceStatusEnabled;
}

+ (void)openSystemSettingsLoginItems {
    /* No-op in headless/non-GUI contexts; System Settings handles Login Items UI */
}

@end
