/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden-rootgrow -- grow the booted EDENROOT GPT partition and its HFS+
 * volume to fill the disk the image was written to, at boot.
 *
 * Runs once per boot as a LaunchDaemon (org.edenos.rootgrow).  It stores no
 * state: every boot re-checks the disk against the booted partition and the
 * HFS+ volume header, and does only the steps whose condition is still true.
 *
 *   1. Gates: -no_rootgrow boot-arg, root read-only, root is the matched
 *      boot-uuid partition on a whole disk, 512-byte sectors, valid primary
 *      GPT, EDENROOT is the last used partition, first partition >= LBA 66.
 *   2. Protective MBR check-and-fix every boot: 0xEE entry size =
 *      min(total_sectors - 1, 0xFFFFFFFF).
 *   3. Journaling (only when a resize will follow; a same-size disk stays
 *      unjournaled): turn journaling on at runtime the way hfsutil_jnl.c
 *      does, sized from the post-grow partition size.  This runs before any
 *      GPT write so a power cut during the grow still mounts and replays.
 *   4. GPT grow (disk bigger than partition): backup array + backup header
 *      at the new end first, then the new primary array at LBA 34 (or LBA 2
 *      if the old array was at LBA 34), then the primary header last; both
 *      new headers set FirstUsableLBA = 66.
 *      Each raw write is followed by DKIOCSYNCHRONIZE.  Then
 *      IOServiceRequestProbe on IOGUIDPartitionScheme and wait for the root
 *      IOMedia to report the new size.  Then fsctl(HFSIOC_RESIZE_VOLUME).
 *
 * Test hook: boot-arg -rootgrow_powercut=<backup|primary|header|mbr|journal|
 * hfs> stops (and logs) right after that step, so a gate can kill QEMU
 * there and check the next boot resumes.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/disk.h>
#include <sys/fcntl.h>
#include <sys/fsctl.h>
#include <sys/ioccom.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define HFS_ENABLE_JOURNALING 0x082969
#define HFSIOC_RESIZE_VOLUME _IOW('h', 2, u_int64_t)

#define GPT_FIRST_USABLE 66ULL

/* usbdisk.py pads the image to a 1 MiB boundary (1-2 MiB of tail slack after
 * the root partition), so a disk the size of the image must stay a no-op and
 * remain unjournaled.  Only treat the disk as grown when the usable tail left
 * after the partition can give it at least this much space. */
#define MIN_GROW_BYTES (8ULL * 1024 * 1024)

static const uint8_t HFS_TYPE_GUID[16] = {
    0x00, 0x53, 0x46, 0x48, 0x00, 0x00, 0xAA, 0x11,
    0xAA, 0x11, 0x00, 0x30, 0x65, 0x43, 0xEC, 0xAC
};

/* --- little/big endian byte access (no unaligned struct access) --------- */

static uint16_t rd16le(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd64le(const uint8_t *p)
{
    return (uint64_t)rd32le(p) | ((uint64_t)rd32le(p + 4) << 32);
}

static void wr32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void wr64le(uint8_t *p, uint64_t v)
{
    wr32le(p, (uint32_t)v); wr32le(p + 4, (uint32_t)(v >> 32));
}

static uint16_t rd16be(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t rd32be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void wr32be(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static void wr64be(uint8_t *p, uint64_t v)
{
    wr32be(p, (uint32_t)(v >> 32)); wr32be(p + 4, (uint32_t)v);
}

static uint32_t crc32_buf(const uint8_t *p, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1)));
    }
    return crc ^ 0xFFFFFFFFu;
}

/* --- one log line per run ------------------------------------------------ */

static void finish(const char *fmt, ...)
{
    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    int fd = open("/dev/console", O_WRONLY | O_NOCTTY);
    if (fd >= 0) {
        char line[1024];
        int n = snprintf(line, sizeof(line), "eden-rootgrow: %s\n", msg);
        if (n > 0) {
            ssize_t w = write(fd, line, (size_t)n);
            (void)w;
        }
        close(fd);
    } else {
        fprintf(stderr, "eden-rootgrow: %s\n", msg);
    }
}

/* --- raw I/O helpers ----------------------------------------------------- */

static int pread_full(int fd, void *buf, size_t len, uint64_t off)
{
    uint8_t *p = buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int pwrite_full(int fd, const void *buf, size_t len, uint64_t off)
{
    const uint8_t *p = buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

/* Flush the media so a power cut cannot reorder writes. */
static int flush_disk(int fd)
{
    dk_synchronize_t syn;
    memset(&syn, 0, sizeof(syn));
    if (ioctl(fd, DKIOCSYNCHRONIZE, &syn) == 0) return 0;
    if (fsync(fd) == 0) return 0;
    return -1;
}

/* --- boot args / boot-uuid / root device --------------------------------- */

static bool bootarg_present(const char *args, const char *tok)
{
    size_t tl = strlen(tok);
    const char *p = args;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\n') p++;
        const char *start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
        if ((size_t)(p - start) == tl && strncmp(start, tok, tl) == 0)
            return true;
    }
    return false;
}

static bool bootarg_value(const char *args, const char *prefix,
                          char *out, size_t outsz)
{
    size_t pl = strlen(prefix);
    const char *p = args;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\n') p++;
        const char *start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
        if ((size_t)(p - start) > pl && strncmp(start, prefix, pl) == 0) {
            size_t n = (size_t)(p - start) - pl;
            if (n >= outsz) return false;
            memcpy(out, start + pl, n);
            out[n] = '\0';
            return true;
        }
    }
    return false;
}

static bool read_boot_uuid(char *out, size_t outsz)
{
    io_registry_entry_t chosen = IORegistryEntryFromPath(kIOMasterPortDefault,
                                                         "IODeviceTree:/chosen");
    if (chosen == MACH_PORT_NULL) return false;
    CFTypeRef prop = IORegistryEntryCreateCFProperty(chosen, CFSTR("boot-uuid"),
                                                     kCFAllocatorDefault, 0);
    IOObjectRelease(chosen);
    if (!prop) return false;
    bool ok = false;
    if (CFGetTypeID(prop) == CFStringGetTypeID()) {
        ok = CFStringGetCString((CFStringRef)prop, out, (CFIndex)outsz,
                                kCFStringEncodingUTF8);
    } else if (CFGetTypeID(prop) == CFDataGetTypeID()) {
        /* The loader publishes boot-uuid as an OSData C string (bytes + NUL). */
        CFIndex len = CFDataGetLength((CFDataRef)prop);
        if (len > 0 && (size_t)len < outsz) {
            CFDataGetBytes((CFDataRef)prop, CFRangeMake(0, len), (UInt8 *)out);
            out[(size_t)len] = '\0';
            ok = true;
        }
    }
    CFRelease(prop);
    return ok && out[0] != '\0';
}

static bool cf_string_copy(CFTypeRef prop, char *out, size_t outsz)
{
    if (!prop || CFGetTypeID(prop) != CFStringGetTypeID()) return false;
    return CFStringGetCString((CFStringRef)prop, out, (CFIndex)outsz,
                              kCFStringEncodingUTF8) != false;
}

/* Find the IOMedia partition whose "UUID" matches the loader's boot-uuid,
 * together with its parent IOGUIDPartitionScheme and whole-disk media.
 * statfs("/").f_mntfromname is just "root_device", so the IORegistry is the
 * reliable way to learn which /dev/rdiskN and /dev/rdiskN sM are root. */
static int find_boot_media(const char *bootuuid,
                           io_registry_entry_t *part_out,
                           io_registry_entry_t *scheme_out,
                           char *part_bsd, size_t part_sz,
                           char *whole_bsd, size_t whole_sz)
{
    CFMutableDictionaryRef match = IOServiceMatching("IOMedia");
    if (!match) return -1;
    io_iterator_t iter = 0;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) != KERN_SUCCESS)
        return -1;
    io_registry_entry_t found_part = 0, found_scheme = 0;
    io_service_t svc;
    while ((svc = IOIteratorNext(iter))) {
        if (found_part) {
            IOObjectRelease(svc);
            continue;
        }
        CFTypeRef uuid = IORegistryEntryCreateCFProperty(svc, CFSTR("UUID"),
                                                         kCFAllocatorDefault, 0);
        char u[64];
        bool match_uuid = cf_string_copy(uuid, u, sizeof(u)) &&
                          strcasecmp(u, bootuuid) == 0;
        if (uuid) CFRelease(uuid);
        if (!match_uuid) {
            IOObjectRelease(svc);
            continue;
        }
        CFTypeRef whole = IORegistryEntryCreateCFProperty(svc, CFSTR("Whole"),
                                                          kCFAllocatorDefault, 0);
        bool is_whole = whole && CFGetTypeID(whole) == CFBooleanGetTypeID() &&
                        CFBooleanGetValue((CFBooleanRef)whole);
        if (whole) CFRelease(whole);
        if (is_whole) {
            IOObjectRelease(svc);
            continue;
        }
        CFTypeRef pname = IORegistryEntryCreateCFProperty(svc, CFSTR("BSD Name"),
                                                          kCFAllocatorDefault, 0);
        bool ok_name = cf_string_copy(pname, part_bsd, part_sz);
        if (pname) CFRelease(pname);
        if (!ok_name) {
            IOObjectRelease(svc);
            continue;
        }

        io_registry_entry_t scheme = 0, wmedia = 0;
        if (IORegistryEntryGetParentEntry(svc, kIOServicePlane, &scheme) != KERN_SUCCESS) {
            IOObjectRelease(svc);
            continue;
        }
        char cls[128] = "";
        if (IOObjectGetClass(scheme, cls) != KERN_SUCCESS ||
            strcmp(cls, "IOGUIDPartitionScheme") != 0 ||
            IORegistryEntryGetParentEntry(scheme, kIOServicePlane, &wmedia) != KERN_SUCCESS) {
            IOObjectRelease(scheme);
            IOObjectRelease(svc);
            continue;
        }
        CFTypeRef wwhole = IORegistryEntryCreateCFProperty(wmedia, CFSTR("Whole"),
                                                           kCFAllocatorDefault, 0);
        bool w_is_whole = wwhole && CFGetTypeID(wwhole) == CFBooleanGetTypeID() &&
                          CFBooleanGetValue((CFBooleanRef)wwhole);
        if (wwhole) CFRelease(wwhole);
        CFTypeRef wname = IORegistryEntryCreateCFProperty(wmedia, CFSTR("BSD Name"),
                                                          kCFAllocatorDefault, 0);
        bool ok_wname = cf_string_copy(wname, whole_bsd, whole_sz);
        if (wname) CFRelease(wname);
        IOObjectRelease(wmedia);
        if (!w_is_whole || !ok_wname) {
            IOObjectRelease(scheme);
            IOObjectRelease(svc);
            continue;
        }
        found_part = svc;
        found_scheme = scheme;
    }
    IOObjectRelease(iter);
    if (!found_part) {
        if (found_scheme) IOObjectRelease(found_scheme);
        return -1;
    }
    *part_out = found_part;
    *scheme_out = found_scheme;
    return 0;
}

/* --- GPT parsing --------------------------------------------------------- */

struct gpt_state {
    uint8_t hdr[512];
    uint32_t hdr_size;
    uint64_t my_lba;
    uint64_t alt_lba;
    uint64_t first_usable;
    uint64_t last_usable;
    uint64_t entries_lba;
    uint32_t num_entries;
    uint32_t entry_size;
    uint32_t entries_crc;
    uint8_t *entries;
    size_t entries_bytes;
    int root_idx;
    uint64_t root_start;
    uint64_t root_end;
};

static void gpt_guid_str(const uint8_t *g, char out[37])
{
    static const char hex[] = "0123456789ABCDEF";
    size_t i = 0;
    int b;
    for (b = 3; b >= 0; b--) {
        out[i++] = hex[g[b] >> 4];
        out[i++] = hex[g[b] & 15];
    }
    out[i++] = '-';
    for (b = 5; b >= 4; b--) {
        out[i++] = hex[g[b] >> 4];
        out[i++] = hex[g[b] & 15];
    }
    out[i++] = '-';
    for (b = 7; b >= 6; b--) {
        out[i++] = hex[g[b] >> 4];
        out[i++] = hex[g[b] & 15];
    }
    out[i++] = '-';
    for (b = 8; b < 10; b++) {
        out[i++] = hex[g[b] >> 4];
        out[i++] = hex[g[b] & 15];
    }
    out[i++] = '-';
    for (b = 10; b < 16; b++) {
        out[i++] = hex[g[b] >> 4];
        out[i++] = hex[g[b] & 15];
    }
    out[i] = '\0';
}

static bool gpt_name_is(const uint8_t *name72, const char *want)
{
    size_t n = strlen(want) + 1; /* incl NUL */
    for (size_t i = 0; i < n; i++) {
        uint16_t ch = rd16le(name72 + i * 2);
        if (ch != (uint16_t)(unsigned char)want[i]) return false;
    }
    return true;
}

static bool name_is_eden_root(const uint8_t *name72)
{
    /* Disks installed with older image tools use RAVYNROOT. */
    return gpt_name_is(name72, "EDENROOT") || gpt_name_is(name72, "RAVYNROOT");
}

static bool entry_type_all_zero(const uint8_t *entry)
{
    for (int i = 0; i < 16; i++)
        if (entry[i]) return false;
    return true;
}

static const char *parse_gpt(int fd, uint64_t total_sectors, struct gpt_state *g)
{
    memset(g, 0, sizeof(*g));
    g->root_idx = -1;

    if (pread_full(fd, g->hdr, 512, 512) != 0)
        return "cannot read LBA 1";
    if (memcmp(g->hdr, "EFI PART", 8) != 0)
        return "bad signature";
    g->hdr_size = rd32le(g->hdr + 12);
    if (g->hdr_size < 92 || g->hdr_size > 512)
        return "bad header size";
    uint32_t stored_crc = rd32le(g->hdr + 16);
    uint8_t tmp[512];
    memcpy(tmp, g->hdr, 512);
    wr32le(tmp + 16, 0);
    if (crc32_buf(tmp, g->hdr_size) != stored_crc)
        return "header CRC";
    g->my_lba = rd64le(g->hdr + 24);
    g->alt_lba = rd64le(g->hdr + 32);
    g->first_usable = rd64le(g->hdr + 40);
    g->last_usable = rd64le(g->hdr + 48);
    g->entries_lba = rd64le(g->hdr + 72);
    g->num_entries = rd32le(g->hdr + 80);
    g->entry_size = rd32le(g->hdr + 84);
    g->entries_crc = rd32le(g->hdr + 88);
    if (g->my_lba != 1)
        return "MyLBA != 1";
    if (g->num_entries == 0 || g->num_entries > 1024)
        return "bad entry count";
    if (g->entry_size < 128 || g->entry_size > 512)
        return "bad entry size";
    g->entries_bytes = (size_t)g->num_entries * (size_t)g->entry_size;
    if (g->entries_bytes % 512 != 0)
        return "entry array not sector aligned";
    uint64_t array_sectors = g->entries_bytes / 512;
    if (array_sectors > 32)
        return "entry array larger than 32 sectors";
    if (g->entries_lba < 2 || g->entries_lba > total_sectors ||
        array_sectors > total_sectors - g->entries_lba)
        return "entry array outside disk";
    if (g->last_usable >= total_sectors || g->first_usable > g->last_usable)
        return "bad usable LBA range";

    g->entries = malloc(g->entries_bytes);
    if (!g->entries) return "out of memory";
    if (pread_full(fd, g->entries, g->entries_bytes, g->entries_lba * 512) != 0) {
        free(g->entries); g->entries = NULL;
        return "cannot read entry array";
    }
    if (crc32_buf(g->entries, g->entries_bytes) != g->entries_crc) {
        free(g->entries); g->entries = NULL;
        return "entry array CRC";
    }

    int found = -1;
    uint64_t min_start = UINT64_MAX;
    for (uint32_t i = 0; i < g->num_entries; i++) {
        const uint8_t *e = g->entries + (size_t)i * g->entry_size;
        if (entry_type_all_zero(e)) continue;
        uint64_t start = rd64le(e + 32);
        uint64_t end = rd64le(e + 40);
        if (start > end || end >= total_sectors) {
            free(g->entries); g->entries = NULL;
            return "partition outside disk";
        }
        if (start < min_start) min_start = start;
        if (memcmp(e, HFS_TYPE_GUID, 16) == 0 && name_is_eden_root(e + 56) &&
            found < 0) {
            found = (int)i;
            g->root_start = start;
            g->root_end = end;
        }
    }
    if (found < 0) {
        free(g->entries); g->entries = NULL;
        return "no EDENROOT partition";
    }
    for (uint32_t i = 0; i < g->num_entries; i++) {
        if ((int)i == found) continue;
        const uint8_t *e = g->entries + (size_t)i * g->entry_size;
        if (entry_type_all_zero(e)) continue;
        if (rd64le(e + 40) >= g->root_start) {
            free(g->entries); g->entries = NULL;
            return "EDENROOT is not the last partition";
        }
    }
    if (min_start < GPT_FIRST_USABLE) {
        free(g->entries); g->entries = NULL;
        return "first partition starts before LBA 66";
    }
    g->root_idx = found;
    return NULL;
}

/* --- HFS+ volume header -------------------------------------------------- */

static bool read_hfs_volume(int fd, uint64_t part_start_byte,
                            uint32_t *block_size, uint64_t *vol_bytes,
                            uint32_t *journal_info_block)
{
    uint8_t vh[512];
    if (pread_full(fd, vh, 512, part_start_byte + 1024) != 0)
        return false;
    uint16_t sig = rd16be(vh + 0);
    if (sig != 0x482B && sig != 0x4858) return false;
    uint32_t bs = rd32be(vh + 40);
    uint32_t tb = rd32be(vh + 44);
    if (bs < 512 || (bs & (bs - 1)) != 0 || bs > (1u << 20) || tb == 0)
        return false;
    *block_size = bs;
    *journal_info_block = rd32be(vh + 12);
    *vol_bytes = (uint64_t)tb * (uint64_t)bs;
    return true;
}

/* --- journal enable (mirrors hfsutil_jnl.c DoMakeJournaled) -------------- */

static int get_phys_extent(const char *path, uint32_t block_size,
                           uint64_t *start_byte, uint64_t *size_out,
                           char *err, size_t errsz)
{
    int f = open(path, O_RDONLY);
    if (f < 0) {
        snprintf(err, errsz, "open %s: %s", path, strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(f, &st) != 0) {
        snprintf(err, errsz, "fstat %s: %s", path, strerror(errno));
        close(f);
        return -1;
    }
    if (st.st_size <= 0 || (uint64_t)st.st_size % block_size != 0) {
        snprintf(err, errsz, "%s size %lld not a multiple of %u",
                 path, (long long)st.st_size, block_size);
        close(f);
        return -1;
    }
    off_t start = -1;
    for (off_t pos = 0; pos < st.st_size; pos += (off_t)block_size) {
        struct log2phys l2p;
        memset(&l2p, 0, sizeof(l2p));
        if (lseek(f, pos, SEEK_SET) != pos) {
            snprintf(err, errsz, "lseek %s: %s", path, strerror(errno));
            close(f);
            return -1;
        }
        if (fcntl(f, F_LOG2PHYS, &l2p) != 0) {
            snprintf(err, errsz, "F_LOG2PHYS %s: %s", path, strerror(errno));
            close(f);
            return -1;
        }
        if (start < 0) {
            start = l2p.l2p_devoffset;
        } else if (l2p.l2p_devoffset != start + pos) {
            snprintf(err, errsz, "%s not contiguous at %lld",
                     path, (long long)pos);
            close(f);
            return -1;
        }
    }
    close(f);
    if (start < 0 || ((uint64_t)start % block_size) != 0) {
        snprintf(err, errsz, "%s start not block aligned", path);
        return -1;
    }
    *start_byte = (uint64_t)start;
    *size_out = (uint64_t)st.st_size;
    return 0;
}

static int enable_journal(uint64_t target_bytes, uint32_t block_size,
                          struct statfs *sfs, uint64_t *journal_size_out,
                          char *err, size_t errsz)
{
    /* Leftovers from a crash during an earlier enable attempt: start over. */
    unlink("/.journal");
    unlink("/.journal_info_block");

    /* Same scaling as hfsutil_jnl.c, from the volume size after growing. */
    uint64_t scale = target_bytes / (100ULL * 1024 * 1024 * 1024);
    uint64_t jsize = 8ULL * 1024 * 1024 * (scale + 1);
    if (jsize > 512ULL * 1024 * 1024) jsize = 512ULL * 1024 * 1024;
    jsize -= jsize % block_size;
    if (jsize < 2ULL * 1024 * 1024) {
        snprintf(err, errsz, "journal size %llu too small",
                 (unsigned long long)jsize);
        return -1;
    }

    int jfd = open("/.journal", O_CREAT | O_TRUNC | O_RDWR, 0);
    if (jfd < 0) {
        snprintf(err, errsz, "create .journal: %s", strerror(errno));
        return -1;
    }
    (void)fchmod(jfd, 0);
    (void)fcntl(jfd, F_NOCACHE, 1);

    /* Allocate contiguous space; on failure halve and retry (hfsutil). */
    for (;;) {
        fstore_t fst;
        memset(&fst, 0, sizeof(fst));
        fst.fst_flags = F_ALLOCATECONTIG | F_ALLOCATEALL;
        fst.fst_length = (off_t)jsize;
        fst.fst_posmode = F_PEOFPOSMODE;
        if (fcntl(jfd, F_PREALLOCATE, &fst) >= 0) break;
        if (jsize >= 4ULL * 1024 * 1024) {
            jsize /= 2;
            jsize -= jsize % block_size;
            if (ftruncate(jfd, 0) != 0) {
                snprintf(err, errsz, "truncate .journal: %s", strerror(errno));
                close(jfd); unlink("/.journal");
                return -1;
            }
            continue;
        }
        snprintf(err, errsz, "preallocate .journal: %s", strerror(errno));
        close(jfd); unlink("/.journal");
        return -1;
    }

    size_t zlen = 1u << 20;
    if ((uint64_t)zlen > jsize) zlen = (size_t)jsize;
    uint8_t *zbuf = calloc(1, zlen);
    if (!zbuf) {
        snprintf(err, errsz, "out of memory");
        close(jfd); unlink("/.journal");
        return -1;
    }
    uint64_t off = 0;
    while (off < jsize) {
        size_t chunk = (jsize - off < zlen) ? (size_t)(jsize - off) : zlen;
        if (pwrite_full(jfd, zbuf, chunk, off) != 0) {
            snprintf(err, errsz, "write .journal: %s", strerror(errno));
            free(zbuf); close(jfd); unlink("/.journal");
            return -1;
        }
        off += chunk;
    }
    free(zbuf);
    if (fsync(jfd) != 0) {
        snprintf(err, errsz, "fsync .journal: %s", strerror(errno));
        close(jfd); unlink("/.journal");
        return -1;
    }
    close(jfd);
    (void)chflags("/.journal", UF_HIDDEN);

    uint64_t jstart_byte = 0, jfile_size = 0;
    if (get_phys_extent("/.journal", block_size, &jstart_byte, &jfile_size,
                        err, errsz) != 0) {
        unlink("/.journal");
        return -1;
    }
    if (jfile_size != jsize) {
        snprintf(err, errsz, ".journal size %llu != %llu",
                 (unsigned long long)jfile_size, (unsigned long long)jsize);
        unlink("/.journal");
        return -1;
    }
    uint64_t jstart_block = jstart_byte / block_size;

    int ifd = open("/.journal_info_block", O_CREAT | O_TRUNC | O_RDWR, 0);
    if (ifd < 0) {
        snprintf(err, errsz, "create .journal_info_block: %s", strerror(errno));
        unlink("/.journal");
        return -1;
    }
    (void)fchmod(ifd, 0);
    (void)fcntl(ifd, F_NOCACHE, 1);
    uint8_t *jib = calloc(1, block_size);
    if (!jib) {
        snprintf(err, errsz, "out of memory");
        close(ifd); unlink("/.journal"); unlink("/.journal_info_block");
        return -1;
    }
    wr32be(jib + 0, 1u); /* kJIJournalInFSMask */
    wr64be(jib + 36, jstart_block * (uint64_t)block_size);
    wr64be(jib + 44, jsize);
    if (pwrite_full(ifd, jib, block_size, 0) != 0) {
        snprintf(err, errsz, "write .journal_info_block: %s", strerror(errno));
        free(jib); close(ifd); unlink("/.journal"); unlink("/.journal_info_block");
        return -1;
    }
    free(jib);
    if (fsync(ifd) != 0) {
        snprintf(err, errsz, "fsync .journal_info_block: %s", strerror(errno));
        close(ifd); unlink("/.journal"); unlink("/.journal_info_block");
        return -1;
    }
    close(ifd);
    (void)chflags("/.journal_info_block", UF_HIDDEN);

    uint64_t istart_byte = 0, ifile_size = 0;
    if (get_phys_extent("/.journal_info_block", block_size, &istart_byte,
                        &ifile_size, err, errsz) != 0) {
        unlink("/.journal"); unlink("/.journal_info_block");
        return -1;
    }
    if (ifile_size != block_size) {
        snprintf(err, errsz, ".journal_info_block size %llu != %u",
                 (unsigned long long)ifile_size, block_size);
        unlink("/.journal"); unlink("/.journal_info_block");
        return -1;
    }
    uint64_t jinfo_block = istart_byte / block_size;

    if (chdir("/") != 0) {
        snprintf(err, errsz, "chdir /: %s", strerror(errno));
        unlink("/.journal"); unlink("/.journal_info_block");
        return -1;
    }
    int mib[6];
    mib[0] = CTL_VFS;
    mib[1] = sfs->f_fsid.val[1];
    mib[2] = HFS_ENABLE_JOURNALING;
    mib[3] = (int)jinfo_block;
    mib[4] = (int)jstart_block;
    mib[5] = (int)jsize;
    if (sysctl(mib, 6, NULL, NULL, NULL, 0) != 0) {
        snprintf(err, errsz, "HFS_ENABLE_JOURNALING: %s", strerror(errno));
        unlink("/.journal"); unlink("/.journal_info_block");
        return -1;
    }
    /* The new volume header (journaled bit + JIB) goes into a journal
     * transaction that end_transaction() only schedules asynchronously.
     * Force it out now so a power cut right after this step still mounts
     * the journaled volume and replays. */
    int rfd = open("/", O_RDONLY);
    if (rfd < 0) {
        snprintf(err, errsz, "open /: %s", strerror(errno));
        return -1;
    }
    if (fcntl(rfd, F_FULLFSYNC) != 0) {
        snprintf(err, errsz, "F_FULLFSYNC /: %s", strerror(errno));
        close(rfd);
        return -1;
    }
    close(rfd);
    *journal_size_out = jsize;
    return 0;
}

/* --- partition scheme probe ---------------------------------------------- */

static int request_probe(io_service_t scheme)
{
    return IOServiceRequestProbe(scheme, 0) == KERN_SUCCESS ? 0 : -1;
}

static int wait_root_size(io_registry_entry_t part_media, const char *part_bsd,
                          uint64_t want_bytes, int timeout_ms)
{
    char raw[64];
    snprintf(raw, sizeof(raw), "/dev/r%s", part_bsd);
    int fd = open(raw, O_RDONLY);
    int rc = -1;
    for (int waited = 0; waited < timeout_ms; waited += 100) {
        if (fd >= 0) {
            uint64_t count = 0;
            if (ioctl(fd, DKIOCGETBLOCKCOUNT, &count) == 0 &&
                count >= want_bytes / 512) {
                rc = 0;
                break;
            }
        }
        CFTypeRef sz = IORegistryEntryCreateCFProperty(part_media, CFSTR("Size"),
                                                       kCFAllocatorDefault, 0);
        bool ok = false;
        if (sz && CFGetTypeID(sz) == CFNumberGetTypeID()) {
            int64_t v = 0;
            if (CFNumberGetValue((CFNumberRef)sz, kCFNumberSInt64Type, &v)) {
                ok = (uint64_t)v >= want_bytes;
            }
        }
        if (sz) CFRelease(sz);
        if (ok) {
            rc = 0;
            break;
        }
        usleep(100 * 1000);
    }
    if (fd >= 0) close(fd);
    return rc;
}

/* --- main ---------------------------------------------------------------- */

static int powercut_is(const char *powercut, const char *step)
{
    return powercut && strcmp(powercut, step) == 0;
}

int main(void)
{
    char bootargs[2048];
    size_t ba_len = sizeof(bootargs) - 1;
    bootargs[0] = '\0';
    if (sysctlbyname("kern.bootargs", bootargs, &ba_len, NULL, 0) == 0) {
        if (ba_len < sizeof(bootargs)) bootargs[ba_len] = '\0';
        else bootargs[sizeof(bootargs) - 1] = '\0';
    }
    if (bootarg_present(bootargs, "-no_rootgrow")) {
        finish("stopped: no_rootgrow boot-arg");
        return 0;
    }
    char powercut_buf[64];
    const char *powercut = NULL;
    if (bootarg_value(bootargs, "-rootgrow_powercut=", powercut_buf,
                      sizeof(powercut_buf)))
        powercut = powercut_buf;

    struct statfs sfs;
    if (statfs("/", &sfs) != 0) {
        finish("stopped: statfs / failed: %s", strerror(errno));
        return 0;
    }
    if (sfs.f_flags & MNT_RDONLY) {
        finish("stopped: root is read-only");
        return 0;
    }
    if (strcmp(sfs.f_fstypename, "hfs") != 0) {
        finish("stopped: root is not hfs (%s)", sfs.f_fstypename);
        return 0;
    }

    char bootuuid[64];
    if (!read_boot_uuid(bootuuid, sizeof(bootuuid))) {
        finish("stopped: no /chosen boot-uuid");
        return 0;
    }
    io_registry_entry_t part_media = 0, scheme = 0;
    char part_bsd[32], whole_bsd[32];
    if (find_boot_media(bootuuid, &part_media, &scheme,
                        part_bsd, sizeof(part_bsd),
                        whole_bsd, sizeof(whole_bsd)) != 0) {
        finish("stopped: no GPT partition media matches boot-uuid %s", bootuuid);
        return 0;
    }
    char whole_raw[64];
    snprintf(whole_raw, sizeof(whole_raw), "/dev/r%s", whole_bsd);

    int fd = open(whole_raw, O_RDWR | O_SHLOCK);
    if (fd < 0) {
        finish("stopped: open %s failed: %s", whole_raw, strerror(errno));
        return 0;
    }

    uint32_t sector_size = 0;
    uint64_t total_sectors = 0;
    if (ioctl(fd, DKIOCGETBLOCKSIZE, &sector_size) != 0 ||
        ioctl(fd, DKIOCGETBLOCKCOUNT, &total_sectors) != 0) {
        finish("stopped: cannot read whole-disk geometry");
        close(fd);
        return 0;
    }
    if (sector_size != 512) {
        finish("stopped: sector size %u != 512", sector_size);
        close(fd);
        return 0;
    }

    uint8_t mbr[512];
    if (pread_full(fd, mbr, 512, 0) != 0) {
        finish("stopped: cannot read MBR");
        close(fd);
        return 0;
    }
    if (mbr[510] != 0x55 || mbr[511] != 0xAA) {
        finish("stopped: no valid MBR signature");
        close(fd);
        return 0;
    }
    int mbr_idx = -1;
    for (int i = 0; i < 4; i++) {
        if (mbr[446 + i * 16 + 4] == 0xEE) { mbr_idx = i; break; }
    }
    if (mbr_idx < 0) {
        finish("stopped: no protective MBR (0xEE) entry");
        close(fd);
        return 0;
    }

    struct gpt_state g;
    const char *gerr = parse_gpt(fd, total_sectors, &g);
    if (gerr) {
        finish("stopped: primary GPT invalid (%s)", gerr);
        close(fd);
        return 0;
    }

    char root_uuid[37];
    gpt_guid_str(g.entries + (size_t)g.root_idx * g.entry_size + 16, root_uuid);
    if (strcasecmp(root_uuid, bootuuid) != 0) {
        finish("stopped: boot-uuid %s does not match EDENROOT %s",
               bootuuid, root_uuid);
        free(g.entries);
        close(fd);
        return 0;
    }

    uint32_t hfs_bs = 0, jib0 = 0;
    uint64_t vol_bytes = 0;
    if (!read_hfs_volume(fd, g.root_start * 512, &hfs_bs, &vol_bytes, &jib0)) {
        finish("stopped: invalid HFS+ volume header");
        free(g.entries);
        close(fd);
        return 0;
    }

    /* Make sure the mounted root really is the volume on this partition. */
    if ((uint64_t)sfs.f_blocks * (uint64_t)sfs.f_bsize != vol_bytes) {
        finish("stopped: mounted root (%llu MiB) does not match boot partition volume (%llu MiB)",
               (unsigned long long)(((uint64_t)sfs.f_blocks * (uint64_t)sfs.f_bsize) >> 20),
               (unsigned long long)(vol_bytes >> 20));
        free(g.entries);
        close(fd);
        return 0;
    }

    uint64_t entry_start = g.root_start;
    uint64_t entry_end = g.root_end;
    uint64_t part_bytes_cur = (entry_end - entry_start + 1) * 512;
    if (vol_bytes > part_bytes_cur) {
        finish("stopped: HFS volume (%llu MiB) larger than partition (%llu MiB)",
               (unsigned long long)(vol_bytes >> 20),
               (unsigned long long)(part_bytes_cur >> 20));
        free(g.entries);
        close(fd);
        return 0;
    }

    uint64_t array_sectors = g.entries_bytes / 512;
    uint64_t primary_entries_lba = (g.entries_lba == 34) ? 2 : 34;
    uint64_t new_last_lba = total_sectors - 1;
    uint64_t new_backup_entries_lba = new_last_lba - array_sectors;
    uint64_t new_last_usable = new_backup_entries_lba - 1;

    uint64_t final_end = entry_end;
    uint64_t final_part_bytes = part_bytes_cur;
    if (total_sectors > entry_end + 1 && new_last_usable >= entry_start) {
        uint64_t avail = (new_last_usable - entry_start + 1) * 512;
        uint64_t rounded = avail - (avail % hfs_bs);
        uint64_t cand_end = entry_start + rounded / 512 - 1;
        if (cand_end > entry_end &&
            rounded >= part_bytes_cur + MIN_GROW_BYTES) {
            final_end = cand_end;
            final_part_bytes = rounded;
        }
    }
    int need_gpt = (final_end > entry_end) ? 1 : 0;
    uint64_t target_bytes = final_part_bytes - (final_part_bytes % hfs_bs);
    int need_hfs = (target_bytes > vol_bytes) ? 1 : 0;

    uint32_t mbr_expected = (total_sectors - 1 > 0xFFFFFFFFULL)
                                ? 0xFFFFFFFFu
                                : (uint32_t)(total_sectors - 1);
    uint32_t mbr_size = rd32le(mbr + 446 + mbr_idx * 16 + 12);
    int need_mbr = (mbr_size != mbr_expected) ? 1 : 0;

    if (!need_gpt && !need_hfs && !need_mbr) {
        finish("no-op (GPT, HFS and MBR already match the disk)");
        free(g.entries);
        close(fd);
        return 0;
    }

    char did[512];
    did[0] = '\0';
    int did_len = 0;
#define ADD_DID(...) do { \
        int _n = snprintf(did + did_len, sizeof(did) - (size_t)did_len, \
                          __VA_ARGS__); \
        if (_n > 0 && (size_t)_n < sizeof(did) - (size_t)did_len) \
            did_len += _n; \
    } while (0)

    /* Turn journaling on first, sized for the partition after the grow, so
     * that a power cut during any later step (GPT writes, probe, HFS resize,
     * MBR) still leaves a volume that mounts and replays on the next boot. */
    if (need_hfs || need_gpt) {
        if (!(sfs.f_flags & MNT_JOURNALED)) {
            uint64_t jsize = 0;
            char jerr[256];
            if (enable_journal(target_bytes, hfs_bs, &sfs, &jsize,
                               jerr, sizeof(jerr)) != 0) {
                finish("stopped: journal enable failed (%s)", jerr);
                free(g.entries); close(fd); return 0;
            }
            ADD_DID("journal=on %llu MiB ", (unsigned long long)(jsize >> 20));
            if (powercut_is(powercut, "journal")) {
                finish("steps: %spowercut=%s (test hook)", did, powercut);
                free(g.entries); close(fd); return 0;
            }
        } else {
            ADD_DID("journal=already ");
        }
    }

    if (need_gpt) {
        uint8_t *new_entries = malloc(g.entries_bytes);
        if (!new_entries) {
            finish("stopped: out of memory");
            free(g.entries); close(fd); return 0;
        }
        memcpy(new_entries, g.entries, g.entries_bytes);
        uint8_t *re = new_entries + (size_t)g.root_idx * g.entry_size;
        wr64le(re + 40, final_end);
        uint32_t new_entries_crc = crc32_buf(new_entries, g.entries_bytes);

        /* Backup partition array + backup header at the new end first. */
        uint8_t bhdr[512];
        memcpy(bhdr, g.hdr, 512);
        wr32le(bhdr + 16, 0);
        wr64le(bhdr + 24, new_last_lba);          /* MyLBA */
        wr64le(bhdr + 32, 1);                     /* AlternateLBA */
        wr64le(bhdr + 40, GPT_FIRST_USABLE);      /* FirstUsableLBA */
        wr64le(bhdr + 48, new_last_usable);       /* LastUsableLBA */
        wr64le(bhdr + 72, new_backup_entries_lba);
        wr32le(bhdr + 88, new_entries_crc);
        wr32le(bhdr + 16, crc32_buf(bhdr, g.hdr_size));

        if (pwrite_full(fd, new_entries, g.entries_bytes,
                        new_backup_entries_lba * 512) != 0 ||
            flush_disk(fd) != 0 ||
            pwrite_full(fd, bhdr, 512, new_last_lba * 512) != 0 ||
            flush_disk(fd) != 0) {
            finish("stopped: writing backup GPT failed: %s", strerror(errno));
            free(new_entries); free(g.entries); close(fd); return 0;
        }
        if (powercut_is(powercut, "backup")) {
            finish("steps: gpt-backup powercut=%s (test hook)", powercut);
            free(new_entries); free(g.entries); close(fd); return 0;
        }

        /* New primary partition array, ping-ponging between LBA 34 and
         * LBA 2 so the old array stays intact until the header flips. */
        if (pwrite_full(fd, new_entries, g.entries_bytes,
                        primary_entries_lba * 512) != 0 ||
            flush_disk(fd) != 0) {
            finish("stopped: writing primary array failed: %s", strerror(errno));
            free(new_entries); free(g.entries); close(fd); return 0;
        }
        if (powercut_is(powercut, "primary")) {
            finish("steps: gpt-primary powercut=%s (test hook)", powercut);
            free(new_entries); free(g.entries); close(fd); return 0;
        }

        /* Primary header last. */
        uint8_t phdr[512];
        memcpy(phdr, g.hdr, 512);
        wr32le(phdr + 16, 0);
        wr64le(phdr + 24, 1);
        wr64le(phdr + 32, new_last_lba);
        wr64le(phdr + 40, GPT_FIRST_USABLE);
        wr64le(phdr + 48, new_last_usable);
        wr64le(phdr + 72, primary_entries_lba);
        wr32le(phdr + 88, new_entries_crc);
        wr32le(phdr + 16, crc32_buf(phdr, g.hdr_size));
        if (pwrite_full(fd, phdr, 512, 512) != 0 || flush_disk(fd) != 0) {
            finish("stopped: writing primary header failed: %s", strerror(errno));
            free(new_entries); free(g.entries); close(fd); return 0;
        }
        free(new_entries);
        if (powercut_is(powercut, "header")) {
            finish("steps: gpt-header powercut=%s (test hook)", powercut);
            free(g.entries); close(fd); return 0;
        }

        /* Make the kernel re-read the partition table. */
        if (request_probe(scheme) != 0) {
            finish("stopped: IOGUIDPartitionScheme probe failed for %s (GPT written)", whole_bsd);
            free(g.entries); close(fd); return 0;
        }
        if (wait_root_size(part_media, part_bsd, final_part_bytes,
                           10 * 1000) != 0) {
            finish("stopped: root media %s did not resize to %llu MiB after probe (GPT written)",
                   part_bsd, (unsigned long long)(final_part_bytes >> 20));
            free(g.entries); close(fd); return 0;
        }
        ADD_DID("gpt=grew %llu->%llu MiB ",
                (unsigned long long)(part_bytes_cur >> 20),
                (unsigned long long)(final_part_bytes >> 20));
    }

    if (need_hfs) {
        uint64_t newsize = target_bytes;
        if (fsctl("/", HFSIOC_RESIZE_VOLUME, &newsize, 0) != 0) {
            finish("stopped: HFS resize to %llu MiB failed: %s%s%s",
                   (unsigned long long)(newsize >> 20), strerror(errno),
                   did[0] ? "; " : "", did);
            free(g.entries); close(fd); return 0;
        }
        ADD_DID("hfs=grew %llu->%llu MiB ",
                (unsigned long long)(vol_bytes >> 20),
                (unsigned long long)(newsize >> 20));
        if (powercut_is(powercut, "hfs")) {
            finish("steps: %spowercut=%s (test hook)", did, powercut);
            free(g.entries); close(fd); return 0;
        }
    }

    if (need_mbr) {
        wr32le(mbr + 446 + mbr_idx * 16 + 12, mbr_expected);
        if (pwrite_full(fd, mbr, 512, 0) != 0 || flush_disk(fd) != 0) {
            finish("stopped: writing MBR failed: %s%s%s", strerror(errno),
                   did[0] ? "; " : "", did);
            free(g.entries); close(fd); return 0;
        }
        ADD_DID("mbr=fixed ");
        if (powercut_is(powercut, "mbr")) {
            finish("steps: %spowercut=%s (test hook)", did, powercut);
            free(g.entries); close(fd); return 0;
        }
    } else {
        ADD_DID("mbr=ok ");
    }

    if (did_len > 0 && did[did_len - 1] == ' ') did[did_len - 1] = '\0';
    finish("%s", did[0] ? did : "no-op");
    free(g.entries);
    close(fd);
    return 0;
#undef ADD_DID
}
