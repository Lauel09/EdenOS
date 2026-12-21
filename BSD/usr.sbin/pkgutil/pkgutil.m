/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pkgutil -- Apple-parity /usr/sbin/pkgutil CLI over PackageKit.framework,
 * libxar.1.dylib, and libbom.dylib.
 *
 * Also staged with symlink /usr/bin/pkgutil -> ../sbin/pkgutil.
 */

#import <Foundation/Foundation.h>
#import <PackageKit/PackageKit.h>

#include <bom/bom.h>
#include <bom/bom_paths.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void usage(void) {
    fprintf(stderr,
        "Usage: pkgutil [options] [commands]\n"
        "  --volume <path>           Perform operations on target volume (default /)\n"
        "  --pkgs[=<regex>]          List all installed package IDs (optionally matching regex)\n"
        "  --pkgs-plist              List installed package IDs as XML plist\n"
        "  --files <id>              List files installed by package ID\n"
        "  --only-files              Restrict --files to non-directories\n"
        "  --only-dirs               Restrict --files to directories\n"
        "  --pkg-info <id>           Print receipt metadata for package ID\n"
        "  --pkg-info-plist <id>     Print receipt metadata as XML plist\n"
        "  --file-info <path>        Print receipt(s) owning path\n"
        "  --file-info-plist <path>  Print receipt(s) owning path as XML plist\n"
        "  --expand <pkg> <dir>      Expand flat .pkg archive into dir\n"
        "  --expand-full <pkg> <dir> Expand flat .pkg archive AND its Payload(s) into dir\n"
        "  --flatten <dir> <pkg>     Flatten expanded dir into flat .pkg archive\n"
        "  --forget <id>             Remove receipt for package ID (leaves files intact)\n"
        "  --uninstall <id>          Safely uninstall uniquely-owned files and forget receipt\n"
        "  --check-signature <pkg>   Inspect CMS/X.509 signature and certificate chain\n"
        "  --payload-files <pkg>     List files in Payload(s) of a flat .pkg\n"
        "  --bom <pkg>               Extract Bom from a flat .pkg to temp file and print path\n");
}

static void emit_plist(id obj) {
    NSData *d = [NSPropertyListSerialization dataWithPropertyList:obj
                                                           format:NSPropertyListXMLFormat_v1_0
                                                          options:0
                                                            error:nil];
    if (d) {
        fwrite(d.bytes, 1, d.length, stdout);
        fflush(stdout);
    }
}

static int expand_payloads_in_dir(NSString *dirPath, NSError **error) {
    DIR *dp = opendir(dirPath.fileSystemRepresentation);
    if (!dp) return 0;
    struct dirent *de;
    int rc = 0;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        NSString *name = [NSString stringWithUTF8String:de->d_name];
        if (!name) continue;
        NSString *full = [dirPath stringByAppendingPathComponent:name];
        struct stat st;
        if (lstat(full.fileSystemRepresentation, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (expand_payloads_in_dir(full, error) != 0) {
                rc = -1;
                break;
            }
        } else if ([name isEqualToString:@"Payload"]) {
            NSString *tmpPayload = [dirPath stringByAppendingPathComponent:@".Payload.raw"];
            if (rename(full.fileSystemRepresentation, tmpPayload.fileSystemRepresentation) != 0) {
                rc = -1;
                break;
            }
            if (![PKPayloadStreamer extractPayloadAtPath:tmpPayload toDirectory:full error:error]) {
                unlink(tmpPayload.fileSystemRepresentation);
                rc = -1;
                break;
            }
            unlink(tmpPayload.fileSystemRepresentation);
        }
    }
    closedir(dp);
    return rc;
}

static NSString *strip_leading_slashes(NSString *p) {
    NSString *s = p ?: @"";
    while ([s hasPrefix:@"/"]) s = [s substringFromIndex:1];
    while ([s hasSuffix:@"/"]) s = [s substringToIndex:s.length - 1];
    return s;
}

int main(int argc, char *argv[]) {
    @autoreleasepool {
        NSString *volume = @"/";
        BOOL onlyFiles = NO;
        BOOL onlyDirs = NO;

        enum {
            CMD_NONE = 0,
            CMD_PKGS,
            CMD_PKGS_PLIST,
            CMD_FILES,
            CMD_PKG_INFO,
            CMD_PKG_INFO_PLIST,
            CMD_FILE_INFO,
            CMD_FILE_INFO_PLIST,
            CMD_EXPAND,
            CMD_EXPAND_FULL,
            CMD_FLATTEN,
            CMD_FORGET,
            CMD_UNINSTALL,
            CMD_CHECK_SIG,
            CMD_PAYLOAD_FILES,
            CMD_BOM,
        } cmd = CMD_NONE;

        NSString *regexStr = nil;
        NSString *arg1 = nil;
        NSString *arg2 = nil;

        for (int i = 1; i < argc; i++) {
            const char *a = argv[i];
            if (strcmp(a, "--volume") == 0 && i + 1 < argc) {
                volume = [NSString stringWithUTF8String:argv[++i]];
            } else if (strncmp(a, "--volume=", 9) == 0) {
                volume = [NSString stringWithUTF8String:a + 9];
            } else if (strcmp(a, "--only-files") == 0) {
                onlyFiles = YES;
            } else if (strcmp(a, "--only-dirs") == 0) {
                onlyDirs = YES;
            } else if (strcmp(a, "--pkgs") == 0 || strcmp(a, "--packages") == 0) {
                cmd = CMD_PKGS;
            } else if (strncmp(a, "--pkgs=", 7) == 0) {
                cmd = CMD_PKGS;
                regexStr = [NSString stringWithUTF8String:a + 7];
            } else if (strcmp(a, "--pkgs-plist") == 0) {
                cmd = CMD_PKGS_PLIST;
            } else if (strcmp(a, "--files") == 0 && i + 1 < argc) {
                cmd = CMD_FILES;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--pkg-info") == 0 && i + 1 < argc) {
                cmd = CMD_PKG_INFO;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--pkg-info-plist") == 0 && i + 1 < argc) {
                cmd = CMD_PKG_INFO_PLIST;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--file-info") == 0 && i + 1 < argc) {
                cmd = CMD_FILE_INFO;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--file-info-plist") == 0 && i + 1 < argc) {
                cmd = CMD_FILE_INFO_PLIST;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--expand") == 0 && i + 2 < argc) {
                cmd = CMD_EXPAND;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
                arg2 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--expand-full") == 0 && i + 2 < argc) {
                cmd = CMD_EXPAND_FULL;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
                arg2 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--flatten") == 0 && i + 2 < argc) {
                cmd = CMD_FLATTEN;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
                arg2 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--forget") == 0 && i + 1 < argc) {
                cmd = CMD_FORGET;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--uninstall") == 0 && i + 1 < argc) {
                cmd = CMD_UNINSTALL;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--check-signature") == 0 && i + 1 < argc) {
                cmd = CMD_CHECK_SIG;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--payload-files") == 0 && i + 1 < argc) {
                cmd = CMD_PAYLOAD_FILES;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--bom") == 0 && i + 1 < argc) {
                cmd = CMD_BOM;
                arg1 = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
                usage();
                return 0;
            } else {
                fprintf(stderr, "pkgutil: unknown or incomplete option: %s\n", a);
                usage();
                return 1;
            }
        }

        if (cmd == CMD_NONE) {
            usage();
            return 1;
        }

        NSError *err = nil;

        switch (cmd) {
        case CMD_PKGS:
        case CMD_PKGS_PLIST: {
            NSArray *all = [PKReceipt allReceiptsOnVolume:volume];
            NSMutableArray *matched = [NSMutableArray array];
            regex_t re;
            BOOL hasRegex = NO;
            if (regexStr.length > 0) {
                if (regcomp(&re, regexStr.UTF8String, REG_EXTENDED | REG_NOSUB) != 0) {
                    fprintf(stderr, "pkgutil: invalid regex: %s\n", regexStr.UTF8String);
                    return 1;
                }
                hasRegex = YES;
            }
            for (PKReceipt *r in all) {
                if (!hasRegex || regexec(&re, r.packageIdentifier.UTF8String, 0, NULL, 0) == 0) {
                    [matched addObject:r.packageIdentifier];
                }
            }
            if (hasRegex) regfree(&re);
            if (cmd == CMD_PKGS_PLIST) {
                emit_plist(matched);
            } else {
                for (NSString *pid in matched) {
                    printf("%s\n", pid.UTF8String);
                }
            }
            return 0;
        }

        case CMD_FILES: {
            PKReceipt *r = [PKReceipt receiptWithIdentifier:arg1 onVolume:volume];
            if (!r) {
                fprintf(stderr, "No receipt for '%s' found at '%s'.\n", arg1.UTF8String, volume.UTF8String);
                return 1;
            }
            NSArray *paths = [r bomPathsOnlyFiles:onlyFiles onlyDirs:onlyDirs error:&err];
            if (!paths) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "failed to read BOM");
                return 1;
            }
            for (NSString *p in paths) {
                printf("%s\n", p.UTF8String);
            }
            return 0;
        }

        case CMD_PKG_INFO:
        case CMD_PKG_INFO_PLIST: {
            PKReceipt *r = [PKReceipt receiptWithIdentifier:arg1 onVolume:volume];
            if (!r) {
                fprintf(stderr, "No receipt for '%s' found at '%s'.\n", arg1.UTF8String, volume.UTF8String);
                return 1;
            }
            NSDictionary *info = [r pkgutilInfoDictionary];
            if (cmd == CMD_PKG_INFO_PLIST) {
                emit_plist(info);
            } else {
                printf("package-id: %s\n", [info[@"pkgid"] UTF8String]);
                printf("version: %s\n", [info[@"pkg-version"] UTF8String]);
                printf("volume: %s\n", [info[@"volume"] UTF8String]);
                printf("location: %s\n", [info[@"install-location"] UTF8String]);
                printf("install-time: %lld\n", [info[@"install-time"] longLongValue]);
            }
            return 0;
        }

        case CMD_FILE_INFO:
        case CMD_FILE_INFO_PLIST: {
            NSString *wantRel = strip_leading_slashes(arg1);
            NSArray *all = [PKReceipt allReceiptsOnVolume:volume];
            NSMutableArray *owners = [NSMutableArray array];
            for (PKReceipt *r in all) {
                NSArray *paths = [r bomPathsOnlyFiles:NO onlyDirs:NO error:nil];
                for (NSString *rel in paths) {
                    NSString *fullRel = r.installPrefixPath.length > 0
                        ? [r.installPrefixPath stringByAppendingPathComponent:rel]
                        : rel;
                    if ([fullRel isEqualToString:wantRel]) {
                        [owners addObject:r.packageIdentifier];
                        break;
                    }
                }
            }
            struct stat st;
            BOOL exists = (lstat(arg1.fileSystemRepresentation, &st) == 0);
            if (cmd == CMD_FILE_INFO_PLIST) {
                NSMutableDictionary *d = [NSMutableDictionary dictionary];
                d[@"volume"] = volume;
                d[@"path"] = wantRel;
                d[@"pkgid"] = owners;
                if (exists) {
                    d[@"mode"] = [NSString stringWithFormat:@"%o", (unsigned int)(st.st_mode & 07777)];
                    d[@"uid"] = @(st.st_uid);
                    d[@"gid"] = @(st.st_gid);
                }
                emit_plist(d);
            } else {
                printf("volume: %s\n", volume.UTF8String);
                printf("path: %s\n", wantRel.UTF8String);
                for (NSString *pid in owners) {
                    printf("pkgid: %s\n", pid.UTF8String);
                }
            }
            return 0;
        }

        case CMD_EXPAND:
        case CMD_EXPAND_FULL: {
            PKArchive *arc = [PKArchive archiveWithPath:arg1 error:&err];
            if (!arc) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "cannot open package");
                return 1;
            }
            if (![arc extractToDirectory:arg2 error:&err]) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "expand failed");
                return 1;
            }
            if (cmd == CMD_EXPAND_FULL) {
                if (expand_payloads_in_dir(arg2, &err) != 0) {
                    fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "expand-full payload failed");
                    return 1;
                }
            }
            return 0;
        }

        case CMD_FLATTEN: {
            if (![PKArchive flattenDirectory:arg1 toPath:arg2 error:&err]) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "flatten failed");
                return 1;
            }
            return 0;
        }

        case CMD_FORGET: {
            if (![PKReceipt forgetReceiptWithIdentifier:arg1 onVolume:volume error:&err]) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "forget failed");
                return 1;
            }
            printf("Forgot package '%s' on '%s'.\n", arg1.UTF8String, volume.UTF8String);
            return 0;
        }

        case CMD_UNINSTALL: {
            NSUInteger removed = 0;
            if (![PKReceipt uninstallReceiptWithIdentifier:arg1 onVolume:volume removedCount:&removed error:&err]) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "uninstall failed");
                return 1;
            }
            printf("Uninstalled package '%s' on '%s' (%lu items removed).\n",
                   arg1.UTF8String, volume.UTF8String, (unsigned long)removed);
            return 0;
        }

        case CMD_CHECK_SIG: {
            PKSignatureInfo *sig = [PKSignatureVerifier verifyPackageAtPath:arg1];
            NSString *rep = [sig formattedReportForPackagePath:arg1];
            fputs(rep.UTF8String, stdout);
            fflush(stdout);
            return 0;
        }

        case CMD_PAYLOAD_FILES: {
            PKArchive *arc = [PKArchive archiveWithPath:arg1 error:&err];
            if (!arc) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "cannot open package");
                return 1;
            }
            NSArray *entries = [arc allEntries];
            BOOL foundAny = NO;
            for (NSString *e in entries) {
                if ([e isEqualToString:@"Payload"] || [e hasSuffix:@"/Payload"]) {
                    foundAny = YES;
                    char tmpl[] = "/tmp/pkgutil_payload_XXXXXX";
                    int fd = mkstemp(tmpl);
                    if (fd < 0) return 1;
                    close(fd);
                    NSString *tmpPath = [NSString stringWithUTF8String:tmpl];
                    if ([arc extractEntry:e toPath:tmpPath error:&err]) {
                        NSArray *files = [PKPayloadStreamer listPayloadFilesAtPath:tmpPath error:&err];
                        for (NSString *f in files) {
                            printf("%s\n", f.UTF8String);
                        }
                    }
                    unlink(tmpl);
                }
            }
            if (!foundAny) {
                fprintf(stderr, "pkgutil: no Payload found in %s\n", arg1.UTF8String);
                return 1;
            }
            return 0;
        }

        case CMD_BOM: {
            PKArchive *arc = [PKArchive archiveWithPath:arg1 error:&err];
            if (!arc) {
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "cannot open package");
                return 1;
            }
            NSString *bomEntry = nil;
            for (NSString *e in [arc allEntries]) {
                if ([e isEqualToString:@"Bom"] || [e hasSuffix:@"/Bom"]) {
                    bomEntry = e;
                    break;
                }
            }
            if (!bomEntry) {
                fprintf(stderr, "pkgutil: no Bom found in %s\n", arg1.UTF8String);
                return 1;
            }
            char tmpl[] = "/tmp/pkgutil_bom_XXXXXX";
            int fd = mkstemp(tmpl);
            if (fd < 0) return 1;
            close(fd);
            NSString *tmpPath = [NSString stringWithUTF8String:tmpl];
            if (![arc extractEntry:bomEntry toPath:tmpPath error:&err]) {
                unlink(tmpl);
                fprintf(stderr, "pkgutil: %s\n", err.localizedDescription.UTF8String ?: "failed to extract Bom");
                return 1;
            }
            printf("%s\n", tmpl);
            return 0;
        }

        default:
            usage();
            return 1;
        }
    }
}
