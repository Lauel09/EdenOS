/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * C bridge from the IOKit layer to the FreeBSD NVMe driver objects.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/conf.h>
#include <sys/malloc.h>
#include <sys/proc.h>
#include <sys/sbuf.h>

#include "nvme_private.h"
#include "nvme_os_api.h"
#ifdef NVME_EDEN_TEST_HOOK
#include "nvme_test_hook.h"
#endif

bool nvme_verbose_cmd_dump;
bool nvme_timestamp_enable;
int nvme_use_nvd;

struct eden_device {
    struct eden_platform plat;
    char name[32];
    int unit;
    struct nvme_controller ctrlr;
};

static void
copy_trim(char *dst, size_t dstlen, const uint8_t *src, size_t srclen)
{
    size_t i;

    while (srclen > 0 && (src[0] == ' ' || src[0] == '\0')) {
        src++;
        srclen--;
    }
    while (srclen > 0 &&
        (src[srclen - 1] == ' ' || src[srclen - 1] == '\0'))
        srclen--;
    for (i = 0; i < srclen && i + 1 < dstlen; i++)
        dst[i] = (char)src[i];
    dst[i] = '\0';
}

void *
nvme_eden_device_create(void *owner, const char *name, int unit,
    volatile unsigned char *regs, unsigned long long regs_size)
{
    struct eden_device *dev;

    dev = nvme_os_malloc(sizeof(*dev), M_WAITOK | M_ZERO);
    if (dev == NULL)
        return NULL;
    dev->plat.owner = owner;
    dev->plat.regs = regs;
    dev->plat.regs_size = regs_size;
    dev->unit = unit;
    strlcpy(dev->name, name, sizeof(dev->name));
    return dev;
}

void
nvme_eden_device_destroy(void *vdev)
{
    struct eden_device *dev = vdev;

    if (dev != NULL)
        nvme_os_free(dev);
}

int
nvme_eden_device_attach(void *vdev)
{
    struct eden_device *dev = vdev;
    struct nvme_controller *ctrlr = &dev->ctrlr;
    int status;

    ctrlr->dev = dev;
    ctrlr->resource_id = 0;
    ctrlr->resource = bus_alloc_resource_any(dev, SYS_RES_MEMORY,
        &ctrlr->resource_id, 0);
    if (ctrlr->resource == NULL)
        return (ENXIO);
    status = bus_activate_resource(dev, ctrlr->resource);
    if (status != 0)
        return (status);
    ctrlr->num_io_queues = 1;
    ctrlr->msi_count = 1;
    ctrlr->is_msix = false;
    ctrlr->rid = 0;
    ctrlr->res = bus_alloc_resource_any(dev, SYS_RES_IRQ, &ctrlr->rid,
        RF_SHAREABLE | RF_ACTIVE);
    if (ctrlr->res == NULL)
        ctrlr->msi_count = 0;
    status = nvme_attach(dev);
#ifdef NVME_EDEN_TEST_HOOK
    if (status == 0)
        nvme_test_hook_attach(ctrlr);
#endif
    return (status);
}

int
nvme_eden_device_detach(void *vdev)
{
    struct eden_device *dev = vdev;
    int error;

#ifdef NVME_EDEN_TEST_HOOK
    nvme_test_hook_detach(&dev->ctrlr);
#endif
    error = nvme_detach(dev);
    return error;
}

void
nvme_eden_device_shutdown(void *vdev)
{
    struct eden_device *dev = vdev;

    (void)nvme_shutdown(dev);
}

static int
nvme_eden_admin_has_work(struct nvme_controller *ctrlr)
{
    struct nvme_tracker *tr;

    if (!STAILQ_EMPTY(&ctrlr->adminq.queued_req))
        return (1);
    /*
     * Async event requests stay outstanding for the life of the controller.
     * They are polled periodically by the host layer, but must not keep the
     * poll thread spinning while no I/O or other admin command is active.
     */
    TAILQ_FOREACH(tr, &ctrlr->adminq.outstanding_tr, tailq) {
        if (tr->req == NULL ||
            tr->req->cmd.opc != NVME_OPC_ASYNC_EVENT_REQUEST)
            return (1);
    }
    return (0);
}

static int
nvme_eden_qpair_has_completion(struct nvme_qpair *qpair)
{
    uint16_t status;

    if (qpair->cpl == NULL)
        return (0);
#if defined(__aarch64__)
    __asm__ volatile("dmb ishld" ::: "memory");
#else
    __asm__ volatile("" ::: "memory");
#endif
    status = le16toh(*(volatile uint16_t *)&qpair->cpl[qpair->cq_head].status);
    return (NVME_STATUS_GET_P(status) == qpair->phase);
}

int
nvme_eden_device_poll(void *vdev)
{
    struct eden_device *dev = vdev;
    struct nvme_controller *ctrlr = &dev->ctrlr;
    int done = 0;
    int i;

    if (nvme_eden_qpair_has_completion(&ctrlr->adminq) &&
        nvme_qpair_process_completions(&ctrlr->adminq))
        done = 1;
    for (i = 0; i < ctrlr->num_io_queues; i++) {
        if (ctrlr->ioq != NULL && ctrlr->ioq[i].cpl &&
            nvme_eden_qpair_has_completion(&ctrlr->ioq[i]) &&
            nvme_qpair_process_completions(&ctrlr->ioq[i]))
            done = 1;
    }
    return (done);
}

int
nvme_eden_device_poll_active(void *vdev)
{
    struct eden_device *dev = vdev;
    struct nvme_controller *ctrlr = &dev->ctrlr;
    int done = 0;
    int i;

    if (nvme_eden_admin_has_work(ctrlr) &&
        nvme_eden_qpair_has_completion(&ctrlr->adminq) &&
        nvme_qpair_process_completions(&ctrlr->adminq))
        done = 1;
    for (i = 0; i < ctrlr->num_io_queues; i++) {
        if (ctrlr->ioq != NULL && ctrlr->ioq[i].cpl &&
            nvme_eden_qpair_has_completion(&ctrlr->ioq[i]) &&
            nvme_qpair_process_completions(&ctrlr->ioq[i]))
            done = 1;
    }
    return (done);
}

int
nvme_eden_device_pending(void *vdev)
{
    struct eden_device *dev = vdev;
    struct nvme_controller *ctrlr = &dev->ctrlr;
    int i;

    if (ctrlr->ioq != NULL) {
        for (i = 0; i < ctrlr->num_io_queues; i++) {
            if (!TAILQ_EMPTY(&ctrlr->ioq[i].outstanding_tr) ||
                !STAILQ_EMPTY(&ctrlr->ioq[i].queued_req))
                return (1);
        }
    }
    if (nvme_eden_admin_has_work(ctrlr))
        return (1);
    return (0);
}

struct eden_platform *
nvme_eden_device_platform(void *vdev)
{
    struct eden_device *dev = vdev;

    return &dev->plat;
}

void
nvme_eden_device_quiesce(void *vdev)
{
    struct eden_device *dev = vdev;

    if (dev->plat.quiesce != NULL)
        dev->plat.quiesce(dev->plat.owner);
}

void
nvme_eden_info_query(void *vdev, struct nvme_eden_info *info)
{
    struct eden_device *dev = vdev;
    struct nvme_controller *ctrlr = &dev->ctrlr;

    memset(info, 0, sizeof(*info));
    copy_trim(info->serial, sizeof(info->serial), ctrlr->cdata.sn,
        NVME_SERIAL_NUMBER_LENGTH);
    copy_trim(info->model, sizeof(info->model), ctrlr->cdata.mn,
        NVME_MODEL_NUMBER_LENGTH);
    copy_trim(info->firmware, sizeof(info->firmware), ctrlr->cdata.fr,
        NVME_FIRMWARE_REVISION_LENGTH);
    info->cap_lo = ctrlr->cap_lo;
    info->cap_hi = ctrlr->cap_hi;
    if (dev->plat.regs != NULL)
        info->vs = *(volatile uint32_t *)(dev->plat.regs + 8);
    info->max_xfer_size = ctrlr->max_xfer_size;
    info->num_io_queues = ctrlr->num_io_queues;
    info->admin_timeout = ctrlr->admin_timeout_period;
    info->io_timeout = ctrlr->timeout_period;
    info->enable_aborts = ctrlr->enable_aborts;
    info->initialized = ctrlr->is_initialized;
    info->failed = ctrlr->is_failed;
    info->failed_admin = ctrlr->is_failed_admin;
}

int
nvme_eden_ns_count(void *vdev)
{
    struct eden_device *dev = vdev;
    struct nvme_controller *ctrlr = &dev->ctrlr;
    int n = 0;

    for (uint32_t i = 0; i < nvme_ctrlr_num_namespaces(ctrlr); i++) {
        struct nvme_namespace *ns = &ctrlr->ns[i];
        if (ns->data.nsze != 0 && (ns->flags & NVME_NS_ALIVE) != 0)
            n++;
    }
    return n;
}

void *
nvme_eden_ns_at(void *vdev, int index)
{
    struct eden_device *dev = vdev;
    struct nvme_controller *ctrlr = &dev->ctrlr;
    int n = 0;

    for (uint32_t i = 0; i < nvme_ctrlr_num_namespaces(ctrlr); i++) {
        struct nvme_namespace *ns = &ctrlr->ns[i];
        if (ns->data.nsze == 0 || (ns->flags & NVME_NS_ALIVE) == 0)
            continue;
        if (n == index)
            return ns;
        n++;
    }
    return NULL;
}

void
nvme_eden_ns_info_query(void *vns, struct nvme_eden_ns_info *info)
{
    struct nvme_namespace *ns = vns;

    memset(info, 0, sizeof(*info));
    info->id = ns->id;
    info->nsze = nvme_ns_get_num_sectors(ns);
    info->ncap = ns->data.ncap;
    info->block_size = nvme_ns_get_sector_size(ns);
    info->flags = nvme_ns_get_flags(ns);
    info->max_xfer = nvme_ns_get_max_io_xfer_size(ns);
    info->alive = (ns->flags & NVME_NS_ALIVE) != 0;
}

void
nvme_eden_set_timeouts(void *vdev, unsigned int admin_s, unsigned int io_s,
    int enable_aborts)
{
    struct eden_device *dev = vdev;

    if (admin_s != 0)
        dev->ctrlr.admin_timeout_period = admin_s;
    if (io_s != 0)
        dev->ctrlr.timeout_period = io_s;
    if (enable_aborts >= 0)
        dev->ctrlr.enable_aborts = (uint32_t)enable_aborts;
}

static void
nvme_eden_cb_wrap(void *arg, const struct nvme_completion *cpl)
{
    struct nvme_eden_cb *cb = arg;
    void (*fn)(void *, int) = cb->fn;
    void *cb_arg = cb->arg;
    int status = nvme_completion_is_error(cpl) ? EIO : 0;

    if (fn != NULL)
        fn(cb_arg, status);
}

int
nvme_eden_ns_submit_rw(void *vns, void *iomd, unsigned long long offset,
    unsigned long long len, int write, unsigned long long lba,
    unsigned int count, struct nvme_eden_cb *cb)
{
    struct nvme_namespace *ns = vns;
    struct nvme_request *req;

    req = nvme_allocate_request_null(M_NOWAIT, nvme_eden_cb_wrap, cb);
    if (req == NULL)
        return ENOMEM;
    req->payload = memdesc_eden(iomd, offset, len);
    req->payload_valid = true;
    if (write)
        nvme_ns_write_cmd(&req->cmd, ns->id, lba, count);
    else
        nvme_ns_read_cmd(&req->cmd, ns->id, lba, count);
    nvme_ctrlr_submit_io_request(ns->ctrlr, req);
    return 0;
}

int
nvme_eden_ns_submit_flush(void *vns, struct nvme_eden_cb *cb)
{
    struct nvme_namespace *ns = vns;
    struct nvme_request *req;

    req = nvme_allocate_request_null(M_NOWAIT, nvme_eden_cb_wrap, cb);
    if (req == NULL)
        return ENOMEM;
    nvme_ns_flush_cmd(&req->cmd, ns->id);
    nvme_ctrlr_submit_io_request(ns->ctrlr, req);
    return 0;
}

int
nvme_eden_ns_submit_dsm(void *vns, void *payload, unsigned int count,
    unsigned long long lba, struct nvme_eden_cb *cb)
{
    struct nvme_namespace *ns = vns;
    struct nvme_request *req;

    (void)lba;
    req = nvme_allocate_request_null(M_NOWAIT, nvme_eden_cb_wrap, cb);
    if (req == NULL)
        return ENOMEM;
    req->payload = memdesc_vaddr(payload, (size_t)count * 16);
    req->payload_valid = true;
#ifdef NVME_EDEN_TEST_HOOK
    nvme_os_printf("nvme_test: submitted DSM ranges=%u\n", count);
#endif
    nvme_ns_trim_cmd(&req->cmd, ns->id, count);
    nvme_ctrlr_submit_io_request(ns->ctrlr, req);
    return 0;
}

void
nvme_eden_ctrlr_reset(void *vdev)
{
    struct eden_device *dev = vdev;

    nvme_ctrlr_reset(&dev->ctrlr);
}

int
nvme_eden_ctrlr_is_failed(void *vdev)
{
    struct eden_device *dev = vdev;

    return dev->ctrlr.is_failed;
}

/* ---- newbus compatibility for the FreeBSD driver ---- */

void *
device_get_softc(device_t dev)
{
    return &dev->ctrlr;
}

const char *
device_get_nameunit(device_t dev)
{
    return dev->name;
}

const char *
device_get_name(device_t dev)
{
    return dev->name;
}

int
device_get_unit(device_t dev)
{
    return dev->unit;
}

void
device_set_desc(device_t dev, const char *desc)
{
    (void)dev;
    (void)desc;
}

void
device_printf(device_t dev, const char *fmt, ...)
{
    char buf[512];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    nvme_os_printf("%s: %s\n", dev->name, buf);
}

int
bus_child_present(device_t dev)
{
    (void)dev;
    return 1;
}

int
bus_generic_detach(device_t dev)
{
    (void)dev;
    return 0;
}

int
bus_attach_children(device_t dev)
{
    (void)dev;
    return 0;
}

device_t
device_add_child(device_t dev, const char *name, int unit)
{
    (void)name;
    (void)unit;
    return dev;
}

void
device_set_ivars(device_t dev, void *ivars)
{
    (void)dev;
    (void)ivars;
}

int
device_get_children(device_t dev, device_t **childrenp, int *nchildrenp)
{
    (void)dev;
    if (childrenp != NULL)
        *childrenp = NULL;
    if (nchildrenp != NULL)
        *nchildrenp = 0;
    return 0;
}

int
device_is_suspended(device_t dev)
{
    (void)dev;
    return 0;
}

int
devctl_notify(const char *system, const char *subsystem, const char *type,
    const char *data)
{
    (void)system;
    (void)subsystem;
    (void)type;
    (void)data;
    return 0;
}

void
pci_save_state(device_t dev)
{
    (void)dev;
}

void
pci_restore_state(device_t dev)
{
    (void)dev;
}

bool
pcie_flr(device_t dev, int timeout, bool force)
{
    (void)dev;
    (void)timeout;
    (void)force;
    return false;
}

void
nvme_sysctl_initialize_ctrlr(struct nvme_controller *ctrlr)
{
    (void)ctrlr;
}

void
nvme_ns_test(struct nvme_namespace *ns, u_long cmd, caddr_t arg)
{
    (void)ns;
    (void)cmd;
    (void)arg;
}

int
config_intrhook_establish(struct intr_config_hook *hook)
{
    hook->ich_done = 1;
    hook->ich_func(hook->ich_arg);
    return 0;
}

void
config_intrhook_disestablish(struct intr_config_hook *hook)
{
    hook->ich_done = 1;
}

void
config_intrhook_drain(struct intr_config_hook *hook)
{
    (void)hook;
}
