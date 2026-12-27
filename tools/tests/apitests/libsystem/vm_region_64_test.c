/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * vm_region_64_test.c
 * Found by ticket APP-VSCODIUM-4.
 * Differential parity probe for LIBSYSTEM-VM-REGION:
 *   - Exercises vm_region_64() (exact call pattern from Electron/Chromium
 *     allocator_interception_apple.mm:92) against mach_vm_region() and
 *     vm_region_recurse_64() across flavors, protections, and error paths.
 *   - Must pass identically on macOS host and EdenOS arm64 HVF guest.
 */

#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_map.h>
#include <malloc/malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

int main(void) {
    size_t page_sz = (size_t)getpagesize();
    size_t map_sz = page_sz * 2;
    void *rw_mem = mmap(NULL, map_sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    check("mmap_rw_ok", rw_mem != MAP_FAILED);
    if (rw_mem == MAP_FAILED) {
        printf("CHECKS=%d\nFAILS=%d\nLIBSYSTEM-VM-REGION-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }
    /* Fault in first page so it has a real mapping */
    memset(rw_mem, 0x5A, page_sz);

    /* 1. vm_region_64(VM_REGION_BASIC_INFO_64) on RW anonymous mapping
     *    (exact call shape of Chromium allocator_interception_apple.mm:92) */
    vm_address_t addr1 = (vm_address_t)rw_mem;
    vm_size_t size1 = 0;
    vm_region_basic_info_data_64_t info1;
    memset(&info1, 0xCC, sizeof(info1));
    mach_msg_type_number_t count1 = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t obj1 = MACH_PORT_NULL;
    kern_return_t kr1 = vm_region_64(mach_task_self(), &addr1, &size1, VM_REGION_BASIC_INFO_64,
                                     (vm_region_info_t)&info1, &count1, &obj1);
    if (kr1 != KERN_SUCCESS) {
        fprintf(stderr, "vm_region_64(RW, BASIC_INFO_64) failed: %s (0x%x)\n",
                mach_error_string(kr1), (unsigned)kr1);
    }
    check("vm_region_64_rw_kr_success", kr1 == KERN_SUCCESS);
    check("vm_region_64_rw_count", count1 == VM_REGION_BASIC_INFO_COUNT_64);
    check("vm_region_64_rw_range", kr1 == KERN_SUCCESS && addr1 <= (vm_address_t)rw_mem &&
                                       (vm_address_t)rw_mem < addr1 + size1 && size1 >= map_sz);
    check("vm_region_64_rw_prot", kr1 == KERN_SUCCESS &&
                                      (info1.protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
                                          (VM_PROT_READ | VM_PROT_WRITE) &&
                                      !(info1.protection & VM_PROT_EXECUTE));
    check("vm_region_64_rw_max_prot",
          kr1 == KERN_SUCCESS && (info1.max_protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
                                     (VM_PROT_READ | VM_PROT_WRITE));
    check("vm_region_64_rw_obj_null", kr1 == KERN_SUCCESS && obj1 == MACH_PORT_NULL);

    /* 2. Byte-for-byte parity between vm_region_64 and mach_vm_region */
    mach_vm_address_t maddr = (mach_vm_address_t)(uintptr_t)rw_mem;
    mach_vm_size_t msize = 0;
    vm_region_basic_info_data_64_t minfo;
    memset(&minfo, 0xCC, sizeof(minfo));
    mach_msg_type_number_t mcount = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t mobj = MACH_PORT_NULL;
    kern_return_t mkr = mach_vm_region(mach_task_self(), &maddr, &msize, VM_REGION_BASIC_INFO_64,
                                       (vm_region_info_t)&minfo, &mcount, &mobj);
    check("mach_vm_region_rw_kr_success", mkr == KERN_SUCCESS);
    check("vm_region_64_matches_mach_vm_region",
          kr1 == KERN_SUCCESS && mkr == KERN_SUCCESS && (mach_vm_address_t)addr1 == maddr &&
              (mach_vm_size_t)size1 == msize && count1 == mcount && obj1 == mobj &&
              memcmp(&info1, &minfo, sizeof(info1)) == 0);

    /* 3. Legacy flavor remap: VM_REGION_BASIC_INFO (10) -> VM_REGION_BASIC_INFO_64 (9) */
    vm_address_t addr_leg = (vm_address_t)rw_mem;
    vm_size_t size_leg = 0;
    vm_region_basic_info_data_64_t info_leg;
    memset(&info_leg, 0xCC, sizeof(info_leg));
    mach_msg_type_number_t count_leg = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t obj_leg = MACH_PORT_NULL;
    kern_return_t kr_leg =
        vm_region_64(mach_task_self(), &addr_leg, &size_leg, VM_REGION_BASIC_INFO,
                     (vm_region_info_t)&info_leg, &count_leg, &obj_leg);
    check("vm_region_64_legacy_flavor_ok", kr_leg == KERN_SUCCESS &&
                                               count_leg == VM_REGION_BASIC_INFO_COUNT_64 &&
                                               addr_leg == addr1 && size_leg == size1 &&
                                               memcmp(&info_leg, &info1, sizeof(info1)) == 0);

    /* 4. Read-only mapping (mprotect to PROT_READ) */
    void *ro_mem = mmap(NULL, page_sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    check("mmap_ro_ok", ro_mem != MAP_FAILED);
    if (ro_mem != MAP_FAILED) {
        memset(ro_mem, 0xA5, page_sz);
        int mp_rc = mprotect(ro_mem, page_sz, PROT_READ);
        check("mprotect_ro_ok", mp_rc == 0);
        vm_address_t addr_ro = (vm_address_t)ro_mem;
        vm_size_t size_ro = 0;
        vm_region_basic_info_data_64_t info_ro;
        memset(&info_ro, 0, sizeof(info_ro));
        mach_msg_type_number_t count_ro = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t obj_ro = MACH_PORT_NULL;
        kern_return_t kr_ro =
            vm_region_64(mach_task_self(), &addr_ro, &size_ro, VM_REGION_BASIC_INFO_64,
                         (vm_region_info_t)&info_ro, &count_ro, &obj_ro);
        check("vm_region_64_ro_kr_success", kr_ro == KERN_SUCCESS);
        check("vm_region_64_ro_prot_read_only", kr_ro == KERN_SUCCESS &&
                                                    (info_ro.protection & VM_PROT_READ) != 0 &&
                                                    (info_ro.protection & VM_PROT_WRITE) == 0);
        munmap(ro_mem, page_sz);
    }

    /* 5. Electron allocator_interception_apple.mm:92 exact target: malloc_default_zone() */
    malloc_zone_t *def_zone = malloc_default_zone();
    check("malloc_default_zone_nonnull", def_zone != NULL);
    if (def_zone != NULL) {
        vm_address_t zaddr = (vm_address_t)def_zone;
        vm_size_t zsize = 0;
        vm_region_basic_info_data_64_t zinfo;
        memset(&zinfo, 0, sizeof(zinfo));
        mach_msg_type_number_t zcount = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t zobj = MACH_PORT_NULL;
        kern_return_t zkr = vm_region_64(mach_task_self(), &zaddr, &zsize, VM_REGION_BASIC_INFO_64,
                                         (vm_region_info_t)&zinfo, &zcount, &zobj);
        if (zkr != KERN_SUCCESS) {
            fprintf(stderr, "vm_region_64(malloc_default_zone) failed: %s (0x%x)\n",
                    mach_error_string(zkr), (unsigned)zkr);
        }
        check("vm_region_64_malloc_zone_kr_success", zkr == KERN_SUCCESS);
        check("vm_region_64_malloc_zone_count", zcount == VM_REGION_BASIC_INFO_COUNT_64);
        check("vm_region_64_malloc_zone_range", zkr == KERN_SUCCESS &&
                                                    zaddr <= (vm_address_t)def_zone &&
                                                    (vm_address_t)def_zone < zaddr + zsize);
        check("vm_region_64_malloc_zone_readable",
              zkr == KERN_SUCCESS && (zinfo.protection & VM_PROT_READ) != 0);
    }

    /* 6. VM_REGION_EXTENDED_INFO (flavor 13) */
    vm_address_t addr_ext = (vm_address_t)rw_mem;
    vm_size_t size_ext = 0;
    vm_region_extended_info_data_t info_ext;
    memset(&info_ext, 0, sizeof(info_ext));
    mach_msg_type_number_t count_ext = VM_REGION_EXTENDED_INFO_COUNT;
    mach_port_t obj_ext = MACH_PORT_NULL;
    kern_return_t kr_ext =
        vm_region_64(mach_task_self(), &addr_ext, &size_ext, VM_REGION_EXTENDED_INFO,
                     (vm_region_info_t)&info_ext, &count_ext, &obj_ext);
    check("vm_region_64_extended_ok", kr_ext == KERN_SUCCESS &&
                                          count_ext == VM_REGION_EXTENDED_INFO_COUNT &&
                                          (info_ext.protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
                                              (VM_PROT_READ | VM_PROT_WRITE));

    /* 7. VM_REGION_TOP_INFO (flavor 12) */
    vm_address_t addr_top = (vm_address_t)rw_mem;
    vm_size_t size_top = 0;
    vm_region_top_info_data_t info_top;
    memset(&info_top, 0, sizeof(info_top));
    mach_msg_type_number_t count_top = VM_REGION_TOP_INFO_COUNT;
    mach_port_t obj_top = MACH_PORT_NULL;
    kern_return_t kr_top = vm_region_64(mach_task_self(), &addr_top, &size_top, VM_REGION_TOP_INFO,
                                        (vm_region_info_t)&info_top, &count_top, &obj_top);
    check("vm_region_64_top_ok", kr_top == KERN_SUCCESS && count_top == VM_REGION_TOP_INFO_COUNT);

    /* 8. vm_region_recurse_64 on RW mapping */
    vm_address_t addr_rec = (vm_address_t)rw_mem;
    vm_size_t size_rec = 0;
    natural_t depth = 0;
    vm_region_submap_info_data_64_t info_rec;
    memset(&info_rec, 0, sizeof(info_rec));
    mach_msg_type_number_t count_rec = VM_REGION_SUBMAP_INFO_COUNT_64;
    kern_return_t kr_rec = vm_region_recurse_64(mach_task_self(), &addr_rec, &size_rec, &depth,
                                                (vm_region_recurse_info_t)&info_rec, &count_rec);
    if (kr_rec != KERN_SUCCESS) {
        fprintf(stderr, "vm_region_recurse_64 failed: %s (0x%x)\n", mach_error_string(kr_rec),
                (unsigned)kr_rec);
    }
    check("vm_region_recurse_64_ok", kr_rec == KERN_SUCCESS && addr_rec <= (vm_address_t)rw_mem &&
                                         (vm_address_t)rw_mem < addr_rec + size_rec &&
                                         (info_rec.protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
                                             (VM_PROT_READ | VM_PROT_WRITE));

    /* 9. Error path: past end of address space -> KERN_INVALID_ADDRESS */
    vm_address_t addr_end = ~(vm_address_t)0 - page_sz;
    vm_size_t size_end = 0;
    vm_region_basic_info_data_64_t info_end;
    memset(&info_end, 0, sizeof(info_end));
    mach_msg_type_number_t count_end = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t obj_end = MACH_PORT_NULL;
    kern_return_t kr_end =
        vm_region_64(mach_task_self(), &addr_end, &size_end, VM_REGION_BASIC_INFO_64,
                     (vm_region_info_t)&info_end, &count_end, &obj_end);
    check("vm_region_64_past_end_invalid_addr", kr_end == KERN_INVALID_ADDRESS);

    /* 10. Error path: short count -> KERN_INVALID_ARGUMENT */
    vm_address_t addr_short = (vm_address_t)rw_mem;
    vm_size_t size_short = 0;
    vm_region_basic_info_data_64_t info_short;
    memset(&info_short, 0, sizeof(info_short));
    mach_msg_type_number_t count_short = 1;
    mach_port_t obj_short = MACH_PORT_NULL;
    kern_return_t kr_short =
        vm_region_64(mach_task_self(), &addr_short, &size_short, VM_REGION_BASIC_INFO_64,
                     (vm_region_info_t)&info_short, &count_short, &obj_short);
    check("vm_region_64_short_count_invalid_arg", kr_short == KERN_INVALID_ARGUMENT);

    munmap(rw_mem, map_sz);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("LIBSYSTEM-VM-REGION-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
