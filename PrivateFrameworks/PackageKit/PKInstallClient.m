/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKInstallClient.m -- Atomic staging (same filesystem), preinstall/postinstall script
 * execution with exact macOS argv/env, full rollback on failure, atomic receipt write,
 * and LaunchServices (.app) registration via LSRegisterURL.
 */

#import "PKInstallClient.h"
#import "PKArchive.h"
#import "PKDistribution.h"
#import "PKPayloadStreamer.h"
#import "PKReceipt.h"

#import <CoreServices/CoreServices.h>
#include "LaunchServices.h"

#include <bom/bom_paths.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static NSError *pk_install_error(NSInteger code, NSString *msg) {
    return [NSError errorWithDomain:@"com.apple.PackageKit.Install"
                               code:code
                           userInfo:@{ NSLocalizedDescriptionKey: msg ?: @"Install failed" }];
}

static int mkdir_p_i(const char *path, mode_t mode) {
    if (!path || !path[0] || strcmp(path, "/") == 0) return 0;
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    if (strcmp(tmp, "/") == 0) return 0;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (stat(tmp, &st) != 0) {
                if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
            }
            *p = '/';
        }
    }
    if (stat(tmp, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
    return 0;
}

static void rm_rf_i(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        DIR *dp = opendir(path);
        if (dp) {
            struct dirent *de;
            while ((de = readdir(dp)) != NULL) {
                if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                    continue;
                char child[PATH_MAX];
                snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
                rm_rf_i(child);
            }
            closedir(dp);
        }
        rmdir(path);
    } else {
        unlink(path);
    }
}

typedef NS_ENUM(NSInteger, PKRollbackKind) {
    PKRollbackCreatedFile = 1,
    PKRollbackCreatedDir  = 2,
    PKRollbackBackupFile  = 3,
};

@interface PKRollbackEntry : NSObject
@property (nonatomic) PKRollbackKind kind;
@property (nonatomic, copy) NSString *destPath;
@property (nonatomic, copy, nullable) NSString *backupPath;
@end

@implementation PKRollbackEntry
@end

@interface PKStagedComponent : NSObject
@property (nonatomic, strong) PKPackageReference *ref;
@property (nonatomic, copy) NSString *dstRoot;
@property (nonatomic, copy) NSString *installPrefix;
@property (nonatomic, copy) NSString *payloadStageDir;
@property (nonatomic, copy, nullable) NSString *scriptsDir;
@property (nonatomic, copy, nullable) NSString *bomPath;
@end

@implementation PKStagedComponent
@end

@implementation PKInstallRequest
- (instancetype)init {
    self = [super init];
    if (self) {
        _targetVolume = @"/";
        _installProcessName = @"installer";
        _commandLineInstall = YES;
        _allowUntrusted = YES;
    }
    return self;
}
@end

@implementation PKInstallClient

- (void)emitPhase:(NSString *)phase percent:(double)pct {
    if (self.progressHandler) {
        self.progressHandler(phase, pct);
    }
}

- (void)emitLog:(NSString *)msg {
    if (self.logHandler) {
        self.logHandler(msg);
    }
}

static NSString *resolve_target_volume(NSString *raw) {
    if (!raw || raw.length == 0 || [raw isEqualToString:@"/"]) return @"/";
    if ([raw isEqualToString:@"CurrentUserHomeDirectory"]) {
        const char *home = getenv("HOME");
        if (home && home[0]) return [NSString stringWithUTF8String:home];
        return @"/tmp";
    }
    NSString *v = raw;
    while (v.length > 1 && [v hasSuffix:@"/"]) v = [v substringToIndex:v.length - 1];
    return v;
}

static NSString *join_dst_root(NSString *targetVolume, NSString *installLocation) {
    NSString *loc = installLocation ?: @"/";
    while ([loc hasPrefix:@"/"]) loc = [loc substringFromIndex:1];
    while ([loc hasSuffix:@"/"]) loc = [loc substringToIndex:loc.length - 1];
    if (loc.length == 0) return targetVolume;
    if ([targetVolume isEqualToString:@"/"]) return [@"/" stringByAppendingString:loc];
    return [targetVolume stringByAppendingPathComponent:loc];
}

static int run_pkg_script(NSString *scriptPath,
                          NSString *scriptName,
                          NSString *packagePath,
                          NSString *dstRoot,
                          NSString *targetVolume,
                          NSString *installerTemp,
                          BOOL commandLineInstall) {
    if (!scriptPath || access(scriptPath.fileSystemRepresentation, F_OK) != 0)
        return 0;
    chmod(scriptPath.fileSystemRepresentation, 0755);

    const char *user = getenv("USER");
    if (!user || !user[0]) user = (geteuid() == 0) ? "root" : "user";
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = (geteuid() == 0) ? "/var/root" : "/tmp";

    NSMutableArray *envList = [NSMutableArray array];
    [envList addObject:[NSString stringWithFormat:@"PACKAGE_PATH=%@", packagePath]];
    [envList addObject:[NSString stringWithFormat:@"INSTALLER_TEMP=%@", installerTemp]];
    [envList addObject:[NSString stringWithFormat:@"INSTALLER_SECURE_TEMP=%@", installerTemp]];
    [envList addObject:[NSString stringWithFormat:@"DSTROOT=%@", dstRoot]];
    [envList addObject:[NSString stringWithFormat:@"DSTVOLUME=%@", targetVolume]];
    [envList addObject:[NSString stringWithFormat:@"TARGET_VOLUME=%@", targetVolume]];
    [envList addObject:[NSString stringWithFormat:@"SCRIPT_NAME=%@", scriptName]];
    if (commandLineInstall) {
        [envList addObject:@"COMMAND_LINE_INSTALL=1"];
    }
    [envList addObject:[NSString stringWithFormat:@"USER=%s", user]];
    [envList addObject:[NSString stringWithFormat:@"HOME=%s", home]];
    [envList addObject:@"PATH=/usr/bin:/bin:/usr/sbin:/sbin"];

    char *argv[6];
    argv[0] = (char *)scriptPath.fileSystemRepresentation;
    argv[1] = (char *)packagePath.fileSystemRepresentation;
    argv[2] = (char *)dstRoot.fileSystemRepresentation;
    argv[3] = (char *)targetVolume.fileSystemRepresentation;
    argv[4] = (char *)"/";
    argv[5] = NULL;

    char **envp = (char **)calloc(envList.count + 1, sizeof(char *));
    if (!envp) return -1;
    for (NSUInteger i = 0; i < envList.count; i++) {
        envp[i] = (char *)[(NSString *)envList[i] UTF8String];
    }

    pid_t pid = -1;
    int rc = posix_spawn(&pid, argv[0], NULL, NULL, argv, envp);
    free(envp);
    if (rc != 0) return -1;

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

static NSString *find_script_in_dir(NSString *scriptsDir, NSString *preferred, NSString *def1, NSString *def2) {
    if (!scriptsDir) return nil;
    NSArray *candidates = @[
        preferred ?: @"",
        def1 ?: @"",
        def2 ?: @""
    ];
    for (NSString *cand in candidates) {
        if (cand.length == 0) continue;
        NSString *name = cand;
        if ([name hasPrefix:@"./"]) name = [name substringFromIndex:2];
        NSString *full = [scriptsDir stringByAppendingPathComponent:name];
        if (access(full.fileSystemRepresentation, F_OK) == 0) {
            return full;
        }
    }
    return nil;
}

/* Recursively commit staged tree into dstRoot, recording rollback entries and installed .app bundles */
static int commit_tree_rec(NSString *srcDir,
                           NSString *dstDir,
                           NSString *rollbackRoot,
                           NSUInteger *backupSeq,
                           NSMutableArray *manifest,
                           NSMutableArray *installedApps,
                           char *errbuf,
                           size_t errlen) {
    DIR *dp = opendir(srcDir.fileSystemRepresentation);
    if (!dp) {
        snprintf(errbuf, errlen, "opendir %s: %s", srcDir.fileSystemRepresentation, strerror(errno));
        return -1;
    }
    struct dirent *de;
    int rc = 0;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        NSString *name = [NSString stringWithUTF8String:de->d_name];
        if (!name) continue;
        NSString *srcPath = [srcDir stringByAppendingPathComponent:name];
        NSString *dstPath = [dstDir stringByAppendingPathComponent:name];

        struct stat sst;
        if (lstat(srcPath.fileSystemRepresentation, &sst) != 0) continue;

        if (S_ISDIR(sst.st_mode)) {
            struct stat dst_st;
            BOOL existed = (lstat(dstPath.fileSystemRepresentation, &dst_st) == 0);
            if (existed && !S_ISDIR(dst_st.st_mode)) {
                /* Replace non-dir with dir: back up existing */
                NSString *bpath = [rollbackRoot stringByAppendingPathComponent:
                    [NSString stringWithFormat:@"bak_%lu", (unsigned long)(*backupSeq)++]];
                if (rename(dstPath.fileSystemRepresentation, bpath.fileSystemRepresentation) != 0) {
                    snprintf(errbuf, errlen, "backup %s: %s", dstPath.fileSystemRepresentation, strerror(errno));
                    rc = -1;
                    break;
                }
                PKRollbackEntry *re = [[PKRollbackEntry alloc] init];
                re.kind = PKRollbackBackupFile;
                re.destPath = dstPath;
                re.backupPath = bpath;
                [manifest addObject:re];
                existed = NO;
            }
            if (!existed) {
                if (mkdir(dstPath.fileSystemRepresentation, sst.st_mode & 07777) != 0) {
                    snprintf(errbuf, errlen, "mkdir %s: %s", dstPath.fileSystemRepresentation, strerror(errno));
                    rc = -1;
                    break;
                }
                PKRollbackEntry *re = [[PKRollbackEntry alloc] init];
                re.kind = PKRollbackCreatedDir;
                re.destPath = dstPath;
                [manifest addObject:re];
            }
            if (commit_tree_rec(srcPath, dstPath, rollbackRoot, backupSeq, manifest, installedApps, errbuf, errlen) != 0) {
                rc = -1;
                break;
            }
            if ([name.lowercaseString hasSuffix:@".app"]) {
                NSString *infoP = [dstPath stringByAppendingPathComponent:@"Contents/Info.plist"];
                if (access(infoP.fileSystemRepresentation, R_OK) == 0) {
                    [installedApps addObject:dstPath];
                }
            }
        } else {
            /* Regular file, symlink, etc. */
            struct stat dst_st;
            if (lstat(dstPath.fileSystemRepresentation, &dst_st) == 0) {
                if (S_ISDIR(dst_st.st_mode)) {
                    snprintf(errbuf, errlen, "cannot overwrite directory %s with file", dstPath.fileSystemRepresentation);
                    rc = -1;
                    break;
                }
                NSString *bpath = [rollbackRoot stringByAppendingPathComponent:
                    [NSString stringWithFormat:@"bak_%lu", (unsigned long)(*backupSeq)++]];
                if (rename(dstPath.fileSystemRepresentation, bpath.fileSystemRepresentation) != 0) {
                    snprintf(errbuf, errlen, "backup %s: %s", dstPath.fileSystemRepresentation, strerror(errno));
                    rc = -1;
                    break;
                }
                PKRollbackEntry *re = [[PKRollbackEntry alloc] init];
                re.kind = PKRollbackBackupFile;
                re.destPath = dstPath;
                re.backupPath = bpath;
                [manifest addObject:re];
            } else {
                PKRollbackEntry *re = [[PKRollbackEntry alloc] init];
                re.kind = PKRollbackCreatedFile;
                re.destPath = dstPath;
                [manifest addObject:re];
            }

            if (rename(srcPath.fileSystemRepresentation, dstPath.fileSystemRepresentation) != 0) {
                snprintf(errbuf, errlen, "commit rename %s -> %s: %s",
                         srcPath.fileSystemRepresentation, dstPath.fileSystemRepresentation, strerror(errno));
                rc = -1;
                break;
            }
        }
    }
    closedir(dp);
    return rc;
}

static void perform_rollback(NSArray *manifest) {
    /* Process in reverse order so newly created files/dirs unwind cleanly before restoring backups */
    for (NSInteger i = (NSInteger)manifest.count - 1; i >= 0; i--) {
        PKRollbackEntry *re = manifest[(NSUInteger)i];
        if (re.kind == PKRollbackCreatedFile) {
            unlink(re.destPath.fileSystemRepresentation);
        } else if (re.kind == PKRollbackCreatedDir) {
            rmdir(re.destPath.fileSystemRepresentation);
        } else if (re.kind == PKRollbackBackupFile && re.backupPath) {
            unlink(re.destPath.fileSystemRepresentation);
            (void)rename(re.backupPath.fileSystemRepresentation, re.destPath.fileSystemRepresentation);
        }
    }
}

- (BOOL)installWithRequest:(PKInstallRequest *)request error:(NSError **)error {
    if (!request || request.packagePath.length == 0) {
        if (error) *error = pk_install_error(EINVAL, @"Missing package path");
        return NO;
    }

    NSString *targetVol = resolve_target_volume(request.targetVolume);
    [self emitPhase:@"Preparing for installation..." percent:0.0];

    /* 1. Open archive & parse Distribution/PackageInfo */
    PKArchive *archive = [PKArchive archiveWithPath:request.packagePath error:error];
    if (!archive) return NO;

    PKDistribution *dist = [PKDistribution distributionFromArchive:archive error:error];
    if (!dist) return NO;

    PKDistributionController *ctrl = [[PKDistributionController alloc] initWithDistribution:dist
                                                                               targetVolume:targetVol
                                                                                      error:error];
    if (!ctrl) return NO;

    /* 2. Apply ChoiceChangesXML if specified */
    if (request.choiceChangesXMLPath.length > 0) {
        if (![ctrl applyChoiceChangesXMLAtPath:request.choiceChangesXMLPath error:error]) {
            return NO;
        }
    }

    /* 3. Run installation-check and volume-check JS */
    if (![ctrl runInstallationCheck:error]) return NO;
    if (![ctrl runVolumeCheck:error]) return NO;

    NSArray *selectedRefs = [ctrl selectedPackageReferences];
    if (selectedRefs.count == 0) {
        [self emitPhase:@"The install was successful." percent:100.0];
        return YES;
    }

    /* 4. Create same-filesystem staging root (<targetVolume>/.eden-pkg-stage.<pid>) */
    NSString *stageRoot = nil;
    if ([targetVol isEqualToString:@"/"]) {
        stageRoot = [NSString stringWithFormat:@"/.eden-pkg-stage.%d", (int)getpid()];
    } else {
        stageRoot = [targetVol stringByAppendingPathComponent:
                     [NSString stringWithFormat:@".eden-pkg-stage.%d", (int)getpid()]];
    }
    if (mkdir(stageRoot.fileSystemRepresentation, 0700) != 0) {
        /* Fallback to /tmp if targetVolume root is read-only/unwritable */
        stageRoot = [NSString stringWithFormat:@"/tmp/.eden-pkg-stage.%d", (int)getpid()];
        if (mkdir(stageRoot.fileSystemRepresentation, 0700) != 0 && errno != EEXIST) {
            if (error) *error = pk_install_error(errno, @"Failed to create staging directory");
            return NO;
        }
    }
    NSString *rollbackRoot = [stageRoot stringByAppendingPathComponent:@"rollback"];
    mkdir(rollbackRoot.fileSystemRepresentation, 0700);

    NSMutableArray *stagedComps = [NSMutableArray array];
    NSMutableArray *manifest = [NSMutableArray array];
    NSMutableArray *installedApps = [NSMutableArray array];
    NSUInteger backupSeq = 0;
    BOOL ok = YES;
    NSError *failErr = nil;

    [self emitPhase:@"Extracting files..." percent:15.0];

    /* 5. Extract each component's Payload, Scripts, and Bom into same-FS stage */
    NSUInteger idx = 0;
    for (PKPackageReference *ref in selectedRefs) {
        PKStagedComponent *sc = [[PKStagedComponent alloc] init];
        sc.ref = ref;
        sc.dstRoot = join_dst_root(targetVol, ref.installLocation);
        NSString *pfx = ref.installLocation ?: @"";
        while ([pfx hasPrefix:@"/"]) pfx = [pfx substringFromIndex:1];
        while ([pfx hasSuffix:@"/"]) pfx = [pfx substringToIndex:pfx.length - 1];
        sc.installPrefix = pfx;
        sc.payloadStageDir = [stageRoot stringByAppendingPathComponent:
                              [NSString stringWithFormat:@"payload.%lu", (unsigned long)idx]];
        mkdir_p_i(sc.payloadStageDir.fileSystemRepresentation, 0755);

        NSString *prefix = ref.subpath.length > 0 ? ref.subpath : @"";
        NSString *payloadEntry = prefix.length > 0 ? [prefix stringByAppendingPathComponent:@"Payload"] : @"Payload";
        NSString *scriptsEntry = prefix.length > 0 ? [prefix stringByAppendingPathComponent:@"Scripts"] : @"Scripts";
        NSString *bomEntry     = prefix.length > 0 ? [prefix stringByAppendingPathComponent:@"Bom"]     : @"Bom";

        /* Extract Bom if present */
        if ([archive hasEntry:bomEntry]) {
            NSString *bomFile = [stageRoot stringByAppendingPathComponent:
                                 [NSString stringWithFormat:@"bom.%lu", (unsigned long)idx]];
            if ([archive extractEntry:bomEntry toPath:bomFile error:nil]) {
                sc.bomPath = bomFile;
            }
        }

        /* Extract Scripts if present */
        if ([archive hasEntry:scriptsEntry]) {
            NSString *scriptsRaw = [stageRoot stringByAppendingPathComponent:
                                    [NSString stringWithFormat:@"scripts_raw.%lu", (unsigned long)idx]];
            NSString *scriptsDir = [stageRoot stringByAppendingPathComponent:
                                    [NSString stringWithFormat:@"scripts.%lu", (unsigned long)idx]];
            mkdir(scriptsDir.fileSystemRepresentation, 0700);
            if ([archive extractEntry:scriptsEntry toPath:scriptsRaw error:&failErr]) {
                if (![PKPayloadStreamer extractPayloadAtPath:scriptsRaw toDirectory:scriptsDir error:&failErr]) {
                    ok = NO;
                    break;
                }
                unlink(scriptsRaw.fileSystemRepresentation);
                sc.scriptsDir = scriptsDir;
            } else {
                ok = NO;
                break;
            }
        }

        /* Extract Payload via streaming PKPayloadStreamer */
        if ([archive hasEntry:payloadEntry]) {
            NSString *payloadRaw = [stageRoot stringByAppendingPathComponent:
                                    [NSString stringWithFormat:@"payload_raw.%lu", (unsigned long)idx]];
            if (![archive extractEntry:payloadEntry toPath:payloadRaw error:&failErr]) {
                ok = NO;
                break;
            }
            if (![PKPayloadStreamer extractPayloadAtPath:payloadRaw toDirectory:sc.payloadStageDir error:&failErr]) {
                unlink(payloadRaw.fileSystemRepresentation);
                ok = NO;
                break;
            }
            unlink(payloadRaw.fileSystemRepresentation);
        }

        /* If component lacked a Bom, generate one from the staged payload tree via libbom before commit moves files */
        if (!sc.bomPath) {
            NSString *genBom = [stageRoot stringByAppendingPathComponent:
                                [NSString stringWithFormat:@"bom_gen.%lu", (unsigned long)idx]];
            struct bom_create_opts bopts;
            memset(&bopts, 0, sizeof(bopts));
            if (bom_create_from_dir(sc.payloadStageDir.fileSystemRepresentation,
                                    genBom.fileSystemRepresentation, &bopts) == 0) {
                sc.bomPath = genBom;
            }
        }

        [stagedComps addObject:sc];
        idx++;
        double pct = 15.0 + (35.0 * (double)idx / (double)selectedRefs.count);
        [self emitPhase:@"Extracting files..." percent:pct];
    }

    /* 6. Run preinstall, commit payloads atomically, then run postinstall */
    if (ok) {
        [self emitPhase:@"Writing files..." percent:55.0];
        NSUInteger cidx = 0;
        for (PKStagedComponent *sc in stagedComps) {
            NSString *instTemp = [stageRoot stringByAppendingPathComponent:
                                  [NSString stringWithFormat:@"tmp.%lu", (unsigned long)cidx]];
            mkdir(instTemp.fileSystemRepresentation, 0700);

            /* 6a. preinstall / preflight */
            NSString *pre = find_script_in_dir(sc.scriptsDir, sc.ref.preinstallScript, @"preinstall", @"preflight");
            if (pre) {
                [self emitPhase:@"Running package scripts..." percent:60.0];
                int prc = run_pkg_script(pre, @"preinstall", request.packagePath,
                                         sc.dstRoot, targetVol, instTemp, request.commandLineInstall);
                if (prc != 0) {
                    failErr = pk_install_error(prc, [NSString stringWithFormat:@"preinstall script failed (exit %d) for %@", prc, sc.ref.identifier]);
                    ok = NO;
                    break;
                }
            }

            /* 6b. Ensure dstRoot exists & commit staged tree atomically */
            if (mkdir_p_i(sc.dstRoot.fileSystemRepresentation, 0755) != 0) {
                failErr = pk_install_error(errno, [NSString stringWithFormat:@"Cannot create destination %@", sc.dstRoot]);
                ok = NO;
                break;
            }
            char errbuf[256] = {0};
            if (commit_tree_rec(sc.payloadStageDir, sc.dstRoot, rollbackRoot,
                                &backupSeq, manifest, installedApps, errbuf, sizeof(errbuf)) != 0) {
                failErr = pk_install_error(EIO, [NSString stringWithUTF8String:errbuf] ?: @"Atomic commit failed");
                ok = NO;
                break;
            }

            /* 6c. postinstall / postflight */
            NSString *post = find_script_in_dir(sc.scriptsDir, sc.ref.postinstallScript, @"postinstall", @"postflight");
            if (post) {
                [self emitPhase:@"Running package scripts..." percent:80.0];
                int prc = run_pkg_script(post, @"postinstall", request.packagePath,
                                         sc.dstRoot, targetVol, instTemp, request.commandLineInstall);
                if (prc != 0) {
                    failErr = pk_install_error(prc, [NSString stringWithFormat:@"postinstall script failed (exit %d) for %@", prc, sc.ref.identifier]);
                    ok = NO;
                    break;
                }
            }

            cidx++;
        }
    }

    if (!ok) {
        [self emitPhase:@"Rolling back installation..." percent:0.0];
        perform_rollback(manifest);
        rm_rf_i(stageRoot.fileSystemRepresentation);
        if (error) *error = failErr ?: pk_install_error(1, @"Installation failed");
        return NO;
    }

    /* 7. Write receipts atomically */
    [self emitPhase:@"Validating packages..." percent:90.0];
    for (PKStagedComponent *sc in stagedComps) {
        PKReceipt *receipt = [[PKReceipt alloc] init];
        receipt.packageIdentifier = sc.ref.identifier;
        receipt.packageVersion = sc.ref.version;
        receipt.packageFileName = request.packagePath.lastPathComponent ?: @"";
        receipt.installPrefixPath = sc.installPrefix;
        receipt.installProcessName = request.installProcessName ?: @"installer";
        receipt.volumePath = targetVol;
        receipt.installDate = [NSDate date];
        if (![receipt writeAtomicallyWithBomAtPath:sc.bomPath
                                 stagedPayloadRoot:sc.dstRoot
                                             error:&failErr]) {
            /* Log receipt write failure */
            [self emitLog:[NSString stringWithFormat:@"Warning: failed to write receipt for %@: %@", sc.ref.identifier, failErr.localizedDescription]];
        }
    }

    /* 8. Register installed .app bundles via LaunchServices */
    for (NSString *appPath in installedApps) {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)appPath.fileSystemRepresentation,
            (CFIndex)strlen(appPath.fileSystemRepresentation), true);
        if (url) {
            (void)LSRegisterURL(url, true);
            CFRelease(url);
        }
    }

    /* 9. Clean up staging directory */
    rm_rf_i(stageRoot.fileSystemRepresentation);
    [self emitPhase:@"The install was successful." percent:100.0];
    return YES;
}

@end
