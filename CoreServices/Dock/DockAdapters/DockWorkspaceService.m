/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockWorkspaceService.m -- event-driven running-app / window / workspace
 * state for the Dock.
 *
 * Event sources (no polling):
 *   - notify(3) topic org.edenos.skylight.windowListChanged (SkyLightServer)
 *   - NSWorkspace notifications (activate / terminate / active space)
 *   - notify(3) topic org.edenos.skylight.shieldStateChanged (lock shield)
 * On an event the main thread queries the CARenderServer window list and, in
 * the same pass, enumerates running application bundles from the process
 * table (the same sysctl + proc_pidpath source NSWorkspace itself uses).
 * Launch / open / terminate run on a background queue.
 */

#import "DockWorkspaceService.h"
#import "DockSkyLight.h"
#import "DockHost.h"
#import <AppKit/NSWorkspace.h>
#import <CoreServices/LaunchServices/LaunchServices.h>
#import <notify.h>
#import <signal.h>
#import <dlfcn.h>
#import <pthread.h>
#import <sys/sysctl.h>
#import <sys/stat.h>
#import <unistd.h>
#import <limits.h>
#import <string.h>

static NSString *dock_resolve_terminal_app_path(NSString *path) {
    if (path.length == 0) {
        return path;
    }
    const char *cpath = [path fileSystemRepresentation];
    if (cpath != NULL && access(cpath, F_OK) == 0) {
        return path;
    }
    static NSString *const kTerminalPaths[] = {
        @"/System/Applications/Utilities/Terminal.app",
        @"/Applications/Alacritty.app",
        @"/Applications/Terminal.app",
    };
    BOOL isTerminal = NO;
    for (size_t i = 0; i < sizeof(kTerminalPaths) / sizeof(kTerminalPaths[0]); i++) {
        if ([path isEqualToString:kTerminalPaths[i]]) {
            isTerminal = YES;
            break;
        }
    }
    if (!isTerminal) {
        return path;
    }
    for (size_t i = 0; i < sizeof(kTerminalPaths) / sizeof(kTerminalPaths[0]); i++) {
        const char *cand = [kTerminalPaths[i] fileSystemRepresentation];
        if (cand != NULL && access(cand, F_OK) == 0) {
            return kTerminalPaths[i];
        }
    }
    return path;
}

static OSStatus dock_open_folder_in_atlas(const char *cpath) {
    static const char *const kAtlasApp = "/System/Library/CoreServices/Atlas.app";
    if (access(kAtlasApp, F_OK) != 0) {
        return (OSStatus)-43;
    }
    CFURLRef appURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)kAtlasApp, (CFIndex)strlen(kAtlasApp), true);
    if (appURL == NULL) {
        return (OSStatus)-50;
    }
    CFURLRef itemURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)cpath, (CFIndex)strlen(cpath), true);
    if (itemURL == NULL) {
        CFRelease(appURL);
        return (OSStatus)-50;
    }
    CFTypeRef items[1] = { itemURL };
    CFArrayRef itemURLs = CFArrayCreate(kCFAllocatorDefault, items, 1, &kCFTypeArrayCallBacks);
    CFRelease(itemURL);
    if (itemURLs == NULL) {
        CFRelease(appURL);
        return (OSStatus)-50;
    }
    LSLaunchURLSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.appURL = appURL;
    spec.itemURLs = itemURLs;
    spec.launchFlags = kLSLaunchDefaults;
    OSStatus st = LSOpenFromURLSpec(&spec, NULL);
    CFRelease(itemURLs);
    CFRelease(appURL);
    return st;
}

static OSStatus dock_open_fs_path(NSString *path) {
    if (path.length == 0) {
        return (OSStatus)-50;
    }
    NSString *expanded = [path stringByExpandingTildeInPath];
    const char *cpath = [expanded fileSystemRepresentation];
    if (cpath == NULL || cpath[0] == '\0') {
        return (OSStatus)-50;
    }
    struct stat sb;
    Boolean isDir = (stat(cpath, &sb) == 0 && S_ISDIR(sb.st_mode)) ? true : false;
    if (isDir && ![[expanded lowercaseString] hasSuffix:@".app"]) {
        OSStatus atlasSt = dock_open_folder_in_atlas(cpath);
        if (atlasSt == noErr) {
            return noErr;
        }
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)cpath, (CFIndex)strlen(cpath), isDir);
    if (url == NULL) {
        return (OSStatus)-50;
    }
    OSStatus st = LSOpenCFURLRef(url, NULL);
    CFRelease(url);
    return st;
}

/* ---- Model objects ------------------------------------------------------- */

@implementation DockWindowInfo
- (instancetype)initWithWid:(uint32_t)wid {
    self = [super init];
    if (self != nil) {
        _wid = wid;
        _title = @"";
        _appName = @"";
    }
    return self;
}
@end

@implementation DockAppInfo
- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _bundleIdentifier = @"";
        _name = @"";
        _bundlePath = @"";
        _executablePath = @"";
        _windows = [[NSArray alloc] init];
        _focused = NO;
    }
    return self;
}
@end

/* ---- Process table helpers ----------------------------------------------- */

typedef int (*dock_proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize);

static dock_proc_pidpath_fn dock_pidpath_fn(void) {
    static dock_proc_pidpath_fn fn = NULL;
    static BOOL resolved = NO;
    if (!resolved) {
        fn = (dock_proc_pidpath_fn)dlsym(RTLD_DEFAULT, "proc_pidpath");
        resolved = YES;
    }
    return fn;
}

/* Extracts the enclosing .app bundle path from an executable path.  Returns
 * NO when the executable does not live inside a bundle. */
static BOOL dock_bundle_from_exec_path(const char *execPath, char *out, size_t outSize) {
    if (execPath == NULL || out == NULL || outSize == 0) {
        return NO;
    }
    const char *marker = strstr(execPath, ".app/Contents/MacOS/");
    if (marker == NULL) {
        return NO;
    }
    size_t len = (size_t)(marker - execPath) + 4; /* include ".app" */
    if (len >= outSize) {
        return NO;
    }
    memcpy(out, execPath, len);
    out[len] = '\0';
    return YES;
}

static NSString *dock_bundle_name_from_path(NSString *bundlePath) {
    NSString *last = [bundlePath lastPathComponent];
    if ([last hasSuffix:@".app"]) {
        last = [last substringToIndex:[last length] - 4];
    }
    return last != nil ? last : @"";
}

/* ---- Service ------------------------------------------------------------- */

@interface DockWorkspaceService () {
    NSArray<DockAppInfo *> *_apps;
    NSArray<DockWindowInfo *> *_windows;
    BOOL _running;
    dispatch_queue_t _workQueue;
    int _winListToken;
    int _shieldToken;
    BOOL _shieldLocked;
    NSMutableDictionary *_bundleInfoCache;
    NSString *_lastSignature;
}
@end

@implementation DockWorkspaceService

+ (instancetype)sharedService {
    static DockWorkspaceService *shared = nil;
    if (shared == nil) {
        shared = [[DockWorkspaceService alloc] init];
    }
    return shared;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _apps = [[NSArray alloc] init];
        _windows = [[NSArray alloc] init];
        _workQueue = dispatch_queue_create("org.edenos.dock.workspace", DISPATCH_QUEUE_CONCURRENT);
        _bundleInfoCache = [[NSMutableDictionary alloc] init];
        _winListToken = 0;
        _shieldToken = 0;
        _shieldLocked = NO;
    }
    return self;
}

- (void)start {
    if (_running) {
        return;
    }
    _running = YES;

    /* Initial shield state (1 = locked). */
    int checkToken = 0;
    if (notify_register_check(CA_SHIELD_STATE_NOTIFY_NAME, &checkToken) == NOTIFY_STATUS_OK) {
        uint64_t state = 0;
        if (notify_get_state(checkToken, &state) == NOTIFY_STATUS_OK) {
            _shieldLocked = (state != 0);
        }
        notify_cancel(checkToken);
    }

    dispatch_queue_t main = dispatch_get_main_queue();
    if (notify_register_dispatch(CA_WINDOW_LIST_NOTIFY_NAME, &_winListToken, main,
                                 ^(int token) {
                                     (void)token;
                                     [self handleWindowListEvent];
                                 }) != NOTIFY_STATUS_OK) {
        _winListToken = 0;
    }
    if (notify_register_dispatch(CA_SHIELD_STATE_NOTIFY_NAME, &_shieldToken, main,
                                 ^(int token) {
                                     uint64_t state = 0;
                                     BOOL locked = NO;
                                     if (notify_get_state(token, &state) == NOTIFY_STATUS_OK) {
                                         locked = (state != 0);
                                     }
                                     if (locked != _shieldLocked) {
                                         _shieldLocked = locked;
                                         if (self.onShieldStateChanged != nil) {
                                             self.onShieldStateChanged(locked);
                                         }
                                     }
                                 }) != NOTIFY_STATUS_OK) {
        _shieldToken = 0;
    }

    NSNotificationCenter *nc = [[NSWorkspace sharedWorkspace] notificationCenter];
    [nc addObserver:self
           selector:@selector(workspaceNotification:)
               name:NSWorkspaceDidActivateApplicationNotification
             object:nil];
    [nc addObserver:self
           selector:@selector(workspaceNotification:)
               name:NSWorkspaceDidTerminateApplicationNotification
             object:nil];
    [nc addObserver:self
           selector:@selector(workspaceNotification:)
               name:NSWorkspaceActiveSpaceDidChangeNotification
             object:nil];

    [self refreshFromWindowList];
}

- (void)stop {
    if (!_running) {
        return;
    }
    _running = NO;
    if (_winListToken != 0) {
        notify_cancel(_winListToken);
        _winListToken = 0;
    }
    if (_shieldToken != 0) {
        notify_cancel(_shieldToken);
        _shieldToken = 0;
    }
    NSNotificationCenter *nc = [[NSWorkspace sharedWorkspace] notificationCenter];
    [nc removeObserver:self];
}

- (BOOL)isScreenLocked {
    return _shieldLocked;
}

- (void)handleWindowListEvent {
    if (!_running) {
        return;
    }
    if ([self refreshFromWindowList]) {
        if (self.onChange != nil) {
            self.onChange();
        }
    }
}

- (void)workspaceNotification:(NSNotification *)note {
    (void)note;
    [self handleWindowListEvent];
}

- (NSArray<DockAppInfo *> *)runningApps {
    return _apps;
}

- (NSArray<DockWindowInfo *> *)allWindows {
    return _windows;
}

/* ---- Bundle metadata (cached by mtime) ----------------------------------- */

- (NSDictionary *)bundleInfoForPath:(NSString *)bundlePath {
    if (bundlePath.length == 0) {
        return nil;
    }
    NSString *plistPath = [bundlePath stringByAppendingPathComponent:@"Contents/Info.plist"];
    struct stat st;
    const char *cpath = [plistPath fileSystemRepresentation];
    BOOL haveStat = (cpath != NULL && stat(cpath, &st) == 0);
    NSNumber *mtime = haveStat ? [NSNumber numberWithLongLong:(long long)st.st_mtime]
                                        : [NSNumber numberWithInt:0];

    NSDictionary *cached = [_bundleInfoCache objectForKey:bundlePath];
    if (cached != nil && [[cached objectForKey:@"mtime"] isEqual:mtime]) {
        return cached;
    }
    NSDictionary *plist = (plistPath != nil)
                              ? [NSDictionary dictionaryWithContentsOfFile:plistPath]
                              : nil;
    NSString *bundleID = @"";
    NSString *name = @"";
    NSString *execName = @"";
    BOOL hidden = NO;
    if ([plist isKindOfClass:[NSDictionary class]]) {
        id v = [plist objectForKey:@"CFBundleIdentifier"];
        if ([v isKindOfClass:[NSString class]]) bundleID = v;
        v = [plist objectForKey:@"CFBundleDisplayName"];
        if (![v isKindOfClass:[NSString class]] || [v length] == 0) {
            v = [plist objectForKey:@"CFBundleName"];
        }
        if ([v isKindOfClass:[NSString class]]) name = v;
        v = [plist objectForKey:@"CFBundleExecutable"];
        if ([v isKindOfClass:[NSString class]]) execName = v;
        v = [plist objectForKey:@"LSUIElement"];
        if ([v respondsToSelector:@selector(boolValue)] && [v boolValue]) hidden = YES;
        v = [plist objectForKey:@"LSBackgroundOnly"];
        if ([v respondsToSelector:@selector(boolValue)] && [v boolValue]) hidden = YES;
    }
    if (name.length == 0) {
        name = dock_bundle_name_from_path(bundlePath);
    }
    NSString *execPath = (execName.length > 0)
                             ? [[bundlePath stringByAppendingPathComponent:@"Contents/MacOS"]
                                   stringByAppendingPathComponent:execName]
                             : @"";
    NSDictionary *info = [NSDictionary dictionaryWithObjectsAndKeys:
                                            mtime, @"mtime",
                                            bundleID ? bundleID : @"", @"bundleID",
                                            name ? name : @"", @"name",
                                            execPath ? execPath : @"", @"execPath",
                                            [NSNumber numberWithBool:hidden], @"hidden",
                                            nil];
    [_bundleInfoCache setObject:info forKey:bundlePath];
    return info;
}

/* ---- Window-list + process-table snapshot -------------------------------- */

- (BOOL)refreshFromWindowList {
    ca_msg_win_list_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    if ([DockSkyLight copyWindowList:&rep flags:0] != 0) {
        return NO;
    }

    pid_t myPid = getpid();
    NSMutableArray *windows = [NSMutableArray array];

    for (uint32_t i = 0; i < rep.count && i < CA_WIN_LIST_MAX; i++) {
        const ca_win_info_t *wi = &rep.wins[i];
        if (wi->wid == 0 || wi->owner_pid == myPid) {
            continue;
        }
        DockWindowInfo *w = [[DockWindowInfo alloc] initWithWid:wi->wid];
        w.pid = wi->owner_pid;
        w.title = [NSString stringWithUTF8String:wi->title] ?: @"";
        w.appName = [NSString stringWithUTF8String:wi->app_name] ?: @"";
        w.x = wi->x;
        w.y = wi->y;
        w.width = wi->w;
        w.height = wi->h;
        w.level = wi->level;
        w.onscreen = wi->onscreen != 0;
        w.minimized = wi->minimized != 0;
        w.titled = wi->titled != 0;
        w.focused = (wi->focused != 0) || (rep.focused_wid == wi->wid);
        [windows addObject:w];
    }

    /* Running application bundles from the process table. */
    NSMutableArray *apps = [NSMutableArray array];
    dock_proc_pidpath_fn pidpath = dock_pidpath_fn();
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t len = 0;
    if (pidpath != NULL && sysctl(mib, 4, NULL, &len, NULL, 0) == 0 && len > 0) {
        len += len / 4 + 4096;
        struct kinfo_proc *procs = (struct kinfo_proc *)malloc(len);
        if (procs != NULL && sysctl(mib, 4, procs, &len, NULL, 0) == 0) {
            int count = (int)(len / sizeof(struct kinfo_proc));
            NSMutableSet *seenBundles = [NSMutableSet set];
            for (int i = 0; i < count; i++) {
                pid_t pid = procs[i].kp_proc.p_pid;
                if (pid <= 1 || pid == myPid || procs[i].kp_proc.p_stat == SZOMB) {
                    continue;
                }
                char ppath[PATH_MAX];
                ppath[0] = '\0';
                if (pidpath((int)pid, ppath, (uint32_t)sizeof(ppath)) <= 0) {
                    continue;
                }
                char bundleRaw[PATH_MAX];
                if (!dock_bundle_from_exec_path(ppath, bundleRaw, sizeof(bundleRaw))) {
                    continue;
                }
                char canon[PATH_MAX];
                const char *finalPath = realpath(bundleRaw, canon) ? canon : bundleRaw;
                NSString *bundlePath = [NSString stringWithUTF8String:finalPath];
                if (bundlePath.length == 0) {
                    continue;
                }
                /* One tile per bundle: the lowest live pid owns it. */
                if ([seenBundles containsObject:bundlePath]) {
                    continue;
                }
                NSDictionary *info = [self bundleInfoForPath:bundlePath];
                if (info == nil || [[info objectForKey:@"hidden"] boolValue]) {
                    continue;
                }
                NSString *bundleID = [info objectForKey:@"bundleID"];
                if ([bundleID isEqualToString:@"com.apple.dock"]) {
                    continue;
                }
                [seenBundles addObject:bundlePath];

                DockAppInfo *app = [[DockAppInfo alloc] init];
                app.pid = pid;
                app.bundlePath = bundlePath;
                app.bundleIdentifier = bundleID ? bundleID : @"";
                app.name = [info objectForKey:@"name"];
                app.executablePath = [NSString stringWithUTF8String:ppath] ?: @"";
                NSMutableArray *appWindows = [NSMutableArray array];
                BOOL focused = NO;
                for (DockWindowInfo *w in windows) {
                    if (w.pid != pid) {
                        continue;
                    }
                    if (w.titled && (w.onscreen || w.minimized)) {
                        [appWindows addObject:w];
                        if (w.focused) {
                            focused = YES;
                        }
                    }
                }
                app.windows = appWindows;
                app.focused = focused;
                [apps addObject:app];
            }
        }
        if (procs != NULL) {
            free(procs);
        }
    }

    /* Signature for change detection. */
    NSMutableString *sig = [NSMutableString stringWithCapacity:256];
    for (DockWindowInfo *w in windows) {
        [sig appendFormat:@"w%u:%d:%d:%d:%d:%d:%d:%d:%d:%d:%@|", w.wid, w.pid,
                          (int)w.x, (int)w.y, (int)w.width, (int)w.height, (int)w.level,
                          w.onscreen ? 1 : 0, w.minimized ? 1 : 0, w.focused ? 1 : 0,
                          w.title];
    }
    for (DockAppInfo *a in apps) {
        [sig appendFormat:@"a%d:%@:%@:%d|", a.pid, a.bundlePath, a.name, a.focused ? 1 : 0];
    }
    BOOL changed = (_lastSignature == nil || ![_lastSignature isEqualToString:sig]);
    _lastSignature = [sig copy];

    _windows = [windows copy];
    _apps = [apps copy];
    return changed;
}

/* ---- Actions ------------------------------------------------------------- */

- (BOOL)activateWindow:(uint32_t)wid title:(NSString *)title {
    const char *ctitle = (title.length > 0) ? [title UTF8String] : NULL;
    int rc = [DockSkyLight activateWindow:wid unminimize:YES title:ctitle];
    return rc == 0;
}

- (BOOL)activateApp:(DockAppInfo *)app {
    if (app == nil) {
        return NO;
    }
    /* 1. Prefer a visible window. */
    for (DockWindowInfo *w in app.windows) {
        if (!w.minimized && w.onscreen) {
            if ([self activateWindow:w.wid title:w.title]) {
                return YES;
            }
        }
    }
    /* 2. Then a minimized window (unminimizes). */
    for (DockWindowInfo *w in app.windows) {
        if (w.minimized) {
            if ([self activateWindow:w.wid title:w.title]) {
                return YES;
            }
        }
    }
    /* 3. Running without windows: unhide + AppKit reopen notification. */
    if (app.pid > 0) {
        if (app.pid > 0) {
            (void)SLSSetProcessHidden(app.pid, 0);
        }
        (void)[DockSkyLight postReopenNotificationForPid:app.pid];
        return YES;
    }
    /* 4. Bundle path known but not running: launch it. */
    if (app.bundlePath.length > 0) {
        [self launchApplicationAtPath:app.bundlePath completion:nil];
        return YES;
    }
    return NO;
}

- (void)launchApplicationAtPath:(NSString *)path completion:(void (^)(BOOL ok))completion {
    if (path.length == 0) {
        if (completion != nil) {
            completion(NO);
        }
        return;
    }
    NSString *pathCopy = [dock_resolve_terminal_app_path(path) copy];
    void (^done)(BOOL) = completion;
    dispatch_async(_workQueue, ^{
        OSStatus st = dock_open_fs_path(pathCopy);
        if (done != nil) {
            dispatch_async(dispatch_get_main_queue(), ^{
                done(st == noErr);
            });
        }
    });
}

- (void)terminateApp:(DockAppInfo *)app force:(BOOL)force {
    if (app == nil || app.pid <= 1) {
        return;
    }
    pid_t pid = app.pid;
    dispatch_async(_workQueue, ^{
        if (force) {
            (void)kill(pid, SIGKILL);
            return;
        }
        (void)kill(pid, SIGTERM);
        /* Give the app a grace period to exit cleanly on this background
         * queue, then escalate. */
        for (int i = 0; i < 20; i++) {
            usleep(100 * 1000);
            if (kill(pid, 0) != 0) {
                return;
            }
        }
        (void)kill(pid, SIGKILL);
    });
}

- (BOOL)isApplicationAtPathRunning:(NSString *)path {
    if (path.length == 0) {
        return NO;
    }
    char canon[PATH_MAX];
    const char *raw = [path fileSystemRepresentation];
    NSString *resolved = (raw != NULL && realpath(raw, canon) != NULL)
                             ? [NSString stringWithUTF8String:canon]
                             : path;
    for (DockAppInfo *app in _apps) {
        if ([app.bundlePath isEqualToString:resolved] || [app.bundlePath isEqualToString:path]) {
            return YES;
        }
    }
    return NO;
}

- (void)openPath:(NSString *)path completion:(void (^)(BOOL ok))completion {
    if (path.length == 0) {
        if (completion != nil) {
            completion(NO);
        }
        return;
    }
    NSString *pathCopy = [dock_resolve_terminal_app_path(path) copy];
    void (^done)(BOOL) = completion;
    dispatch_async(_workQueue, ^{
        OSStatus st = dock_open_fs_path(pathCopy);
        if (done != nil) {
            dispatch_async(dispatch_get_main_queue(), ^{
                done(st == noErr);
            });
        }
    });
}

- (void)openURLString:(NSString *)urlString completion:(void (^)(BOOL ok))completion {
    if (urlString.length == 0) {
        if (completion != nil) {
            completion(NO);
        }
        return;
    }
    NSString *stringCopy = [urlString copy];
    void (^done)(BOOL) = completion;
    dispatch_async(_workQueue, ^{
        NSURL *url = [NSURL URLWithString:stringCopy];
        OSStatus st = (url != nil) ? LSOpenCFURLRef((__bridge CFURLRef)url, NULL) : (OSStatus)-50;
        if (done != nil) {
            dispatch_async(dispatch_get_main_queue(), ^{
                done(st == noErr);
            });
        }
    });
}

- (BOOL)revealPathInFileManager:(NSString *)path {
    if (path.length == 0) {
        return NO;
    }
    /* Open the containing folder; LaunchServices routes folders to Atlas. */
    NSString *dir = [path stringByDeletingLastPathComponent];
    if (dir.length == 0) {
        dir = path;
    }
    return dock_open_fs_path(dir) == noErr;
}

- (BOOL)setHidden:(BOOL)hidden forApp:(DockAppInfo *)app {
    if (app == nil || app.pid <= 1) {
        return NO;
    }
    return SLSSetProcessHidden(app.pid, hidden ? 1 : 0) == kSLSErrorSuccess;
}

- (void)reopenApp:(DockAppInfo *)app {
    if (app == nil || app.pid <= 1) {
        return;
    }
    (void)SLSSetProcessHidden(app.pid, 0);
    (void)[DockSkyLight postReopenNotificationForPid:app.pid];
}

@end
