/* SPDX-License-Identifier: MPL-2.0 */
/*
 * edenboot_common.h -- Architecture-neutral UEFI 2.10 core for EdenBoot
 * (BOOTX64.EFI and BOOTAA64.EFI).
 *
 * Covers:
 *   1. \EFI\EDEN\EdenBoot.plist A/B slot metadata & panic-safe rollback engine
 *   2. Best-effort UEFI NVRAM mirroring (EdenBootState)
 *   3. Zero-delay on-demand Boot Picker (Esc / Space / BootMenuOnce)
 *   4. GOP mode enumeration, pixel format detection, and EDID 1.x parsing
 *   5. SMBIOS 3.x / SMBIOS 2.x and ACPI 2.0 configuration table discovery
 *
 * Compiles both in freestanding UEFI PE32+ builds (x86_64 & aarch64) and in
 * host unit-test builds (-DEDENBOOT_HOST_TEST).
 */
#ifndef EDENBOOT_COMMON_H
#define EDENBOOT_COMMON_H

#ifdef EDENBOOT_HOST_TEST
#include <stddef.h>
#include <stdint.h>
typedef uint8_t  eb_u8;
typedef uint16_t eb_u16;
typedef uint32_t eb_u32;
typedef uint64_t eb_u64;
typedef size_t   eb_usize;
#else
typedef unsigned char      eb_u8;
typedef unsigned short     eb_u16;
typedef unsigned int       eb_u32;
typedef unsigned long long eb_u64;
typedef unsigned long long eb_usize;
#endif

/* ---------------------------------------------------------------------- */
/* A/B Slot Metadata & Panic-Safe State Machine                           */
/* ---------------------------------------------------------------------- */

#define EDENBOOT_PLIST_MAX_BYTES 4096u
#define EDENBOOT_UUID_MAX        64u
#define EDENBOOT_ARGS_MAX        256u
#define EDENBOOT_PATH_MAX        128u

/* UEFI NVRAM variable GUID: 4544454E-4F53-424F-4F54-534C4F540001 */
#define EDENBOOT_STATE_GUID_INIT \
    { 0x4544454Eu, 0x4F53u, 0x424Fu, { 0x4Fu, 0x54u, 0x53u, 0x4Cu, 0x4Fu, 0x54u, 0x00u, 0x01u } }

/* UEFI Global Variable GUID: 8BE4DF61-93CA-11D2-AA0D-00E098032B8C */
#define EDENBOOT_GLOBAL_VAR_GUID_INIT \
    { 0x8BE4DF61u, 0x93CAu, 0x11D2u, { 0xAAu, 0x0Du, 0x00u, 0xE0u, 0x98u, 0x03u, 0x2Bu, 0x8Cu } }

/* SMBIOS 3.x / 2.x and ACPI 2.0 / 1.0 Configuration Table GUIDs */
#define EDENBOOT_SMBIOS3_TABLE_GUID_INIT \
    { 0xF2FD1544u, 0x9794u, 0x4A2Cu, { 0x99u, 0x2Eu, 0xE5u, 0xBBu, 0xCFu, 0x20u, 0xE3u, 0x94u } }
#define EDENBOOT_SMBIOS_TABLE_GUID_INIT \
    { 0xEB9D2D31u, 0x2D88u, 0x11D3u, { 0x9Au, 0x16u, 0x00u, 0x90u, 0x27u, 0x3Fu, 0xC1u, 0x4Du } }
#define EDENBOOT_ACPI20_TABLE_GUID_INIT \
    { 0x8868E871u, 0xE4F1u, 0x11D3u, { 0xBCu, 0x22u, 0x00u, 0x80u, 0xC7u, 0x3Cu, 0x88u, 0x81u } }
#define EDENBOOT_ACPI10_TABLE_GUID_INIT \
    { 0xEB9D2D30u, 0x2D88u, 0x11D3u, { 0x9Au, 0x16u, 0x00u, 0x90u, 0x27u, 0x3Fu, 0xC1u, 0x4Du } }

/* EDID Protocol GUIDs (UEFI 2.x §12.9) */
#define EDENBOOT_EDID_ACTIVE_GUID_INIT \
    { 0xBD8C1056u, 0x9F36u, 0x44ECu, { 0x92u, 0xA8u, 0xA6u, 0x33u, 0x7Fu, 0x81u, 0x79u, 0x86u } }
#define EDENBOOT_EDID_DISCOVERED_GUID_INIT \
    { 0x1C0C34F6u, 0xD380u, 0x41FAu, { 0xA0u, 0x49u, 0x8Au, 0xD0u, 0x6Cu, 0x1Au, 0x66u, 0xAAu } }

/* GOP Pixel Formats (UEFI 2.x §12.9) */
#define EDENBOOT_PIXEL_RGBX    0u
#define EDENBOOT_PIXEL_BGRX    1u
#define EDENBOOT_PIXEL_BITMASK 2u
#define EDENBOOT_PIXEL_BLTONLY 3u

typedef struct {
    char active_slot[4];               /* "A" or "B" */
    char pending_slot[4];              /* "", "A", or "B" */
    int  tries_remaining;              /* decremented before EBS when pending */
    char slot_a_uuid[EDENBOOT_UUID_MAX];
    char slot_b_uuid[EDENBOOT_UUID_MAX];
    char data_uuid[EDENBOOT_UUID_MAX];
    char default_boot_args[EDENBOOT_ARGS_MAX];
    int  boot_menu_once;               /* 0 or 1 */
    char last_failed_slot[4];          /* "", "A", or "B" */
    int  loaded_from_plist;            /* 1 if parsed from \EFI\EDEN\EdenBoot.plist */
} edenboot_state_t;

typedef struct {
    int  use_slot_path;                /* 1 = boot \EFI\EDEN\slot-<X>\kernelcache */
    char selected_slot;                /* 'A' or 'B' (or 0 in legacy mode) */
    int  is_pending;                   /* 1 if booting PendingSlot */
    char rollback_from;                /* 'A'/'B' if rolled back this boot, else 0 */
    int  dirty;                        /* 1 if state was mutated and must be persisted */
    int  single_user;                  /* 1 if Recovery / Single-User (-s) selected */
    char kernel_path_ascii[EDENBOOT_PATH_MAX];
    char extra_boot_args[EDENBOOT_ARGS_MAX];
} edenboot_decision_t;

typedef struct {
    int    valid;
    eb_u64 fb_base;
    eb_u64 fb_size;
    eb_u32 width;
    eb_u32 height;
    eb_u32 pitch;          /* PixelsPerScanLine */
    eb_u32 row_bytes;      /* pitch * 4 */
    eb_u32 bpp;            /* 32 */
    eb_u32 pixel_format;   /* EDENBOOT_PIXEL_* */
    char   pixel_format_name[16]; /* "BGRX", "RGBX", "BitMask" */
    eb_u32 red_mask;
    eb_u32 green_mask;
    eb_u32 blue_mask;
    eb_u32 reserved_mask;
    eb_u32 edid_pref_w;
    eb_u32 edid_pref_h;
    eb_u32 edid_len;
    eb_u8  edid[256];
} edenboot_display_info_t;

typedef struct {
    eb_u64 smbios3_phys;
    eb_u64 smbios_phys;
    eb_u64 acpi20_phys;
    eb_u64 acpi10_phys;
} edenboot_fw_tables_t;

/* Initialize state to safe defaults (ActiveSlot="A", no pending slot). */
void edenboot_state_init(edenboot_state_t *st);

/* Parse XML EdenBoot.plist into *st. Returns 1 on valid plist, 0 otherwise. */
int edenboot_plist_parse(const char *buf, eb_usize len, edenboot_state_t *st);

/* Serialize *st into XML plist in buf (NUL-terminated). Returns byte length
 * excluding NUL, or 0 on buffer overflow. */
eb_usize edenboot_plist_serialize(const edenboot_state_t *st, char *buf, eb_usize cap);

/* Run the panic-safe A/B slot state machine. Mutates *st if PendingSlot is
 * decremented or rolled back, setting out->dirty = 1. */
void edenboot_resolve_boot(edenboot_state_t *st, edenboot_decision_t *out);

/* Handle a failed pending slot (e.g., missing/corrupt kernelcache): marks
 * PendingSlot as LastFailedSlot, clears PendingSlot, and resolves ActiveSlot
 * with eden_rollback_from=<Failed>. Returns 1 if rollback decision produced. */
int edenboot_rollback_on_load_failure(edenboot_state_t *st, edenboot_decision_t *out);

/* Override boot decision from interactive picker (slot='A'/'B', single_user=0/1). */
void edenboot_apply_picker_choice(const edenboot_state_t *st, char slot, int single_user,
                                  edenboot_decision_t *out);

/* Parse EDID 1.x preferred timing (Detailed Timing Descriptor #1).
 * Returns 1 if valid EDID with non-zero preferred width/height, else 0. */
int edenboot_parse_edid_preferred(const eb_u8 *edid, eb_usize len,
                                  eb_u32 *pref_w, eb_u32 *pref_h);

/* Score a candidate GOP mode (higher is better; 0 means unusable). */
eb_u64 edenboot_score_gop_mode(eb_u32 w, eb_u32 h, eb_u32 pixel_format,
                               eb_u32 red_mask, eb_u32 green_mask, eb_u32 blue_mask,
                               eb_u32 pref_w, eb_u32 pref_h, int is_current);

/* Fill pixel_format_name and default channel masks for a GOP mode. */
void edenboot_fill_pixel_format(edenboot_display_info_t *di, eb_u32 pixel_format,
                                eb_u32 red_mask, eb_u32 green_mask,
                                eb_u32 blue_mask, eb_u32 reserved_mask);

/* Append token(s) to a space-separated boot-args buffer safely. */
void edenboot_append_args(char *dst, eb_usize cap, const char *extra);

/* Check if a space-separated boot-args string contains exact token `tok`. */
int edenboot_args_has_token(const char *args, const char *tok);

#endif /* EDENBOOT_COMMON_H */
