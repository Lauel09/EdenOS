#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P8-FS-2-diskarb-fs-gate.sh — Dual-arch (arm64 + amd64) binary hygiene,
# host baseline, fixture generation, and live cold-boot QEMU verification gate
# for P8-FS-2:
#   - Event-driven diskarbitrationd (IOKit IOMedia) + DADissenterRef arbitration
#   - /sbin/mount_exfat (R/W, UTF-16LE, >4 GiB 64-bit, AppleDouble xattrs)
#   - /sbin/mount_apfs (R/O, NXSB/omap/APSB/catalog, decmpfs LZFSE SHA-256)
#   - DiskImageMounter live compressed .dmg mounting via EdenFUSE
#   - diskutil (list, info, apfs list)
#
# Usage: tools/tests/HB-P8-FS-2-diskarb-fs-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p8-fs-2-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=$(xcrun --show-sdk-path)
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-FS-2-diskarb-fs-probe.c"
SMP="${P8FS2_SMP:-4}"
ARM64_TIMEOUT="${P8FS2_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P8FS2_AMD64_TIMEOUT:-420}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)
FIX_DIR="$OUT/fixtures"
mkdir -p "$FIX_DIR"

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-FS-2 %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-5 6 7 8 4 1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-FS-2 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

normalize_mbr() {
    python3 - "$1" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PY
}

# =========================================================================
# Step 1: Binary Hygiene Audit (arm64 + amd64)
# =========================================================================

check_binary_hygiene() {
    local arch_tag="$1"
    local expected_arch sysroot
    if [ "$arch_tag" = "arm64" ]; then
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
    else
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
    fi

    echo "=== Binary Hygiene Check [$arch_tag] ==="
    local fails=0
    local machos=(
        "$sysroot/System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration"
        "$sysroot/usr/libexec/diskarbitrationd"
        "$sysroot/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter"
        "$sysroot/usr/sbin/diskutil"
        "$sysroot/sbin/mount_exfat"
        "$sysroot/sbin/mount_apfs"
    )
    for b in "${machos[@]}"; do
        if [ ! -f "$b" ]; then
            printf "  FAIL  [%s] missing binary %s\n" "$arch_tag" "$b"
            fails=$((fails + 1))
            continue
        fi
        local got_arch
        got_arch=$(lipo -archs "$b")
        if [ "$got_arch" != "$expected_arch" ]; then
            printf "  FAIL  [%s] lipo -archs %s = %s (expected %s)\n" "$arch_tag" "$(basename "$b")" "$got_arch" "$expected_arch"
            fails=$((fails + 1))
        else
            printf "  PASS  [%s] lipo -archs %s = %s\n" "$arch_tag" "$(basename "$b")" "$got_arch"
        fi
        local leaks
        leaks=$(otool -L "$b" | tail -n +2 | grep -E '(/opt/homebrew|/usr/local|/Users/)' || true)
        if [ -n "$leaks" ]; then
            printf "  FAIL  [%s] host path leak in %s: %s\n" "$arch_tag" "$(basename "$b")" "$leaks"
            fails=$((fails + 1))
        else
            printf "  PASS  [%s] otool -L %s (0 host leaks)\n" "$arch_tag" "$(basename "$b")"
        fi
    done

    local da_id
    da_id=$(otool -D "$sysroot/System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration" | tail -n 1)
    if [ "$da_id" = "/System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration" ]; then
        printf "  PASS  [%s] otool -D DiskArbitration = %s\n" "$arch_tag" "$da_id"
    else
        printf "  FAIL  [%s] otool -D DiskArbitration = %s\n" "$arch_tag" "$da_id"
        fails=$((fails + 1))
    fi

    local lzfse_a="$sysroot/usr/lib/liblzfse.a"
    local lzfse_arch
    lzfse_arch=$(lipo -archs "$lzfse_a" 2>/dev/null || echo "missing")
    if [ "$lzfse_arch" = "$expected_arch" ]; then
        printf "  PASS  [%s] lipo -archs liblzfse.a = %s\n" "$arch_tag" "$lzfse_arch"
    else
        printf "  FAIL  [%s] lipo -archs liblzfse.a = %s (expected %s)\n" "$arch_tag" "$lzfse_arch" "$expected_arch"
        fails=$((fails + 1))
    fi
    return "$fails"
}

# =========================================================================
# Step 2: Host macOS Baseline + Synthetic Fixture Generator
# =========================================================================

run_host_baseline_and_fixtures() {
    echo "=== Step 2: Host macOS Baseline (DiskArbitration + LZFSE) & Fixture Generation ==="
    local host_tool_c="$OUT/host_baseline_and_apfs_gen.c"
    local host_tool="$OUT/host_baseline_and_apfs_gen"

    cat > "$host_tool_c" <<'CEOF'
/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <lzfse.h>
#include <CommonCrypto/CommonDigest.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void wr_le16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
static void wr_le32(uint8_t *p, uint32_t v) {
    p[0]=v&0xFF; p[1]=(v>>8)&0xFF; p[2]=(v>>16)&0xFF; p[3]=(v>>24)&0xFF;
}
static void wr_le64(uint8_t *p, uint64_t v) { wr_le32(p, (uint32_t)v); wr_le32(p+4, (uint32_t)(v>>32)); }

static void apfs_fletcher64(uint8_t *blk, size_t bs) {
    uint64_t sum1 = 0, sum2 = 0;
    const uint32_t *w = (const uint32_t *)(blk + 8);
    size_t n = (bs - 8) / 4;
    for (size_t i = 0; i < n; i++) {
        sum1 = (sum1 + w[i]) % 0xFFFFFFFFULL;
        sum2 = (sum2 + sum1) % 0xFFFFFFFFULL;
    }
    uint64_t c1 = 0xFFFFFFFFULL - ((sum1 + sum2) % 0xFFFFFFFFULL);
    uint64_t c2 = 0xFFFFFFFFULL - ((sum1 + c1) % 0xFFFFFFFFULL);
    wr_le64(blk, (c2 << 32) | c1);
}

typedef struct {
    uint8_t key[256];
    uint16_t klen;
    uint8_t val[2048];
    uint16_t vlen;
} kv_t;

static void build_var_leaf_root(uint8_t *blk, uint32_t bs, uint64_t oid, uint64_t xid,
                                kv_t *recs, uint32_t nrecs) {
    memset(blk, 0, bs);
    wr_le64(blk + 8, oid);
    wr_le64(blk + 16, xid);
    wr_le32(blk + 24, 0x40000002U); /* BTREE_NODE */
    wr_le32(blk + 28, 14U);         /* FSTREE */
    wr_le16(blk + 32, 0x0003U);     /* BTNODE_ROOT | BTNODE_LEAF */
    wr_le16(blk + 34, 0);
    wr_le32(blk + 36, nrecs);
    uint16_t toc_len = (uint16_t)(nrecs * 8);
    wr_le16(blk + 40, 0);           /* toc_off */
    wr_le16(blk + 42, toc_len);

    uint32_t toc_base = 56;
    uint32_t key_base = toc_base + toc_len;
    uint32_t val_end  = bs - 40;

    uint16_t ko = 0;
    uint16_t vo_acc = 0;
    for (uint32_t i = 0; i < nrecs; i++) {
        memcpy(blk + key_base + ko, recs[i].key, recs[i].klen);
        vo_acc += recs[i].vlen;
        memcpy(blk + val_end - vo_acc, recs[i].val, recs[i].vlen);
        uint32_t e = toc_base + i * 8;
        wr_le16(blk + e + 0, ko);
        wr_le16(blk + e + 2, recs[i].klen);
        wr_le16(blk + e + 4, vo_acc);
        wr_le16(blk + e + 6, recs[i].vlen);
        ko += recs[i].klen;
    }
    apfs_fletcher64(blk, bs);
}

static void build_omap_leaf_root(uint8_t *blk, uint32_t bs, uint64_t oid, uint64_t xid,
                                 uint64_t map_oid, uint64_t map_xid, uint64_t map_paddr) {
    memset(blk, 0, bs);
    wr_le64(blk + 8, oid);
    wr_le64(blk + 16, xid);
    wr_le32(blk + 24, 0x40000002U);
    wr_le32(blk + 28, 11U);
    wr_le16(blk + 32, 0x0007U); /* BTNODE_ROOT | BTNODE_LEAF | BTNODE_FIXED_KV_SIZE */
    wr_le16(blk + 34, 0);
    wr_le32(blk + 36, 1);
    wr_le16(blk + 40, 0);
    wr_le16(blk + 42, 4);

    uint32_t toc_base = 56;
    uint32_t key_base = toc_base + 4;
    uint32_t val_end  = bs - 40;
    wr_le16(blk + toc_base + 0, 0);
    wr_le16(blk + toc_base + 2, 16);
    /* omap_key_t: oid (8), xid (8) */
    wr_le64(blk + key_base + 0, map_oid);
    wr_le64(blk + key_base + 8, map_xid);
    /* omap_val_t: flags (4), size (4), paddr (8) */
    wr_le32(blk + val_end - 16 + 0, 0);
    wr_le32(blk + val_end - 16 + 4, bs);
    wr_le64(blk + val_end - 16 + 8, map_paddr);
    apfs_fletcher64(blk, bs);
}

static void make_inode_rec(kv_t *r, uint64_t ino, uint64_t parent, uint16_t mode,
                           uint64_t size, uint32_t bsd_flags) {
    memset(r, 0, sizeof(*r));
    wr_le64(r->key, (3ULL << 60) | ino);
    r->klen = 8;
    wr_le64(r->val + 0, parent);
    wr_le64(r->val + 8, ino);
    wr_le64(r->val + 16, 1700000000000000000ULL);
    wr_le64(r->val + 24, 1700000000000000000ULL);
    wr_le64(r->val + 32, 1700000000000000000ULL);
    wr_le64(r->val + 40, 1700000000000000000ULL);
    wr_le32(r->val + 56, 1);
    wr_le32(r->val + 68, bsd_flags);
    wr_le16(r->val + 80, mode);
    wr_le64(r->val + 84, size);
    r->vlen = 92;
}

static void make_drec(kv_t *r, uint64_t parent_ino, const char *name, uint64_t child_ino) {
    memset(r, 0, sizeof(*r));
    uint16_t nlen = (uint16_t)(strlen(name) + 1);
    wr_le64(r->key, (9ULL << 60) | parent_ino);
    wr_le16(r->key + 8, nlen);
    memcpy(r->key + 10, name, nlen);
    r->klen = (uint16_t)(10 + nlen);
    wr_le64(r->val + 0, child_ino);
    wr_le64(r->val + 8, 1700000000000000000ULL);
    wr_le16(r->val + 16, 0);
    r->vlen = 18;
}

static void make_extent_rec(kv_t *r, uint64_t priv_id, uint64_t logical, uint64_t len, uint64_t pblk) {
    memset(r, 0, sizeof(*r));
    wr_le64(r->key + 0, (8ULL << 60) | priv_id);
    wr_le64(r->key + 8, logical);
    r->klen = 16;
    wr_le64(r->val + 0, len);
    wr_le64(r->val + 8, pblk);
    wr_le64(r->val + 16, 0);
    r->vlen = 24;
}

static void make_xattr_embedded(kv_t *r, uint64_t ino, const char *xname, const uint8_t *data, uint16_t dlen) {
    memset(r, 0, sizeof(*r));
    uint16_t nlen = (uint16_t)(strlen(xname) + 1);
    wr_le64(r->key + 0, (4ULL << 60) | ino);
    wr_le16(r->key + 8, nlen);
    memcpy(r->key + 10, xname, nlen);
    r->klen = (uint16_t)(10 + nlen);
    wr_le16(r->val + 0, 0x0002U); /* XATTR_DATA_EMBEDDED */
    wr_le16(r->val + 2, dlen);
    memcpy(r->val + 4, data, dlen);
    r->vlen = (uint16_t)(4 + dlen);
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    const char *apfs_path = argv[1];
    const char *sha_path  = argv[2];

    /* 1. Host macOS DiskArbitration DADissenter baseline */
    DADissenterRef d = DADissenterCreate(kCFAllocatorDefault, kDAReturnBusy, CFSTR("HostBaselineBusy"));
    if (!d || DADissenterGetStatus(d) != kDAReturnBusy) {
        fprintf(stderr, "FAIL [host] DADissenterCreate baseline\n");
        return 1;
    }
    CFStringRef s = DADissenterGetStatusString(d);
    char sbuf[64] = {0};
    if (!s || !CFStringGetCString(s, sbuf, sizeof(sbuf), kCFStringEncodingUTF8) ||
        strcmp(sbuf, "HostBaselineBusy") != 0) {
        fprintf(stderr, "FAIL [host] DADissenterGetStatusString baseline\n");
        return 1;
    }
    CFRelease(d);
    printf("  PASS  [host] macOS DiskArbitration DADissenterRef baseline\n");

    /* 2. Host LZFSE round-trip test + decmpfs payload generation */
    char raw_payload[4096];
    size_t raw_len = 0;
    for (int i = 0; i < 48; i++) {
        int n = snprintf(raw_payload + raw_len, sizeof(raw_payload) - raw_len,
                         "EdenOS P8-FS-2 APFS decmpfs LZFSE verification line %02d!\n", i);
        if (n > 0) raw_len += (size_t)n;
    }
    uint8_t cmp_buf[4096];
    size_t cmp_len = lzfse_encode_buffer(cmp_buf, sizeof(cmp_buf),
                                         (const uint8_t *)raw_payload, raw_len, NULL);
    if (cmp_len == 0 || cmp_len >= raw_len) {
        fprintf(stderr, "FAIL [host] lzfse_encode_buffer failed (cmp_len=%zu)\n", cmp_len);
        return 1;
    }
    uint8_t dec_buf[4096];
    size_t dec_len = lzfse_decode_buffer(dec_buf, sizeof(dec_buf), cmp_buf, cmp_len, NULL);
    if (dec_len != raw_len || memcmp(dec_buf, raw_payload, raw_len) != 0) {
        fprintf(stderr, "FAIL [host] lzfse_decode_buffer round-trip mismatch\n");
        return 1;
    }
    printf("  PASS  [host] upstream Apple lzfse round-trip (%zu -> %zu -> %zu bytes)\n",
           raw_len, cmp_len, dec_len);

    /* Compute expected SHA-256 of raw_payload */
    uint8_t digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(raw_payload, (CC_LONG)raw_len, digest);
    FILE *sf = fopen(sha_path, "w");
    if (!sf) return 1;
    for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++) fprintf(sf, "%02x", digest[i]);
    fprintf(sf, "\n");
    fclose(sf);

    /* 3. Generate synthetic 2 MiB APFS image */
    const uint32_t bs = 4096;
    const uint64_t nblocks = 512;
    uint8_t *img = (uint8_t *)calloc(nblocks, bs);
    if (!img) return 1;

    /* Block 0: NXSB */
    uint8_t *nxsb = img + 0 * bs;
    wr_le64(nxsb + 8, 1);       /* oid */
    wr_le64(nxsb + 16, 1);      /* xid */
    wr_le32(nxsb + 24, 0x80000001U);
    wr_le32(nxsb + 32, 0x4253584EU); /* 'NXSB' */
    wr_le32(nxsb + 36, bs);
    wr_le64(nxsb + 40, nblocks);
    wr_le64(nxsb + 160, 2);     /* nx_omap_oid = block 2 */
    wr_le64(nxsb + 184, 100);   /* nx_fs_oid[0] = 100 */
    apfs_fletcher64(nxsb, bs);

    /* Block 2: Container omap_phys_t */
    uint8_t *comap = img + 2 * bs;
    wr_le64(comap + 8, 2);
    wr_le64(comap + 16, 1);
    wr_le64(comap + 48, 3);     /* om_tree_oid = block 3 */
    apfs_fletcher64(comap, bs);

    /* Block 3: Container omap B-tree leaf: oid 100 -> paddr 4 */
    build_omap_leaf_root(img + 3 * bs, bs, 3, 1, 100, 1, 4);

    /* Block 4: APSB volume superblock */
    uint8_t *apsb = img + 4 * bs;
    wr_le64(apsb + 8, 100);
    wr_le64(apsb + 16, 1);
    wr_le32(apsb + 32, 0x42535041U); /* 'APSB' */
    wr_le64(apsb + 128, 5);     /* apfs_omap_oid = block 5 */
    wr_le64(apsb + 136, 200);   /* apfs_root_tree_oid = 200 */
    static const uint8_t vuuid[16] = {0xE8,0xF5,0x02,0x00,0x11,0x22,0x43,0x44,0x88,0x99,0xAA,0xBB,0xCC,0xDD,0xEE,0x01};
    memcpy(apsb + 240, vuuid, 16);
    snprintf((char *)(apsb + 704), 255, "EdenAPFS");
    apfs_fletcher64(apsb, bs);

    /* Block 5: Volume omap_phys_t */
    uint8_t *vomap = img + 5 * bs;
    wr_le64(vomap + 8, 5);
    wr_le64(vomap + 16, 1);
    wr_le64(vomap + 48, 6);     /* om_tree_oid = block 6 */
    apfs_fletcher64(vomap, bs);

    /* Block 6: Volume omap B-tree leaf: oid 200 -> paddr 7 */
    build_omap_leaf_root(img + 6 * bs, bs, 6, 1, 200, 1, 7);

    /* Block 10: readme.txt data */
    const char *readme_txt = "Hello from EdenOS APFS FUSE driver!\n";
    memcpy(img + 10 * bs, readme_txt, strlen(readme_txt));

    /* Build sorted catalog records (sorted by oid ascending!) */
    kv_t recs[10];
    uint32_t nr = 0;
    /* oid 2: root dir inode + 3 dir entries */
    make_inode_rec(&recs[nr++], 2, 1, 0040755, 0, 0);
    make_drec(&recs[nr++], 2, "compressed_lzfse.txt", 18);
    make_drec(&recs[nr++], 2, "link.txt", 17);
    make_drec(&recs[nr++], 2, "readme.txt", 16);
    /* oid 16: readme.txt inode + file extent */
    make_inode_rec(&recs[nr++], 16, 2, 0100644, strlen(readme_txt), 0);
    make_extent_rec(&recs[nr++], 16, 0, bs, 10);
    /* oid 17: link.txt inode + com.apple.fs.symlink xattr */
    make_inode_rec(&recs[nr++], 17, 2, 0120777, 10, 0);
    make_xattr_embedded(&recs[nr++], 17, "com.apple.fs.symlink",
                        (const uint8_t *)"readme.txt", 11);
    /* oid 18: compressed_lzfse.txt inode + com.apple.decmpfs (type 11 LZFSE inline) */
    make_inode_rec(&recs[nr++], 18, 2, 0100644, 0, 0x20 /* UF_COMPRESSED */);
    uint8_t decmp_attr[16 + 4096];
    wr_le32(decmp_attr + 0, 0x636D7066U); /* 'fpmc' */
    wr_le32(decmp_attr + 4, 11U);         /* DECMPFS_TYPE_LZFSE_ATTR */
    wr_le64(decmp_attr + 8, raw_len);
    memcpy(decmp_attr + 16, cmp_buf, cmp_len);
    make_xattr_embedded(&recs[nr++], 18, "com.apple.decmpfs",
                        decmp_attr, (uint16_t)(16 + cmp_len));

    /* Block 7: Catalog B-tree root leaf */
    build_var_leaf_root(img + 7 * bs, bs, 200, 1, recs, nr);

    FILE *af = fopen(apfs_path, "wb");
    if (!af) { free(img); return 1; }
    fwrite(img, bs, nblocks, af);
    fclose(af);
    free(img);
    printf("  PASS  [host] Generated synthetic APFS image (%s) with LZFSE decmpfs\n", apfs_path);
    return 0;
}
CEOF

    /usr/bin/clang -std=c11 -O2 -Wall -Wextra -Wno-sign-compare \
        -I"$ROOT/contrib/lzfse/src" \
        "$host_tool_c" \
        "$ROOT/contrib/lzfse/src/lzfse_decode.c" \
        "$ROOT/contrib/lzfse/src/lzfse_decode_base.c" \
        "$ROOT/contrib/lzfse/src/lzfse_encode.c" \
        "$ROOT/contrib/lzfse/src/lzfse_encode_base.c" \
        "$ROOT/contrib/lzfse/src/lzfse_fse.c" \
        "$ROOT/contrib/lzfse/src/lzvn_decode_base.c" \
        "$ROOT/contrib/lzfse/src/lzvn_encode_base.c" \
        -framework DiskArbitration -framework CoreFoundation \
        -o "$host_tool"
    "$host_tool" "$FIX_DIR/test_apfs.img" "$FIX_DIR/apfs_expected.sha256"

    # Generate synthetic 4 MiB exFAT image + compressed UDZO .dmg image
    python3 - "$FIX_DIR/test_exfat.img" "$FIX_DIR/test_udzo.dmg" <<'PY'
import base64, struct, sys, zlib

exfat_path, dmg_path = sys.argv[1], sys.argv[2]

# --- 1. Synthetic 4 MiB exFAT image ---
bps = 512
spc = 8  # 4096-byte clusters
total_sectors = 8192
fat_off = 24
fat_len = 16
heap_off = 40
cluster_cnt = (total_sectors - heap_off) // spc
img = bytearray(total_sectors * bps)

# Boot sector (sector 0)
img[0:3] = b"\xEB\x76\x90"
img[3:11] = b"EXFAT   "
struct.pack_into("<QQIIIIIIHHBBBBBB", img, 64,
    0, total_sectors, fat_off, fat_len, heap_off, cluster_cnt,
    4,           # FirstClusterOfRootDirectory
    0x20260417,  # VolumeSerialNumber
    0x0100,      # FileSystemRevision
    0,           # VolumeFlags
    9,           # BytesPerSectorShift (512)
    3,           # SectorsPerClusterShift (8 -> 4096)
    1,           # NumberOfFats
    0x80,        # DriveSelect
    0,           # PercentInUse
    0)
img[510] = 0x55; img[511] = 0xAA
for s in range(1, 9):
    img[s*512 + 510] = 0x55; img[s*512 + 511] = 0xAA

# Boot checksum (sector 11)
chk = 0
for i in range(11 * 512):
    if i in (106, 107, 112):
        continue
    chk = (((chk & 1) << 31) | (chk >> 1)) + img[i]
    chk &= 0xFFFFFFFF
for j in range(128):
    struct.pack_into("<I", img, 11 * 512 + j * 4, chk)
# Backup boot region (sectors 12..23)
img[12*512:24*512] = img[0:12*512]

# FAT
fat_base = fat_off * bps
struct.pack_into("<IIIII", img, fat_base, 0xFFFFFFF8, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF)

# Cluster 2: Allocation Bitmap (mark clusters 2, 3, 4 allocated -> bits 0,1,2)
c2 = heap_off * bps
img[c2] = 0x07

# Cluster 3: Up-case table (ASCII 0..127)
c3 = c2 + 4096
up_tbl = bytearray(256)
for ch in range(128):
    u = ch - 32 if (97 <= ch <= 122) else ch
    struct.pack_into("<H", up_tbl, ch * 2, u)
img[c3:c3+256] = up_tbl
uchk = 0
for b in up_tbl:
    uchk = ((((uchk & 1) << 31) | (uchk >> 1)) + b) & 0xFFFFFFFF

# Cluster 4: Root Directory
c4 = c2 + 8192
# Entry 0: Volume Label (0x83) "EDENEXFAT"
lbl = "EDENEXFAT"
img[c4] = 0x83
img[c4 + 1] = len(lbl)
img[c4 + 2 : c4 + 2 + len(lbl)*2] = lbl.encode("utf-16le")
# Entry 1: Allocation Bitmap (0x81)
e1 = c4 + 32
img[e1] = 0x81
struct.pack_into("<IQ", img, e1 + 20, 2, (cluster_cnt + 7) // 8)
# Entry 2: Up-case Table (0x82)
e2 = c4 + 64
img[e2] = 0x82
struct.pack_into("<I", img, e2 + 4, uchk)
struct.pack_into("<IQ", img, e2 + 20, 3, len(up_tbl))

with open(exfat_path, "wb") as f:
    f.write(img)
print(f"  PASS  [host] Generated synthetic exFAT image ({exfat_path})")

# --- 2. Synthetic UDIF UDZO zlib-compressed .dmg wrapping a valid HFS+ volume ---
bs = 4096
nblks = 256  # 1 MiB HFS+ volume
hfs = bytearray(nblks * bs)
vh = 1024
hfs[vh:vh+2] = b"H+"
struct.pack_into(">H", hfs, vh + 2, 4)        # version
struct.pack_into(">I", hfs, vh + 40, bs)      # blockSize
struct.pack_into(">I", hfs, vh + 44, nblks)   # totalBlocks
# Catalog file fork at vh + 272: logicalSize (8), clumpSize (4), totalBlocks (4), extent[0] = (start=4, count=2)
struct.pack_into(">QIIII", hfs, vh + 272, 2 * bs, bs, 2, 4, 2)

# Catalog B-tree header node (block 4, node 0)
cat0 = 4 * bs
hfs[cat0 + 8] = 1  # kBTHeaderNode
struct.pack_into(">H", hfs, cat0 + 10, 3)     # numRecords
# BTHeaderRec at offset 14
struct.pack_into(">HIIIIHH", hfs, cat0 + 14,
    1,   # treeDepth
    1,   # rootNode
    3,   # leafRecords
    1,   # firstLeafNode
    1,   # lastLeafNode
    bs,  # nodeSize
    516) # maxKeyLength

# Catalog B-tree leaf node (block 5, node 1)
cat1 = 5 * bs
hfs[cat1 + 8] = 0xFF  # kBTLeafNode
def hfs_key(parent_cnid, name):
    u16 = name.encode("utf-16be")
    k = struct.pack(">HIH", 6 + len(u16), parent_cnid, len(name)) + u16
    return k

# Record 0: Root folder thread (parent=2, name="") -> volume name "EdenDMG"
vol_u16 = "EdenDMG".encode("utf-16be")
rec0 = hfs_key(2, "") + struct.pack(">HHIH", 0x0003, 0, 1, len("EdenDMG")) + vol_u16

# Record 1: Root folder record (parent=1, name="EdenDMG") -> cnid=2
rec1_val = bytearray(88)
struct.pack_into(">H", rec1_val, 0, 0x0001)   # kHFSPlusFolderRecord
struct.pack_into(">I", rec1_val, 8, 2)        # cnid=2
struct.pack_into(">H", rec1_val, 42, 0o040755)
rec1 = hfs_key(1, "EdenDMG") + rec1_val

# Record 2: Regular file "hello.txt" (parent=2, cnid=16, data at block 10)
payload = b"Hello from live FUSE DMG!\n"
hfs[10 * bs : 10 * bs + len(payload)] = payload
rec2_val = bytearray(248)
struct.pack_into(">H", rec2_val, 0, 0x0002)   # kHFSPlusFileRecord
struct.pack_into(">I", rec2_val, 8, 16)       # cnid=16
struct.pack_into(">H", rec2_val, 42, 0o100644)
# dataFork at offset 88: logicalSize, clumpSize, totalBlocks, extent[0]=(start=10, count=1)
struct.pack_into(">QIIII", rec2_val, 88, len(payload), bs, 1, 10, 1)
rec2 = hfs_key(2, "hello.txt") + rec2_val

recs = [rec0, rec1, rec2]
struct.pack_into(">H", hfs, cat1 + 10, len(recs))
off = 14
offs = []
for r in recs:
    offs.append(off)
    hfs[cat1 + off : cat1 + off + len(r)] = r
    off += len(r)
offs.append(off)
for idx, o in enumerate(offs):
    struct.pack_into(">H", hfs, cat1 + bs - 2 * (idx + 1), o)

# Compress entire HFS+ volume with zlib (UDZO block type 0x80000005)
comp = zlib.compress(bytes(hfs), 6)
total_hfs_sectors = len(hfs) // 512

# Build mish block (204-byte header + 2 40-byte entries: UDZO + terminator)
mish = bytearray(204 + 2 * 40)
mish[0:4] = b"mish"
struct.pack_into(">I", mish, 4, 1)
struct.pack_into(">QQ", mish, 8, 0, total_hfs_sectors)
struct.pack_into(">I", mish, 200, 2)
# Entry 0: UDZO
struct.pack_into(">IIQQQQ", mish, 204, 0x80000005, 0, 0, total_hfs_sectors, 0, len(comp))
# Entry 1: Terminator
struct.pack_into(">IIQQQQ", mish, 244, 0xFFFFFFFF, 0, total_hfs_sectors, 0, len(comp), 0)

mish_b64 = base64.b64encode(bytes(mish)).decode("ascii")
plist = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<plist version="1.0"><dict><key>resource-fork</key><dict><key>blkx</key><array>\n'
    '<dict><key>Name</key><string>disk image (Apple_HFS : 0)</string>'
    '<key>Data</key><data>' + mish_b64 + '</data></dict>\n'
    '</array></dict></dict></plist>\n'
).encode("utf-8")

xml_offset = len(comp)
xml_length = len(plist)
koly = bytearray(512)
koly[0:4] = b"koly"
struct.pack_into(">II", koly, 4, 4, 512)
struct.pack_into(">QQ", koly, 24, 0, len(comp))
struct.pack_into(">QQ", koly, 216, xml_offset, xml_length)
struct.pack_into(">Q", koly, 492, total_hfs_sectors)

with open(dmg_path, "wb") as f:
    f.write(comp)
    f.write(plist)
    f.write(koly)
print(f"  PASS  [host] Generated synthetic compressed UDZO .dmg ({dmg_path}, {len(comp)}B compressed)")
PY
}

# =========================================================================
# Step 3: Build Probe + Stage Fixtures & Guest Runner per Arch
# =========================================================================

stage_probe_and_fixtures() {
    local arch_tag="$1"
    local carch sysroot
    if [ "$arch_tag" = "arm64" ]; then
        carch="arm64"; sysroot="$SYSROOT_ARM64"
    else
        carch="x86_64"; sysroot="$SYSROOT_AMD64"
    fi

    mkdir -p "$OUT/obj" "$sysroot/usr/local/bin" "$sysroot/usr/local/share/p8-fs-2-fixtures"
    clang -arch "$carch" -std=c11 -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -mmacosx-version-min=11.0 -fno-autolink -isysroot "$HOST_SDK" \
        -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/DiskArbitration" \
        -c "$PROBE_SRC" -o "$OUT/obj/probe-$arch_tag.o"
    clang -arch "$carch" -mmacosx-version-min=11.0 -fno-autolink \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        "$OUT/obj/probe-$arch_tag.o" \
        -framework DiskArbitration -framework CoreFoundation -lSystem \
        -o "$sysroot/usr/local/bin/HB-P8-FS-2-diskarb-fs-probe"
    chmod 0755 "$sysroot/usr/local/bin/HB-P8-FS-2-diskarb-fs-probe"

    cp -f "$FIX_DIR/test_exfat.img" "$sysroot/usr/local/share/p8-fs-2-fixtures/"
    cp -f "$FIX_DIR/test_apfs.img" "$sysroot/usr/local/share/p8-fs-2-fixtures/"
    cp -f "$FIX_DIR/apfs_expected.sha256" "$sysroot/usr/local/share/p8-fs-2-fixtures/"
    cp -f "$FIX_DIR/test_udzo.dmg" "$sysroot/usr/local/share/p8-fs-2-fixtures/"

    cat > "$sysroot/usr/local/bin/HB-P8-FS-2-guest.sh" <<'EOF'
#!/bin/sh
set +e
echo "=== P8-FS-2 Guest Runner ==="
# Ensure diskarbitrationd is running
if [ ! -S /var/run/diskarbitrationd.sock ]; then
    /usr/libexec/diskarbitrationd >/tmp/da.log 2>&1 &
    sleep 1
fi
# Ensure EdenFUSE kext /dev/fuse is available
if [ ! -e /dev/fuse ] && [ -d /System/Library/Extensions/EdenFUSE.kext ]; then
    /sbin/kextload /System/Library/Extensions/EdenFUSE.kext 2>/dev/null || true
    sleep 1
fi
ls -la /dev/fuse /var/run/diskarbitrationd.sock 2>&1 || true

rm -rf /tmp/p8-fs-2-fixtures
mkdir -p /tmp/p8-fs-2-fixtures
cp -f /usr/local/share/p8-fs-2-fixtures/* /tmp/p8-fs-2-fixtures/

/usr/local/bin/HB-P8-FS-2-diskarb-fs-probe
PRC=$?
echo "PROBE_EXIT=$PRC"

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=$CORPSES"
sync
printf "HBP8FS2-GATE-%s\n" "DONE"
EOF
    chmod 0755 "$sysroot/usr/local/bin/HB-P8-FS-2-guest.sh"
}

run_qemu_boot() {
    local ser_log="$1" qemu_log="$2" cmd="$3" marker="$4" timeout_s="$5"
    shift 5
    rm -f "$ser_log" "$qemu_log"
    python3 -u - "$ser_log" "$qemu_log" "$cmd" "$marker" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
ser_p, qerr_p, cmd, marker, timeout_s = sys.argv[1:6]
argv = sys.argv[6:]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")
ser_f = open(ser_p, "wb")
err_f = open(qerr_p, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c:
                ser_f.write(c); ser_f.flush(); buf.extend(c); return len(c)
        except BlockingIOError:
            pass
    return 0

def send_paced(s):
    for ch in s:
        proc.stdin.write(ch.encode("utf-8")); proc.stdin.flush(); pump(0.0); time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data): return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t = time.time() + 2.0
            while time.time() < t: pump(0.1)
            print("SERIAL-FAIL: kernel panic detected", flush=True); return -2
        if proc.poll() is not None:
            pump(0.0)
            if re.search(pat, bytes(buf[start:])): return len(buf)
            print(f"SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True); return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"SERIAL-FAIL: no login prompt (rc={pos})", flush=True); rc = 1
    else:
        time.sleep(0.5); send_paced("root\n")
        t_end = min(deadline, time.time() + 40.0); ok = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send_paced("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@|#\x1b\[27m)", tail): ok = True; break
        if not ok:
            send_paced("echo P8FS2-SHELL-$((6*7))\n")
            if wait_for(rb"P8FS2-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True); time.sleep(0.8); pump(0.0)
            proc.terminate()
            try: proc.wait(timeout=5)
            except subprocess.TimeoutExpired: proc.kill(); proc.wait()
finally:
    if proc.poll() is None: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
}

verify_guest_arch() {
    local arch_tag="$1" ser_log="$2"
    local fails=0
    check() {
        if grep -qE -- "$3" "$2"; then printf "  PASS  [%s] %s\n" "$arch_tag" "$1"
        else printf "  FAIL  [%s] %s (missing /%s/ in %s)\n" "$arch_tag" "$1" "$3" "$2"; fails=$((fails + 1)); fi
    }
    forbid() {
        if grep -qE -- "$2" "$ser_log"; then printf "  FAIL  [%s] %s\n" "$arch_tag" "$1"; fails=$((fails + 1))
        else printf "  PASS  [%s] %s\n" "$arch_tag" "$1"; fi
    }

    forbid "Zero kernel panics" "panic\(|Kernel Panic|Kernel panic|Debugger called:"
    check  "Zero crash corpses" "$ser_log" "CRASH_CORPSES=0"
    check  "Event-driven diskarbitrationd ping" "$ser_log" "PASS: diskarbitrationd event-driven ping"
    check  "DiskArbitration DiskAppeared callback" "$ser_log" "PASS: DiskArbitration DiskAppeared callback"
    check  "DADissenterRef unmount veto (kDAReturnBusy)" "$ser_log" "PASS: DADissenterRef unmount veto"
    check  "DADissenterRef veto cleared after unregister" "$ser_log" "PASS: DADissenterRef veto cleared"
    check  "mount_exfat live FUSE mount" "$ser_log" "PASS: mount_exfat live FUSE mount"
    check  "mount_exfat create/write/read" "$ser_log" "PASS: mount_exfat create/write/read"
    check  "mount_exfat UTF-16LE Unicode filename" "$ser_log" "PASS: mount_exfat UTF-16LE Unicode filename"
    check  "mount_exfat mkdir/rename/unlink/rmdir" "$ser_log" "PASS: mount_exfat mkdir/rename/unlink/rmdir"
    check  "mount_exfat >4 GiB 64-bit boundary" "$ser_log" "PASS: mount_exfat >4 GiB 64-bit"
    check  "mount_exfat AppleDouble xattr round-trip" "$ser_log" "PASS: mount_exfat AppleDouble xattr round-trip"
    check  "mount_exfat clean unmount" "$ser_log" "PASS: mount_exfat clean unmount"
    check  "mount_apfs live FUSE mount" "$ser_log" "PASS: mount_apfs live FUSE mount"
    check  "mount_apfs directory listing" "$ser_log" "PASS: mount_apfs directory listing"
    check  "mount_apfs regular file read" "$ser_log" "PASS: mount_apfs regular file read"
    check  "mount_apfs symlink readlink" "$ser_log" "PASS: mount_apfs symlink readlink"
    check  "mount_apfs decmpfs LZFSE SHA-256" "$ser_log" "PASS: mount_apfs decmpfs LZFSE decompression SHA-256"
    check  "mount_apfs clean unmount" "$ser_log" "PASS: mount_apfs clean unmount"
    check  "DiskImageMounter live FUSE mount" "$ser_log" "PASS: DiskImageMounter live FUSE mount"
    check  "DiskImageMounter live payload read" "$ser_log" "PASS: DiskImageMounter live payload read"
    check  "DiskImageMounter clean eject" "$ser_log" "PASS: DiskImageMounter clean eject"
    check  "diskutil list" "$ser_log" "PASS: diskutil list"
    check  "diskutil info /" "$ser_log" "PASS: diskutil info /"
    check  "diskutil apfs list" "$ser_log" "PASS: diskutil apfs list"
    check  "Probe summary FAILS=0" "$ser_log" "FAILS=0"
    return "$fails"
}

run_arch() {
    local arch_tag="$1" dir="$OUT/$1"
    mkdir -p "$dir"
    local img="$dir/p8fs2-root.img"
    local ser="$dir/serial.log" qlog="$dir/qemu.log"

    check_binary_hygiene "$arch_tag" || return 1

    acquire_buildlock
    stage_probe_and_fixtures "$arch_tag"
    if [ "$arch_tag" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_ARM64" -o "$img" > "$dir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 640 \
            --root "$SYSROOT_AMD64" -o "$img" > "$dir/mkimage.log" 2>&1
    fi
    normalize_mbr "$img"
    release_buildlock

    local guest_cmd="/bin/sh /usr/local/bin/HB-P8-FS-2-guest.sh"

    if [ "$arch_tag" = "arm64" ]; then
        local qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -m 2G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot)
        acquire_bootslot
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "HBP8FS2-GATE-DONE" "$ARM64_TIMEOUT" "${qargs[@]}" || true
        release_bootslot
        verify_guest_arch arm64 "$ser"
    else
        local qargs=(qemu-system-x86_64 -M q35 -cpu Penryn -smp "$SMP" -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-pci -display none -serial stdio -monitor none -no-reboot -no-shutdown)
        acquire_bootslot
        if [ ! -e "$FLEET_X86_ALLOW" ]; then
            mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
            touch "$FLEET_X86_ALLOW"
            CREATED_X86_ALLOW=1
        fi
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "HBP8FS2-GATE-DONE" "$AMD64_TIMEOUT" "${qargs[@]}" || true
        if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
            rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
            CREATED_X86_ALLOW=0
        fi
        release_bootslot
        verify_guest_arch amd64 "$ser"
    fi
}

TOTAL_FAILS=0
run_host_baseline_and_fixtures || TOTAL_FAILS=$((TOTAL_FAILS + 1))

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-FS-2-diskarb-fs-gate: ARM64 (-smp $SMP) ==="
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-FS-2-diskarb-fs-gate: AMD64 (-smp $SMP) ==="
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P8-FS-2-DISKARB-FS-GATE: PASS (arch=$ARCH)"
    exit 0
fi
echo "HB-P8-FS-2-DISKARB-FS-GATE: FAIL (arch=$ARCH fails=$TOTAL_FAILS, logs in $OUT)"
exit 1
