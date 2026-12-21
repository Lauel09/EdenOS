/* SPDX-License-Identifier: MPL-2.0 */
/*
 * installer -- Apple-parity /usr/sbin/installer CLI over PackageKit.framework.
 *
 * Flags:
 *   -pkg <path>
 *   -target <vol|CurrentUserHomeDirectory>
 *   -verbose / -verboseR
 *   -dumplog
 *   -pkginfo
 *   -showChoiceChangesXML
 *   -applyChoiceChangesXML <plist>
 *   -allowUntrusted (FREEDOM no-op)
 *   -plist
 *   -lang <iso>
 */

#import <Foundation/Foundation.h>
#import <PackageKit/PackageKit.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void) {
    fprintf(stderr,
        "Usage: installer [-help] [-dominfo] [-volinfo] [-pkginfo] [-allowUntrusted]\n"
        "                 [-dumplog] [-verbose | -verboseR] [-vers] [-config] [-plist]\n"
        "                 [-showChoiceChangesXML] [-applyChoiceChangesXML <pathToFile>]\n"
        "                 [-lang <ISOLanguageCode>]\n"
        "                 -pkg <pathToPackage> -target <device>\n");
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

int main(int argc, char *argv[]) {
    @autoreleasepool {
        NSString *pkgPath = nil;
        NSString *target = nil;
        NSString *applyChoiceChanges = nil;
        NSString *lang = nil;
        BOOL verbose = NO;
        BOOL verboseR = NO;
        BOOL dumplog = NO;
        BOOL pkginfo = NO;
        BOOL showChoiceChanges = NO;
        BOOL allowUntrusted = NO;
        BOOL plistOut = NO;

        for (int i = 1; i < argc; i++) {
            const char *arg = argv[i];
            if (strcmp(arg, "-pkg") == 0 && i + 1 < argc) {
                pkgPath = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(arg, "-target") == 0 && i + 1 < argc) {
                target = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(arg, "-applyChoiceChangesXML") == 0 && i + 1 < argc) {
                applyChoiceChanges = [NSString stringWithUTF8String:argv[++i]];
            } else if (strcmp(arg, "-lang") == 0 && i + 1 < argc) {
                lang = [NSString stringWithUTF8String:argv[++i]];
                (void)lang;
            } else if (strcmp(arg, "-verbose") == 0) {
                verbose = YES;
            } else if (strcmp(arg, "-verboseR") == 0) {
                verbose = YES;
                verboseR = YES;
            } else if (strcmp(arg, "-dumplog") == 0) {
                dumplog = YES;
            } else if (strcmp(arg, "-pkginfo") == 0) {
                pkginfo = YES;
            } else if (strcmp(arg, "-showChoiceChangesXML") == 0) {
                showChoiceChanges = YES;
            } else if (strcmp(arg, "-allowUntrusted") == 0) {
                /* FREEDOM Policy: accepted silently as a compatibility no-op */
                allowUntrusted = YES;
            } else if (strcmp(arg, "-plist") == 0) {
                plistOut = YES;
            } else if (strcmp(arg, "-vers") == 0) {
                printf("installer version 1.0 (EdenOS PackageKit)\n");
                return 0;
            } else if (strcmp(arg, "-help") == 0 || strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
                usage();
                return 0;
            } else {
                fprintf(stderr, "installer: unknown option: %s\n", arg);
                usage();
                return 1;
            }
        }

        if (!pkgPath || pkgPath.length == 0) {
            usage();
            return 1;
        }

        NSError *err = nil;
        if (pkginfo) {
            PKArchive *arc = [PKArchive archiveWithPath:pkgPath error:&err];
            if (!arc) {
                fprintf(stderr, "installer: Error - %s\n", err.localizedDescription.UTF8String ?: "cannot open package");
                return 1;
            }
            PKDistribution *dist = [PKDistribution distributionFromArchive:arc error:&err];
            if (!dist) {
                fprintf(stderr, "installer: Error - %s\n", err.localizedDescription.UTF8String ?: "cannot parse package");
                return 1;
            }
            if (plistOut) {
                NSMutableArray *arr = [NSMutableArray array];
                for (PKPackageReference *ref in dist.orderedPkgRefs) {
                    [arr addObject:@{
                        @"Title": dist.title ?: ref.identifier,
                        @"Identifier": ref.identifier ?: @"",
                        @"Version": ref.version ?: @"1.0",
                        @"Size": @(ref.installKBytes)
                    }];
                }
                emit_plist(arr);
            } else {
                printf("installer: Package name is %s\n", (dist.title ?: pkgPath.lastPathComponent).UTF8String);
                for (PKPackageReference *ref in dist.orderedPkgRefs) {
                    printf("installer:   %s (version %s)\n", ref.identifier.UTF8String, ref.version.UTF8String);
                }
            }
            return 0;
        }

        if (showChoiceChanges) {
            PKArchive *arc = [PKArchive archiveWithPath:pkgPath error:&err];
            if (!arc) {
                fprintf(stderr, "installer: Error - %s\n", err.localizedDescription.UTF8String ?: "cannot open package");
                return 1;
            }
            PKDistribution *dist = [PKDistribution distributionFromArchive:arc error:&err];
            if (!dist) {
                fprintf(stderr, "installer: Error - %s\n", err.localizedDescription.UTF8String ?: "cannot parse package");
                return 1;
            }
            PKDistributionController *ctrl = [[PKDistributionController alloc] initWithDistribution:dist
                                                                                       targetVolume:target ?: @"/"
                                                                                              error:&err];
            if (!ctrl) {
                fprintf(stderr, "installer: Error - %s\n", err.localizedDescription.UTF8String ?: "distribution init failed");
                return 1;
            }
            NSData *xml = [ctrl choiceChangesXMLData:&err];
            if (!xml) {
                fprintf(stderr, "installer: Error - %s\n", err.localizedDescription.UTF8String ?: "failed to build ChoiceChangesXML");
                return 1;
            }
            fwrite(xml.bytes, 1, xml.length, stdout);
            fflush(stdout);
            return 0;
        }

        if (!target || target.length == 0) {
            fprintf(stderr, "installer: Error - -target is required for installation.\n");
            usage();
            return 1;
        }

        PKInstallRequest *req = [[PKInstallRequest alloc] init];
        req.packagePath = pkgPath;
        req.targetVolume = target;
        req.choiceChangesXMLPath = applyChoiceChanges;
        req.installProcessName = @"installer";
        req.commandLineInstall = YES;
        req.verbose = verbose;
        req.allowUntrusted = allowUntrusted;

        PKInstallClient *client = [[PKInstallClient alloc] init];
        client.progressHandler = ^(NSString *phase, double percent) {
            if (verboseR) {
                printf("installer:PHASE:%s\n", phase.UTF8String);
                printf("installer:%%%f\n", percent);
                fflush(stdout);
            } else if (verbose) {
                printf("installer: %s (%.1f%%)\n", phase.UTF8String, percent);
                fflush(stdout);
            }
        };
        client.logHandler = ^(NSString *msg) {
            if (dumplog || verbose) {
                fprintf(stderr, "installer: %s\n", msg.UTF8String);
            }
        };

        BOOL ok = [client installWithRequest:req error:&err];
        if (!ok) {
            if (plistOut) {
                emit_plist(@[@{ @"type": @"Error", @"message": err.localizedDescription ?: @"The install failed." }]);
            } else {
                fprintf(stderr, "installer: The install failed (%s)\n",
                        err.localizedDescription.UTF8String ?: "unknown error");
            }
            return 1;
        }

        if (plistOut) {
            emit_plist(@[@{ @"type": @"Success", @"message": @"The install was successful." }]);
        } else if (!verboseR) {
            printf("installer: The install was successful.\n");
        }
        return 0;
    }
}
