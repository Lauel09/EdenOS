/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The CAM shim of umass.c and the disks behind it. One thread per host
 * sends all commands, one at a time: it probes the logical units, then serves
 * their queued requests until the SIM is deregistered. A changed medium is a
 * new disk.
 */
#include "eden_usb_global.h"

#include <cam/cam_sim.h>

#include "eden_usb_hw.h"
#include "eden_usb_scsi.h"

#define	DISK_LUNS	16
#define	DISK_CHUNK	(64 * 1024)
#define	DISK_TRIES	4
#define	PROBE_MS	5000
#define	IO_MS		30000
#define	SYNC_MS		60000
/* 18 bytes hold the fixed format's additional sense code. */
#define	SENSE_LENGTH	18
#define	MODE_SENSE_6_CDB 0x1a
#define	ASC_MEDIUM_CHANGED 0x28
#define	ASC_NO_MEDIUM	0x3a

struct eden_usb_hw *eden_usb_hw_of(device_t);	/* eden_usb_bus.c */

enum { CMD_OK, CMD_NODEV, CMD_RETRY, CMD_SENSE, CMD_FAILED };

struct request {
	struct request *next;
	struct eden_usb_disk *disk;
	int	write, sync;
	uint64_t lba, count;
	eden_usb_disk_copy_fn *copy;
	eden_usb_disk_done_fn *done;
	void   *ctx;
};

struct host {
	struct host *next;
	struct cam_sim *sim;
	void   *lock;
	/* All below are protected by "lock". */
	struct request *head, **tail;
	int	dead;		/* also written only with the SIM's mutex held */
	int	in_action;
	int	ccb_done;
	int	refs;		/* the thread and every disk */
	/* Set before the thread starts. */
	struct eden_usb_disk_info info;
	/* Owned by the thread. */
	union ccb *ccb;
	uint8_t	*buf;
	int	max_lun;
	int	asc;		/* of the last failed command */
	/* The disk whose request runs; "changed" once its medium left. */
	struct eden_usb_disk *busy;
	int	changed;
	int	waiting[DISK_LUNS];	/* units without a medium */
	struct eden_usb_disk *disks[DISK_LUNS];
	void   *nubs[DISK_LUNS];
};

struct eden_usb_disk {
	struct host *host;
	struct eden_usb_disk_info info;
	int	refs;
	int	gone;		/* under the host's lock */
};

static struct host *hosts;
static int next_path;

/* Sense data. */

int
scsi_get_sense_key(const struct scsi_sense_data *sense, int len,
    int show_errors)
{
	const uint8_t *b = (const uint8_t *)sense;

	(void)show_errors;
	if (len < 1)
		return (-1);
	switch (b[0] & 0x7f) {
	case 0x70:
	case 0x71:
		return (len < 3 ? -1 : b[2] & 0x0f);
	case 0x72:
	case 0x73:
		return (len < 2 ? -1 : b[1] & 0x0f);
	default:
		return (-1);
	}
}

void
scsi_set_sense_data(struct scsi_sense_data *sense, int format,
    int current_error, int sense_key, int asc, int ascq, int extra)
{
	uint8_t *b = (uint8_t *)sense;

	(void)format;
	(void)extra;
	memset(b, 0, SENSE_LENGTH);
	b[0] = current_error ? 0x70 : 0x71;
	b[2] = sense_key;
	b[7] = SENSE_LENGTH - 8;
	b[12] = asc;
	b[13] = ascq;
}

/* The SIM. */

struct cam_devq *
cam_simq_alloc(int openings)
{
	(void)openings;
	return (eden_os_alloc(sizeof(struct cam_devq)));
}

void
cam_simq_free(struct cam_devq *devq)
{
	eden_os_free(devq);
}

struct cam_sim *
cam_sim_alloc(sim_action_func *action, sim_poll_func *poll, const char *name,
    void *softc, int unit, struct mtx *mtx, int openings, int tagged,
    struct cam_devq *devq)
{
	struct cam_sim *sim;

	(void)poll;
	(void)openings;
	(void)tagged;
	sim = eden_os_alloc(sizeof(*sim));
	if (sim == NULL)
		return (NULL);
	sim->action = action;
	sim->softc = softc;
	sim->mtx = mtx;
	sim->name = name;
	sim->unit = unit;
	sim->refcount = 1;
	cam_simq_free(devq);
	return (sim);
}

static void
sim_release(struct cam_sim *sim)
{
	if (__atomic_sub_fetch(&sim->refcount, 1, __ATOMIC_ACQ_REL) == 0)
		eden_os_free(sim);
}

void
cam_sim_free(struct cam_sim *sim, int free_devq)
{
	(void)free_devq;
	sim_release(sim);
}

static void
host_release(struct host *h)
{
	int refs;

	eden_os_lock(h->lock);
	refs = --h->refs;
	eden_os_unlock(h->lock);
	if (refs != 0)
		return;
	sim_release(h->sim);
	eden_os_lock_free(h->lock);
	eden_os_free(h);
}

void
xpt_done(union ccb *ccb)
{
	struct host *h = ccb->ccb_h.done_arg;

	if (h == NULL)
		return;
	eden_os_lock(h->lock);
	h->ccb_done = 1;
	eden_os_wakeup(h->lock, &h->ccb_done, 0);
	eden_os_unlock(h->lock);
}

/* Commands; only the host's thread sends them. */

static int
host_dead(struct host *h)
{
	int dead;

	eden_os_lock(h->lock);
	dead = h->dead;
	eden_os_unlock(h->lock);
	return (dead);
}

/* Runs h->ccb to completion. Returns -1 once the SIM is gone. */
static int
host_action(struct host *h)
{
	int skipped = 0;

	eden_os_lock(h->lock);
	if (h->dead) {
		eden_os_unlock(h->lock);
		return (-1);
	}
	h->in_action = 1;
	h->ccb_done = 0;
	eden_os_unlock(h->lock);

	mtx_lock(h->sim->mtx);
	if (host_dead(h))
		skipped = 1;
	else
		h->sim->action(h->sim, h->ccb);
	mtx_unlock(h->sim->mtx);

	eden_os_lock(h->lock);
	h->in_action = 0;
	eden_os_wakeup(h->lock, &h->in_action, 0);
	/* A command the SIM took is completed, or cancelled by umass.c. */
	while (!skipped && !h->ccb_done)
		(void)eden_os_sleep(h->lock, &h->ccb_done, 0);
	eden_os_unlock(h->lock);
	return (skipped ? -1 : 0);
}

/* One SCSI command. "resid" and "key" may be NULL. */
static int
scsi_once(struct host *h, int lun, const uint8_t *cdb, int cdb_len, int dir,
    void *data, uint32_t len, uint32_t timeout, uint32_t *resid, int *key)
{
	union ccb *ccb = h->ccb;
	uint32_t status;

	memset(ccb, 0, sizeof(*ccb));
	ccb->ccb_h.func_code = XPT_SCSI_IO;
	ccb->ccb_h.flags = dir;
	ccb->ccb_h.timeout = timeout;
	ccb->ccb_h.target_lun = lun;
	ccb->ccb_h.path = h->sim->path;
	ccb->ccb_h.done_arg = h;
	memcpy(ccb->csio.cdb_io.cdb_bytes, cdb, cdb_len);
	ccb->csio.cdb_len = cdb_len;
	ccb->csio.data_ptr = data;
	ccb->csio.dxfer_len = len;
	ccb->csio.sense_len = SENSE_LENGTH;
	if (host_action(h) != 0)
		return (CMD_NODEV);
	if (resid != NULL)
		*resid = ccb->csio.resid;
	status = ccb->ccb_h.status;
	switch (status & CAM_STATUS_MASK) {
	case CAM_REQ_CMP:
		return (CMD_OK);
	case CAM_SEL_TIMEOUT:
		return (CMD_NODEV);
	case CAM_SCSI_STATUS_ERROR: {
		const uint8_t *sense = (const uint8_t *)&ccb->csio.sense_data;

		/* Fixed or descriptor format; the CCB was zeroed. */
		h->asc = (sense[0] & 0x7f) >= 0x72 ? sense[2] : sense[12];
		if (key != NULL)
			*key = scsi_get_sense_key(&ccb->csio.sense_data,
			    SENSE_LENGTH - ccb->csio.sense_resid, 0);
		return (CMD_SENSE);
	}
	case CAM_REQ_CMP_ERR:
	case CAM_SCSI_BUSY:
	case CAM_AUTOSENSE_FAIL:
		return (CMD_RETRY);
	default:
		return (CMD_FAILED);
	}
}

static int
medium_left(struct host *h, int key)
{
	return ((key == SSD_KEY_NOT_READY && h->asc == ASC_NO_MEDIUM) ||
	    (key == SSD_KEY_UNIT_ATTENTION && h->asc == ASC_MEDIUM_CHANGED));
}

/*
 * A command with retries. A short transfer is a failure when "exact" is set.
 * Returns an EDEN_DISK_ code.
 */
static int
scsi_command(struct host *h, int lun, const uint8_t *cdb, int cdb_len, int dir,
    void *data, uint32_t len, uint32_t timeout, int exact, int *keyp)
{
	uint32_t resid;
	int key = -1, result, try;

	for (try = 0; try < DISK_TRIES; try++) {
		if (try != 0)
			eden_os_sleep_ms(100);
		resid = 0;
		key = -1;
		result = scsi_once(h, lun, cdb, cdb_len, dir, data, len,
		    timeout, &resid, &key);
		if (keyp != NULL)
			*keyp = key;
		if (result == CMD_OK) {
			if (!exact || resid == 0)
				return (EDEN_DISK_OK);
			continue;
		}
		if (result == CMD_NODEV)
			return (EDEN_DISK_NODEV);
		if (result == CMD_SENSE) {
			/* Never carry a request over to another medium. */
			if (h->busy != NULL && h->busy->info.removable &&
			    medium_left(h, key)) {
				h->changed = 1;
				return (EDEN_DISK_NODEV);
			}
			if (key == SSD_KEY_DATA_PROTECT)
				return (EDEN_DISK_WRITE_PROTECTED);
			if (key == SSD_KEY_ILLEGAL_REQUEST)
				break;
			continue;
		}
		if (result == CMD_FAILED)
			break;
	}
	return (host_dead(h) ? EDEN_DISK_NODEV : EDEN_DISK_IOERR);
}

/* Probing. */

static void
copy_id(char *dst, const uint8_t *src, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++)
		dst[i] = src[i] >= 0x20 && src[i] < 0x7f ? src[i] : ' ';
	while (i > 0 && dst[i - 1] == ' ')
		i--;
	dst[i] = '\0';
}

static uint64_t
be64(const uint8_t *b)
{
	return ((uint64_t)scsi_4btoul(b) << 32 | scsi_4btoul(b + 4));
}

/* Fills the size; fails when there is no usable medium. */
static int
probe_capacity(struct host *h, int lun, struct eden_usb_disk_info *info)
{
	uint8_t cdb[16] = { READ_CAPACITY };
	uint32_t block_size;
	uint64_t last;

	memset(h->buf, 0, 32);
	if (scsi_command(h, lun, cdb, 10, CAM_DIR_IN, h->buf, 8, PROBE_MS, 1,
	    NULL) != EDEN_DISK_OK)
		return (0);
	last = scsi_4btoul(h->buf);
	block_size = scsi_4btoul(h->buf + 4);
	if (last == 0xffffffffU) {
		memset(cdb, 0, sizeof(cdb));
		cdb[0] = SERVICE_ACTION_IN_16;
		cdb[1] = 0x10;		/* READ CAPACITY(16) */
		cdb[13] = 32;
		if (scsi_command(h, lun, cdb, 16, CAM_DIR_IN, h->buf, 32,
		    PROBE_MS, 0, NULL) != EDEN_DISK_OK)
			return (0);
		last = be64(h->buf);
		block_size = scsi_4btoul(h->buf + 8);
	}
	if (block_size < 512 || block_size > 4096 ||
	    (block_size & (block_size - 1)) != 0 || last == 0 ||
	    last >= UINT64_MAX / 4096)
		return (0);
	info->blocks = last + 1;
	info->block_size = block_size;
	return (1);
}

/*
 * Returns 1 with a new disk, 0 when the unit has no medium yet, -1 when it is
 * not a disk.
 */
static int
probe_lun(struct host *h, int lun, int tries)
{
	struct eden_usb_disk_info info = h->info;
	struct eden_usb_disk *disk;
	uint8_t cdb[10] = { INQUIRY, 0, 0, 0, SHORT_INQUIRY_LENGTH };
	int key, result, type;

	memset(h->buf, 0, SHORT_INQUIRY_LENGTH);
	if (scsi_command(h, lun, cdb, 6, CAM_DIR_IN, h->buf,
	    SHORT_INQUIRY_LENGTH, PROBE_MS, 0, NULL) != EDEN_DISK_OK)
		return (-1);
	type = h->buf[0] & 0x1f;
	/* Direct access, CD-ROM, optical memory, reduced block commands. */
	if ((h->buf[0] >> 5) != 0 ||
	    (type != 0 && type != 5 && type != 7 && type != 14))
		return (-1);
	info.lun = lun;
	info.removable = (h->buf[1] & 0x80) != 0;
	info.write_protected = type == 5;
	copy_id(info.vendor, h->buf + 8, 8);
	copy_id(info.product, h->buf + 16, 16);
	copy_id(info.revision, h->buf + 32, 4);

	/* Wait for the unit to spin up, clearing unit attentions. */
	memset(cdb, 0, sizeof(cdb));
	cdb[0] = TEST_UNIT_READY;
	while (tries-- > 0) {
		key = -1;
		result = scsi_once(h, lun, cdb, 6, CAM_DIR_NONE, NULL, 0,
		    PROBE_MS, NULL, &key);
		if (result == CMD_OK)
			break;
		if (result == CMD_NODEV)
			return (-1);
		/* An empty slot: do not wait for it. */
		if (result == CMD_SENSE && key == SSD_KEY_NOT_READY &&
		    h->asc == ASC_NO_MEDIUM)
			return (0);
		if (tries > 0)
			eden_os_sleep_ms(100);
	}
	if (!probe_capacity(h, lun, &info))
		return (0);

	/* MODE SENSE(10): the write protect bit of the header. */
	memset(cdb, 0, sizeof(cdb));
	cdb[0] = MODE_SENSE_10;
	cdb[2] = 0x3f;
	cdb[8] = 8;
	memset(h->buf, 0, 8);
	if (scsi_once(h, lun, cdb, 10, CAM_DIR_IN, h->buf, 8, PROBE_MS, NULL,
	    NULL) == CMD_OK) {
		if ((h->buf[3] & 0x80) != 0)
			info.write_protected = 1;
	} else {
		/* Many sticks only have the 6 byte form. */
		memset(cdb, 0, sizeof(cdb));
		cdb[0] = MODE_SENSE_6_CDB;
		cdb[2] = 0x3f;
		cdb[4] = 4;
		memset(h->buf, 0, 4);
		if (scsi_once(h, lun, cdb, 6, CAM_DIR_IN, h->buf, 4, PROBE_MS,
		    NULL, NULL) == CMD_OK && (h->buf[2] & 0x80) != 0)
			info.write_protected = 1;
	}

	disk = eden_os_alloc(sizeof(*disk));
	if (disk == NULL)
		return (-1);
	disk->host = h;
	disk->info = info;
	disk->refs = 1;			/* the thread's */
	eden_os_lock(h->lock);
	h->refs++;
	eden_os_unlock(h->lock);
	h->disks[lun] = disk;
	h->nubs[lun] = eden_usb_disk_added(disk, &disk->info);
	return (1);
}

/* Requests. */

static int
disk_transfer(struct host *h, struct request *r, uint64_t *bytes)
{
	uint32_t bs = r->disk->info.block_size, blocks, len;
	uint64_t lba = r->lba, left = r->count, offset = 0;
	uint8_t cdb[16];
	int cdb_len, error, i;

	while (left != 0) {
		blocks = left < DISK_CHUNK / bs ? (uint32_t)left :
		    DISK_CHUNK / bs;
		len = blocks * bs;
		memset(cdb, 0, sizeof(cdb));
		if (lba + blocks <= 0x100000000ULL) {
			cdb[0] = r->write ? WRITE_10 : READ_10;
			scsi_ulto4b((uint32_t)lba, &cdb[2]);
			cdb[7] = blocks >> 8;
			cdb[8] = blocks;
			cdb_len = 10;
		} else {
			cdb[0] = r->write ? WRITE_16 : READ_16;
			for (i = 0; i < 8; i++)
				cdb[2 + i] = lba >> (56 - 8 * i);
			scsi_ulto4b(blocks, &cdb[10]);
			cdb_len = 16;
		}
		if (r->write && r->copy(r->ctx, offset, h->buf, len, 1) != 0)
			return (EDEN_DISK_IOERR);
		error = scsi_command(h, r->disk->info.lun, cdb, cdb_len,
		    r->write ? CAM_DIR_OUT : CAM_DIR_IN, h->buf, len, IO_MS, 1,
		    NULL);
		if (error != EDEN_DISK_OK)
			return (error);
		if (!r->write && r->copy(r->ctx, offset, h->buf, len, 0) != 0)
			return (EDEN_DISK_IOERR);
		lba += blocks;
		left -= blocks;
		offset += len;
		*bytes = offset;
	}
	return (EDEN_DISK_OK);
}

static int
disk_synchronize(struct host *h, struct eden_usb_disk *disk)
{
	uint8_t cdb[10] = { SYNCHRONIZE_CACHE };
	int error, key = -1;

	error = scsi_command(h, disk->info.lun, cdb, 10, CAM_DIR_NONE, NULL, 0,
	    SYNC_MS, 0, &key);
	/* A device without a cache may refuse the command. */
	if (error == EDEN_DISK_IOERR && key == SSD_KEY_ILLEGAL_REQUEST)
		return (EDEN_DISK_OK);
	return (error);
}

static struct request *
host_dequeue(struct host *h)
{
	struct request *r = h->head;

	if (r != NULL) {
		h->head = r->next;
		if (h->head == NULL)
			h->tail = &h->head;
	}
	return (r);
}

/* Takes the unit's disk away and looks for a new medium. */
static void
disk_drop(struct host *h, int lun)
{
	struct eden_usb_disk *disk = h->disks[lun];

	eden_os_lock(h->lock);
	disk->gone = 1;
	eden_os_unlock(h->lock);
	if (h->nubs[lun] != NULL)
		eden_usb_disk_removed(h->nubs[lun]);
	h->nubs[lun] = NULL;
	h->disks[lun] = NULL;
	eden_usb_disk_release(disk);
	h->waiting[lun] = 1;
}

static void
request_run(struct host *h, struct request *r)
{
	uint64_t bytes = 0;
	int error, gone, lun = r->disk->info.lun;

	eden_os_lock(h->lock);
	gone = r->disk->gone;
	eden_os_unlock(h->lock);
	h->busy = r->disk;
	h->changed = 0;
	if (gone)
		error = EDEN_DISK_NODEV;
	else if (r->sync)
		error = disk_synchronize(h, r->disk);
	else
		error = disk_transfer(h, r, &bytes);
	h->busy = NULL;
	if (h->changed)
		disk_drop(h, lun);
	/* The disk may go with the request's nub. */
	r->done(r->ctx, error, bytes);
	eden_os_free(r);
}

/*
 * Looks at empty units and asks removable disks whether their medium stayed.
 */
static void
host_poll(struct host *h)
{
	uint8_t cdb[6] = { TEST_UNIT_READY };
	int key, lun;

	for (lun = 0; lun < DISK_LUNS; lun++) {
		if (h->waiting[lun]) {
			if (probe_lun(h, lun, 1) != 0)
				h->waiting[lun] = 0;
		} else if (h->disks[lun] != NULL &&
		    h->disks[lun]->info.removable) {
			key = -1;
			if (scsi_once(h, lun, cdb, 6, CAM_DIR_NONE, NULL, 0,
			    PROBE_MS, NULL, &key) == CMD_SENSE &&
			    medium_left(h, key))
				disk_drop(h, lun);
		}
	}
}

/* Whether the host has something to look for when idle. */
static int
host_polls(struct host *h)
{
	int lun;

	for (lun = 0; lun < DISK_LUNS; lun++)
		if (h->waiting[lun] || (h->disks[lun] != NULL &&
		    h->disks[lun]->info.removable))
			return (1);
	return (0);
}

static void
host_thread(void *arg)
{
	struct host *h = arg;
	struct request *r;
	int lun;

	h->ccb = eden_os_alloc(sizeof(*h->ccb));
	h->buf = eden_os_alloc(DISK_CHUNK);
	if (h->ccb != NULL && h->buf != NULL) {
		memset(h->ccb, 0, sizeof(*h->ccb));
		h->ccb->ccb_h.func_code = XPT_PATH_INQ;
		h->ccb->ccb_h.done_arg = h;
		if (host_action(h) == 0)
			h->max_lun = h->ccb->cpi.max_lun;
		for (lun = 0; lun <= h->max_lun && lun < DISK_LUNS; lun++)
			h->waiting[lun] = probe_lun(h, lun, 50) == 0;
	}

	eden_os_lock(h->lock);
	while (!h->dead) {
		r = host_dequeue(h);
		if (r != NULL) {
			eden_os_unlock(h->lock);
			request_run(h, r);
			eden_os_lock(h->lock);
			continue;
		}
		if (eden_os_sleep(h->lock, &h->head, host_polls(h) ? 1000 : 0) &&
		    !h->dead) {
			eden_os_unlock(h->lock);
			host_poll(h);
			eden_os_lock(h->lock);
		}
	}
	while ((r = host_dequeue(h)) != NULL) {
		eden_os_unlock(h->lock);
		r->done(r->ctx, EDEN_DISK_NODEV, 0);
		eden_os_free(r);
		eden_os_lock(h->lock);
	}
	eden_os_unlock(h->lock);

	for (lun = 0; lun < DISK_LUNS; lun++) {
		if (h->nubs[lun] != NULL)
			eden_usb_disk_removed(h->nubs[lun]);
		if (h->disks[lun] != NULL)
			eden_usb_disk_release(h->disks[lun]);
	}
	eden_os_free(h->buf);
	eden_os_free(h->ccb);
	host_release(h);
	eden_os_thread_exit();
}

/* The SIM's registration; called by umass.c with the SIM's mutex held. */

static void
host_identify(struct host *h, device_t dev)
{
	struct usb_attach_arg *uaa;
	struct usb_device *udev;

	if (dev == NULL)		/* host tests */
		return;
	uaa = device_get_ivars(dev);
	udev = uaa->device;
	h->info.controller = eden_usb_hw_of(udev->bus->parent)->ctx;
	h->info.vendor_id = uaa->info.idVendor;
	h->info.product_id = uaa->info.idProduct;
	h->info.location_id =
	    (uint32_t)device_get_unit(udev->bus->bdev) << 24 |
	    (uint32_t)udev->device_index << 8 | uaa->info.bIfaceNum;
}

int
xpt_bus_register(struct cam_sim *sim, void *dev, int bus)
{
	struct host *h;

	(void)bus;
	h = eden_os_alloc(sizeof(*h));
	if (h == NULL)
		return (-1);
	h->lock = eden_os_lock_alloc();
	if (h->lock == NULL) {
		eden_os_free(h);
		return (-1);
	}
	h->sim = sim;
	h->tail = &h->head;
	h->refs = 1;
	host_identify(h, dev);
	__atomic_add_fetch(&sim->refcount, 1, __ATOMIC_RELAXED);
	sim->path = __atomic_add_fetch(&next_path, 1, __ATOMIC_RELAXED);
	/* Registration and deregistration run under Giant. */
	h->next = hosts;
	hosts = h;
	if (eden_os_thread_start(host_thread, h) != 0) {
		hosts = h->next;
		host_release(h);
		return (-1);
	}
	return (CAM_SUCCESS);
}

int
xpt_bus_deregister(int path)
{
	struct host **p, *h;

	for (p = &hosts; (h = *p) != NULL; p = &h->next)
		if (h->sim->path == path)
			break;
	if (h == NULL)
		return (0);
	*p = h->next;

	eden_os_lock(h->lock);
	h->dead = 1;
	h->refs++;
	eden_os_wakeup(h->lock, &h->head, 0);
	/* Let the thread out of the SIM's mutex before umass.c destroys it. */
	if (h->in_action) {
		eden_os_unlock(h->lock);
		mtx_unlock(h->sim->mtx);
		eden_os_lock(h->lock);
		while (h->in_action)
			(void)eden_os_sleep(h->lock, &h->in_action, 0);
		eden_os_unlock(h->lock);
		mtx_lock(h->sim->mtx);
	} else
		eden_os_unlock(h->lock);
	host_release(h);
	return (0);
}

void
eden_usb_disk_retain(struct eden_usb_disk *disk)
{
	__atomic_add_fetch(&disk->refs, 1, __ATOMIC_RELAXED);
}

void
eden_usb_disk_release(struct eden_usb_disk *disk)
{
	struct host *h = disk->host;

	if (__atomic_sub_fetch(&disk->refs, 1, __ATOMIC_ACQ_REL) != 0)
		return;
	eden_os_free(disk);
	host_release(h);
}

static int
disk_queue(struct eden_usb_disk *disk, struct request *r)
{
	struct host *h = disk->host;

	eden_os_lock(h->lock);
	if (h->dead) {
		eden_os_unlock(h->lock);
		eden_os_free(r);
		return (EDEN_DISK_NODEV);
	}
	*h->tail = r;
	h->tail = &r->next;
	eden_os_wakeup(h->lock, &h->head, 0);
	eden_os_unlock(h->lock);
	return (EDEN_DISK_OK);
}

int
eden_usb_disk_submit(struct eden_usb_disk *disk, int write, uint64_t lba,
    uint64_t count, eden_usb_disk_copy_fn *copy, eden_usb_disk_done_fn *done,
    void *ctx)
{
	struct request *r;

	if (lba > disk->info.blocks || count > disk->info.blocks - lba)
		return (EDEN_DISK_INVAL);
	if (write && disk->info.write_protected)
		return (EDEN_DISK_WRITE_PROTECTED);
	r = eden_os_alloc(sizeof(*r));
	if (r == NULL)
		return (EDEN_DISK_NOMEM);
	r->disk = disk;
	r->write = write;
	r->lba = lba;
	r->count = count;
	r->copy = copy;
	r->done = done;
	r->ctx = ctx;
	return (disk_queue(disk, r));
}

struct sync_wait {
	struct host *host;
	int	done, error;
};

static void
sync_done(void *ctx, int error, uint64_t bytes)
{
	struct sync_wait *w = ctx;
	struct host *h = w->host;

	(void)bytes;
	eden_os_lock(h->lock);
	w->error = error;
	w->done = 1;
	eden_os_wakeup(h->lock, w, 0);
	eden_os_unlock(h->lock);
}

int
eden_usb_disk_sync(struct eden_usb_disk *disk)
{
	struct sync_wait w = { .host = disk->host };
	struct request *r;
	int error;

	r = eden_os_alloc(sizeof(*r));
	if (r == NULL)
		return (EDEN_DISK_NOMEM);
	r->disk = disk;
	r->sync = 1;
	r->done = sync_done;
	r->ctx = &w;
	error = disk_queue(disk, r);
	if (error != EDEN_DISK_OK)
		return (error);
	eden_os_lock(w.host->lock);
	while (!w.done)
		(void)eden_os_sleep(w.host->lock, &w, 0);
	eden_os_unlock(w.host->lock);
	return (w.error);
}
