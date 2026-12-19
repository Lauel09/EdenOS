/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pkg_engine.m — macOS .pkg / .mpkg inspection & installation engine.
 *
 * Reuses EdenOS primitives:
 *   - /usr/bin/pkgutil --expand for XAR expansion + Scripts extraction
 *   - pkg_payload.c (sysroot libz.1.dylib / liblzma.5.dylib) for Payload CPIO extraction
 *   - /bin/sh + posix_spawn for preinstall/postinstall script execution
 *   - NSXMLParser + NSPropertyListSerialization for PackageInfo/Distribution/Receipts
 *   - LaunchServices (LSRegisterURL) for immediate .app bundle registration
 *
 * Honors EdenOS FREEDOM policy: zero Gatekeeper, notarization, quarantine,
 * or code-signing block dialogs.
 */

#import "pkg_engine.h"
#include "pkg_payload.h"

#import <CoreFoundation/CoreFoundation.h>
#import <CoreServices/CoreServices.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
extern OSStatus LSRegisterURL(CFURLRef inURL, Boolean inUpdate);

static int g_stage_seq = 0;

/* -------------------------------------------------------------------------- */
/* Model Implementations                                                      */
/* -------------------------------------------------------------------------- */

@implementation PkgComponent
- (void)dealloc {
    [_identifier release];
    [_version release];
    [_title release];
    [_installLocation release];
    [_expandedDir release];
    [_payloadPath release];
    [_scriptsDir release];
    [_bomPath release];
    [super dealloc];
}
@end

@implementation PkgPackage
- (instancetype)init {
    self = [super init];
    if (self) {
        _components = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)cleanupStaging {
    if (_stagingDir) {
        const char *p = [_stagingDir UTF8String];
        if (p && strncmp(p, "/tmp/Installer.stage.", 21) == 0) {
            pkg_remove_tree(p);
        }
        [_stagingDir release];
        _stagingDir = nil;
    }
}
- (void)dealloc {
    [self cleanupStaging];
    [_sourcePath release];
    [_title release];
    [_welcomeText release];
    [_components release];
    [super dealloc];
}
- (NSString *)primaryIdentifier {
    if ([_components count] > 0) {
        PkgComponent *c = [_components objectAtIndex:0];
        if (c->_identifier && [c->_identifier length] > 0) return c->_identifier;
    }
    return @"org.edenos.unknown";
}
- (NSString *)primaryVersion {
    if ([_components count] > 0) {
        PkgComponent *c = [_components objectAtIndex:0];
        if (c->_version && [c->_version length] > 0) return c->_version;
    }
    return @"1.0";
}
- (NSString *)primaryInstallLocation {
    if ([_components count] > 0) {
        PkgComponent *c = [_components objectAtIndex:0];
        if (c->_installLocation && [c->_installLocation length] > 0) return c->_installLocation;
    }
    return @"/";
}
@end

@implementation PkgVolumeInfo
- (void)dealloc {
    [_name release];
    [_mountPath release];
    [super dealloc];
}
@end

@implementation PkgInstallResult
- (instancetype)init {
    self = [super init];
    if (self) {
        _installedAppPaths = [[NSMutableArray alloc] init];
        _receiptPaths = [[NSMutableArray alloc] init];
        _lsRegisterStatuses = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)dealloc {
    [_errorMessage release];
    [_targetVolume release];
    [_primaryInstallPath release];
    [_installedAppPaths release];
    [_receiptPaths release];
    [_lsRegisterStatuses release];
    [super dealloc];
}
@end

/* -------------------------------------------------------------------------- */
/* Helpers                                                                    */
/* -------------------------------------------------------------------------- */

NSString *PkgFormatBytes(uint64_t bytes) {
    if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
        return [NSString stringWithFormat:@"%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0)];
    } else if (bytes >= 1024ULL * 1024ULL) {
        return [NSString stringWithFormat:@"%.1f MB", (double)bytes / (1024.0 * 1024.0)];
    } else if (bytes >= 1024ULL) {
        return [NSString stringWithFormat:@"%.1f KB", (double)bytes / 1024.0];
    }
    return [NSString stringWithFormat:@"%llu B", (unsigned long long)bytes];
}

static int run_tool_wait_env(const char *path, char *const argv[], char *const envp[]) {
    pid_t pid = 0;
    int rc = posix_spawn(&pid, path, NULL, NULL, argv, envp ? envp : environ);
    if (rc != 0) {
        return -rc;
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) continue;
        return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

static NSString *normalize_install_location(NSString *raw) {
    if (!raw || [raw length] == 0) return @"/";
    NSString *s = [raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([s length] == 0) return @"/";
    if (![s hasPrefix:@"/"]) {
        s = [@"/" stringByAppendingString:s];
    }
    while ([s length] > 1 && [s hasSuffix:@"/"]) {
        s = [s substringToIndex:[s length] - 1];
    }
    return s;
}

NSString *PkgResolveTargetDir(NSString *targetVolume, NSString *installLocation) {
    NSString *vol = normalize_install_location(targetVolume);
    NSString *loc = normalize_install_location(installLocation);
    if ([vol isEqualToString:@"/"]) {
        return loc;
    }
    if ([loc isEqualToString:@"/"]) {
        return vol;
    }
    return [vol stringByAppendingString:loc];
}

static NSString *strip_simple_html(NSString *html) {
    if (!html) return nil;
    NSMutableString *out = [NSMutableString stringWithCapacity:[html length]];
    BOOL inTag = NO;
    NSUInteger len = [html length];
    for (NSUInteger i = 0; i < len; i++) {
        unichar c = [html characterAtIndex:i];
        if (c == '<') {
            inTag = YES;
        } else if (c == '>') {
            inTag = NO;
        } else if (!inTag) {
            [out appendFormat:@"%C", c];
        }
    }
    return [out stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
}

static NSString *load_welcome_text(NSString *stagingDir, NSArray *preferredFiles) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSMutableArray *candidates = [NSMutableArray array];
    NSString *resDir = [stagingDir stringByAppendingPathComponent:@"Resources"];

    for (NSString *fname in preferredFiles) {
        if (!fname || [fname length] == 0) continue;
        [candidates addObject:[resDir stringByAppendingPathComponent:fname]];
        [candidates addObject:[[resDir stringByAppendingPathComponent:@"en.lproj"] stringByAppendingPathComponent:fname]];
        [candidates addObject:[[resDir stringByAppendingPathComponent:@"English.lproj"] stringByAppendingPathComponent:fname]];
        [candidates addObject:[stagingDir stringByAppendingPathComponent:fname]];
    }

    NSArray *defaults = @[@"Welcome.txt", @"Welcome.html", @"ReadMe.txt", @"ReadMe.html", @"welcome.txt", @"readme.txt"];
    for (NSString *fname in defaults) {
        [candidates addObject:[resDir stringByAppendingPathComponent:fname]];
        [candidates addObject:[[resDir stringByAppendingPathComponent:@"en.lproj"] stringByAppendingPathComponent:fname]];
    }

    for (NSString *p in candidates) {
        BOOL isDir = NO;
        if ([fm fileExistsAtPath:p isDirectory:&isDir] && !isDir) {
            NSData *d = [NSData dataWithContentsOfFile:p];
            if (!d || [d length] == 0) continue;
            NSString *s = [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease];
            if (!s) continue;
            NSString *ext = [[p pathExtension] lowercaseString];
            if ([ext isEqualToString:@"html"] || [ext isEqualToString:@"htm"]) {
                s = strip_simple_html(s);
            } else {
                s = [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            }
            if ([s length] > 0) return s;
        }
    }
    return nil;
}

/* -------------------------------------------------------------------------- */
/* XML Parsers (PackageInfo & Distribution) via Foundation NSXMLParser        */
/* -------------------------------------------------------------------------- */

@interface PackageInfoXMLDelegate : NSObject <NSXMLParserDelegate> {
@public
    NSString *_identifier;
    NSString *_version;
    NSString *_installLocation;
    NSString *_bundleName;
    uint64_t _installKBytes;
    uint64_t _numberOfFiles;
}
@end

@implementation PackageInfoXMLDelegate
- (void)dealloc {
    [_identifier release];
    [_version release];
    [_installLocation release];
    [_bundleName release];
    [super dealloc];
}
- (void)parser:(NSXMLParser *)parser didStartElement:(NSString *)elementName
  namespaceURI:(NSString *)namespaceURI qualifiedName:(NSString *)qName
    attributes:(NSDictionary *)attributeDict {
    (void)parser; (void)namespaceURI; (void)qName;
    if ([elementName isEqualToString:@"pkg-info"]) {
        NSString *ident = [attributeDict objectForKey:@"identifier"];
        NSString *ver = [attributeDict objectForKey:@"version"];
        NSString *loc = [attributeDict objectForKey:@"install-location"];
        if (ident) { [_identifier release]; _identifier = [ident copy]; }
        if (ver) { [_version release]; _version = [ver copy]; }
        if (loc) { [_installLocation release]; _installLocation = [loc copy]; }
    } else if ([elementName isEqualToString:@"payload"]) {
        NSString *kb = [attributeDict objectForKey:@"installKBytes"];
        NSString *nf = [attributeDict objectForKey:@"numberOfFiles"];
        if (kb) _installKBytes = (uint64_t)strtoull([kb UTF8String], NULL, 10);
        if (nf) _numberOfFiles = (uint64_t)strtoull([nf UTF8String], NULL, 10);
    } else if ([elementName isEqualToString:@"bundle"] && !_bundleName) {
        NSString *bpath = [attributeDict objectForKey:@"path"];
        if (bpath && [bpath length] > 0) {
            _bundleName = [[[bpath lastPathComponent] stringByDeletingPathExtension] copy];
        }
    }
}
- (void)parser:(NSXMLParser *)parser didEndElement:(NSString *)elementName
  namespaceURI:(NSString *)namespaceURI qualifiedName:(NSString *)qName {
    (void)parser; (void)elementName; (void)namespaceURI; (void)qName;
}
@end

@interface DistPkgRef : NSObject {
@public
    NSString *_identifier;
    NSString *_version;
    NSString *_relPath;
    uint64_t _installKBytes;
}
@end

@implementation DistPkgRef
- (void)dealloc {
    [_identifier release];
    [_version release];
    [_relPath release];
    [super dealloc];
}
@end

@interface DistributionXMLDelegate : NSObject <NSXMLParserDelegate> {
@public
    NSString *_title;
    NSMutableArray *_welcomeFiles;
    NSMutableArray *_pkgRefOrder;
    NSMutableDictionary *_pkgRefsById;
    NSString *_currentElement;
    NSString *_currentPkgRefId;
    NSMutableString *_currentText;
}
@end

@implementation DistributionXMLDelegate
- (instancetype)init {
    self = [super init];
    if (self) {
        _welcomeFiles = [[NSMutableArray alloc] init];
        _pkgRefOrder = [[NSMutableArray alloc] init];
        _pkgRefsById = [[NSMutableDictionary alloc] init];
        _currentText = [[NSMutableString alloc] init];
    }
    return self;
}
- (void)dealloc {
    [_title release];
    [_welcomeFiles release];
    [_pkgRefOrder release];
    [_pkgRefsById release];
    [_currentElement release];
    [_currentPkgRefId release];
    [_currentText release];
    [super dealloc];
}
- (void)parser:(NSXMLParser *)parser didStartElement:(NSString *)elementName
  namespaceURI:(NSString *)namespaceURI qualifiedName:(NSString *)qName
    attributes:(NSDictionary *)attributeDict {
    (void)parser; (void)namespaceURI; (void)qName;
    [_currentElement release];
    _currentElement = [elementName copy];
    [_currentText setString:@""];

    if ([elementName isEqualToString:@"welcome"] || [elementName isEqualToString:@"readme"]) {
        NSString *f = [attributeDict objectForKey:@"file"];
        if (f && [f length] > 0) [_welcomeFiles addObject:f];
    } else if ([elementName isEqualToString:@"pkg-ref"]) {
        NSString *ident = [attributeDict objectForKey:@"id"];
        if (ident && [ident length] > 0) {
            [_currentPkgRefId release];
            _currentPkgRefId = [ident copy];
            DistPkgRef *ref = [_pkgRefsById objectForKey:ident];
            if (!ref) {
                ref = [[[DistPkgRef alloc] init] autorelease];
                ref->_identifier = [ident copy];
                [_pkgRefsById setObject:ref forKey:ident];
                [_pkgRefOrder addObject:ident];
            }
            NSString *ver = [attributeDict objectForKey:@"version"];
            if (ver && [ver length] > 0) {
                [ref->_version release];
                ref->_version = [ver copy];
            }
            NSString *kb = [attributeDict objectForKey:@"installKBytes"];
            if (kb && [kb length] > 0) {
                ref->_installKBytes = (uint64_t)strtoull([kb UTF8String], NULL, 10);
            }
        }
    }
}
- (void)parser:(NSXMLParser *)parser foundCharacters:(NSString *)string {
    (void)parser;
    if (string) [_currentText appendString:string];
}
- (void)parser:(NSXMLParser *)parser didEndElement:(NSString *)elementName
  namespaceURI:(NSString *)namespaceURI qualifiedName:(NSString *)qName {
    (void)parser; (void)namespaceURI; (void)qName;
    NSString *trimmed = [_currentText stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([elementName isEqualToString:@"title"] && [trimmed length] > 0) {
        [_title release];
        _title = [trimmed copy];
    } else if ([elementName isEqualToString:@"pkg-ref"] && _currentPkgRefId && [trimmed length] > 0) {
        DistPkgRef *ref = [_pkgRefsById objectForKey:_currentPkgRefId];
        if (ref) {
            NSString *rel = trimmed;
            if ([rel hasPrefix:@"#"]) rel = [rel substringFromIndex:1];
            rel = [rel stringByReplacingOccurrencesOfString:@"%20" withString:@" "];
            if ([rel length] > 0) {
                [ref->_relPath release];
                ref->_relPath = [rel copy];
            }
        }
        [_currentPkgRefId release];
        _currentPkgRefId = nil;
    }
    [_currentElement release];
    _currentElement = nil;
    [_currentText setString:@""];
}
@end

static PkgComponent *parse_component_dir(NSString *compDir,
                                         NSString *fallbackId,
                                         NSString *fallbackVer,
                                         uint64_t fallbackKB) {
    NSFileManager *fm = [NSFileManager defaultManager];
    PkgComponent *comp = [[[PkgComponent alloc] init] autorelease];
    comp->_expandedDir = [compDir copy];

    NSString *pkgInfoPath = [compDir stringByAppendingPathComponent:@"PackageInfo"];
    NSData *piData = [NSData dataWithContentsOfFile:pkgInfoPath];
    PackageInfoXMLDelegate *piDel = [[[PackageInfoXMLDelegate alloc] init] autorelease];
    if (piData && [piData length] > 0) {
        @try {
            NSXMLParser *parser = [[[NSXMLParser alloc] initWithData:piData] autorelease];
            [parser setDelegate:piDel];
            [parser parse];
        } @catch (NSException *ex) {
            (void)ex;
        }
    }

    NSString *ident = piDel->_identifier ?: fallbackId;
    if (!ident || [ident length] == 0) {
        ident = [[compDir lastPathComponent] stringByDeletingPathExtension];
    }
    comp->_identifier = [ident copy];
    comp->_version = [(piDel->_version ?: (fallbackVer ?: @"1.0")) copy];
    comp->_installLocation = [normalize_install_location(piDel->_installLocation ?: @"/") copy];
    comp->_installKBytes = piDel->_installKBytes ? piDel->_installKBytes : fallbackKB;
    comp->_numberOfFiles = piDel->_numberOfFiles;

    if (piDel->_bundleName && [piDel->_bundleName length] > 0) {
        comp->_title = [piDel->_bundleName copy];
    } else {
        NSString *lastSeg = [[comp->_identifier componentsSeparatedByString:@"."] lastObject];
        comp->_title = [(lastSeg && [lastSeg length] > 0 ? lastSeg : comp->_identifier) copy];
    }

    NSString *payloadPath = [compDir stringByAppendingPathComponent:@"Payload"];
    if ([fm fileExistsAtPath:payloadPath]) {
        comp->_payloadPath = [payloadPath copy];
        if (comp->_installKBytes == 0) {
            struct stat st;
            if (stat([payloadPath UTF8String], &st) == 0 && st.st_size > 0) {
                comp->_installKBytes = ((uint64_t)st.st_size + 1023ULL) / 1024ULL;
            }
        }
    }

    NSString *scriptsDir = [compDir stringByAppendingPathComponent:@"Scripts"];
    BOOL isDir = NO;
    if ([fm fileExistsAtPath:scriptsDir isDirectory:&isDir] && isDir) {
        comp->_scriptsDir = [scriptsDir copy];
    }

    NSString *bomPath = [compDir stringByAppendingPathComponent:@"Bom"];
    if ([fm fileExistsAtPath:bomPath isDirectory:&isDir] && !isDir) {
        comp->_bomPath = [bomPath copy];
    }

    return comp;
}

/* -------------------------------------------------------------------------- */
/* Public API: Inspect Package                                                */
/* -------------------------------------------------------------------------- */

PkgPackage *PkgInspectPackage(NSString *pkgPath, NSString **outError) {
    if (!pkgPath || [pkgPath length] == 0) {
        if (outError) *outError = @"No package path provided";
        return nil;
    }

    const char *cpath = [pkgPath UTF8String];
    if (access(cpath, R_OK) != 0) {
        if (outError) *outError = [NSString stringWithFormat:@"Cannot read package: %@", pkgPath];
        return nil;
    }

    char stage_dir[512];
    snprintf(stage_dir, sizeof(stage_dir), "/tmp/Installer.stage.%d.%d", (int)getpid(), ++g_stage_seq);
    pkg_remove_tree(stage_dir);

    /* Expand flat .pkg using EdenOS /usr/bin/pkgutil --expand */
    const char *pkgutil = "/usr/bin/pkgutil";
    if (access(pkgutil, X_OK) != 0) {
        if (outError) *outError = @"Missing /usr/bin/pkgutil in system";
        return nil;
    }

    char *argv[] = { (char *)pkgutil, (char *)"--expand", (char *)cpath, stage_dir, NULL };
    int rc = run_tool_wait_env(pkgutil, argv, NULL);
    if (rc != 0) {
        pkg_remove_tree(stage_dir);
        if (outError) *outError = [NSString stringWithFormat:@"pkgutil --expand failed (rc=%d) for %@", rc, pkgPath];
        return nil;
    }

    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *stageStr = [NSString stringWithUTF8String:stage_dir];
    PkgPackage *pkg = [[[PkgPackage alloc] init] autorelease];
    pkg->_sourcePath = [pkgPath copy];
    pkg->_stagingDir = [stageStr copy];

    NSString *distPath = [stageStr stringByAppendingPathComponent:@"Distribution"];
    NSArray *welcomeCandidates = nil;

    if ([fm fileExistsAtPath:distPath]) {
        pkg->_isDistribution = YES;
        NSData *distData = [NSData dataWithContentsOfFile:distPath];
        DistributionXMLDelegate *distDel = [[[DistributionXMLDelegate alloc] init] autorelease];
        if (distData && [distData length] > 0) {
            @try {
                NSXMLParser *parser = [[[NSXMLParser alloc] initWithData:distData] autorelease];
                [parser setDelegate:distDel];
                [parser parse];
            } @catch (NSException *ex) {
                (void)ex;
            }
        }
        welcomeCandidates = distDel->_welcomeFiles;
        if (distDel->_title && [distDel->_title length] > 0) {
            pkg->_title = [distDel->_title copy];
        }

        NSMutableSet *seenDirs = [NSMutableSet set];
        for (NSString *ident in distDel->_pkgRefOrder) {
            DistPkgRef *ref = [distDel->_pkgRefsById objectForKey:ident];
            if (!ref || !ref->_relPath || [ref->_relPath length] == 0) continue;
            NSString *subDir = [stageStr stringByAppendingPathComponent:ref->_relPath];
            BOOL isDir = NO;
            if ([fm fileExistsAtPath:subDir isDirectory:&isDir] && isDir && ![seenDirs containsObject:subDir]) {
                [seenDirs addObject:subDir];
                PkgComponent *comp = parse_component_dir(subDir, ref->_identifier, ref->_version, ref->_installKBytes);
                [pkg->_components addObject:comp];
            }
        }

        /* Fallback: pick up any unreferenced *.pkg component dirs inside staging */
        if ([pkg->_components count] == 0) {
            NSArray *entries = [[fm contentsOfDirectoryAtPath:stageStr error:nil]
                                sortedArrayUsingSelector:@selector(compare:)];
            for (NSString *entry in entries) {
                if ([[entry pathExtension] caseInsensitiveCompare:@"pkg"] != NSOrderedSame) continue;
                NSString *subDir = [stageStr stringByAppendingPathComponent:entry];
                BOOL isDir = NO;
                if ([fm fileExistsAtPath:subDir isDirectory:&isDir] && isDir && ![seenDirs containsObject:subDir]) {
                    [seenDirs addObject:subDir];
                    PkgComponent *comp = parse_component_dir(subDir, nil, nil, 0);
                    [pkg->_components addObject:comp];
                }
            }
        }
    } else {
        pkg->_isDistribution = NO;
        PkgComponent *comp = parse_component_dir(stageStr, nil, nil, 0);
        [pkg->_components addObject:comp];
    }

    if ([pkg->_components count] == 0) {
        if (outError) *outError = [NSString stringWithFormat:@"No installable components found in %@", pkgPath];
        [pkg cleanupStaging];
        return nil;
    }

    uint64_t totalKB = 0;
    for (PkgComponent *c in pkg->_components) {
        totalKB += c->_installKBytes;
    }
    pkg->_totalInstallKBytes = totalKB;

    if (!pkg->_title || [pkg->_title length] == 0) {
        PkgComponent *first = [pkg->_components objectAtIndex:0];
        if ([pkg->_components count] == 1 && first->_title && [first->_title length] > 0) {
            pkg->_title = [first->_title copy];
        } else {
            pkg->_title = [[[pkgPath lastPathComponent] stringByDeletingPathExtension] copy];
        }
    }

    NSString *welcome = load_welcome_text(stageStr, welcomeCandidates);
    if (!welcome) {
        welcome = [NSString stringWithFormat:
                   @"You will be guided through the steps necessary to install %@.\n\n"
                   @"Package: %@ (v%@)\n"
                   @"Estimated space required: %@",
                   pkg->_title,
                   [pkg primaryIdentifier],
                   [pkg primaryVersion],
                   PkgFormatBytes(pkg->_totalInstallKBytes * 1024ULL)];
    }
    pkg->_welcomeText = [welcome copy];
    return pkg;
}

/* -------------------------------------------------------------------------- */
/* Public API: Enumerate Mounted Volumes                                      */
/* -------------------------------------------------------------------------- */

NSArray *PkgEnumerateVolumes(void) {
    NSMutableArray *vols = [NSMutableArray array];
    unsigned long rootFsid = 0;
    BOOL haveRootFsid = NO;

    struct statvfs rsv;
    if (statvfs("/", &rsv) == 0) {
        PkgVolumeInfo *rootVol = [[[PkgVolumeInfo alloc] init] autorelease];
        rootVol->_name = [@"EdenOS" copy];
        rootVol->_mountPath = [@"/" copy];
        rootVol->_freeBytes = (uint64_t)rsv.f_bavail * (uint64_t)rsv.f_frsize;
        rootVol->_totalBytes = (uint64_t)rsv.f_blocks * (uint64_t)rsv.f_frsize;
        [vols addObject:rootVol];
        rootFsid = rsv.f_fsid;
        haveRootFsid = YES;
    }

    DIR *d = opendir("/Volumes");
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            char full[4096];
            snprintf(full, sizeof(full), "/Volumes/%s", ent->d_name);
            struct stat st;
            if (lstat(full, &st) != 0) continue;
            if (S_ISLNK(st.st_mode)) continue;
            if (!S_ISDIR(st.st_mode)) continue;

            struct statvfs sv;
            if (statvfs(full, &sv) != 0) continue;
            if (haveRootFsid && sv.f_fsid == rootFsid) continue;

            PkgVolumeInfo *v = [[[PkgVolumeInfo alloc] init] autorelease];
            v->_name = [[NSString stringWithUTF8String:ent->d_name] copy];
            v->_mountPath = [[NSString stringWithUTF8String:full] copy];
            v->_freeBytes = (uint64_t)sv.f_bavail * (uint64_t)sv.f_frsize;
            v->_totalBytes = (uint64_t)sv.f_blocks * (uint64_t)sv.f_frsize;
            [vols addObject:v];
        }
        closedir(d);
    }

    return vols;
}

/* -------------------------------------------------------------------------- */
/* Script Runner & Receipt Writer                                             */
/* -------------------------------------------------------------------------- */

static int run_pkg_script(const char *script_path,
                          const char *script_name,
                          const char *pkg_path,
                          const char *target_dir,
                          const char *target_vol,
                          const char *temp_dir,
                          BOOL is_cli) {
    if (!script_path || access(script_path, F_OK) != 0) {
        return 0; /* No script present */
    }
    chmod(script_path, 0755);

    /* Build environment preserving parent environ + standard Apple Installer vars */
    NSMutableArray *envList = [NSMutableArray array];
    if (environ) {
        for (char **ep = environ; *ep; ep++) {
            NSString *entry = [NSString stringWithUTF8String:*ep];
            if (!entry) continue;
            if ([entry hasPrefix:@"PACKAGE_PATH="] ||
                [entry hasPrefix:@"INSTALLER_TEMP="] ||
                [entry hasPrefix:@"DSTROOT="] ||
                [entry hasPrefix:@"DSTVOLUME="] ||
                [entry hasPrefix:@"SCRIPT_NAME="] ||
                [entry hasPrefix:@"COMMAND_LINE_INSTALL="]) {
                continue;
            }
            [envList addObject:entry];
        }
    }
    [envList addObject:[NSString stringWithFormat:@"PACKAGE_PATH=%s", pkg_path]];
    [envList addObject:[NSString stringWithFormat:@"INSTALLER_TEMP=%s", temp_dir]];
    [envList addObject:[NSString stringWithFormat:@"DSTROOT=%s", target_dir]];
    [envList addObject:[NSString stringWithFormat:@"DSTVOLUME=%s", target_vol]];
    [envList addObject:[NSString stringWithFormat:@"SCRIPT_NAME=%s", script_name]];
    if (is_cli) {
        [envList addObject:@"COMMAND_LINE_INSTALL=1"];
    }

    NSUInteger envCount = [envList count];
    char **envp = (char **)calloc(envCount + 1, sizeof(char *));
    for (NSUInteger i = 0; i < envCount; i++) {
        envp[i] = (char *)[[envList objectAtIndex:i] UTF8String];
    }

    /* Check for #! shebang; if absent or ENOEXEC, execute via /bin/sh */
    BOOL hasShebang = NO;
    int fd = open(script_path, O_RDONLY);
    if (fd >= 0) {
        char magic[2] = {0, 0};
        if (read(fd, magic, 2) == 2 && magic[0] == '#' && magic[1] == '!') {
            hasShebang = YES;
        }
        close(fd);
    }

    int rc = 0;
    if (hasShebang) {
        char *argv[] = {
            (char *)script_path,
            (char *)pkg_path,
            (char *)target_dir,
            (char *)target_vol,
            (char *)"/",
            NULL
        };
        rc = run_tool_wait_env(script_path, argv, envp);
        if (rc == -ENOEXEC || rc == -ENOENT) {
            char *sh_argv[] = {
                (char *)"/bin/sh",
                (char *)script_path,
                (char *)pkg_path,
                (char *)target_dir,
                (char *)target_vol,
                (char *)"/",
                NULL
            };
            rc = run_tool_wait_env("/bin/sh", sh_argv, envp);
        }
    } else {
        char *sh_argv[] = {
            (char *)"/bin/sh",
            (char *)script_path,
            (char *)pkg_path,
            (char *)target_dir,
            (char *)target_vol,
            (char *)"/",
            NULL
        };
        rc = run_tool_wait_env("/bin/sh", sh_argv, envp);
    }

    free(envp);
    return rc;
}

static NSString *write_package_receipt(PkgComponent *comp,
                                       NSString *pkgSourcePath,
                                       NSString *targetVolume,
                                       NSUInteger installedFiles) {
    NSString *receiptsDir = PkgResolveTargetDir(targetVolume, @"/var/db/receipts");
    if (pkg_mkdir_p([receiptsDir UTF8String], 0755) != 0) {
        return nil;
    }

    NSString *prefix = comp->_installLocation ?: @"/";
    if ([prefix hasPrefix:@"/"]) {
        prefix = [prefix substringFromIndex:1];
    }

    NSDictionary *plistDict = [NSDictionary dictionaryWithObjectsAndKeys:
        comp->_identifier ?: @"org.edenos.unknown", @"PackageIdentifier",
        comp->_version ?: @"1.0", @"PackageVersion",
        prefix, @"InstallPrefixPath",
        @"Installer", @"InstallProcessName",
        [NSDate date], @"InstallDate",
        [pkgSourcePath lastPathComponent] ?: @"package.pkg", @"PackageFileName",
        [NSNumber numberWithUnsignedLongLong:comp->_installKBytes], @"InstallSizeKB",
        [NSNumber numberWithUnsignedInteger:installedFiles], @"InstalledFilesCount",
        nil];

    NSString *plistPath = [receiptsDir stringByAppendingPathComponent:
                           [NSString stringWithFormat:@"%@.plist", comp->_identifier]];
    NSError *serErr = nil;
    NSData *xmlData = [NSPropertyListSerialization dataWithPropertyList:plistDict
                                                                 format:NSPropertyListXMLFormat_v1_0
                                                                options:0
                                                                  error:&serErr];
    if (!xmlData || ![xmlData writeToFile:plistPath atomically:YES]) {
        return nil;
    }
    chmod([plistPath UTF8String], 0644);

    if (comp->_bomPath && access([comp->_bomPath UTF8String], R_OK) == 0) {
        NSString *bomDst = [receiptsDir stringByAppendingPathComponent:
                            [NSString stringWithFormat:@"%@.bom", comp->_identifier]];
        NSData *bomData = [NSData dataWithContentsOfFile:comp->_bomPath];
        if (bomData) {
            [bomData writeToFile:bomDst atomically:YES];
            chmod([bomDst UTF8String], 0644);
        }
    }

    return plistPath;
}

/* -------------------------------------------------------------------------- */
/* Public API: Perform Installation                                           */
/* -------------------------------------------------------------------------- */

typedef struct {
    double base_pct;
    double span_pct;
    PkgProgressBlock progress_block;
    NSMutableArray *apps_found;
    NSString *comp_title;
} copy_bridge_t;

static void bridge_progress(uint64_t done, uint64_t total, void *ctx) {
    copy_bridge_t *b = (copy_bridge_t *)ctx;
    if (!b || !b->progress_block) return;
    double frac = (total > 0) ? ((double)done / (double)total) : 1.0;
    if (frac > 1.0) frac = 1.0;
    double pct = b->base_pct + frac * b->span_pct;
    NSString *msg = [NSString stringWithFormat:@"Installing %@ (%d%%)...", b->comp_title, (int)(frac * 100.0)];
    b->progress_block(pct, msg);
}

static void bridge_app_found(const char *installed_app_path, void *ctx) {
    copy_bridge_t *b = (copy_bridge_t *)ctx;
    if (!b || !b->apps_found || !installed_app_path) return;
    NSString *p = [NSString stringWithUTF8String:installed_app_path];
    if (p && ![b->apps_found containsObject:p]) {
        [b->apps_found addObject:p];
    }
}

PkgInstallResult *PkgPerformInstall(PkgPackage *pkg,
                                    NSString *targetVolume,
                                    BOOL isCommandLine,
                                    PkgProgressBlock progressBlock) {
    PkgInstallResult *res = [[[PkgInstallResult alloc] init] autorelease];
    NSString *vol = normalize_install_location(targetVolume ?: @"/");
    res->_targetVolume = [vol copy];
    res->_primaryInstallPath = [PkgResolveTargetDir(vol, [pkg primaryInstallLocation]) copy];

    if (!pkg || !pkg->_stagingDir || [pkg->_components count] == 0) {
        res->_success = NO;
        res->_errorMessage = [@"Invalid or unexpanded package" copy];
        return res;
    }

    NSUInteger totalComps = [pkg->_components count];
    double perCompSpan = 90.0 / (double)totalComps;
    if (progressBlock) progressBlock(2.0, @"Preparing installation...");

    for (NSUInteger idx = 0; idx < totalComps; idx++) {
        PkgComponent *comp = [pkg->_components objectAtIndex:idx];
        double compBase = 5.0 + perCompSpan * (double)idx;
        NSString *targetDir = PkgResolveTargetDir(vol, comp->_installLocation);
        if (pkg_mkdir_p([targetDir UTF8String], 0755) != 0) {
            res->_success = NO;
            res->_errorMessage = [[NSString stringWithFormat:@"Cannot create destination directory %@", targetDir] copy];
            return res;
        }

        /* 1. Preinstall script */
        if (comp->_scriptsDir) {
            NSString *prePath = [comp->_scriptsDir stringByAppendingPathComponent:@"preinstall"];
            if (access([prePath UTF8String], F_OK) == 0) {
                if (progressBlock) {
                    progressBlock(compBase + perCompSpan * 0.05,
                                  [NSString stringWithFormat:@"Running preinstall script for %@...", comp->_title]);
                }
                int prc = run_pkg_script([prePath UTF8String], "preinstall",
                                         [pkg->_sourcePath UTF8String],
                                         [targetDir UTF8String],
                                         [vol UTF8String],
                                         [pkg->_stagingDir UTF8String],
                                         isCommandLine);
                if (prc != 0) {
                    res->_success = NO;
                    res->_errorMessage = [[NSString stringWithFormat:@"preinstall script failed for %@ (rc=%d)",
                                           comp->_identifier, prc] copy];
                    return res;
                }
            }
        }

        /* 2. Extract Payload & Atomically Install */
        size_t compFiles = 0;
        if (comp->_payloadPath && access([comp->_payloadPath UTF8String], R_OK) == 0) {
            if (progressBlock) {
                progressBlock(compBase + perCompSpan * 0.15,
                              [NSString stringWithFormat:@"Extracting %@...", comp->_title]);
            }
            NSString *extractDir = [pkg->_stagingDir stringByAppendingPathComponent:
                                    [NSString stringWithFormat:@"payload_%lu", (unsigned long)idx]];
            pkg_remove_tree([extractDir UTF8String]);

            char err[512] = {0};
            size_t cpioEntries = 0;
            if (pkg_extract_payload([comp->_payloadPath UTF8String],
                                    [extractDir UTF8String],
                                    &cpioEntries, err, sizeof(err)) != 0) {
                res->_success = NO;
                res->_errorMessage = [[NSString stringWithFormat:@"Payload extraction failed for %@: %s",
                                       comp->_identifier, err[0] ? err : "unknown error"] copy];
                return res;
            }

            copy_bridge_t bridge;
            bridge.base_pct = compBase + perCompSpan * 0.25;
            bridge.span_pct = perCompSpan * 0.55;
            bridge.progress_block = progressBlock;
            bridge.apps_found = res->_installedAppPaths;
            bridge.comp_title = comp->_title ?: comp->_identifier;

            if (pkg_atomic_install_tree([extractDir UTF8String],
                                        [targetDir UTF8String],
                                        &compFiles,
                                        bridge_progress,
                                        bridge_app_found,
                                        &bridge,
                                        err, sizeof(err)) != 0) {
                res->_success = NO;
                res->_errorMessage = [[NSString stringWithFormat:@"Installation failed for %@: %s",
                                       comp->_identifier, err[0] ? err : "unknown error"] copy];
                return res;
            }
            res->_installedFileCount += compFiles;
            pkg_remove_tree([extractDir UTF8String]);
        }

        /* 3. Postinstall script */
        if (comp->_scriptsDir) {
            NSString *postPath = [comp->_scriptsDir stringByAppendingPathComponent:@"postinstall"];
            if (access([postPath UTF8String], F_OK) == 0) {
                if (progressBlock) {
                    progressBlock(compBase + perCompSpan * 0.85,
                                  [NSString stringWithFormat:@"Running postinstall script for %@...", comp->_title]);
                }
                int prc = run_pkg_script([postPath UTF8String], "postinstall",
                                         [pkg->_sourcePath UTF8String],
                                         [targetDir UTF8String],
                                         [vol UTF8String],
                                         [pkg->_stagingDir UTF8String],
                                         isCommandLine);
                if (prc != 0) {
                    res->_success = NO;
                    res->_errorMessage = [[NSString stringWithFormat:@"postinstall script failed for %@ (rc=%d)",
                                           comp->_identifier, prc] copy];
                    return res;
                }
            }
        }

        /* 4. Record standard macOS package receipt under /var/db/receipts/ */
        if (progressBlock) {
            progressBlock(compBase + perCompSpan * 0.92,
                          [NSString stringWithFormat:@"Writing receipt for %@...", comp->_identifier]);
        }
        NSString *receiptPath = write_package_receipt(comp, pkg->_sourcePath, vol, compFiles);
        if (receiptPath) {
            [res->_receiptPaths addObject:receiptPath];
        } else {
            res->_success = NO;
            res->_errorMessage = [[NSString stringWithFormat:@"Failed writing package receipt for %@", comp->_identifier] copy];
            return res;
        }
    }

    /* 5. Register all installed .app bundles with LaunchServices */
    if ([res->_installedAppPaths count] > 0) {
        if (progressBlock) progressBlock(97.0, @"Registering applications with LaunchServices...");
        for (NSString *appPath in res->_installedAppPaths) {
            const char *ap = [appPath UTF8String];
            OSStatus lsRc = -1;
            if (ap) {
                CFURLRef appURL = CFURLCreateFromFileSystemRepresentation(
                    kCFAllocatorDefault, (const UInt8 *)ap, (CFIndex)strlen(ap), true);
                if (appURL) {
                    lsRc = LSRegisterURL(appURL, true);
                    CFRelease(appURL);
                }
            }
            [res->_lsRegisterStatuses addObject:[NSNumber numberWithInt:(int)lsRc]];
        }
    }

    if (progressBlock) progressBlock(100.0, @"The installation was successful.");
    res->_success = YES;
    return res;
}
