/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The disks behind the CAM shim, on a SIM that emulates a SCSI disk, and
 * behind umass.c on the simulated controller.
 */
#include "eden_usb_global.h"

#include <cam/cam_sim.h>

#include "eden_usb_scsi.h"
#include "sim_xhci.h"

#define BLOCKS 512
#define BS 512

static uint8_t medium[BLOCKS * BS], user[BLOCKS * BS];
static struct mtx sim_mtx;
/* Set by the test, read by the SIM under sim_mtx. */
static int inserted, fail_once, fail_always, hold, attention = 1;
static int changed, huge, mode10_refused;
static union ccb *held;
static int syncs, writes;

static struct eden_usb_disk *disks[2];
static struct eden_usb_disk_info infos[2];
static volatile int added, removed;
static volatile int done_count, done_error;
static volatile uint64_t done_bytes;
static int failures;

static void check(const char *name, int pass) {
    printf("CHECK %s: %s\n", name, pass ? "PASS" : "FAIL");
    failures += !pass;
}

static int wait_for(volatile int *value, int want) {
    int i;

    for (i = 0; i < 1000 && __atomic_load_n(value, __ATOMIC_ACQUIRE) < want; i++)
        eden_os_sleep_ms(10);
    return (__atomic_load_n(value, __ATOMIC_ACQUIRE) == want);
}

void *eden_usb_disk_added(struct eden_usb_disk *disk, const struct eden_usb_disk_info *info) {
    disks[info->lun] = disk;
    infos[info->lun] = *info;
    eden_usb_disk_retain(disk); /* the nub's reference */
    __atomic_add_fetch(&added, 1, __ATOMIC_RELEASE);
    return (disk);
}

/* The nub keeps its reference until the test releases it. */
void eden_usb_disk_removed(void *nub) {
    (void)nub;
    __atomic_add_fetch(&removed, 1, __ATOMIC_RELEASE);
}

static void sense(union ccb *ccb, int key, int asc) {
    scsi_set_sense_data(&ccb->csio.sense_data, 0, 1, key, asc, 0, 0);
    ccb->ccb_h.status = CAM_SCSI_STATUS_ERROR | CAM_AUTOSNS_VALID | CAM_DEV_QFRZN;
}

static void illegal(union ccb *ccb, int key) {
    sense(ccb, key, 0x20);
}

/* A 4096 byte block unit of over 2 TB; "medium" holds its last blocks. */
#define HUGE_BLOCKS ((1ULL << 33) + 16)
#define HUGE_BASE (1ULL << 33)

static void huge_action(union ccb *ccb) {
    const uint8_t *cdb = ccb->csio.cdb_io.cdb_bytes;
    uint8_t *data = ccb->csio.data_ptr;
    uint64_t lba = 0;
    uint32_t len;
    int i;

    switch (cdb[0]) {
    case READ_CAPACITY:
        scsi_ulto4b(0xffffffffU, data);
        scsi_ulto4b(4096, data + 4);
        break;
    case SERVICE_ACTION_IN_16:
        memset(data, 0, 32);
        for (i = 0; i < 8; i++)
            data[i] = (HUGE_BLOCKS - 1) >> (56 - 8 * i);
        scsi_ulto4b(4096, data + 8);
        break;
    case READ_16:
    case WRITE_16:
        for (i = 0; i < 8; i++)
            lba = lba << 8 | cdb[2 + i];
        len = scsi_4btoul(cdb + 10) * 4096;
        if (lba < HUGE_BASE || (lba - HUGE_BASE) * 4096 + len > sizeof(medium) ||
            len != ccb->csio.dxfer_len)
            illegal(ccb, SSD_KEY_ILLEGAL_REQUEST);
        else if (cdb[0] == READ_16)
            memcpy(data, medium + (lba - HUGE_BASE) * 4096, len);
        else
            memcpy(medium + (lba - HUGE_BASE) * 4096, data, len);
        break;
    default:
        illegal(ccb, SSD_KEY_ILLEGAL_REQUEST);
        break;
    }
}

static void action(struct cam_sim *sim, union ccb *ccb) {
    const uint8_t *cdb = ccb->csio.cdb_io.cdb_bytes;
    uint8_t *data = ccb->csio.data_ptr;
    uint32_t lba, len;

    (void)sim;
    if (ccb->ccb_h.func_code == XPT_PATH_INQ) {
        ccb->cpi.max_lun = 1;
        ccb->ccb_h.status = CAM_REQ_CMP;
        xpt_done(ccb);
        return;
    }
    ccb->ccb_h.status = CAM_REQ_CMP;
    if (huge && (cdb[0] == READ_CAPACITY || cdb[0] == SERVICE_ACTION_IN_16 || cdb[0] == READ_16 ||
                 cdb[0] == WRITE_16)) {
        huge_action(ccb);
        xpt_done(ccb);
        return;
    }
    if (changed && ccb->ccb_h.target_lun == 0 &&
        (cdb[0] == TEST_UNIT_READY || cdb[0] == READ_10 || cdb[0] == WRITE_10)) {
        changed = 0;
        sense(ccb, SSD_KEY_UNIT_ATTENTION, 0x28);
        xpt_done(ccb);
        return;
    }
    switch (cdb[0]) {
    case INQUIRY:
        memset(data, 0, 36);
        data[1] = 0x80;
        memcpy(data + 8, "Eden    Test disk       1.0 ", 28);
        break;
    case TEST_UNIT_READY:
        if (ccb->ccb_h.target_lun == 1 && !inserted)
            sense(ccb, SSD_KEY_NOT_READY, 0x3a);
        else if (attention) {
            attention = 0;
            sense(ccb, SSD_KEY_UNIT_ATTENTION, 0x29);
        }
        break;
    case READ_CAPACITY:
        if (ccb->ccb_h.target_lun == 1 && !inserted) {
            illegal(ccb, SSD_KEY_NOT_READY);
            break;
        }
        scsi_ulto4b(BLOCKS - 1, data);
        scsi_ulto4b(BS, data + 4);
        break;
    case MODE_SENSE_10:
        if (mode10_refused) {
            illegal(ccb, SSD_KEY_ILLEGAL_REQUEST);
            break;
        }
        memset(data, 0, 8);
        data[3] = ccb->ccb_h.target_lun == 1 ? 0x80 : 0;
        break;
    case 0x1a: /* MODE SENSE(6) */
        memset(data, 0, 4);
        data[2] = ccb->ccb_h.target_lun == 1 ? 0x80 : 0;
        break;
    case READ_10:
    case WRITE_10:
        lba = scsi_4btoul(cdb + 2);
        len = (cdb[7] << 8 | cdb[8]) * BS;
        if (len != ccb->csio.dxfer_len || lba * BS + len > sizeof(medium)) {
            illegal(ccb, SSD_KEY_ILLEGAL_REQUEST);
            break;
        }
        if (hold) {
            held = ccb;
            return;
        }
        if (fail_once || fail_always) {
            fail_once = 0;
            ccb->ccb_h.status = CAM_REQ_CMP_ERR | CAM_DEV_QFRZN;
            break;
        }
        if (cdb[0] == READ_10)
            memcpy(data, medium + lba * BS, len);
        else {
            memcpy(medium + lba * BS, data, len);
            writes++;
        }
        break;
    case SYNCHRONIZE_CACHE:
        syncs++;
        illegal(ccb, SSD_KEY_ILLEGAL_REQUEST);
        break;
    default:
        illegal(ccb, SSD_KEY_ILLEGAL_REQUEST);
        break;
    }
    xpt_done(ccb);
}

static int copy(void *ctx, uint64_t offset, void *data, size_t length, int to_data) {
    uint8_t *buffer = ctx;

    if (to_data)
        memcpy(data, buffer + offset, length);
    else
        memcpy(buffer + offset, data, length);
    return (0);
}

static void done(void *ctx, int error, uint64_t bytes) {
    (void)ctx;
    done_error = error;
    done_bytes = bytes;
    __atomic_add_fetch(&done_count, 1, __ATOMIC_RELEASE);
}

/* Submits and waits. */
static int io(int lun, int write, uint64_t lba, uint64_t count) {
    int before = done_count, error;

    error = eden_usb_disk_submit(disks[lun], write, lba, count, copy, done, user);
    if (error != EDEN_DISK_OK)
        return (error);
    return (wait_for(&done_count, before + 1) ? done_error : -1);
}

static struct cam_sim *attach(void) {
    struct cam_sim *sim;

    sim = cam_sim_alloc(action, NULL, "test-sim", NULL, 0, &sim_mtx, 1, 0, cam_simq_alloc(1));
    mtx_lock(&sim_mtx);
    if (sim != NULL && xpt_bus_register(sim, NULL, 0) != CAM_SUCCESS)
        sim = NULL;
    mtx_unlock(&sim_mtx);
    return (sim);
}

/* As umass_detach(): cancel, then deregister, under the SIM's mutex. */
static void detach(struct cam_sim *sim) {
    mtx_lock(&sim_mtx);
    if (held != NULL) {
        held->ccb_h.status = CAM_SEL_TIMEOUT;
        xpt_done(held);
        held = NULL;
    }
    xpt_bus_deregister(cam_sim_path(sim));
    cam_sim_free(sim, 1);
    mtx_unlock(&sim_mtx);
}

int scsi_tests(void) {
    struct eden_usb_disk *old;
    struct cam_sim *sim;
    uint32_t i;
    int before;

    failures = 0;
    mtx_init(&sim_mtx, "test", NULL, MTX_DEF);
    sim = attach();
    check("disk_attach", sim != NULL && wait_for(&added, 1));
    if (failures != 0)
        return (failures);
    check("disk_info", infos[0].blocks == BLOCKS && infos[0].block_size == BS &&
                           infos[0].removable && !infos[0].write_protected &&
                           strcmp(infos[0].vendor, "Eden") == 0 &&
                           strcmp(infos[0].product, "Test disk") == 0);

    for (i = 0; i < sizeof(user); i++)
        user[i] = i * 7 + i / BS;
    check("disk_write", io(0, 1, 1, 300) == EDEN_DISK_OK && done_bytes == 300 * BS &&
                            memcmp(medium + BS, user, 300 * BS) == 0 && writes == 3);
    memset(user, 0, sizeof(user));
    check("disk_read",
          io(0, 0, 1, 300) == EDEN_DISK_OK && memcmp(medium + BS, user, 300 * BS) == 0);
    check("disk_range",
          io(0, 0, BLOCKS - 1, 2) == EDEN_DISK_INVAL && io(0, 0, UINT64_MAX, 1) == EDEN_DISK_INVAL);
    mtx_lock(&sim_mtx);
    fail_once = 1;
    mtx_unlock(&sim_mtx);
    check("disk_retry", io(0, 0, 0, 1) == EDEN_DISK_OK);
    mtx_lock(&sim_mtx);
    fail_always = 1;
    mtx_unlock(&sim_mtx);
    check("disk_error", io(0, 0, 0, 1) == EDEN_DISK_IOERR && done_bytes == 0);
    mtx_lock(&sim_mtx);
    fail_always = 0;
    mtx_unlock(&sim_mtx);
    check("disk_sync_unsupported", eden_usb_disk_sync(disks[0]) == EDEN_DISK_OK && syncs == 1);

    mtx_lock(&sim_mtx);
    inserted = 1;
    mtx_unlock(&sim_mtx);
    check("disk_media_inserted", wait_for(&added, 2) && infos[1].write_protected);
    check("disk_write_protected", disks[1] != NULL && io(1, 1, 0, 1) == EDEN_DISK_WRITE_PROTECTED);

    /* The card leaves its slot and another goes in. */
    mtx_lock(&sim_mtx);
    inserted = 0;
    mtx_unlock(&sim_mtx);
    check("disk_media_removed", wait_for(&removed, 1) && io(1, 0, 0, 1) == EDEN_DISK_NODEV);
    eden_usb_disk_release(disks[1]);
    mtx_lock(&sim_mtx);
    inserted = 1;
    mode10_refused = 1;
    mtx_unlock(&sim_mtx);
    check("disk_media_reinserted", wait_for(&added, 3) && infos[1].write_protected);
    mtx_lock(&sim_mtx);
    mode10_refused = 0;
    changed = 1;
    i = writes;
    mtx_unlock(&sim_mtx);
    old = disks[0];
    before = io(0, 1, 0, 1);
    check("disk_media_changed", before == EDEN_DISK_NODEV && writes == (int)i &&
                                    wait_for(&removed, 2) && wait_for(&added, 4));
    eden_usb_disk_release(old); /* the old disk's nub */

    /* Unplug with one request in the SIM and one queued. */
    mtx_lock(&sim_mtx);
    hold = 1;
    mtx_unlock(&sim_mtx);
    before = done_count;
    check("disk_submit",
          eden_usb_disk_submit(disks[0], 0, 0, 1, copy, done, user) == EDEN_DISK_OK &&
              eden_usb_disk_submit(disks[0], 0, 1, 1, copy, done, user) == EDEN_DISK_OK);
    for (i = 0; i < 1000; i++) {
        mtx_lock(&sim_mtx);
        if (held != NULL)
            i = 1000;
        mtx_unlock(&sim_mtx);
        eden_os_sleep_ms(1);
    }
    detach(sim);
    check("disk_unplug", wait_for(&done_count, before + 2) && done_error == EDEN_DISK_NODEV &&
                             wait_for(&removed, 4));
    check("disk_after_unplug",
          io(0, 0, 0, 1) == EDEN_DISK_NODEV && eden_usb_disk_sync(disks[0]) == EDEN_DISK_NODEV);
    eden_usb_disk_release(disks[0]);
    eden_usb_disk_release(disks[1]);

    /* Unplug while the host's thread waits for the SIM's mutex. */
    hold = 0;
    added = removed = 0;
    sim = attach();
    check("disk_reattach", sim != NULL && wait_for(&added, 2));
    before = done_count;
    mtx_lock(&sim_mtx);
    check("disk_submit_busy",
          eden_usb_disk_submit(disks[0], 0, 0, 1, copy, done, user) == EDEN_DISK_OK);
    eden_os_sleep_ms(50);
    mtx_unlock(&sim_mtx);
    detach(sim);
    mtx_lock(&sim_mtx);
    mtx_unlock(&sim_mtx);
    check("disk_unplug_busy", wait_for(&done_count, before + 1) && wait_for(&removed, 2));
    eden_usb_disk_release(disks[0]);
    eden_usb_disk_release(disks[1]);

    huge = 1;
    added = removed = 0;
    sim = attach();
    check("disk_large_attach", sim != NULL && wait_for(&added, 2) &&
                                   infos[0].blocks == HUGE_BLOCKS && infos[0].block_size == 4096);
    for (i = 0; i < 2 * 4096; i++)
        user[i] = i * 11 + i / 4096;
    check("disk_large_write", io(0, 1, HUGE_BASE + 3, 2) == EDEN_DISK_OK && done_bytes == 8192 &&
                                  memcmp(medium + 3 * 4096, user, 8192) == 0);
    memset(user, 0, 8192);
    check("disk_large_read",
          io(0, 0, HUGE_BASE + 3, 2) == EDEN_DISK_OK && memcmp(medium + 3 * 4096, user, 8192) == 0);
    detach(sim);
    check("disk_large_unplug", wait_for(&removed, 2));
    eden_usb_disk_release(disks[0]);
    eden_usb_disk_release(disks[1]);
    huge = 0;
    mtx_destroy(&sim_mtx);
    return (failures);
}

/* umass.c on a bulk-only disk; the caller attached the controller and "pull"s it. */
int disk_on_stack(void (*pull)(void)) {
    uint8_t *disk = sim_xhci_medium();
    int stalls = 0, clears = 0, before, i;
    uint32_t n;

    failures = 0;
    added = removed = 0;
    check("usb_disk_attach",
          wait_for(&added, 1) && infos[0].blocks == SIM_DISK_BLOCKS && infos[0].block_size == 512 &&
              strcmp(infos[0].product, "Sim disk") == 0 && !infos[0].write_protected);
    if (failures != 0)
        return (failures);
    for (n = 0; n < sizeof(user); n++)
        user[n] = n * 5 + n / 512;
    check("usb_disk_write",
          io(0, 1, 3, 200) == EDEN_DISK_OK && memcmp(disk + 3 * 512, user, 200 * 512) == 0);
    memset(user, 0, sizeof(user));
    check("usb_disk_read",
          io(0, 0, 3, 200) == EDEN_DISK_OK && memcmp(disk + 3 * 512, user, 200 * 512) == 0);
    check("usb_disk_sync", eden_usb_disk_sync(disks[0]) == EDEN_DISK_OK);

    sim_xhci_disk_counts(&before, &i);
    sim_xhci_disk_fault(SIM_DISK_STALL);
    memset(user, 0, sizeof(user));
    i = io(0, 0, 0, 64);
    sim_xhci_disk_counts(&stalls, &clears);
    check("usb_disk_stall", i == EDEN_DISK_OK && stalls == before + 1 && clears >= 1 &&
                                memcmp(disk, user, 64 * 512) == 0);
    sim_xhci_disk_fault(SIM_DISK_SHORT);
    memset(user, 0, sizeof(user));
    check("usb_disk_short_read", io(0, 0, 8, 64) == EDEN_DISK_OK && done_bytes == 64 * 512 &&
                                     memcmp(disk + 8 * 512, user, 64 * 512) == 0);

    sim_xhci_disk_fault(SIM_DISK_HANG);
    before = done_count;
    check("usb_disk_submit",
          eden_usb_disk_submit(disks[0], 0, 0, 8, copy, done, user) == EDEN_DISK_OK &&
              eden_usb_disk_submit(disks[0], 1, 0, 8, copy, done, user) == EDEN_DISK_OK);
    for (i = 0; i < 1000 && !sim_xhci_disk_hung(); i++)
        eden_os_sleep_ms(10);
    pull();
    check("usb_disk_pulled", i < 1000 && wait_for(&done_count, before + 2) &&
                                 done_error == EDEN_DISK_NODEV && wait_for(&removed, 1));
    check("usb_disk_gone", io(0, 0, 0, 1) == EDEN_DISK_NODEV);
    eden_usb_disk_release(disks[0]);
    return (failures);
}
