/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * edenfuse_dev.c - /dev/fuse cloning character device and FUSE 7.x IPC queue.
 * Architecture derived from FreeBSD sys/fs/fusefs/fuse_device.c & fuse_ipc.c
 * (BSD-2-Clause), ported to XNU cdevsw/devfs KPI for EdenOS.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/conf.h>
#include <sys/vnode.h>
#include <sys/uio.h>
#include <sys/fcntl.h>
#include <sys/ioctl.h>
#include <sys/proc.h>
#include <sys/malloc.h>
#include <sys/errno.h>
#include <sys/select.h>
#include <miscfs/devfs/devfs.h>
#include <kern/locks.h>
#include <libkern/libkern.h>

#include "EdenFUSE.h"

struct edenfuse_ticket {
    uint64_t               t_unique;
    uint32_t               t_opcode;
    int                    t_oneway;
    int                    t_is_init;
    int                    t_done;
    int                    t_in_flight;
    int                    t_error;
    uint8_t               *t_req_buf;
    uint32_t               t_req_len;
    uint8_t               *t_rep_buf;
    uint32_t               t_rep_len;
    struct edenfuse_ticket *t_next;
};

struct edenfuse_dev {
    int                     d_minor;
    int                     d_in_use;
    int                     d_open;
    int                     d_mounted;
    int                     d_dead;
    int                     d_inited;
    uint32_t                d_init_flags;
    uint32_t                d_max_write;
    uint64_t                d_next_unique;
    lck_mtx_t              *d_lock;
    struct selinfo          d_selinfo;
    struct edenfuse_ticket *d_req_head;
    struct edenfuse_ticket *d_req_tail;
    struct edenfuse_ticket *d_wait_head;
};

static lck_grp_attr_t *g_dev_lck_grp_attr = NULL;
static lck_grp_t      *g_dev_lck_grp = NULL;
static lck_attr_t     *g_dev_lck_attr = NULL;
static lck_mtx_t      *g_table_lock = NULL;

static struct edenfuse_dev g_devs[EDENFUSE_MAX_DEVS];
static int   g_fuse_major = -1;
static void *g_devfs_handle = NULL;
static int   g_dev_registered = 0;

static void
ticket_free(struct edenfuse_ticket *t)
{
    if (!t) return;
    if (t->t_req_buf) _FREE(t->t_req_buf, M_TEMP);
    if (t->t_rep_buf) _FREE(t->t_rep_buf, M_TEMP);
    _FREE(t, M_TEMP);
}

static void
dev_enqueue_req_locked(struct edenfuse_dev *dev, struct edenfuse_ticket *t)
{
    t->t_next = NULL;
    if (dev->d_req_tail) {
        dev->d_req_tail->t_next = t;
    } else {
        dev->d_req_head = t;
    }
    dev->d_req_tail = t;
}

static struct edenfuse_ticket *
dev_dequeue_req_locked(struct edenfuse_dev *dev)
{
    struct edenfuse_ticket *t = dev->d_req_head;
    if (!t) return NULL;
    dev->d_req_head = t->t_next;
    if (!dev->d_req_head) {
        dev->d_req_tail = NULL;
    }
    t->t_next = NULL;
    return t;
}

static void
dev_abort_all_locked(struct edenfuse_dev *dev)
{
    dev->d_dead = 1;

    /* Abort queued requests */
    struct edenfuse_ticket *t;
    while ((t = dev_dequeue_req_locked(dev)) != NULL) {
        if (t->t_oneway || t->t_is_init) {
            ticket_free(t);
        } else {
            t->t_error = ENODEV;
            t->t_done = 1;
            wakeup(t);
        }
    }

    /* Abort in-flight requests awaiting reply */
    t = dev->d_wait_head;
    dev->d_wait_head = NULL;
    while (t) {
        struct edenfuse_ticket *next = t->t_next;
        t->t_next = NULL;
        if (t->t_is_init) {
            ticket_free(t);
        } else {
            t->t_error = ENODEV;
            t->t_done = 1;
            wakeup(t);
        }
        t = next;
    }

    wakeup(&dev->d_inited);
    wakeup(&dev->d_req_head);
    selwakeup(&dev->d_selinfo);
}

/* =========================================================================
 * devfs Cloning & cdevsw Entrypoints
 * ========================================================================= */

static int
edenfuse_clone(dev_t dev, int action)
{
    int unit = minor(dev);

    lck_mtx_lock(g_table_lock);
    if (action == DEVFS_CLONE_ALLOC) {
        for (int i = 0; i < EDENFUSE_MAX_DEVS; i++) {
            if (!g_devs[i].d_in_use) {
                struct edenfuse_dev *d = &g_devs[i];
                lck_mtx_lock(d->d_lock);
                d->d_minor = i;
                d->d_in_use = 1;
                d->d_open = 0;
                d->d_mounted = 0;
                d->d_dead = 0;
                d->d_inited = 0;
                d->d_init_flags = 0;
                d->d_max_write = 65536;
                d->d_next_unique = 1;
                d->d_req_head = NULL;
                d->d_req_tail = NULL;
                d->d_wait_head = NULL;
                bzero(&d->d_selinfo, sizeof(d->d_selinfo));
                lck_mtx_unlock(d->d_lock);
                lck_mtx_unlock(g_table_lock);
                return i;
            }
        }
        lck_mtx_unlock(g_table_lock);
        return -1;
    } else if (action == DEVFS_CLONE_FREE) {
        if (unit >= 0 && unit < EDENFUSE_MAX_DEVS) {
            struct edenfuse_dev *d = &g_devs[unit];
            lck_mtx_lock(d->d_lock);
            dev_abort_all_locked(d);
            d->d_open = 0;
            if (!d->d_mounted) {
                d->d_in_use = 0;
            }
            lck_mtx_unlock(d->d_lock);
        }
        lck_mtx_unlock(g_table_lock);
        return 0;
    }
    lck_mtx_unlock(g_table_lock);
    return -1;
}

static int
edenfuse_dev_open(dev_t dev, int flags, int devtype, struct proc *p)
{
#pragma unused(flags, devtype, p)
    int unit = minor(dev);
    if (unit < 0 || unit >= EDENFUSE_MAX_DEVS) {
        return ENXIO;
    }

    struct edenfuse_dev *d = &g_devs[unit];
    lck_mtx_lock(d->d_lock);
    if (!d->d_in_use) {
        /* Direct open without clone callback fallback */
        d->d_minor = unit;
        d->d_in_use = 1;
        d->d_mounted = 0;
        d->d_dead = 0;
        d->d_inited = 0;
        d->d_max_write = 65536;
        d->d_next_unique = 1;
    }
    if (d->d_open) {
        lck_mtx_unlock(d->d_lock);
        return EBUSY;
    }
    d->d_open = 1;
    d->d_dead = 0;
    lck_mtx_unlock(d->d_lock);
    return 0;
}

static int
edenfuse_dev_close(dev_t dev, int flags, int devtype, struct proc *p)
{
#pragma unused(flags, devtype, p)
    int unit = minor(dev);
    if (unit < 0 || unit >= EDENFUSE_MAX_DEVS) {
        return ENXIO;
    }

    lck_mtx_lock(g_table_lock);
    struct edenfuse_dev *d = &g_devs[unit];
    lck_mtx_lock(d->d_lock);
    d->d_open = 0;
    dev_abort_all_locked(d);
    if (!d->d_mounted) {
        d->d_in_use = 0;
    }
    lck_mtx_unlock(d->d_lock);
    lck_mtx_unlock(g_table_lock);
    return 0;
}

static int
edenfuse_dev_read(dev_t dev, struct uio *uio, int ioflag)
{
    int unit = minor(dev);
    if (unit < 0 || unit >= EDENFUSE_MAX_DEVS) {
        return ENXIO;
    }

    struct edenfuse_dev *d = &g_devs[unit];
    lck_mtx_lock(d->d_lock);

    while (d->d_req_head == NULL && !d->d_dead) {
        if (ioflag & IO_NDELAY) {
            lck_mtx_unlock(d->d_lock);
            return EAGAIN;
        }
        int err = msleep(&d->d_req_head, d->d_lock, PCATCH, "fuse_read", NULL);
        if (err != 0) {
            lck_mtx_unlock(d->d_lock);
            return err;
        }
    }

    if (d->d_req_head == NULL && d->d_dead) {
        /* Clean EOF on unmount/shutdown */
        lck_mtx_unlock(d->d_lock);
        return 0;
    }

    struct edenfuse_ticket *t = dev_dequeue_req_locked(d);
    if (!t) {
        lck_mtx_unlock(d->d_lock);
        return 0;
    }

    if ((user_ssize_t)t->t_req_len > uio_resid(uio)) {
        /* Re-queue at head if caller buffer too small */
        t->t_next = d->d_req_head;
        d->d_req_head = t;
        if (!d->d_req_tail) d->d_req_tail = t;
        lck_mtx_unlock(d->d_lock);
        return EINVAL;
    }

    /* Copy request bytes out while holding a local pointer */
    uint8_t *buf = t->t_req_buf;
    uint32_t len = t->t_req_len;
    int oneway = t->t_oneway;

    if (!oneway) {
        t->t_in_flight = 1;
        t->t_next = d->d_wait_head;
        d->d_wait_head = t;
    }
    lck_mtx_unlock(d->d_lock);

    int err = uiomove((caddr_t)buf, (int)len, uio);

    if (oneway) {
        ticket_free(t);
    } else if (err != 0) {
        lck_mtx_lock(d->d_lock);
        struct edenfuse_ticket **pp = &d->d_wait_head;
        while (*pp) {
            if (*pp == t) {
                *pp = t->t_next;
                t->t_next = NULL;
                break;
            }
            pp = &(*pp)->t_next;
        }
        if (t->t_is_init) {
            ticket_free(t);
        } else {
            t->t_error = err;
            t->t_done = 1;
            wakeup(t);
        }
        lck_mtx_unlock(d->d_lock);
    }
    return err;
}

static int
edenfuse_dev_write(dev_t dev, struct uio *uio, int ioflag)
{
#pragma unused(ioflag)
    int unit = minor(dev);
    if (unit < 0 || unit >= EDENFUSE_MAX_DEVS) {
        return ENXIO;
    }

    user_ssize_t resid = uio_resid(uio);
    if (resid < (user_ssize_t)sizeof(struct fuse_out_header) ||
        resid > (user_ssize_t)(sizeof(struct fuse_out_header) + EDENFUSE_MAX_PAYLOAD)) {
        return EINVAL;
    }

    uint32_t total = (uint32_t)resid;
    uint8_t *kbuf = _MALLOC(total, M_TEMP, M_WAITOK);
    if (!kbuf) {
        return ENOMEM;
    }

    int err = uiomove((caddr_t)kbuf, (int)total, uio);
    if (err != 0) {
        _FREE(kbuf, M_TEMP);
        return err;
    }

    struct fuse_out_header *oh = (struct fuse_out_header *)kbuf;
    if (oh->len < sizeof(*oh) || oh->len > total) {
        _FREE(kbuf, M_TEMP);
        return EINVAL;
    }

    uint32_t payload_len = oh->len - (uint32_t)sizeof(*oh);
    uint8_t *payload = NULL;
    if (payload_len > 0) {
        payload = _MALLOC(payload_len, M_TEMP, M_WAITOK);
        if (!payload) {
            _FREE(kbuf, M_TEMP);
            return ENOMEM;
        }
        bcopy(kbuf + sizeof(*oh), payload, payload_len);
    }

    uint64_t unique = oh->unique;
    int32_t  out_err = oh->error;
    _FREE(kbuf, M_TEMP);

    struct edenfuse_dev *d = &g_devs[unit];
    lck_mtx_lock(d->d_lock);

    struct edenfuse_ticket *found = NULL;
    struct edenfuse_ticket **pp = &d->d_wait_head;
    while (*pp) {
        if ((*pp)->t_unique == unique) {
            found = *pp;
            *pp = found->t_next;
            found->t_next = NULL;
            break;
        }
        pp = &(*pp)->t_next;
    }

    if (!found) {
        lck_mtx_unlock(d->d_lock);
        if (payload) _FREE(payload, M_TEMP);
        return ENOENT;
    }

    if (found->t_is_init) {
        if (out_err == 0 && payload && payload_len >= sizeof(struct fuse_init_out)) {
            const struct fuse_init_out *io = (const struct fuse_init_out *)payload;
            d->d_init_flags = io->flags;
            if (io->max_write >= 4096 && io->max_write <= 131072) {
                d->d_max_write = io->max_write;
            }
        }
        d->d_inited = 1;
        wakeup(&d->d_inited);
        lck_mtx_unlock(d->d_lock);
        if (payload) _FREE(payload, M_TEMP);
        ticket_free(found);
        return 0;
    }

    found->t_error = (out_err < 0) ? (int)(-out_err) : 0;
    found->t_rep_buf = payload;
    found->t_rep_len = payload_len;
    found->t_done = 1;
    wakeup(found);
    lck_mtx_unlock(d->d_lock);
    return 0;
}

static int
edenfuse_dev_ioctl(dev_t dev, u_long cmd, caddr_t data, int fflag, struct proc *p)
{
#pragma unused(fflag, p)
    int unit = minor(dev);
    if (unit < 0 || unit >= EDENFUSE_MAX_DEVS) {
        return ENXIO;
    }
    switch (cmd) {
    case EDENFUSE_IOC_GET_MINOR:
        *(int *)data = unit;
        return 0;
    default:
        return ENOTTY;
    }
}

static int
edenfuse_dev_select(dev_t dev, int which, void *wql, struct proc *p)
{
    int unit = minor(dev);
    if (unit < 0 || unit >= EDENFUSE_MAX_DEVS) {
        return 1;
    }
    struct edenfuse_dev *d = &g_devs[unit];
    int ready = 0;

    lck_mtx_lock(d->d_lock);
    if (which == FREAD) {
        if (d->d_req_head != NULL || d->d_dead) {
            ready = 1;
        } else {
            selrecord(p, &d->d_selinfo, wql);
        }
    } else if (which == FWRITE) {
        ready = 1;
    }
    lck_mtx_unlock(d->d_lock);
    return ready;
}

static struct cdevsw edenfuse_cdevsw = {
    .d_open     = edenfuse_dev_open,
    .d_close    = edenfuse_dev_close,
    .d_read     = edenfuse_dev_read,
    .d_write    = edenfuse_dev_write,
    .d_ioctl    = edenfuse_dev_ioctl,
    .d_stop     = eno_stop,
    .d_reset    = eno_reset,
    .d_ttys     = NULL,
    .d_select   = edenfuse_dev_select,
    .d_mmap     = eno_mmap,
    .d_strategy = eno_strat,
    .d_type     = 0,
};

/* =========================================================================
 * Registration & VFS-Side IPC API
 * ========================================================================= */

int
edenfuse_dev_register(void)
{
    if (g_dev_registered) {
        return 0;
    }

    g_dev_lck_grp_attr = lck_grp_attr_alloc_init();
    g_dev_lck_grp = lck_grp_alloc_init("org.edenos.edenfuse.dev", g_dev_lck_grp_attr);
    g_dev_lck_attr = lck_attr_alloc_init();
    g_table_lock = lck_mtx_alloc_init(g_dev_lck_grp, g_dev_lck_attr);

    bzero(g_devs, sizeof(g_devs));
    for (int i = 0; i < EDENFUSE_MAX_DEVS; i++) {
        g_devs[i].d_minor = i;
        g_devs[i].d_lock = lck_mtx_alloc_init(g_dev_lck_grp, g_dev_lck_attr);
    }

    g_fuse_major = cdevsw_add(-1, &edenfuse_cdevsw);
    if (g_fuse_major < 0) {
        printf("EdenFUSE: cdevsw_add failed\n");
        return ENXIO;
    }

    g_devfs_handle = devfs_make_node_clone(
        makedev(g_fuse_major, 0),
        DEVFS_CHAR,
        UID_ROOT, GID_WHEEL, 0666,
        edenfuse_clone,
        "fuse");
    if (!g_devfs_handle) {
        cdevsw_remove(g_fuse_major, &edenfuse_cdevsw);
        g_fuse_major = -1;
        printf("EdenFUSE: devfs_make_node_clone(/dev/fuse) failed\n");
        return ENOMEM;
    }

    g_dev_registered = 1;
    printf("EdenFUSE: registered /dev/fuse (major=%d)\n", g_fuse_major);
    return 0;
}

void
edenfuse_dev_unregister(void)
{
    if (!g_dev_registered) {
        return;
    }
    if (g_devfs_handle) {
        devfs_remove(g_devfs_handle);
        g_devfs_handle = NULL;
    }
    if (g_fuse_major >= 0) {
        cdevsw_remove(g_fuse_major, &edenfuse_cdevsw);
        g_fuse_major = -1;
    }
    for (int i = 0; i < EDENFUSE_MAX_DEVS; i++) {
        if (g_devs[i].d_lock) {
            lck_mtx_free(g_devs[i].d_lock, g_dev_lck_grp);
            g_devs[i].d_lock = NULL;
        }
    }
    if (g_table_lock) {
        lck_mtx_free(g_table_lock, g_dev_lck_grp);
        g_table_lock = NULL;
    }
    if (g_dev_lck_attr) { lck_attr_free(g_dev_lck_attr); g_dev_lck_attr = NULL; }
    if (g_dev_lck_grp)  { lck_grp_free(g_dev_lck_grp); g_dev_lck_grp = NULL; }
    if (g_dev_lck_grp_attr) { lck_grp_attr_free(g_dev_lck_grp_attr); g_dev_lck_grp_attr = NULL; }
    g_dev_registered = 0;
}

struct edenfuse_dev *
edenfuse_dev_attach(int minor_unit)
{
    if (minor_unit < 0 || minor_unit >= EDENFUSE_MAX_DEVS) {
        return NULL;
    }

    lck_mtx_lock(g_table_lock);
    struct edenfuse_dev *d = &g_devs[minor_unit];
    lck_mtx_lock(d->d_lock);
    if (!d->d_in_use || !d->d_open || d->d_mounted || d->d_dead) {
        lck_mtx_unlock(d->d_lock);
        lck_mtx_unlock(g_table_lock);
        return NULL;
    }
    d->d_mounted = 1;

    /* Queue asynchronous FUSE_INIT so mount(2) returns immediately to daemon */
    struct edenfuse_ticket *t = _MALLOC(sizeof(*t), M_TEMP, M_WAITOK | M_ZERO);
    uint32_t req_len = (uint32_t)(sizeof(struct fuse_in_header) + sizeof(struct fuse_init_in));
    t->t_req_buf = _MALLOC(req_len, M_TEMP, M_WAITOK | M_ZERO);
    t->t_req_len = req_len;
    t->t_unique  = d->d_next_unique++;
    t->t_opcode  = FUSE_INIT;
    t->t_is_init = 1;

    struct fuse_in_header *ih = (struct fuse_in_header *)t->t_req_buf;
    ih->len    = req_len;
    ih->opcode = FUSE_INIT;
    ih->unique = t->t_unique;
    ih->nodeid = 0;

    struct fuse_init_in *ii = (struct fuse_init_in *)(t->t_req_buf + sizeof(*ih));
    ii->major         = FUSE_KERNEL_VERSION;
    ii->minor         = FUSE_KERNEL_MINOR_VERSION;
    ii->max_readahead = 65536;
    ii->flags         = FUSE_ATOMIC_O_TRUNC | FUSE_DO_READDIRPLUS | FUSE_BIG_WRITES;

    dev_enqueue_req_locked(d, t);
    wakeup(&d->d_req_head);
    selwakeup(&d->d_selinfo);

    lck_mtx_unlock(d->d_lock);
    lck_mtx_unlock(g_table_lock);
    return d;
}

void
edenfuse_dev_mark_dead(struct edenfuse_dev *d)
{
    if (!d) return;
    lck_mtx_lock(d->d_lock);
    dev_abort_all_locked(d);
    lck_mtx_unlock(d->d_lock);
}

void
edenfuse_dev_detach(struct edenfuse_dev *d, int mark_dead)
{
    if (!d) return;
    lck_mtx_lock(g_table_lock);
    lck_mtx_lock(d->d_lock);
    if (mark_dead) {
        dev_abort_all_locked(d);
    }
    d->d_mounted = 0;
    if (!d->d_open) {
        d->d_in_use = 0;
    }
    lck_mtx_unlock(d->d_lock);
    lck_mtx_unlock(g_table_lock);
}

int
edenfuse_dev_is_dead(struct edenfuse_dev *d)
{
    return (!d || d->d_dead) ? 1 : 0;
}

int
edenfuse_dev_ensure_init(struct edenfuse_dev *d)
{
    if (!d) return ENODEV;
    lck_mtx_lock(d->d_lock);
    while (!d->d_inited && !d->d_dead) {
        struct timespec ts;
        ts.tv_sec = 5;
        ts.tv_nsec = 0;
        int err = msleep(&d->d_inited, d->d_lock, PCATCH, "fuse_init", &ts);
        if (err != 0) {
            lck_mtx_unlock(d->d_lock);
            return (err == EWOULDBLOCK) ? ETIMEDOUT : err;
        }
    }
    int dead = d->d_dead;
    lck_mtx_unlock(d->d_lock);
    return dead ? ENODEV : 0;
}

uint32_t
edenfuse_dev_init_flags(struct edenfuse_dev *d)
{
    return d ? d->d_init_flags : 0;
}

uint32_t
edenfuse_dev_max_write(struct edenfuse_dev *d)
{
    return (d && d->d_max_write >= 4096) ? d->d_max_write : 65536;
}

int
edenfuse_send_oneway(struct edenfuse_dev *d,
                     uint32_t opcode,
                     uint64_t nodeid,
                     const void *in_payload,
                     uint32_t in_len)
{
    if (!d || d->d_dead) return ENODEV;

    uint32_t total = (uint32_t)sizeof(struct fuse_in_header) + in_len;
    if (total > sizeof(struct fuse_in_header) + EDENFUSE_MAX_PAYLOAD) {
        return EMSGSIZE;
    }

    struct edenfuse_ticket *t = _MALLOC(sizeof(*t), M_TEMP, M_WAITOK | M_ZERO);
    if (!t) return ENOMEM;
    t->t_req_buf = _MALLOC(total, M_TEMP, M_WAITOK);
    if (!t->t_req_buf) {
        _FREE(t, M_TEMP);
        return ENOMEM;
    }

    lck_mtx_lock(d->d_lock);
    if (d->d_dead) {
        lck_mtx_unlock(d->d_lock);
        ticket_free(t);
        return ENODEV;
    }

    t->t_unique = d->d_next_unique++;
    t->t_opcode = opcode;
    t->t_oneway = 1;
    t->t_req_len = total;

    struct fuse_in_header *ih = (struct fuse_in_header *)t->t_req_buf;
    bzero(ih, sizeof(*ih));
    ih->len    = total;
    ih->opcode = opcode;
    ih->unique = t->t_unique;
    ih->nodeid = nodeid;
    if (in_len > 0 && in_payload) {
        bcopy(in_payload, t->t_req_buf + sizeof(*ih), in_len);
    }

    dev_enqueue_req_locked(d, t);
    wakeup(&d->d_req_head);
    selwakeup(&d->d_selinfo);
    lck_mtx_unlock(d->d_lock);
    return 0;
}

int
edenfuse_rpc(struct edenfuse_dev *d,
             uint32_t opcode,
             uint64_t nodeid,
             uint32_t uid,
             uint32_t gid,
             uint32_t pid,
             const void *in_payload,
             uint32_t in_len,
             void *out_payload,
             uint32_t out_cap,
             uint32_t *out_actual)
{
    if (out_actual) *out_actual = 0;
    if (!d) return ENODEV;

    if (opcode != FUSE_DESTROY) {
        int ierr = edenfuse_dev_ensure_init(d);
        if (ierr != 0) return ierr;
    }

    uint32_t total = (uint32_t)sizeof(struct fuse_in_header) + in_len;
    if (total > sizeof(struct fuse_in_header) + EDENFUSE_MAX_PAYLOAD) {
        return EMSGSIZE;
    }

    struct edenfuse_ticket *t = _MALLOC(sizeof(*t), M_TEMP, M_WAITOK | M_ZERO);
    if (!t) return ENOMEM;
    t->t_req_buf = _MALLOC(total, M_TEMP, M_WAITOK);
    if (!t->t_req_buf) {
        _FREE(t, M_TEMP);
        return ENOMEM;
    }

    lck_mtx_lock(d->d_lock);
    if (d->d_dead) {
        lck_mtx_unlock(d->d_lock);
        ticket_free(t);
        return ENODEV;
    }

    t->t_unique  = d->d_next_unique++;
    t->t_opcode  = opcode;
    t->t_oneway  = 0;
    t->t_req_len = total;

    struct fuse_in_header *ih = (struct fuse_in_header *)t->t_req_buf;
    bzero(ih, sizeof(*ih));
    ih->len    = total;
    ih->opcode = opcode;
    ih->unique = t->t_unique;
    ih->nodeid = nodeid;
    ih->uid    = uid;
    ih->gid    = gid;
    ih->pid    = pid;
    if (in_len > 0 && in_payload) {
        bcopy(in_payload, t->t_req_buf + sizeof(*ih), in_len);
    }

    dev_enqueue_req_locked(d, t);
    wakeup(&d->d_req_head);
    selwakeup(&d->d_selinfo);

    struct timespec ts;
    ts.tv_sec = (opcode == FUSE_DESTROY) ? 2 : 30;
    ts.tv_nsec = 0;

    int wait_err = 0;
    while (!t->t_done && !d->d_dead) {
        wait_err = msleep(t, d->d_lock, PCATCH, "fuse_rpc", &ts);
        if (wait_err != 0) {
            break;
        }
    }

    if (!t->t_done) {
        /* Remove from either d_req_head or d_wait_head */
        struct edenfuse_ticket **pp = &d->d_req_head;
        struct edenfuse_ticket *prev = NULL;
        while (*pp) {
            if (*pp == t) {
                *pp = t->t_next;
                if (d->d_req_tail == t) d->d_req_tail = prev;
                t->t_next = NULL;
                break;
            }
            prev = *pp;
            pp = &(*pp)->t_next;
        }
        pp = &d->d_wait_head;
        while (*pp) {
            if (*pp == t) {
                *pp = t->t_next;
                t->t_next = NULL;
                break;
            }
            pp = &(*pp)->t_next;
        }
        int dead = d->d_dead;
        lck_mtx_unlock(d->d_lock);
        ticket_free(t);
        if (dead) return ENODEV;
        return (wait_err == EWOULDBLOCK) ? ETIMEDOUT : (wait_err ? wait_err : EIO);
    }

    int err = t->t_error;
    uint32_t rep_len = t->t_rep_len;
    uint8_t *rep_buf = t->t_rep_buf;
    t->t_rep_buf = NULL;
    lck_mtx_unlock(d->d_lock);

    if (err == 0) {
        uint32_t cp = (rep_len > out_cap) ? out_cap : rep_len;
        if (out_payload && rep_buf && cp > 0) {
            bcopy(rep_buf, out_payload, cp);
        }
        if (out_actual) *out_actual = cp;
    }

    if (rep_buf) _FREE(rep_buf, M_TEMP);
    ticket_free(t);
    return err;
}
