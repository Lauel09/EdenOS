/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration shared disk probing, on-disk header inspection,
 * IOKit IOMedia metadata extraction, and mount/unmount execution.
 */

#include "DADiskProbe.h"
#include "DADisk.h"
#include "DADissenter.h"
#include "DiskArbitration.h"

#include <IOKit/IOKitLib.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

/* Wire tag keys for non-plist CF types (CFURL / CFUUID) */
static CFStringRef const kDAWireVolumePathURL  = CFSTR("__DA_URL_DAVolumePath");
static CFStringRef const kDAWireVolumeUUID     = CFSTR("__DA_UUID_DAVolumeUUID");
static CFStringRef const kDAWireMediaUUID      = CFSTR("__DA_UUID_DAMediaUUID");

bool da_normalize_bsd_name(const char *input, char *out, size_t out_size) {
    if (!input || !out || out_size < 8) return false;
    const char *p = input;
    if (strncmp(p, "/dev/r", 6) == 0) {
        p += 6;
    } else if (strncmp(p, "/dev/", 5) == 0) {
        p += 5;
    } else if (p[0] == 'r' && strncmp(p + 1, "disk", 4) == 0) {
        p += 1;
    }
    if (strncmp(p, "disk", 4) != 0 || !isdigit((unsigned char)p[4])) {
        return false;
    }
    /* Validate pattern: disk[0-9]+(s[0-9]+)* */
    const char *q = p + 4;
    while (isdigit((unsigned char)*q)) q++;
    while (*q == 's') {
        q++;
        if (!isdigit((unsigned char)*q)) return false;
        while (isdigit((unsigned char)*q)) q++;
    }
    if (*q != '\0') return false;
    size_t len = (size_t)(q - p);
    if (len + 1 > out_size) return false;
    memcpy(out, p, len + 1);
    return true;
}

static void add_unique_bsd(char **names, size_t *count, size_t max_names, const char *cand) {
    char norm[64];
    if (*count >= max_names || !da_normalize_bsd_name(cand, norm, sizeof(norm))) return;
    for (size_t i = 0; i < *count; i++) {
        if (strcmp(names[i], norm) == 0) return;
    }
    names[(*count)++] = strdup(norm);
}

static size_t da_collect_bsd_names(char **names, size_t max_names) {
    size_t count = 0;

    /* 1. Primary Apple-faithful source: IOKit IOMedia registry entries */
    io_iterator_t iter = IO_OBJECT_NULL;
    CFMutableDictionaryRef match = IOServiceMatching("IOMedia");
    if (match && IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) == KERN_SUCCESS) {
        io_service_t svc;
        while ((svc = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            CFTypeRef prop = IORegistryEntryCreateCFProperty(svc, CFSTR("BSD Name"), kCFAllocatorDefault, 0);
            if (prop) {
                if (CFGetTypeID(prop) == CFStringGetTypeID()) {
                    char bsd[64];
                    if (CFStringGetCString((CFStringRef)prop, bsd, sizeof(bsd), kCFStringEncodingUTF8)) {
                        add_unique_bsd(names, &count, max_names, bsd);
                    }
                }
                CFRelease(prop);
            }
            IOObjectRelease(svc);
        }
        IOObjectRelease(iter);
    }

    /* 2. Supplement with /dev/disk* directory scan */
    DIR *d = opendir("/dev");
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && count < max_names) {
            if (strncmp(ent->d_name, "disk", 4) == 0) {
                add_unique_bsd(names, &count, max_names, ent->d_name);
            }
        }
        closedir(d);
    }

    /* 3. Direct stat fallback if both IOKit and devfs readdir returned empty */
    if (count == 0) {
        for (int u = 0; u < 8 && count < max_names; u++) {
            char dev[64], bsd[32];
            snprintf(bsd, sizeof(bsd), "disk%d", u);
            snprintf(dev, sizeof(dev), "/dev/%s", bsd);
            struct stat st;
            if (stat(dev, &st) == 0) {
                add_unique_bsd(names, &count, max_names, bsd);
                for (int s = 1; s <= 8 && count < max_names; s++) {
                    snprintf(bsd, sizeof(bsd), "disk%ds%d", u, s);
                    snprintf(dev, sizeof(dev), "/dev/%s", bsd);
                    if (stat(dev, &st) == 0) {
                        add_unique_bsd(names, &count, max_names, bsd);
                    }
                }
            }
        }
    }
    return count;
}

bool da_resolve_mount_bsd_name(const char *mntfromname, const char *mntonname,
                               char *out, size_t out_size) {
    if (mntfromname && da_normalize_bsd_name(mntfromname, out, out_size)) {
        return true;
    }
    if (!mntonname || !mntonname[0]) return false;
    struct stat ms;
    if (stat(mntonname, &ms) != 0) return false;
    char *names[256];
    size_t count = da_collect_bsd_names(names, 256);
    bool found = false;
    for (size_t i = 0; i < count; i++) {
        if (!found) {
            char dev_path[128];
            snprintf(dev_path, sizeof(dev_path), "/dev/%s", names[i]);
            struct stat ds;
            if (stat(dev_path, &ds) == 0 && S_ISBLK(ds.st_mode) && ds.st_rdev == ms.st_dev) {
                if (strlen(names[i]) + 1 <= out_size) {
                    strcpy(out, names[i]);
                    found = true;
                }
            }
        }
        free(names[i]);
    }
    return found;
}

bool da_whole_disk_name(const char *bsd_name, char *out, size_t out_size) {
    char norm[64];
    if (!da_normalize_bsd_name(bsd_name, norm, sizeof(norm))) return false;
    const char *s = strchr(norm + 4, 's');
    size_t len = s ? (size_t)(s - norm) : strlen(norm);
    if (len + 1 > out_size) return false;
    memcpy(out, norm, len);
    out[len] = '\0';
    return true;
}

bool da_is_whole_disk_name(const char *bsd_name) {
    char norm[64];
    if (!da_normalize_bsd_name(bsd_name, norm, sizeof(norm))) return false;
    return strchr(norm + 4, 's') == NULL;
}

static int parse_disk_unit(const char *bsd_name) {
    if (!bsd_name || strncmp(bsd_name, "disk", 4) != 0) return -1;
    return atoi(bsd_name + 4);
}

static uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read_le64(const uint8_t *p) {
    return (uint64_t)read_le32(p) | ((uint64_t)read_le32(p + 4) << 32);
}

static void dict_set_int64(CFMutableDictionaryRef dict, CFStringRef key, int64_t val) {
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &val);
    if (num) {
        CFDictionarySetValue(dict, key, num);
        CFRelease(num);
    }
}

static void dict_set_int32(CFMutableDictionaryRef dict, CFStringRef key, int32_t val) {
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &val);
    if (num) {
        CFDictionarySetValue(dict, key, num);
        CFRelease(num);
    }
}

static void dict_set_cstr(CFMutableDictionaryRef dict, CFStringRef key, const char *s) {
    if (!s || !s[0]) return;
    CFStringRef str = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
    if (str) {
        CFDictionarySetValue(dict, key, str);
        CFRelease(str);
    }
}

static void dict_set_uuid_bytes(CFMutableDictionaryRef dict, CFStringRef key, const uint8_t bytes[16]) {
    bool all_zero = true;
    for (int i = 0; i < 16; i++) {
        if (bytes[i] != 0) { all_zero = false; break; }
    }
    if (all_zero) return;
    CFUUIDBytes ub;
    memcpy(&ub.byte0, bytes, 16);
    CFUUIDRef uuid = CFUUIDCreateFromUUIDBytes(kCFAllocatorDefault, ub);
    if (uuid) {
        CFDictionarySetValue(dict, key, uuid);
        CFRelease(uuid);
    }
}

static void utf16le_to_utf8(const uint8_t *src, size_t nchars, char *dst, size_t dst_sz) {
    size_t o = 0;
    for (size_t i = 0; i < nchars && o + 4 < dst_sz; i++) {
        uint16_t ch = read_le16(src + i * 2);
        if (ch == 0) break;
        if (ch < 0x80) {
            dst[o++] = (char)ch;
        } else if (ch < 0x800) {
            dst[o++] = (char)(0xC0 | (ch >> 6));
            dst[o++] = (char)(0x80 | (ch & 0x3F));
        } else {
            dst[o++] = (char)(0xE0 | (ch >> 12));
            dst[o++] = (char)(0x80 | ((ch >> 6) & 0x3F));
            dst[o++] = (char)(0x80 | (ch & 0x3F));
        }
    }
    dst[o] = '\0';
}

/* Minimal APFS omap leaf lookup to resolve nx_fs_oid[0] -> APSB physical block */
static uint64_t probe_apfs_omap_lookup(int fd, uint32_t blk_sz, uint64_t omap_oid, uint64_t target_oid) {
    if (blk_sz < 4096 || blk_sz > 65536 || omap_oid == 0 || target_oid == 0) return 0;
    uint8_t *blk = (uint8_t *)malloc(blk_sz);
    if (!blk) return 0;

    uint64_t result = 0;
    if (pread(fd, blk, blk_sz, (off_t)(omap_oid * (uint64_t)blk_sz)) == (ssize_t)blk_sz) {
        uint64_t tree_oid = read_le64(blk + 48);
        if (tree_oid > 0 &&
            pread(fd, blk, blk_sz, (off_t)(tree_oid * (uint64_t)blk_sz)) == (ssize_t)blk_sz) {
            uint16_t flags = read_le16(blk + 32);
            uint16_t level = read_le16(blk + 34);
            uint32_t nkeys = read_le32(blk + 36);
            uint16_t toc_off = read_le16(blk + 40);
            uint16_t toc_len = read_le16(blk + 42);
            if (level == 0 && nkeys > 0 && nkeys <= 512) {
                bool fixed_kv = (flags & 0x0004u) != 0;
                bool is_root  = (flags & 0x0001u) != 0;
                uint32_t key_area = 56u + toc_off + toc_len;
                uint32_t val_end  = blk_sz - (is_root ? 40u : 0u);
                for (uint32_t i = 0; i < nkeys; i++) {
                    uint32_t k_off = 0, v_off = 0;
                    if (fixed_kv) {
                        uint32_t e = 56u + toc_off + i * 4u;
                        if (e + 4u > blk_sz) break;
                        k_off = read_le16(blk + e);
                        v_off = read_le16(blk + e + 2u);
                    } else {
                        uint32_t e = 56u + toc_off + i * 8u;
                        if (e + 8u > blk_sz) break;
                        k_off = read_le16(blk + e);
                        v_off = read_le16(blk + e + 4u);
                    }
                    if (key_area + k_off + 16u <= blk_sz && v_off <= val_end && val_end - v_off + 16u <= blk_sz) {
                        uint64_t ok_oid = read_le64(blk + key_area + k_off);
                        if (ok_oid == target_oid) {
                            result = read_le64(blk + (val_end - v_off) + 8u);
                            break;
                        }
                    }
                }
            }
        }
    }
    free(blk);
    return result;
}

/* Probe on-disk filesystem / partition table headers for volume kind, label, and content */
static void probe_ondisk_headers(int fd, bool is_whole, CFMutableDictionaryRef dict) {
    uint8_t buf[4096];
    memset(buf, 0, sizeof(buf));
    ssize_t n = pread(fd, buf, sizeof(buf), 0);
    if (n < 512) return;

    /* Check GPT signature at offset 512 ("EFI PART") */
    if (n >= 1024 && memcmp(buf + 512, "EFI PART", 8) == 0) {
        if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaContentKey)) {
            dict_set_cstr(dict, kDADiskDescriptionMediaContentKey, "GUID_partition_scheme");
        }
        return;
    }

    /* Check APFS Container Superblock ("NXSB" at offset 32) or Volume Superblock ("APSB" at offset 32) */
    if (n >= 1024 && (memcmp(buf + 32, "NXSB", 4) == 0 || memcmp(buf + 32, "APSB", 4) == 0)) {
        bool is_nxsb = (memcmp(buf + 32, "NXSB", 4) == 0);
        dict_set_cstr(dict, kDADiskDescriptionVolumeKindKey, "apfs");
        dict_set_cstr(dict, kDADiskDescriptionVolumeTypeKey, "APFS");
        CFDictionarySetValue(dict, kDADiskDescriptionVolumeMountableKey, kCFBooleanTrue);
        if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaContentKey)) {
            dict_set_cstr(dict, kDADiskDescriptionMediaContentKey, "Apple_APFS");
        }
        if (is_nxsb) {
            uint32_t blk_sz = read_le32(buf + 36);
            if (blk_sz < 4096 || blk_sz > 65536 || (blk_sz & (blk_sz - 1)) != 0) blk_sz = 4096;
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaUUIDKey)) {
                dict_set_uuid_bytes(dict, kDADiskDescriptionMediaUUIDKey, buf + 72);
            }
            uint64_t omap_oid = read_le64(buf + 160);
            uint64_t fs_oid0  = read_le64(buf + 184);
            uint64_t apsb_blk = probe_apfs_omap_lookup(fd, blk_sz, omap_oid, fs_oid0);
            if (apsb_blk > 0) {
                uint8_t apsb[1024];
                if (pread(fd, apsb, sizeof(apsb), (off_t)(apsb_blk * (uint64_t)blk_sz)) == (ssize_t)sizeof(apsb) &&
                    memcmp(apsb + 32, "APSB", 4) == 0) {
                    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeUUIDKey)) {
                        dict_set_uuid_bytes(dict, kDADiskDescriptionVolumeUUIDKey, apsb + 240);
                    }
                    char vname[256];
                    memcpy(vname, apsb + 704, sizeof(vname) - 1);
                    vname[sizeof(vname) - 1] = '\0';
                    if (vname[0] != '\0' && !CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeNameKey)) {
                        dict_set_cstr(dict, kDADiskDescriptionVolumeNameKey, vname);
                    }
                }
            }
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeUUIDKey)) {
                dict_set_uuid_bytes(dict, kDADiskDescriptionVolumeUUIDKey, buf + 72);
            }
        } else {
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeUUIDKey)) {
                dict_set_uuid_bytes(dict, kDADiskDescriptionVolumeUUIDKey, buf + 240);
            }
            char vname[256];
            memcpy(vname, buf + 704, sizeof(vname) - 1);
            vname[sizeof(vname) - 1] = '\0';
            if (vname[0] != '\0' && !CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeNameKey)) {
                dict_set_cstr(dict, kDADiskDescriptionVolumeNameKey, vname);
            }
        }
        return;
    }

    /* Check HFS+ / HFSX volume header at offset 1024 */
    if (n >= 1536) {
        uint16_t sig = read_be16(buf + 1024);
        if (sig == 0x482B || sig == 0x4858) { /* 'H+' or 'HX' */
            dict_set_cstr(dict, kDADiskDescriptionVolumeKindKey, "hfs");
            dict_set_cstr(dict, kDADiskDescriptionVolumeTypeKey,
                          (sig == 0x4858) ? "Mac OS Extended (Case-sensitive)" : "Mac OS Extended");
            CFDictionarySetValue(dict, kDADiskDescriptionVolumeMountableKey, kCFBooleanTrue);
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaContentKey)) {
                dict_set_cstr(dict, kDADiskDescriptionMediaContentKey, "Apple_HFS");
            }
            const uint8_t *fi_uuid = buf + 1024 + 80 + 24;
            uint32_t u0 = read_be32(fi_uuid);
            uint32_t u1 = read_be32(fi_uuid + 4);
            if ((u0 != 0 || u1 != 0) && !CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeUUIDKey)) {
                CFUUIDBytes ub;
                memset(&ub, 0, sizeof(ub));
                memcpy(&ub.byte0, fi_uuid, 8);
                ub.byte8 = 0x80;
                ub.byte9 = 0x00;
                CFUUIDRef uuid = CFUUIDCreateFromUUIDBytes(kCFAllocatorDefault, ub);
                if (uuid) {
                    CFDictionarySetValue(dict, kDADiskDescriptionVolumeUUIDKey, uuid);
                    CFRelease(uuid);
                }
            }
            return;
        }
    }

    /* Check exFAT / FAT12/16/32 boot sector */
    if (buf[510] == 0x55 && buf[511] == 0xAA) {
        if (memcmp(buf + 3, "EXFAT   ", 8) == 0) {
            dict_set_cstr(dict, kDADiskDescriptionVolumeKindKey, "exfat");
            dict_set_cstr(dict, kDADiskDescriptionVolumeTypeKey, "ExFAT");
            CFDictionarySetValue(dict, kDADiskDescriptionVolumeMountableKey, kCFBooleanTrue);
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaContentKey)) {
                dict_set_cstr(dict, kDADiskDescriptionMediaContentKey, "Microsoft Basic Data");
            }
            uint32_t serial = read_le32(buf + 100);
            if (serial != 0 && !CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeUUIDKey)) {
                uint8_t ub[16];
                memset(ub, 0, sizeof(ub));
                ub[0] = 'E'; ub[1] = 'X'; ub[2] = 'F'; ub[3] = 'T';
                ub[6] = 0x40;
                ub[8] = 0x80;
                ub[12] = (uint8_t)((serial >> 24) & 0xFF);
                ub[13] = (uint8_t)((serial >> 16) & 0xFF);
                ub[14] = (uint8_t)((serial >> 8) & 0xFF);
                ub[15] = (uint8_t)(serial & 0xFF);
                dict_set_uuid_bytes(dict, kDADiskDescriptionVolumeUUIDKey, ub);
            }
            uint8_t bps_shift = buf[108];
            uint8_t spc_shift = buf[109];
            uint32_t heap_off = read_le32(buf + 88);
            uint32_t root_clu = read_le32(buf + 96);
            if (bps_shift >= 9 && bps_shift <= 12 && spc_shift <= 16 && root_clu >= 2) {
                uint64_t bps = 1ULL << bps_shift;
                uint64_t clu_sz = bps << spc_shift;
                uint64_t root_off = ((uint64_t)heap_off + (uint64_t)(root_clu - 2) * (1ULL << spc_shift)) * bps;
                size_t scan_sz = (clu_sz > 16384) ? 16384 : (size_t)clu_sz;
                uint8_t *rbuf = (uint8_t *)malloc(scan_sz);
                if (rbuf) {
                    ssize_t rn = pread(fd, rbuf, scan_sz, (off_t)root_off);
                    for (ssize_t off = 0; off + 32 <= rn; off += 32) {
                        uint8_t etype = rbuf[off];
                        if (etype == 0x00) break;
                        if (etype == 0x83) {
                            uint8_t clen = rbuf[off + 1];
                            if (clen > 11) clen = 11;
                            if (clen > 0) {
                                char vname[64];
                                utf16le_to_utf8(rbuf + off + 2, clen, vname, sizeof(vname));
                                if (vname[0] != '\0' && !CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeNameKey)) {
                                    dict_set_cstr(dict, kDADiskDescriptionVolumeNameKey, vname);
                                }
                            }
                            break;
                        }
                    }
                    free(rbuf);
                }
            }
            return;
        }

        bool is_fat32 = (memcmp(buf + 82, "FAT32", 5) == 0);
        bool is_fat16 = (memcmp(buf + 54, "FAT", 3) == 0);
        if (is_fat32 || is_fat16) {
            dict_set_cstr(dict, kDADiskDescriptionVolumeKindKey, "msdos");
            dict_set_cstr(dict, kDADiskDescriptionVolumeTypeKey,
                          is_fat32 ? "MS-DOS (FAT32)" : "MS-DOS (FAT16)");
            CFDictionarySetValue(dict, kDADiskDescriptionVolumeMountableKey, kCFBooleanTrue);
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaContentKey)) {
                dict_set_cstr(dict, kDADiskDescriptionMediaContentKey,
                              is_fat32 ? "DOS_FAT_32" : "DOS_FAT_16");
            }
            const uint8_t *lbl = is_fat32 ? (buf + 71) : (buf + 43);
            char vname[12];
            memcpy(vname, lbl, 11);
            vname[11] = '\0';
            for (int i = 10; i >= 0 && vname[i] == ' '; i--) vname[i] = '\0';
            if (vname[0] != '\0' && strcmp(vname, "NO NAME") != 0 &&
                !CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeNameKey)) {
                dict_set_cstr(dict, kDADiskDescriptionVolumeNameKey, vname);
            }
            return;
        }
        /* Otherwise on a whole disk, it's an MBR partition scheme */
        if (is_whole && !CFDictionaryContainsKey(dict, kDADiskDescriptionMediaContentKey)) {
            dict_set_cstr(dict, kDADiskDescriptionMediaContentKey, "FDisk_partition_scheme");
        }
    }
}

/* Populate IOKit IOMedia and ancestor IOBlockStorageDevice properties */
static void probe_iokit_properties(const char *bsd_name, CFMutableDictionaryRef dict) {
    CFMutableDictionaryRef matching = IOBSDNameMatching(kIOMasterPortDefault, 0, bsd_name);
    if (!matching) return;

    io_service_t service = IOServiceGetMatchingService(kIOMasterPortDefault, matching);
    if (service == IO_OBJECT_NULL) return;

    /* Media path in IOService plane */
    io_string_t path_buf;
    if (IORegistryEntryGetPath(service, kIOServicePlane, path_buf) == KERN_SUCCESS) {
        dict_set_cstr(dict, kDADiskDescriptionMediaPathKey, path_buf);
    }

    CFMutableDictionaryRef props = NULL;
    if (IORegistryEntryCreateCFProperties(service, &props, kCFAllocatorDefault, 0) == KERN_SUCCESS && props) {
        CFTypeRef val;
        if ((val = CFDictionaryGetValue(props, CFSTR("Size"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaSizeKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("Preferred Block Size"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaBlockSizeKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("Content"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaContentKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("Whole"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaWholeKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("Leaf"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaLeafKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("Writable"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaWritableKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("Ejectable"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaEjectableKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("Removable"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaRemovableKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("BSD Major"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaBSDMajorKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("BSD Minor"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaBSDMinorKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("BSD Unit"))) != NULL)
            CFDictionarySetValue(dict, kDADiskDescriptionMediaBSDUnitKey, val);
        if ((val = CFDictionaryGetValue(props, CFSTR("UUID"))) != NULL &&
            CFGetTypeID(val) == CFStringGetTypeID()) {
            CFUUIDRef uuid = CFUUIDCreateFromString(kCFAllocatorDefault, (CFStringRef)val);
            if (uuid) {
                CFDictionarySetValue(dict, kDADiskDescriptionMediaUUIDKey, uuid);
                CFRelease(uuid);
            }
        }
        CFRelease(props);
    }

    /* Walk parents to find device model/vendor/protocol/internal characteristics */
    io_registry_entry_t cur = service;
    IOObjectRetain(cur);
    for (int depth = 0; depth < 8; depth++) {
        io_registry_entry_t parent = IO_OBJECT_NULL;
        if (IORegistryEntryGetParentEntry(cur, kIOServicePlane, &parent) != KERN_SUCCESS ||
            parent == IO_OBJECT_NULL) {
            break;
        }
        CFMutableDictionaryRef pprops = NULL;
        if (IORegistryEntryCreateCFProperties(parent, &pprops, kCFAllocatorDefault, 0) == KERN_SUCCESS && pprops) {
            CFDictionaryRef dev_chars = (CFDictionaryRef)CFDictionaryGetValue(pprops, CFSTR("Device Characteristics"));
            if (dev_chars && CFGetTypeID(dev_chars) == CFDictionaryGetTypeID()) {
                CFTypeRef v;
                if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceModelKey) &&
                    (v = CFDictionaryGetValue(dev_chars, CFSTR("Product Name"))) != NULL) {
                    CFDictionarySetValue(dict, kDADiskDescriptionDeviceModelKey, v);
                }
                if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceVendorKey) &&
                    (v = CFDictionaryGetValue(dev_chars, CFSTR("Vendor Name"))) != NULL) {
                    CFDictionarySetValue(dict, kDADiskDescriptionDeviceVendorKey, v);
                }
                if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceRevisionKey) &&
                    (v = CFDictionaryGetValue(dev_chars, CFSTR("Product Revision Level"))) != NULL) {
                    CFDictionarySetValue(dict, kDADiskDescriptionDeviceRevisionKey, v);
                }
            }
            CFDictionaryRef proto_chars = (CFDictionaryRef)CFDictionaryGetValue(pprops, CFSTR("Protocol Characteristics"));
            if (proto_chars && CFGetTypeID(proto_chars) == CFDictionaryGetTypeID()) {
                CFTypeRef v;
                if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceProtocolKey) &&
                    (v = CFDictionaryGetValue(proto_chars, CFSTR("Physical Interconnect"))) != NULL) {
                    CFDictionarySetValue(dict, kDADiskDescriptionDeviceProtocolKey, v);
                }
                if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceInternalKey) &&
                    (v = CFDictionaryGetValue(proto_chars, CFSTR("Physical Interconnect Location"))) != NULL &&
                    CFGetTypeID(v) == CFStringGetTypeID()) {
                    Boolean internal = (CFStringCompare((CFStringRef)v, CFSTR("Internal"), 0) == kCFCompareEqualTo);
                    CFDictionarySetValue(dict, kDADiskDescriptionDeviceInternalKey,
                                         internal ? kCFBooleanTrue : kCFBooleanFalse);
                }
            }
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDevicePathKey)) {
                io_string_t dpath;
                if (IORegistryEntryGetPath(parent, kIOServicePlane, dpath) == KERN_SUCCESS) {
                    dict_set_cstr(dict, kDADiskDescriptionDevicePathKey, dpath);
                }
            }
            CFRelease(pprops);
        }
        IOObjectRelease(cur);
        cur = parent;
    }
    IOObjectRelease(cur);
    IOObjectRelease(service);
}

/* Check if whole disk has child partitions (to set DAMediaLeaf accurately) */
static bool whole_disk_has_partitions(const char *whole_name) {
    char *names[256];
    size_t count = da_collect_bsd_names(names, 256);
    size_t wlen = strlen(whole_name);
    bool found = false;
    for (size_t i = 0; i < count; i++) {
        if (!found &&
            strncmp(names[i], whole_name, wlen) == 0 &&
            names[i][wlen] == 's' &&
            isdigit((unsigned char)names[i][wlen + 1])) {
            found = true;
        }
        free(names[i]);
    }
    return found;
}

CFDictionaryRef da_probe_disk_description(const char *bsd_name_in) {
    char bsd_name[64];
    if (!da_normalize_bsd_name(bsd_name_in, bsd_name, sizeof(bsd_name))) {
        return NULL;
    }

    char dev_path[128], rdev_path[128];
    snprintf(dev_path, sizeof(dev_path), "/dev/%s", bsd_name);
    snprintf(rdev_path, sizeof(rdev_path), "/dev/r%s", bsd_name);

    struct stat st;
    if (stat(dev_path, &st) != 0) {
        return NULL;
    }

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 32,
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;

    bool is_whole = da_is_whole_disk_name(bsd_name);
    int unit = parse_disk_unit(bsd_name);

    /* Core BSD identity */
    dict_set_cstr(dict, kDADiskDescriptionMediaBSDNameKey, bsd_name);
    dict_set_int32(dict, kDADiskDescriptionMediaBSDMajorKey, (int32_t)major(st.st_rdev));
    dict_set_int32(dict, kDADiskDescriptionMediaBSDMinorKey, (int32_t)minor(st.st_rdev));
    if (unit >= 0) {
        dict_set_int32(dict, kDADiskDescriptionMediaBSDUnitKey, (int32_t)unit);
        dict_set_int32(dict, kDADiskDescriptionDeviceUnitKey, (int32_t)unit);
    }
    CFDictionarySetValue(dict, kDADiskDescriptionMediaWholeKey,
                         is_whole ? kCFBooleanTrue : kCFBooleanFalse);
    dict_set_cstr(dict, kDADiskDescriptionMediaKindKey, "IOMedia");
    dict_set_cstr(dict, kDADiskDescriptionMediaNameKey, bsd_name);

    /* 1. Query IOKit IOMedia & ancestor device properties */
    probe_iokit_properties(bsd_name, dict);

    /* 2. Query block size, block count, and on-disk headers via device ioctls */
    int fd = open(rdev_path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) fd = open(dev_path, O_RDONLY | O_NONBLOCK);
    if (fd >= 0) {
        uint32_t blk_size = 0;
        uint64_t blk_count = 0;
        if (ioctl(fd, DKIOCGETBLOCKSIZE, &blk_size) == 0 && blk_size > 0) {
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaBlockSizeKey)) {
                dict_set_int32(dict, kDADiskDescriptionMediaBlockSizeKey, (int32_t)blk_size);
            }
        }
        if (ioctl(fd, DKIOCGETBLOCKCOUNT, &blk_count) == 0 && blk_count > 0 && blk_size > 0) {
            int64_t total_bytes = (int64_t)(blk_count * (uint64_t)blk_size);
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaSizeKey)) {
                dict_set_int64(dict, kDADiskDescriptionMediaSizeKey, total_bytes);
            }
        }
        uint32_t is_writable = 1;
        if (ioctl(fd, DKIOCISWRITABLE, &is_writable) == 0) {
            if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaWritableKey)) {
                CFDictionarySetValue(dict, kDADiskDescriptionMediaWritableKey,
                                     is_writable ? kCFBooleanTrue : kCFBooleanFalse);
            }
        }
        probe_ondisk_headers(fd, is_whole, dict);
        close(fd);
    }

    /* 3. Cross-check mounted filesystems via getfsstat(2) */
    int n_fs = getfsstat(NULL, 0, MNT_NOWAIT);
    if (n_fs > 0) {
        struct statfs *fs_list = (struct statfs *)calloc((size_t)n_fs, sizeof(struct statfs));
        if (fs_list) {
            int got = getfsstat(fs_list, n_fs * (int)sizeof(struct statfs), MNT_NOWAIT);
            for (int i = 0; i < got; i++) {
                char mnt_bsd[64];
                if (da_resolve_mount_bsd_name(fs_list[i].f_mntfromname, fs_list[i].f_mntonname,
                                              mnt_bsd, sizeof(mnt_bsd)) &&
                    strcmp(mnt_bsd, bsd_name) == 0) {
                    /* Found active mount! Preserve probed exfat/apfs kind over generic fuse fstype */
                    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeKindKey) ||
                        strcmp(fs_list[i].f_fstypename, "fuse") != 0) {
                        dict_set_cstr(dict, kDADiskDescriptionVolumeKindKey, fs_list[i].f_fstypename);
                    }
                    CFDictionarySetValue(dict, kDADiskDescriptionVolumeMountableKey, kCFBooleanTrue);
                    CFDictionarySetValue(dict, kDADiskDescriptionVolumeNetworkKey,
                                         (fs_list[i].f_flags & MNT_LOCAL) ? kCFBooleanFalse : kCFBooleanTrue);

                    CFStringRef mnt_str = CFStringCreateWithCString(
                        kCFAllocatorDefault, fs_list[i].f_mntonname, kCFStringEncodingUTF8);
                    if (mnt_str) {
                        CFURLRef url = CFURLCreateWithFileSystemPath(
                            kCFAllocatorDefault, mnt_str, kCFURLPOSIXPathStyle, true);
                        if (url) {
                            CFDictionarySetValue(dict, kDADiskDescriptionVolumePathKey, url);
                            CFRelease(url);
                        }
                        CFRelease(mnt_str);
                    }

                    /* Derive volume name from mount point if not already set */
                    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeNameKey)) {
                        if (strcmp(fs_list[i].f_mntonname, "/") == 0) {
                            dict_set_cstr(dict, kDADiskDescriptionVolumeNameKey, "EdenOS");
                        } else {
                            const char *base = strrchr(fs_list[i].f_mntonname, '/');
                            dict_set_cstr(dict, kDADiskDescriptionVolumeNameKey,
                                          (base && base[1]) ? (base + 1) : bsd_name);
                        }
                    }

                    /* Fallback size from statfs if ioctl/IOKit did not provide it */
                    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaSizeKey) &&
                        fs_list[i].f_blocks > 0 && fs_list[i].f_bsize > 0) {
                        dict_set_int64(dict, kDADiskDescriptionMediaSizeKey,
                                       (int64_t)((uint64_t)fs_list[i].f_blocks * (uint64_t)fs_list[i].f_bsize));
                    }
                    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaBlockSizeKey) &&
                        fs_list[i].f_bsize > 0) {
                        dict_set_int32(dict, kDADiskDescriptionMediaBlockSizeKey, (int32_t)fs_list[i].f_bsize);
                    }
                    break;
                }
            }
            free(fs_list);
        }
    }

    /* 4. Fill sensible defaults for standard macOS keys when absent */
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaLeafKey)) {
        bool is_leaf = !is_whole || !whole_disk_has_partitions(bsd_name);
        CFDictionarySetValue(dict, kDADiskDescriptionMediaLeafKey,
                             is_leaf ? kCFBooleanTrue : kCFBooleanFalse);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeMountableKey)) {
        CFDictionarySetValue(dict, kDADiskDescriptionVolumeMountableKey, kCFBooleanFalse);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeNetworkKey)) {
        CFDictionarySetValue(dict, kDADiskDescriptionVolumeNetworkKey, kCFBooleanFalse);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaWritableKey)) {
        CFDictionarySetValue(dict, kDADiskDescriptionMediaWritableKey, kCFBooleanTrue);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaEjectableKey)) {
        CFDictionarySetValue(dict, kDADiskDescriptionMediaEjectableKey, kCFBooleanFalse);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaRemovableKey)) {
        CFDictionarySetValue(dict, kDADiskDescriptionMediaRemovableKey, kCFBooleanFalse);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceInternalKey)) {
        CFDictionarySetValue(dict, kDADiskDescriptionDeviceInternalKey, kCFBooleanTrue);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceProtocolKey)) {
        dict_set_cstr(dict, kDADiskDescriptionDeviceProtocolKey, "VirtIO");
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionDeviceModelKey)) {
        dict_set_cstr(dict, kDADiskDescriptionDeviceModelKey, "Virtual Disk");
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaBlockSizeKey)) {
        dict_set_int32(dict, kDADiskDescriptionMediaBlockSizeKey, 512);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionMediaSizeKey)) {
        dict_set_int64(dict, kDADiskDescriptionMediaSizeKey, 0);
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionBusNameKey)) {
        dict_set_cstr(dict, kDADiskDescriptionBusNameKey, "PCI");
    }
    if (!CFDictionaryContainsKey(dict, kDADiskDescriptionBusPathKey)) {
        dict_set_cstr(dict, kDADiskDescriptionBusPathKey, "IODeviceTree:/");
    }
    /* If mountable without a VolumeName, give it a deterministic fallback name */
    if (CFDictionaryGetValue(dict, kDADiskDescriptionVolumeMountableKey) == kCFBooleanTrue &&
        !CFDictionaryContainsKey(dict, kDADiskDescriptionVolumeNameKey)) {
        dict_set_cstr(dict, kDADiskDescriptionVolumeNameKey, bsd_name);
    }

    return dict;
}

static int cmp_bsd_name(const void *a, const void *b) {
    const char *sa = *(const char * const *)a;
    const char *sb = *(const char * const *)b;
    int ua = parse_disk_unit(sa);
    int ub = parse_disk_unit(sb);
    if (ua != ub) return (ua < ub) ? -1 : 1;
    return strcmp(sa, sb);
}

CFDictionaryRef da_probe_all_disks(void) {
    CFMutableDictionaryRef result = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 16,
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    if (!result) return NULL;

    char *names[256];
    size_t count = da_collect_bsd_names(names, 256);

    qsort(names, count, sizeof(names[0]), cmp_bsd_name);

    for (size_t i = 0; i < count; i++) {
        CFDictionaryRef desc = da_probe_disk_description(names[i]);
        if (desc) {
            CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, names[i], kCFStringEncodingUTF8);
            if (k) {
                CFDictionarySetValue(result, k, desc);
                CFRelease(k);
            }
            CFRelease(desc);
        }
        free(names[i]);
    }
    return result;
}

CFDataRef da_serialize_plist(CFPropertyListRef plist) {
    if (!plist) return NULL;
    return CFPropertyListCreateData(kCFAllocatorDefault, plist,
                                    kCFPropertyListXMLFormat_v1_0, 0, NULL);
}

CFPropertyListRef da_deserialize_plist(const void *bytes, size_t len) {
    if (!bytes || len == 0) return NULL;
    CFDataRef data = CFDataCreateWithBytesNoCopy(
        kCFAllocatorDefault, (const UInt8 *)bytes, (CFIndex)len, kCFAllocatorNull);
    if (!data) return NULL;
    CFPropertyListRef plist = CFPropertyListCreateWithData(
        kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
    CFRelease(data);
    return plist;
}

CFDictionaryRef da_desc_to_wire(CFDictionaryRef desc) {
    if (!desc) return NULL;
    CFMutableDictionaryRef wire = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, desc);
    if (!wire) return NULL;

    CFTypeRef url = CFDictionaryGetValue(wire, kDADiskDescriptionVolumePathKey);
    if (url && CFGetTypeID(url) == CFURLGetTypeID()) {
        CFStringRef s = CFURLCopyFileSystemPath((CFURLRef)url, kCFURLPOSIXPathStyle);
        CFDictionaryRemoveValue(wire, kDADiskDescriptionVolumePathKey);
        if (s) {
            CFDictionarySetValue(wire, kDAWireVolumePathURL, s);
            CFRelease(s);
        }
    }

    CFTypeRef vuuid = CFDictionaryGetValue(wire, kDADiskDescriptionVolumeUUIDKey);
    if (vuuid && CFGetTypeID(vuuid) == CFUUIDGetTypeID()) {
        CFStringRef s = CFUUIDCreateString(kCFAllocatorDefault, (CFUUIDRef)vuuid);
        CFDictionaryRemoveValue(wire, kDADiskDescriptionVolumeUUIDKey);
        if (s) {
            CFDictionarySetValue(wire, kDAWireVolumeUUID, s);
            CFRelease(s);
        }
    }

    CFTypeRef muuid = CFDictionaryGetValue(wire, kDADiskDescriptionMediaUUIDKey);
    if (muuid && CFGetTypeID(muuid) == CFUUIDGetTypeID()) {
        CFStringRef s = CFUUIDCreateString(kCFAllocatorDefault, (CFUUIDRef)muuid);
        CFDictionaryRemoveValue(wire, kDADiskDescriptionMediaUUIDKey);
        if (s) {
            CFDictionarySetValue(wire, kDAWireMediaUUID, s);
            CFRelease(s);
        }
    }

    return wire;
}

CFDictionaryRef da_desc_from_wire(CFDictionaryRef wire) {
    if (!wire) return NULL;
    CFMutableDictionaryRef desc = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, wire);
    if (!desc) return NULL;

    CFTypeRef p = CFDictionaryGetValue(desc, kDAWireVolumePathURL);
    if (p && CFGetTypeID(p) == CFStringGetTypeID()) {
        CFURLRef url = CFURLCreateWithFileSystemPath(
            kCFAllocatorDefault, (CFStringRef)p, kCFURLPOSIXPathStyle, true);
        if (url) {
            CFDictionarySetValue(desc, kDADiskDescriptionVolumePathKey, url);
            CFRelease(url);
        }
        CFDictionaryRemoveValue(desc, kDAWireVolumePathURL);
    }

    CFTypeRef vu = CFDictionaryGetValue(desc, kDAWireVolumeUUID);
    if (vu && CFGetTypeID(vu) == CFStringGetTypeID()) {
        CFUUIDRef uuid = CFUUIDCreateFromString(kCFAllocatorDefault, (CFStringRef)vu);
        if (uuid) {
            CFDictionarySetValue(desc, kDADiskDescriptionVolumeUUIDKey, uuid);
            CFRelease(uuid);
        }
        CFDictionaryRemoveValue(desc, kDAWireVolumeUUID);
    }

    CFTypeRef mu = CFDictionaryGetValue(desc, kDAWireMediaUUID);
    if (mu && CFGetTypeID(mu) == CFStringGetTypeID()) {
        CFUUIDRef uuid = CFUUIDCreateFromString(kCFAllocatorDefault, (CFStringRef)mu);
        if (uuid) {
            CFDictionarySetValue(desc, kDADiskDescriptionMediaUUIDKey, uuid);
            CFRelease(uuid);
        }
        CFDictionaryRemoveValue(desc, kDAWireMediaUUID);
    }

    return desc;
}

CFArrayRef da_diff_descriptions(CFDictionaryRef old_desc, CFDictionaryRef new_desc) {
    if (!old_desc || !new_desc) return NULL;
    CFMutableArrayRef changed = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!changed) return NULL;

    /* Check keys in new_desc */
    CFIndex n_new = CFDictionaryGetCount(new_desc);
    if (n_new > 0) {
        const void **keys = (const void **)malloc((size_t)n_new * sizeof(void *));
        const void **vals = (const void **)malloc((size_t)n_new * sizeof(void *));
        if (keys && vals) {
            CFDictionaryGetKeysAndValues(new_desc, keys, vals);
            for (CFIndex i = 0; i < n_new; i++) {
                CFTypeRef old_v = CFDictionaryGetValue(old_desc, keys[i]);
                if (!old_v || !CFEqual(old_v, vals[i])) {
                    CFArrayAppendValue(changed, keys[i]);
                }
            }
        }
        free(keys);
        free(vals);
    }

    /* Check keys removed from old_desc */
    CFIndex n_old = CFDictionaryGetCount(old_desc);
    if (n_old > 0) {
        const void **keys = (const void **)malloc((size_t)n_old * sizeof(void *));
        if (keys) {
            CFDictionaryGetKeysAndValues(old_desc, keys, NULL);
            for (CFIndex i = 0; i < n_old; i++) {
                if (!CFDictionaryContainsKey(new_desc, keys[i])) {
                    CFArrayAppendValue(changed, keys[i]);
                }
            }
        }
        free(keys);
    }

    if (CFArrayGetCount(changed) == 0) {
        CFRelease(changed);
        return NULL;
    }
    return changed;
}

static int run_spawn_wait(const char *path, char *const argv[]) {
    pid_t pid = -1;
    int rc = posix_spawn(&pid, path, NULL, NULL, argv, environ);
    if (rc != 0) return -rc;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) continue;
        return -errno;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 1;
}

static void mkdir_p(const char *path) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static int32_t mount_single_partition(const char *bsd_name,
                                      const char *mount_path,
                                      const char * const *args,
                                      size_t num_args,
                                      char *status_msg,
                                      size_t status_msg_size) {
    CFDictionaryRef desc = da_probe_disk_description(bsd_name);
    if (!desc) {
        if (status_msg) snprintf(status_msg, status_msg_size, "Disk %s not found", bsd_name);
        return kDAReturnNotFound;
    }

    /* Already mounted? */
    CFURLRef cur_url = (CFURLRef)CFDictionaryGetValue(desc, kDADiskDescriptionVolumePathKey);
    if (cur_url) {
        CFRelease(desc);
        return kDAReturnSuccess;
    }

    /* Determine filesystem type */
    char fstype[32] = "hfs";
    CFStringRef kind = (CFStringRef)CFDictionaryGetValue(desc, kDADiskDescriptionVolumeKindKey);
    if (kind && CFGetTypeID(kind) == CFStringGetTypeID()) {
        CFStringGetCString(kind, fstype, sizeof(fstype), kCFStringEncodingUTF8);
    }

    /* Determine mount point */
    char mnt[PATH_MAX];
    if (mount_path && mount_path[0] == '/') {
        snprintf(mnt, sizeof(mnt), "%s", mount_path);
    } else {
        char vname[128] = "";
        CFStringRef vn = (CFStringRef)CFDictionaryGetValue(desc, kDADiskDescriptionVolumeNameKey);
        if (vn && CFGetTypeID(vn) == CFStringGetTypeID()) {
            CFStringGetCString(vn, vname, sizeof(vname), kCFStringEncodingUTF8);
        }
        if (vname[0] == '\0' || strcmp(vname, "/") == 0) {
            snprintf(vname, sizeof(vname), "%s", bsd_name);
        }
        /* Sanitize slashes in volume name */
        for (char *p = vname; *p; p++) {
            if (*p == '/') *p = '_';
        }
        snprintf(mnt, sizeof(mnt), "/Volumes/%s", vname);
    }
    CFRelease(desc);

    mkdir_p(mnt);

    char dev[128];
    snprintf(dev, sizeof(dev), "/dev/%s", bsd_name);

    /* Choose mount helper */
    const char *helper = "/sbin/mount";
    char helper_buf[64];
    snprintf(helper_buf, sizeof(helper_buf), "/sbin/mount_%s", fstype);
    bool have_specific = (access(helper_buf, X_OK) == 0);
    if (have_specific) helper = helper_buf;

    char *argv[64];
    int argc = 0;
    argv[argc++] = (char *)helper;
    if (!have_specific) {
        argv[argc++] = "-t";
        argv[argc++] = fstype;
    }
    for (size_t i = 0; i < num_args && argc < 58; i++) {
        if (args[i] && args[i][0]) {
            argv[argc++] = "-o";
            argv[argc++] = (char *)args[i];
        }
    }
    argv[argc++] = dev;
    argv[argc++] = mnt;
    argv[argc] = NULL;

    int rc = run_spawn_wait(helper, argv);
    if (rc != 0) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Mount of %s (%s) on %s failed (rc=%d)", dev, fstype, mnt, rc);
        }
        return kDAReturnError;
    }
    return kDAReturnSuccess;
}

int32_t da_perform_mount(const char *bsd_name_in,
                         const char *mount_path,
                         uint32_t options,
                         const char * const *args,
                         size_t num_args,
                         char *status_msg,
                         size_t status_msg_size) {
    char bsd_name[64];
    if (!da_normalize_bsd_name(bsd_name_in, bsd_name, sizeof(bsd_name))) {
        if (status_msg) snprintf(status_msg, status_msg_size, "Invalid disk name");
        return kDAReturnBadArgument;
    }

    if ((options & kDADiskMountOptionWhole) || da_is_whole_disk_name(bsd_name)) {
        char whole[64];
        da_whole_disk_name(bsd_name, whole, sizeof(whole));
        if (whole_disk_has_partitions(whole)) {
            CFDictionaryRef all = da_probe_all_disks();
            int mounted_any = 0;
            int32_t last_err = kDAReturnNotFound;
            if (all) {
                CFIndex n = CFDictionaryGetCount(all);
                const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
                const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
                if (keys && vals) {
                    CFDictionaryGetKeysAndValues(all, keys, vals);
                    for (CFIndex i = 0; i < n; i++) {
                        char kbuf[64], kw[64];
                        CFStringGetCString((CFStringRef)keys[i], kbuf, sizeof(kbuf), kCFStringEncodingUTF8);
                        if (!da_is_whole_disk_name(kbuf) &&
                            da_whole_disk_name(kbuf, kw, sizeof(kw)) &&
                            strcmp(kw, whole) == 0) {
                            CFDictionaryRef pd = (CFDictionaryRef)vals[i];
                            if (CFDictionaryGetValue(pd, kDADiskDescriptionVolumeMountableKey) == kCFBooleanTrue) {
                                int32_t r = mount_single_partition(kbuf, mount_path, args, num_args, status_msg, status_msg_size);
                                if (r == kDAReturnSuccess) mounted_any = 1;
                                else last_err = r;
                            }
                        }
                    }
                }
                free(keys);
                free(vals);
                CFRelease(all);
            }
            return mounted_any ? kDAReturnSuccess : last_err;
        }
    }

    return mount_single_partition(bsd_name, mount_path, args, num_args, status_msg, status_msg_size);
}

static int32_t da_errno_to_return(int err) {
    switch (err) {
        case 0:
            return kDAReturnSuccess;
        case ENOENT:
        case ENXIO:
        case ENODEV:
            return kDAReturnNotFound;
        case EBUSY:
            return kDAReturnBusy;
        case EACCES:
        case EPERM:
            return kDAReturnNotPermitted;
        case EROFS:
            return kDAReturnNotWritable;
        case ENOTTY:
        case ENOTSUP:
#if defined(EOPNOTSUPP) && (EOPNOTSUPP != ENOTSUP)
        case EOPNOTSUPP:
#endif
        case EINVAL:
            return kDAReturnUnsupported;
        default:
            return kDAReturnError;
    }
}

typedef struct {
    int (*getfsstat_fn)(struct statfs *buf, int bufsize, int flags);
    int (*statfs_fn)(const char *path, struct statfs *buf);
    bool (*resolve_mount_bsd_fn)(const char *mntfromname, const char *mntonname,
                                 char *out, size_t out_size);
    void *(*calloc_fn)(size_t count, size_t size);
    int (*unmount_fn)(const char *dir, int flags);
    int (*rmdir_fn)(const char *path);
    CFDictionaryRef (*probe_desc_fn)(const char *bsd_name);
    int (*open_rdev_fn)(const char *path, int oflag);
    int (*ioctl_eject_fn)(int fd, unsigned long req);
    int (*close_fn)(int fd);
} da_eject_unmount_ops_t;

static int da_real_open_rdev(const char *path, int oflag) {
    return open(path, oflag);
}

static int da_real_ioctl_eject(int fd, unsigned long req) {
    return ioctl(fd, req, 0);
}

static const da_eject_unmount_ops_t kDARealOps = {
    .getfsstat_fn         = getfsstat,
    .statfs_fn            = statfs,
    .resolve_mount_bsd_fn = da_resolve_mount_bsd_name,
    .calloc_fn            = calloc,
    .unmount_fn           = unmount,
    .rmdir_fn             = rmdir,
    .probe_desc_fn        = da_probe_disk_description,
    .open_rdev_fn         = da_real_open_rdev,
    .ioctl_eject_fn       = da_real_ioctl_eject,
    .close_fn             = close,
};

static const da_eject_unmount_ops_t *g_da_ops = &kDARealOps;

#ifdef DA_UNIT_TEST
void da_test_set_eject_unmount_ops(const da_eject_unmount_ops_t *ops);
void da_test_set_eject_unmount_ops(const da_eject_unmount_ops_t *ops) {
    g_da_ops = ops ? ops : &kDARealOps;
}
#endif

static int32_t da_snapshot_mounts(const da_eject_unmount_ops_t *ops,
                                  struct statfs **fs_list_out,
                                  int *got_out,
                                  char *status_msg,
                                  size_t status_msg_size) {
    *fs_list_out = NULL;
    *got_out = 0;

    if (!ops || !ops->getfsstat_fn || !ops->calloc_fn) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size, "Cannot query mounted filesystems");
        }
        return kDAReturnError;
    }

    int n_fs = ops->getfsstat_fn(NULL, 0, MNT_NOWAIT);
    if (n_fs <= 0) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Cannot identify root disk: failed to query mounted filesystems");
        }
        return kDAReturnError;
    }

    struct statfs *fs_list = (struct statfs *)ops->calloc_fn((size_t)n_fs, sizeof(struct statfs));
    if (!fs_list) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Out of memory while verifying root disk");
        }
        return kDAReturnNoResources;
    }

    int got = ops->getfsstat_fn(fs_list, n_fs * (int)sizeof(struct statfs), MNT_NOWAIT);
    if (got <= 0) {
        free(fs_list);
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Cannot identify root disk: failed to read mounted filesystems");
        }
        return kDAReturnError;
    }

    *fs_list_out = fs_list;
    *got_out = got;
    return kDAReturnSuccess;
}

static bool da_find_root_whole_disk_in_mounts(const struct statfs *fs_list,
                                              int got,
                                              const da_eject_unmount_ops_t *ops,
                                              char *root_whole_out,
                                              size_t root_whole_size) {
    if (!ops || !root_whole_out || root_whole_size < 8) return false;
    root_whole_out[0] = '\0';

    for (int i = 0; i < got; i++) {
        if (strcmp(fs_list[i].f_mntonname, "/") == 0) {
            char mnt_bsd[64];
            if (ops->resolve_mount_bsd_fn(fs_list[i].f_mntfromname, fs_list[i].f_mntonname,
                                          mnt_bsd, sizeof(mnt_bsd)) &&
                da_whole_disk_name(mnt_bsd, root_whole_out, root_whole_size)) {
                return true;
            }
        }
    }

    struct statfs root_sf;
    memset(&root_sf, 0, sizeof(root_sf));
    if (ops->statfs_fn("/", &root_sf) == 0) {
        char root_bsd[64];
        if (ops->resolve_mount_bsd_fn(root_sf.f_mntfromname, "/",
                                      root_bsd, sizeof(root_bsd)) &&
            da_whole_disk_name(root_bsd, root_whole_out, root_whole_size)) {
            return true;
        }
    }

    return false;
}

/*
 * Fail-closed check: returns kDAReturnSuccess ONLY if the disk holding "/"
 * was positively identified AND is different from `whole`.
 */
static int32_t da_ensure_not_root_whole_disk_in_mounts(const char *whole,
                                                       const struct statfs *fs_list,
                                                       int got,
                                                       const da_eject_unmount_ops_t *ops,
                                                       const char *action_verb,
                                                       char *status_msg,
                                                       size_t status_msg_size) {
    char root_whole[64];
    if (!da_find_root_whole_disk_in_mounts(fs_list, got, ops, root_whole, sizeof(root_whole))) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Cannot identify root disk; refusing to %s %s", action_verb, whole);
        }
        return kDAReturnError;
    }

    if (strcmp(root_whole, whole) == 0) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Disk %s contains the root volume and cannot be %sed", whole, action_verb);
        }
        return kDAReturnBusy;
    }

    return kDAReturnSuccess;
}

static int32_t da_ensure_not_root_whole_disk(const char *whole,
                                             const da_eject_unmount_ops_t *ops,
                                             const char *action_verb,
                                             char *status_msg,
                                             size_t status_msg_size) {
    struct statfs *fs_list = NULL;
    int got = 0;
    int32_t snap_rc = da_snapshot_mounts(ops, &fs_list, &got, status_msg, status_msg_size);
    if (snap_rc != kDAReturnSuccess) {
        return snap_rc;
    }
    int32_t rc = da_ensure_not_root_whole_disk_in_mounts(whole, fs_list, got, ops,
                                                         action_verb, status_msg, status_msg_size);
    free(fs_list);
    return rc;
}

static int32_t unmount_single_partition_ops(const char *bsd_name,
                                            uint32_t options,
                                            char *status_msg,
                                            size_t status_msg_size,
                                            const da_eject_unmount_ops_t *ops) {
    int n_fs = ops->getfsstat_fn(NULL, 0, MNT_NOWAIT);
    if (n_fs < 0) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size, "Failed to query mounted filesystems");
        }
        return kDAReturnError;
    }
    if (n_fs == 0) {
        if (status_msg) snprintf(status_msg, status_msg_size, "Disk %s is not mounted", bsd_name);
        return kDAReturnNotMounted;
    }

    struct statfs *fs_list = (struct statfs *)ops->calloc_fn((size_t)n_fs, sizeof(struct statfs));
    if (!fs_list) return kDAReturnNoResources;

    int got = ops->getfsstat_fn(fs_list, n_fs * (int)sizeof(struct statfs), MNT_NOWAIT);
    if (got < 0) {
        free(fs_list);
        if (status_msg) {
            snprintf(status_msg, status_msg_size, "Failed to read mounted filesystems");
        }
        return kDAReturnError;
    }
    char mnt_path[PATH_MAX] = "";
    for (int i = 0; i < got; i++) {
        char mnt_bsd[64];
        if (ops->resolve_mount_bsd_fn(fs_list[i].f_mntfromname, fs_list[i].f_mntonname,
                                      mnt_bsd, sizeof(mnt_bsd)) &&
            strcmp(mnt_bsd, bsd_name) == 0) {
            snprintf(mnt_path, sizeof(mnt_path), "%s", fs_list[i].f_mntonname);
            break;
        }
    }
    free(fs_list);

    if (mnt_path[0] == '\0') {
        if (status_msg) snprintf(status_msg, status_msg_size, "Disk %s is not mounted", bsd_name);
        return kDAReturnNotMounted;
    }

    if (strcmp(mnt_path, "/") == 0) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Disk %s is mounted on / and cannot be unmounted", bsd_name);
        }
        return kDAReturnBusy;
    }

    int flags = (options & kDADiskUnmountOptionForce) ? MNT_FORCE : 0;
    if (ops->unmount_fn(mnt_path, flags) != 0) {
        int err = errno;
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Unmount of %s (%s) failed: %s", bsd_name, mnt_path, strerror(err));
        }
        return da_errno_to_return(err);
    }

    /* Clean up auto-created mountpoint under /Volumes if empty */
    if (strncmp(mnt_path, "/Volumes/", 9) == 0) {
        ops->rmdir_fn(mnt_path);
    }
    return kDAReturnSuccess;
}

static int32_t da_perform_unmount_ops(const char *bsd_name_in,
                                      uint32_t options,
                                      char *status_msg,
                                      size_t status_msg_size,
                                      const da_eject_unmount_ops_t *ops) {
    char bsd_name[64];
    if (!da_normalize_bsd_name(bsd_name_in, bsd_name, sizeof(bsd_name))) {
        if (status_msg) snprintf(status_msg, status_msg_size, "Invalid disk name");
        return kDAReturnBadArgument;
    }

    if ((options & kDADiskUnmountOptionWhole) || da_is_whole_disk_name(bsd_name)) {
        char whole[64];
        da_whole_disk_name(bsd_name, whole, sizeof(whole));
        struct statfs *fs_list = NULL;
        int got = 0;
        int32_t snap_rc = da_snapshot_mounts(ops, &fs_list, &got, status_msg, status_msg_size);
        if (snap_rc != kDAReturnSuccess) {
            return snap_rc;
        }

        /* Fail closed: refuse if / cannot be identified or lives on `whole` BEFORE unmounting anything. */
        int32_t root_rc = da_ensure_not_root_whole_disk_in_mounts(
            whole, fs_list, got, ops, "unmount", status_msg, status_msg_size);
        if (root_rc != kDAReturnSuccess) {
            free(fs_list);
            return root_rc;
        }

        for (int i = 0; i < got; i++) {
            char mnt_bsd[64], mw[64];
            if (ops->resolve_mount_bsd_fn(fs_list[i].f_mntfromname, fs_list[i].f_mntonname,
                                          mnt_bsd, sizeof(mnt_bsd)) &&
                da_whole_disk_name(mnt_bsd, mw, sizeof(mw)) &&
                strcmp(mw, whole) == 0) {
                int32_t r = unmount_single_partition_ops(mnt_bsd, options,
                                                         status_msg, status_msg_size, ops);
                if (r != kDAReturnSuccess && r != kDAReturnNotMounted) {
                    free(fs_list);
                    return r;
                }
            }
        }
        free(fs_list);
        return kDAReturnSuccess;
    }

    return unmount_single_partition_ops(bsd_name, options, status_msg, status_msg_size, ops);
}

int32_t da_perform_unmount(const char *bsd_name_in,
                           uint32_t options,
                           char *status_msg,
                           size_t status_msg_size) {
    return da_perform_unmount_ops(bsd_name_in, options, status_msg, status_msg_size, g_da_ops);
}

int32_t da_perform_eject(const char *bsd_name_in,
                         uint32_t options,
                         char *status_msg,
                         size_t status_msg_size) {
    const da_eject_unmount_ops_t *ops = g_da_ops;
    char whole[64];
    if (!da_whole_disk_name(bsd_name_in, whole, sizeof(whole))) {
        if (status_msg) snprintf(status_msg, status_msg_size, "Invalid disk name");
        return kDAReturnBadArgument;
    }

    /* Check disk existence and ejectability before unmounting any volumes. */
    CFDictionaryRef desc = ops->probe_desc_fn(whole);
    if (!desc) {
        if (status_msg) snprintf(status_msg, status_msg_size, "Disk %s not found", whole);
        return kDAReturnNotFound;
    }
    bool is_ejectable = (CFDictionaryGetValue(desc, kDADiskDescriptionMediaEjectableKey) == kCFBooleanTrue);
    CFRelease(desc);

    /* Fail closed: refuse if / cannot be identified or lives on `whole` BEFORE unmounting anything. */
    int32_t root_rc = da_ensure_not_root_whole_disk(whole, ops, "eject", status_msg, status_msg_size);
    if (root_rc != kDAReturnSuccess) {
        return root_rc;
    }

    if (!is_ejectable) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size, "Disk %s is not ejectable", whole);
        }
        return kDAReturnUnsupported;
    }

    int32_t rc = da_perform_unmount_ops(whole, kDADiskUnmountOptionWhole,
                                        status_msg, status_msg_size, ops);
    if (rc != kDAReturnSuccess && rc != kDAReturnNotMounted) {
        return rc;
    }

    char rdev[128];
    snprintf(rdev, sizeof(rdev), "/dev/r%s", whole);
    int fd = ops->open_rdev_fn(rdev, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        int err = errno;
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Failed to open %s for eject: %s", rdev, strerror(err));
        }
        return da_errno_to_return(err);
    }

    int io_rc = ops->ioctl_eject_fn(fd, DKIOCEJECT);
    int io_err = (io_rc != 0) ? errno : 0;
    ops->close_fn(fd);

    if (io_rc != 0) {
        if (status_msg) {
            snprintf(status_msg, status_msg_size,
                     "Eject of %s failed: %s", rdev, strerror(io_err));
        }
        return da_errno_to_return(io_err);
    }

    (void)options;
    return kDAReturnSuccess;
}
