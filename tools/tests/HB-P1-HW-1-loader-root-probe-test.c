/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Host unit test for the x86_64 UEFI loader's root-disk probing.
 *
 * Includes tools/bootloader/uefi_stub.c so the real find_root_partition_uuid()
 * is exercised with fake EFI Block I/O devices.  Covers:
 *   - GPT root UUID discovery with 512-byte and 4096-byte logical blocks
 *     (including a 4096-byte IoAlign check in the fake ReadBlocks)
 *   - read errors on the GPT header and partition-entry blocks -> refuse
 *   - boot disk not found / enumeration failure -> refuse
 *   - a real MBR boot disk -> legacy fallback allowed
 *   - a protective MBR without a valid GPT -> refuse
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EfiMain eden_loader_host_test_EfiMain
#include "../bootloader/uefi_stub.c"

void xnu_handoff(void)
{
}

typedef struct {
    void *base;
    void *ret;
} AllocRec;

typedef struct {
    EFI_BLOCK_IO_MEDIA media;
    EFI_BLOCK_IO_PROTOCOL bio;
    UINT8 *disk;
    UINT64 disk_size;
    UINT64 fail_lba;
    int fail_read;
    int no_boot_disk;
    int no_blockio;
    int locate_fail;
    int zero_handles;
    int reads;
    int align_errors;
} TestEnv;

static TestEnv *g_env;
static EFI_BOOT_SERVICES g_bs;
static AllocRec g_allocs[8];
static int g_nallocs;

static EFI_HANDLE g_dev_handle = (EFI_HANDLE)(UINTN)0x1001;
static EFI_HANDLE g_disk_handle = (EFI_HANDLE)(UINTN)0x2001;
static EFI_HANDLE g_other_handle = (EFI_HANDLE)(UINTN)0x3001;

/* Disk device path is a proper prefix of the boot volume's path; the other
 * handle's path does not match the boot volume. */
static UINT8 g_disk_dp[] = {
    0x02, 0x01, 0x0C, 0x00, 0, 0, 0, 0, 0, 0, 0, 0,
    0x7F, 0xFF, 0x04, 0x00
};
static UINT8 g_boot_dp[] = {
    0x02, 0x01, 0x0C, 0x00, 0, 0, 0, 0, 0, 0, 0, 0,
    0x04, 0x01, 0x08, 0x00, 'r', 0, 'o', 0,
    0x7F, 0xFF, 0x04, 0x00
};
static UINT8 g_other_dp[] = {
    0x02, 0x01, 0x0C, 0x00, 9, 0, 0, 0, 0, 0, 0, 0,
    0x7F, 0xFF, 0x04, 0x00
};

static int test_guid_eq(const EFI_GUID *a, const EFI_GUID *b)
{
    return a->Data1 == b->Data1 && a->Data2 == b->Data2 &&
           a->Data3 == b->Data3 && memcmp(a->Data4, b->Data4, 8) == 0;
}

static EFI_STATUS EFIAPI fake_handle_protocol(EFI_HANDLE handle,
                                              EFI_GUID *protocol,
                                              void **iface)
{
    static const EFI_GUID dp_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
    static const EFI_GUID block_guid = EFI_BLOCK_IO_PROTOCOL_GUID;

    if (test_guid_eq(protocol, &dp_guid)) {
        if (handle == g_dev_handle) {
            *iface = g_boot_dp;
            return EFI_SUCCESS;
        }
        if (handle == g_disk_handle) {
            *iface = g_env->no_boot_disk ? g_other_dp : g_disk_dp;
            return EFI_SUCCESS;
        }
        if (handle == g_other_handle) {
            *iface = g_other_dp;
            return EFI_SUCCESS;
        }
        return EFI_NOT_FOUND;
    }
    if (test_guid_eq(protocol, &block_guid)) {
        if (handle == g_disk_handle && !g_env->no_blockio) {
            *iface = &g_env->bio;
            return EFI_SUCCESS;
        }
        return EFI_NOT_FOUND;
    }
    return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI fake_locate_handle_buffer(UINTN search_type,
                                                   EFI_GUID *protocol,
                                                   void *search_key,
                                                   UINTN *no_handles,
                                                   EFI_HANDLE **buffer)
{
    static const EFI_GUID block_guid = EFI_BLOCK_IO_PROTOCOL_GUID;
    EFI_HANDLE *arr;

    (void)search_type;
    (void)search_key;
    if (g_env->locate_fail) {
        return EFIERR(9);
    }
    if (!test_guid_eq(protocol, &block_guid)) {
        return EFI_NOT_FOUND;
    }
    if (g_env->zero_handles) {
        *no_handles = 0;
        *buffer = 0;
        return EFI_SUCCESS;
    }
    arr = (EFI_HANDLE *)malloc(sizeof(*arr));
    if (!arr) {
        return EFIERR(9);
    }
    arr[0] = g_disk_handle;
    *no_handles = 1;
    *buffer = arr;
    return EFI_SUCCESS;
}

/* Deliberately return a misaligned pointer: the loader must align the buffer
 * to Media->IoAlign itself. */
static EFI_STATUS EFIAPI fake_allocate_pool(EFI_MEMORY_TYPE pool_type,
                                            UINTN size, void **buffer)
{
    void *base = malloc(size + 16);
    (void)pool_type;
    if (!base || g_nallocs >= (int)(sizeof(g_allocs) / sizeof(g_allocs[0]))) {
        return EFIERR(9);
    }
    g_allocs[g_nallocs].base = base;
    g_allocs[g_nallocs].ret = (UINT8 *)base + 8;
    g_nallocs++;
    *buffer = (UINT8 *)base + 8;
    return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI fake_free_pool(void *buffer)
{
    for (int i = 0; i < g_nallocs; i++) {
        if (g_allocs[i].ret == buffer) {
            free(g_allocs[i].base);
            g_allocs[i] = g_allocs[g_nallocs - 1];
            g_nallocs--;
            return EFI_SUCCESS;
        }
    }
    free(buffer);
    return EFI_SUCCESS;
}

static void EFIAPI fake_set_mem(void *buffer, UINTN size, UINT8 value)
{
    memset(buffer, value, (size_t)size);
}

static EFI_STATUS EFIAPI fake_read_blocks(void *this_ptr, UINT32 media_id,
                                          UINT64 lba, UINTN buffer_size,
                                          void *buffer)
{
    UINT64 off;
    TestEnv *e = g_env;

    if (this_ptr != &e->bio || media_id != e->media.MediaId) {
        return EFIERR(5);
    }
    if (buffer_size == 0 || (buffer_size % e->media.BlockSize) != 0) {
        return EFIERR(5);
    }
    if (e->media.IoAlign &&
        (((UINTN)buffer & ((UINTN)e->media.IoAlign - 1)) != 0)) {
        e->align_errors++;
        return EFIERR(5);
    }
    if (e->fail_read && lba == e->fail_lba) {
        return EFIERR(5);
    }
    off = lba * (UINT64)e->media.BlockSize;
    if (off > e->disk_size || buffer_size > e->disk_size - off) {
        return EFIERR(5);
    }
    memcpy(buffer, e->disk + off, (size_t)buffer_size);
    e->reads++;
    return EFI_SUCCESS;
}

static void env_init(TestEnv *e, UINT8 *disk, UINT64 disk_size,
                     UINT32 block_size, UINT32 io_align)
{
    memset(e, 0, sizeof(*e));
    e->disk = disk;
    e->disk_size = disk_size;
    e->media.MediaId = 0x1234;
    e->media.MediaPresent = 1;
    e->media.BlockSize = block_size;
    e->media.IoAlign = io_align;
    e->media.LastBlock = disk_size / block_size - 1;
    e->bio.Media = &e->media;
    e->bio.ReadBlocks = fake_read_blocks;
    g_env = e;
    g_nallocs = 0;
    memset(&g_bs, 0, sizeof(g_bs));
    g_bs.HandleProtocol = fake_handle_protocol;
    g_bs.LocateHandleBuffer = fake_locate_handle_buffer;
    g_bs.AllocatePool = fake_allocate_pool;
    g_bs.FreePool = fake_free_pool;
    g_bs.SetMem = fake_set_mem;
}

static void put_le32(UINT8 *p, UINT32 value)
{
    p[0] = (UINT8)value;
    p[1] = (UINT8)(value >> 8);
    p[2] = (UINT8)(value >> 16);
    p[3] = (UINT8)(value >> 24);
}

static void put_le64(UINT8 *p, UINT64 value)
{
    put_le32(p, (UINT32)value);
    put_le32(p + 4, (UINT32)(value >> 32));
}

#define DISK_BLOCKS 128u
#define ROOT_ENTRY_INDEX 40u

static const UINT8 g_apple_hfs_guid[16] = {
    0x00, 0x53, 0x46, 0x48, 0x00, 0x00, 0xAA, 0x11,
    0xAA, 0x11, 0x00, 0x30, 0x65, 0x43, 0xEC, 0xAC
};

static const UINT8 g_root_unique_guid[16] = {
    0x78, 0x56, 0x34, 0x12, 0xBC, 0x9A, 0xF0, 0xDE,
    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88
};

static UINT8 *make_disk(UINT32 block_size)
{
    return (UINT8 *)calloc((size_t)DISK_BLOCKS, block_size);
}

static const char *g_root_name = "EDENROOT";

static void write_gpt(UINT8 *disk, UINT32 block_size, int with_root,
                      int wrong_name)
{
    UINT8 *hdr = disk + block_size; /* LBA 1 */
    UINT8 *ent = disk + 2u * block_size; /* entries LBA 2 */
    const char *name = wrong_name ? "OTHERROOT" : g_root_name;

    memcpy(hdr, "EFI PART", 8);
    put_le32(hdr + 8, 0x00010000);
    put_le32(hdr + 12, 92);
    put_le64(hdr + 72, 2);
    put_le32(hdr + 80, 128);
    put_le32(hdr + 84, 128);
    if (!with_root) {
        return;
    }
    ent += (size_t)ROOT_ENTRY_INDEX * 128u;
    memcpy(ent, g_apple_hfs_guid, 16);
    memcpy(ent + 16, g_root_unique_guid, 16);
    put_le64(ent + 32, 8);
    put_le64(ent + 40, DISK_BLOCKS - 2);
    for (unsigned i = 0; i <= strlen(name); i++) {
        ent[56 + i * 2] = (UINT8)name[i];
        ent[56 + i * 2 + 1] = 0;
    }
}

static void write_mbr(UINT8 *disk, UINT8 ptype, int signature)
{
    if (signature) {
        disk[510] = 0x55;
        disk[511] = 0xAA;
    }
    disk[446 + 0] = 0x80;
    disk[446 + 4] = ptype;
}

static void fail(const char *name, const char *why)
{
    fprintf(stderr, "FAIL loader-root-probe %s: %s\n", name, why);
    exit(1);
}

static void check_gpt_uuid(const char *name, UINT32 block_size,
                           UINT32 io_align, UINT64 fail_lba)
{
    UINT8 *disk = make_disk(block_size);
    TestEnv env;
    char uuid[37];
    root_select_t res;

    if (!disk) {
        fail(name, "out of memory");
    }
    write_gpt(disk, block_size, 1, 0);
    env_init(&env, disk, (UINT64)DISK_BLOCKS * block_size,
             block_size, io_align);
    if (fail_lba) {
        env.fail_read = 1;
        env.fail_lba = fail_lba;
    }
    res = find_root_partition_uuid(&g_bs, g_dev_handle, uuid);
    if (fail_lba) {
        if (res != ROOT_SELECT_REFUSE) {
            fail(name, "read error did not refuse boot");
        }
        if (env.align_errors != 0) {
            fail(name, "read buffer ignored IoAlign");
        }
    } else {
        if (res != ROOT_SELECT_UUID) {
            fail(name, "did not find root UUID");
        }
        if (strcmp(uuid, "12345678-9ABC-DEF0-1122-334455667788") != 0) {
            fail(name, "wrong root UUID");
        }
        if (env.align_errors != 0) {
            fail(name, "read buffer ignored IoAlign");
        }
        if (env.reads == 0) {
            fail(name, "no block reads happened");
        }
    }
    free(disk);
    printf("CHECK loader-root-probe-%s: ok\n", name);
}

static void check_refuse(const char *name, UINT8 *disk, UINT64 disk_size,
                         UINT32 block_size, int no_boot_disk,
                         int zero_handles, int locate_fail)
{
    TestEnv env;
    char uuid[37];
    root_select_t res;

    env_init(&env, disk, disk_size, block_size, 0);
    env.no_boot_disk = no_boot_disk;
    env.zero_handles = zero_handles;
    env.locate_fail = locate_fail;
    res = find_root_partition_uuid(&g_bs, g_dev_handle, uuid);
    if (res != ROOT_SELECT_REFUSE) {
        fail(name, "expected refusal");
    }
    printf("CHECK loader-root-probe-%s: ok\n", name);
}

static void check_mbr(const char *name, UINT8 ptype, int signature,
                      int expect_mbr)
{
    UINT8 *disk = make_disk(512);
    TestEnv env;
    char uuid[37];
    root_select_t res;

    if (!disk) {
        fail(name, "out of memory");
    }
    write_mbr(disk, ptype, signature);
    env_init(&env, disk, (UINT64)DISK_BLOCKS * 512, 512, 0);
    res = find_root_partition_uuid(&g_bs, g_dev_handle, uuid);
    if (expect_mbr) {
        if (res != ROOT_SELECT_MBR) {
            fail(name, "real MBR was not accepted");
        }
        if (uuid[0] != 0) {
            fail(name, "MBR unexpectedly produced a boot UUID");
        }
    } else if (res != ROOT_SELECT_REFUSE) {
        fail(name, "invalid/protective MBR was not refused");
    }
    free(disk);
    printf("CHECK loader-root-probe-%s: ok\n", name);
}

int main(void)
{
    UINT8 *disk;

    check_gpt_uuid("gpt-512", 512, 0, 0);
    check_gpt_uuid("gpt-4096-blocks-ioalign", 4096, 4096, 0);
    g_root_name = "RAVYNROOT"; /* disks written by older image tools */
    check_gpt_uuid("gpt-old-root-name", 512, 0, 0);
    g_root_name = "EDENROOT";
    /* GPT header is LBA 1; entries start at LBA 2. */
    check_gpt_uuid("read-error-header", 512, 0, 1);
    check_gpt_uuid("read-error-entries", 512, 0, 2);

    disk = make_disk(512);
    if (!disk) {
        fail("no-root", "out of memory");
    }
    write_gpt(disk, 512, 1, 1);
    check_refuse("gpt-without-root", disk, (UINT64)DISK_BLOCKS * 512,
                 512, 0, 0, 0);
    free(disk);

    disk = make_disk(512);
    if (!disk) {
        fail("boot-disk-not-found", "out of memory");
    }
    write_gpt(disk, 512, 1, 0);
    check_refuse("boot-disk-not-found", disk, (UINT64)DISK_BLOCKS * 512,
                 512, 1, 0, 0);
    check_refuse("no-block-handles", disk, (UINT64)DISK_BLOCKS * 512,
                 512, 0, 1, 0);
    check_refuse("locate-handle-failure", disk, (UINT64)DISK_BLOCKS * 512,
                 512, 0, 0, 1);
    free(disk);

    check_mbr("real-mbr", 0xAF, 1, 1);
    check_mbr("mbr-protective-without-gpt", 0xEE, 1, 0);
    check_mbr("mbr-bad-signature", 0xAF, 0, 0);
    return 0;
}
