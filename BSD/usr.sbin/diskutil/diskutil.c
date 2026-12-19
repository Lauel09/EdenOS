/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * /usr/sbin/diskutil - Apple-compatible disk management CLI for EdenOS.
 * Built on DiskArbitration.framework + CoreFoundation + IOKit.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <dispatch/dispatch.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static void format_size(int64_t bytes, char *out, size_t out_sz) {
    if (bytes <= 0) {
        snprintf(out, out_sz, "0 B");
        return;
    }
    const char *units[] = { "B", "KB", "MB", "GB", "TB" };
    double val = (double)bytes;
    int u = 0;
    while (val >= 1000.0 && u < 4) {
        val /= 1000.0;
        u++;
    }
    snprintf(out, out_sz, "%.1f %s", val, units[u]);
}

static bool get_cstr(CFDictionaryRef d, CFStringRef key, char *out, size_t sz) {
    if (!d || !out || sz == 0) return false;
    out[0] = '\0';
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFStringGetTypeID()) return false;
    return CFStringGetCString((CFStringRef)v, out, (CFIndex)sz, kCFStringEncodingUTF8);
}

static int64_t get_int64(CFDictionaryRef d, CFStringRef key, int64_t def) {
    if (!d) return def;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return def;
    int64_t res = def;
    CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &res);
    return res;
}

static bool get_bool(CFDictionaryRef d, CFStringRef key, bool def) {
    if (!d) return def;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFBooleanGetTypeID()) return def;
    return CFBooleanGetValue((CFBooleanRef)v) ? true : false;
}

static bool get_vol_path(CFDictionaryRef d, char *out, size_t sz) {
    if (!d || !out || sz == 0) return false;
    out[0] = '\0';
    CFTypeRef v = CFDictionaryGetValue(d, kDADiskDescriptionVolumePathKey);
    if (!v || CFGetTypeID(v) != CFURLGetTypeID()) return false;
    return CFURLGetFileSystemRepresentation((CFURLRef)v, true, (UInt8 *)out, (CFIndex)sz);
}

static void dict_set_cstr(CFMutableDictionaryRef d, CFStringRef k, const char *s) {
    if (!s) return;
    CFStringRef cs = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
    if (cs) {
        CFDictionarySetValue(d, k, cs);
        CFRelease(cs);
    }
}

static void dict_set_i64(CFMutableDictionaryRef d, CFStringRef k, int64_t v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &v);
    if (n) {
        CFDictionarySetValue(d, k, n);
        CFRelease(n);
    }
}

static void print_xml_plist(CFPropertyListRef pl) {
    CFDataRef xml = CFPropertyListCreateData(kCFAllocatorDefault, pl,
                                             kCFPropertyListXMLFormat_v1_0, 0, NULL);
    if (!xml) {
        fprintf(stderr, "diskutil: failed to serialize plist\n");
        return;
    }
    fwrite(CFDataGetBytePtr(xml), 1, (size_t)CFDataGetLength(xml), stdout);
    CFRelease(xml);
}

static bool is_valid_disk_name(const char *name) {
    if (!name || strncmp(name, "disk", 4) != 0 || !isdigit((unsigned char)name[4])) return false;
    const char *p = name + 4;
    while (isdigit((unsigned char)*p)) p++;
    while (*p == 's') {
        p++;
        if (!isdigit((unsigned char)*p)) return false;
        while (isdigit((unsigned char)*p)) p++;
    }
    return *p == '\0';
}

static int cmp_disk_names(const void *a, const void *b) {
    const char *sa = *(const char * const *)a;
    const char *sb = *(const char * const *)b;
    int ua = atoi(sa + 4);
    int ub = atoi(sb + 4);
    if (ua != ub) return (ua < ub) ? -1 : 1;
    /* Whole disk before partitions */
    const char *pa = strchr(sa + 4, 's');
    const char *pb = strchr(sb + 4, 's');
    if (!pa && pb) return -1;
    if (pa && !pb) return 1;
    if (pa && pb) {
        int sa_n = atoi(pa + 1);
        int sb_n = atoi(pb + 1);
        if (sa_n != sb_n) return (sa_n < sb_n) ? -1 : 1;
    }
    return strcmp(sa, sb);
}

static size_t enumerate_dev_disks(char **out, size_t max_out) {
    DIR *d = opendir("/dev");
    if (!d) return 0;
    size_t n = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && n < max_out) {
        if (is_valid_disk_name(ent->d_name)) {
            out[n++] = strdup(ent->d_name);
        }
    }
    closedir(d);
    qsort(out, n, sizeof(out[0]), cmp_disk_names);
    return n;
}

static DADiskRef resolve_disk_arg(DASessionRef session, const char *arg) {
    if (!arg || !arg[0]) return NULL;
    if (arg[0] == '/' && strncmp(arg, "/dev/", 5) != 0) {
        CFStringRef ps = CFStringCreateWithCString(kCFAllocatorDefault, arg, kCFStringEncodingUTF8);
        if (!ps) return NULL;
        CFURLRef url = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, ps, kCFURLPOSIXPathStyle, true);
        CFRelease(ps);
        if (!url) return NULL;
        DADiskRef disk = DADiskCreateFromVolumePath(kCFAllocatorDefault, session, url);
        CFRelease(url);
        return disk;
    }
    return DADiskCreateFromBSDName(kCFAllocatorDefault, session, arg);
}

/* =========================================================================
 * diskutil list [-plist] [device]
 * ========================================================================= */

static int cmd_list(DASessionRef session, int argc, char **argv) {
    bool plist_mode = false;
    const char *filter_dev = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-plist") == 0) plist_mode = true;
        else if (argv[i][0] != '-') filter_dev = argv[i];
    }

    char *names[256];
    size_t count = enumerate_dev_disks(names, 256);

    char filter_whole[64] = "";
    if (filter_dev) {
        DADiskRef fd = resolve_disk_arg(session, filter_dev);
        if (!fd) {
            fprintf(stderr, "Could not find disk: %s\n", filter_dev);
            for (size_t i = 0; i < count; i++) free(names[i]);
            return 1;
        }
        DADiskRef fw = DADiskCopyWholeDisk(fd);
        const char *wn = fw ? DADiskGetBSDName(fw) : DADiskGetBSDName(fd);
        if (wn) snprintf(filter_whole, sizeof(filter_whole), "%s", wn);
        if (fw) CFRelease(fw);
        CFRelease(fd);
    }

    if (plist_mode) {
        CFMutableArrayRef all_disks = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef whole_disks = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef all_d_and_p = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef vol_names = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);

        for (size_t i = 0; i < count; i++) {
            const char *wname = names[i];
            if (strchr(wname + 4, 's') != NULL) continue; /* wait for whole disk */
            if (filter_whole[0] && strcmp(wname, filter_whole) != 0) continue;

            CFStringRef ws = CFStringCreateWithCString(kCFAllocatorDefault, wname, kCFStringEncodingUTF8);
            CFArrayAppendValue(all_disks, ws);
            CFArrayAppendValue(whole_disks, ws);

            DADiskRef wd = DADiskCreateFromBSDName(kCFAllocatorDefault, session, wname);
            CFDictionaryRef wdesc = wd ? DADiskCopyDescription(wd) : NULL;

            CFMutableDictionaryRef wdict = CFDictionaryCreateMutable(
                kCFAllocatorDefault, 8,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            dict_set_cstr(wdict, CFSTR("DeviceIdentifier"), wname);
            char content[128] = "";
            if (get_cstr(wdesc, kDADiskDescriptionMediaContentKey, content, sizeof(content)))
                dict_set_cstr(wdict, CFSTR("Content"), content);
            dict_set_i64(wdict, CFSTR("Size"), get_int64(wdesc, kDADiskDescriptionMediaSizeKey, 0));
            CFDictionarySetValue(wdict, CFSTR("OSInternal"),
                                 get_bool(wdesc, kDADiskDescriptionDeviceInternalKey, true)
                                 ? kCFBooleanTrue : kCFBooleanFalse);

            CFMutableArrayRef parts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            size_t wlen = strlen(wname);
            for (size_t j = 0; j < count; j++) {
                const char *pname = names[j];
                if (strncmp(pname, wname, wlen) != 0 || pname[wlen] != 's') continue;

                CFStringRef ps = CFStringCreateWithCString(kCFAllocatorDefault, pname, kCFStringEncodingUTF8);
                CFArrayAppendValue(all_disks, ps);
                CFRelease(ps);

                DADiskRef pd = DADiskCreateFromBSDName(kCFAllocatorDefault, session, pname);
                CFDictionaryRef pdesc = pd ? DADiskCopyDescription(pd) : NULL;

                CFMutableDictionaryRef pdict = CFDictionaryCreateMutable(
                    kCFAllocatorDefault, 8,
                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                dict_set_cstr(pdict, CFSTR("DeviceIdentifier"), pname);
                char pc[128] = "", vn[128] = "", mp[PATH_MAX] = "";
                if (get_cstr(pdesc, kDADiskDescriptionMediaContentKey, pc, sizeof(pc)))
                    dict_set_cstr(pdict, CFSTR("Content"), pc);
                dict_set_i64(pdict, CFSTR("Size"), get_int64(pdesc, kDADiskDescriptionMediaSizeKey, 0));
                if (get_cstr(pdesc, kDADiskDescriptionVolumeNameKey, vn, sizeof(vn))) {
                    dict_set_cstr(pdict, CFSTR("VolumeName"), vn);
                }
                if (get_vol_path(pdesc, mp, sizeof(mp))) {
                    dict_set_cstr(pdict, CFSTR("MountPoint"), mp);
                    if (vn[0]) {
                        CFStringRef vns = CFStringCreateWithCString(kCFAllocatorDefault, vn, kCFStringEncodingUTF8);
                        if (vns) { CFArrayAppendValue(vol_names, vns); CFRelease(vns); }
                    }
                }
                CFArrayAppendValue(parts, pdict);
                CFRelease(pdict);
                if (pdesc) CFRelease(pdesc);
                if (pd) CFRelease(pd);
            }
            CFDictionarySetValue(wdict, CFSTR("Partitions"), parts);
            CFRelease(parts);
            CFArrayAppendValue(all_d_and_p, wdict);
            CFRelease(wdict);
            CFRelease(ws);
            if (wdesc) CFRelease(wdesc);
            if (wd) CFRelease(wd);
        }

        CFMutableDictionaryRef root = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 4,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(root, CFSTR("AllDisks"), all_disks);
        CFDictionarySetValue(root, CFSTR("AllDisksAndPartitions"), all_d_and_p);
        CFDictionarySetValue(root, CFSTR("WholeDisks"), whole_disks);
        CFDictionarySetValue(root, CFSTR("VolumesFromDisks"), vol_names);

        print_xml_plist(root);

        CFRelease(root);
        CFRelease(all_disks);
        CFRelease(whole_disks);
        CFRelease(all_d_and_p);
        CFRelease(vol_names);
    } else {
        for (size_t i = 0; i < count; i++) {
            const char *wname = names[i];
            if (strchr(wname + 4, 's') != NULL) continue;
            if (filter_whole[0] && strcmp(wname, filter_whole) != 0) continue;

            DADiskRef wd = DADiskCreateFromBSDName(kCFAllocatorDefault, session, wname);
            CFDictionaryRef wdesc = wd ? DADiskCopyDescription(wd) : NULL;
            bool internal = get_bool(wdesc, kDADiskDescriptionDeviceInternalKey, true);
            char wcontent[128] = "";
            get_cstr(wdesc, kDADiskDescriptionMediaContentKey, wcontent, sizeof(wcontent));
            int64_t wsize = get_int64(wdesc, kDADiskDescriptionMediaSizeKey, 0);
            char wsize_str[32];
            format_size(wsize, wsize_str, sizeof(wsize_str));

            printf("/dev/%s (%s, physical):\n", wname, internal ? "internal" : "external");
            printf("   #:                       TYPE NAME                    SIZE       IDENTIFIER\n");
            printf("   0: %26s %-23s *%-9s %s\n",
                   wcontent[0] ? wcontent : "FDisk_partition_scheme",
                   "", wsize_str, wname);

            size_t wlen = strlen(wname);
            int idx = 1;
            for (size_t j = 0; j < count; j++) {
                const char *pname = names[j];
                if (strncmp(pname, wname, wlen) != 0 || pname[wlen] != 's') continue;
                DADiskRef pd = DADiskCreateFromBSDName(kCFAllocatorDefault, session, pname);
                CFDictionaryRef pdesc = pd ? DADiskCopyDescription(pd) : NULL;
                char pc[128] = "", vn[128] = "", psize_str[32];
                get_cstr(pdesc, kDADiskDescriptionMediaContentKey, pc, sizeof(pc));
                get_cstr(pdesc, kDADiskDescriptionVolumeNameKey, vn, sizeof(vn));
                format_size(get_int64(pdesc, kDADiskDescriptionMediaSizeKey, 0), psize_str, sizeof(psize_str));
                printf("  %2d: %26s %-23s %-10s %s\n",
                       idx++, pc[0] ? pc : "Apple_HFS", vn, psize_str, pname);
                if (pdesc) CFRelease(pdesc);
                if (pd) CFRelease(pd);
            }
            printf("\n");
            if (wdesc) CFRelease(wdesc);
            if (wd) CFRelease(wd);
        }
    }

    for (size_t i = 0; i < count; i++) free(names[i]);
    return 0;
}

/* =========================================================================
 * diskutil info [-plist] <disk|mountpoint>
 * ========================================================================= */

static int cmd_info(DASessionRef session, int argc, char **argv) {
    bool plist_mode = false;
    const char *target = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-plist") == 0) plist_mode = true;
        else if (argv[i][0] != '-') target = argv[i];
    }
    if (!target) {
        fprintf(stderr, "Usage: diskutil info [-plist] <device|mountpoint>\n");
        return 1;
    }

    DADiskRef disk = resolve_disk_arg(session, target);
    if (!disk) {
        fprintf(stderr, "Could not find disk: %s\n", target);
        return 1;
    }

    const char *bsd = DADiskGetBSDName(disk);
    CFDictionaryRef desc = DADiskCopyDescription(disk);
    if (!desc) {
        fprintf(stderr, "Could not obtain description for disk: %s\n", bsd ? bsd : target);
        CFRelease(disk);
        return 1;
    }

    DADiskRef whole = DADiskCopyWholeDisk(disk);
    const char *whole_bsd = whole ? DADiskGetBSDName(whole) : bsd;

    char dev_node[128];
    snprintf(dev_node, sizeof(dev_node), "/dev/%s", bsd);

    char vol_name[128] = "", vol_kind[64] = "", vol_type[128] = "", mp[PATH_MAX] = "";
    char media_name[128] = "", content[128] = "", proto[64] = "";
    get_cstr(desc, kDADiskDescriptionVolumeNameKey, vol_name, sizeof(vol_name));
    get_cstr(desc, kDADiskDescriptionVolumeKindKey, vol_kind, sizeof(vol_kind));
    get_cstr(desc, kDADiskDescriptionVolumeTypeKey, vol_type, sizeof(vol_type));
    get_vol_path(desc, mp, sizeof(mp));
    get_cstr(desc, kDADiskDescriptionMediaNameKey, media_name, sizeof(media_name));
    get_cstr(desc, kDADiskDescriptionMediaContentKey, content, sizeof(content));
    get_cstr(desc, kDADiskDescriptionDeviceProtocolKey, proto, sizeof(proto));

    int64_t total_size = get_int64(desc, kDADiskDescriptionMediaSizeKey, 0);
    int64_t blk_size = get_int64(desc, kDADiskDescriptionMediaBlockSizeKey, 512);
    bool is_whole = get_bool(desc, kDADiskDescriptionMediaWholeKey, false);
    bool writable_media = get_bool(desc, kDADiskDescriptionMediaWritableKey, true);
    bool internal = get_bool(desc, kDADiskDescriptionDeviceInternalKey, true);
    bool ejectable = get_bool(desc, kDADiskDescriptionMediaEjectableKey, false);
    bool removable = get_bool(desc, kDADiskDescriptionMediaRemovableKey, false);
    bool writable_vol = writable_media;

    if (mp[0]) {
        struct statfs st;
        if (statfs(mp, &st) == 0) {
            writable_vol = ((st.f_flags & MNT_RDONLY) == 0);
        }
    }

    if (plist_mode) {
        CFMutableDictionaryRef pl = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 24,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        dict_set_cstr(pl, CFSTR("DeviceIdentifier"), bsd);
        dict_set_cstr(pl, CFSTR("DeviceNode"), dev_node);
        dict_set_cstr(pl, CFSTR("ParentWholeDisk"), whole_bsd ? whole_bsd : bsd);
        dict_set_cstr(pl, CFSTR("VolumeName"), vol_name);
        dict_set_cstr(pl, CFSTR("MountPoint"), mp);
        dict_set_cstr(pl, CFSTR("FilesystemType"), vol_kind);
        dict_set_cstr(pl, CFSTR("FilesystemName"), vol_type[0] ? vol_type : vol_kind);
        dict_set_cstr(pl, CFSTR("Content"), content);
        dict_set_cstr(pl, CFSTR("MediaName"), media_name);
        dict_set_cstr(pl, CFSTR("BusProtocol"), proto);
        dict_set_i64(pl, CFSTR("TotalSize"), total_size);
        dict_set_i64(pl, CFSTR("Size"), total_size);
        dict_set_i64(pl, CFSTR("DeviceBlockSize"), blk_size);
        CFDictionarySetValue(pl, CFSTR("WholeDisk"), is_whole ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(pl, CFSTR("Writable"), writable_media ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(pl, CFSTR("WritableMedia"), writable_media ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(pl, CFSTR("WritableVolume"), writable_vol ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(pl, CFSTR("Internal"), internal ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(pl, CFSTR("Ejectable"), ejectable ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(pl, CFSTR("Removable"), removable ? kCFBooleanTrue : kCFBooleanFalse);
        print_xml_plist(pl);
        CFRelease(pl);
    } else {
        char sz_str[32];
        format_size(total_size, sz_str, sizeof(sz_str));
        printf("   Device Identifier:         %s\n", bsd);
        printf("   Device Node:               %s\n", dev_node);
        printf("   Whole:                     %s\n", is_whole ? "Yes" : "No");
        printf("   Part of Whole:             %s\n", whole_bsd ? whole_bsd : bsd);
        printf("\n");
        if (vol_name[0]) printf("   Volume Name:               %s\n", vol_name);
        printf("   Mounted:                   %s\n", mp[0] ? "Yes" : "No");
        if (mp[0]) printf("   Mount Point:               %s\n", mp);
        if (vol_type[0]) printf("   File System Personality:   %s\n", vol_type);
        if (vol_kind[0]) printf("   Type (Bundle):             %s\n", vol_kind);
        printf("\n");
        if (content[0]) printf("   Content (IOContent):       %s\n", content);
        printf("   Disk Size:                 %s (%lld Bytes)\n", sz_str, (long long)total_size);
        printf("   Device Block Size:         %lld Bytes\n", (long long)blk_size);
        printf("\n");
        printf("   Read-Only Media:           %s\n", writable_media ? "No" : "Yes");
        printf("   Read-Only Volume:          %s\n", writable_vol ? "No" : "Yes");
        printf("   Protocol:                  %s\n", proto[0] ? proto : "Unknown");
        printf("   Device Location:           %s\n", internal ? "Internal" : "External");
    }

    if (whole) CFRelease(whole);
    CFRelease(desc);
    CFRelease(disk);
    return 0;
}

/* =========================================================================
 * Sync wrappers for DADiskMount / DADiskUnmount / DADiskEject
 * ========================================================================= */

typedef struct {
    dispatch_semaphore_t sem;
    DAReturn status;
    char msg[256];
} op_ctx_t;

static void op_done_cb(DADiskRef disk, DADissenterRef dissenter, void *context) {
    (void)disk;
    op_ctx_t *ctx = (op_ctx_t *)context;
    if (dissenter) {
        ctx->status = DADissenterGetStatus(dissenter);
        CFStringRef ms = DADissenterGetStatusString(dissenter);
        if (ms) CFStringGetCString(ms, ctx->msg, sizeof(ctx->msg), kCFStringEncodingUTF8);
    } else {
        ctx->status = kDAReturnSuccess;
    }
    dispatch_semaphore_signal(ctx->sem);
}

static int cmd_mount(DASessionRef session, int argc, char **argv) {
    const char *mnt_path = NULL;
    const char *target = NULL;
    bool read_only = false;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-mountPoint") == 0 && i + 1 < argc) {
            mnt_path = argv[++i];
        } else if (strcmp(argv[i], "readOnly") == 0) {
            read_only = true;
        } else if (argv[i][0] != '-') {
            target = argv[i];
        }
    }
    if (!target) {
        fprintf(stderr, "Usage: diskutil mount [readOnly] [-mountPoint <path>] <device>\n");
        return 1;
    }

    DADiskRef disk = resolve_disk_arg(session, target);
    if (!disk) {
        fprintf(stderr, "Could not find disk: %s\n", target);
        return 1;
    }

    CFURLRef url = NULL;
    if (mnt_path) {
        CFStringRef ps = CFStringCreateWithCString(kCFAllocatorDefault, mnt_path, kCFStringEncodingUTF8);
        if (ps) {
            url = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, ps, kCFURLPOSIXPathStyle, true);
            CFRelease(ps);
        }
    }

    op_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.sem = dispatch_semaphore_create(0);

    CFStringRef args[2] = { read_only ? CFSTR("rdonly") : NULL, NULL };
    DADiskMountWithArguments(disk, url, kDADiskMountOptionDefault, op_done_cb, &ctx,
                             read_only ? args : NULL);

    dispatch_semaphore_wait(ctx.sem, dispatch_time(DISPATCH_TIME_NOW, 30LL * NSEC_PER_SEC));
    dispatch_release(ctx.sem);
    if (url) CFRelease(url);

    if (ctx.status == kDAReturnSuccess) {
        printf("Volume on %s mounted\n", DADiskGetBSDName(disk));
        CFRelease(disk);
        return 0;
    }
    fprintf(stderr, "Volume on %s failed to mount (status=0x%x%s%s)\n",
            DADiskGetBSDName(disk), (unsigned)ctx.status,
            ctx.msg[0] ? ": " : "", ctx.msg);
    CFRelease(disk);
    return 1;
}

static int cmd_unmount(DASessionRef session, bool whole_disk, int argc, char **argv) {
    bool force = false;
    const char *target = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "force") == 0 || strcmp(argv[i], "-f") == 0) force = true;
        else if (argv[i][0] != '-') target = argv[i];
    }
    if (!target) {
        fprintf(stderr, "Usage: diskutil %s [force] <device|mountpoint>\n",
                whole_disk ? "unmountDisk" : "unmount");
        return 1;
    }

    DADiskRef disk = resolve_disk_arg(session, target);
    if (!disk) {
        fprintf(stderr, "Could not find disk: %s\n", target);
        return 1;
    }

    DADiskUnmountOptions opts = kDADiskUnmountOptionDefault;
    if (force) opts |= kDADiskUnmountOptionForce;
    if (whole_disk) opts |= kDADiskUnmountOptionWhole;

    op_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.sem = dispatch_semaphore_create(0);

    DADiskUnmount(disk, opts, op_done_cb, &ctx);
    dispatch_semaphore_wait(ctx.sem, dispatch_time(DISPATCH_TIME_NOW, 30LL * NSEC_PER_SEC));
    dispatch_release(ctx.sem);

    if (ctx.status == kDAReturnSuccess) {
        printf("%s %s unmounted\n", whole_disk ? "Unmount of all volumes on" : "Volume on",
               DADiskGetBSDName(disk));
        CFRelease(disk);
        return 0;
    }
    fprintf(stderr, "Unmount of %s failed (status=0x%x%s%s)\n",
            DADiskGetBSDName(disk), (unsigned)ctx.status,
            ctx.msg[0] ? ": " : "", ctx.msg);
    CFRelease(disk);
    return 1;
}

static int cmd_eject(DASessionRef session, int argc, char **argv) {
    const char *target = (argc > 0) ? argv[0] : NULL;
    if (!target) {
        fprintf(stderr, "Usage: diskutil eject <device|mountpoint>\n");
        return 1;
    }

    DADiskRef disk = resolve_disk_arg(session, target);
    if (!disk) {
        fprintf(stderr, "Could not find disk: %s\n", target);
        return 1;
    }

    op_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.sem = dispatch_semaphore_create(0);

    DADiskEject(disk, kDADiskEjectOptionDefault, op_done_cb, &ctx);
    dispatch_semaphore_wait(ctx.sem, dispatch_time(DISPATCH_TIME_NOW, 30LL * NSEC_PER_SEC));
    dispatch_release(ctx.sem);

    if (ctx.status == kDAReturnSuccess) {
        printf("Disk %s ejected\n", DADiskGetBSDName(disk));
        CFRelease(disk);
        return 0;
    }
    fprintf(stderr, "Disk %s failed to eject (status=0x%x%s%s)\n",
            DADiskGetBSDName(disk), (unsigned)ctx.status,
            ctx.msg[0] ? ": " : "", ctx.msg);
    CFRelease(disk);
    return 1;
}

static int cmd_verify_volume(DASessionRef session, int argc, char **argv) {
    const char *target = (argc > 0) ? argv[0] : NULL;
    if (!target) {
        fprintf(stderr, "Usage: diskutil verifyVolume <device|mountpoint>\n");
        return 1;
    }

    DADiskRef disk = resolve_disk_arg(session, target);
    if (!disk) {
        fprintf(stderr, "Could not find disk: %s\n", target);
        return 1;
    }

    char rdev[128];
    snprintf(rdev, sizeof(rdev), "/dev/r%s", DADiskGetBSDName(disk));
    if (access(rdev, F_OK) != 0) {
        snprintf(rdev, sizeof(rdev), "/dev/%s", DADiskGetBSDName(disk));
    }
    CFRelease(disk);

    char *fargv[] = { "/sbin/fsck_hfs", "-n", rdev, NULL };
    pid_t pid = -1;
    int rc = posix_spawn(&pid, "/sbin/fsck_hfs", NULL, NULL, fargv, environ);
    if (rc != 0) {
        fprintf(stderr, "diskutil: failed to launch /sbin/fsck_hfs: %s\n", strerror(rc));
        return 1;
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static void print_usage(void) {
    fprintf(stderr,
            "Usage: diskutil <verb> [options]\n"
            "  list [-plist] [device]\n"
            "  info [-plist] <device|mountpoint>\n"
            "  mount [readOnly] [-mountPoint <path>] <device>\n"
            "  unmount [force] <device|mountpoint>\n"
            "  unmountDisk [force] <device>\n"
            "  eject <device|mountpoint>\n"
            "  verifyVolume <device|mountpoint>\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    const char *verb = argv[1];
    if (strcmp(verb, "-h") == 0 || strcmp(verb, "--help") == 0 || strcmp(verb, "help") == 0) {
        print_usage();
        return 0;
    }

    DASessionRef session = DASessionCreate(kCFAllocatorDefault);
    if (!session) {
        fprintf(stderr, "diskutil: failed to create DASession\n");
        return 1;
    }
    dispatch_queue_t q = dispatch_queue_create("com.apple.diskutil.da", DISPATCH_QUEUE_SERIAL);
    DASessionSetDispatchQueue(session, q);

    int rc = 1;
    if (strcmp(verb, "list") == 0) {
        rc = cmd_list(session, argc - 2, argv + 2);
    } else if (strcmp(verb, "info") == 0 || strcmp(verb, "information") == 0) {
        rc = cmd_info(session, argc - 2, argv + 2);
    } else if (strcmp(verb, "mount") == 0) {
        rc = cmd_mount(session, argc - 2, argv + 2);
    } else if (strcmp(verb, "unmount") == 0 || strcmp(verb, "umount") == 0) {
        rc = cmd_unmount(session, false, argc - 2, argv + 2);
    } else if (strcmp(verb, "unmountDisk") == 0 || strcmp(verb, "umountDisk") == 0) {
        rc = cmd_unmount(session, true, argc - 2, argv + 2);
    } else if (strcmp(verb, "eject") == 0) {
        rc = cmd_eject(session, argc - 2, argv + 2);
    } else if (strcmp(verb, "verifyVolume") == 0) {
        rc = cmd_verify_volume(session, argc - 2, argv + 2);
    } else {
        fprintf(stderr, "diskutil: unknown verb '%s'\n", verb);
        print_usage();
        rc = 1;
    }

    DASessionSetDispatchQueue(session, NULL);
    CFRelease(session);
    dispatch_release(q);
    return rc;
}
