/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Shared C/C++ ABI between the FreeBSD NVMe code and the EdenOS IOKit layer.
 */
#ifndef _NVME_OS_API_H
#define _NVME_OS_API_H

#ifdef __cplusplus
extern "C" {
#endif

struct resource {
    int rid;
    int type;
    unsigned long long size;
    volatile unsigned char *base;
    void *dev;
};

struct eden_platform {
    void *owner;
    volatile unsigned char *regs;
    unsigned long long regs_size;
    int (*irq_register)(void *owner, void (*handler)(void *), void *arg,
        void **cookie);
    void (*irq_unregister)(void *owner, void *cookie);
    void (*quiesce)(void *owner);
};


typedef unsigned long long bus_addr_t;
typedef unsigned long long bus_size_t;
struct bus_dma_tag;
typedef struct bus_dma_tag *bus_dma_tag_t;
typedef void *bus_dmamap_t;
typedef struct eden_device *device_t;
typedef struct bus_dma_segment {
    bus_addr_t ds_addr;
    bus_size_t ds_len;
} bus_dma_segment_t;

struct cdev {
    void *si_drv1;
    void *si_drv2;
    unsigned long si_iosize_max;
    int si_flags;
    struct cdev *si_alias;
};
struct bio {
    int bio_cmd;
    long long bio_offset;
    unsigned int bio_bcount;
    void *bio_data;
    int bio_flags;
    int bio_error;
    unsigned int bio_resid;
    struct cdev *bio_dev;
    void *bio_driver1;
    void *bio_driver2;
    struct bio *bio_parent;
    int bio_children;
    int bio_inbed;
    void *bio_ma;
    int bio_ma_offset;
    int bio_ma_n;
};
struct make_dev_args {
    void *mda_devsw;
    int mda_uid;
    int mda_gid;
    int mda_mode;
    int mda_unit;
    void *mda_si_drv1;
};

struct memdesc {
    int type;
    void *ptr;
    unsigned long long len;
    unsigned long long offset;
    void *bio;
    void *iomd;
    unsigned long long iomd_off;
};

struct nvme_eden_cb {
    void (*fn)(void *, int);
    void *arg;
};

struct nvme_eden_pending {
    void *next;
    struct nvme_eden_cb cb;
};

struct nvme_eden_info {
    char serial[21];
    char model[41];
    char firmware[9];
    unsigned long long cap_lo;
    unsigned long long cap_hi;
    unsigned int vs;
    unsigned long long max_xfer_size;
    unsigned int num_io_queues;
    unsigned int admin_timeout;
    unsigned int io_timeout;
    unsigned int enable_aborts;
    int initialized;
    int failed;
    int failed_admin;
    unsigned int reserved;
};

struct nvme_eden_ns_info {
    unsigned int id;
    unsigned long long nsze;
    unsigned long long ncap;
    unsigned int block_size;
    unsigned int flags;
    unsigned int max_xfer;
    int alive;
};

/* task/callout/mutex handles are opaque to the C++ layer through void * */
struct nvme_os_task {
    void (*fn)(void *, int);
    void *arg;
    int pending;
    int queued;
    int running;
    void *next;
    void *owner;
};

struct nvme_os_callout {
    void *impl;
};

struct nvme_os_mtx {
    void *impl;
};

struct sbuf {
    char *s_buf;
    size_t s_size;
    size_t s_len;
    int s_flags;
    int s_error;
};
#define SBUF_FIXEDLEN 0x01
#define SBUF_AUTOEXTEND 0x02
#define SBUF_NOWAIT 0x04

void *nvme_os_malloc(unsigned long size, int flags);
void nvme_os_free(void *ptr);
void nvme_os_set_poll_device(void *dev);

/* Bridge: implemented in nvme_eden_bridge.c (FreeBSD side) */
void *nvme_eden_device_create(void *owner, const char *name, int unit,
    volatile unsigned char *regs, unsigned long long regs_size);
void nvme_eden_device_destroy(void *dev);
int nvme_eden_device_attach(void *dev);
int nvme_eden_device_detach(void *dev);
void nvme_eden_device_shutdown(void *dev);
int nvme_eden_device_poll(void *dev);
int nvme_eden_device_poll_active(void *dev);
int nvme_eden_device_pending(void *dev);
struct eden_platform *nvme_eden_device_platform(void *dev);
void nvme_eden_device_quiesce(void *dev);
void nvme_eden_info_query(void *dev, struct nvme_eden_info *info);
int nvme_eden_ns_count(void *dev);
void *nvme_eden_ns_at(void *dev, int index);
void nvme_eden_ns_info_query(void *ns, struct nvme_eden_ns_info *info);
void nvme_eden_set_timeouts(void *dev, unsigned int admin_s,
    unsigned int io_s, int enable_aborts);
int nvme_eden_ns_submit_rw(void *ns, void *iomd, unsigned long long offset,
    unsigned long long len, int write, unsigned long long lba,
    unsigned int count, struct nvme_eden_cb *cb);
int nvme_eden_ns_submit_flush(void *ns, struct nvme_eden_cb *cb);
int nvme_eden_ns_submit_dsm(void *ns, void *payload, unsigned int count,
    unsigned long long lba, struct nvme_eden_cb *cb);
void nvme_eden_ctrlr_reset(void *dev);
int nvme_eden_ctrlr_is_failed(void *dev);

#ifdef __cplusplus
}
#endif

#endif
