/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "SIHardwareModel.h"

#import <AppKit/AppKit.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreWLAN/CoreWLAN.h>
#import <IOKit/IOKitLib.h>
#import <SystemConfiguration/SystemConfiguration.h>
#include <eden/EdenDiag.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <netdb.h>
#include <sys/mount.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#if defined(__APPLE__) && !defined(kIOMasterPortDefault)
#define kIOMasterPortDefault 0
#endif

@implementation SIFieldPair

- (instancetype)initWithLabel:(NSString *)label value:(NSString *)value {
    self = [super init];
    if (self) {
        _label = [label copy] ?: @"";
        _value = [value copy] ?: @"";
    }
    return self;
}

@end

@implementation SIDetailSection

- (instancetype)initWithHeading:(NSString *)heading
                         fields:(NSArray<SIFieldPair *> *)fields
                   emptyMessage:(NSString *)emptyMessage {
    self = [super init];
    if (self) {
        _heading = [heading copy];
        _fields = [fields copy] ?: @[];
        _emptyMessage = [emptyMessage copy];
    }
    return self;
}

@end

@implementation SISidebarNode

- (instancetype)initWithIdentifier:(NSString *)identifier
                             title:(NSString *)title
                           isGroup:(BOOL)isGroup
                          children:(NSArray<SISidebarNode *> *)children {
    self = [super init];
    if (self) {
        _identifier = [identifier copy] ?: @"";
        _title = [title copy] ?: @"";
        _isGroup = isGroup;
        _children = [children copy] ?: @[];
    }
    return self;
}

@end

@implementation SIHardwareOverview

- (NSArray<SIFieldPair *> *)orderedFieldPairs {
    NSMutableArray<SIFieldPair *> *pairs = [NSMutableArray array];
    if (self.modelName.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Model Name:" value:self.modelName]];
    }
    if (self.modelIdentifier.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Model Identifier:"
                                                      value:self.modelIdentifier]];
    }
    if (self.modelNumber.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Model Number:"
                                                      value:self.modelNumber]];
    }
    if (self.chipName.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Chip:" value:self.chipName]];
    } else if (self.processorName.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Processor Name:"
                                                      value:self.processorName]];
    }
    if (self.processorSpeed.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Processor Speed:"
                                                      value:self.processorSpeed]];
    }
    if (self.numberOfProcessors > 0) {
        NSString *procCount = [NSString stringWithFormat:@"%ld", (long)self.numberOfProcessors];
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Number of Processors:"
                                                      value:procCount]];
    }
    if (self.totalNumberOfCores.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Total Number of Cores:"
                                                      value:self.totalNumberOfCores]];
    }
    if (self.l2CacheText.length > 0) {
        NSString *label = self.l2CacheLabel.length > 0 ? self.l2CacheLabel : @"L2 Cache:";
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:label value:self.l2CacheText]];
    }
    if (self.l3CacheText.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"L3 Cache:" value:self.l3CacheText]];
    }
    if (self.hyperThreadingStatus.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Hyper-Threading Technology:"
                                                      value:self.hyperThreadingStatus]];
    }
    if (self.memoryText.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Memory:" value:self.memoryText]];
    }
    if (self.firmwareVersion.length > 0) {
        NSString *fwLabel =
            self.firmwareLabel.length > 0 ? self.firmwareLabel : @"Boot ROM Version:";
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:fwLabel value:self.firmwareVersion]];
    }
    if (self.serialNumber.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Serial Number (system):"
                                                      value:self.serialNumber]];
    }
    if (self.hardwareUUID.length > 0) {
        [pairs addObject:[[SIFieldPair alloc] initWithLabel:@"Hardware UUID:"
                                                      value:self.hardwareUUID]];
    }
    return pairs;
}

@end

#pragma mark - Low-Level sysctl & IOKit Readers

static NSString *SISysctlString(const char *name) {
    if (!name || !name[0]) {
        return nil;
    }
    size_t len = 0;
    if (sysctlbyname(name, NULL, &len, NULL, 0) != 0 || len == 0 || len > 4096) {
        return nil;
    }
    char *buf = (char *)calloc(len + 1, 1);
    if (!buf) {
        return nil;
    }
    if (sysctlbyname(name, buf, &len, NULL, 0) != 0) {
        free(buf);
        return nil;
    }
    buf[len] = '\0';
    NSString *raw = [NSString stringWithUTF8String:buf];
    free(buf);
    if (!raw) {
        return nil;
    }
    NSString *trimmed =
        [raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    return trimmed.length > 0 ? trimmed : nil;
}

static BOOL SISysctlUInt64(const char *name, uint64_t *outVal) {
    if (!name || !outVal) {
        return NO;
    }
    uint64_t v64 = 0;
    size_t len = sizeof(v64);
    if (sysctlbyname(name, &v64, &len, NULL, 0) == 0) {
        if (len == sizeof(uint32_t)) {
            uint32_t v32 = 0;
            memcpy(&v32, &v64, sizeof(v32));
            *outVal = (uint64_t)v32;
            return YES;
        }
        if (len == sizeof(uint64_t)) {
            *outVal = v64;
            return YES;
        }
    }
    uint32_t v32 = 0;
    len = sizeof(v32);
    if (sysctlbyname(name, &v32, &len, NULL, 0) == 0 && len == sizeof(v32)) {
        *outVal = (uint64_t)v32;
        return YES;
    }
    return NO;
}

static BOOL SISysctlInt64(const char *name, int64_t *outVal) {
    if (!name || !outVal) {
        return NO;
    }
    int64_t v64 = 0;
    size_t len = sizeof(v64);
    if (sysctlbyname(name, &v64, &len, NULL, 0) == 0) {
        if (len == sizeof(int32_t)) {
            int32_t v32 = 0;
            memcpy(&v32, &v64, sizeof(v32));
            *outVal = (int64_t)v32;
            return YES;
        }
        if (len == sizeof(int64_t)) {
            *outVal = v64;
            return YES;
        }
    }
    int32_t v32 = 0;
    len = sizeof(v32);
    if (sysctlbyname(name, &v32, &len, NULL, 0) == 0 && len == sizeof(v32)) {
        *outVal = (int64_t)v32;
        return YES;
    }
    return NO;
}

static BOOL SICFPropertyToUInt32(CFTypeRef prop, uint32_t *outVal) {
    if (!prop || !outVal) {
        return NO;
    }
    CFTypeID tid = CFGetTypeID(prop);
    if (tid == CFNumberGetTypeID()) {
        long long v = 0;
        if (CFNumberGetValue((CFNumberRef)prop, kCFNumberLongLongType, &v)) {
            *outVal = (uint32_t)v;
            return YES;
        }
    } else if (tid == CFDataGetTypeID()) {
        CFDataRef data = (CFDataRef)prop;
        CFIndex len = CFDataGetLength(data);
        const UInt8 *bytes = CFDataGetBytePtr(data);
        if (bytes && len >= 4) {
            uint32_t v = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                         ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
            *outVal = v;
            return YES;
        }
        if (bytes && len == 2) {
            uint32_t v = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8);
            *outVal = v;
            return YES;
        }
    } else if (tid == CFBooleanGetTypeID()) {
        *outVal = CFBooleanGetValue((CFBooleanRef)prop) ? 1u : 0u;
        return YES;
    }
    return NO;
}

static NSString *SICFPropertyToString(CFTypeRef prop) {
    if (!prop) {
        return nil;
    }
    CFTypeID tid = CFGetTypeID(prop);
    if (tid == CFStringGetTypeID()) {
        NSString *s = [(__bridge NSString *)prop
            stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        return s.length > 0 ? s : nil;
    }
    if (tid == CFBooleanGetTypeID()) {
        return CFBooleanGetValue((CFBooleanRef)prop) ? @"Yes" : @"No";
    }
    if (tid == CFNumberGetTypeID()) {
        long long val = 0;
        if (CFNumberGetValue((CFNumberRef)prop, kCFNumberLongLongType, &val)) {
            return [NSString stringWithFormat:@"%lld", val];
        }
    }
    if (tid == CFDataGetTypeID()) {
        CFDataRef data = (CFDataRef)prop;
        CFIndex dlen = CFDataGetLength(data);
        if (dlen <= 0) {
            return nil;
        }
        const UInt8 *bytes = CFDataGetBytePtr(data);
        CFIndex strLen = 0;
        while (strLen < dlen && bytes[strLen] != 0) {
            if (bytes[strLen] < 0x20 && bytes[strLen] != '\t' && bytes[strLen] != '\n') {
                return nil;
            }
            strLen++;
        }
        if (strLen == 0) {
            return nil;
        }
        NSString *s = [[NSString alloc] initWithBytes:bytes
                                               length:(NSUInteger)strLen
                                             encoding:NSUTF8StringEncoding];
        NSString *trimmed =
            [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        return trimmed.length > 0 ? trimmed : nil;
    }
    return nil;
}

static NSString *SIIORegistryPropertyOnEntry(io_registry_entry_t entry, CFStringRef key) {
    if (entry == IO_OBJECT_NULL || !key) {
        return nil;
    }
    CFTypeRef prop = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    if (!prop) {
        return nil;
    }
    NSString *result = SICFPropertyToString(prop);
    CFRelease(prop);
    return result;
}

static BOOL SIIORegistryUInt32OnEntry(io_registry_entry_t entry, CFStringRef key,
                                      uint32_t *outVal) {
    if (entry == IO_OBJECT_NULL || !key || !outVal) {
        return NO;
    }
    CFTypeRef prop = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    if (!prop) {
        return NO;
    }
    BOOL ok = SICFPropertyToUInt32(prop, outVal);
    CFRelease(prop);
    return ok;
}

static NSString *SIIORegistryMACOnEntry(io_registry_entry_t entry) {
    if (entry == IO_OBJECT_NULL) {
        return nil;
    }
    CFTypeRef prop =
        IORegistryEntryCreateCFProperty(entry, CFSTR("IOMACAddress"), kCFAllocatorDefault, 0);
    if (!prop) {
        io_registry_entry_t parent = IO_OBJECT_NULL;
        if (IORegistryEntryGetParentEntry(entry, kIOServicePlane, &parent) == KERN_SUCCESS &&
            parent != IO_OBJECT_NULL) {
            prop = IORegistryEntryCreateCFProperty(parent, CFSTR("IOMACAddress"),
                                                   kCFAllocatorDefault, 0);
            IOObjectRelease(parent);
        }
    }
    if (!prop) {
        return nil;
    }
    NSString *mac = nil;
    if (CFGetTypeID(prop) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)prop) == 6) {
        const UInt8 *b = CFDataGetBytePtr((CFDataRef)prop);
        BOOL nonZero = (b[0] | b[1] | b[2] | b[3] | b[4] | b[5]) != 0;
        if (nonZero) {
            mac = [NSString stringWithFormat:@"%02x:%02x:%02x:%02x:%02x:%02x", b[0], b[1], b[2],
                                             b[3], b[4], b[5]];
        }
    }
    CFRelease(prop);
    return mac;
}

static NSString *SIIORegistryPathStringProperty(const char *path, CFStringRef key) {
    if (!path || !key) {
        return nil;
    }
    io_registry_entry_t entry = IORegistryEntryFromPath(kIOMasterPortDefault, path);
    if (entry == IO_OBJECT_NULL) {
        return nil;
    }
    NSString *val = SIIORegistryPropertyOnEntry(entry, key);
    IOObjectRelease(entry);
    return val;
}

static NSUInteger SIIOServiceCountForClass(const char *className) {
    if (!className || !className[0]) {
        return 0;
    }
    CFMutableDictionaryRef match = IOServiceMatching(className);
    if (!match) {
        return 0;
    }
    io_iterator_t iter = IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) != KERN_SUCCESS ||
        iter == IO_OBJECT_NULL) {
        return 0;
    }
    NSUInteger count = 0;
    io_object_t obj = IO_OBJECT_NULL;
    while ((obj = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
        count++;
        IOObjectRelease(obj);
    }
    IOObjectRelease(iter);
    return count;
}

static NSArray<NSDictionary<NSString *, NSString *> *> *
SIIOServicesSummaryForClasses(NSArray<NSString *> *classNames, NSArray<NSString *> *keys,
                              NSUInteger limit) {
    NSMutableArray<NSDictionary<NSString *, NSString *> *> *items = [NSMutableArray array];
    NSMutableSet<NSNumber *> *seenEntryIDs = [NSMutableSet set];
    for (NSString *cls in classNames) {
        if (items.count >= limit) {
            break;
        }
        CFMutableDictionaryRef match = IOServiceMatching(cls.UTF8String);
        if (!match) {
            continue;
        }
        io_iterator_t iter = IO_OBJECT_NULL;
        if (IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) != KERN_SUCCESS ||
            iter == IO_OBJECT_NULL) {
            continue;
        }
        io_object_t obj = IO_OBJECT_NULL;
        while ((obj = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            uint64_t entryID = 0;
            if (IORegistryEntryGetRegistryEntryID(obj, &entryID) == KERN_SUCCESS && entryID != 0) {
                NSNumber *idNum = @(entryID);
                if ([seenEntryIDs containsObject:idNum]) {
                    IOObjectRelease(obj);
                    continue;
                }
                [seenEntryIDs addObject:idNum];
            }
            if (items.count < limit) {
                NSMutableDictionary<NSString *, NSString *> *dict =
                    [NSMutableDictionary dictionary];
                io_name_t entryName = {0};
                if (IORegistryEntryGetName(obj, entryName) == KERN_SUCCESS &&
                    entryName[0] != '\0') {
                    NSString *nsName = [NSString stringWithUTF8String:entryName];
                    if (nsName.length > 0) {
                        dict[@"_name"] = nsName;
                    }
                }
                io_name_t ioCls = {0};
                if (IOObjectGetClass(obj, ioCls) == KERN_SUCCESS && ioCls[0] != '\0') {
                    NSString *clsStr = [NSString stringWithUTF8String:ioCls];
                    if (clsStr.length > 0) {
                        dict[@"_class"] = clsStr;
                    }
                }
                for (NSString *k in keys) {
                    NSString *v = SIIORegistryPropertyOnEntry(obj, (__bridge CFStringRef)k);
                    if (v.length > 0) {
                        dict[k] = v;
                    }
                }
                NSString *mac = SIIORegistryMACOnEntry(obj);
                if (mac.length > 0) {
                    dict[@"_mac"] = mac;
                }
                [items addObject:dict];
            }
            IOObjectRelease(obj);
        }
        IOObjectRelease(iter);
    }
    return items;
}

#pragma mark - SIHardwareModel

@interface SIHardwareModel () {
    NSArray<SISidebarNode *> *_rootGroups;
    NSDictionary<NSString *, SISidebarNode *> *_nodesById;
    SIHardwareOverview *_hardwareOverview;
}
@end

@implementation SIHardwareModel

- (instancetype)init {
    self = [super init];
    if (self) {
        [self buildSidebarTree];
        [self refresh];
    }
    return self;
}

- (NSArray<SISidebarNode *> *)rootGroups {
    return _rootGroups;
}

- (SIHardwareOverview *)hardwareOverview {
    return _hardwareOverview;
}

- (SISidebarNode *)nodeWithIdentifier:(NSString *)identifier {
    if (!identifier) {
        return nil;
    }
    return _nodesById[identifier];
}

static SISidebarNode *SIMakeLeaf(NSString *ident, NSString *title) {
    return [[SISidebarNode alloc] initWithIdentifier:ident title:title isGroup:NO children:@[]];
}

- (void)buildSidebarTree {
    /* Exact sidebar order from GitHub Issue #142 comment #8120901632 */
    NSArray<SISidebarNode *> *hwChildren = @[
        SIMakeLeaf(@"hw.ata", @"ATA"),
        SIMakeLeaf(@"hw.applepay", @"Apple Pay"),
        SIMakeLeaf(@"hw.audio", @"Audio"),
        SIMakeLeaf(@"hw.bluetooth", @"Bluetooth"),
        SIMakeLeaf(@"hw.camera", @"Camera"),
        SIMakeLeaf(@"hw.cardreader", @"Card Reader"),
        SIMakeLeaf(@"hw.controller", @"Controller"),
        SIMakeLeaf(@"hw.diagnostics", @"Diagnostics"),
        SIMakeLeaf(@"hw.discburning", @"Disc Burning"),
        SIMakeLeaf(@"hw.ethernet", @"Ethernet Cards"),
        SIMakeLeaf(@"hw.fibrechannel", @"Fibre Channel"),
        SIMakeLeaf(@"hw.firewire", @"FireWire"),
        SIMakeLeaf(@"hw.graphics", @"Graphics/Displays"),
        SIMakeLeaf(@"hw.memory", @"Memory"),
        SIMakeLeaf(@"hw.nvme", @"NVMExpress"),
        SIMakeLeaf(@"hw.pci", @"PCI"),
        SIMakeLeaf(@"hw.parallelscsi", @"Parallel SCSI"),
        SIMakeLeaf(@"hw.power", @"Power"),
        SIMakeLeaf(@"hw.printers", @"Printers"),
        SIMakeLeaf(@"hw.sas", @"SAS"),
        SIMakeLeaf(@"hw.sata", @"SATA/SATA Express"),
        SIMakeLeaf(@"hw.spi", @"SPI"),
        SIMakeLeaf(@"hw.storage", @"Storage"),
        SIMakeLeaf(@"hw.thunderbolt", @"Thunderbolt"),
        SIMakeLeaf(@"hw.usb", @"USB"),
    ];

    NSArray<SISidebarNode *> *netChildren = @[
        SIMakeLeaf(@"net.firewall", @"Firewall"),
        SIMakeLeaf(@"net.locations", @"Locations"),
        SIMakeLeaf(@"net.volumes", @"Volumes"),
        SIMakeLeaf(@"net.wwan", @"WWAN"),
        SIMakeLeaf(@"net.wifi", @"Wi-Fi"),
    ];

    NSArray<SISidebarNode *> *swChildren = @[
        SIMakeLeaf(@"sw.accessibility", @"Accessibility"),
        SIMakeLeaf(@"sw.applications", @"Applications"),
        SIMakeLeaf(@"sw.components", @"Components"),
        SIMakeLeaf(@"sw.developer", @"Developer"),
        SIMakeLeaf(@"sw.disabled", @"Disabled Software"),
        SIMakeLeaf(@"sw.extensions", @"Extensions"),
        SIMakeLeaf(@"sw.fonts", @"Fonts"),
        SIMakeLeaf(@"sw.frameworks", @"Frameworks"),
        SIMakeLeaf(@"sw.installations", @"Installations"),
        SIMakeLeaf(@"sw.intl", @"Language & Region"),
        SIMakeLeaf(@"sw.legacy", @"Legacy Software"),
        SIMakeLeaf(@"sw.logs", @"Logs"),
        SIMakeLeaf(@"sw.managed", @"Managed Client"),
        SIMakeLeaf(@"sw.prefpanes", @"Preference Panes"),
        SIMakeLeaf(@"sw.printersoftware", @"Printer Software"),
        SIMakeLeaf(@"sw.profiles", @"Profiles"),
        SIMakeLeaf(@"sw.rawsupport", @"Raw Support"),
        SIMakeLeaf(@"sw.smartcards", @"SmartCards"),
        SIMakeLeaf(@"sw.startup", @"Startup Items"),
        SIMakeLeaf(@"sw.sync", @"Sync Services"),
    ];

    SISidebarNode *hwGroup = [[SISidebarNode alloc] initWithIdentifier:@"hardware"
                                                                 title:@"Hardware"
                                                               isGroup:YES
                                                              children:hwChildren];
    SISidebarNode *netGroup = [[SISidebarNode alloc] initWithIdentifier:@"network"
                                                                  title:@"Network"
                                                                isGroup:YES
                                                               children:netChildren];
    SISidebarNode *swGroup = [[SISidebarNode alloc] initWithIdentifier:@"software"
                                                                 title:@"Software"
                                                               isGroup:YES
                                                              children:swChildren];

    _rootGroups = @[ hwGroup, netGroup, swGroup ];

    NSMutableDictionary<NSString *, SISidebarNode *> *map = [NSMutableDictionary dictionary];
    for (SISidebarNode *g in _rootGroups) {
        map[g.identifier] = g;
        for (SISidebarNode *c in g.children) {
            map[c.identifier] = c;
        }
    }
    _nodesById = [map copy];
}

#pragma mark - Pure Formatting Helpers

+ (NSString *)deriveModelNameFromIdentifier:(NSString *)modelIdentifier
                                productName:(NSString *)productName
                               architecture:(NSString *)arch {
    if (productName.length > 0) {
        /* Compact Apple marketing names (e.g. "MacBook Air (13-inch, M4, 2025)")
         * to the family name shown by System Information; keep non-Mac SMBIOS
         * product names verbatim so the maker's full model stays readable. */
        if ([productName hasPrefix:@"Mac"]) {
            NSRange paren = [productName rangeOfString:@" ("];
            if (paren.location != NSNotFound && paren.location > 0) {
                return [productName substringToIndex:paren.location];
            }
        }
        return productName;
    }
    if (modelIdentifier.length > 0) {
        if ([modelIdentifier hasPrefix:@"MacBookPro"]) {
            return @"MacBook Pro";
        }
        if ([modelIdentifier hasPrefix:@"MacBookAir"]) {
            return @"MacBook Air";
        }
        if ([modelIdentifier hasPrefix:@"MacBook"]) {
            return @"MacBook";
        }
        if ([modelIdentifier hasPrefix:@"Macmini"]) {
            return @"Mac mini";
        }
        if ([modelIdentifier hasPrefix:@"MacPro"]) {
            return @"Mac Pro";
        }
        if ([modelIdentifier hasPrefix:@"iMacPro"]) {
            return @"iMac Pro";
        }
        if ([modelIdentifier hasPrefix:@"iMac"]) {
            return @"iMac";
        }
        if ([modelIdentifier hasPrefix:@"Xserve"]) {
            return @"Xserve";
        }
        if ([modelIdentifier hasPrefix:@"Mac"]) {
            return @"Mac";
        }
        return modelIdentifier;
    }
    if (arch.length > 0) {
        return [NSString stringWithFormat:@"Computer (%@)", arch];
    }
    return @"Computer";
}

+ (BOOL)isPortableForModelIdentifier:(NSString *)modelIdentifier
                           modelName:(NSString *)modelName
                          hasBattery:(BOOL)hasBattery {
    if (hasBattery) {
        return YES;
    }
    if (modelName.length > 0 &&
        [modelName rangeOfString:@"Book" options:NSCaseInsensitiveSearch].location != NSNotFound) {
        return YES;
    }
    if (modelIdentifier.length > 0 &&
        [modelIdentifier rangeOfString:@"Book" options:NSCaseInsensitiveSearch].location !=
            NSNotFound) {
        return YES;
    }
    return NO;
}

+ (NSString *)formatMemoryBytes:(uint64_t)bytes {
    /* RAM uses binary units (1024^3 = GB, 1024^2 = MB) as on macOS */
    if (bytes == 0) {
        return @"";
    }
    const uint64_t gib = 1024ULL * 1024ULL * 1024ULL;
    const uint64_t mib = 1024ULL * 1024ULL;
    if (bytes >= gib) {
        double gb = (double)bytes / (double)gib;
        double rounded = floor(gb + 0.5);
        if (fabs(gb - rounded) < 0.05) {
            return [NSString stringWithFormat:@"%.0f GB", rounded];
        }
        return [NSString stringWithFormat:@"%.2f GB", gb];
    }
    uint64_t mb = (bytes + (mib / 2)) / mib;
    return [NSString stringWithFormat:@"%llu MB", (unsigned long long)mb];
}

+ (NSString *)formatDecimalBytes:(uint64_t)bytes {
    /* Storage volumes/disks use decimal SI units (1000^4 = TB, 1000^3 = GB, 1000^2 = MB) as on macOS */
    if (bytes == 0) {
        return @"0 KB";
    }
    const double tb = 1000000000000.0;
    const double gb = 1000000000.0;
    const double mb = 1000000.0;
    const double kb = 1000.0;
    if ((double)bytes >= tb) {
        return [NSString stringWithFormat:@"%.2f TB", (double)bytes / tb];
    }
    if ((double)bytes >= gb) {
        return [NSString stringWithFormat:@"%.2f GB", (double)bytes / gb];
    }
    if ((double)bytes >= mb) {
        return [NSString stringWithFormat:@"%.1f MB", (double)bytes / mb];
    }
    return [NSString stringWithFormat:@"%.0f KB", (double)bytes / kb];
}

+ (NSString *)formatCacheBytes:(uint64_t)bytes {
    if (bytes == 0) {
        return @"";
    }
    const uint64_t mib = 1024ULL * 1024ULL;
    const uint64_t kib = 1024ULL;
    if (bytes >= mib && (bytes % mib) == 0) {
        return [NSString stringWithFormat:@"%llu MB", (unsigned long long)(bytes / mib)];
    }
    if (bytes >= mib) {
        double mb = (double)bytes / (double)mib;
        return [NSString stringWithFormat:@"%.1f MB", mb];
    }
    return [NSString stringWithFormat:@"%llu KB", (unsigned long long)(bytes / kib)];
}

+ (NSString *)formatProcessorSpeedHz:(uint64_t)hz {
    if (hz == 0) {
        return nil;
    }
    if (hz >= 1000000000ULL) {
        double ghz = (double)hz / 1000000000.0;
        int hundredths = (int)llround(ghz * 100.0);
        if ((hundredths % 10) == 0) {
            return [NSString stringWithFormat:@"%.1f GHz", (double)hundredths / 100.0];
        }
        return [NSString stringWithFormat:@"%.2f GHz", (double)hundredths / 100.0];
    }
    double mhz = (double)hz / 1000000.0;
    return [NSString stringWithFormat:@"%.0f MHz", mhz];
}

+ (NSString *)shortComputerNameFromHostname:(NSString *)hostname {
    if (hostname.length == 0) {
        return @"localhost";
    }
    NSString *trimmed = [hostname
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([trimmed hasSuffix:@".local"]) {
        trimmed = [trimmed substringToIndex:trimmed.length - 6];
    } else {
        NSRange dot = [trimmed rangeOfString:@"."];
        if (dot.location != NSNotFound && dot.location > 0) {
            trimmed = [trimmed substringToIndex:dot.location];
        }
    }
    return trimmed.length > 0 ? trimmed : @"localhost";
}

+ (NSString *)computerNameWithDynamicStoreName:(NSString *)dynamicName
                               preferencesName:(NSString *)prefsName
                                      hostname:(NSString *)hostname {
    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSString *prefs = [prefsName stringByTrimmingCharactersInSet:ws];
    NSString *dynamic = [dynamicName stringByTrimmingCharactersInSet:ws];
    /* A configured ComputerName in preferences wins; configd can publish
     * the raw hostname (localhost) in Setup:/System when no name is set. */
    if (prefs.length > 0) {
        return prefs;
    }
    if (dynamic.length > 0) {
        return dynamic;
    }
    return [self shortComputerNameFromHostname:hostname];
}

static NSString *SIDynamicStoreComputerName(void) {
    CFStringRef cfName = SCDynamicStoreCopyComputerName(NULL, NULL);
    if (cfName == NULL) {
        return nil;
    }
    NSString *name = [NSString stringWithString:(__bridge NSString *)cfName];
    CFRelease(cfName);
    return name;
}

static NSString *SIPreferencesComputerName(void) {
    SCPreferencesRef prefs = SCPreferencesCreate(NULL, CFSTR("System Information"), NULL);
    if (prefs == NULL) {
        return nil;
    }
    NSString *name = nil;
    CFPropertyListRef system = SCPreferencesPathGetValue(prefs, CFSTR("/System/System"));
    if (system != NULL && CFGetTypeID(system) == CFDictionaryGetTypeID()) {
        CFTypeRef value = CFDictionaryGetValue((CFDictionaryRef)system, CFSTR("ComputerName"));
        if (value != NULL && CFGetTypeID(value) == CFStringGetTypeID()) {
            name = [NSString stringWithString:(__bridge NSString *)value];
        }
    }
    CFRelease(prefs);
    return name;
}

+ (BOOL)isDisplayPCIClassCode:(uint32_t)classCode {
    /* PCI Base Class 0x03 is Display Controller (0x0300xx VGA, 0x0302xx 3D, 0x0380xx Other) */
    uint32_t baseClass = (classCode >> 16) & 0xFFu;
    return baseClass == 0x03u;
}

static NSString *SICleanCPUName(NSString *brand, int64_t physicalCores) {
    if (brand.length == 0) {
        return nil;
    }
    NSString *s = [brand stringByReplacingOccurrencesOfString:@"(R)" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"(TM)" withString:@""];
    s = [s stringByReplacingOccurrencesOfString:@"(tm)" withString:@""];
    NSRange atRange = [s rangeOfString:@" @ "];
    if (atRange.location != NSNotFound) {
        s = [s substringToIndex:atRange.location];
    }
    s = [s stringByReplacingOccurrencesOfString:@" CPU" withString:@""];
    while ([s rangeOfString:@"  "].location != NSNotFound) {
        s = [s stringByReplacingOccurrencesOfString:@"  " withString:@" "];
    }
    s = [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if ([s hasPrefix:@"Intel Core i3"] || [s hasPrefix:@"Intel Core i5"] ||
        [s hasPrefix:@"Intel Core i7"] || [s hasPrefix:@"Intel Core i9"]) {
        NSArray<NSString *> *parts = [s componentsSeparatedByString:@" "];
        if (parts.count >= 3) {
            NSString *tier = parts[2];
            NSRange dash = [tier rangeOfString:@"-"];
            if (dash.location != NSNotFound) {
                tier = [tier substringToIndex:dash.location];
            }
            NSString *base = [NSString stringWithFormat:@"Intel Core %@", tier];
            if (physicalCores > 1) {
                return [NSString stringWithFormat:@"%lld-Core %@", (long long)physicalCores, base];
            }
            return base;
        }
    }
    return s;
}

#pragma mark - Live Hardware Refresh

- (void)refresh {
    SIHardwareOverview *ov = [[SIHardwareOverview alloc] init];

    NSString *arch = SISysctlString("hw.machine");
    NSString *modelId = SISysctlString("hw.model");
    NSString *dtProductName =
        SIIORegistryPathStringProperty("IODeviceTree:/product", CFSTR("product-name"));

    io_service_t platform = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOPlatformExpertDevice"));
    NSString *ioModel = nil;
    NSString *serial = nil;
    NSString *uuid = nil;
    NSString *modelNumber = nil;
    NSString *regionInfo = nil;
    if (platform != IO_OBJECT_NULL) {
        ioModel = SIIORegistryPropertyOnEntry(platform, CFSTR("model"));
        serial = SIIORegistryPropertyOnEntry(platform, CFSTR("IOPlatformSerialNumber"));
        uuid = SIIORegistryPropertyOnEntry(platform, CFSTR("IOPlatformUUID"));
        modelNumber = SIIORegistryPropertyOnEntry(platform, CFSTR("model-number"));
        regionInfo = SIIORegistryPropertyOnEntry(platform, CFSTR("region-info"));
        if (!dtProductName) {
            dtProductName = SIIORegistryPropertyOnEntry(platform, CFSTR("product-name"));
        }
        IOObjectRelease(platform);
    }

    if (modelId.length == 0 && ioModel.length > 0) {
        modelId = ioModel;
    }
    ov.modelIdentifier = modelId ?: (arch ?: @"Unknown");
    ov.modelName = [SIHardwareModel deriveModelNameFromIdentifier:modelId
                                                      productName:dtProductName
                                                     architecture:arch];

    if (modelNumber.length > 0 && regionInfo.length > 0) {
        ov.modelNumber = [NSString stringWithFormat:@"%@%@", modelNumber, regionInfo];
    } else if (modelNumber.length > 0) {
        ov.modelNumber = modelNumber;
    }

    /* CPU / Chip / Cores */
    int64_t physCores = 0;
    int64_t logCores = 0;
    int64_t packages = 0;
    if (!SISysctlInt64("hw.physicalcpu", &physCores) || physCores <= 0) {
        if (!SISysctlInt64("hw.ncpu", &physCores) || physCores <= 0) {
            physCores = (int64_t)sysconf(_SC_NPROCESSORS_ONLN);
        }
    }
    if (!SISysctlInt64("hw.logicalcpu", &logCores) || logCores <= 0) {
        logCores = physCores;
    }
    if (!SISysctlInt64("hw.packages", &packages) || packages <= 0) {
        packages = 1;
    }

    NSString *brand = SISysctlString("machdep.cpu.brand_string");
    BOOL hasAppleBrand = (brand != nil && [brand hasPrefix:@"Apple "]);
    /* "Apple processor" is the kernel's generic MIDR implementor label (not a
     * marketed chip name); keep it as Chip but do not suppress PC-style rows
     * such as Number of Processors and L2 cache that have real sources. */
    BOOL genericAppleProcessor = (brand != nil && [brand isEqualToString:@"Apple processor"]);
    BOOL isAppleSilicon = hasAppleBrand && !genericAppleProcessor;
    if (hasAppleBrand) {
        ov.chipName = brand;
    } else if (brand.length > 0) {
        ov.processorName = SICleanCPUName(brand, physCores);
    } else if (arch.length > 0) {
        ov.processorName = arch;
    }

    int64_t nperf = 0;
    int64_t p0 = 0;
    int64_t p1 = 0;
    NSString *p0Name = SISysctlString("hw.perflevel0.name");
    NSString *p1Name = SISysctlString("hw.perflevel1.name");
    if (SISysctlInt64("hw.nperflevels", &nperf) && nperf >= 2 &&
        SISysctlInt64("hw.perflevel0.physicalcpu", &p0) &&
        SISysctlInt64("hw.perflevel1.physicalcpu", &p1) && p0 > 0 && p1 > 0 && p0Name.length > 0 &&
        p1Name.length > 0) {
        ov.totalNumberOfCores =
            [NSString stringWithFormat:@"%lld (%lld %@ and %lld %@)", (long long)physCores,
                                       (long long)p0, p0Name, (long long)p1, p1Name];
    } else if (physCores > 0) {
        ov.totalNumberOfCores = [NSString stringWithFormat:@"%lld", (long long)physCores];
    }

    uint64_t cpuHz = 0;
    if (!SISysctlUInt64("hw.cpufrequency", &cpuHz) || cpuHz == 0) {
        SISysctlUInt64("hw.cpufrequency_max", &cpuHz);
    }
    if (cpuHz > 0) {
        ov.processorSpeed = [SIHardwareModel formatProcessorSpeedHz:cpuHz];
    }

    uint64_t l2Bytes = 0;
    uint64_t l3Bytes = 0;
    if (!isAppleSilicon) {
        ov.numberOfProcessors = (NSInteger)packages;
        if (SISysctlUInt64("hw.l2cachesize", &l2Bytes) && l2Bytes > 0) {
            ov.l2CacheText = [SIHardwareModel formatCacheBytes:l2Bytes];
            ov.l2CacheLabel = @"L2 Cache (per Core):";
        }
        if (SISysctlUInt64("hw.l3cachesize", &l3Bytes) && l3Bytes > 0) {
            ov.l3CacheText = [SIHardwareModel formatCacheBytes:l3Bytes];
        }
        if (physCores > 0 && logCores > 0) {
            if (logCores > physCores) {
                ov.hyperThreadingStatus = @"Enabled";
            } else if ([arch isEqualToString:@"x86_64"] || [arch isEqualToString:@"i386"]) {
                ov.hyperThreadingStatus = @"Disabled";
            }
        }
    }

    uint64_t memBytes = 0;
    if (SISysctlUInt64("hw.memsize", &memBytes) && memBytes > 0) {
        ov.memoryText = [SIHardwareModel formatMemoryBytes:memBytes];
    }

    NSString *romVersion = SIIORegistryPathStringProperty("IODeviceTree:/rom", CFSTR("version"));
    NSString *sysFwVersion =
        SIIORegistryPathStringProperty("IODeviceTree:/chosen", CFSTR("system-firmware-version"));
    if (sysFwVersion.length == 0) {
        sysFwVersion =
            SIIORegistryPathStringProperty("IODeviceTree:/chosen", CFSTR("firmware-version"));
    }
    if (romVersion.length > 0) {
        ov.firmwareLabel = @"Boot ROM Version:";
        ov.firmwareVersion = romVersion;
    } else if (sysFwVersion.length > 0) {
        ov.firmwareLabel = @"System Firmware Version:";
        ov.firmwareVersion = sysFwVersion;
    }

    /* Hardware UUID comes strictly from IOPlatformExpertDevice IOPlatformUUID (never kern.uuid) */
    ov.serialNumber = serial;
    ov.hardwareUUID = uuid;

    NSString *hostname = SISysctlString("kern.hostname");
    NSString *dynamicName = SIDynamicStoreComputerName();
    NSString *prefsName = SIPreferencesComputerName();
    ov.computerName = [SIHardwareModel computerNameWithDynamicStoreName:dynamicName
                                                        preferencesName:prefsName
                                                               hostname:hostname];

    BOOL hasBattery = (SIIOServiceCountForClass("IOPMPowerSource") > 0 ||
                       SIIOServiceCountForClass("AppleSmartBattery") > 0);
    ov.isPortable = [SIHardwareModel isPortableForModelIdentifier:ov.modelIdentifier
                                                        modelName:ov.modelName
                                                       hasBattery:hasBattery];

    _hardwareOverview = ov;
    EDEN_LOG_INFO("SystemInformation", "Refreshed hardware: model=%s (%s), cores=%s, mem=%s",
                  ov.modelName.UTF8String, ov.modelIdentifier.UTF8String,
                  ov.totalNumberOfCores.UTF8String ?: "?", ov.memoryText.UTF8String ?: "?");
}

#pragma mark - Per-Section Real Data Queries

static SIDetailSection *SIMakeEmptySection(NSString *message) {
    return [[SIDetailSection alloc] initWithHeading:nil fields:@[] emptyMessage:message];
}

- (NSArray<SIDetailSection *> *)graphicsSections {
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];

    /* 1. Match PCI display controller strictly by PCI display class-code (0x03xxxx) */
    NSString *gpuModel = nil;
    NSString *gpuBus = nil;
    uint32_t gpuVendor = 0;
    uint32_t gpuDevice = 0;
    uint32_t gpuCores = 0;

    CFMutableDictionaryRef pciMatch = IOServiceMatching("IOPCIDevice");
    io_iterator_t pciIter = IO_OBJECT_NULL;
    if (pciMatch &&
        IOServiceGetMatchingServices(kIOMasterPortDefault, pciMatch, &pciIter) == KERN_SUCCESS &&
        pciIter != IO_OBJECT_NULL) {
        io_object_t dev = IO_OBJECT_NULL;
        while ((dev = IOIteratorNext(pciIter)) != IO_OBJECT_NULL) {
            uint32_t classCode = 0;
            if (SIIORegistryUInt32OnEntry(dev, CFSTR("class-code"), &classCode) &&
                [SIHardwareModel isDisplayPCIClassCode:classCode]) {
                gpuModel = SIIORegistryPropertyOnEntry(dev, CFSTR("model"));
                SIIORegistryUInt32OnEntry(dev, CFSTR("vendor-id"), &gpuVendor);
                SIIORegistryUInt32OnEntry(dev, CFSTR("device-id"), &gpuDevice);
                if (gpuModel.length == 0 ||
                    [gpuModel caseInsensitiveCompare:@"IOPCIDevice"] == NSOrderedSame) {
                    gpuModel = nil;
                    io_name_t nm = {0};
                    if (IORegistryEntryGetName(dev, nm) == KERN_SUCCESS && nm[0] != '\0') {
                        NSString *cand = [NSString stringWithUTF8String:nm];
                        if (cand.length > 0 &&
                            [cand caseInsensitiveCompare:@"IOPCIDevice"] != NSOrderedSame) {
                            gpuModel = cand;
                        }
                    }
                }
                if (gpuModel.length == 0) {
                    gpuModel =
                        (gpuVendor > 0 || gpuDevice > 0)
                            ? [NSString stringWithFormat:@"0x%04x:0x%04x", gpuVendor, gpuDevice]
                            : @"Display";
                }
                gpuBus = @"PCIe";
                IOObjectRelease(dev);
                break;
            }
            IOObjectRelease(dev);
        }
        IOObjectRelease(pciIter);
    }

    /* 2. Check IOAccelerator (Apple Silicon AGX / integrated GPU) if no PCI display device matched */
    if (gpuModel.length == 0) {
        CFMutableDictionaryRef accMatch = IOServiceMatching("IOAccelerator");
        io_iterator_t accIter = IO_OBJECT_NULL;
        if (accMatch &&
            IOServiceGetMatchingServices(kIOMasterPortDefault, accMatch, &accIter) ==
                KERN_SUCCESS &&
            accIter != IO_OBJECT_NULL) {
            io_object_t acc = IOIteratorNext(accIter);
            if (acc != IO_OBJECT_NULL) {
                gpuModel = SIIORegistryPropertyOnEntry(acc, CFSTR("model"));
                SIIORegistryUInt32OnEntry(acc, CFSTR("vendor-id"), &gpuVendor);
                SIIORegistryUInt32OnEntry(acc, CFSTR("gpu-core-count"), &gpuCores);
                gpuBus = @"Built-In";
                IOObjectRelease(acc);
            }
            IOObjectRelease(accIter);
        }
    }

    if (gpuModel.length > 0) {
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Chipset Model:" value:gpuModel]];
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Type:" value:@"GPU"]];
        if (gpuBus.length > 0) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Bus:" value:gpuBus]];
        }
        if (gpuCores > 0) {
            [fields addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Total Number of Cores:"
                                          value:[NSString stringWithFormat:@"%u", gpuCores]]];
        }
        if (gpuVendor > 0) {
            [fields addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Vendor ID:"
                                          value:[NSString stringWithFormat:@"0x%04x", gpuVendor]]];
        }
        if (gpuDevice > 0) {
            [fields addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Device ID:"
                                          value:[NSString stringWithFormat:@"0x%04x", gpuDevice]]];
        }
    }

    size_t pxW = 0;
    size_t pxH = 0;
    double ptW = 0.0;
    double ptH = 0.0;
    BOOL haveKnownUIScale = NO;
    NSScreen *mainScreen = [NSScreen mainScreen];
    if (mainScreen != nil && mainScreen.frame.size.width > 0.0 &&
        mainScreen.frame.size.height > 0.0 && mainScreen.backingScaleFactor >= 1.0) {
        double scale = (double)mainScreen.backingScaleFactor;
        ptW = (double)mainScreen.frame.size.width;
        ptH = (double)mainScreen.frame.size.height;
        pxW = (size_t)llround(ptW * scale);
        pxH = (size_t)llround(ptH * scale);
        haveKnownUIScale = YES;
    } else {
        CGDirectDisplayID mainDisp = CGMainDisplayID();
        CGDisplayModeRef mode = CGDisplayCopyDisplayMode(mainDisp);
        if (mode != NULL) {
            pxW = CGDisplayModeGetPixelWidth(mode);
            pxH = CGDisplayModeGetPixelHeight(mode);
            size_t modeW = CGDisplayModeGetWidth(mode);
            size_t modeH = CGDisplayModeGetHeight(mode);
            if (modeW > 0 && modeH > 0 && pxW > 0 && pxH > 0 && (pxW != modeW || pxH != modeH)) {
                ptW = (double)modeW;
                ptH = (double)modeH;
                haveKnownUIScale = YES;
            }
            CGDisplayModeRelease(mode);
        }
        if (pxW == 0 || pxH == 0) {
            pxW = CGDisplayPixelsWide(mainDisp);
            pxH = CGDisplayPixelsHigh(mainDisp);
        }
        if (!haveKnownUIScale && pxW > 0 && pxH > 0) {
            const char *envScale = getenv("EDEN_BACKING_SCALE");
            if (!envScale || !*envScale) {
                envScale = getenv("EDEN_HIDPI");
            }
            double s = (envScale && *envScale) ? atof(envScale) : 0.0;
            if (s >= 1.0 && s <= 4.0) {
                ptW = (double)pxW / s;
                ptH = (double)pxH / s;
                haveKnownUIScale = YES;
            }
        }
    }
    if (pxW > 0 && pxH > 0) {
        NSString *res =
            [NSString stringWithFormat:@"%lu x %lu", (unsigned long)pxW, (unsigned long)pxH];
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Resolution:" value:res]];
    }
    if (haveKnownUIScale && ptW > 0.0 && ptH > 0.0) {
        NSString *uiLooks = [NSString stringWithFormat:@"%.0f x %.0f", ptW, ptH];
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"UI Looks like:" value:uiLooks]];
    }
    if (pxW > 0 || gpuModel.length > 0) {
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Main Display:" value:@"Yes"]];
    }

    if (fields.count > 0) {
        NSString *heading = gpuModel.length > 0 ? [NSString stringWithFormat:@"%@:", gpuModel]
                                                : @"Graphics/Displays:";
        [sections addObject:[[SIDetailSection alloc] initWithHeading:heading
                                                              fields:fields
                                                        emptyMessage:nil]];
    } else {
        [sections
            addObject:SIMakeEmptySection(@"No graphics or display information is available.")];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)memorySections {
    uint64_t memBytes = 0;
    NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
    if (SISysctlUInt64("hw.memsize", &memBytes) && memBytes > 0) {
        [fields addObject:[[SIFieldPair alloc]
                              initWithLabel:@"Physical Memory:"
                                      value:[SIHardwareModel formatMemoryBytes:memBytes]]];
    }
    uint64_t pageSize = 0;
    if (SISysctlUInt64("hw.pagesize", &pageSize) && pageSize > 0) {
        [fields
            addObject:[[SIFieldPair alloc]
                          initWithLabel:@"Page Size:"
                                  value:[NSString stringWithFormat:@"%llu bytes",
                                                                   (unsigned long long)pageSize]]];
    }
    if (fields.count == 0) {
        return @[ SIMakeEmptySection(@"Memory information is unavailable.") ];
    }
    return @[ [[SIDetailSection alloc] initWithHeading:@"Memory Overview:"
                                                fields:fields
                                          emptyMessage:nil] ];
}

- (NSArray<SIDetailSection *> *)storageSections {
    struct statfs *mounts = NULL;
    int count = getmntinfo(&mounts, MNT_NOWAIT);
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    for (int i = 0; i < count; i++) {
        const char *fstype = mounts[i].f_fstypename;
        const char *mnton = mounts[i].f_mntonname;
        const char *mntfrom = mounts[i].f_mntfromname;
        if ((mounts[i].f_flags & MNT_LOCAL) == 0 || strcmp(fstype, "devfs") == 0 ||
            strcmp(fstype, "autofs") == 0 || strcmp(fstype, "procfs") == 0 ||
            strcmp(fstype, "fdescfs") == 0) {
            continue;
        }
        BOOL isDevNode = (strncmp(mntfrom, "/dev/", 5) == 0);
        BOOL isRootMount = (strcmp(mnton, "/") == 0 || strcmp(mntfrom, "root_device") == 0);
        if (!isDevNode && !isRootMount) {
            continue;
        }
        uint64_t total = (uint64_t)mounts[i].f_blocks * (uint64_t)mounts[i].f_bsize;
        uint64_t avail = (uint64_t)mounts[i].f_bavail * (uint64_t)mounts[i].f_bsize;
        if (total == 0) {
            continue;
        }
        const char *bsdName = isDevNode ? (mntfrom + 5) : mntfrom;
        NSString *heading = [NSString stringWithFormat:@"%s:", mnton];
        NSArray<SIFieldPair *> *fields = @[
            [[SIFieldPair alloc] initWithLabel:@"Capacity:"
                                         value:[SIHardwareModel formatDecimalBytes:total]],
            [[SIFieldPair alloc] initWithLabel:@"Available:"
                                         value:[SIHardwareModel formatDecimalBytes:avail]],
            [[SIFieldPair alloc] initWithLabel:@"File System:"
                                         value:[NSString stringWithUTF8String:fstype] ?: @""],
            [[SIFieldPair alloc] initWithLabel:@"BSD Name:"
                                         value:[NSString stringWithUTF8String:bsdName] ?: @""],
            [[SIFieldPair alloc] initWithLabel:@"Mount Point:"
                                         value:[NSString stringWithUTF8String:mnton] ?: @""],
        ];
        [sections addObject:[[SIDetailSection alloc] initWithHeading:heading
                                                              fields:fields
                                                        emptyMessage:nil]];
    }
    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No mounted storage volumes were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)audioSections {
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];

    /* 1. CoreAudio HAL device enumeration */
    AudioObjectPropertyAddress devsAddr = {kAudioHardwarePropertyDevices,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
    UInt32 sz = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &devsAddr, 0, NULL, &sz) ==
            noErr &&
        sz >= sizeof(AudioDeviceID)) {
        UInt32 count = sz / sizeof(AudioDeviceID);
        AudioDeviceID *ids = (AudioDeviceID *)calloc(count, sizeof(AudioDeviceID));
        if (ids) {
            if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &devsAddr, 0, NULL, &sz,
                                           ids) == noErr) {
                for (UInt32 i = 0; i < count; i++) {
                    CFStringRef cfName = NULL;
                    CFStringRef cfMfg = NULL;
                    UInt32 nsz = sizeof(cfName);
                    UInt32 msz = sizeof(cfMfg);
                    AudioObjectPropertyAddress na = {kAudioObjectPropertyName,
                                                     kAudioObjectPropertyScopeGlobal,
                                                     kAudioObjectPropertyElementMain};
                    AudioObjectPropertyAddress ma = {kAudioObjectPropertyManufacturer,
                                                     kAudioObjectPropertyScopeGlobal,
                                                     kAudioObjectPropertyElementMain};
                    NSString *name = nil;
                    NSString *mfg = nil;
                    if (AudioObjectGetPropertyData(ids[i], &na, 0, NULL, &nsz, &cfName) == noErr &&
                        cfName) {
                        name = [(__bridge NSString *)cfName copy];
                        CFRelease(cfName);
                    }
                    if (AudioObjectGetPropertyData(ids[i], &ma, 0, NULL, &msz, &cfMfg) == noErr &&
                        cfMfg) {
                        mfg = [(__bridge NSString *)cfMfg copy];
                        CFRelease(cfMfg);
                    }
                    Float64 rate = 0.0;
                    UInt32 rsz = sizeof(rate);
                    AudioObjectPropertyAddress ra = {kAudioDevicePropertyNominalSampleRate,
                                                     kAudioObjectPropertyScopeGlobal,
                                                     kAudioObjectPropertyElementMain};
                    AudioObjectGetPropertyData(ids[i], &ra, 0, NULL, &rsz, &rate);

                    NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
                    if (mfg.length > 0) {
                        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Manufacturer:"
                                                                       value:mfg]];
                    }
                    if (rate > 0.0) {
                        [fields
                            addObject:[[SIFieldPair alloc]
                                          initWithLabel:@"Current SampleRate:"
                                                  value:[NSString stringWithFormat:@"%.0f", rate]]];
                    }
                    NSString *title = name.length > 0
                                          ? [NSString stringWithFormat:@"%@:", name]
                                          : [NSString stringWithFormat:@"Audio Device %u:", i + 1];
                    [sections addObject:[[SIDetailSection alloc] initWithHeading:title
                                                                          fields:fields
                                                                    emptyMessage:nil]];
                }
            }
            free(ids);
        }
    }

    /* 2. IOKit IOAudio2Device / AppleEmbeddedAudioDevice / IOAudioDevice / IOAudioEngine */
    if (sections.count == 0) {
        NSArray<NSDictionary<NSString *, NSString *> *> *ioDevs = SIIOServicesSummaryForClasses(
            @[ @"AppleEmbeddedAudioDevice", @"IOAudio2Device", @"IOAudioDevice", @"IOAudioEngine" ],
            @[ @"device name", @"device manufacturer", @"IOAudioEngineDescription", @"model" ], 24);
        NSMutableSet<NSString *> *seenNames = [NSMutableSet set];
        for (NSDictionary<NSString *, NSString *> *d in ioDevs) {
            NSString *devName =
                d[@"device name"] ?: d[@"IOAudioEngineDescription"] ?: d[@"model"] ?: d[@"_name"];
            if (devName.length == 0 || [seenNames containsObject:devName]) {
                continue;
            }
            [seenNames addObject:devName];
            NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
            NSString *mfg = d[@"device manufacturer"];
            if (mfg.length > 0) {
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Manufacturer:" value:mfg]];
            }
            if (d[@"_class"].length > 0) {
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Driver:"
                                                               value:d[@"_class"]]];
            }
            [sections addObject:[[SIDetailSection alloc]
                                    initWithHeading:[NSString stringWithFormat:@"%@:", devName]
                                             fields:fields
                                       emptyMessage:nil]];
        }
    }

    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No audio devices were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)wifiSections {
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    NSMutableSet<NSString *> *seenIfs = [NSMutableSet set];

    /* 1. CoreWLAN interfaces when accessible */
    CWWiFiClient *client = [CWWiFiClient sharedWiFiClient];
    NSArray<CWInterface *> *cwIfs = client ? [client interfaces] : nil;
    for (CWInterface *iface in cwIfs) {
        NSString *bsd = iface.interfaceName;
        if (bsd.length == 0 || [seenIfs containsObject:bsd]) {
            continue;
        }
        [seenIfs addObject:bsd];
        NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Card Type:" value:@"Wi-Fi"]];
        NSString *mac = [iface hardwareAddress];
        if (mac.length > 0) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"MAC Address:" value:mac]];
        }
        NSString *status =
            [iface powerOn] ? ([iface ssid].length > 0 ? @"Connected" : @"On") : @"Off";
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Status:" value:status]];
        [sections addObject:[[SIDetailSection alloc]
                                initWithHeading:[NSString stringWithFormat:@"%@:", bsd]
                                         fields:fields
                                   emptyMessage:nil]];
    }

    /* 2. IOKit IOUserNetworkWLAN (Apple Silicon DriverKit Wi-Fi) and IO80211Controller */
    if (sections.count == 0) {
        NSArray<NSString *> *wlanClasses = @[ @"IOUserNetworkWLAN", @"IO80211Controller" ];
        for (NSString *cls in wlanClasses) {
            CFMutableDictionaryRef match = IOServiceMatching(cls.UTF8String);
            io_iterator_t iter = IO_OBJECT_NULL;
            if (!match ||
                IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) != KERN_SUCCESS ||
                iter == IO_OBJECT_NULL) {
                continue;
            }
            io_object_t obj = IO_OBJECT_NULL;
            while ((obj = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
                /* Skip secondary virtual APSTA/Proximity/LowLatency interfaces when primary exists */
                NSString *virtRole =
                    SIIORegistryPropertyOnEntry(obj, CFSTR("IO80211VirtualInterfaceRole"));
                if (virtRole.length > 0) {
                    IOObjectRelease(obj);
                    continue;
                }
                NSString *prefix = SIIORegistryPropertyOnEntry(obj, CFSTR("IOInterfaceNamePrefix"));
                NSString *unit = SIIORegistryPropertyOnEntry(obj, CFSTR("IOInterfaceUnit"));
                NSString *bsd = SIIORegistryPropertyOnEntry(obj, CFSTR("BSD Name"));
                if (bsd.length == 0 && prefix.length > 0 && unit.length > 0) {
                    bsd = [NSString stringWithFormat:@"%@%@", prefix, unit];
                }
                if (bsd.length == 0) {
                    io_iterator_t childIter = IO_OBJECT_NULL;
                    if (IORegistryEntryGetChildIterator(obj, kIOServicePlane, &childIter) ==
                        KERN_SUCCESS) {
                        io_object_t child = IO_OBJECT_NULL;
                        while ((child = IOIteratorNext(childIter)) != IO_OBJECT_NULL) {
                            bsd = SIIORegistryPropertyOnEntry(child, CFSTR("BSD Name"));
                            IOObjectRelease(child);
                            if (bsd.length > 0) {
                                break;
                            }
                        }
                        IOObjectRelease(childIter);
                    }
                }
                if (bsd.length == 0) {
                    bsd = @"Wi-Fi";
                }
                if ([seenIfs containsObject:bsd]) {
                    IOObjectRelease(obj);
                    continue;
                }
                [seenIfs addObject:bsd];

                NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Card Type:" value:@"Wi-Fi"]];
                NSString *mac = SIIORegistryMACOnEntry(obj);
                if (mac.length > 0) {
                    [fields addObject:[[SIFieldPair alloc] initWithLabel:@"MAC Address:"
                                                                   value:mac]];
                }
                NSString *country = SIIORegistryPropertyOnEntry(obj, CFSTR("IO80211CountryCode"));
                if (country.length > 0) {
                    [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Country Code:"
                                                                   value:country]];
                }
                NSString *bundle = SIIORegistryPropertyOnEntry(obj, CFSTR("CFBundleIdentifier"));
                if (bundle.length > 0) {
                    [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Driver:" value:bundle]];
                }
                [sections addObject:[[SIDetailSection alloc]
                                        initWithHeading:[NSString stringWithFormat:@"%@:", bsd]
                                                 fields:fields
                                           emptyMessage:nil]];
                IOObjectRelease(obj);
            }
            IOObjectRelease(iter);
        }
    }

    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No Wi-Fi interfaces were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)usbSections {
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];

    /* Connected USB devices */
    NSArray<NSDictionary<NSString *, NSString *> *> *devs = SIIOServicesSummaryForClasses(
        @[ @"IOUSBHostDevice" ],
        @[ @"USB Product Name", @"USB Vendor Name", @"idVendor", @"idProduct", @"locationID" ], 32);
    for (NSDictionary<NSString *, NSString *> *d in devs) {
        NSString *title = d[@"USB Product Name"] ?: d[@"_name"] ?: @"USB Device";
        NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
        if (d[@"USB Vendor Name"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Manufacturer:"
                                                           value:d[@"USB Vendor Name"]]];
        }
        if (d[@"idProduct"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Product ID:"
                                                           value:d[@"idProduct"]]];
        }
        if (d[@"idVendor"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Vendor ID:"
                                                           value:d[@"idVendor"]]];
        }
        if (d[@"locationID"]) {
            uint32_t loc = (uint32_t)[d[@"locationID"] longLongValue];
            [fields addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Location ID:"
                                          value:[NSString stringWithFormat:@"0x%08x", loc]]];
        }
        [sections addObject:[[SIDetailSection alloc]
                                initWithHeading:[NSString stringWithFormat:@"%@:", title]
                                         fields:fields
                                   emptyMessage:nil]];
    }

    /* USB Host Controllers / Buses (matching system_profiler SPUSBHostDataType) */
    NSArray<NSDictionary<NSString *, NSString *> *> *buses = SIIOServicesSummaryForClasses(
        @[ @"AppleUSBHostController", @"IOUSBHostController" ],
        @[ @"UsbHostControllerProtocolRevision", @"locationID", @"IOClass" ], 16);
    for (NSDictionary<NSString *, NSString *> *b in buses) {
        NSString *rev = b[@"UsbHostControllerProtocolRevision"];
        NSString *busTitle =
            rev.length > 0 ? [NSString stringWithFormat:@"USB %@ Bus", rev] : @"USB Bus";
        NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
        if (b[@"locationID"]) {
            uint32_t loc = (uint32_t)[b[@"locationID"] longLongValue];
            [fields addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Location ID:"
                                          value:[NSString stringWithFormat:@"0x%08x", loc]]];
        }
        NSString *driver = b[@"IOClass"] ?: b[@"_class"];
        if (driver.length > 0) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Host Controller Driver:"
                                                           value:driver]];
        }
        [sections addObject:[[SIDetailSection alloc]
                                initWithHeading:[NSString stringWithFormat:@"%@:", busTitle]
                                         fields:fields
                                   emptyMessage:nil]];
    }

    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No USB buses or devices were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)bluetoothSections {
    NSArray<NSDictionary<NSString *, NSString *> *> *items = SIIOServicesSummaryForClasses(
        @[ @"IOBluetoothHCIController", @"AppleBluetoothModule" ],
        @[ @"Built-In", @"BluetoothTransportConnected", @"CFBundleIdentifier", @"IOClass" ], 8);
    if (items.count == 0) {
        return @[ SIMakeEmptySection(@"No Bluetooth controller was found.") ];
    }
    NSDictionary<NSString *, NSString *> *first = items.firstObject;
    NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
    NSString *driver = first[@"IOClass"] ?: first[@"_class"] ?: @"IOBluetoothHCIController";
    [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Controller:" value:driver]];
    if (first[@"Built-In"]) {
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Built-In:"
                                                       value:first[@"Built-In"]]];
    }
    if (first[@"BluetoothTransportConnected"]) {
        [fields
            addObject:[[SIFieldPair alloc] initWithLabel:@"Transport Connected:"
                                                   value:first[@"BluetoothTransportConnected"]]];
    }
    return @[ [[SIDetailSection alloc] initWithHeading:@"Bluetooth Controller:"
                                                fields:fields
                                          emptyMessage:nil] ];
}

- (NSArray<SIDetailSection *> *)powerSections {
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    NSArray<NSDictionary<NSString *, NSString *> *> *bats = SIIOServicesSummaryForClasses(
        @[ @"AppleSmartBattery", @"IOPMPowerSource" ],
        @[
            @"DeviceName", @"CycleCount", @"CurrentCapacity", @"MaxCapacity", @"IsCharging",
            @"ExternalConnected", @"FullyCharged", @"BatteryInstalled"
        ],
        4);
    for (NSDictionary<NSString *, NSString *> *b in bats) {
        if ([b[@"BatteryInstalled"] isEqualToString:@"No"]) {
            continue;
        }
        NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
        if (b[@"DeviceName"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Device Name:"
                                                           value:b[@"DeviceName"]]];
        }
        if (b[@"CurrentCapacity"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"State of Charge (%):"
                                                           value:b[@"CurrentCapacity"]]];
        }
        if (b[@"FullyCharged"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Fully Charged:"
                                                           value:b[@"FullyCharged"]]];
        }
        if (b[@"IsCharging"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Charging:"
                                                           value:b[@"IsCharging"]]];
        }
        if (b[@"CycleCount"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Cycle Count:"
                                                           value:b[@"CycleCount"]]];
        }
        if (b[@"ExternalConnected"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"AC Charger Connected:"
                                                           value:b[@"ExternalConnected"]]];
        }
        if (fields.count > 0) {
            [sections addObject:[[SIDetailSection alloc] initWithHeading:@"Battery Information:"
                                                                  fields:fields
                                                            emptyMessage:nil]];
            break;
        }
    }
    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"Power information is unavailable.") ];
    }
    return sections;
}

static NSString *SIPCIDeviceTypeForClassCode(uint32_t classCode) {
    uint32_t baseSub = (classCode >> 8) & 0xFFFFu;
    uint32_t base = (classCode >> 16) & 0xFFu;
    if (baseSub == 0x0106u) {
        return @"SATA Controller";
    }
    if (baseSub == 0x0108u) {
        return @"NVMExpress Controller";
    }
    if (baseSub == 0x0200u) {
        return @"Ethernet Controller";
    }
    if (baseSub == 0x0280u) {
        return @"Network Controller";
    }
    if (base == 0x03u) {
        return @"Display Controller";
    }
    if (baseSub == 0x0401u || baseSub == 0x0403u) {
        return @"Audio Device";
    }
    if (baseSub == 0x0C03u) {
        return @"USB Controller";
    }
    if (base == 0x06u) {
        return @"Bridge";
    }
    if (base == 0x01u) {
        return @"Storage Controller";
    }
    return @"PCI Device";
}

static NSString *SIPCIDeviceTitleOnEntry(io_object_t dev, uint32_t vendorId, uint32_t deviceId,
                                         NSString *fallbackType) {
    NSString *model = SIIORegistryPropertyOnEntry(dev, CFSTR("model"));
    if (model.length > 0 && [model caseInsensitiveCompare:@"IOPCIDevice"] != NSOrderedSame) {
        return model;
    }
    io_name_t nm = {0};
    if (IORegistryEntryGetName(dev, nm) == KERN_SUCCESS && nm[0] != '\0') {
        NSString *cand = [NSString stringWithUTF8String:nm];
        if (cand.length > 0 && [cand caseInsensitiveCompare:@"IOPCIDevice"] != NSOrderedSame) {
            return cand;
        }
    }
    if (vendorId > 0 || deviceId > 0) {
        return [NSString stringWithFormat:@"%@ (0x%04x:0x%04x)", fallbackType ?: @"PCI Device",
                                          vendorId, deviceId];
    }
    return fallbackType ?: @"PCI Device";
}

static void SIIORegistryFindChildNetworkInfo(io_object_t entry, int depth, NSString **outBSD,
                                             NSString **outMAC) {
    if (depth > 4) {
        return;
    }
    if (outMAC && (*outMAC).length == 0) {
        NSString *m = SIIORegistryMACOnEntry(entry);
        if (m.length > 0) {
            *outMAC = m;
        }
    }
    if (outBSD && (*outBSD).length == 0) {
        NSString *b = SIIORegistryPropertyOnEntry(entry, CFSTR("BSD Name"));
        if (b.length > 0) {
            *outBSD = b;
        }
    }
    if ((!outBSD || (*outBSD).length > 0) && (!outMAC || (*outMAC).length > 0)) {
        return;
    }
    io_iterator_t childIter = IO_OBJECT_NULL;
    if (IORegistryEntryGetChildIterator(entry, kIOServicePlane, &childIter) == KERN_SUCCESS) {
        io_object_t child = IO_OBJECT_NULL;
        while ((child = IOIteratorNext(childIter)) != IO_OBJECT_NULL) {
            SIIORegistryFindChildNetworkInfo(child, depth + 1, outBSD, outMAC);
            IOObjectRelease(child);
            if ((!outBSD || (*outBSD).length > 0) && (!outMAC || (*outMAC).length > 0)) {
                break;
            }
        }
        IOObjectRelease(childIter);
    }
}

- (NSArray<SIDetailSection *> *)pciSections {
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    CFMutableDictionaryRef match = IOServiceMatching("IOPCIDevice");
    io_iterator_t iter = IO_OBJECT_NULL;
    if (match && IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) == KERN_SUCCESS &&
        iter != IO_OBJECT_NULL) {
        io_object_t dev = IO_OBJECT_NULL;
        while ((dev = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            uint32_t vendorId = 0;
            uint32_t deviceId = 0;
            uint32_t classCode = 0;
            SIIORegistryUInt32OnEntry(dev, CFSTR("vendor-id"), &vendorId);
            SIIORegistryUInt32OnEntry(dev, CFSTR("device-id"), &deviceId);
            SIIORegistryUInt32OnEntry(dev, CFSTR("class-code"), &classCode);
            NSString *typeStr = SIPCIDeviceTypeForClassCode(classCode);
            NSString *title = SIPCIDeviceTitleOnEntry(dev, vendorId, deviceId, typeStr);
            NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Type:" value:typeStr]];
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Bus:" value:@"PCI"]];
            if (vendorId > 0) {
                [fields
                    addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Vendor ID:"
                                          value:[NSString stringWithFormat:@"0x%04x", vendorId]]];
            }
            if (deviceId > 0) {
                [fields
                    addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Device ID:"
                                          value:[NSString stringWithFormat:@"0x%04x", deviceId]]];
            }
            if (classCode > 0) {
                [fields
                    addObject:[[SIFieldPair alloc]
                                  initWithLabel:@"Class Code:"
                                          value:[NSString stringWithFormat:@"0x%06x",
                                                                           classCode & 0xFFFFFFu]]];
            }
            NSString *bsd = nil;
            NSString *mac = nil;
            SIIORegistryFindChildNetworkInfo(dev, 0, &bsd, &mac);
            if (bsd.length > 0) {
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"BSD Name:" value:bsd]];
            }
            [sections addObject:[[SIDetailSection alloc]
                                    initWithHeading:[NSString stringWithFormat:@"%@:", title]
                                             fields:fields
                                       emptyMessage:nil]];
            IOObjectRelease(dev);
        }
        IOObjectRelease(iter);
    }
    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No PCI cards or devices were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)sataSections {
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    NSMutableSet<NSNumber *> *seenPCIEntryIDs = [NSMutableSet set];
    CFMutableDictionaryRef pciMatch = IOServiceMatching("IOPCIDevice");
    io_iterator_t pciIter = IO_OBJECT_NULL;
    if (pciMatch &&
        IOServiceGetMatchingServices(kIOMasterPortDefault, pciMatch, &pciIter) == KERN_SUCCESS &&
        pciIter != IO_OBJECT_NULL) {
        io_object_t dev = IO_OBJECT_NULL;
        while ((dev = IOIteratorNext(pciIter)) != IO_OBJECT_NULL) {
            uint32_t classCode = 0;
            if (SIIORegistryUInt32OnEntry(dev, CFSTR("class-code"), &classCode) &&
                ((classCode >> 8) & 0xFFFFu) == 0x0106u) {
                uint64_t entryId = 0;
                if (IORegistryEntryGetRegistryEntryID(dev, &entryId) == KERN_SUCCESS &&
                    entryId != 0) {
                    [seenPCIEntryIDs addObject:@(entryId)];
                }
                uint32_t vendorId = 0;
                uint32_t deviceId = 0;
                SIIORegistryUInt32OnEntry(dev, CFSTR("vendor-id"), &vendorId);
                SIIORegistryUInt32OnEntry(dev, CFSTR("device-id"), &deviceId);
                NSString *title =
                    SIPCIDeviceTitleOnEntry(dev, vendorId, deviceId, @"SATA Controller");
                NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Type:"
                                                               value:@"SATA Controller"]];
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Bus:" value:@"PCI"]];
                if (vendorId > 0) {
                    [fields addObject:[[SIFieldPair alloc]
                                          initWithLabel:@"Vendor ID:"
                                                  value:[NSString
                                                            stringWithFormat:@"0x%04x", vendorId]]];
                }
                if (deviceId > 0) {
                    [fields addObject:[[SIFieldPair alloc]
                                          initWithLabel:@"Device ID:"
                                                  value:[NSString
                                                            stringWithFormat:@"0x%04x", deviceId]]];
                }
                [sections addObject:[[SIDetailSection alloc]
                                        initWithHeading:[NSString stringWithFormat:@"%@:", title]
                                                 fields:fields
                                           emptyMessage:nil]];
            }
            IOObjectRelease(dev);
        }
        IOObjectRelease(pciIter);
    }

    for (NSString *clsName in @[ @"AppleAHCI", @"IOAHCIDevice" ]) {
        CFMutableDictionaryRef match = IOServiceMatching(clsName.UTF8String);
        io_iterator_t iter = IO_OBJECT_NULL;
        if (!match ||
            IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) != KERN_SUCCESS ||
            iter == IO_OBJECT_NULL) {
            continue;
        }
        io_object_t obj = IO_OBJECT_NULL;
        while ((obj = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            io_registry_entry_t parent = IO_OBJECT_NULL;
            BOOL coveredByPCI = NO;
            if (IORegistryEntryGetParentEntry(obj, kIOServicePlane, &parent) == KERN_SUCCESS) {
                uint64_t pid = 0;
                if (IORegistryEntryGetRegistryEntryID(parent, &pid) == KERN_SUCCESS &&
                    [seenPCIEntryIDs containsObject:@(pid)]) {
                    coveredByPCI = YES;
                }
                IOObjectRelease(parent);
            }
            if (!coveredByPCI) {
                NSString *title = SIIORegistryPropertyOnEntry(obj, CFSTR("Model Number")) ?:
                                  SIIORegistryPropertyOnEntry(obj, CFSTR("Product Name")) ?: clsName;
                NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Class:" value:clsName]];
                NSString *bsd = nil;
                SIIORegistryFindChildNetworkInfo(obj, 0, &bsd, NULL);
                if (bsd.length > 0) {
                    [fields addObject:[[SIFieldPair alloc] initWithLabel:@"BSD Name:" value:bsd]];
                }
                [sections addObject:[[SIDetailSection alloc]
                                        initWithHeading:[NSString stringWithFormat:@"%@:", title]
                                                 fields:fields
                                           emptyMessage:nil]];
            }
            IOObjectRelease(obj);
        }
        IOObjectRelease(iter);
    }

    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No Serial ATA devices were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)ethernetSections {
    /* Match PCI Ethernet class-code (0x0200xx) as well as real IOEthernetController drivers */
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    NSMutableSet<NSString *> *seenBSDs = [NSMutableSet set];
    NSMutableSet<NSNumber *> *seenPCIEntryIDs = [NSMutableSet set];

    CFMutableDictionaryRef pciMatch = IOServiceMatching("IOPCIDevice");
    io_iterator_t pciIter = IO_OBJECT_NULL;
    if (pciMatch &&
        IOServiceGetMatchingServices(kIOMasterPortDefault, pciMatch, &pciIter) == KERN_SUCCESS &&
        pciIter != IO_OBJECT_NULL) {
        io_object_t dev = IO_OBJECT_NULL;
        while ((dev = IOIteratorNext(pciIter)) != IO_OBJECT_NULL) {
            uint32_t classCode = 0;
            if (SIIORegistryUInt32OnEntry(dev, CFSTR("class-code"), &classCode) &&
                ((classCode >> 8) & 0xFFFFu) == 0x0200u) {
                uint64_t entryId = 0;
                if (IORegistryEntryGetRegistryEntryID(dev, &entryId) == KERN_SUCCESS &&
                    entryId != 0) {
                    [seenPCIEntryIDs addObject:@(entryId)];
                }
                uint32_t vendorId = 0;
                uint32_t deviceId = 0;
                SIIORegistryUInt32OnEntry(dev, CFSTR("vendor-id"), &vendorId);
                SIIORegistryUInt32OnEntry(dev, CFSTR("device-id"), &deviceId);
                NSString *title =
                    SIPCIDeviceTitleOnEntry(dev, vendorId, deviceId, @"Ethernet Controller");
                NSString *bsd = nil;
                NSString *mac = nil;
                SIIORegistryFindChildNetworkInfo(dev, 0, &bsd, &mac);
                if (bsd.length > 0) {
                    [seenBSDs addObject:bsd];
                }
                NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Type:" value:@"Ethernet"]];
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Bus:" value:@"PCI"]];
                if (vendorId > 0) {
                    [fields addObject:[[SIFieldPair alloc]
                                          initWithLabel:@"Vendor ID:"
                                                  value:[NSString
                                                            stringWithFormat:@"0x%04x", vendorId]]];
                }
                if (deviceId > 0) {
                    [fields addObject:[[SIFieldPair alloc]
                                          initWithLabel:@"Device ID:"
                                                  value:[NSString
                                                            stringWithFormat:@"0x%04x", deviceId]]];
                }
                if (bsd.length > 0) {
                    [fields addObject:[[SIFieldPair alloc] initWithLabel:@"BSD Name:" value:bsd]];
                }
                if (mac.length > 0) {
                    [fields addObject:[[SIFieldPair alloc] initWithLabel:@"MAC Address:"
                                                                   value:mac]];
                }
                [sections addObject:[[SIDetailSection alloc]
                                        initWithHeading:[NSString stringWithFormat:@"%@:", title]
                                                 fields:fields
                                           emptyMessage:nil]];
            }
            IOObjectRelease(dev);
        }
        IOObjectRelease(pciIter);
    }

    CFMutableDictionaryRef match = IOServiceMatching("IOEthernetController");
    io_iterator_t iter = IO_OBJECT_NULL;
    if (match && IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) == KERN_SUCCESS &&
        iter != IO_OBJECT_NULL) {
        io_object_t obj = IO_OBJECT_NULL;
        while ((obj = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            NSString *hidden = SIIORegistryPropertyOnEntry(obj, CFSTR("HiddenInterface"));
            NSString *hiddenCfg = SIIORegistryPropertyOnEntry(obj, CFSTR("HiddenConfiguration"));
            io_name_t clsName = {0};
            IOObjectGetClass(obj, clsName);
            NSString *cls = [NSString stringWithUTF8String:clsName] ?: @"";
            if ([hidden isEqualToString:@"Yes"] || [hiddenCfg isEqualToString:@"Yes"] ||
                [cls containsString:@"USBDeviceNCM"] || [cls containsString:@"ThunderboltIP"] ||
                [cls containsString:@"WLAN"] || [cls containsString:@"80211"]) {
                IOObjectRelease(obj);
                continue;
            }

            BOOL coveredByPCI = NO;
            io_registry_entry_t cur = obj;
            IOObjectRetain(cur);
            for (int d = 0; d < 4; d++) {
                io_registry_entry_t parent = IO_OBJECT_NULL;
                if (IORegistryEntryGetParentEntry(cur, kIOServicePlane, &parent) != KERN_SUCCESS) {
                    break;
                }
                uint64_t pid = 0;
                if (IORegistryEntryGetRegistryEntryID(parent, &pid) == KERN_SUCCESS &&
                    [seenPCIEntryIDs containsObject:@(pid)]) {
                    coveredByPCI = YES;
                    IOObjectRelease(parent);
                    break;
                }
                IOObjectRelease(cur);
                cur = parent;
            }
            IOObjectRelease(cur);

            NSString *bsd = nil;
            NSString *mac = nil;
            SIIORegistryFindChildNetworkInfo(obj, 0, &bsd, &mac);
            if (coveredByPCI || (bsd.length > 0 && [seenBSDs containsObject:bsd])) {
                IOObjectRelease(obj);
                continue;
            }
            if (bsd.length > 0) {
                [seenBSDs addObject:bsd];
            }

            NSString *model = SIIORegistryPropertyOnEntry(obj, CFSTR("IOModel"))
                                  ?: (cls.length > 0 ? cls : @"Ethernet");
            NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Type:" value:@"Ethernet"]];
            if (bsd.length > 0) {
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"BSD Name:" value:bsd]];
            }
            NSString *vendor = SIIORegistryPropertyOnEntry(obj, CFSTR("IOVendor"));
            if (vendor.length > 0) {
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Vendor:" value:vendor]];
            }
            if (mac.length > 0) {
                [fields addObject:[[SIFieldPair alloc] initWithLabel:@"MAC Address:" value:mac]];
            }
            [sections addObject:[[SIDetailSection alloc]
                                    initWithHeading:[NSString stringWithFormat:@"%@:", model]
                                             fields:fields
                                       emptyMessage:nil]];
            IOObjectRelease(obj);
        }
        IOObjectRelease(iter);
    }
    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No PCI or built-in Ethernet cards were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)firewallSections {
    NSDictionary *alf =
        [NSDictionary dictionaryWithContentsOfFile:@"/Library/Preferences/com.apple.alf.plist"];
    if ([alf isKindOfClass:[NSDictionary class]] && alf[@"globalstate"] != nil) {
        NSInteger state = [alf[@"globalstate"] integerValue];
        NSString *mode = (state == 0) ? @"Allow all incoming connections"
                         : (state == 2)
                             ? @"Block all incoming connections"
                             : @"Limit incoming connections to specific services and applications";
        BOOL logging = [alf[@"loggingenabled"] boolValue];
        BOOL stealth = [alf[@"stealthenabled"] boolValue];
        NSArray<SIFieldPair *> *fields = @[
            [[SIFieldPair alloc] initWithLabel:@"Mode:" value:mode],
            [[SIFieldPair alloc] initWithLabel:@"Firewall Logging:" value:logging ? @"Yes" : @"No"],
            [[SIFieldPair alloc] initWithLabel:@"Stealth Mode:" value:stealth ? @"Yes" : @"No"],
        ];
        return @[ [[SIDetailSection alloc] initWithHeading:@"Firewall Settings:"
                                                    fields:fields
                                              emptyMessage:nil] ];
    }
    return @[ SIMakeEmptySection(@"Firewall status information is unavailable.") ];
}

- (NSArray<SIDetailSection *> *)locationsSections {
    NSDictionary *prefs = [NSDictionary
        dictionaryWithContentsOfFile:@"/Library/Preferences/SystemConfiguration/preferences.plist"];
    NSDictionary *sets = [prefs isKindOfClass:[NSDictionary class]] ? prefs[@"Sets"] : nil;
    NSDictionary *allServices =
        [prefs isKindOfClass:[NSDictionary class]] ? prefs[@"NetworkServices"] : nil;
    NSString *currentSetPath =
        [prefs isKindOfClass:[NSDictionary class]] ? prefs[@"CurrentSet"] : nil;

    if ([sets isKindOfClass:[NSDictionary class]] && sets.count > 0) {
        NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
        NSArray<NSString *> *setKeys =
            [[sets allKeys] sortedArrayUsingSelector:@selector(compare:)];
        for (NSString *setId in setKeys) {
            NSDictionary *setDict = sets[setId];
            if (![setDict isKindOfClass:[NSDictionary class]]) {
                continue;
            }
            NSString *locName = setDict[@"UserDefinedName"] ?: @"Automatic";
            NSString *expectedPath = [NSString stringWithFormat:@"/Sets/%@", setId];
            BOOL isActive =
                (currentSetPath != nil && [currentSetPath isEqualToString:expectedPath]);

            NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Active Location:"
                                                           value:isActive ? @"Yes" : @"No"]];

            NSDictionary *netDict = setDict[@"Network"];
            NSDictionary *svcLinks =
                [netDict isKindOfClass:[NSDictionary class]] ? netDict[@"Service"] : nil;
            if ([svcLinks isKindOfClass:[NSDictionary class]] &&
                [allServices isKindOfClass:[NSDictionary class]]) {
                NSArray<NSString *> *svcIds =
                    [[svcLinks allKeys] sortedArrayUsingSelector:@selector(compare:)];
                for (NSString *sid in svcIds) {
                    NSDictionary *svc = allServices[sid];
                    if (![svc isKindOfClass:[NSDictionary class]]) {
                        continue;
                    }
                    NSString *svcName = svc[@"UserDefinedName"] ?: sid;
                    NSDictionary *ifDict = svc[@"Interface"];
                    NSString *devName =
                        [ifDict isKindOfClass:[NSDictionary class]] ? ifDict[@"DeviceName"] : nil;
                    NSString *ifType =
                        [ifDict isKindOfClass:[NSDictionary class]] ? ifDict[@"Type"] : nil;
                    NSString *summary = ifType ?: @"Configured";
                    if (devName.length > 0 && ifType.length > 0) {
                        summary = [NSString stringWithFormat:@"%@ (%@)", ifType, devName];
                    } else if (devName.length > 0) {
                        summary = devName;
                    }
                    [fields addObject:[[SIFieldPair alloc]
                                          initWithLabel:[NSString stringWithFormat:@"%@:", svcName]
                                                  value:summary]];
                }
            }
            [sections addObject:[[SIDetailSection alloc]
                                    initWithHeading:[NSString stringWithFormat:@"%@:", locName]
                                             fields:fields
                                       emptyMessage:nil]];
        }
        if (sections.count > 0) {
            return sections;
        }
    }
    return @[ SIMakeEmptySection(@"Network location configuration is unavailable.") ];
}

- (NSArray<SIDetailSection *> *)ioRegistrySectionsForClasses:(NSArray<NSString *> *)classNames
                                                     heading:(NSString *)heading
                                                emptyMessage:(NSString *)emptyMsg {
    NSArray<NSDictionary<NSString *, NSString *> *> *items = SIIOServicesSummaryForClasses(
        classNames,
        @[
            @"USB Product Name", @"Product Name", @"Model Number", @"IOModel", @"model", @"name",
            @"BSD Name", @"Vendor Name", @"CFBundleIdentifier"
        ],
        24);
    if (items.count == 0) {
        return @[ SIMakeEmptySection(emptyMsg) ];
    }
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    for (NSDictionary<NSString *, NSString *> *item in items) {
        NSString *title = item[@"USB Product Name"] ?: item[@"Product Name"]
                              ?: item[@"Model Number"] ?: item[@"model"] ?: item[@"name"]
                              ?: item[@"_name"] ?: heading;
        NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
        if (item[@"_name"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Registry Entry:"
                                                           value:item[@"_name"]]];
        }
        if (item[@"_class"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Class:" value:item[@"_class"]]];
        }
        if (item[@"Vendor Name"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Manufacturer:"
                                                           value:item[@"Vendor Name"]]];
        }
        if (item[@"BSD Name"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"BSD Name:"
                                                           value:item[@"BSD Name"]]];
        }
        if (item[@"CFBundleIdentifier"]) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Driver:"
                                                           value:item[@"CFBundleIdentifier"]]];
        }
        [sections addObject:[[SIDetailSection alloc]
                                initWithHeading:[NSString stringWithFormat:@"%@:", title]
                                         fields:fields
                                   emptyMessage:nil]];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)networkOverviewSections {
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) != 0 || !ifap) {
        return @[ SIMakeEmptySection(@"Network interface information is unavailable.") ];
    }
    NSMutableDictionary<NSString *, NSMutableArray<NSString *> *> *addrsByIf =
        [NSMutableDictionary dictionary];
    NSMutableDictionary<NSString *, NSString *> *macByIf = [NSMutableDictionary dictionary];
    NSMutableArray<NSString *> *order = [NSMutableArray array];
    for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
        if (!ifa->ifa_name || (ifa->ifa_flags & IFF_LOOPBACK) != 0) {
            continue;
        }
        NSString *name = [NSString stringWithUTF8String:ifa->ifa_name];
        if (!name) {
            continue;
        }
        if (!addrsByIf[name]) {
            addrsByIf[name] = [NSMutableArray array];
            [order addObject:name];
        }
        if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_LINK) {
            struct sockaddr_dl *sdl = (struct sockaddr_dl *)ifa->ifa_addr;
            if (sdl->sdl_alen == 6) {
                const unsigned char *m = (const unsigned char *)LLADDR(sdl);
                if ((m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) != 0) {
                    macByIf[name] = [NSString stringWithFormat:@"%02x:%02x:%02x:%02x:%02x:%02x",
                                                               m[0], m[1], m[2], m[3], m[4], m[5]];
                }
            }
        } else if (ifa->ifa_addr &&
                   (ifa->ifa_addr->sa_family == AF_INET || ifa->ifa_addr->sa_family == AF_INET6)) {
            char host[NI_MAXHOST] = {0};
            socklen_t salen = (ifa->ifa_addr->sa_family == AF_INET)
                                  ? (socklen_t)sizeof(struct sockaddr_in)
                                  : (socklen_t)sizeof(struct sockaddr_in6);
            if (getnameinfo(ifa->ifa_addr, salen, host, sizeof(host), NULL, 0, NI_NUMERICHOST) ==
                0) {
                NSString *ip = [NSString stringWithUTF8String:host];
                if (ip.length > 0) {
                    [addrsByIf[name] addObject:ip];
                }
            }
        }
    }
    freeifaddrs(ifap);

    if (order.count == 0) {
        return @[ SIMakeEmptySection(@"No active network interfaces were found.") ];
    }

    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    for (NSString *ifName in order) {
        NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"BSD Device Name:" value:ifName]];
        if (macByIf[ifName].length > 0) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Hardware (MAC) Address:"
                                                           value:macByIf[ifName]]];
        }
        NSArray<NSString *> *ips = addrsByIf[ifName];
        if (ips.count > 0) {
            [fields
                addObject:[[SIFieldPair alloc] initWithLabel:@"IP Addresses:"
                                                       value:[ips componentsJoinedByString:@", "]]];
        } else {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Status:"
                                                           value:@"No IP address assigned"]];
        }
        [sections addObject:[[SIDetailSection alloc]
                                initWithHeading:[NSString stringWithFormat:@"%@:", ifName]
                                         fields:fields
                                   emptyMessage:nil]];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)networkVolumesSections {
    struct statfs *mounts = NULL;
    int count = getmntinfo(&mounts, MNT_NOWAIT);
    NSMutableArray<SIDetailSection *> *sections = [NSMutableArray array];
    for (int i = 0; i < count; i++) {
        if ((mounts[i].f_flags & MNT_LOCAL) != 0) {
            continue;
        }
        const char *fstype = mounts[i].f_fstypename;
        if (strcmp(fstype, "autofs") == 0 || strcmp(fstype, "devfs") == 0) {
            continue;
        }
        NSString *mnton = [NSString stringWithUTF8String:mounts[i].f_mntonname] ?: @"Volume";
        NSString *mntfrom = [NSString stringWithUTF8String:mounts[i].f_mntfromname] ?: @"";
        NSArray<SIFieldPair *> *fields = @[
            [[SIFieldPair alloc] initWithLabel:@"Mount Point:" value:mnton],
            [[SIFieldPair alloc] initWithLabel:@"Mounted From:" value:mntfrom],
            [[SIFieldPair alloc] initWithLabel:@"Type:"
                                         value:[NSString stringWithUTF8String:fstype] ?: @""],
        ];
        [sections addObject:[[SIDetailSection alloc]
                                initWithHeading:[NSString stringWithFormat:@"%@:", mnton]
                                         fields:fields
                                   emptyMessage:nil]];
    }
    if (sections.count == 0) {
        return @[ SIMakeEmptySection(@"No mounted network volumes were found.") ];
    }
    return sections;
}

- (NSArray<SIDetailSection *> *)softwareOverviewSections {
    NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
    NSString *osType = SISysctlString("kern.ostype") ?: @"Darwin";
    NSString *osRelease = SISysctlString("kern.osrelease") ?: @"";
    NSString *osBuild = SISysctlString("kern.osversion");
    NSString *osProdVer = SISysctlString("kern.osproductversion");

    if (osProdVer.length > 0) {
        NSString *sysVer = osBuild.length > 0
                               ? [NSString stringWithFormat:@"%@ (%@)", osProdVer, osBuild]
                               : osProdVer;
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"System Version:" value:sysVer]];
    } else if (osBuild.length > 0) {
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"System Build:" value:osBuild]];
    }
    if (osRelease.length > 0) {
        [fields
            addObject:[[SIFieldPair alloc]
                          initWithLabel:@"Kernel Version:"
                                  value:[NSString stringWithFormat:@"%@ %@", osType, osRelease]]];
    }

    struct statfs rootFs;
    if (statfs("/", &rootFs) == 0) {
        NSString *bsd = [NSString stringWithUTF8String:rootFs.f_mntfromname];
        if (bsd.length > 0) {
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Boot Volume:" value:bsd]];
        }
    }

    if (_hardwareOverview.computerName.length > 0) {
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Computer Name:"
                                                       value:_hardwareOverview.computerName]];
    }
    NSString *user = NSUserName();
    if (user.length > 0) {
        [fields addObject:[[SIFieldPair alloc] initWithLabel:@"User Name:" value:user]];
    }

    struct timeval boottime = {0, 0};
    size_t btLen = sizeof(boottime);
    if (sysctlbyname("kern.boottime", &boottime, &btLen, NULL, 0) == 0 && boottime.tv_sec > 0) {
        time_t now = time(NULL);
        if (now > boottime.tv_sec) {
            long elapsed = (long)(now - boottime.tv_sec);
            long days = elapsed / 86400;
            long hours = (elapsed % 86400) / 3600;
            long mins = (elapsed % 3600) / 60;
            NSString *uptime = nil;
            if (days > 0) {
                uptime = [NSString stringWithFormat:@"%ld days, %ld:%02ld", days, hours, mins];
            } else if (hours > 0) {
                uptime = [NSString stringWithFormat:@"%ld hours, %ld minutes", hours, mins];
            } else {
                uptime = [NSString stringWithFormat:@"%ld minutes", MAX(1L, mins)];
            }
            [fields addObject:[[SIFieldPair alloc] initWithLabel:@"Time since boot:" value:uptime]];
        }
    }

    return @[ [[SIDetailSection alloc] initWithHeading:@"System Software Overview:"
                                                fields:fields
                                          emptyMessage:nil] ];
}

- (NSArray<SIDetailSection *> *)directoryListingSectionAtPaths:(NSArray<NSString *> *)paths
                                                     extension:(NSString *)ext
                                                       heading:(NSString *)heading
                                                  emptyMessage:(NSString *)emptyMsg {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSMutableArray<SIFieldPair *> *fields = [NSMutableArray array];
    for (NSString *dir in paths) {
        NSArray<NSString *> *contents = [fm contentsOfDirectoryAtPath:dir error:nil];
        NSArray<NSString *> *sorted =
            [contents sortedArrayUsingSelector:@selector(localizedCaseInsensitiveCompare:)];
        for (NSString *entry in sorted) {
            if ([entry hasPrefix:@"."]) {
                continue;
            }
            if (ext.length > 0 &&
                [[entry pathExtension] caseInsensitiveCompare:ext] != NSOrderedSame) {
                continue;
            }
            NSString *full = [dir stringByAppendingPathComponent:entry];
            NSString *name = ext.length > 0 ? [entry stringByDeletingPathExtension] : entry;
            [fields addObject:[[SIFieldPair alloc]
                                  initWithLabel:[NSString stringWithFormat:@"%@:", name]
                                          value:full]];
        }
    }
    if (fields.count == 0) {
        return @[ SIMakeEmptySection(emptyMsg) ];
    }
    return @[ [[SIDetailSection alloc] initWithHeading:heading fields:fields emptyMessage:nil] ];
}

- (NSArray<SIDetailSection *> *)printersSections {
    NSArray<SIDetailSection *> *cupsQueues =
        [self directoryListingSectionAtPaths:@[ @"/etc/cups/ppd" ]
                                   extension:@"ppd"
                                     heading:@"Printers:"
                                emptyMessage:@"The printers list is empty."];
    return cupsQueues;
}

- (NSArray<SIDetailSection *> *)detailSectionsForNode:(SISidebarNode *)node {
    NSString *ident = node.identifier;
    if (!ident || [ident isEqualToString:@"hardware"]) {
        return @[ [[SIDetailSection alloc] initWithHeading:@"Hardware Overview:"
                                                    fields:[_hardwareOverview orderedFieldPairs]
                                              emptyMessage:nil] ];
    }
    if ([ident isEqualToString:@"network"]) {
        return [self networkOverviewSections];
    }
    if ([ident isEqualToString:@"software"]) {
        return [self softwareOverviewSections];
    }
    if ([ident isEqualToString:@"hw.graphics"]) {
        return [self graphicsSections];
    }
    if ([ident isEqualToString:@"hw.memory"]) {
        return [self memorySections];
    }
    if ([ident isEqualToString:@"hw.storage"]) {
        return [self storageSections];
    }
    if ([ident isEqualToString:@"hw.audio"]) {
        return [self audioSections];
    }
    if ([ident isEqualToString:@"hw.usb"]) {
        return [self usbSections];
    }
    if ([ident isEqualToString:@"hw.bluetooth"]) {
        return [self bluetoothSections];
    }
    if ([ident isEqualToString:@"hw.power"]) {
        return [self powerSections];
    }
    if ([ident isEqualToString:@"hw.ethernet"]) {
        return [self ethernetSections];
    }
    if ([ident isEqualToString:@"hw.nvme"]) {
        return [self
            ioRegistrySectionsForClasses:@[ @"IONVMeController", @"IOEmbeddedNVMeBlockDevice" ]
                                 heading:@"NVMExpress"
                            emptyMessage:@"No NVMExpress controllers were found."];
    }
    if ([ident isEqualToString:@"hw.pci"]) {
        return [self pciSections];
    }
    if ([ident isEqualToString:@"hw.sata"]) {
        return [self sataSections];
    }
    if ([ident isEqualToString:@"hw.ata"]) {
        return [self ioRegistrySectionsForClasses:@[ @"IOATADevice", @"IOATAController" ]
                                          heading:@"ATA"
                                     emptyMessage:@"No ATA devices were found."];
    }
    if ([ident isEqualToString:@"hw.applepay"]) {
        return @[ SIMakeEmptySection(@"Apple Pay information is unavailable.") ];
    }
    if ([ident isEqualToString:@"hw.camera"]) {
        return [self
            ioRegistrySectionsForClasses:@[ @"IOVideoDevice", @"AppleH13CamIn", @"AppleCamIn" ]
                                 heading:@"Camera"
                            emptyMessage:@"Camera information is unavailable without camera "
                                         @"framework enumeration."];
    }
    if ([ident isEqualToString:@"hw.cardreader"]) {
        return [self ioRegistrySectionsForClasses:@[ @"AppleSDXC", @"IOSCSIPeripheralDeviceType00" ]
                                          heading:@"Card Reader"
                                     emptyMessage:@"No memory card reader devices were found."];
    }
    if ([ident isEqualToString:@"hw.controller"]) {
        return [self ioRegistrySectionsForClasses:@[ @"AppleT2Controller", @"AppleBridgeDevice" ]
                                          heading:@"Controller"
                                     emptyMessage:@"Controller information is unavailable."];
    }
    if ([ident isEqualToString:@"hw.discburning"]) {
        return [self
            ioRegistrySectionsForClasses:@[ @"IOCDBlockStorageDevice", @"IODVDBlockStorageDevice" ]
                                 heading:@"Disc Burning"
                            emptyMessage:@"No optical disc burning devices were found."];
    }
    if ([ident isEqualToString:@"hw.fibrechannel"]) {
        return [self ioRegistrySectionsForClasses:@[ @"IOFibreChannelInterface" ]
                                          heading:@"Fibre Channel"
                                     emptyMessage:@"No Fibre Channel ports were found."];
    }
    if ([ident isEqualToString:@"hw.firewire"]) {
        return
            [self ioRegistrySectionsForClasses:@[ @"IOFireWireController", @"IOFireWireLocalNode" ]
                                       heading:@"FireWire"
                                  emptyMessage:@"No FireWire ports were found."];
    }
    if ([ident isEqualToString:@"hw.parallelscsi"]) {
        return [self ioRegistrySectionsForClasses:@[ @"IOSCSIParallelInterfaceController" ]
                                          heading:@"Parallel SCSI"
                                     emptyMessage:@"No Parallel SCSI controllers were found."];
    }
    if ([ident isEqualToString:@"hw.sas"]) {
        return [self ioRegistrySectionsForClasses:@[ @"IOSASInterface" ]
                                          heading:@"SAS"
                                     emptyMessage:@"No SAS controllers were found."];
    }
    if ([ident isEqualToString:@"hw.spi"]) {
        return [self ioRegistrySectionsForClasses:@[
            @"AppleARMSPIDevice", @"AppleSPIDevice", @"AppleARMQuadSPIDevice"
        ]
                                          heading:@"SPI"
                                     emptyMessage:@"No SPI devices were found."];
    }
    if ([ident isEqualToString:@"hw.thunderbolt"]) {
        return [self ioRegistrySectionsForClasses:@[
            @"IOThunderboltController", @"IOThunderboltControllerType5", @"IOThunderboltLocalNode"
        ]
                                          heading:@"Thunderbolt"
                                     emptyMessage:@"No Thunderbolt controllers were found."];
    }
    if ([ident isEqualToString:@"hw.printers"]) {
        return [self printersSections];
    }
    if ([ident isEqualToString:@"hw.diagnostics"]) {
        return
            @[ SIMakeEmptySection(@"Power-on self-test and diagnostics history is unavailable.") ];
    }
    if ([ident isEqualToString:@"net.firewall"]) {
        return [self firewallSections];
    }
    if ([ident isEqualToString:@"net.locations"]) {
        return [self locationsSections];
    }
    if ([ident isEqualToString:@"net.volumes"]) {
        return [self networkVolumesSections];
    }
    if ([ident isEqualToString:@"net.wifi"]) {
        return [self wifiSections];
    }
    if ([ident isEqualToString:@"net.wwan"]) {
        return [self ioRegistrySectionsForClasses:@[ @"AppleWWAN", @"IOWWANInterface" ]
                                          heading:@"WWAN"
                                     emptyMessage:@"WWAN information is unavailable."];
    }
    if ([ident isEqualToString:@"sw.applications"]) {
        return [self directoryListingSectionAtPaths:@[
            @"/System/Applications", @"/System/Applications/Utilities", @"/Applications"
        ]
                                          extension:@"app"
                                            heading:@"Applications:"
                                       emptyMessage:@"No applications were found."];
    }
    if ([ident isEqualToString:@"sw.frameworks"]) {
        return [self directoryListingSectionAtPaths:@[ @"/System/Library/Frameworks" ]
                                          extension:@"framework"
                                            heading:@"Frameworks:"
                                       emptyMessage:@"No frameworks were found."];
    }
    if ([ident isEqualToString:@"sw.extensions"]) {
        return [self directoryListingSectionAtPaths:@[ @"/System/Library/Extensions" ]
                                          extension:@"kext"
                                            heading:@"Extensions:"
                                       emptyMessage:@"No kernel extensions were found."];
    }
    if ([ident isEqualToString:@"sw.fonts"]) {
        return [self directoryListingSectionAtPaths:@[ @"/System/Library/Fonts", @"/Library/Fonts" ]
                                          extension:@""
                                            heading:@"Fonts:"
                                       emptyMessage:@"No fonts were found."];
    }
    if ([ident isEqualToString:@"sw.prefpanes"]) {
        return [self directoryListingSectionAtPaths:@[
            @"/System/Library/PreferencePanes", @"/Library/PreferencePanes"
        ]
                                          extension:@"prefPane"
                                            heading:@"Preference Panes:"
                                       emptyMessage:@"No preference panes were found."];
    }
    if ([ident isEqualToString:@"sw.logs"]) {
        return [self directoryListingSectionAtPaths:@[ @"/var/log", @"/Library/Logs" ]
                                          extension:@"log"
                                            heading:@"Logs:"
                                       emptyMessage:@"No system log files were found."];
    }
    if ([ident isEqualToString:@"sw.startup"]) {
        return [self directoryListingSectionAtPaths:@[
            @"/Library/StartupItems", @"/System/Library/StartupItems"
        ]
                                          extension:@""
                                            heading:@"Startup Items:"
                                       emptyMessage:@"No startup items were found."];
    }
    if ([ident isEqualToString:@"sw.intl"]) {
        NSLocale *loc = [NSLocale currentLocale];
        NSArray<NSString *> *langs = [NSLocale preferredLanguages];
        NSArray<SIFieldPair *> *fields = @[
            [[SIFieldPair alloc] initWithLabel:@"Locale:" value:[loc localeIdentifier] ?: @"en_US"],
            [[SIFieldPair alloc]
                initWithLabel:@"Preferred Languages:"
                        value:(langs.count > 0 ? [langs componentsJoinedByString:@", "] : @"en")],
            [[SIFieldPair alloc] initWithLabel:@"Time Zone:"
                                         value:[[NSTimeZone localTimeZone] name] ?: @"UTC"],
        ];
        return @[ [[SIDetailSection alloc] initWithHeading:@"Language & Region:"
                                                    fields:fields
                                              emptyMessage:nil] ];
    }
    if ([ident isEqualToString:@"sw.developer"]) {
        NSString *devDir = @"/Library/Developer/CommandLineTools";
        if ([[NSFileManager defaultManager] fileExistsAtPath:devDir]) {
            NSArray<SIFieldPair *> *fields = @[ [[SIFieldPair alloc] initWithLabel:@"Location:"
                                                                             value:devDir] ];
            return @[ [[SIDetailSection alloc] initWithHeading:@"Developer Tools:"
                                                        fields:fields
                                                  emptyMessage:nil] ];
        }
        return @[ SIMakeEmptySection(@"Developer tools information is unavailable.") ];
    }
    return @[ SIMakeEmptySection(
        [NSString stringWithFormat:@"%@ information is unavailable.", node.title ?: @"Section"]) ];
}

#pragma mark - Full Plain-Text System Report

static void SIAppendNodeReport(SIHardwareModel *model, SISidebarNode *node, NSMutableString *out) {
    [out appendFormat:@"%@\n", node.title];
    NSArray<SIDetailSection *> *secs = [model detailSectionsForNode:node];
    for (SIDetailSection *sec in secs) {
        [out appendString:@"\n"];
        if (sec.heading.length > 0) {
            [out appendFormat:@"    %@\n\n", sec.heading];
        }
        if (sec.fields.count == 0 && sec.emptyMessage.length > 0) {
            [out appendFormat:@"      %@\n", sec.emptyMessage];
            continue;
        }
        for (SIFieldPair *pair in sec.fields) {
            [out appendFormat:@"      %@ %@\n", pair.label, pair.value];
        }
    }
    [out appendString:@"\n"];
}

- (NSString *)fullReportPlainText {
    NSMutableString *report = [NSMutableString string];
    for (SISidebarNode *group in _rootGroups) {
        SIAppendNodeReport(self, group, report);
        for (SISidebarNode *child in group.children) {
            SIAppendNodeReport(self, child, report);
        }
    }
    return [report copy];
}

@end
