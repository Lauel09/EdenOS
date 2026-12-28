/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>

#import "../../../../Applications/SystemInformation/SIHardwareModel.h"
#import "../../../../Applications/SystemInformation/SILayoutMetrics.h"
#import "../../../../Applications/SystemInformation/SIMainWindowController.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (cond) {                                                                                \
            g_pass++;                                                                              \
        } else {                                                                                   \
            g_fail++;                                                                              \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
        }                                                                                          \
    } while (0)

static NSString *runCommandText(NSString *launchPath, NSArray<NSString *> *args) {
    NSTask *task = [[NSTask alloc] init];
    [task setLaunchPath:launchPath];
    [task setArguments:args];
    NSPipe *pipe = [NSPipe pipe];
    [task setStandardOutput:pipe];
    [task setStandardError:[NSPipe pipe]];
    @try {
        [task launch];
        NSData *data = [[pipe fileHandleForReading] readDataToEndOfFile];
        [task waitUntilExit];
        if ([task terminationStatus] != 0 || !data) {
            return @"";
        }
        return [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] ?: @"";
    } @catch (NSException *ex) {
        (void)ex;
        return @"";
    }
}

static NSDictionary *systemProfilerTopItem(NSString *dataType) {
    NSString *xml = runCommandText(@"/usr/sbin/system_profiler", @[ @"-xml", dataType ]);
    if (xml.length == 0) {
        return nil;
    }
    NSData *data = [xml dataUsingEncoding:NSUTF8StringEncoding];
    id plist = [NSPropertyListSerialization propertyListWithData:data
                                                         options:NSPropertyListImmutable
                                                          format:NULL
                                                           error:NULL];
    if (![plist isKindOfClass:[NSArray class]] || [(NSArray *)plist count] == 0) {
        return nil;
    }
    id first = [(NSArray *)plist firstObject];
    return [first isKindOfClass:[NSDictionary class]] ? (NSDictionary *)first : nil;
}

static BOOL sectionsHaveFields(NSArray<SIDetailSection *> *sections) {
    for (SIDetailSection *s in sections) {
        if (s.fields.count > 0) {
            return YES;
        }
    }
    return NO;
}

static NSString *joinedSectionMessages(NSArray<SIDetailSection *> *sections) {
    NSMutableArray<NSString *> *parts = [NSMutableArray array];
    for (SIDetailSection *s in sections) {
        if (s.heading.length > 0) {
            [parts addObject:s.heading];
        }
        if (s.emptyMessage.length > 0) {
            [parts addObject:s.emptyMessage];
        }
        for (SIFieldPair *p in s.fields) {
            [parts addObject:[NSString stringWithFormat:@"%@ %@", p.label, p.value]];
        }
    }
    return [parts componentsJoinedByString:@"\n"];
}

static void testSidebarOrderAndStructure(void) {
    SIHardwareModel *model = [[SIHardwareModel alloc] init];
    NSArray<SISidebarNode *> *groups = model.rootGroups;
    CHECK(groups.count == 3, "three top-level groups");
    if (groups.count != 3) {
        return;
    }
    CHECK([groups[0].title isEqualToString:@"Hardware"] && groups[0].isGroup,
          "first group is Hardware");
    CHECK([groups[1].title isEqualToString:@"Network"] && groups[1].isGroup,
          "second group is Network");
    CHECK([groups[2].title isEqualToString:@"Software"] && groups[2].isGroup,
          "third group is Software");

    NSArray<NSString *> *expectedHW = @[
        @"ATA",
        @"Apple Pay",
        @"Audio",
        @"Bluetooth",
        @"Camera",
        @"Card Reader",
        @"Controller",
        @"Diagnostics",
        @"Disc Burning",
        @"Ethernet Cards",
        @"Fibre Channel",
        @"FireWire",
        @"Graphics/Displays",
        @"Memory",
        @"NVMExpress",
        @"PCI",
        @"Parallel SCSI",
        @"Power",
        @"Printers",
        @"SAS",
        @"SATA/SATA Express",
        @"SPI",
        @"Storage",
        @"Thunderbolt",
        @"USB"
    ];
    CHECK(groups[0].children.count == expectedHW.count, "Hardware has 25 child rows");
    for (NSUInteger i = 0; i < MIN(groups[0].children.count, expectedHW.count); i++) {
        CHECK([groups[0].children[i].title isEqualToString:expectedHW[i]],
              "Hardware child row matches Catalina order");
    }
    CHECK([groups[1].children[0].title isEqualToString:@"Firewall"], "Network[0] == Firewall");
    CHECK([groups[1].children[1].title isEqualToString:@"Locations"], "Network[1] == Locations");
    CHECK([groups[1].children[2].title isEqualToString:@"Volumes"], "Network[2] == Volumes");
}

static void testIdentityAndComputerNameHelpers(void) {
    CHECK([[[SIHardwareModel deriveModelNameFromIdentifier:@"EdenVM1,1"
                                               productName:@"EdenOS Virtual Machine"
                                              architecture:@"arm64"] copy]
              isEqualToString:@"EdenOS Virtual Machine"],
          "deriveModelName uses readable product name");
    CHECK([[SIHardwareModel deriveModelNameFromIdentifier:@"EdenVM1,1"
                                              productName:@"Dell Inc. XPS 13 (9310)"
                                             architecture:@"arm64"]
              isEqualToString:@"Dell Inc. XPS 13 (9310)"],
          "non-Mac SMBIOS product name preserved verbatim");
    CHECK([[SIHardwareModel deriveModelNameFromIdentifier:@"Mac16,13"
                                              productName:@"MacBook Air (13-inch, M4, 2025)"
                                             architecture:@"arm64"] isEqualToString:@"MacBook Air"],
          "Mac product marketing name compacts to family name");
    CHECK([[SIHardwareModel formatMemoryBytes:2ULL * 1024ULL * 1024ULL * 1024ULL]
              isEqualToString:@"2 GB"],
          "RAM 2 GiB -> 2 GB");
    CHECK([[SIHardwareModel computerNameWithDynamicStoreName:@"localhost"
                                             preferencesName:@"Alice's Mac"
                                                    hostname:@"localhost"]
              isEqualToString:@"Alice's Mac"],
          "configured ComputerName wins over configd localhost placeholder");
    CHECK([[SIHardwareModel computerNameWithDynamicStoreName:@"Alice's Mac"
                                             preferencesName:nil
                                                    hostname:@"localhost"]
              isEqualToString:@"Alice's Mac"],
          "dynamic store ComputerName used when no preferences name");
    CHECK([[SIHardwareModel computerNameWithDynamicStoreName:nil
                                             preferencesName:nil
                                                    hostname:@"mac.local"] isEqualToString:@"mac"],
          "hostname fallback when no ComputerName is set");

    SIHardwareOverview *ov = [[SIHardwareOverview alloc] init];
    ov.modelName = @"EdenOS Virtual Machine";
    ov.modelIdentifier = @"EdenVM1,1";
    ov.chipName = @"Apple processor";
    ov.numberOfProcessors = 1;
    ov.totalNumberOfCores = @"2";
    ov.l2CacheText = @"4 MB";
    ov.l2CacheLabel = @"L2 Cache (per Core):";
    ov.memoryText = @"2 GB";
    NSString *joined = @"";
    for (SIFieldPair *p in [ov orderedFieldPairs]) {
        joined = [joined stringByAppendingFormat:@"%@=%@\n", p.label, p.value];
    }
    CHECK([joined containsString:@"Number of Processors:=1"],
          "overview includes Number of Processors when hw.packages is present");
    CHECK([joined containsString:@"L2 Cache (per Core):=4 MB"],
          "overview includes L2 Cache when hw.l2cachesize is present");
}

static void testStorageDecimalVsMemoryBinary(void) {
    /* Review fix 5: RAM stays binary GiB, Storage uses decimal GB (1000^3) like macOS */
    CHECK([[SIHardwareModel formatMemoryBytes:16ULL * 1024ULL * 1024ULL * 1024ULL]
              isEqualToString:@"16 GB"],
          "RAM 16 GiB -> 16 GB (binary)");

    SIHardwareModel *model = [[SIHardwareModel alloc] init];
    NSArray<SIDetailSection *> *storage =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.storage"]];
    NSString *storageText = joinedSectionMessages(storage);
    struct statfs rootFs;
    if (statfs("/", &rootFs) == 0 && rootFs.f_blocks > 0) {
        uint64_t totalBytes = (uint64_t)rootFs.f_blocks * (uint64_t)rootFs.f_bsize;
        double decGB = (double)totalBytes / 1000000000.0;
        double binGiB = (double)totalBytes / (1024.0 * 1024.0 * 1024.0);
        NSString *decRounded = [NSString stringWithFormat:@"%.2f GB", decGB];
        NSString *decInt = [NSString stringWithFormat:@"%.0f GB", floor(decGB + 0.5)];
        NSString *binInt = [NSString stringWithFormat:@"%.0f GB", floor(binGiB + 0.5)];
        BOOL matchesDecimal =
            ([storageText containsString:decRounded] || [storageText containsString:decInt]);
        if (![decInt isEqualToString:binInt]) {
            matchesDecimal = matchesDecimal && ![storageText containsString:binInt];
        }
        CHECK(matchesDecimal, "Storage capacity formatted in decimal GB (10^9), not binary GiB");
    }
}

static void testExplicitLightAppearanceWinsOverDefaults(void) {
    /* Review fix: explicit NSAppearanceNameAqua must return NO even if AppleInterfaceStyle=Dark */
    NSUserDefaults *defs = [NSUserDefaults standardUserDefaults];
    id prev = [defs objectForKey:@"AppleInterfaceStyle"];
    [defs setObject:@"Dark" forKey:@"AppleInterfaceStyle"];

    NSView *lightView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    [lightView setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameAqua]];
    CHECK(SIIsDarkAppearance(lightView) == NO,
          "explicit light appearance on view overrides AppleInterfaceStyle=Dark");

    if (prev != nil) {
        [defs setObject:prev forKey:@"AppleInterfaceStyle"];
    } else {
        [defs removeObjectForKey:@"AppleInterfaceStyle"];
    }
}

static void testMacOSSystemProfilerParity(void) {
    SIHardwareModel *model = [[SIHardwareModel alloc] init];
    SIHardwareOverview *ov = model.hardwareOverview;

    /* Compare Hardware Overview with sysctl and SPHardwareDataType */
    NSString *sysctlModel = [runCommandText(@"/usr/sbin/sysctl", @[ @"-n", @"hw.model" ])
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (sysctlModel.length > 0) {
        CHECK([ov.modelIdentifier isEqualToString:sysctlModel],
              "Model Identifier matches sysctl hw.model");
    }

    NSDictionary *spHW = systemProfilerTopItem(@"SPHardwareDataType");
    NSArray *hwItems = spHW[@"_items"];
    if ([hwItems isKindOfClass:[NSArray class]] && hwItems.count > 0) {
        NSDictionary *hw0 = hwItems[0];
        NSString *spModelName = hw0[@"machine_name"];
        NSString *spMem = hw0[@"physical_memory"];
        NSString *spUUID = hw0[@"platform_UUID"];
        if (spModelName.length > 0) {
            CHECK([ov.modelName isEqualToString:spModelName],
                  "Model Name matches system_profiler machine_name");
        }
        if (spMem.length > 0) {
            CHECK([ov.memoryText isEqualToString:spMem],
                  "Memory matches system_profiler physical_memory");
        }
        if (spUUID.length > 0) {
            CHECK([ov.hardwareUUID isEqualToString:spUUID],
                  "Hardware UUID matches system_profiler platform_UUID (not kern.uuid)");
        }
    }

    /* Review fix 2: Audio and Wi-Fi must report real devices/interfaces on a Mac that has them */
    NSArray<SIDetailSection *> *audioSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.audio"]];
    CHECK(sectionsHaveFields(audioSecs), "Audio pane reports real audio devices on host Mac");

    NSDictionary *spWiFi = systemProfilerTopItem(@"SPAirPortDataType");
    NSArray *wifiTop = spWiFi[@"_items"];
    if ([wifiTop isKindOfClass:[NSArray class]] && wifiTop.count > 0) {
        NSArray *wifiIfs = wifiTop[0][@"spairport_airport_interfaces"];
        if ([wifiIfs isKindOfClass:[NSArray class]] && wifiIfs.count > 0) {
            NSString *spIfName = wifiIfs[0][@"_name"];
            NSArray<SIDetailSection *> *wifiSecs =
                [model detailSectionsForNode:[model nodeWithIdentifier:@"net.wifi"]];
            CHECK(sectionsHaveFields(wifiSecs), "Wi-Fi pane reports real Wi-Fi interface");
            if (spIfName.length > 0) {
                CHECK([joinedSectionMessages(wifiSecs) containsString:spIfName],
                      "Wi-Fi pane includes system_profiler Wi-Fi BSD interface name");
            }
        }
    }

    /* USB, Bluetooth, Power, Firewall, Locations, Apple Pay, SPI parity */
    NSDictionary *spUSB = systemProfilerTopItem(@"SPUSBHostDataType");
    if ([spUSB[@"_items"] count] > 0) {
        NSArray<SIDetailSection *> *usbSecs =
            [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.usb"]];
        CHECK(sectionsHaveFields(usbSecs), "USB pane reports real USB controllers/devices");
    }

    NSArray<SIDetailSection *> *btSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.bluetooth"]];
    CHECK(sectionsHaveFields(btSecs), "Bluetooth pane reports real Bluetooth controller");

    NSDictionary *spPower = systemProfilerTopItem(@"SPPowerDataType");
    if ([spPower[@"_items"] count] > 0) {
        NSArray<SIDetailSection *> *pwrSecs =
            [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.power"]];
        CHECK(sectionsHaveFields(pwrSecs), "Power pane reports real power/battery data");
    }

    /* Firewall must never report /etc/pf.conf file path as firewall status */
    NSArray<SIDetailSection *> *fwSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"net.firewall"]];
    NSString *fwJoined = joinedSectionMessages(fwSecs);
    CHECK(![fwJoined containsString:@"/etc/pf.conf"] &&
              ![fwJoined containsString:@"Packet Filter Configuration:"],
          "Firewall pane does not report /etc/pf.conf path as firewall status");

    /* Review fix 6: Locations must not reuse Network overview pane */
    NSArray<SIDetailSection *> *netSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"network"]];
    NSArray<SIDetailSection *> *locSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"net.locations"]];
    CHECK(sectionsHaveFields(locSecs), "Locations pane reports real network location");
    CHECK(![joinedSectionMessages(locSecs) isEqualToString:joinedSectionMessages(netSecs)],
          "Locations pane is distinct from Network overview pane");

    /* Review Round 2 Item 8: Test EVERY listed pane for false absent-hardware claims */
    NSArray<NSString *> *checkIds = @[
        @"hw.camera", @"hw.cardreader", @"hw.controller", @"hw.diagnostics", @"hw.discburning",
        @"hw.fibrechannel", @"hw.firewire", @"hw.parallelscsi", @"hw.printers", @"hw.sas",
        @"hw.spi", @"hw.applepay", @"net.wwan", @"sw.managed", @"sw.rawsupport", @"sw.smartcards",
        @"sw.sync"
    ];
    NSSet<NSString *> *unqueriedIds = [NSSet setWithArray:@[
        @"hw.camera", @"hw.controller", @"hw.diagnostics", @"hw.applepay", @"net.wwan",
        @"sw.managed", @"sw.rawsupport", @"sw.smartcards", @"sw.sync"
    ]];
    for (NSString *cid in checkIds) {
        NSArray<SIDetailSection *> *secs =
            [model detailSectionsForNode:[model nodeWithIdentifier:cid]];
        CHECK(secs.count > 0, "section array non-empty");
        for (SIDetailSection *s in secs) {
            if (s.fields.count == 0 && s.emptyMessage.length > 0) {
                BOOL claimsHardwareAbsent =
                    ([s.emptyMessage containsString:@"doesn't contain"] ||
                     [s.emptyMessage containsString:@"does not appear to have"]);
                if ([unqueriedIds containsObject:cid]) {
                    claimsHardwareAbsent = claimsHardwareAbsent ||
                                           [s.emptyMessage containsString:@"were found"] ||
                                           [s.emptyMessage containsString:@"none found"] ||
                                           [s.emptyMessage hasPrefix:@"No "];
                }
                if (claimsHardwareAbsent) {
                    fprintf(stderr, "  pane %s claimed absent: %s\n", cid.UTF8String,
                            s.emptyMessage.UTF8String);
                }
                CHECK(!claimsHardwareAbsent,
                      "every listed pane avoids false absent-hardware claims");
            }
        }
    }

    /* Review Round 2 Item 6: Controller must not say 'none found' on Apple Silicon */
#if defined(__arm64__)
    NSArray<SIDetailSection *> *ctrlSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.controller"]];
    NSString *ctrlText = joinedSectionMessages(ctrlSecs);
    CHECK(![ctrlText containsString:@"No iBridge"] && ![ctrlText containsString:@"were found"] &&
              ![ctrlText containsString:@"none found"],
          "Controller does not say none found on Apple Silicon");
#endif

    /* Review Round 2 Item 5: No serial ports under WWAN, no SEP/Touch ID drivers under Apple Pay */
    NSArray<SIDetailSection *> *wwanSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"net.wwan"]];
    NSString *wwanText = joinedSectionMessages(wwanSecs);
    CHECK(![wwanText containsString:@"IOSerialBSDClient"] &&
              ![wwanText containsString:@"Bluetooth-Incoming-Port"] &&
              ![wwanText containsString:@"debug-console"],
          "WWAN does not show serial ports");

    NSArray<SIDetailSection *> *seSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.applepay"]];
    NSString *seText = joinedSectionMessages(seSecs);
    CHECK(![seText containsString:@"AppleSEPManager"] &&
              ![seText containsString:@"AppleMesaSEPDriver"],
          "Apple Pay does not show SEP or Touch ID drivers");

    NSArray<SIDetailSection *> *spiSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.spi"]];
    CHECK(sectionsHaveFields(spiSecs) ||
              ![joinedSectionMessages(spiSecs) containsString:@"doesn't contain any SPI"],
          "SPI queries real SPI devices in IORegistry");

    /* Review Round 2 Item 4: Graphics never shows IOPCIDevice; Resolution=pixels, UI Looks like=points */
    NSArray<SIDetailSection *> *gfxSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"hw.graphics"]];
    NSString *gfxText = joinedSectionMessages(gfxSecs);
    CHECK(![gfxText containsString:@"IOPCIDevice"],
          "Graphics never shows IOPCIDevice as chipset model");
    [NSApplication sharedApplication];
    NSScreen *mainScreen = [NSScreen mainScreen];
    if (mainScreen != nil && mainScreen.frame.size.width > 0 && mainScreen.frame.size.height > 0) {
        CGFloat scale = mainScreen.backingScaleFactor > 0.0 ? mainScreen.backingScaleFactor : 1.0;
        NSString *expLooks = [NSString stringWithFormat:@"%.0f x %.0f", mainScreen.frame.size.width,
                                                        mainScreen.frame.size.height];
        NSString *expRes =
            [NSString stringWithFormat:@"%.0f x %.0f", mainScreen.frame.size.width * scale,
                                       mainScreen.frame.size.height * scale];
        NSString *resNeedle = [NSString stringWithFormat:@"Resolution: %@", expRes];
        NSString *looksNeedle = [NSString stringWithFormat:@"UI Looks like: %@", expLooks];
        CHECK([gfxText containsString:resNeedle], "Graphics Resolution reports backing pixels");
        CHECK([gfxText containsString:looksNeedle],
              "Graphics UI Looks like reports logical points");
    }
}

static NSEvent *makeSidebarKeyEvent(NSWindow *win, unichar ch, unsigned short keyCode) {
    NSString *s = [NSString stringWithCharacters:&ch length:1];
    return [NSEvent keyEventWithType:NSEventTypeKeyDown
                            location:NSMakePoint(30.0, 30.0)
                       modifierFlags:(NSEventModifierFlagNumericPad | NSEventModifierFlagFunction)
                           timestamp:0.0
                        windowNumber:[win windowNumber]
                             context:nil
                          characters:s
         charactersIgnoringModifiers:s
                           isARepeat:NO
                             keyCode:keyCode];
}

static void testWindowSidebarAccessibilityAndSectionSpacing(void) {
    [NSApplication sharedApplication];
    SIHardwareModel *model = [[SIHardwareModel alloc] init];
    SIMainWindowController *wc = [[SIMainWindowController alloc] initWithModel:model];
    NSWindow *win = [wc window];
    CHECK(win != nil, "window created");

    /* Check sidebar uses NSOutlineView exposing rows to accessibility */
    NSOutlineView *foundOutline = nil;
    NSMutableArray<NSView *> *queue = [NSMutableArray arrayWithObject:[win contentView]];
    while (queue.count > 0) {
        NSView *v = queue.firstObject;
        [queue removeObjectAtIndex:0];
        if ([v isKindOfClass:[NSOutlineView class]]) {
            foundOutline = (NSOutlineView *)v;
            break;
        }
        [queue addObjectsFromArray:[v subviews]];
    }
    CHECK(foundOutline != nil, "sidebar uses NSOutlineView for accessibility");
    if (foundOutline != nil) {
        NSInteger initialRows = [foundOutline numberOfRows];
        CHECK(initialRows >= 50, "NSOutlineView exposes all expanded sidebar rows");
        NSArray *axRows = [foundOutline accessibilityRows];
        CHECK(axRows.count == (NSUInteger)initialRows,
              "NSOutlineView exposes rows via accessibilityRows");

        /* Review Round 2 Item 1: Arrow keys Up/Down + Left/Right collapse/expand on macOS first */
        [foundOutline selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];
        CHECK([win makeFirstResponder:foundOutline], "sidebar outline accepts first responder");
        [win sendEvent:makeSidebarKeyEvent(win, NSDownArrowFunctionKey, 0x7D)];
        CHECK([foundOutline selectedRow] == 1, "Down arrow selects row 1 (ATA)");
        [win sendEvent:makeSidebarKeyEvent(win, NSUpArrowFunctionKey, 0x7E)];
        CHECK([foundOutline selectedRow] == 0, "Up arrow returns to row 0 (Hardware)");
        [win sendEvent:makeSidebarKeyEvent(win, NSLeftArrowFunctionKey, 0x7B)];
        CHECK([foundOutline numberOfRows] < initialRows,
              "Left arrow collapses expanded Hardware group");
        [win sendEvent:makeSidebarKeyEvent(win, NSRightArrowFunctionKey, 0x7C)];
        CHECK([foundOutline numberOfRows] == initialRows,
              "Right arrow re-expands collapsed Hardware group");
    }

    /* Check multi-section blank line separator */
    [wc selectNodeWithIdentifier:@"network"];
    NSString *netText = [wc renderedDetailPlainText];
    NSArray<SIDetailSection *> *netSecs =
        [model detailSectionsForNode:[model nodeWithIdentifier:@"network"]];
    if (netSecs.count >= 2) {
        CHECK([netText containsString:@"\n\n"],
              "multi-section detail pane separates sections with a blank line");
    }

    /* Check PCI display class-code predicate (0x03xxxx only, never bridge/storage/network) */
    CHECK([SIHardwareModel isDisplayPCIClassCode:0x030000], "VGA 0x030000 is display PCI class");
    CHECK([SIHardwareModel isDisplayPCIClassCode:0x038000],
          "Display 0x038000 is display PCI class");
    CHECK(![SIHardwareModel isDisplayPCIClassCode:0x060000], "Host bridge 0x060000 is not display");
    CHECK(![SIHardwareModel isDisplayPCIClassCode:0x010802], "NVMe 0x010802 is not display");

    /* Review Round 2 Item 9: SILayoutMetrics.h uses HM_* only where semantic meaning matches */
    NSString *fullTestPath =
        [[[NSString stringWithUTF8String:__FILE__] stringByStandardizingPath] hasPrefix:@"/"]
            ? [[NSString stringWithUTF8String:__FILE__] stringByStandardizingPath]
            : [[[NSFileManager defaultManager] currentDirectoryPath]
                  stringByAppendingPathComponent:[NSString stringWithUTF8String:__FILE__]];
    NSString *repoRoot =
        [[[[[fullTestPath stringByDeletingLastPathComponent] stringByDeletingLastPathComponent]
            stringByDeletingLastPathComponent] stringByDeletingLastPathComponent]
            stringByDeletingLastPathComponent];
    NSString *metricsPath = [repoRoot
        stringByAppendingPathComponent:@"Applications/SystemInformation/SILayoutMetrics.h"];
    NSString *metricsSrc = [NSString stringWithContentsOfFile:metricsPath
                                                     encoding:NSUTF8StringEncoding
                                                        error:nil];
    CHECK(metricsSrc.length > 0, "SILayoutMetrics.h readable");
    CHECK(![metricsSrc containsString:@"HM_SS_GRID_HAIRLINE_PT"] &&
              ![metricsSrc containsString:@"HM_SPACING_LG_PT"] &&
              ![metricsSrc containsString:@"HM_FONT_BODY_PT"] &&
              ![metricsSrc containsString:@"HM_MIN_HIT_TARGET_PT"],
          "SILayoutMetrics.h does not misuse semantically unrelated HM_* constants");

    /* Check full report export includes Hardware, Network, and Software sections,
     * and never exposes internal 'in IORegistry' wording */
    NSString *fullReport = [model fullReportPlainText];
    CHECK([fullReport containsString:@"Hardware Overview:"] &&
              [fullReport containsString:@"Firewall"] &&
              [fullReport containsString:@"System Software Overview:"],
          "fullReportPlainText includes Hardware, Network, and Software sections");
    CHECK(![fullReport containsString:@"in IORegistry"],
          "user-visible report text never contains 'in IORegistry'");

    /* Check SIHardwareModel.m does not guess 2x scale from >= 2560x1440 pixel resolution */
    NSString *modelSrcPath = [repoRoot
        stringByAppendingPathComponent:@"Applications/SystemInformation/SIHardwareModel.m"];
    NSString *modelSrc = [NSString stringWithContentsOfFile:modelSrcPath
                                                   encoding:NSUTF8StringEncoding
                                                      error:nil];
    CHECK(modelSrc.length > 0, "SIHardwareModel.m readable");
    CHECK(![modelSrc containsString:@"pxW >= 2560"] && ![modelSrc containsString:@"pxH >= 1440"],
          "graphicsSections does not guess 2x scale from 2560x1440 resolution");

    /* Theme change (refreshAppearance) and reload (refreshInformation) must preserve collapsed
     * groups and the selected sidebar item (e.g. Hardware collapsed + Firewall selected). */
    NSOutlineView *sidebarOV = (NSOutlineView *)[[wc window] initialFirstResponder];
    CHECK([sidebarOV isKindOfClass:[NSOutlineView class]], "sidebar outline view accessible");
    SISidebarNode *hwGroup = model.rootGroups.firstObject;
    CHECK([hwGroup.identifier isEqualToString:@"hardware"], "first root group is Hardware");
    [wc selectNodeWithIdentifier:@"net.firewall"];
    [sidebarOV collapseItem:hwGroup];
    CHECK(![sidebarOV isItemExpanded:hwGroup], "Hardware collapsed before refreshAppearance");
    CHECK([[wc selectedNode].identifier isEqualToString:@"net.firewall"],
          "Firewall remains selected after collapsing Hardware above it");

    [wc refreshAppearance];
    CHECK(![sidebarOV isItemExpanded:hwGroup],
          "refreshAppearance preserves collapsed state of Hardware");
    CHECK([[wc selectedNode].identifier isEqualToString:@"net.firewall"],
          "refreshAppearance keeps Firewall selected when Hardware is collapsed");

    [wc refreshInformation];
    SISidebarNode *hwGroupAfterRefresh = model.rootGroups.firstObject;
    CHECK(![sidebarOV isItemExpanded:hwGroupAfterRefresh],
          "refreshInformation preserves collapsed state of Hardware");
    CHECK([[wc selectedNode].identifier isEqualToString:@"net.firewall"],
          "refreshInformation keeps Firewall selected when Hardware is collapsed");

    /* Frameworks / Applications / Fonts / Logs directory listings must not cut off at 60 items. */
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray<NSString *> *sysFwEntries = [fm contentsOfDirectoryAtPath:@"/System/Library/Frameworks"
                                                                error:nil];
    NSUInteger diskFwCount = 0;
    for (NSString *entry in sysFwEntries) {
        if (![entry hasPrefix:@"."] &&
            [[entry pathExtension] caseInsensitiveCompare:@"framework"] == NSOrderedSame) {
            diskFwCount++;
        }
    }
    SISidebarNode *fwNode = [model nodeWithIdentifier:@"sw.frameworks"];
    CHECK(fwNode != nil, "sw.frameworks node exists");
    NSArray<SIDetailSection *> *fwSections = [model detailSectionsForNode:fwNode];
    CHECK(
        diskFwCount > 60 && fwSections.firstObject.fields.count == diskFwCount,
        "sw.frameworks lists all frameworks in /System/Library/Frameworks without 60-item cutoff");

    NSString *tmpRoot = [NSTemporaryDirectory()
        stringByAppendingPathComponent:[NSString stringWithFormat:@"si_dir_cap_%d", getpid()]];
    NSString *tmpDirA = [tmpRoot stringByAppendingPathComponent:@"A"];
    NSString *tmpDirB = [tmpRoot stringByAppendingPathComponent:@"B"];
    [fm createDirectoryAtPath:tmpDirA withIntermediateDirectories:YES attributes:nil error:nil];
    [fm createDirectoryAtPath:tmpDirB withIntermediateDirectories:YES attributes:nil error:nil];
    for (int i = 1; i <= 45; i++) {
        NSString *p = [tmpDirA
            stringByAppendingPathComponent:[NSString
                                               stringWithFormat:@"EdenTest%02d.framework", i]];
        [fm createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:nil];
    }
    for (int i = 46; i <= 69; i++) {
        NSString *p = [tmpDirB
            stringByAppendingPathComponent:[NSString
                                               stringWithFormat:@"EdenTest%02d.framework", i]];
        [fm createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:nil];
    }
    SEL dirSel =
        NSSelectorFromString(@"directoryListingSectionAtPaths:extension:heading:emptyMessage:");
    CHECK([model respondsToSelector:dirSel], "directoryListingSectionAtPaths selector exists");
    NSArray<SIDetailSection *> *syntheticFw =
        ((NSArray<SIDetailSection *> * (*)(id, SEL, NSArray<NSString *> *, NSString *, NSString *,
                                           NSString *))[model methodForSelector:dirSel])(
            model, dirSel, @[ tmpDirA, tmpDirB ], @"framework", @"Frameworks", @"None");
    [fm removeItemAtPath:tmpRoot error:nil];
    CHECK(
        syntheticFw.firstObject.fields.count == 69,
        "directoryListingSectionAtPaths returns all 69 entries across multiple paths without cap");
}

int main(void) {
    @autoreleasepool {
        testSidebarOrderAndStructure();
        testIdentityAndComputerNameHelpers();
        testStorageDecimalVsMemoryBinary();
        testExplicitLightAppearanceWinsOverDefaults();
        testMacOSSystemProfilerParity();
        testWindowSidebarAccessibilityAndSectionSpacing();
    }
    printf("CHECK SI_MODEL_UNIT_PASS: %d\n", g_pass);
    printf("CHECK SI_MODEL_UNIT_FAIL: %d\n", g_fail);
    printf("si_model_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
