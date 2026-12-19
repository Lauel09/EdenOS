/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pkg_engine.h — macOS .pkg / .mpkg inspection, volume enumeration,
 * script execution, atomic payload install, receipt recording, and
 * LaunchServices registration for EdenOS Installer.app.
 */

#ifndef EDEN_INSTALLER_PKG_ENGINE_H
#define EDEN_INSTALLER_PKG_ENGINE_H

#import <Foundation/Foundation.h>
#include <stdint.h>

@interface PkgComponent : NSObject {
@public
    NSString *_identifier;
    NSString *_version;
    NSString *_title;
    NSString *_installLocation;
    uint64_t _installKBytes;
    uint64_t _numberOfFiles;
    NSString *_expandedDir;
    NSString *_payloadPath;
    NSString *_scriptsDir;
    NSString *_bomPath;
}
@end

@interface PkgPackage : NSObject {
@public
    NSString *_sourcePath;
    NSString *_stagingDir;
    BOOL _isDistribution;
    NSString *_title;
    NSString *_welcomeText;
    NSMutableArray *_components;
    uint64_t _totalInstallKBytes;
}
- (void)cleanupStaging;
- (NSString *)primaryIdentifier;
- (NSString *)primaryVersion;
- (NSString *)primaryInstallLocation;
@end

@interface PkgVolumeInfo : NSObject {
@public
    NSString *_name;
    NSString *_mountPath;
    uint64_t _freeBytes;
    uint64_t _totalBytes;
}
@end

@interface PkgInstallResult : NSObject {
@public
    BOOL _success;
    NSString *_errorMessage;
    NSUInteger _installedFileCount;
    NSString *_targetVolume;
    NSString *_primaryInstallPath;
    NSMutableArray *_installedAppPaths;
    NSMutableArray *_receiptPaths;
    NSMutableArray *_lsRegisterStatuses;
}
@end

typedef void (^PkgProgressBlock)(double percent, NSString *statusText);

/* Expand & parse a .pkg or .mpkg (both flat component and distribution archives). */
PkgPackage *PkgInspectPackage(NSString *pkgPath, NSString **outError);

/* Enumerate mounted volumes (/ and /Volumes subdirs) with statvfs free/total space. */
NSArray *PkgEnumerateVolumes(void);

/* Resolve effective install directory for a volume + component install-location. */
NSString *PkgResolveTargetDir(NSString *targetVolume, NSString *installLocation);

/* Run full installation pipeline for a previously inspected PkgPackage. */
PkgInstallResult *PkgPerformInstall(PkgPackage *pkg,
                                    NSString *targetVolume,
                                    BOOL isCommandLine,
                                    PkgProgressBlock progressBlock);

/* Human-readable byte formatter (e.g. "1.4 MB", "42 KB"). */
NSString *PkgFormatBytes(uint64_t bytes);

#endif /* EDEN_INSTALLER_PKG_ENGINE_H */
