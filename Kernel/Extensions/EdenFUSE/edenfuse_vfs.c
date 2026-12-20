/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * edenfuse_vfs.c - XNU VFS filesystem ("fuse") for EdenFUSE.
 * Architecture derived from FreeBSD sys/fs/fusefs/{fuse_vfsops.c,fuse_vnops.c,
 * fuse_node.c} (BSD-2-Clause), ported to XNU VFS/UBC KPI for EdenOS.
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
#include <sys/mount.h>
#include <sys/vnode.h>
#include <sys/namei.h>
#include <sys/dirent.h>
#include <sys/fcntl.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/malloc.h>
#include <sys/errno.h>
#include <sys/unistd.h>
#include <sys/kauth.h>
#include <sys/xattr.h>
#include <sys/attr.h>
#include <sys/mman.h>
#include <sys/ubc.h>
#include <sys/fsevents.h>
#include <sys/proc.h>
#include <kern/locks.h>
#include <libkern/libkern.h>

extern int file_vnode(int fd, vnode_t *vpp);
extern int file_drop(int fd);

#include "EdenFUSE.h"

#define EFUSE_IO_CHUNK     65536u
#define EFUSE_HASH_BUCKETS 256u

struct efuse_mount;

struct efuse_node {
    struct efuse_mount *n_mp;
    uint64_t            n_nodeid;
    uint64_t            n_ino;
    uint64_t            n_nlookup;
    enum vtype          n_type;
    vnode_t             n_vp;
    uint32_t            n_vid;
    int                 n_is_root;
    int                 n_unlinked;
    int                 n_open_count;
    int                 n_mmapped;
    int                 n_has_fh;
    uint64_t            n_fh;
    uint32_t            n_open_flags;
    off_t               n_size;
    lck_mtx_t          *n_lock;
    struct efuse_node  *n_hash_next;
};

struct efuse_mount {
    mount_t              m_mp;
    struct edenfuse_dev *m_dev;
    char                 m_fsname[EDENFUSE_FSNAME_MAX];
    int                  m_rdonly;
    int                  m_unmounting;
    uint32_t             m_max_read;
    uint32_t             m_max_write;
    lck_mtx_t           *m_lock;
    struct efuse_node   *m_hash[EFUSE_HASH_BUCKETS];
};

static lck_grp_attr_t *g_vfs_lck_grp_attr = NULL;
static lck_grp_t      *g_vfs_lck_grp = NULL;
static lck_attr_t     *g_vfs_lck_attr = NULL;
static vfstable_t      g_vfs_table = NULL;
static int             g_vfs_registered = 0;

extern int (**efuse_vnodeop_p)(void *);
extern struct vnodeopv_desc efuse_vnodeop_opv_desc;

static inline uint32_t
efuse_hash_bucket(uint64_t nodeid)
{
    return (uint32_t)((nodeid ^ (nodeid >> 16) ^ (nodeid >> 32)) % EFUSE_HASH_BUCKETS);
}

static enum vtype
efuse_mode_to_vtype(uint32_t mode)
{
    switch (mode & S_IFMT) {
    case S_IFDIR:  return VDIR;
    case S_IFREG:  return VREG;
    case S_IFLNK:  return VLNK;
    case S_IFCHR:  return VCHR;
    case S_IFBLK:  return VBLK;
    case S_IFIFO:  return VFIFO;
    case S_IFSOCK: return VSOCK;
    default:       return VREG;
    }
}

static enum vtype
efuse_dtype_to_vtype(uint32_t dt)
{
    switch (dt) {
    case DT_DIR:  return VDIR;
    case DT_REG:  return VREG;
    case DT_LNK:  return VLNK;
    case DT_CHR:  return VCHR;
    case DT_BLK:  return VBLK;
    case DT_FIFO: return VFIFO;
    case DT_SOCK: return VSOCK;
    default:      return VREG;
    }
}

static uint32_t
efuse_vtype_to_ifmt(enum vtype vt)
{
    switch (vt) {
    case VDIR:  return S_IFDIR;
    case VREG:  return S_IFREG;
    case VLNK:  return S_IFLNK;
    case VCHR:  return S_IFCHR;
    case VBLK:  return S_IFBLK;
    case VFIFO: return S_IFIFO;
    case VSOCK: return S_IFSOCK;
    default:    return S_IFREG;
    }
}

static struct efuse_node *
vnode_to_efuse(vnode_t vp)
{
    return (struct efuse_node *)vnode_fsnode(vp);
}

static void
efuse_ctx_ids(vfs_context_t ctx, uint32_t *uid, uint32_t *gid, uint32_t *pid)
{
    kauth_cred_t cred = ctx ? vfs_context_ucred(ctx) : NULL;
    proc_t p = ctx ? vfs_context_proc(ctx) : NULL;
    *uid = cred ? kauth_cred_getuid(cred) : 0;
    *gid = cred ? kauth_cred_getgid(cred) : 0;
    *pid = p ? (uint32_t)proc_pid(p) : 0;
}

static int
efuse_call(struct efuse_mount *fmp, vfs_context_t ctx,
           uint32_t opcode, uint64_t nodeid,
           const void *in_buf, uint32_t in_len,
           void *out_buf, uint32_t out_cap, uint32_t *out_actual)
{
    uint32_t uid, gid, pid;
    efuse_ctx_ids(ctx, &uid, &gid, &pid);
    return edenfuse_rpc(fmp->m_dev, opcode, nodeid, uid, gid, pid,
                        in_buf, in_len, out_buf, out_cap, out_actual);
}

static int
efuse_vget(struct efuse_mount *fmp,
           uint64_t nodeid,
           const struct fuse_attr *attr,
           vnode_t dvp,
           struct componentname *cnp,
           int is_root,
           int have_fh,
           uint64_t fh,
           uint32_t open_flags,
           vnode_t *vpp)
{
    *vpp = NULLVP;
    uint32_t bkt = efuse_hash_bucket(nodeid);

retry:
    lck_mtx_lock(fmp->m_lock);
    for (struct efuse_node *np = fmp->m_hash[bkt]; np != NULL; np = np->n_hash_next) {
        if (!np->n_unlinked && np->n_nodeid == nodeid && np->n_vp != NULLVP) {
            vnode_t vp = np->n_vp;
            uint32_t vid = np->n_vid;
            lck_mtx_unlock(fmp->m_lock);

            if (vnode_getwithvid(vp, vid) == 0) {
                lck_mtx_lock(np->n_lock);
                if (!is_root) np->n_nlookup++;
                if (have_fh && !np->n_has_fh) {
                    np->n_fh = fh;
                    np->n_has_fh = 1;
                    np->n_open_flags = open_flags;
                }
                lck_mtx_unlock(np->n_lock);
                *vpp = vp;
                return 0;
            }
            goto retry;
        }
    }
    lck_mtx_unlock(fmp->m_lock);

    struct efuse_node *np = _MALLOC(sizeof(*np), M_TEMP, M_WAITOK | M_ZERO);
    if (!np) return ENOMEM;

    np->n_mp = fmp;
    np->n_nodeid = nodeid;
    np->n_ino = attr->ino ? attr->ino : nodeid;
    np->n_nlookup = is_root ? 0 : 1;
    np->n_type = efuse_mode_to_vtype(attr->mode);
    np->n_is_root = is_root;
    np->n_has_fh = have_fh;
    np->n_fh = fh;
    np->n_open_flags = open_flags;
    np->n_size = (np->n_type == VREG) ? (off_t)attr->size : 0;
    np->n_lock = lck_mtx_alloc_init(g_vfs_lck_grp, g_vfs_lck_attr);

    struct vnode_fsparam vfsp;
    bzero(&vfsp, sizeof(vfsp));
    vfsp.vnfs_mp = fmp->m_mp;
    vfsp.vnfs_vtype = np->n_type;
    vfsp.vnfs_str = "fuse";
    vfsp.vnfs_dvp = dvp;
    vfsp.vnfs_fsnode = np;
    vfsp.vnfs_vops = efuse_vnodeop_p;
    vfsp.vnfs_markroot = is_root ? 1 : 0;
    vfsp.vnfs_marksystem = 0;
    vfsp.vnfs_rdev = attr->rdev;
    vfsp.vnfs_filesize = np->n_size;
    vfsp.vnfs_cnp = cnp;
    vfsp.vnfs_flags = (cnp && (cnp->cn_flags & MAKEENTRY)) ? 0 : VNFS_NOCACHE;

    vnode_t vp = NULLVP;
    int err = vnode_create(VNCREATE_FLAVOR, VCREATESIZE, &vfsp, &vp);
    if (err != 0) {
        lck_mtx_free(np->n_lock, g_vfs_lck_grp);
        _FREE(np, M_TEMP);
        return err;
    }

    np->n_vp = vp;
    np->n_vid = vnode_vid(vp);

    lck_mtx_lock(fmp->m_lock);
    np->n_hash_next = fmp->m_hash[bkt];
    fmp->m_hash[bkt] = np;
    lck_mtx_unlock(fmp->m_lock);

    *vpp = vp;
    return 0;
}

static int
efuse_ensure_open(struct efuse_node *np, uint32_t want_flags, vfs_context_t ctx)
{
    int is_dir = (np->n_type == VDIR);
    int need_write = ((want_flags & O_ACCMODE) == O_WRONLY ||
                      (want_flags & O_ACCMODE) == O_RDWR);

    lck_mtx_lock(np->n_lock);
    if (np->n_has_fh) {
        int cur_write = ((np->n_open_flags & O_ACCMODE) == O_WRONLY ||
                         (np->n_open_flags & O_ACCMODE) == O_RDWR);
        if (!need_write || cur_write || is_dir) {
            lck_mtx_unlock(np->n_lock);
            return 0;
        }
        uint64_t old_fh = np->n_fh;
        np->n_has_fh = 0;
        np->n_fh = 0;
        lck_mtx_unlock(np->n_lock);
        struct fuse_release_in ri;
        bzero(&ri, sizeof(ri));
        ri.fh = old_fh;
        efuse_call(np->n_mp, ctx, is_dir ? FUSE_RELEASEDIR : FUSE_RELEASE,
                   np->n_nodeid, &ri, sizeof(ri), NULL, 0, NULL);
        lck_mtx_lock(np->n_lock);
    }

    uint32_t oflags = is_dir ? O_RDONLY : (need_write ? O_RDWR : O_RDONLY);
    lck_mtx_unlock(np->n_lock);

    struct fuse_open_in oi;
    struct fuse_open_out oo;
    bzero(&oi, sizeof(oi));
    bzero(&oo, sizeof(oo));
    oi.flags = oflags;

    uint32_t got = 0;
    int err = efuse_call(np->n_mp, ctx, is_dir ? FUSE_OPENDIR : FUSE_OPEN,
                         np->n_nodeid, &oi, sizeof(oi), &oo, sizeof(oo), &got);
    if (err == ENOSYS) {
        /* Daemon does not require open/opendir */
        err = 0;
        oo.fh = 0;
    }
    if (err == 0) {
        lck_mtx_lock(np->n_lock);
        if (!np->n_has_fh) {
            np->n_fh = oo.fh;
            np->n_has_fh = 1;
            np->n_open_flags = oflags;
        }
        lck_mtx_unlock(np->n_lock);
    }
    return err;
}

/* =========================================================================
 * VFS Operations
 * ========================================================================= */

static int
efuse_vfs_mount(mount_t mp, vnode_t devvp, user_addr_t data, vfs_context_t ctx)
{
#pragma unused(devvp, ctx)
    struct edenfuse_mount_args args;
    bzero(&args, sizeof(args));

    if (data == USER_ADDR_NULL) {
        return EINVAL;
    }
    int err = copyin(data, &args, sizeof(args));
    if (err != 0) {
        return err;
    }
    if (args.magic != EDENFUSE_MOUNT_MAGIC) {
        return EINVAL;
    }
    args.fsname[EDENFUSE_FSNAME_MAX - 1] = '\0';
    if (args.fsname[0] == '\0') {
        strlcpy(args.fsname, "edenfuse", sizeof(args.fsname));
    }

    int minor_unit = args.minor;
    if (minor_unit < 0 && args.fd >= 0) {
        vnode_t fvp = NULLVP;
        if (file_vnode(args.fd, &fvp) == 0 && fvp != NULLVP) {
            minor_unit = minor(vnode_specrdev(fvp));
            file_drop(args.fd);
        }
    }
    if (minor_unit < 0 || minor_unit >= EDENFUSE_MAX_DEVS) {
        return EINVAL;
    }

    struct edenfuse_dev *dev = edenfuse_dev_attach(minor_unit);
    if (!dev) {
        return ENODEV;
    }

    struct efuse_mount *fmp = _MALLOC(sizeof(*fmp), M_TEMP, M_WAITOK | M_ZERO);
    if (!fmp) {
        edenfuse_dev_detach(dev, 0);
        return ENOMEM;
    }

    fmp->m_mp = mp;
    fmp->m_dev = dev;
    strlcpy(fmp->m_fsname, args.fsname, sizeof(fmp->m_fsname));
    fmp->m_rdonly = (vfs_flags(mp) & MNT_RDONLY) ? 1 : 0;
    fmp->m_max_read = (args.max_read >= 4096 && args.max_read <= 131072) ? args.max_read : EFUSE_IO_CHUNK;
    fmp->m_max_write = (args.max_write >= 4096 && args.max_write <= 131072) ? args.max_write : EFUSE_IO_CHUNK;
    fmp->m_lock = lck_mtx_alloc_init(g_vfs_lck_grp, g_vfs_lck_attr);

    vfs_setfsprivate(mp, fmp);
    vfs_getnewfsid(mp);

    struct vfsstatfs *sfs = vfs_statfs(mp);
    strlcpy(sfs->f_fstypename, "fuse", sizeof(sfs->f_fstypename));
    strlcpy(sfs->f_mntfromname, fmp->m_fsname, sizeof(sfs->f_mntfromname));
    sfs->f_bsize = 4096;
    sfs->f_iosize = EFUSE_IO_CHUNK;

    printf("EdenFUSE: mounted '%s' on /dev/fuse minor=%d\n", fmp->m_fsname, minor_unit);
    return 0;
}

static int
efuse_vfs_start(mount_t mp, int flags, vfs_context_t ctx)
{
#pragma unused(mp, flags, ctx)
    return 0;
}

static int
efuse_vfs_unmount(mount_t mp, int mntflags, vfs_context_t ctx)
{
    struct efuse_mount *fmp = (struct efuse_mount *)vfs_fsprivate(mp);
    if (!fmp) return 0;

    fmp->m_unmounting = 1;
    int flags = (mntflags & MNT_FORCE) ? FORCECLOSE : 0;
    int err = vflush(mp, NULLVP, flags);
    if (err != 0) {
        fmp->m_unmounting = 0;
        return err;
    }

    /* Send FUSE_DESTROY if daemon is still alive, then signal EOF so daemon exits */
    if (!edenfuse_dev_is_dead(fmp->m_dev)) {
        (void)efuse_call(fmp, ctx, FUSE_DESTROY, 0, NULL, 0, NULL, 0, NULL);
    }

    edenfuse_dev_detach(fmp->m_dev, 1);
    vfs_setfsprivate(mp, NULL);
    lck_mtx_free(fmp->m_lock, g_vfs_lck_grp);
    _FREE(fmp, M_TEMP);
    printf("EdenFUSE: unmounted cleanly\n");
    return 0;
}

static int
efuse_vfs_root(mount_t mp, vnode_t *vpp, vfs_context_t ctx)
{
    struct efuse_mount *fmp = (struct efuse_mount *)vfs_fsprivate(mp);
    if (!fmp) return EIO;

    struct fuse_getattr_in gi;
    struct fuse_attr_out ao;
    bzero(&gi, sizeof(gi));
    bzero(&ao, sizeof(ao));
    uint32_t got = 0;

    int err = efuse_call(fmp, ctx, FUSE_GETATTR, FUSE_ROOT_ID,
                         &gi, sizeof(gi), &ao, sizeof(ao), &got);
    if (err != 0) {
        return err;
    }
    if ((ao.attr.mode & S_IFMT) == 0) {
        ao.attr.mode = S_IFDIR | 0755;
    }
    if (ao.attr.ino == 0) {
        ao.attr.ino = FUSE_ROOT_ID;
    }

    return efuse_vget(fmp, FUSE_ROOT_ID, &ao.attr, NULLVP, NULL, 1,
                      0, 0, 0, vpp);
}

static int
efuse_vfs_getattr(mount_t mp, struct vfs_attr *vfa, vfs_context_t ctx)
{
    struct efuse_mount *fmp = (struct efuse_mount *)vfs_fsprivate(mp);
    if (!fmp) return EIO;

    struct fuse_statfs_out sfo;
    bzero(&sfo, sizeof(sfo));
    uint32_t got = 0;
    if (efuse_call(fmp, ctx, FUSE_STATFS, FUSE_ROOT_ID, NULL, 0,
                   &sfo, sizeof(sfo), &got) != 0) {
        sfo.st.bsize = 4096;
        sfo.st.blocks = 65536;
        sfo.st.bfree = 32768;
        sfo.st.bavail = 32768;
        sfo.st.files = 16384;
        sfo.st.ffree = 8192;
    }

    uint32_t bsize = sfo.st.bsize ? sfo.st.bsize : 4096;
    VFSATTR_RETURN(vfa, f_bsize, bsize);
    VFSATTR_RETURN(vfa, f_iosize, EFUSE_IO_CHUNK);
    VFSATTR_RETURN(vfa, f_blocks, sfo.st.blocks);
    VFSATTR_RETURN(vfa, f_bfree, sfo.st.bfree);
    VFSATTR_RETURN(vfa, f_bavail, sfo.st.bavail);
    VFSATTR_RETURN(vfa, f_bused, sfo.st.blocks >= sfo.st.bfree ? (sfo.st.blocks - sfo.st.bfree) : 0);
    VFSATTR_RETURN(vfa, f_files, sfo.st.files);
    VFSATTR_RETURN(vfa, f_ffree, sfo.st.ffree);
    VFSATTR_RETURN(vfa, f_fsid, vfs_statfs(mp)->f_fsid);

    if (VFSATTR_IS_ACTIVE(vfa, f_capabilities)) {
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_FORMAT] =
            VOL_CAP_FMT_SYMBOLICLINKS |
            VOL_CAP_FMT_HARDLINKS |
            VOL_CAP_FMT_CASE_SENSITIVE |
            VOL_CAP_FMT_CASE_PRESERVING |
            VOL_CAP_FMT_FAST_STATFS |
            VOL_CAP_FMT_2TB_FILESIZE;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_INTERFACES] =
            VOL_CAP_INT_ATTRLIST | VOL_CAP_INT_READDIRATTR | VOL_CAP_INT_EXTENDED_ATTR;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_RESERVED1] = 0;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_RESERVED2] = 0;

        vfa->f_capabilities.valid[VOL_CAPABILITIES_FORMAT] =
            vfa->f_capabilities.capabilities[VOL_CAPABILITIES_FORMAT];
        vfa->f_capabilities.valid[VOL_CAPABILITIES_INTERFACES] =
            vfa->f_capabilities.capabilities[VOL_CAPABILITIES_INTERFACES];
        vfa->f_capabilities.valid[VOL_CAPABILITIES_RESERVED1] = 0;
        vfa->f_capabilities.valid[VOL_CAPABILITIES_RESERVED2] = 0;
        VFSATTR_SET_SUPPORTED(vfa, f_capabilities);
    }

    if (VFSATTR_IS_ACTIVE(vfa, f_attributes)) {
        bzero(&vfa->f_attributes, sizeof(vfa->f_attributes));
        VFSATTR_SET_SUPPORTED(vfa, f_attributes);
    }

    if (VFSATTR_IS_ACTIVE(vfa, f_vol_name)) {
        strlcpy(vfa->f_vol_name, fmp->m_fsname, MAXPATHLEN);
        VFSATTR_SET_SUPPORTED(vfa, f_vol_name);
    }
    return 0;
}

static int
efuse_vfs_sync(mount_t mp, int waitfor, vfs_context_t ctx)
{
#pragma unused(mp, waitfor, ctx)
    return 0;
}

static struct vfsops efuse_vfsops = {
    .vfs_mount   = efuse_vfs_mount,
    .vfs_start   = efuse_vfs_start,
    .vfs_unmount = efuse_vfs_unmount,
    .vfs_root    = efuse_vfs_root,
    .vfs_getattr = efuse_vfs_getattr,
    .vfs_sync    = efuse_vfs_sync,
};

/* =========================================================================
 * Vnode Operations
 * ========================================================================= */

static int
efuse_vnop_lookup(struct vnop_lookup_args *ap)
{
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_mount *fmp = dnp->n_mp;

    *vpp = NULLVP;
    if (vnode_vtype(dvp) != VDIR) return ENOTDIR;

    int cerr = cache_lookup(dvp, vpp, cnp);
    if (cerr == -1) return 0;
    if (cerr == ENOENT) {
        if ((cnp->cn_nameiop == CREATE || cnp->cn_nameiop == RENAME) &&
            (cnp->cn_flags & ISLASTCN)) {
            return EJUSTRETURN;
        }
        return ENOENT;
    }

    if (cnp->cn_namelen == 1 && cnp->cn_nameptr[0] == '.') {
        int err = vnode_get(dvp);
        if (err == 0) *vpp = dvp;
        return err;
    }
    if (cnp->cn_flags & ISDOTDOT) {
        vnode_t pvp = vnode_getparent(dvp);
        if (pvp != NULLVP) {
            *vpp = pvp;
            return 0;
        }
        int err = vnode_get(dvp);
        if (err == 0) *vpp = dvp;
        return err;
    }

    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;
    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    struct fuse_entry_out eo;
    bzero(&eo, sizeof(eo));
    uint32_t got = 0;
    int err = efuse_call(fmp, ap->a_context, FUSE_LOOKUP, dnp->n_nodeid,
                         name, (uint32_t)cnp->cn_namelen + 1,
                         &eo, sizeof(eo), &got);
    if (err != 0) {
        if (err == ENOENT) {
            if ((cnp->cn_flags & MAKEENTRY) &&
                cnp->cn_nameiop != CREATE && cnp->cn_nameiop != RENAME) {
                cache_enter(dvp, NULLVP, cnp);
            }
            if ((cnp->cn_nameiop == CREATE || cnp->cn_nameiop == RENAME) &&
                (cnp->cn_flags & ISLASTCN)) {
                return EJUSTRETURN;
            }
        }
        return err;
    }

    err = efuse_vget(fmp, eo.nodeid, &eo.attr, dvp, cnp, 0,
                     0, 0, 0, vpp);
    if (err == 0 && (cnp->cn_flags & MAKEENTRY)) {
        cache_enter(dvp, *vpp, cnp);
    }
    return err;
}

static int
efuse_vnop_getattr(struct vnop_getattr_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct vnode_attr *vap = ap->a_vap;
    struct efuse_node *np = vnode_to_efuse(vp);

    struct fuse_getattr_in gi;
    struct fuse_attr_out ao;
    bzero(&gi, sizeof(gi));
    bzero(&ao, sizeof(ao));
    uint32_t got = 0;

    int err = efuse_call(np->n_mp, ap->a_context, FUSE_GETATTR, np->n_nodeid,
                         &gi, sizeof(gi), &ao, sizeof(ao), &got);
    if (err != 0) return err;

    if (np->n_type == VREG) {
        np->n_size = (off_t)ao.attr.size;
        if (ubc_getsize(vp) != (off_t)ao.attr.size) {
            ubc_setsize(vp, (off_t)ao.attr.size);
        }
    }

    VATTR_RETURN(vap, va_type, np->n_type);
    VATTR_RETURN(vap, va_mode, (mode_t)(ao.attr.mode & 07777));
    VATTR_RETURN(vap, va_nlink, ao.attr.nlink ? ao.attr.nlink : 1);
    VATTR_RETURN(vap, va_uid, ao.attr.uid);
    VATTR_RETURN(vap, va_gid, ao.attr.gid);
    VATTR_RETURN(vap, va_fsid, vfs_statfs(np->n_mp->m_mp)->f_fsid.val[0]);
    VATTR_RETURN(vap, va_fileid, ao.attr.ino ? ao.attr.ino : np->n_ino);
    VATTR_RETURN(vap, va_data_size, ao.attr.size);
    VATTR_RETURN(vap, va_data_alloc, ao.attr.blocks ? ao.attr.blocks * 512ULL : ao.attr.size);
    VATTR_RETURN(vap, va_iosize, ao.attr.blksize ? ao.attr.blksize : EFUSE_IO_CHUNK);
    VATTR_RETURN(vap, va_flags, 0);
    VATTR_RETURN(vap, va_gen, 0);

    struct timespec ts;
    ts.tv_sec = (time_t)ao.attr.atime; ts.tv_nsec = (long)ao.attr.atimensec;
    VATTR_RETURN(vap, va_access_time, ts);
    ts.tv_sec = (time_t)ao.attr.mtime; ts.tv_nsec = (long)ao.attr.mtimensec;
    VATTR_RETURN(vap, va_modify_time, ts);
    ts.tv_sec = (time_t)ao.attr.ctime; ts.tv_nsec = (long)ao.attr.ctimensec;
    VATTR_RETURN(vap, va_change_time, ts);
    VATTR_RETURN(vap, va_create_time, ts);
    return 0;
}

static int
efuse_vnop_setattr(struct vnop_setattr_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct vnode_attr *vap = ap->a_vap;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (np->n_mp->m_rdonly) return EROFS;

    struct fuse_setattr_in si;
    struct fuse_attr_out ao;
    bzero(&si, sizeof(si));
    bzero(&ao, sizeof(ao));

    if (VATTR_IS_ACTIVE(vap, va_mode)) {
        si.valid |= FATTR_MODE;
        si.mode = efuse_vtype_to_ifmt(np->n_type) | (vap->va_mode & 07777);
    }
    if (VATTR_IS_ACTIVE(vap, va_uid)) {
        si.valid |= FATTR_UID;
        si.uid = vap->va_uid;
    }
    if (VATTR_IS_ACTIVE(vap, va_gid)) {
        si.valid |= FATTR_GID;
        si.gid = vap->va_gid;
    }
    if (VATTR_IS_ACTIVE(vap, va_data_size)) {
        si.valid |= FATTR_SIZE;
        si.size = vap->va_data_size;
        if (np->n_type == VREG) {
            off_t cur = ubc_getsize(vp);
            if (cur > 0) ubc_msync(vp, 0, cur, NULL, UBC_PUSHDIRTY | UBC_SYNC);
        }
    }
    if (VATTR_IS_ACTIVE(vap, va_access_time)) {
        si.valid |= FATTR_ATIME;
        si.atime = (uint64_t)vap->va_access_time.tv_sec;
        si.atimensec = (uint32_t)vap->va_access_time.tv_nsec;
    }
    if (VATTR_IS_ACTIVE(vap, va_modify_time)) {
        si.valid |= FATTR_MTIME;
        si.mtime = (uint64_t)vap->va_modify_time.tv_sec;
        si.mtimensec = (uint32_t)vap->va_modify_time.tv_nsec;
    }
    if (si.valid == 0) return 0;

    uint32_t got = 0;
    int err = efuse_call(np->n_mp, ap->a_context, FUSE_SETATTR, np->n_nodeid,
                         &si, sizeof(si), &ao, sizeof(ao), &got);
    if (err != 0) return err;

    if (si.valid & FATTR_SIZE) {
        np->n_size = (off_t)si.size;
        if (np->n_type == VREG) ubc_setsize(vp, (off_t)si.size);
    }
    if (si.valid & FATTR_MODE)  VATTR_SET_SUPPORTED(vap, va_mode);
    if (si.valid & FATTR_UID)   VATTR_SET_SUPPORTED(vap, va_uid);
    if (si.valid & FATTR_GID)   VATTR_SET_SUPPORTED(vap, va_gid);
    if (si.valid & FATTR_SIZE)  VATTR_SET_SUPPORTED(vap, va_data_size);
    if (si.valid & FATTR_ATIME) VATTR_SET_SUPPORTED(vap, va_access_time);
    if (si.valid & FATTR_MTIME) VATTR_SET_SUPPORTED(vap, va_modify_time);

    uint32_t ev = VNODE_EVENT_ATTRIB | ((si.valid & FATTR_SIZE) ? VNODE_EVENT_WRITE : 0);
    vnode_notify(vp, ev, NULL);
    add_fsevent(FSE_STAT_CHANGED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    return 0;
}

static int
efuse_vnop_open(struct vnop_open_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);
    if ((ap->a_mode & FWRITE) && np->n_mp->m_rdonly) return EROFS;

    uint32_t oflags = (ap->a_mode & FWRITE) ? O_RDWR : O_RDONLY;
    int err = efuse_ensure_open(np, oflags, ap->a_context);
    if (err != 0) return err;

    lck_mtx_lock(np->n_lock);
    np->n_open_count++;
    lck_mtx_unlock(np->n_lock);
    return 0;
}

static int
efuse_vnop_close(struct vnop_close_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);

    if (np->n_type == VREG && (ap->a_fflag & FWRITE)) {
        off_t sz = ubc_getsize(vp);
        if (sz > 0) ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
    }

    int do_rel = 0;
    uint64_t fh = 0;
    lck_mtx_lock(np->n_lock);
    if (np->n_open_count > 0) np->n_open_count--;
    if (np->n_open_count == 0 && np->n_mmapped == 0 && np->n_has_fh) {
        fh = np->n_fh;
        np->n_has_fh = 0;
        np->n_fh = 0;
        do_rel = 1;
    }
    lck_mtx_unlock(np->n_lock);

    if (do_rel) {
        struct fuse_release_in ri;
        bzero(&ri, sizeof(ri));
        ri.fh = fh;
        (void)efuse_call(np->n_mp, ap->a_context,
                         (np->n_type == VDIR) ? FUSE_RELEASEDIR : FUSE_RELEASE,
                         np->n_nodeid, &ri, sizeof(ri), NULL, 0, NULL);
    }
    return 0;
}

static int
efuse_vnop_read(struct vnop_read_args *ap)
{
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct efuse_node *np = vnode_to_efuse(vp);

    if (np->n_type != VREG) return EISDIR;
    user_ssize_t resid = uio_resid(uio);
    if (resid <= 0) return 0;
    off_t start_off = uio_offset(uio);
    if (start_off < 0) return EINVAL;

    off_t pstart = start_off & ~(off_t)0x3fff;
    off_t pend   = (start_off + (off_t)resid + 0x3fff) & ~(off_t)0x3fff;
    ubc_msync(vp, pstart, pend, NULL, UBC_PUSHDIRTY | UBC_SYNC);

    int err = efuse_ensure_open(np, O_RDONLY, ap->a_context);
    if (err != 0) return err;

    uint32_t chunk_cap = np->n_mp->m_max_read;
    if ((user_ssize_t)chunk_cap > resid) chunk_cap = (uint32_t)resid;
    uint8_t *kbuf = _MALLOC(chunk_cap, M_TEMP, M_WAITOK);
    if (!kbuf) return ENOMEM;

    while (uio_resid(uio) > 0) {
        struct fuse_read_in ri;
        bzero(&ri, sizeof(ri));
        ri.fh = np->n_fh;
        ri.offset = (uint64_t)uio_offset(uio);
        ri.size = (uio_resid(uio) < (user_ssize_t)chunk_cap) ? (uint32_t)uio_resid(uio) : chunk_cap;
        uint32_t got = 0;
        err = efuse_call(np->n_mp, ap->a_context, FUSE_READ, np->n_nodeid,
                         &ri, sizeof(ri), kbuf, ri.size, &got);
        if (err != 0 || got == 0) break;
        err = uiomove((caddr_t)kbuf, (int)got, uio);
        if (err != 0 || got < ri.size) break;
    }

    _FREE(kbuf, M_TEMP);
    return err;
}

static int
efuse_vnop_write(struct vnop_write_args *ap)
{
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct efuse_node *np = vnode_to_efuse(vp);

    if (np->n_mp->m_rdonly) return EROFS;
    if (np->n_type != VREG) return EISDIR;
    user_ssize_t resid = uio_resid(uio);
    if (resid <= 0) return 0;

    if (ap->a_ioflag & IO_APPEND) {
        struct fuse_getattr_in gi;
        struct fuse_attr_out ao;
        bzero(&gi, sizeof(gi));
        bzero(&ao, sizeof(ao));
        uint32_t got = 0;
        int gerr = efuse_call(np->n_mp, ap->a_context, FUSE_GETATTR, np->n_nodeid,
                              &gi, sizeof(gi), &ao, sizeof(ao), &got);
        if (gerr != 0) return gerr;
        uio_setoffset(uio, (off_t)ao.attr.size);
    }

    off_t start_off = uio_offset(uio);
    if (start_off < 0) return EINVAL;

    off_t pstart = start_off & ~(off_t)0x3fff;
    off_t pend   = (start_off + (off_t)resid + 0x3fff) & ~(off_t)0x3fff;
    ubc_msync(vp, pstart, pend, NULL, UBC_PUSHDIRTY | UBC_SYNC);

    int err = efuse_ensure_open(np, O_RDWR, ap->a_context);
    if (err != 0) return err;

    uint32_t max_w = edenfuse_dev_max_write(np->n_mp->m_dev);
    if (max_w > np->n_mp->m_max_write) max_w = np->n_mp->m_max_write;
    if ((user_ssize_t)max_w > resid) max_w = (uint32_t)resid;

    uint8_t *in_buf = _MALLOC(sizeof(struct fuse_write_in) + max_w, M_TEMP, M_WAITOK);
    if (!in_buf) return ENOMEM;

    off_t old_size = ubc_getsize(vp);
    off_t max_end = old_size;

    while (uio_resid(uio) > 0) {
        uint64_t off = (uint64_t)uio_offset(uio);
        uint32_t want = (uio_resid(uio) < (user_ssize_t)max_w) ? (uint32_t)uio_resid(uio) : max_w;
        struct fuse_write_in *wi = (struct fuse_write_in *)in_buf;
        bzero(wi, sizeof(*wi));
        wi->fh = np->n_fh;
        wi->offset = off;
        wi->size = want;
        err = uiomove((caddr_t)(in_buf + sizeof(*wi)), (int)want, uio);
        if (err != 0) break;

        struct fuse_write_out wo;
        bzero(&wo, sizeof(wo));
        uint32_t got = 0;
        err = efuse_call(np->n_mp, ap->a_context, FUSE_WRITE, np->n_nodeid,
                         in_buf, (uint32_t)(sizeof(*wi) + want), &wo, sizeof(wo), &got);
        if (err != 0) break;

        if ((off_t)(off + wo.size) > max_end) max_end = (off_t)(off + wo.size);
        if (wo.size < want) {
            uio_setoffset(uio, (off_t)(off + wo.size));
            uio_setresid(uio, uio_resid(uio) + (user_ssize_t)(want - wo.size));
            break;
        }
    }

    _FREE(in_buf, M_TEMP);

    if (max_end > old_size) {
        np->n_size = max_end;
        ubc_setsize(vp, max_end);
    }
    ubc_msync(vp, pstart, pend, NULL, UBC_INVALIDATE | UBC_SYNC);

    if (err == 0) {
        uint32_t ev = VNODE_EVENT_WRITE | ((max_end > old_size) ? VNODE_EVENT_EXTEND : 0);
        vnode_notify(vp, ev, NULL);
        add_fsevent(FSE_CONTENT_MODIFIED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

/* =========================================================================
 * UBC mmap / pagein / pageout
 * ========================================================================= */

static int
efuse_vnop_mmap(struct vnop_mmap_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (!np || np->n_type != VREG) return EINVAL;

    uint32_t oflags = (ap->a_fflags & PROT_WRITE) ? O_RDWR : O_RDONLY;
    int err = efuse_ensure_open(np, oflags, ap->a_context);
    if (err != 0) return err;

    lck_mtx_lock(np->n_lock);
    np->n_mmapped++;
    lck_mtx_unlock(np->n_lock);
    return 0;
}

static int
efuse_vnop_mnomap(struct vnop_mnomap_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (!np) return 0;

    if (np->n_type == VREG) {
        off_t sz = ubc_getsize(vp);
        if (sz > 0) ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
    }
    lck_mtx_lock(np->n_lock);
    if (np->n_mmapped > 0) np->n_mmapped--;
    lck_mtx_unlock(np->n_lock);
    return 0;
}

static int
efuse_vnop_pagein(struct vnop_pagein_args *ap)
{
    vnode_t vp = ap->a_vp;
    upl_t pl = ap->a_pl;
    upl_offset_t pl_off = ap->a_pl_offset;
    off_t f_off = ap->a_f_offset;
    size_t size = ap->a_size;
    int nocommit = (ap->a_flags & UPL_NOCOMMIT) ? 1 : 0;
    struct efuse_node *np = vnode_to_efuse(vp);

    if (!np || np->n_type != VREG) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY);
        return EINVAL;
    }

    int err = efuse_ensure_open(np, O_RDONLY, ap->a_context);
    if (err != 0) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
        return err;
    }

    vm_offset_t kva = 0;
    if (ubc_upl_map(pl, &kva) != KERN_SUCCESS || kva == 0) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
        return EIO;
    }

    uint8_t *dst = (uint8_t *)(kva + pl_off);
    size_t done = 0;
    while (done < size) {
        struct fuse_read_in ri;
        bzero(&ri, sizeof(ri));
        ri.fh = np->n_fh;
        ri.offset = (uint64_t)(f_off + (off_t)done);
        ri.size = (uint32_t)((size - done > EFUSE_IO_CHUNK) ? EFUSE_IO_CHUNK : (size - done));
        uint32_t got = 0;
        err = efuse_call(np->n_mp, ap->a_context, FUSE_READ, np->n_nodeid,
                         &ri, sizeof(ri), dst + done, ri.size, &got);
        if (err != 0) break;
        done += got;
        if (got < ri.size) {
            bzero(dst + done, size - done);
            done = size;
            break;
        }
    }

    ubc_upl_unmap(pl);

    if (!nocommit) {
        if (err != 0) {
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
        } else {
            ubc_upl_commit_range(pl, pl_off, (upl_size_t)size, UPL_COMMIT_FREE_ON_EMPTY);
        }
    }
    return err;
}

static int
efuse_vnop_pageout(struct vnop_pageout_args *ap)
{
    vnode_t vp = ap->a_vp;
    upl_t pl = ap->a_pl;
    upl_offset_t pl_off = ap->a_pl_offset;
    off_t f_off = ap->a_f_offset;
    size_t size = ap->a_size;
    int nocommit = (ap->a_flags & UPL_NOCOMMIT) ? 1 : 0;
    struct efuse_node *np = vnode_to_efuse(vp);

    if (!np || np->n_type != VREG || np->n_mp->m_rdonly) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY);
        return (np && np->n_mp->m_rdonly) ? EROFS : EINVAL;
    }

    int err = efuse_ensure_open(np, O_RDWR, ap->a_context);
    if (err != 0) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
        return err;
    }

    off_t fsize = ubc_getsize(vp);
    size_t to_write = 0;
    if (f_off < fsize) {
        off_t avail = fsize - f_off;
        to_write = ((size_t)avail < size) ? (size_t)avail : size;
    }

    if (to_write > 0) {
        vm_offset_t kva = 0;
        if (ubc_upl_map(pl, &kva) != KERN_SUCCESS || kva == 0) {
            if (!nocommit && pl)
                ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
            return EIO;
        }
        uint32_t max_w = edenfuse_dev_max_write(np->n_mp->m_dev);
        uint8_t *in_buf = _MALLOC(sizeof(struct fuse_write_in) + max_w, M_TEMP, M_WAITOK);
        if (!in_buf) {
            ubc_upl_unmap(pl);
            if (!nocommit && pl)
                ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
            return ENOMEM;
        }
        const uint8_t *src = (const uint8_t *)(kva + pl_off);
        size_t done = 0;
        while (done < to_write) {
            uint32_t want = (uint32_t)((to_write - done > max_w) ? max_w : (to_write - done));
            struct fuse_write_in *wi = (struct fuse_write_in *)in_buf;
            bzero(wi, sizeof(*wi));
            wi->fh = np->n_fh;
            wi->offset = (uint64_t)(f_off + (off_t)done);
            wi->size = want;
            bcopy(src + done, in_buf + sizeof(*wi), want);

            struct fuse_write_out wo;
            bzero(&wo, sizeof(wo));
            uint32_t got = 0;
            err = efuse_call(np->n_mp, ap->a_context, FUSE_WRITE, np->n_nodeid,
                             in_buf, (uint32_t)(sizeof(*wi) + want), &wo, sizeof(wo), &got);
            if (err != 0) break;
            done += wo.size;
            if (wo.size < want) break;
        }
        _FREE(in_buf, M_TEMP);
        ubc_upl_unmap(pl);
    }

    if (!nocommit) {
        if (err != 0) {
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
        } else {
            ubc_upl_commit_range(pl, pl_off, (upl_size_t)size, UPL_COMMIT_FREE_ON_EMPTY);
        }
    }
    return err;
}

/* =========================================================================
 * Directory Operations (readdir + getattrlistbulk)
 * ========================================================================= */

static int
efuse_vnop_readdir(struct vnop_readdir_args *ap)
{
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct efuse_node *np = vnode_to_efuse(vp);

    if (np->n_type != VDIR) return ENOTDIR;
    if (ap->a_eofflag) *ap->a_eofflag = 0;
    if (ap->a_numdirent) *ap->a_numdirent = 0;

    int err = efuse_ensure_open(np, O_RDONLY, ap->a_context);
    if (err != 0) return err;

    const uint32_t rbuf_sz = 32768;
    uint8_t *rbuf = _MALLOC(rbuf_sz, M_TEMP, M_WAITOK);
    if (!rbuf) return ENOMEM;

    int total = 0;
    int extended = (ap->a_flags & VNODE_READDIR_EXTENDED) ? 1 : 0;

    while (uio_resid(uio) > 0) {
        struct fuse_read_in ri;
        bzero(&ri, sizeof(ri));
        ri.fh = np->n_fh;
        ri.offset = (uint64_t)uio_offset(uio);
        ri.size = rbuf_sz;
        uint32_t got = 0;
        err = efuse_call(np->n_mp, ap->a_context, FUSE_READDIR, np->n_nodeid,
                         &ri, sizeof(ri), rbuf, rbuf_sz, &got);
        if (err != 0) break;
        if (got == 0) {
            if (ap->a_eofflag) *ap->a_eofflag = 1;
            break;
        }

        uint32_t pos = 0;
        int out_of_space = 0;
        while (pos + FUSE_NAME_OFFSET <= got) {
            const struct fuse_dirent *fde = (const struct fuse_dirent *)(rbuf + pos);
            uint32_t ent_sz = (uint32_t)FUSE_DIRENT_SIZE(fde);
            if (pos + FUSE_NAME_OFFSET + fde->namelen > got) break;
            uint16_t nlen = (fde->namelen > 255) ? 255 : (uint16_t)fde->namelen;

            if (extended) {
                struct direntry de;
                bzero(&de, sizeof(de));
                size_t reclen = (offsetof(struct direntry, d_name) + nlen + 1 + 7) & ~7u;
                if (uio_resid(uio) < (user_ssize_t)reclen) {
                    out_of_space = 1;
                    break;
                }
                de.d_ino = fde->ino;
                de.d_seekoff = fde->off;
                de.d_reclen = (uint16_t)reclen;
                de.d_namlen = nlen;
                de.d_type = (uint8_t)fde->type;
                bcopy(fde->name, de.d_name, nlen);
                de.d_name[nlen] = '\0';
                err = uiomove((caddr_t)&de, (int)reclen, uio);
                if (err != 0) { out_of_space = 1; break; }
            } else {
                struct dirent de;
                bzero(&de, sizeof(de));
                size_t reclen = (offsetof(struct dirent, d_name) + nlen + 1 + 3) & ~3u;
                if (uio_resid(uio) < (user_ssize_t)reclen) {
                    out_of_space = 1;
                    break;
                }
                de.d_fileno = (uint32_t)fde->ino;
                de.d_reclen = (uint16_t)reclen;
                de.d_type = (uint8_t)fde->type;
                de.d_namlen = (uint8_t)nlen;
                bcopy(fde->name, de.d_name, nlen);
                de.d_name[nlen] = '\0';
                err = uiomove((caddr_t)&de, (int)reclen, uio);
                if (err != 0) { out_of_space = 1; break; }
            }
            uio_setoffset(uio, (off_t)fde->off);
            total++;
            pos += ent_sz;
        }
        if (out_of_space || err != 0) break;
    }

    if (ap->a_numdirent) *ap->a_numdirent = total;
    _FREE(rbuf, M_TEMP);
    return err;
}

static int
efuse_vnop_getattrlistbulk(struct vnop_getattrlistbulk_args *ap)
{
    vnode_t dvp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_mount *fmp = dnp->n_mp;

    if (dnp->n_type != VDIR) return ENOTDIR;
    if (ap->a_eofflag) *ap->a_eofflag = 0;
    if (ap->a_actualcount) *ap->a_actualcount = 0;

    int err = efuse_ensure_open(dnp, O_RDONLY, ap->a_context);
    if (err != 0) return err;

    const uint32_t rbuf_sz = 32768;
    uint8_t *rbuf = _MALLOC(rbuf_sz, M_TEMP, M_WAITOK);
    if (!rbuf) return ENOMEM;

    int actual = 0;
    int use_plus = (edenfuse_dev_init_flags(fmp->m_dev) & FUSE_DO_READDIRPLUS) ? 1 : 0;
    uint32_t fsid0 = (uint32_t)vfs_statfs(fmp->m_mp)->f_fsid.val[0];

    while (uio_resid(uio) > 0) {
        struct fuse_read_in ri;
        bzero(&ri, sizeof(ri));
        ri.fh = dnp->n_fh;
        ri.offset = (uint64_t)uio_offset(uio);
        ri.size = rbuf_sz;
        uint32_t got = 0;
        err = efuse_call(fmp, ap->a_context,
                         use_plus ? FUSE_READDIRPLUS : FUSE_READDIR,
                         dnp->n_nodeid, &ri, sizeof(ri), rbuf, rbuf_sz, &got);
        if (err == ENOSYS && use_plus) {
            use_plus = 0;
            continue;
        }
        if (err != 0) break;
        if (got == 0) {
            if (ap->a_eofflag) *ap->a_eofflag = 1;
            break;
        }

        uint32_t pos = 0;
        int out_of_space = 0;
        while (pos < got) {
            char namebuf[256];
            uint64_t ent_ino = 0, ent_off = 0;
            uint32_t ent_type = DT_REG;
            struct fuse_attr fattr;
            int has_attr = 0;

            if (use_plus) {
                if (pos + FUSE_NAME_OFFSET_DIRENTPLUS > got) break;
                const struct fuse_direntplus *dp = (const struct fuse_direntplus *)(rbuf + pos);
                uint32_t esz = (uint32_t)FUSE_DIRENTPLUS_SIZE(dp);
                if (pos + FUSE_NAME_OFFSET_DIRENTPLUS + dp->dirent.namelen > got) break;
                uint16_t nlen = (dp->dirent.namelen > 255) ? 255 : (uint16_t)dp->dirent.namelen;
                bcopy(dp->dirent.name, namebuf, nlen);
                namebuf[nlen] = '\0';
                ent_ino = dp->dirent.ino;
                ent_off = dp->dirent.off;
                ent_type = dp->dirent.type;
                fattr = dp->entry_out.attr;
                has_attr = 1;
                if (dp->entry_out.nodeid != 0 && dp->entry_out.nodeid != FUSE_ROOT_ID) {
                    struct fuse_forget_in fi = { .nlookup = 1 };
                    (void)edenfuse_send_oneway(fmp->m_dev, FUSE_FORGET, dp->entry_out.nodeid, &fi, sizeof(fi));
                }
                pos += esz;
            } else {
                if (pos + FUSE_NAME_OFFSET > got) break;
                const struct fuse_dirent *de = (const struct fuse_dirent *)(rbuf + pos);
                uint32_t esz = (uint32_t)FUSE_DIRENT_SIZE(de);
                if (pos + FUSE_NAME_OFFSET + de->namelen > got) break;
                uint16_t nlen = (de->namelen > 255) ? 255 : (uint16_t)de->namelen;
                bcopy(de->name, namebuf, nlen);
                namebuf[nlen] = '\0';
                ent_ino = de->ino;
                ent_off = de->off;
                ent_type = de->type;
                pos += esz;
            }

            if ((namebuf[0] == '.' && namebuf[1] == '\0') ||
                (namebuf[0] == '.' && namebuf[1] == '.' && namebuf[2] == '\0')) {
                uio_setoffset(uio, (off_t)ent_off);
                continue;
            }

            struct vnode_attr va;
            VATTR_INIT(&va);
            enum vtype vt = has_attr ? efuse_mode_to_vtype(fattr.mode) : efuse_dtype_to_vtype(ent_type);
            va.va_name = namebuf;
            VATTR_SET_SUPPORTED(&va, va_name);
            VATTR_RETURN(&va, va_type, vt);
            VATTR_RETURN(&va, va_objtype, vt);
            VATTR_RETURN(&va, va_fsid, fsid0);
            VATTR_RETURN(&va, va_fileid, (has_attr && fattr.ino) ? fattr.ino : ent_ino);
            VATTR_RETURN(&va, va_parentid, dnp->n_ino);
            VATTR_RETURN(&va, va_flags, 0);
            VATTR_RETURN(&va, va_gen, 0);

            if (has_attr) {
                VATTR_RETURN(&va, va_mode, (mode_t)(fattr.mode & 07777));
                VATTR_RETURN(&va, va_nlink, fattr.nlink ? fattr.nlink : 1);
                VATTR_RETURN(&va, va_uid, fattr.uid);
                VATTR_RETURN(&va, va_gid, fattr.gid);
                VATTR_RETURN(&va, va_data_size, fattr.size);
                VATTR_RETURN(&va, va_data_alloc, fattr.blocks ? fattr.blocks * 512ULL : fattr.size);
                struct timespec ts;
                ts.tv_sec = (time_t)fattr.mtime; ts.tv_nsec = (long)fattr.mtimensec;
                VATTR_RETURN(&va, va_modify_time, ts);
            }

            int perr = vfs_attr_pack_ext(fmp->m_mp, NULLVP, uio, ap->a_alist,
                                         ap->a_options, &va, NULL, ap->a_context);
            if (perr == ERANGE || perr == ENOSPC) {
                out_of_space = 1;
                if (actual == 0) err = ERANGE;
                break;
            }
            if (perr != 0) { err = perr; out_of_space = 1; break; }

            uio_setoffset(uio, (off_t)ent_off);
            actual++;
        }
        if (out_of_space || err != 0) break;
    }

    if (ap->a_actualcount) *ap->a_actualcount = actual;
    _FREE(rbuf, M_TEMP);
    return err;
}

/* =========================================================================
 * Namespace Mutating Operations
 * ========================================================================= */

static int
efuse_vnop_create(struct vnop_create_args *ap)
{
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct vnode_attr *vap = ap->a_vap;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_mount *fmp = dnp->n_mp;

    *vpp = NULLVP;
    if (fmp->m_rdonly) return EROFS;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    uint8_t in_buf[sizeof(struct fuse_create_in) + 256];
    struct fuse_create_in *ci = (struct fuse_create_in *)in_buf;
    bzero(ci, sizeof(*ci));
    ci->flags = O_RDWR | O_CREAT | O_EXCL;
    ci->mode  = S_IFREG | (VATTR_IS_ACTIVE(vap, va_mode) ? (vap->va_mode & 07777) : 0644);
    bcopy(cnp->cn_nameptr, in_buf + sizeof(*ci), (size_t)cnp->cn_namelen);
    in_buf[sizeof(*ci) + cnp->cn_namelen] = '\0';

    struct {
        struct fuse_entry_out eo;
        struct fuse_open_out  oo;
    } resp;
    bzero(&resp, sizeof(resp));
    uint32_t got = 0;

    int err = efuse_call(fmp, ap->a_context, FUSE_CREATE, dnp->n_nodeid,
                         in_buf, (uint32_t)(sizeof(*ci) + cnp->cn_namelen + 1),
                         &resp, sizeof(resp), &got);
    if (err != 0) return err;

    cache_purge_negatives(dvp);
    err = efuse_vget(fmp, resp.eo.nodeid, &resp.eo.attr, dvp, cnp, 0,
                     1, resp.oo.fh, O_RDWR, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_remove(struct vnop_remove_args *ap)
{
    vnode_t dvp = ap->a_dvp;
    vnode_t vp = ap->a_vp;
    struct componentname *cnp = ap->a_cnp;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_node *np = vnode_to_efuse(vp);
    struct efuse_mount *fmp = dnp->n_mp;

    if (fmp->m_rdonly) return EROFS;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    int err = efuse_call(fmp, ap->a_context, FUSE_UNLINK, dnp->n_nodeid,
                         name, (uint32_t)cnp->cn_namelen + 1, NULL, 0, NULL);
    if (err == 0) {
        cache_purge(vp);
        if (np) {
            lck_mtx_lock(fmp->m_lock);
            np->n_unlinked = 1;
            lck_mtx_unlock(fmp->m_lock);
        }
        vnode_notify(vp, VNODE_EVENT_DELETE, NULL);
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_DELETE, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_mkdir(struct vnop_mkdir_args *ap)
{
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct vnode_attr *vap = ap->a_vap;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_mount *fmp = dnp->n_mp;

    *vpp = NULLVP;
    if (fmp->m_rdonly) return EROFS;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    uint8_t in_buf[sizeof(struct fuse_mkdir_in) + 256];
    struct fuse_mkdir_in *mi = (struct fuse_mkdir_in *)in_buf;
    mi->mode = VATTR_IS_ACTIVE(vap, va_mode) ? (vap->va_mode & 07777) : 0755;
    mi->umask = 0;
    bcopy(cnp->cn_nameptr, in_buf + sizeof(*mi), (size_t)cnp->cn_namelen);
    in_buf[sizeof(*mi) + cnp->cn_namelen] = '\0';

    struct fuse_entry_out eo;
    bzero(&eo, sizeof(eo));
    uint32_t got = 0;
    int err = efuse_call(fmp, ap->a_context, FUSE_MKDIR, dnp->n_nodeid,
                         in_buf, (uint32_t)(sizeof(*mi) + cnp->cn_namelen + 1),
                         &eo, sizeof(eo), &got);
    if (err != 0) return err;

    cache_purge_negatives(dvp);
    err = efuse_vget(fmp, eo.nodeid, &eo.attr, dvp, cnp, 0,
                     0, 0, 0, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_DIR, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_rmdir(struct vnop_rmdir_args *ap)
{
    vnode_t dvp = ap->a_dvp;
    vnode_t vp = ap->a_vp;
    struct componentname *cnp = ap->a_cnp;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_node *np = vnode_to_efuse(vp);
    struct efuse_mount *fmp = dnp->n_mp;

    if (fmp->m_rdonly) return EROFS;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    int err = efuse_call(fmp, ap->a_context, FUSE_RMDIR, dnp->n_nodeid,
                         name, (uint32_t)cnp->cn_namelen + 1, NULL, 0, NULL);
    if (err == 0) {
        cache_purge(vp);
        if (np) {
            lck_mtx_lock(fmp->m_lock);
            np->n_unlinked = 1;
            lck_mtx_unlock(fmp->m_lock);
        }
        vnode_notify(vp, VNODE_EVENT_DELETE, NULL);
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_DELETE, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_rename(struct vnop_rename_args *ap)
{
    vnode_t fdvp = ap->a_fdvp;
    vnode_t fvp = ap->a_fvp;
    vnode_t tdvp = ap->a_tdvp;
    vnode_t tvp = ap->a_tvp;
    struct componentname *fcnp = ap->a_fcnp;
    struct componentname *tcnp = ap->a_tcnp;
    struct efuse_node *fdnp = vnode_to_efuse(fdvp);
    struct efuse_node *tdnp = vnode_to_efuse(tdvp);
    struct efuse_mount *fmp = fdnp->n_mp;

    if (fmp->m_rdonly) return EROFS;
    if (vnode_mount(fdvp) != vnode_mount(tdvp)) return EXDEV;
    if (fcnp->cn_namelen >= 256 || tcnp->cn_namelen >= 256) return ENAMETOOLONG;

    uint8_t in_buf[sizeof(struct fuse_rename_in) + 520];
    struct fuse_rename_in *ri = (struct fuse_rename_in *)in_buf;
    ri->newdir = tdnp->n_nodeid;
    size_t olen = (size_t)fcnp->cn_namelen + 1;
    size_t nlen = (size_t)tcnp->cn_namelen + 1;
    bcopy(fcnp->cn_nameptr, in_buf + sizeof(*ri), fcnp->cn_namelen);
    in_buf[sizeof(*ri) + fcnp->cn_namelen] = '\0';
    bcopy(tcnp->cn_nameptr, in_buf + sizeof(*ri) + olen, tcnp->cn_namelen);
    in_buf[sizeof(*ri) + olen + tcnp->cn_namelen] = '\0';

    int err = efuse_call(fmp, ap->a_context, FUSE_RENAME, fdnp->n_nodeid,
                         in_buf, (uint32_t)(sizeof(*ri) + olen + nlen), NULL, 0, NULL);
    if (err == 0) {
        cache_purge(fvp);
        cache_purge_negatives(tdvp);
        if (tvp != NULLVP) {
            cache_purge(tvp);
            struct efuse_node *tnp = vnode_to_efuse(tvp);
            if (tnp) {
                lck_mtx_lock(fmp->m_lock);
                tnp->n_unlinked = 1;
                lck_mtx_unlock(fmp->m_lock);
            }
            vnode_notify(tvp, VNODE_EVENT_DELETE, NULL);
        }
        vnode_update_identity(fvp, tdvp, tcnp->cn_nameptr, (int)tcnp->cn_namelen,
                              tcnp->cn_hash, VNODE_UPDATE_PARENT | VNODE_UPDATE_NAME);
        vnode_notify(fvp, VNODE_EVENT_RENAME, NULL);
        vnode_notify(fdvp, VNODE_EVENT_WRITE, NULL);
        if (tdvp != fdvp) vnode_notify(tdvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_RENAME, ap->a_context, FSE_ARG_VNODE, fvp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_symlink(struct vnop_symlink_args *ap)
{
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_mount *fmp = dnp->n_mp;

    *vpp = NULLVP;
    if (fmp->m_rdonly) return EROFS;
    size_t nlen = (size_t)cnp->cn_namelen + 1;
    size_t tlen = strlen(ap->a_target) + 1;
    if (nlen + tlen > 1536) return ENAMETOOLONG;

    uint8_t *in_buf = _MALLOC(nlen + tlen, M_TEMP, M_WAITOK);
    if (!in_buf) return ENOMEM;
    bcopy(cnp->cn_nameptr, in_buf, cnp->cn_namelen);
    in_buf[cnp->cn_namelen] = '\0';
    bcopy(ap->a_target, in_buf + nlen, tlen);

    struct fuse_entry_out eo;
    bzero(&eo, sizeof(eo));
    uint32_t got = 0;
    int err = efuse_call(fmp, ap->a_context, FUSE_SYMLINK, dnp->n_nodeid,
                         in_buf, (uint32_t)(nlen + tlen), &eo, sizeof(eo), &got);
    _FREE(in_buf, M_TEMP);
    if (err != 0) return err;

    cache_purge_negatives(dvp);
    err = efuse_vget(fmp, eo.nodeid, &eo.attr, dvp, cnp, 0, 0, 0, 0, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_readlink(struct vnop_readlink_args *ap)
{
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (np->n_type != VLNK) return EINVAL;

    char *buf = _MALLOC(PATH_MAX, M_TEMP, M_WAITOK);
    if (!buf) return ENOMEM;
    uint32_t got = 0;
    int err = efuse_call(np->n_mp, ap->a_context, FUSE_READLINK, np->n_nodeid,
                         NULL, 0, buf, PATH_MAX, &got);
    if (err == 0 && got > 0) {
        err = uiomove(buf, (int)got, uio);
    }
    _FREE(buf, M_TEMP);
    return err;
}

static int
efuse_vnop_link(struct vnop_link_args *ap)
{
    vnode_t vp = ap->a_vp;
    vnode_t tdvp = ap->a_tdvp;
    struct componentname *cnp = ap->a_cnp;
    struct efuse_node *np = vnode_to_efuse(vp);
    struct efuse_node *tdnp = vnode_to_efuse(tdvp);
    struct efuse_mount *fmp = tdnp->n_mp;

    if (fmp->m_rdonly) return EROFS;
    if (vnode_mount(vp) != vnode_mount(tdvp)) return EXDEV;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    uint8_t in_buf[sizeof(struct fuse_link_in) + 256];
    struct fuse_link_in *li = (struct fuse_link_in *)in_buf;
    li->oldnodeid = np->n_nodeid;
    bcopy(cnp->cn_nameptr, in_buf + sizeof(*li), cnp->cn_namelen);
    in_buf[sizeof(*li) + cnp->cn_namelen] = '\0';

    struct fuse_entry_out eo;
    bzero(&eo, sizeof(eo));
    uint32_t got = 0;
    int err = efuse_call(fmp, ap->a_context, FUSE_LINK, tdnp->n_nodeid,
                         in_buf, (uint32_t)(sizeof(*li) + cnp->cn_namelen + 1),
                         &eo, sizeof(eo), &got);
    if (err == 0) {
        lck_mtx_lock(np->n_lock);
        np->n_nlookup++;
        lck_mtx_unlock(np->n_lock);
        cache_purge_negatives(tdvp);
        vnode_notify(vp, VNODE_EVENT_LINK, NULL);
        vnode_notify(tdvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_mknod(struct vnop_mknod_args *ap)
{
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct vnode_attr *vap = ap->a_vap;
    struct efuse_node *dnp = vnode_to_efuse(dvp);
    struct efuse_mount *fmp = dnp->n_mp;

    *vpp = NULLVP;
    if (fmp->m_rdonly) return EROFS;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    uint8_t in_buf[sizeof(struct fuse_mknod_in) + 256];
    struct fuse_mknod_in *mi = (struct fuse_mknod_in *)in_buf;
    bzero(mi, sizeof(*mi));
    mi->mode = efuse_vtype_to_ifmt(vap->va_type) |
               (VATTR_IS_ACTIVE(vap, va_mode) ? (vap->va_mode & 07777) : 0644);
    mi->rdev = VATTR_IS_ACTIVE(vap, va_rdev) ? (uint32_t)vap->va_rdev : 0;
    bcopy(cnp->cn_nameptr, in_buf + sizeof(*mi), cnp->cn_namelen);
    in_buf[sizeof(*mi) + cnp->cn_namelen] = '\0';

    struct fuse_entry_out eo;
    bzero(&eo, sizeof(eo));
    uint32_t got = 0;
    int err = efuse_call(fmp, ap->a_context, FUSE_MKNOD, dnp->n_nodeid,
                         in_buf, (uint32_t)(sizeof(*mi) + cnp->cn_namelen + 1),
                         &eo, sizeof(eo), &got);
    if (err != 0) return err;

    cache_purge_negatives(dvp);
    err = efuse_vget(fmp, eo.nodeid, &eo.attr, dvp, cnp, 0, 0, 0, 0, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
}

/* =========================================================================
 * Extended Attributes
 * ========================================================================= */

static int
efuse_vnop_getxattr(struct vnop_getxattr_args *ap)
{
    vnode_t vp = ap->a_vp;
    const char *name = ap->a_name;
    uio_t uio = ap->a_uio;
    size_t *sizep = ap->a_size;
    struct efuse_node *np = vnode_to_efuse(vp);

    size_t nlen = strlen(name) + 1;
    if (nlen > 256) return ENAMETOOLONG;

    uint8_t in_buf[sizeof(struct fuse_getxattr_in) + 256];
    struct fuse_getxattr_in *gi = (struct fuse_getxattr_in *)in_buf;
    gi->size = uio ? (uint32_t)uio_resid(uio) : 0;
    gi->padding = 0;
    bcopy(name, in_buf + sizeof(*gi), nlen);

    if (!uio) {
        struct fuse_getxattr_out go;
        bzero(&go, sizeof(go));
        uint32_t got = 0;
        int err = efuse_call(np->n_mp, ap->a_context, FUSE_GETXATTR, np->n_nodeid,
                             in_buf, (uint32_t)(sizeof(*gi) + nlen), &go, sizeof(go), &got);
        if (err == 0 && sizep) *sizep = go.size;
        return err;
    }

    uint32_t cap = (gi->size > 65536u) ? 65536u : gi->size;
    uint8_t *kbuf = cap ? _MALLOC(cap, M_TEMP, M_WAITOK) : NULL;
    if (cap && !kbuf) return ENOMEM;

    uint32_t got = 0;
    int err = efuse_call(np->n_mp, ap->a_context, FUSE_GETXATTR, np->n_nodeid,
                         in_buf, (uint32_t)(sizeof(*gi) + nlen), kbuf, cap, &got);
    if (err == 0 && got > 0) {
        err = uiomove((caddr_t)kbuf, (int)got, uio);
    }
    if (kbuf) _FREE(kbuf, M_TEMP);
    return err;
}

static int
efuse_vnop_setxattr(struct vnop_setxattr_args *ap)
{
    vnode_t vp = ap->a_vp;
    const char *name = ap->a_name;
    uio_t uio = ap->a_uio;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (np->n_mp->m_rdonly) return EROFS;

    size_t nlen = strlen(name) + 1;
    size_t vlen = uio ? (size_t)uio_resid(uio) : 0;
    if (nlen > 256 || vlen > 65536u) return E2BIG;

    uint32_t total = (uint32_t)(sizeof(struct fuse_setxattr_in) + nlen + vlen);
    uint8_t *in_buf = _MALLOC(total, M_TEMP, M_WAITOK);
    if (!in_buf) return ENOMEM;

    struct fuse_setxattr_in *si = (struct fuse_setxattr_in *)in_buf;
    si->size = (uint32_t)vlen;
    si->flags = (uint32_t)ap->a_options;
    bcopy(name, in_buf + sizeof(*si), nlen);
    if (vlen > 0) {
        int uerr = uiomove((caddr_t)(in_buf + sizeof(*si) + nlen), (int)vlen, uio);
        if (uerr != 0) { _FREE(in_buf, M_TEMP); return uerr; }
    }

    int err = efuse_call(np->n_mp, ap->a_context, FUSE_SETXATTR, np->n_nodeid,
                         in_buf, total, NULL, 0, NULL);
    _FREE(in_buf, M_TEMP);
    if (err == 0) {
        vnode_notify(vp, VNODE_EVENT_ATTRIB, NULL);
        add_fsevent(FSE_XATTR_MODIFIED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_removexattr(struct vnop_removexattr_args *ap)
{
    vnode_t vp = ap->a_vp;
    const char *name = ap->a_name;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (np->n_mp->m_rdonly) return EROFS;

    int err = efuse_call(np->n_mp, ap->a_context, FUSE_REMOVEXATTR, np->n_nodeid,
                         name, (uint32_t)strlen(name) + 1, NULL, 0, NULL);
    if (err == 0) {
        vnode_notify(vp, VNODE_EVENT_ATTRIB, NULL);
        add_fsevent(FSE_XATTR_REMOVED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

static int
efuse_vnop_listxattr(struct vnop_listxattr_args *ap)
{
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    size_t *sizep = ap->a_size;
    struct efuse_node *np = vnode_to_efuse(vp);

    struct fuse_getxattr_in gi;
    gi.size = uio ? (uint32_t)uio_resid(uio) : 0;
    gi.padding = 0;

    if (!uio) {
        struct fuse_getxattr_out go;
        bzero(&go, sizeof(go));
        uint32_t got = 0;
        int err = efuse_call(np->n_mp, ap->a_context, FUSE_LISTXATTR, np->n_nodeid,
                             &gi, sizeof(gi), &go, sizeof(go), &got);
        if (err == 0 && sizep) *sizep = go.size;
        return err;
    }

    uint32_t cap = (gi.size > 65536u) ? 65536u : gi.size;
    uint8_t *kbuf = cap ? _MALLOC(cap, M_TEMP, M_WAITOK) : NULL;
    if (cap && !kbuf) return ENOMEM;

    uint32_t got = 0;
    int err = efuse_call(np->n_mp, ap->a_context, FUSE_LISTXATTR, np->n_nodeid,
                         &gi, sizeof(gi), kbuf, cap, &got);
    if (err == 0 && got > 0) {
        err = uiomove((caddr_t)kbuf, (int)got, uio);
    }
    if (kbuf) _FREE(kbuf, M_TEMP);
    return err;
}

/* =========================================================================
 * Sync, Ioctl, kqueue, Lifecycle, Pathconf
 * ========================================================================= */

static int
efuse_vnop_fsync(struct vnop_fsync_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);

    if (np->n_type == VREG) {
        off_t sz = ubc_getsize(vp);
        if (sz > 0) ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
    }

    struct fuse_fsync_in fi;
    bzero(&fi, sizeof(fi));
    fi.fh = np->n_fh;
    int err = efuse_call(np->n_mp, ap->a_context, FUSE_FSYNC, np->n_nodeid,
                         &fi, sizeof(fi), NULL, 0, NULL);
    return (err == ENOSYS) ? 0 : err;
}

static int
efuse_vnop_ioctl(struct vnop_ioctl_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);

    switch (ap->a_command) {
    case F_FULLFSYNC:
    case F_BARRIERFSYNC: {
        if (np->n_type == VREG) {
            off_t sz = ubc_getsize(vp);
            if (sz > 0) ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
        }
        struct fuse_fsync_in fi;
        bzero(&fi, sizeof(fi));
        fi.fh = np->n_fh;
        int err = efuse_call(np->n_mp, ap->a_context, FUSE_FSYNC, np->n_nodeid,
                             &fi, sizeof(fi), NULL, 0, NULL);
        return (err == ENOSYS) ? 0 : err;
    }
    default:
        return ENOTTY;
    }
}

static int
efuse_vnop_kqfilt_add(struct vnop_kqfilt_add_args *ap)
{
#pragma unused(ap)
    return 0;
}

static int
efuse_vnop_inactive(struct vnop_inactive_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (!np) return 0;

    if (np->n_type == VREG && !edenfuse_dev_is_dead(np->n_mp->m_dev)) {
        off_t sz = ubc_getsize(vp);
        if (sz > 0) ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
    }

    int do_rel = 0;
    uint64_t fh = 0;
    lck_mtx_lock(np->n_lock);
    if (np->n_has_fh && np->n_open_count == 0 && np->n_mmapped == 0) {
        fh = np->n_fh;
        np->n_has_fh = 0;
        np->n_fh = 0;
        do_rel = 1;
    }
    lck_mtx_unlock(np->n_lock);

    if (do_rel && !edenfuse_dev_is_dead(np->n_mp->m_dev)) {
        struct fuse_release_in ri;
        bzero(&ri, sizeof(ri));
        ri.fh = fh;
        (void)efuse_call(np->n_mp, ap->a_context,
                         (np->n_type == VDIR) ? FUSE_RELEASEDIR : FUSE_RELEASE,
                         np->n_nodeid, &ri, sizeof(ri), NULL, 0, NULL);
    }

    if (np->n_unlinked) {
        vnode_recycle(vp);
    }
    return 0;
}

static int
efuse_vnop_reclaim(struct vnop_reclaim_args *ap)
{
    vnode_t vp = ap->a_vp;
    struct efuse_node *np = vnode_to_efuse(vp);
    if (!np) return 0;

    struct efuse_mount *fmp = np->n_mp;
    uint32_t bkt = efuse_hash_bucket(np->n_nodeid);

    cache_purge(vp);

    lck_mtx_lock(fmp->m_lock);
    struct efuse_node **pp = &fmp->m_hash[bkt];
    while (*pp) {
        if (*pp == np) {
            *pp = np->n_hash_next;
            break;
        }
        pp = &(*pp)->n_hash_next;
    }
    lck_mtx_unlock(fmp->m_lock);

    vnode_clearfsnode(vp);

    if (!edenfuse_dev_is_dead(fmp->m_dev)) {
        if (np->n_has_fh) {
            struct fuse_release_in ri;
            bzero(&ri, sizeof(ri));
            ri.fh = np->n_fh;
            (void)efuse_call(fmp, ap->a_context,
                             (np->n_type == VDIR) ? FUSE_RELEASEDIR : FUSE_RELEASE,
                             np->n_nodeid, &ri, sizeof(ri), NULL, 0, NULL);
        }
        if (!np->n_is_root && np->n_nlookup > 0) {
            struct fuse_forget_in fi = { .nlookup = np->n_nlookup };
            (void)edenfuse_send_oneway(fmp->m_dev, FUSE_FORGET, np->n_nodeid, &fi, sizeof(fi));
        }
    }

    lck_mtx_free(np->n_lock, g_vfs_lck_grp);
    _FREE(np, M_TEMP);
    return 0;
}

static int
efuse_vnop_pathconf(struct vnop_pathconf_args *ap)
{
    switch (ap->a_name) {
    case _PC_LINK_MAX:        *ap->a_retval = 32767; return 0;
    case _PC_NAME_MAX:        *ap->a_retval = 255; return 0;
    case _PC_PATH_MAX:        *ap->a_retval = PATH_MAX; return 0;
    case _PC_CHOWN_RESTRICTED:*ap->a_retval = 1; return 0;
    case _PC_NO_TRUNC:        *ap->a_retval = 1; return 0;
    case _PC_CASE_SENSITIVE:  *ap->a_retval = 1; return 0;
    case _PC_CASE_PRESERVING: *ap->a_retval = 1; return 0;
    default:                  return EINVAL;
    }
}

typedef int vnop_t(void *);

int (**efuse_vnodeop_p)(void *);
static struct vnodeopv_entry_desc efuse_vnodeop_entries[] = {
    { &vnop_default_desc,         (vnop_t *)vn_default_error },
    { &vnop_lookup_desc,          (vnop_t *)efuse_vnop_lookup },
    { &vnop_getattr_desc,         (vnop_t *)efuse_vnop_getattr },
    { &vnop_setattr_desc,         (vnop_t *)efuse_vnop_setattr },
    { &vnop_open_desc,            (vnop_t *)efuse_vnop_open },
    { &vnop_close_desc,           (vnop_t *)efuse_vnop_close },
    { &vnop_read_desc,            (vnop_t *)efuse_vnop_read },
    { &vnop_write_desc,           (vnop_t *)efuse_vnop_write },
    { &vnop_mmap_desc,            (vnop_t *)efuse_vnop_mmap },
    { &vnop_mnomap_desc,          (vnop_t *)efuse_vnop_mnomap },
    { &vnop_pagein_desc,          (vnop_t *)efuse_vnop_pagein },
    { &vnop_pageout_desc,         (vnop_t *)efuse_vnop_pageout },
    { &vnop_readdir_desc,         (vnop_t *)efuse_vnop_readdir },
    { &vnop_getattrlistbulk_desc, (vnop_t *)efuse_vnop_getattrlistbulk },
    { &vnop_create_desc,          (vnop_t *)efuse_vnop_create },
    { &vnop_remove_desc,          (vnop_t *)efuse_vnop_remove },
    { &vnop_mkdir_desc,           (vnop_t *)efuse_vnop_mkdir },
    { &vnop_rmdir_desc,           (vnop_t *)efuse_vnop_rmdir },
    { &vnop_rename_desc,          (vnop_t *)efuse_vnop_rename },
    { &vnop_symlink_desc,         (vnop_t *)efuse_vnop_symlink },
    { &vnop_readlink_desc,        (vnop_t *)efuse_vnop_readlink },
    { &vnop_link_desc,            (vnop_t *)efuse_vnop_link },
    { &vnop_mknod_desc,           (vnop_t *)efuse_vnop_mknod },
    { &vnop_getxattr_desc,        (vnop_t *)efuse_vnop_getxattr },
    { &vnop_setxattr_desc,        (vnop_t *)efuse_vnop_setxattr },
    { &vnop_removexattr_desc,     (vnop_t *)efuse_vnop_removexattr },
    { &vnop_listxattr_desc,       (vnop_t *)efuse_vnop_listxattr },
    { &vnop_fsync_desc,           (vnop_t *)efuse_vnop_fsync },
    { &vnop_ioctl_desc,           (vnop_t *)efuse_vnop_ioctl },
    { &vnop_kqfilt_add_desc,      (vnop_t *)efuse_vnop_kqfilt_add },
    { &vnop_inactive_desc,        (vnop_t *)efuse_vnop_inactive },
    { &vnop_reclaim_desc,         (vnop_t *)efuse_vnop_reclaim },
    { &vnop_pathconf_desc,        (vnop_t *)efuse_vnop_pathconf },
    { NULL, NULL }
};

struct vnodeopv_desc efuse_vnodeop_opv_desc = {
    &efuse_vnodeop_p,
    efuse_vnodeop_entries
};

static struct vnodeopv_desc *efuse_vnodeop_opv_desc_list[1] = {
    &efuse_vnodeop_opv_desc
};

int
edenfuse_vfs_register(void)
{
    if (g_vfs_registered) return 0;

    g_vfs_lck_grp_attr = lck_grp_attr_alloc_init();
    g_vfs_lck_grp = lck_grp_alloc_init("org.edenos.edenfuse.vfs", g_vfs_lck_grp_attr);
    g_vfs_lck_attr = lck_attr_alloc_init();

    struct vfs_fsentry vfe;
    bzero(&vfe, sizeof(vfe));
    vfe.vfe_vfsops = &efuse_vfsops;
    vfe.vfe_vopcnt = 1;
    vfe.vfe_opvdescs = efuse_vnodeop_opv_desc_list;
    strlcpy(vfe.vfe_fsname, "fuse", sizeof(vfe.vfe_fsname));
    vfe.vfe_flags = VFS_TBLTHREADSAFE | VFS_TBLNOTYPENUM | VFS_TBLLOCALVOL |
                    VFS_TBLGENERICMNTARGS | VFS_TBL64BITREADY | VFS_TBLREADDIR_EXTENDED;

    int err = vfs_fsadd(&vfe, &g_vfs_table);
    if (err != 0) {
        printf("EdenFUSE: vfs_fsadd failed (%d)\n", err);
        lck_attr_free(g_vfs_lck_attr);
        lck_grp_free(g_vfs_lck_grp);
        lck_grp_attr_free(g_vfs_lck_grp_attr);
        g_vfs_lck_attr = NULL;
        g_vfs_lck_grp = NULL;
        g_vfs_lck_grp_attr = NULL;
        return err;
    }

    g_vfs_registered = 1;
    printf("EdenFUSE: registered VFS filesystem 'fuse'\n");
    return 0;
}

void
edenfuse_vfs_unregister(void)
{
    if (!g_vfs_registered) return;
    if (g_vfs_table) {
        vfs_fsremove(g_vfs_table);
        g_vfs_table = NULL;
    }
    if (g_vfs_lck_attr) { lck_attr_free(g_vfs_lck_attr); g_vfs_lck_attr = NULL; }
    if (g_vfs_lck_grp)  { lck_grp_free(g_vfs_lck_grp); g_vfs_lck_grp = NULL; }
    if (g_vfs_lck_grp_attr) { lck_grp_attr_free(g_vfs_lck_grp_attr); g_vfs_lck_grp_attr = NULL; }
    g_vfs_registered = 0;
}
