// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// See edenos.h. The kext blob layout and the log file match tools/bootloader/uefi_stub.c.
#include "app.h"
#include "console.h"
#include "edenos.h"
#include "fileio.h"
#include "serial.h"

#include "../../booter_kext.h"

#define LOG_CAP        (64u * 1024u)
#define READ_CHUNK     (16u << 20)
#define TWO_MB         0x200000ULL
// XNU maps only NKPT * 2 MB at boot (osfmk/i386/i386_init.c)
#define BOOTER_MAX_END 0x3C000000ULL

static CHAR8 g_log[LOG_CAP];
static UINTN g_log_len, g_log_written;

VOID eden_log_put16(CONST CHAR16 *s) {
  for (; *s && g_log_len < LOG_CAP; s++)
    if (*s != L'\r')
      g_log[g_log_len++] = *s < 0x80 ? (CHAR8)*s : '?';
}

static VOID log_file_only(CONST CHAR16 *fmt, ...) {
  CHAR16 buf[200];
  va_list args;
  va_start(args, fmt);
  VSPrint(buf, sizeof(buf), (CHAR16 *)fmt, args);
  va_end(args);
  eden_log_put16(buf);
}

// the firmware memory map in a pool buffer, NULL on failure
static UINT8 *get_map(AppContext *ctx, UINTN *size, UINTN *dsize) {
  UINTN key;
  UINT32 ver;
  UINT8 *map = NULL;

  *size = 0;
  uefi_call_wrapper(ctx->bs->GetMemoryMap, 5, size, (EFI_MEMORY_DESCRIPTOR *)NULL, &key, dsize, &ver);
  *size += 8 * *dsize;
  if (EFI_ERROR(app_alloc_pool(ctx, *size, (VOID **)&map)))
    return NULL;
  if (EFI_ERROR(uefi_call_wrapper(ctx->bs->GetMemoryMap, 5, size, (EFI_MEMORY_DESCRIPTOR *)map,
                                  &key, dsize, &ver))) {
    app_free_pool(ctx, map);
    return NULL;
  }
  return map;
}

VOID eden_log_memmap(AppContext *ctx) {
  UINTN size, dsize;
  UINT8 *map = get_map(ctx, &size, &dsize);

  if (!map)
    return;
  for (UINTN off = 0; off + dsize <= size; off += dsize) {
    EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)(map + off);
    log_file_only(L"mm type=%u phys=0x%lx pages=%lu attr=0x%lx\n", d->Type,
                  (UINT64)d->PhysicalStart, (UINT64)d->NumberOfPages, (UINT64)d->Attribute);
  }
  app_free_pool(ctx, map);
}

VOID eden_log_conflicts(AppContext *ctx, UINT64 start, UINT64 end) {
  UINTN size, dsize;
  UINT8 *map = get_map(ctx, &size, &dsize);

  if (!map)
    return;
  for (UINTN off = 0; off + dsize <= size; off += dsize) {
    EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)(map + off);
    if (booter_ranges_overlap(start, end - start, d->PhysicalStart, d->NumberOfPages << EFI_PAGE_SHIFT))
      log_error(L"  in the way: type=%u phys=0x%lx pages=%lu attr=0x%lx\r\n", d->Type,
                (UINT64)d->PhysicalStart, (UINT64)d->NumberOfPages, (UINT64)d->Attribute);
  }
  app_free_pool(ctx, map);
}

EFI_STATUS eden_check_kernel_dst(AppContext *ctx, UINT64 dst, UINT64 len, UINT64 staging,
                                 UINT64 staging_len, UINT64 stack, UINT64 stack_len) {
  static EFI_GUID loaded_image = LOADED_IMAGE_PROTOCOL;
  EFI_LOADED_IMAGE *image = NULL;
  UINT64 cr3, end = dst + ((len + EFI_PAGE_MASK) & ~(UINT64)EFI_PAGE_MASK), bad = 0;
  UINT32 bad_type = 0;
  UINTN size, dsize;
  UINT8 *map;

  if (end > XNU_BOOTINFO_BASE) {
    log_error(L"kernel 0x%lx-0x%lx overruns the boot-info block at 0x%lx\r\n", dst, end,
              (UINT64)XNU_BOOTINFO_BASE);
    return EFI_LOAD_ERROR;
  }
  if (EFI_ERROR(uefi_call_wrapper(ctx->bs->HandleProtocol, 3, ctx->image_handle, &loaded_image,
                                  (VOID **)&image)))
    return EFI_LOAD_ERROR;
  // only the top-level page table: the levels below it are not walked
  __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
  cr3 &= ~(UINT64)EFI_PAGE_MASK;
  if (booter_ranges_overlap(dst, end - dst, staging, staging_len) ||
      booter_ranges_overlap(dst, end - dst, stack, stack_len) ||
      booter_ranges_overlap(dst, end - dst, (UINT64)(UINTN)image->ImageBase, image->ImageSize) ||
      booter_ranges_overlap(dst, end - dst, cr3, EFI_PAGE_SIZE)) {
    log_error(L"kernel 0x%lx-0x%lx overlaps staging 0x%lx, stack 0x%lx, loader 0x%lx or page table 0x%lx\r\n",
              dst, end, staging, stack, (UINT64)(UINTN)image->ImageBase, cr3);
    return EFI_LOAD_ERROR;
  }
  map = get_map(ctx, &size, &dsize);
  if (!map)
    return EFI_OUT_OF_RESOURCES;
  int ok = booter_range_usable(map, size, dsize, dst, end, &bad, &bad_type);
  app_free_pool(ctx, map);
  if (!ok) {
    log_error(L"kernel 0x%lx-0x%lx: firmware memory type %d at 0x%lx, boot stopped\r\n", dst, end,
              (INT32)bad_type, bad);
    eden_log_conflicts(ctx, dst, end);
    return EFI_LOAD_ERROR;
  }
  log_info(L"kernel destination 0x%lx-0x%lx is free memory\r\n", dst, end);
  return EFI_SUCCESS;
}

// appends what has not been written yet to \ravyn\loader.log on the loader's own volume
VOID eden_log_flush(AppContext *ctx) {
  EFI_FILE_PROTOCOL *root = NULL, *dir = NULL, *file = NULL;
  UINT64 mode = EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE;
  UINTN n = g_log_len - g_log_written;

  if (!n || EFI_ERROR(app_open_self_volume(ctx, &root)))
    return;
  if (!EFI_ERROR(file_open(root, L"\\ravyn", mode, EFI_FILE_DIRECTORY, &dir))) {
    uefi_call_wrapper(dir->Close, 1, dir);
    if (!EFI_ERROR(file_open(root, L"\\ravyn\\loader.log", mode, 0, &file))) {
      if (!EFI_ERROR(uefi_call_wrapper(file->SetPosition, 2, file, ~0ULL)) &&
          !EFI_ERROR(uefi_call_wrapper(file->Write, 3, file, &n, g_log + g_log_written)) &&
          !EFI_ERROR(uefi_call_wrapper(file->Flush, 1, file)))
        g_log_written += n;
      uefi_call_wrapper(file->Close, 1, file);
    }
  }
  uefi_call_wrapper(root->Close, 1, root);
}

VOID eden_read_cmdline(AppContext *ctx, CONST CHAR8 **cmdline, BOOLEAN *owned) {
  // as EdenBoot: serial=3 only when the firmware has a serial port, a laptop has none
  static EFI_GUID serial_io = SERIAL_IO_PROTOCOL;
  CONST CHAR8 *defaults = (CONST CHAR8 *)"-v debug=0x8 keepsyms=1 atm_diagnostic_config=0x20000000";
  EFI_FILE_PROTOCOL *root = NULL;
  FileBuffer file = {0};
  VOID *serial = NULL;
  CHAR8 *out = NULL;

  if (!EFI_ERROR(uefi_call_wrapper(ctx->bs->LocateProtocol, 3, &serial_io, NULL, &serial)))
    defaults = (CONST CHAR8 *)"-v debug=0x8 serial=3 keepsyms=1 atm_diagnostic_config=0x20000000";
  if (!EFI_ERROR(app_open_self_volume(ctx, &root))) {
    if (EFI_ERROR(file_read_all(ctx, root, PD_BOOT_ARGS_PATH, &file)))
      file.size = 0;
    uefi_call_wrapper(root->Close, 1, root);
  }
  if (!EFI_ERROR(app_alloc_pool(ctx, BOOT_ARGS_MAX, (VOID **)&out))) {
    booter_cmdline((char *)out, BOOT_ARGS_MAX, (const char *)defaults, (const char *)file.data, file.size);
    *cmdline = out;
    *owned = TRUE;
  } else {
    *cmdline = defaults;
  }
  if (file.data)
    file_free(ctx, &file);
  log_info(L"boot args: %a\r\n", *cmdline);
}

typedef struct {
  UINT8 *blob;
  booter_kext_layout_t l;
} StagedKext;

static StagedKext g_kexts[EDEN_MAX_KEXTS];
static UINTN g_kext_count;

static VOID stage_kext(AppContext *ctx, EFI_FILE_PROTOCOL *dir, const char *posix) {
  FileBuffer plist = {0}, exec = {0};
  char name[64];
  BOOLEAN deep = TRUE;
  UINT8 *blob = NULL;

  if (g_kext_count == EDEN_MAX_KEXTS) {
    log_error(L"kext %a skipped, more than %u\r\n", posix, EDEN_MAX_KEXTS);
    return;
  }
  if (EFI_ERROR(file_read_all(ctx, dir, L"Contents\\Info.plist", &plist))) {
    deep = FALSE;
    if (EFI_ERROR(file_read_all(ctx, dir, L"Info.plist", &plist)))
      return;
  }
  if (plist_find_executable((const char *)plist.data, plist.size, name, sizeof(name))) {
    CHAR16 rel[160];
    // a bundle that names an executable it does not have is skipped, OSKext would refuse it
    if (!build_u16_exec_path(rel, 160, deep ? "Contents\\MacOS\\" : "", name) ||
        EFI_ERROR(file_read_all(ctx, dir, rel, &exec))) {
      log_info(L"kext %a skipped, no executable\r\n", posix);
      file_free(ctx, &plist);
      return;
    }
  }

  booter_kext_layout_t l = booter_kext_layout((UINT32)plist.size, (UINT32)ascii_strlen(posix), (UINT32)exec.size);
  if (!EFI_ERROR(app_alloc_pool(ctx, l.blob_size, (VOID **)&blob))) {
    SetMem(blob, l.blob_size, 0);
    CopyMem(blob + l.plist_off, plist.data, plist.size);
    CopyMem(blob + l.path_off, posix, l.path_len - 1);
    if (exec.size)
      CopyMem(blob + l.exec_off, exec.data, exec.size);
    g_kexts[g_kext_count].blob = blob;
    g_kexts[g_kext_count++].l = l;
  } else {
    log_error(L"kext %a skipped, out of memory\r\n", posix);
  }
  file_free(ctx, &plist);
  if (exec.data)
    file_free(ctx, &exec);
}

static VOID scan_kexts(AppContext *ctx, EFI_FILE_PROTOCOL *dir, const char *posix, int depth) {
  UINT64 info_buf[128];

  for (;;) {
    EFI_FILE_INFO *fi = (EFI_FILE_INFO *)info_buf;
    UINTN size = sizeof(info_buf);
    EFI_FILE_PROTOCOL *sub = NULL;
    char path[256];

    if (EFI_ERROR(uefi_call_wrapper(dir->Read, 3, dir, &size, fi)) || size == 0)
      return;
    if (!(fi->Attribute & EFI_FILE_DIRECTORY) || !ends_with_kext_u16(fi->FileName) ||
        !join_posix_u16(path, sizeof(path), posix, fi->FileName) ||
        EFI_ERROR(file_open(dir, fi->FileName, EFI_FILE_MODE_READ, 0, &sub)))
      continue;
    stage_kext(ctx, sub, path);
    if (depth == 0) {
      static CONST CHAR16 *const plugins[] = { L"Contents\\PlugIns", L"PlugIns" };
      static const char *const plugins_posix[] = { "Contents/PlugIns", "PlugIns" };
      for (UINTN i = 0; i < 2; i++) {
        EFI_FILE_PROTOCOL *plug = NULL;
        char plug_path[256];
        UINTN n = 0;
        while (path[n] && n + 1 < sizeof(plug_path))
          plug_path[n] = path[n], n++;
        if (n + 1 < sizeof(plug_path))
          plug_path[n++] = '/';
        for (UINTN j = 0; plugins_posix[i][j] && n + 1 < sizeof(plug_path); j++)
          plug_path[n++] = plugins_posix[i][j];
        plug_path[n] = 0;
        if (!EFI_ERROR(file_open(sub, plugins[i], EFI_FILE_MODE_READ, 0, &plug))) {
          scan_kexts(ctx, plug, plug_path, 1);
          uefi_call_wrapper(plug->Close, 1, plug);
        }
      }
    }
    uefi_call_wrapper(sub->Close, 1, sub);
  }
}

EFI_STATUS eden_stage_booter(AppContext *ctx, BOOLEAN with_kexts) {
  EFI_FILE_PROTOCOL *root = NULL, *dir = NULL, *disk = NULL;
  UINT64 total = 0, ramdisk = 0;
  EFI_PHYSICAL_ADDRESS at;
  EFI_STATUS status;
  UINTN pages;

  status = app_open_self_volume(ctx, &root);
  if (EFI_ERROR(status))
    return status;
  if (with_kexts && !EFI_ERROR(file_open(root, L"\\System\\Library\\Extensions", EFI_FILE_MODE_READ, 0, &dir))) {
    scan_kexts(ctx, dir, "/System/Library/Extensions", 0);
    uefi_call_wrapper(dir->Close, 1, dir);
  }
  for (UINTN i = 0; i < g_kext_count; i++)
    total += g_kexts[i].l.blob_size;

  if (!EFI_ERROR(file_open(root, L"\\ravyn\\root.img", EFI_FILE_MODE_READ, 0, &disk))) {
    UINTN size = 0;
    status = file_get_size(disk, &size);
    if (EFI_ERROR(status) || !size || (size & EFI_PAGE_MASK)) {
      log_error(L"ramdisk: \\ravyn\\root.img is empty or not a page multiple (%lu)\r\n", (UINT64)size);
      status = EFI_COMPROMISED_DATA;
      goto out;
    }
    ramdisk = size;
    total += size;
  }
  log_info(L"booter data: %lu kexts, ramdisk %lu MiB, total %lu MiB\r\n", (UINT64)g_kext_count,
           ramdisk >> 20, total >> 20);
  status = EFI_SUCCESS;
  if (!total)
    goto out;

  // free memory above the boot-info block, reserved before anything is written to it
  pages = (UINTN)(total >> EFI_PAGE_SHIFT);
  status = EFI_OUT_OF_RESOURCES;
  for (at = (XNU_BOOTINFO_END + TWO_MB - 1) & ~(TWO_MB - 1); at + total <= BOOTER_MAX_END; at += TWO_MB) {
    EFI_PHYSICAL_ADDRESS try_at = at;
    status = uefi_call_wrapper(ctx->bs->AllocatePages, 4, AllocateAddress, EfiLoaderData, pages, &try_at);
    if (!EFI_ERROR(status))
      break;
    status = EFI_OUT_OF_RESOURCES;
  }
  if (EFI_ERROR(status)) {
    log_error(L"booter data: no free %lu MiB run below 960 MiB\r\n", total >> 20);
    goto out;
  }

  UINT64 cur = at;
  for (UINTN i = 0; i < g_kext_count; i++) {
    booter_kext_layout_t *l = &g_kexts[i].l;
    UINT32 *hdr = (UINT32 *)(UINTN)cur;
    CopyMem(hdr, g_kexts[i].blob, l->blob_size);
    hdr[0] = (UINT32)(cur + l->plist_off);
    hdr[1] = l->plist_len;
    hdr[2] = l->exec_len ? (UINT32)(cur + l->exec_off) : 0;
    hdr[3] = l->exec_len;
    hdr[4] = (UINT32)(cur + l->path_off);
    hdr[5] = l->path_len;
    app_free_pool(ctx, g_kexts[i].blob);
    ctx->eden_kexts[i].phys = (UINT32)cur;
    ctx->eden_kexts[i].length = l->blob_size;
    cur += l->blob_size;
  }
  ctx->eden_kext_count = g_kext_count;

  if (ramdisk) {
    for (UINT64 done = 0; done < ramdisk;) {
      UINTN n = ramdisk - done > READ_CHUNK ? READ_CHUNK : (UINTN)(ramdisk - done);
      status = uefi_call_wrapper(disk->Read, 3, disk, &n, (VOID *)(UINTN)(cur + done));
      if (EFI_ERROR(status) || !n) {
        log_error(L"ramdisk: read failed at %lu: %r\r\n", done, status);
        status = EFI_ERROR(status) ? status : EFI_END_OF_FILE;
        goto out;
      }
      done += n;
    }
    ctx->ramdisk_phys = cur;
    ctx->ramdisk_size = ramdisk;
    cur += ramdisk;
  }
  ctx->eden_booter_end = cur;
  log_info(L"booter data: 0x%lx-0x%lx\r\n", (UINT64)at, cur);
  status = EFI_SUCCESS;
out:
  if (disk)
    uefi_call_wrapper(disk->Close, 1, disk);
  uefi_call_wrapper(root->Close, 1, root);
  return status;
}

UINT64 eden_config_table(AppContext *ctx, CONST EFI_GUID *guid) {
  for (UINTN i = 0; i < ctx->st->NumberOfTableEntries; i++)
    if (!CompareMem(&ctx->st->ConfigurationTable[i].VendorGuid, guid, sizeof(EFI_GUID)))
      return (UINT64)(UINTN)ctx->st->ConfigurationTable[i].VendorTable;
  return 0;
}
