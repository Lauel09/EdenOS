/*
 * virtiofs_vfs.c - XNU VFS filesystem layer for IOVirtIOFS.
 *
 * Registers the "virtiofs" filesystem with XNU VFS and dispatches all
 * vnode operations (lookup, getattr, setattr, open, close, read, write,
 * readdir, create, remove, mkdir, rmdir, rename, fsync, inactive,
 * reclaim, pathconf) to the IOVirtIOFS driver bridge.
 *
 * SPDX-License-Identifier: MPL-2.0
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
#include <kern/locks.h>
#include <libkern/libkern.h>

#include "IOVirtIOFS.h"

#define VIRTIOFS_IO_CHUNK 65536u

struct virtiofs_mount;

struct virtiofs_node {
    struct virtiofs_mount *n_mp;
    uint64_t               n_id;         /* Backend nodeid (FUSE) or fid (9P) */
    uint64_t               n_ino;
    enum vtype             n_type;
    vnode_t                n_vp;
    uint32_t               n_vid;
    int                    n_is_root;
    int                    n_unlinked;
    int                    n_open_count;
    int                    n_has_fh;
    uint64_t               n_fh;
    uint32_t               n_open_flags;
    lck_mtx_t             *n_lock;
    struct virtiofs_node  *n_next;
};

struct virtiofs_mount {
    mount_t                m_mp;
    virtiofs_dev_t         m_dev;
    char                   m_tag[VIRTIOFS_TAG_MAX];
    int                    m_rdonly;
    lck_mtx_t             *m_lock;
    struct virtiofs_node  *m_nodes;
    struct virtiofs_node  *m_root;
};

static lck_grp_t    *g_vfs_lck_grp = NULL;
static lck_grp_attr_t *g_vfs_lck_grp_attr = NULL;
static lck_attr_t   *g_vfs_lck_attr = NULL;
static vfstable_t    g_vfs_table = NULL;
static int           g_vfs_registered = 0;

extern int (**virtiofs_vnodeop_p)(void *);
extern struct vnodeopv_desc virtiofs_vnodeop_opv_desc;

static enum vtype mode_to_vtype(uint32_t mode) {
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

static uint32_t vtype_to_ifmt(enum vtype vt) {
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

static struct virtiofs_node *vnode_to_vnode_data(vnode_t vp) {
    return (struct virtiofs_node *)vnode_fsnode(vp);
}

/*
 * Find or create a vnode for (node_id, attr).
 * If an active vnode with matching inode already exists, reuse it and
 * release the newly-walked node_id (unless it's the same node_id).
 */
static int virtiofs_vget_node(struct virtiofs_mount *vmp,
                              uint64_t node_id,
                              const struct virtiofs_attr *attr,
                              vnode_t dvp,
                              struct componentname *cnp,
                              int is_root,
                              int have_fh,
                              uint64_t fh,
                              uint32_t open_flags,
                              vnode_t *vpp) {
    *vpp = NULL;

retry:
    lck_mtx_lock(vmp->m_lock);
    for (struct virtiofs_node *np = vmp->m_nodes; np != NULL; np = np->n_next) {
        if (!np->n_unlinked && np->n_ino == attr->ino && np->n_vp != NULL) {
            vnode_t vp = np->n_vp;
            uint32_t vid = np->n_vid;
            lck_mtx_unlock(vmp->m_lock);

            if (vnode_getwithvid(vp, vid) == 0) {
                if (node_id != np->n_id) {
                    virtiofs_op_forget(vmp->m_dev, node_id);
                }
                if (have_fh) {
                    lck_mtx_lock(np->n_lock);
                    if (!np->n_has_fh) {
                        np->n_fh = fh;
                        np->n_has_fh = 1;
                        np->n_open_flags = open_flags;
                    } else {
                        virtiofs_op_close(vmp->m_dev, node_id,
                                          (np->n_type == VDIR), fh);
                    }
                    lck_mtx_unlock(np->n_lock);
                }
                *vpp = vp;
                return 0;
            }
            goto retry;
        }
    }
    lck_mtx_unlock(vmp->m_lock);

    struct virtiofs_node *np = _MALLOC(sizeof(*np), M_TEMP, M_WAITOK | M_ZERO);
    if (!np) {
        if (have_fh) {
            virtiofs_op_close(vmp->m_dev, node_id,
                              (mode_to_vtype(attr->mode) == VDIR), fh);
        }
        return ENOMEM;
    }

    np->n_mp = vmp;
    np->n_id = node_id;
    np->n_ino = attr->ino ? attr->ino : node_id;
    np->n_type = mode_to_vtype(attr->mode);
    np->n_is_root = is_root;
    np->n_has_fh = have_fh;
    np->n_fh = fh;
    np->n_open_flags = open_flags;
    np->n_lock = lck_mtx_alloc_init(g_vfs_lck_grp, g_vfs_lck_attr);

    struct vnode_fsparam vfsp;
    bzero(&vfsp, sizeof(vfsp));
    vfsp.vnfs_mp = vmp->m_mp;
    vfsp.vnfs_vtype = np->n_type;
    vfsp.vnfs_str = "virtiofs";
    vfsp.vnfs_dvp = dvp;
    vfsp.vnfs_fsnode = np;
    vfsp.vnfs_vops = virtiofs_vnodeop_p;
    vfsp.vnfs_markroot = is_root ? 1 : 0;
    vfsp.vnfs_marksystem = 0;
    vfsp.vnfs_rdev = 0;
    vfsp.vnfs_filesize = (np->n_type == VREG) ? (off_t)attr->size : 0;
    vfsp.vnfs_cnp = cnp;
    vfsp.vnfs_flags = VNFS_NOCACHE | VNFS_CANTCACHE;

    vnode_t vp = NULL;
    int err = vnode_create(VNCREATE_FLAVOR, VCREATESIZE, &vfsp, &vp);
    if (err != 0) {
        if (have_fh) {
            virtiofs_op_close(vmp->m_dev, node_id, (np->n_type == VDIR), fh);
        }
        lck_mtx_free(np->n_lock, g_vfs_lck_grp);
        _FREE(np, M_TEMP);
        return err;
    }

    np->n_vp = vp;
    np->n_vid = vnode_vid(vp);

    lck_mtx_lock(vmp->m_lock);
    np->n_next = vmp->m_nodes;
    vmp->m_nodes = np;
    lck_mtx_unlock(vmp->m_lock);

    *vpp = vp;
    return 0;
}

/* =========================================================================
 * VFS Operations
 * ========================================================================= */

static int virtiofs_vfs_mount(mount_t mp, vnode_t devvp, user_addr_t data,
                              vfs_context_t ctx) {
#pragma unused(devvp, ctx)
    struct virtiofs_mount_args args;
    bzero(&args, sizeof(args));

    if (data == USER_ADDR_NULL) {
        return EINVAL;
    }
    int err = copyin(data, &args, sizeof(args));
    if (err != 0) {
        return err;
    }
    if (args.magic != VIRTIOFS_MOUNT_MAGIC) {
        return EINVAL;
    }
    args.tag[VIRTIOFS_TAG_MAX - 1] = '\0';
    if (args.tag[0] == '\0') {
        return EINVAL;
    }

    virtiofs_dev_t dev = virtiofs_dev_find(args.tag);
    if (!dev) {
        printf("virtiofs: no device matching tag '%s'\n", args.tag);
        return ENODEV;
    }

    struct virtiofs_mount *vmp = _MALLOC(sizeof(*vmp), M_TEMP, M_WAITOK | M_ZERO);
    if (!vmp) {
        virtiofs_dev_release(dev);
        return ENOMEM;
    }

    vmp->m_mp = mp;
    vmp->m_dev = dev;
    strlcpy(vmp->m_tag, virtiofs_dev_tag(dev), sizeof(vmp->m_tag));
    vmp->m_rdonly = (vfs_flags(mp) & MNT_RDONLY) ? 1 : 0;
    vmp->m_lock = lck_mtx_alloc_init(g_vfs_lck_grp, g_vfs_lck_attr);

    vfs_setfsprivate(mp, vmp);
    vfs_getnewfsid(mp);

    struct vfsstatfs *sfs = vfs_statfs(mp);
    strlcpy(sfs->f_fstypename, "virtiofs", sizeof(sfs->f_fstypename));
    strlcpy(sfs->f_mntfromname, vmp->m_tag, sizeof(sfs->f_mntfromname));
    sfs->f_bsize = 4096;
    sfs->f_iosize = VIRTIOFS_IO_CHUNK;

    struct virtiofs_statfs st;
    if (virtiofs_op_statfs(dev, &st) == 0) {
        sfs->f_bsize = st.bsize ? st.bsize : 4096;
        sfs->f_blocks = st.blocks;
        sfs->f_bfree = st.bfree;
        sfs->f_bavail = st.bavail;
        sfs->f_files = st.files;
        sfs->f_ffree = st.ffree;
    }

    printf("virtiofs: mounted tag '%s'\n", vmp->m_tag);
    return 0;
}

static int virtiofs_vfs_start(mount_t mp, int flags, vfs_context_t ctx) {
#pragma unused(mp, flags, ctx)
    return 0;
}

static int virtiofs_vfs_unmount(mount_t mp, int mntflags, vfs_context_t ctx) {
#pragma unused(ctx)
    struct virtiofs_mount *vmp = (struct virtiofs_mount *)vfs_fsprivate(mp);
    if (!vmp) {
        return 0;
    }

    int flags = (mntflags & MNT_FORCE) ? FORCECLOSE : 0;
    int err = vflush(mp, NULLVP, flags);
    if (err != 0) {
        return err;
    }

    vfs_setfsprivate(mp, NULL);
    virtiofs_dev_release(vmp->m_dev);
    lck_mtx_free(vmp->m_lock, g_vfs_lck_grp);
    _FREE(vmp, M_TEMP);
    return 0;
}

static int virtiofs_vfs_root(mount_t mp, vnode_t *vpp, vfs_context_t ctx) {
#pragma unused(ctx)
    struct virtiofs_mount *vmp = (struct virtiofs_mount *)vfs_fsprivate(mp);
    if (!vmp) {
        return EIO;
    }

    uint64_t root_id = virtiofs_dev_root_id(vmp->m_dev);
    struct virtiofs_attr attr;
    bzero(&attr, sizeof(attr));
    int err = virtiofs_op_getattr(vmp->m_dev, root_id, &attr);
    if (err != 0) {
        return err;
    }
    if ((attr.mode & S_IFMT) == 0) {
        attr.mode = S_IFDIR | 0755;
    }
    if (attr.ino == 0) {
        attr.ino = 1;
    }

    return virtiofs_vget_node(vmp, root_id, &attr, NULLVP, NULL, 1,
                              0, 0, 0, vpp);
}

static int virtiofs_vfs_getattr(mount_t mp, struct vfs_attr *vfa,
                                vfs_context_t ctx) {
#pragma unused(ctx)
    struct virtiofs_mount *vmp = (struct virtiofs_mount *)vfs_fsprivate(mp);
    if (!vmp) {
        return EIO;
    }

    struct virtiofs_statfs st;
    bzero(&st, sizeof(st));
    if (virtiofs_op_statfs(vmp->m_dev, &st) != 0) {
        st.bsize = 4096;
        st.blocks = 1048576;
        st.bfree = 524288;
        st.bavail = 524288;
        st.files = 65536;
        st.ffree = 32768;
    }

    VFSATTR_RETURN(vfa, f_bsize, st.bsize ? st.bsize : 4096);
    VFSATTR_RETURN(vfa, f_iosize, VIRTIOFS_IO_CHUNK);
    VFSATTR_RETURN(vfa, f_blocks, st.blocks);
    VFSATTR_RETURN(vfa, f_bfree, st.bfree);
    VFSATTR_RETURN(vfa, f_bavail, st.bavail);
    VFSATTR_RETURN(vfa, f_bused, st.blocks >= st.bfree ? (st.blocks - st.bfree) : 0);
    VFSATTR_RETURN(vfa, f_files, st.files);
    VFSATTR_RETURN(vfa, f_ffree, st.ffree);
    VFSATTR_RETURN(vfa, f_fsid, vfs_statfs(mp)->f_fsid);

    if (VFSATTR_IS_ACTIVE(vfa, f_capabilities)) {
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_FORMAT] =
            VOL_CAP_FMT_SYMBOLICLINKS |
            VOL_CAP_FMT_HARDLINKS |
            VOL_CAP_FMT_CASE_SENSITIVE |
            VOL_CAP_FMT_CASE_PRESERVING |
            VOL_CAP_FMT_FAST_STATFS |
            VOL_CAP_FMT_2TB_FILESIZE;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_INTERFACES] = 0;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_RESERVED1] = 0;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_RESERVED2] = 0;

        vfa->f_capabilities.valid[VOL_CAPABILITIES_FORMAT] =
            VOL_CAP_FMT_SYMBOLICLINKS |
            VOL_CAP_FMT_HARDLINKS |
            VOL_CAP_FMT_CASE_SENSITIVE |
            VOL_CAP_FMT_CASE_PRESERVING |
            VOL_CAP_FMT_FAST_STATFS |
            VOL_CAP_FMT_2TB_FILESIZE;
        vfa->f_capabilities.valid[VOL_CAPABILITIES_INTERFACES] = 0;
        vfa->f_capabilities.valid[VOL_CAPABILITIES_RESERVED1] = 0;
        vfa->f_capabilities.valid[VOL_CAPABILITIES_RESERVED2] = 0;
        VFSATTR_SET_SUPPORTED(vfa, f_capabilities);
    }

    if (VFSATTR_IS_ACTIVE(vfa, f_attributes)) {
        bzero(&vfa->f_attributes, sizeof(vfa->f_attributes));
        VFSATTR_SET_SUPPORTED(vfa, f_attributes);
    }

    if (VFSATTR_IS_ACTIVE(vfa, f_vol_name)) {
        strlcpy(vfa->f_vol_name, vmp->m_tag, MAXPATHLEN);
        VFSATTR_SET_SUPPORTED(vfa, f_vol_name);
    }

    return 0;
}

static int virtiofs_vfs_sync(mount_t mp, int waitfor, vfs_context_t ctx) {
#pragma unused(mp, waitfor, ctx)
    return 0;
}

static struct vfsops virtiofs_vfsops = {
    .vfs_mount   = virtiofs_vfs_mount,
    .vfs_start   = virtiofs_vfs_start,
    .vfs_unmount = virtiofs_vfs_unmount,
    .vfs_root    = virtiofs_vfs_root,
    .vfs_getattr = virtiofs_vfs_getattr,
    .vfs_sync    = virtiofs_vfs_sync,
};

/* =========================================================================
 * Vnode Operations
 * ========================================================================= */

static int virtiofs_ensure_open(struct virtiofs_node *np, uint32_t want_flags) {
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
        /* Upgrade from read-only to read-write */
        uint64_t old_fh = np->n_fh;
        np->n_has_fh = 0;
        np->n_fh = 0;
        virtiofs_op_close(np->n_mp->m_dev, np->n_id, is_dir, old_fh);
    }

    uint32_t oflags = is_dir ? O_RDONLY : (need_write ? O_RDWR : O_RDONLY);
    uint64_t new_fh = 0;
    int err = virtiofs_op_open(np->n_mp->m_dev, np->n_id, is_dir, oflags, &new_fh);
    if (err == 0) {
        np->n_fh = new_fh;
        np->n_has_fh = 1;
        np->n_open_flags = oflags;
    }
    lck_mtx_unlock(np->n_lock);
    return err;
}

static int virtiofs_vnop_lookup(struct vnop_lookup_args *ap) {
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    *vpp = NULLVP;

    if (vnode_vtype(dvp) != VDIR) {
        return ENOTDIR;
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
        /* Root's ".." is root */
        int err = vnode_get(dvp);
        if (err == 0) *vpp = dvp;
        return err;
    }

    if (cnp->cn_namelen >= 256) {
        return ENAMETOOLONG;
    }
    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    uint64_t child_id = 0;
    struct virtiofs_attr attr;
    bzero(&attr, sizeof(attr));

    int err = virtiofs_op_lookup(vmp->m_dev, dnp->n_id, name, &child_id, &attr);
    if (err != 0) {
        if (err == ENOENT &&
            (cnp->cn_nameiop == CREATE || cnp->cn_nameiop == RENAME) &&
            (cnp->cn_flags & ISLASTCN)) {
            return EJUSTRETURN;
        }
        return err;
    }

    return virtiofs_vget_node(vmp, child_id, &attr, dvp, cnp, 0,
                              0, 0, 0, vpp);
}

static int virtiofs_vnop_getattr(struct vnop_getattr_args *ap) {
    vnode_t vp = ap->a_vp;
    struct vnode_attr *vap = ap->a_vap;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    struct virtiofs_attr attr;
    bzero(&attr, sizeof(attr));
    int err = virtiofs_op_getattr(np->n_mp->m_dev, np->n_id, &attr);
    if (err != 0) {
        return err;
    }

    VATTR_RETURN(vap, va_type, np->n_type);
    VATTR_RETURN(vap, va_mode, (mode_t)(attr.mode & 07777));
    VATTR_RETURN(vap, va_nlink, attr.nlink ? attr.nlink : 1);
    VATTR_RETURN(vap, va_uid, attr.uid);
    VATTR_RETURN(vap, va_gid, attr.gid);
    VATTR_RETURN(vap, va_fsid, vfs_statfs(np->n_mp->m_mp)->f_fsid.val[0]);
    VATTR_RETURN(vap, va_fileid, attr.ino ? attr.ino : np->n_ino);
    VATTR_RETURN(vap, va_data_size, attr.size);
    VATTR_RETURN(vap, va_data_alloc, attr.blocks ? attr.blocks * 512ULL : attr.size);
    VATTR_RETURN(vap, va_iosize, attr.blksize ? attr.blksize : VIRTIOFS_IO_CHUNK);
    VATTR_RETURN(vap, va_flags, 0);
    VATTR_RETURN(vap, va_gen, 0);

    struct timespec ts;
    ts.tv_sec = (time_t)attr.atime_sec;
    ts.tv_nsec = (long)attr.atime_nsec;
    VATTR_RETURN(vap, va_access_time, ts);

    ts.tv_sec = (time_t)attr.mtime_sec;
    ts.tv_nsec = (long)attr.mtime_nsec;
    VATTR_RETURN(vap, va_modify_time, ts);

    ts.tv_sec = (time_t)attr.ctime_sec;
    ts.tv_nsec = (long)attr.ctime_nsec;
    VATTR_RETURN(vap, va_change_time, ts);
    VATTR_RETURN(vap, va_create_time, ts);

    return 0;
}

static int virtiofs_vnop_setattr(struct vnop_setattr_args *ap) {
    vnode_t vp = ap->a_vp;
    struct vnode_attr *vap = ap->a_vap;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_mp->m_rdonly) {
        return EROFS;
    }

    uint32_t mask = 0;
    struct virtiofs_attr in_attr;
    bzero(&in_attr, sizeof(in_attr));

    if (VATTR_IS_ACTIVE(vap, va_mode)) {
        mask |= VFS_SETATTR_MODE;
        in_attr.mode = vtype_to_ifmt(np->n_type) | (vap->va_mode & 07777);
    }
    if (VATTR_IS_ACTIVE(vap, va_uid)) {
        mask |= VFS_SETATTR_UID;
        in_attr.uid = vap->va_uid;
    }
    if (VATTR_IS_ACTIVE(vap, va_gid)) {
        mask |= VFS_SETATTR_GID;
        in_attr.gid = vap->va_gid;
    }
    if (VATTR_IS_ACTIVE(vap, va_data_size)) {
        mask |= VFS_SETATTR_SIZE;
        in_attr.size = vap->va_data_size;
    }
    if (VATTR_IS_ACTIVE(vap, va_access_time)) {
        mask |= VFS_SETATTR_ATIME;
        in_attr.atime_sec = vap->va_access_time.tv_sec;
        in_attr.atime_nsec = (int32_t)vap->va_access_time.tv_nsec;
    }
    if (VATTR_IS_ACTIVE(vap, va_modify_time)) {
        mask |= VFS_SETATTR_MTIME;
        in_attr.mtime_sec = vap->va_modify_time.tv_sec;
        in_attr.mtime_nsec = (int32_t)vap->va_modify_time.tv_nsec;
    }

    if (mask == 0) {
        return 0;
    }

    struct virtiofs_attr out_attr;
    int err = virtiofs_op_setattr(np->n_mp->m_dev, np->n_id, mask, &in_attr, &out_attr);
    if (err != 0) {
        return err;
    }

    if (mask & VFS_SETATTR_MODE)  VATTR_SET_SUPPORTED(vap, va_mode);
    if (mask & VFS_SETATTR_UID)   VATTR_SET_SUPPORTED(vap, va_uid);
    if (mask & VFS_SETATTR_GID)   VATTR_SET_SUPPORTED(vap, va_gid);
    if (mask & VFS_SETATTR_SIZE)  VATTR_SET_SUPPORTED(vap, va_data_size);
    if (mask & VFS_SETATTR_ATIME) VATTR_SET_SUPPORTED(vap, va_access_time);
    if (mask & VFS_SETATTR_MTIME) VATTR_SET_SUPPORTED(vap, va_modify_time);
    return 0;
}

static int virtiofs_vnop_open(struct vnop_open_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    int mode = ap->a_mode;

    if ((mode & FWRITE) && np->n_mp->m_rdonly) {
        return EROFS;
    }

    uint32_t oflags = (mode & FWRITE) ? O_RDWR : O_RDONLY;
    int err = virtiofs_ensure_open(np, oflags);
    if (err != 0) {
        return err;
    }

    lck_mtx_lock(np->n_lock);
    np->n_open_count++;
    lck_mtx_unlock(np->n_lock);
    return 0;
}

static int virtiofs_vnop_close(struct vnop_close_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    lck_mtx_lock(np->n_lock);
    if (np->n_open_count > 0) {
        np->n_open_count--;
    }
    if (np->n_open_count == 0 && np->n_has_fh) {
        uint64_t fh = np->n_fh;
        np->n_has_fh = 0;
        np->n_fh = 0;
        virtiofs_op_close(np->n_mp->m_dev, np->n_id, (np->n_type == VDIR), fh);
    }
    lck_mtx_unlock(np->n_lock);
    return 0;
}

static int virtiofs_vnop_read(struct vnop_read_args *ap) {
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_type != VREG) {
        return EISDIR;
    }
    user_ssize_t resid = uio_resid(uio);
    if (resid <= 0) {
        return 0;
    }
    if (uio_offset(uio) < 0) {
        return EINVAL;
    }

    int err = virtiofs_ensure_open(np, O_RDONLY);
    if (err != 0) {
        return err;
    }

    uint32_t buf_sz = (resid < (user_ssize_t)VIRTIOFS_IO_CHUNK)
                          ? (uint32_t)resid
                          : VIRTIOFS_IO_CHUNK;
    uint8_t *kbuf = _MALLOC(buf_sz, M_TEMP, M_WAITOK);
    if (!kbuf) {
        return ENOMEM;
    }

    while (uio_resid(uio) > 0) {
        uint64_t off = (uint64_t)uio_offset(uio);
        uint32_t want = (uio_resid(uio) < (user_ssize_t)buf_sz)
                            ? (uint32_t)uio_resid(uio)
                            : buf_sz;
        uint32_t got = 0;
        err = virtiofs_op_read(np->n_mp->m_dev, np->n_id, np->n_fh,
                               off, kbuf, want, &got);
        if (err != 0 || got == 0) {
            break;
        }
        err = uiomove((caddr_t)kbuf, (int)got, uio);
        if (err != 0) {
            break;
        }
        if (got < want) {
            break; /* EOF */
        }
    }

    _FREE(kbuf, M_TEMP);
    return err;
}

static int virtiofs_vnop_write(struct vnop_write_args *ap) {
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_mp->m_rdonly) {
        return EROFS;
    }
    if (np->n_type != VREG) {
        return EISDIR;
    }
    user_ssize_t resid = uio_resid(uio);
    if (resid <= 0) {
        return 0;
    }

    if (ap->a_ioflag & IO_APPEND) {
        struct virtiofs_attr attr;
        int gerr = virtiofs_op_getattr(np->n_mp->m_dev, np->n_id, &attr);
        if (gerr != 0) {
            return gerr;
        }
        uio_setoffset(uio, (off_t)attr.size);
    }

    if (uio_offset(uio) < 0) {
        return EINVAL;
    }

    int err = virtiofs_ensure_open(np, O_RDWR);
    if (err != 0) {
        return err;
    }

    uint32_t buf_sz = (resid < (user_ssize_t)VIRTIOFS_IO_CHUNK)
                          ? (uint32_t)resid
                          : VIRTIOFS_IO_CHUNK;
    uint8_t *kbuf = _MALLOC(buf_sz, M_TEMP, M_WAITOK);
    if (!kbuf) {
        return ENOMEM;
    }

    while (uio_resid(uio) > 0) {
        uint64_t off = (uint64_t)uio_offset(uio);
        uint32_t want = (uio_resid(uio) < (user_ssize_t)buf_sz)
                            ? (uint32_t)uio_resid(uio)
                            : buf_sz;
        err = uiomove((caddr_t)kbuf, (int)want, uio);
        if (err != 0) {
            break;
        }
        uint32_t written = 0;
        err = virtiofs_op_write(np->n_mp->m_dev, np->n_id, np->n_fh,
                                off, kbuf, want, &written);
        if (err != 0) {
            break;
        }
        if (written < want) {
            uio_setoffset(uio, (off_t)(off + written));
            uio_setresid(uio, uio_resid(uio) + (user_ssize_t)(want - written));
            break;
        }
    }

    _FREE(kbuf, M_TEMP);
    return err;
}

static int virtiofs_vnop_readdir(struct vnop_readdir_args *ap) {
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    int flags = ap->a_flags;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_type != VDIR) {
        return ENOTDIR;
    }
    if (ap->a_eofflag) {
        *ap->a_eofflag = 0;
    }
    if (ap->a_numdirent) {
        *ap->a_numdirent = 0;
    }

    int err = virtiofs_ensure_open(np, O_RDONLY);
    if (err != 0) {
        return err;
    }

    const int max_ents = 64;
    struct virtiofs_dirent *ents = _MALLOC(sizeof(*ents) * max_ents, M_TEMP, M_WAITOK);
    if (!ents) {
        return ENOMEM;
    }

    int total_emitted = 0;
    int extended = (flags & VNODE_READDIR_EXTENDED) ? 1 : 0;

    while (uio_resid(uio) > 0) {
        uint64_t cookie = (uint64_t)uio_offset(uio);
        int count = 0;
        err = virtiofs_op_readdir(np->n_mp->m_dev, np->n_id, np->n_fh,
                                  cookie, ents, max_ents, &count);
        if (err != 0) {
            break;
        }
        if (count == 0) {
            if (ap->a_eofflag) {
                *ap->a_eofflag = 1;
            }
            break;
        }

        int out_of_space = 0;
        for (int i = 0; i < count; i++) {
            uint16_t nlen = ents[i].namelen;
            if (nlen > 255) nlen = 255;

            if (extended) {
                struct direntry de;
                bzero(&de, sizeof(de));
                size_t reclen = (offsetof(struct direntry, d_name) + nlen + 1 + 7) & ~7u;
                if (uio_resid(uio) < (user_ssize_t)reclen) {
                    out_of_space = 1;
                    break;
                }
                de.d_ino = ents[i].ino;
                de.d_seekoff = ents[i].off;
                de.d_reclen = (uint16_t)reclen;
                de.d_namlen = nlen;
                de.d_type = ents[i].type;
                bcopy(ents[i].name, de.d_name, nlen);
                de.d_name[nlen] = '\0';

                err = uiomove((caddr_t)&de, (int)reclen, uio);
                if (err != 0) {
                    out_of_space = 1;
                    break;
                }
            } else {
                struct dirent de;
                bzero(&de, sizeof(de));
                size_t reclen = (offsetof(struct dirent, d_name) + nlen + 1 + 3) & ~3u;
                if (uio_resid(uio) < (user_ssize_t)reclen) {
                    out_of_space = 1;
                    break;
                }
                de.d_fileno = (uint32_t)ents[i].ino;
                de.d_reclen = (uint16_t)reclen;
                de.d_type = ents[i].type;
                de.d_namlen = (uint8_t)nlen;
                bcopy(ents[i].name, de.d_name, nlen);
                de.d_name[nlen] = '\0';

                err = uiomove((caddr_t)&de, (int)reclen, uio);
                if (err != 0) {
                    out_of_space = 1;
                    break;
                }
            }

            uio_setoffset(uio, (off_t)ents[i].off);
            total_emitted++;
        }

        if (out_of_space || err != 0) {
            break;
        }
    }

    if (ap->a_numdirent) {
        *ap->a_numdirent = total_emitted;
    }

    _FREE(ents, M_TEMP);
    return err;
}

static int virtiofs_vnop_create(struct vnop_create_args *ap) {
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct vnode_attr *vap = ap->a_vap;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    *vpp = NULLVP;
    if (vmp->m_rdonly) {
        return EROFS;
    }
    if (cnp->cn_namelen >= 256) {
        return ENAMETOOLONG;
    }

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    uint32_t mode = S_IFREG | (VATTR_IS_ACTIVE(vap, va_mode) ? (vap->va_mode & 07777) : 0644);
    uint64_t new_id = 0, new_fh = 0;
    struct virtiofs_attr attr;
    bzero(&attr, sizeof(attr));

    int err = virtiofs_op_create(vmp->m_dev, dnp->n_id, name, mode, O_RDWR,
                                 &new_id, &new_fh, &attr);
    if (err != 0) {
        return err;
    }

    return virtiofs_vget_node(vmp, new_id, &attr, dvp, cnp, 0,
                              1, new_fh, O_RDWR, vpp);
}

static int virtiofs_vnop_remove(struct vnop_remove_args *ap) {
    vnode_t dvp = ap->a_dvp;
    vnode_t vp = ap->a_vp;
    struct componentname *cnp = ap->a_cnp;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    if (vmp->m_rdonly) {
        return EROFS;
    }
    if (cnp->cn_namelen >= 256) {
        return ENAMETOOLONG;
    }

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    int err = virtiofs_op_unlink(vmp->m_dev, dnp->n_id, name, 0);
    if (err == 0 && np) {
        lck_mtx_lock(vmp->m_lock);
        np->n_unlinked = 1;
        lck_mtx_unlock(vmp->m_lock);
    }
    return err;
}

static int virtiofs_vnop_mkdir(struct vnop_mkdir_args *ap) {
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct vnode_attr *vap = ap->a_vap;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    *vpp = NULLVP;
    if (vmp->m_rdonly) {
        return EROFS;
    }
    if (cnp->cn_namelen >= 256) {
        return ENAMETOOLONG;
    }

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    uint32_t mode = S_IFDIR | (VATTR_IS_ACTIVE(vap, va_mode) ? (vap->va_mode & 07777) : 0755);
    uint64_t new_id = 0;
    struct virtiofs_attr attr;
    bzero(&attr, sizeof(attr));

    int err = virtiofs_op_mkdir(vmp->m_dev, dnp->n_id, name, mode, &new_id, &attr);
    if (err != 0) {
        return err;
    }

    return virtiofs_vget_node(vmp, new_id, &attr, dvp, cnp, 0,
                              0, 0, 0, vpp);
}

static int virtiofs_vnop_rmdir(struct vnop_rmdir_args *ap) {
    vnode_t dvp = ap->a_dvp;
    vnode_t vp = ap->a_vp;
    struct componentname *cnp = ap->a_cnp;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    if (vmp->m_rdonly) {
        return EROFS;
    }
    if (cnp->cn_namelen >= 256) {
        return ENAMETOOLONG;
    }

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    int err = virtiofs_op_unlink(vmp->m_dev, dnp->n_id, name, 1);
    if (err == 0 && np) {
        lck_mtx_lock(vmp->m_lock);
        np->n_unlinked = 1;
        lck_mtx_unlock(vmp->m_lock);
    }
    return err;
}

static int virtiofs_vnop_rename(struct vnop_rename_args *ap) {
    vnode_t fdvp = ap->a_fdvp;
    vnode_t tdvp = ap->a_tdvp;
    vnode_t tvp = ap->a_tvp;
    struct componentname *fcnp = ap->a_fcnp;
    struct componentname *tcnp = ap->a_tcnp;
    struct virtiofs_node *fdnp = vnode_to_vnode_data(fdvp);
    struct virtiofs_node *tdnp = vnode_to_vnode_data(tdvp);
    struct virtiofs_mount *vmp = fdnp->n_mp;

    if (vmp->m_rdonly) {
        return EROFS;
    }
    if (vnode_mount(fdvp) != vnode_mount(tdvp)) {
        return EXDEV;
    }
    if (fcnp->cn_namelen >= 256 || tcnp->cn_namelen >= 256) {
        return ENAMETOOLONG;
    }

    char oldname[256], newname[256];
    bcopy(fcnp->cn_nameptr, oldname, (size_t)fcnp->cn_namelen);
    oldname[fcnp->cn_namelen] = '\0';
    bcopy(tcnp->cn_nameptr, newname, (size_t)tcnp->cn_namelen);
    newname[tcnp->cn_namelen] = '\0';

    int err = virtiofs_op_rename(vmp->m_dev, fdnp->n_id, oldname,
                                 tdnp->n_id, newname);
    if (err == 0 && tvp != NULLVP) {
        struct virtiofs_node *tnp = vnode_to_vnode_data(tvp);
        if (tnp) {
            lck_mtx_lock(vmp->m_lock);
            tnp->n_unlinked = 1;
            lck_mtx_unlock(vmp->m_lock);
        }
    }
    return err;
}

static int virtiofs_vnop_fsync(struct vnop_fsync_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    lck_mtx_lock(np->n_lock);
    int has_fh = np->n_has_fh;
    uint64_t fh = np->n_fh;
    lck_mtx_unlock(np->n_lock);

    if (!has_fh) {
        return 0;
    }
    return virtiofs_op_fsync(np->n_mp->m_dev, np->n_id, fh);
}

static int virtiofs_vnop_inactive(struct vnop_inactive_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np) {
        lck_mtx_lock(np->n_lock);
        if (np->n_has_fh && np->n_open_count == 0) {
            uint64_t fh = np->n_fh;
            np->n_has_fh = 0;
            np->n_fh = 0;
            virtiofs_op_close(np->n_mp->m_dev, np->n_id, (np->n_type == VDIR), fh);
        }
        lck_mtx_unlock(np->n_lock);

        if (np->n_unlinked) {
            vnode_recycle(vp);
        }
    }
    return 0;
}

static int virtiofs_vnop_reclaim(struct vnop_reclaim_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    if (!np) {
        return 0;
    }

    struct virtiofs_mount *vmp = np->n_mp;

    lck_mtx_lock(vmp->m_lock);
    struct virtiofs_node **pp = &vmp->m_nodes;
    while (*pp) {
        if (*pp == np) {
            *pp = np->n_next;
            break;
        }
        pp = &(*pp)->n_next;
    }
    lck_mtx_unlock(vmp->m_lock);

    vnode_clearfsnode(vp);

    if (np->n_has_fh) {
        virtiofs_op_close(vmp->m_dev, np->n_id, (np->n_type == VDIR), np->n_fh);
        np->n_has_fh = 0;
    }
    if (!np->n_is_root) {
        virtiofs_op_forget(vmp->m_dev, np->n_id);
    }

    lck_mtx_free(np->n_lock, g_vfs_lck_grp);
    _FREE(np, M_TEMP);
    return 0;
}

static int virtiofs_vnop_pathconf(struct vnop_pathconf_args *ap) {
    switch (ap->a_name) {
    case _PC_LINK_MAX:
        *ap->a_retval = 32767;
        return 0;
    case _PC_NAME_MAX:
        *ap->a_retval = 255;
        return 0;
    case _PC_PATH_MAX:
        *ap->a_retval = PATH_MAX;
        return 0;
    case _PC_CHOWN_RESTRICTED:
        *ap->a_retval = 1;
        return 0;
    case _PC_NO_TRUNC:
        *ap->a_retval = 1;
        return 0;
    case _PC_CASE_SENSITIVE:
        *ap->a_retval = 1;
        return 0;
    case _PC_CASE_PRESERVING:
        *ap->a_retval = 1;
        return 0;
    default:
        return EINVAL;
    }
}

typedef int vnop_t(void *);

int (**virtiofs_vnodeop_p)(void *);
static struct vnodeopv_entry_desc virtiofs_vnodeop_entries[] = {
    { &vnop_default_desc,  (vnop_t *)vn_default_error },
    { &vnop_lookup_desc,   (vnop_t *)virtiofs_vnop_lookup },
    { &vnop_getattr_desc,  (vnop_t *)virtiofs_vnop_getattr },
    { &vnop_setattr_desc,  (vnop_t *)virtiofs_vnop_setattr },
    { &vnop_open_desc,     (vnop_t *)virtiofs_vnop_open },
    { &vnop_close_desc,    (vnop_t *)virtiofs_vnop_close },
    { &vnop_read_desc,     (vnop_t *)virtiofs_vnop_read },
    { &vnop_write_desc,    (vnop_t *)virtiofs_vnop_write },
    { &vnop_readdir_desc,  (vnop_t *)virtiofs_vnop_readdir },
    { &vnop_create_desc,   (vnop_t *)virtiofs_vnop_create },
    { &vnop_remove_desc,   (vnop_t *)virtiofs_vnop_remove },
    { &vnop_mkdir_desc,    (vnop_t *)virtiofs_vnop_mkdir },
    { &vnop_rmdir_desc,    (vnop_t *)virtiofs_vnop_rmdir },
    { &vnop_rename_desc,   (vnop_t *)virtiofs_vnop_rename },
    { &vnop_fsync_desc,    (vnop_t *)virtiofs_vnop_fsync },
    { &vnop_inactive_desc, (vnop_t *)virtiofs_vnop_inactive },
    { &vnop_reclaim_desc,  (vnop_t *)virtiofs_vnop_reclaim },
    { &vnop_pathconf_desc, (vnop_t *)virtiofs_vnop_pathconf },
    { NULL, NULL }
};

struct vnodeopv_desc virtiofs_vnodeop_opv_desc = {
    &virtiofs_vnodeop_p,
    virtiofs_vnodeop_entries
};

static struct vnodeopv_desc *virtiofs_vnodeop_opv_desc_list[1] = {
    &virtiofs_vnodeop_opv_desc
};

/* =========================================================================
 * Registration Entrypoints
 * ========================================================================= */

int virtiofs_vfs_register(void) {
    if (g_vfs_registered) {
        return 0;
    }

    g_vfs_lck_grp_attr = lck_grp_attr_alloc_init();
    g_vfs_lck_grp = lck_grp_alloc_init("org.puredarwin.virtiofs", g_vfs_lck_grp_attr);
    g_vfs_lck_attr = lck_attr_alloc_init();

    struct vfs_fsentry vfe;
    bzero(&vfe, sizeof(vfe));
    vfe.vfe_vfsops = &virtiofs_vfsops;
    vfe.vfe_vopcnt = 1;
    vfe.vfe_opvdescs = virtiofs_vnodeop_opv_desc_list;
    strlcpy(vfe.vfe_fsname, "virtiofs", sizeof(vfe.vfe_fsname));
    vfe.vfe_flags = VFS_TBLTHREADSAFE | VFS_TBLNOTYPENUM | VFS_TBLLOCALVOL |
                    VFS_TBLGENERICMNTARGS | VFS_TBL64BITREADY | VFS_TBLREADDIR_EXTENDED;

    int err = vfs_fsadd(&vfe, &g_vfs_table);
    if (err != 0) {
        printf("virtiofs: vfs_fsadd failed (%d)\n", err);
        lck_attr_free(g_vfs_lck_attr);
        lck_grp_free(g_vfs_lck_grp);
        lck_grp_attr_free(g_vfs_lck_grp_attr);
        g_vfs_lck_attr = NULL;
        g_vfs_lck_grp = NULL;
        g_vfs_lck_grp_attr = NULL;
        return err;
    }

    g_vfs_registered = 1;
    printf("virtiofs: registered VFS filesystem 'virtiofs'\n");
    return 0;
}

void virtiofs_vfs_unregister(void) {
    if (!g_vfs_registered) {
        return;
    }
    if (g_vfs_table) {
        vfs_fsremove(g_vfs_table);
        g_vfs_table = NULL;
    }
    if (g_vfs_lck_attr) {
        lck_attr_free(g_vfs_lck_attr);
        g_vfs_lck_attr = NULL;
    }
    if (g_vfs_lck_grp) {
        lck_grp_free(g_vfs_lck_grp);
        g_vfs_lck_grp = NULL;
    }
    if (g_vfs_lck_grp_attr) {
        lck_grp_attr_free(g_vfs_lck_grp_attr);
        g_vfs_lck_grp_attr = NULL;
    }
    g_vfs_registered = 0;
}
