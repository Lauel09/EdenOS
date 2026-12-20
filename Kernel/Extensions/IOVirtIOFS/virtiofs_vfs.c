/*
 * virtiofs_vfs.c - XNU VFS filesystem layer for IOVirtIOFS.
 *
 * Registers the "virtiofs" filesystem with XNU VFS and dispatches full
 * POSIX, UBC mmap/pagein/pageout, xattr, kqueue EVFILT_VNODE, FSEvents,
 * and getattrlistbulk vnode operations to the IOVirtIOFS driver bridge.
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
#include <sys/xattr.h>
#include <sys/attr.h>
#include <sys/mman.h>
#include <sys/ubc.h>
#include <sys/fsevents.h>
#include <kern/locks.h>
#include <libkern/libkern.h>

#include "IOVirtIOFS.h"

#define VIRTIOFS_IO_CHUNK     65536u
#define VIRTIOFS_HASH_BUCKETS 256u

struct virtiofs_mount;

/* In-memory xattr fallback entry (used only if transport returns ENOSYS/EOPNOTSUPP) */
struct virtiofs_xattr_ent {
    char                      *xa_name;
    size_t                     xa_namelen;
    uint8_t                   *xa_val;
    size_t                     xa_vallen;
    struct virtiofs_xattr_ent *xa_next;
};

struct virtiofs_node {
    struct virtiofs_mount     *n_mp;
    uint64_t                   n_id;         /* Backend nodeid (FUSE) or fid (9P) */
    uint64_t                   n_ino;
    enum vtype                 n_type;
    vnode_t                    n_vp;
    uint32_t                   n_vid;
    int                        n_is_root;
    int                        n_unlinked;
    int                        n_open_count;
    int                        n_mmapped;
    int                        n_has_fh;
    uint64_t                   n_fh;
    uint32_t                   n_open_flags;
    off_t                      n_size;
    lck_mtx_t                 *n_lock;
    struct virtiofs_xattr_ent *n_xattrs;
    struct virtiofs_node      *n_hash_next;
};

struct virtiofs_mount {
    mount_t                m_mp;
    virtiofs_dev_t         m_dev;
    char                   m_tag[VIRTIOFS_TAG_MAX];
    int                    m_rdonly;
    int                    m_case_sensitive;
    lck_mtx_t             *m_lock;
    struct virtiofs_node  *m_hash[VIRTIOFS_HASH_BUCKETS];
    struct virtiofs_node  *m_root;
};

static lck_grp_t      *g_vfs_lck_grp = NULL;
static lck_grp_attr_t *g_vfs_lck_grp_attr = NULL;
static lck_attr_t     *g_vfs_lck_attr = NULL;
static vfstable_t      g_vfs_table = NULL;
static int             g_vfs_registered = 0;

extern int (**virtiofs_vnodeop_p)(void *);
extern struct vnodeopv_desc virtiofs_vnodeop_opv_desc;

static inline uint32_t
virtiofs_ino_bucket(uint64_t ino)
{
    return (uint32_t)((ino ^ (ino >> 16) ^ (ino >> 32)) % VIRTIOFS_HASH_BUCKETS);
}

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

static enum vtype dtype_to_vtype(uint8_t dt) {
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

static void virtiofs_xattr_free_all(struct virtiofs_node *np) {
    struct virtiofs_xattr_ent *e = np->n_xattrs;
    np->n_xattrs = NULL;
    while (e) {
        struct virtiofs_xattr_ent *next = e->xa_next;
        if (e->xa_name) _FREE(e->xa_name, M_TEMP);
        if (e->xa_val)  _FREE(e->xa_val, M_TEMP);
        _FREE(e, M_TEMP);
        e = next;
    }
}

/*
 * Find or create a vnode for (node_id, attr) using the O(1) hash table.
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
    uint64_t ino = attr->ino ? attr->ino : node_id;
    uint32_t bkt = virtiofs_ino_bucket(ino);

retry:
    lck_mtx_lock(vmp->m_lock);
    for (struct virtiofs_node *np = vmp->m_hash[bkt]; np != NULL; np = np->n_hash_next) {
        if (!np->n_unlinked && np->n_ino == ino && np->n_vp != NULL) {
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
    np->n_ino = ino;
    np->n_type = mode_to_vtype(attr->mode);
    np->n_is_root = is_root;
    np->n_has_fh = have_fh;
    np->n_fh = fh;
    np->n_open_flags = open_flags;
    np->n_size = (np->n_type == VREG) ? (off_t)attr->size : 0;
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
    vfsp.vnfs_rdev = attr->rdev;
    vfsp.vnfs_filesize = np->n_size;
    vfsp.vnfs_cnp = cnp;
    /* Enable VFS name caching (invalidated on remove/rmdir/rename) */
    vfsp.vnfs_flags = (cnp && (cnp->cn_flags & MAKEENTRY)) ? 0 : VNFS_NOCACHE;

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
    np->n_hash_next = vmp->m_hash[bkt];
    vmp->m_hash[bkt] = np;
    lck_mtx_unlock(vmp->m_lock);

    *vpp = vp;
    return 0;
}

/*
 * Probe host case-sensitivity on mount.
 * Returns 1 if case-sensitive, 0 if case-insensitive.
 */
static int virtiofs_detect_case_sensitivity(virtiofs_dev_t dev, int rdonly) {
    uint64_t root_id = virtiofs_dev_root_id(dev);
    if (!rdonly) {
        const char *probe_lo = ".eden_vfs_case_probe_a";
        const char *probe_hi = ".EDEN_VFS_CASE_PROBE_A";
        uint64_t cid = 0, cfh = 0, lid = 0;
        struct virtiofs_attr attr;
        bzero(&attr, sizeof(attr));
        if (virtiofs_op_create(dev, root_id, probe_lo, S_IFREG | 0600,
                               O_RDWR | O_CREAT | O_EXCL, &cid, &cfh, &attr) == 0) {
            virtiofs_op_close(dev, cid, 0, cfh);
            int lerr = virtiofs_op_lookup(dev, root_id, probe_hi, &lid, &attr);
            int case_sens = (lerr != 0) ? 1 : 0;
            if (lerr == 0 && lid != cid) {
                virtiofs_op_forget(dev, lid);
            }
            virtiofs_op_unlink(dev, root_id, probe_lo, 0);
            virtiofs_op_forget(dev, cid);
            return case_sens;
        }
    }
    return 1; /* Default POSIX case-sensitive when read-only or probe skipped */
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
    vmp->m_case_sensitive = virtiofs_detect_case_sensitivity(dev, vmp->m_rdonly);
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

    printf("virtiofs: mounted tag '%s' (case_sensitive=%d)\n",
           vmp->m_tag, vmp->m_case_sensitive);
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
        uint32_t fmt_caps = VOL_CAP_FMT_SYMBOLICLINKS |
                            VOL_CAP_FMT_HARDLINKS |
                            VOL_CAP_FMT_CASE_PRESERVING |
                            VOL_CAP_FMT_FAST_STATFS |
                            VOL_CAP_FMT_2TB_FILESIZE;
        if (vmp->m_case_sensitive) {
            fmt_caps |= VOL_CAP_FMT_CASE_SENSITIVE;
        }
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_FORMAT] = fmt_caps;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_INTERFACES] =
            VOL_CAP_INT_ATTRLIST | VOL_CAP_INT_READDIRATTR | VOL_CAP_INT_EXTENDED_ATTR;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_RESERVED1] = 0;
        vfa->f_capabilities.capabilities[VOL_CAPABILITIES_RESERVED2] = 0;

        vfa->f_capabilities.valid[VOL_CAPABILITIES_FORMAT] =
            VOL_CAP_FMT_SYMBOLICLINKS |
            VOL_CAP_FMT_HARDLINKS |
            VOL_CAP_FMT_CASE_SENSITIVE |
            VOL_CAP_FMT_CASE_PRESERVING |
            VOL_CAP_FMT_FAST_STATFS |
            VOL_CAP_FMT_2TB_FILESIZE;
        vfa->f_capabilities.valid[VOL_CAPABILITIES_INTERFACES] =
            VOL_CAP_INT_ATTRLIST | VOL_CAP_INT_READDIRATTR | VOL_CAP_INT_EXTENDED_ATTR;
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

    /* Fast path: VFS name cache lookup */
    int cerr = cache_lookup(dvp, vpp, cnp);
    if (cerr == -1) {
        /* Positive hit; *vpp has iocount */
        return 0;
    }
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

    err = virtiofs_vget_node(vmp, child_id, &attr, dvp, cnp, 0,
                             0, 0, 0, vpp);
    if (err == 0 && (cnp->cn_flags & MAKEENTRY)) {
        cache_enter(dvp, *vpp, cnp);
    }
    return err;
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

    if (np->n_type == VREG) {
        np->n_size = (off_t)attr.size;
        if (ubc_getsize(vp) != (off_t)attr.size) {
            ubc_setsize(vp, (off_t)attr.size);
        }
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
        if (np->n_type == VREG) {
            off_t cur_sz = ubc_getsize(vp);
            if (cur_sz > 0) {
                ubc_msync(vp, 0, cur_sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
            }
        }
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

    if (mask & VFS_SETATTR_SIZE) {
        np->n_size = (off_t)in_attr.size;
        if (np->n_type == VREG) {
            ubc_setsize(vp, (off_t)in_attr.size);
        }
    }

    if (mask & VFS_SETATTR_MODE)  VATTR_SET_SUPPORTED(vap, va_mode);
    if (mask & VFS_SETATTR_UID)   VATTR_SET_SUPPORTED(vap, va_uid);
    if (mask & VFS_SETATTR_GID)   VATTR_SET_SUPPORTED(vap, va_gid);
    if (mask & VFS_SETATTR_SIZE)  VATTR_SET_SUPPORTED(vap, va_data_size);
    if (mask & VFS_SETATTR_ATIME) VATTR_SET_SUPPORTED(vap, va_access_time);
    if (mask & VFS_SETATTR_MTIME) VATTR_SET_SUPPORTED(vap, va_modify_time);

    uint32_t events = VNODE_EVENT_ATTRIB;
    if (mask & VFS_SETATTR_SIZE) events |= VNODE_EVENT_WRITE;
    vnode_notify(vp, events, NULL);
    add_fsevent(FSE_STAT_CHANGED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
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

    if (np->n_type == VREG && (ap->a_fflag & FWRITE)) {
        off_t sz = ubc_getsize(vp);
        if (sz > 0) {
            ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
        }
    }

    lck_mtx_lock(np->n_lock);
    if (np->n_open_count > 0) {
        np->n_open_count--;
    }
    if (np->n_open_count == 0 && np->n_mmapped == 0 && np->n_has_fh) {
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
    off_t start_off = uio_offset(uio);
    if (start_off < 0) {
        return EINVAL;
    }

    /* Flush any dirty MAP_SHARED UBC pages before reading from backend */
    off_t end_off = start_off + (off_t)resid;
    off_t page_start = start_off & ~(off_t)0x3fff;
    off_t page_end = (end_off + 0x3fff) & ~(off_t)0x3fff;
    ubc_msync(vp, page_start, page_end, NULL, UBC_PUSHDIRTY | UBC_SYNC);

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

    off_t start_off = uio_offset(uio);
    if (start_off < 0) {
        return EINVAL;
    }

    /* Flush any dirty MAP_SHARED pages overlapping this range before writing */
    off_t page_start = start_off & ~(off_t)0x3fff;
    off_t page_end = (start_off + (off_t)resid + 0x3fff) & ~(off_t)0x3fff;
    ubc_msync(vp, page_start, page_end, NULL, UBC_PUSHDIRTY | UBC_SYNC);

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

    off_t old_size = ubc_getsize(vp);
    off_t max_end = old_size;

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
        if ((off_t)(off + written) > max_end) {
            max_end = (off_t)(off + written);
        }
        if (written < want) {
            uio_setoffset(uio, (off_t)(off + written));
            uio_setresid(uio, uio_resid(uio) + (user_ssize_t)(want - written));
            break;
        }
    }

    _FREE(kbuf, M_TEMP);

    if (max_end > old_size) {
        np->n_size = max_end;
        ubc_setsize(vp, max_end);
    }

    /* Invalidate cached UBC pages so MAP_SHARED readers immediately fault fresh data */
    ubc_msync(vp, page_start, page_end, NULL, UBC_INVALIDATE | UBC_SYNC);

    if (err == 0) {
        uint32_t ev = VNODE_EVENT_WRITE;
        if (max_end > old_size) ev |= VNODE_EVENT_EXTEND;
        vnode_notify(vp, ev, NULL);
        add_fsevent(FSE_CONTENT_MODIFIED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

/* =========================================================================
 * UBC mmap / pagein / pageout
 * ========================================================================= */

static int virtiofs_vnop_mmap(struct vnop_mmap_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    if (!np || np->n_type != VREG) {
        return EINVAL;
    }
    uint32_t oflags = (ap->a_fflags & PROT_WRITE) ? O_RDWR : O_RDONLY;
    int err = virtiofs_ensure_open(np, oflags);
    if (err != 0) {
        return err;
    }
    lck_mtx_lock(np->n_lock);
    np->n_mmapped++;
    lck_mtx_unlock(np->n_lock);
    return 0;
}

static int virtiofs_vnop_mnomap(struct vnop_mnomap_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    if (!np) return 0;

    if (np->n_type == VREG) {
        off_t sz = ubc_getsize(vp);
        if (sz > 0) {
            ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
        }
    }
    lck_mtx_lock(np->n_lock);
    if (np->n_mmapped > 0) np->n_mmapped--;
    lck_mtx_unlock(np->n_lock);
    return 0;
}

static int virtiofs_vnop_pagein(struct vnop_pagein_args *ap) {
    vnode_t vp = ap->a_vp;
    upl_t pl = ap->a_pl;
    upl_offset_t pl_off = ap->a_pl_offset;
    off_t f_off = ap->a_f_offset;
    size_t size = ap->a_size;
    int flags = ap->a_flags;
    int nocommit = (flags & UPL_NOCOMMIT) ? 1 : 0;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (!np || np->n_type != VREG) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY);
        return EINVAL;
    }

    int err = virtiofs_ensure_open(np, O_RDONLY);
    if (err != 0) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
        return err;
    }

    vm_offset_t kva = 0;
    kern_return_t kr = ubc_upl_map(pl, &kva);
    if (kr != KERN_SUCCESS || kva == 0) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
        return EIO;
    }

    uint8_t *dst = (uint8_t *)(kva + pl_off);
    size_t done = 0;
    while (done < size) {
        uint32_t want = (uint32_t)((size - done > VIRTIOFS_IO_CHUNK) ? VIRTIOFS_IO_CHUNK : (size - done));
        uint32_t got = 0;
        err = virtiofs_op_read(np->n_mp->m_dev, np->n_id, np->n_fh,
                               (uint64_t)(f_off + (off_t)done), dst + done, want, &got);
        if (err != 0) {
            break;
        }
        done += got;
        if (got < want) {
            /* Zero-fill remainder past EOF */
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

static int virtiofs_vnop_pageout(struct vnop_pageout_args *ap) {
    vnode_t vp = ap->a_vp;
    upl_t pl = ap->a_pl;
    upl_offset_t pl_off = ap->a_pl_offset;
    off_t f_off = ap->a_f_offset;
    size_t size = ap->a_size;
    int flags = ap->a_flags;
    int nocommit = (flags & UPL_NOCOMMIT) ? 1 : 0;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (!np || np->n_type != VREG || np->n_mp->m_rdonly) {
        if (!nocommit && pl)
            ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY);
        return np && np->n_mp->m_rdonly ? EROFS : EINVAL;
    }

    int err = virtiofs_ensure_open(np, O_RDWR);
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
        kern_return_t kr = ubc_upl_map(pl, &kva);
        if (kr != KERN_SUCCESS || kva == 0) {
            if (!nocommit && pl)
                ubc_upl_abort_range(pl, pl_off, (upl_size_t)size, UPL_ABORT_FREE_ON_EMPTY | UPL_ABORT_ERROR);
            return EIO;
        }

        const uint8_t *src = (const uint8_t *)(kva + pl_off);
        size_t done = 0;
        while (done < to_write) {
            uint32_t want = (uint32_t)((to_write - done > VIRTIOFS_IO_CHUNK) ? VIRTIOFS_IO_CHUNK : (to_write - done));
            uint32_t wr = 0;
            err = virtiofs_op_write(np->n_mp->m_dev, np->n_id, np->n_fh,
                                    (uint64_t)(f_off + (off_t)done), src + done, want, &wr);
            if (err != 0) break;
            done += wr;
            if (wr < want) break;
        }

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
 * Directory Enumeration (readdir + getattrlistbulk)
 * ========================================================================= */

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

    const int max_ents = 128;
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

static int virtiofs_vnop_getattrlistbulk(struct vnop_getattrlistbulk_args *ap) {
    vnode_t dvp = ap->a_vp;
    struct attrlist *alp = ap->a_alist;
    uio_t uio = ap->a_uio;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    if (dnp->n_type != VDIR) {
        return ENOTDIR;
    }
    if (ap->a_eofflag) *ap->a_eofflag = 0;
    if (ap->a_actualcount) *ap->a_actualcount = 0;

    int err = virtiofs_ensure_open(dnp, O_RDONLY);
    if (err != 0) {
        return err;
    }

    /* Check if caller requests attributes beyond what raw readdir provides */
    attrgroup_t fast_cmn = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME |
                           ATTR_CMN_DEVID | ATTR_CMN_FSID |
                           ATTR_CMN_OBJTYPE | ATTR_CMN_OBJTAG |
                           ATTR_CMN_OBJID | ATTR_CMN_OBJPERMANENTID |
                           ATTR_CMN_PAROBJID | ATTR_CMN_FILEID;
    int need_attrs = ((alp->commonattr & ~fast_cmn) != 0 ||
                      alp->fileattr != 0 ||
                      alp->dirattr != 0) ? 1 : 0;

    const int max_ents = 128;
    struct virtiofs_direntplus *ents = _MALLOC(sizeof(*ents) * max_ents, M_TEMP, M_WAITOK);
    if (!ents) {
        return ENOMEM;
    }

    int actual = 0;
    uint32_t fsid0 = (uint32_t)vfs_statfs(vmp->m_mp)->f_fsid.val[0];

    while (uio_resid(uio) > 0) {
        uint64_t cookie = (uint64_t)uio_offset(uio);
        int count = 0;
        err = virtiofs_op_readdirplus(vmp->m_dev, dnp->n_id, dnp->n_fh,
                                      cookie, need_attrs, ents, max_ents, &count);
        if (err != 0) {
            break;
        }
        if (count == 0) {
            if (ap->a_eofflag) *ap->a_eofflag = 1;
            break;
        }

        int out_of_space = 0;
        for (int i = 0; i < count; i++) {
            char *ename = ents[i].de.name;
            uint16_t nlen = ents[i].de.namelen;
            /* getattrlistbulk(2) skips "." and ".." */
            if ((nlen == 1 && ename[0] == '.') ||
                (nlen == 2 && ename[0] == '.' && ename[1] == '.')) {
                uio_setoffset(uio, (off_t)ents[i].de.off);
                continue;
            }

            struct vnode_attr va;
            VATTR_INIT(&va);
            enum vtype vt = ents[i].has_attr
                                ? mode_to_vtype(ents[i].attr.mode)
                                : dtype_to_vtype(ents[i].de.type);

            va.va_name = ename;
            VATTR_SET_SUPPORTED(&va, va_name);
            VATTR_RETURN(&va, va_type, vt);
            VATTR_RETURN(&va, va_objtype, vt);
            VATTR_RETURN(&va, va_fsid, fsid0);
            VATTR_RETURN(&va, va_fileid, ents[i].has_attr && ents[i].attr.ino
                                             ? ents[i].attr.ino : ents[i].de.ino);
            VATTR_RETURN(&va, va_parentid, dnp->n_ino);
            VATTR_RETURN(&va, va_flags, 0);
            VATTR_RETURN(&va, va_gen, 0);

            if (ents[i].has_attr) {
                const struct virtiofs_attr *a = &ents[i].attr;
                VATTR_RETURN(&va, va_mode, (mode_t)(a->mode & 07777));
                VATTR_RETURN(&va, va_nlink, a->nlink ? a->nlink : 1);
                VATTR_RETURN(&va, va_uid, a->uid);
                VATTR_RETURN(&va, va_gid, a->gid);
                VATTR_RETURN(&va, va_data_size, a->size);
                VATTR_RETURN(&va, va_data_alloc, a->blocks ? a->blocks * 512ULL : a->size);
                VATTR_RETURN(&va, va_iosize, a->blksize ? a->blksize : VIRTIOFS_IO_CHUNK);

                struct timespec ts;
                ts.tv_sec = (time_t)a->atime_sec; ts.tv_nsec = (long)a->atime_nsec;
                VATTR_RETURN(&va, va_access_time, ts);
                ts.tv_sec = (time_t)a->mtime_sec; ts.tv_nsec = (long)a->mtime_nsec;
                VATTR_RETURN(&va, va_modify_time, ts);
                ts.tv_sec = (time_t)a->ctime_sec; ts.tv_nsec = (long)a->ctime_nsec;
                VATTR_RETURN(&va, va_change_time, ts);
                VATTR_RETURN(&va, va_create_time, ts);
            }

            int perr = vfs_attr_pack_ext(vmp->m_mp, NULLVP, uio, alp,
                                         ap->a_options, &va, NULL, ap->a_context);
            if (perr == ERANGE || perr == ENOSPC) {
                out_of_space = 1;
                if (actual == 0) err = ERANGE;
                break;
            }
            if (perr != 0) {
                err = perr;
                out_of_space = 1;
                break;
            }

            uio_setoffset(uio, (off_t)ents[i].de.off);
            actual++;
        }

        if (out_of_space || err != 0) {
            break;
        }
    }

    if (ap->a_actualcount) *ap->a_actualcount = actual;
    _FREE(ents, M_TEMP);
    return err;
}

/* =========================================================================
 * Namespace Mutating Operations (with VFS cache invalidation + FSEvents + kqueue)
 * ========================================================================= */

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

    int err = virtiofs_op_create(vmp->m_dev, dnp->n_id, name, mode,
                                 O_RDWR | O_CREAT | O_EXCL,
                                 &new_id, &new_fh, &attr);
    if (err != 0) {
        return err;
    }

    cache_purge_negatives(dvp);
    err = virtiofs_vget_node(vmp, new_id, &attr, dvp, cnp, 0,
                             1, new_fh, O_RDWR, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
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
    if (err == 0) {
        cache_purge(vp);
        if (np) {
            lck_mtx_lock(vmp->m_lock);
            np->n_unlinked = 1;
            lck_mtx_unlock(vmp->m_lock);
        }
        vnode_notify(vp, VNODE_EVENT_DELETE, NULL);
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_DELETE, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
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

    cache_purge_negatives(dvp);
    err = virtiofs_vget_node(vmp, new_id, &attr, dvp, cnp, 0,
                             0, 0, 0, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_DIR, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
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
    if (err == 0) {
        cache_purge(vp);
        if (np) {
            lck_mtx_lock(vmp->m_lock);
            np->n_unlinked = 1;
            lck_mtx_unlock(vmp->m_lock);
        }
        vnode_notify(vp, VNODE_EVENT_DELETE, NULL);
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_DELETE, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

static int virtiofs_vnop_rename(struct vnop_rename_args *ap) {
    vnode_t fdvp = ap->a_fdvp;
    vnode_t fvp = ap->a_fvp;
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

    int err = virtiofs_op_rename2(vmp->m_dev, fdnp->n_id, oldname,
                                  tdnp->n_id, newname, 0);
    if (err == 0) {
        cache_purge(fvp);
        cache_purge_negatives(tdvp);
        if (tvp != NULLVP) {
            cache_purge(tvp);
            struct virtiofs_node *tnp = vnode_to_vnode_data(tvp);
            if (tnp) {
                lck_mtx_lock(vmp->m_lock);
                tnp->n_unlinked = 1;
                lck_mtx_unlock(vmp->m_lock);
            }
            vnode_notify(tvp, VNODE_EVENT_DELETE, NULL);
        }
        vnode_update_identity(fvp, tdvp, tcnp->cn_nameptr, (int)tcnp->cn_namelen,
                              tcnp->cn_hash,
                              VNODE_UPDATE_PARENT | VNODE_UPDATE_NAME);
        vnode_notify(fvp, VNODE_EVENT_RENAME, NULL);
        vnode_notify(fdvp, VNODE_EVENT_WRITE, NULL);
        if (tdvp != fdvp) vnode_notify(tdvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_RENAME, ap->a_context, FSE_ARG_VNODE, fvp, FSE_ARG_DONE);
    }
    return err;
}

static int virtiofs_vnop_symlink(struct vnop_symlink_args *ap) {
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    *vpp = NULLVP;
    if (vmp->m_rdonly) return EROFS;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    uint64_t new_id = 0;
    struct virtiofs_attr attr;
    bzero(&attr, sizeof(attr));

    int err = virtiofs_op_symlink(vmp->m_dev, dnp->n_id, name, ap->a_target,
                                  &new_id, &attr);
    if (err != 0) return err;

    cache_purge_negatives(dvp);
    err = virtiofs_vget_node(vmp, new_id, &attr, dvp, cnp, 0,
                             0, 0, 0, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
}

static int virtiofs_vnop_readlink(struct vnop_readlink_args *ap) {
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_type != VLNK) return EINVAL;

    char *buf = _MALLOC(PATH_MAX, M_TEMP, M_WAITOK);
    if (!buf) return ENOMEM;

    uint32_t out_len = 0;
    int err = virtiofs_op_readlink(np->n_mp->m_dev, np->n_id, buf, PATH_MAX, &out_len);
    if (err == 0 && out_len > 0) {
        err = uiomove(buf, (int)out_len, uio);
    }
    _FREE(buf, M_TEMP);
    return err;
}

static int virtiofs_vnop_link(struct vnop_link_args *ap) {
    vnode_t vp = ap->a_vp;
    vnode_t tdvp = ap->a_tdvp;
    struct componentname *cnp = ap->a_cnp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    struct virtiofs_node *tdnp = vnode_to_vnode_data(tdvp);
    struct virtiofs_mount *vmp = tdnp->n_mp;

    if (vmp->m_rdonly) return EROFS;
    if (vnode_mount(vp) != vnode_mount(tdvp)) return EXDEV;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    struct virtiofs_attr attr;
    int err = virtiofs_op_link(vmp->m_dev, np->n_id, tdnp->n_id, name, &attr);
    if (err == 0) {
        cache_purge_negatives(tdvp);
        vnode_notify(vp, VNODE_EVENT_LINK, NULL);
        vnode_notify(tdvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    }
    return err;
}

static int virtiofs_vnop_mknod(struct vnop_mknod_args *ap) {
    vnode_t dvp = ap->a_dvp;
    vnode_t *vpp = ap->a_vpp;
    struct componentname *cnp = ap->a_cnp;
    struct vnode_attr *vap = ap->a_vap;
    struct virtiofs_node *dnp = vnode_to_vnode_data(dvp);
    struct virtiofs_mount *vmp = dnp->n_mp;

    *vpp = NULLVP;
    if (vmp->m_rdonly) return EROFS;
    if (cnp->cn_namelen >= 256) return ENAMETOOLONG;

    char name[256];
    bcopy(cnp->cn_nameptr, name, (size_t)cnp->cn_namelen);
    name[cnp->cn_namelen] = '\0';

    uint32_t mode = vtype_to_ifmt(vap->va_type) |
                    (VATTR_IS_ACTIVE(vap, va_mode) ? (vap->va_mode & 07777) : 0644);
    uint32_t rdev = VATTR_IS_ACTIVE(vap, va_rdev) ? (uint32_t)vap->va_rdev : 0;

    uint64_t new_id = 0;
    struct virtiofs_attr attr;
    bzero(&attr, sizeof(attr));

    int err = virtiofs_op_mknod(vmp->m_dev, dnp->n_id, name, mode, rdev,
                                &new_id, &attr);
    if (err != 0) return err;

    cache_purge_negatives(dvp);
    err = virtiofs_vget_node(vmp, new_id, &attr, dvp, cnp, 0,
                             0, 0, 0, vpp);
    if (err == 0) {
        vnode_notify(dvp, VNODE_EVENT_WRITE, NULL);
        add_fsevent(FSE_CREATE_FILE, ap->a_context, FSE_ARG_VNODE, *vpp, FSE_ARG_DONE);
    }
    return err;
}

/* =========================================================================
 * Extended Attributes (with fallback if transport lacks host xattrs)
 * ========================================================================= */

static int virtiofs_vnop_getxattr(struct vnop_getxattr_args *ap) {
    vnode_t vp = ap->a_vp;
    const char *name = ap->a_name;
    uio_t uio = ap->a_uio;
    size_t *sizep = ap->a_size;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    uint32_t cap = uio ? (uint32_t)uio_resid(uio) : 0;
    uint8_t *kbuf = NULL;
    if (uio && cap > 0) {
        if (cap > 65536u) cap = 65536u;
        kbuf = _MALLOC(cap, M_TEMP, M_WAITOK);
        if (!kbuf) return ENOMEM;
    }

    uint32_t out_sz = 0;
    int err = virtiofs_op_getxattr(np->n_mp->m_dev, np->n_id, name,
                                   uio ? kbuf : NULL, cap, &out_sz);
    if (err == 0) {
        if (!uio) {
            if (sizep) *sizep = out_sz;
        } else if (out_sz > 0) {
            err = uiomove((caddr_t)kbuf, (int)out_sz, uio);
        }
        if (kbuf) _FREE(kbuf, M_TEMP);
        return err;
    }
    if (kbuf) _FREE(kbuf, M_TEMP);

    if (err != ENOSYS && err != EOPNOTSUPP) {
        return err;
    }

    /* Fallback: in-memory xattr store */
    lck_mtx_lock(np->n_lock);
    struct virtiofs_xattr_ent *e = np->n_xattrs;
    while (e) {
        if (strcmp(e->xa_name, name) == 0) {
            if (!uio) {
                if (sizep) *sizep = e->xa_vallen;
                lck_mtx_unlock(np->n_lock);
                return 0;
            }
            if ((size_t)uio_resid(uio) < e->xa_vallen) {
                lck_mtx_unlock(np->n_lock);
                return ERANGE;
            }
            size_t vlen = e->xa_vallen;
            uint8_t *copy = NULL;
            if (vlen > 0) {
                copy = _MALLOC(vlen, M_TEMP, M_WAITOK);
                if (copy) bcopy(e->xa_val, copy, vlen);
            }
            lck_mtx_unlock(np->n_lock);
            if (vlen > 0) {
                if (!copy) return ENOMEM;
                err = uiomove((caddr_t)copy, (int)vlen, uio);
                _FREE(copy, M_TEMP);
                return err;
            }
            return 0;
        }
        e = e->xa_next;
    }
    lck_mtx_unlock(np->n_lock);
    return ENOATTR;
}

static int virtiofs_vnop_setxattr(struct vnop_setxattr_args *ap) {
    vnode_t vp = ap->a_vp;
    const char *name = ap->a_name;
    uio_t uio = ap->a_uio;
    int options = ap->a_options;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_mp->m_rdonly) return EROFS;

    size_t vlen = uio ? (size_t)uio_resid(uio) : 0;
    if (vlen > 65536u) return E2BIG;

    uint8_t *kbuf = NULL;
    if (vlen > 0) {
        kbuf = _MALLOC(vlen, M_TEMP, M_WAITOK);
        if (!kbuf) return ENOMEM;
        int uerr = uiomove((caddr_t)kbuf, (int)vlen, uio);
        if (uerr != 0) {
            _FREE(kbuf, M_TEMP);
            return uerr;
        }
    }

    uint32_t xflags = 0;
    if (options & XATTR_CREATE)  xflags |= VIRTIOFS_XATTR_CREATE;
    if (options & XATTR_REPLACE) xflags |= VIRTIOFS_XATTR_REPLACE;

    int err = virtiofs_op_setxattr(np->n_mp->m_dev, np->n_id, name,
                                   kbuf, (uint32_t)vlen, xflags);
    if (err == 0) {
        if (kbuf) _FREE(kbuf, M_TEMP);
        vnode_notify(vp, VNODE_EVENT_ATTRIB, NULL);
        add_fsevent(FSE_XATTR_MODIFIED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
        return 0;
    }

    if (err != ENOSYS && err != EOPNOTSUPP) {
        if (kbuf) _FREE(kbuf, M_TEMP);
        return err;
    }

    /* Fallback: in-memory xattr store */
    lck_mtx_lock(np->n_lock);
    struct virtiofs_xattr_ent *e = np->n_xattrs;
    while (e) {
        if (strcmp(e->xa_name, name) == 0) break;
        e = e->xa_next;
    }
    if (e && (options & XATTR_CREATE)) {
        lck_mtx_unlock(np->n_lock);
        if (kbuf) _FREE(kbuf, M_TEMP);
        return EEXIST;
    }
    if (!e && (options & XATTR_REPLACE)) {
        lck_mtx_unlock(np->n_lock);
        if (kbuf) _FREE(kbuf, M_TEMP);
        return ENOATTR;
    }
    if (e) {
        if (e->xa_val) _FREE(e->xa_val, M_TEMP);
        e->xa_val = kbuf;
        e->xa_vallen = vlen;
    } else {
        e = _MALLOC(sizeof(*e), M_TEMP, M_WAITOK | M_ZERO);
        if (!e) {
            lck_mtx_unlock(np->n_lock);
            if (kbuf) _FREE(kbuf, M_TEMP);
            return ENOMEM;
        }
        size_t nlen = strlen(name) + 1;
        e->xa_name = _MALLOC(nlen, M_TEMP, M_WAITOK);
        if (!e->xa_name) {
            _FREE(e, M_TEMP);
            lck_mtx_unlock(np->n_lock);
            if (kbuf) _FREE(kbuf, M_TEMP);
            return ENOMEM;
        }
        bcopy(name, e->xa_name, nlen);
        e->xa_namelen = nlen - 1;
        e->xa_val = kbuf;
        e->xa_vallen = vlen;
        e->xa_next = np->n_xattrs;
        np->n_xattrs = e;
    }
    lck_mtx_unlock(np->n_lock);
    vnode_notify(vp, VNODE_EVENT_ATTRIB, NULL);
    add_fsevent(FSE_XATTR_MODIFIED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
    return 0;
}

static int virtiofs_vnop_removexattr(struct vnop_removexattr_args *ap) {
    vnode_t vp = ap->a_vp;
    const char *name = ap->a_name;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_mp->m_rdonly) return EROFS;

    int err = virtiofs_op_removexattr(np->n_mp->m_dev, np->n_id, name);
    if (err == 0) {
        vnode_notify(vp, VNODE_EVENT_ATTRIB, NULL);
        add_fsevent(FSE_XATTR_REMOVED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
        return 0;
    }
    if (err != ENOSYS && err != EOPNOTSUPP) {
        return err;
    }

    /* Fallback: in-memory xattr store */
    lck_mtx_lock(np->n_lock);
    struct virtiofs_xattr_ent **pp = &np->n_xattrs;
    while (*pp) {
        if (strcmp((*pp)->xa_name, name) == 0) {
            struct virtiofs_xattr_ent *victim = *pp;
            *pp = victim->xa_next;
            lck_mtx_unlock(np->n_lock);
            if (victim->xa_name) _FREE(victim->xa_name, M_TEMP);
            if (victim->xa_val)  _FREE(victim->xa_val, M_TEMP);
            _FREE(victim, M_TEMP);
            vnode_notify(vp, VNODE_EVENT_ATTRIB, NULL);
            add_fsevent(FSE_XATTR_REMOVED, ap->a_context, FSE_ARG_VNODE, vp, FSE_ARG_DONE);
            return 0;
        }
        pp = &(*pp)->xa_next;
    }
    lck_mtx_unlock(np->n_lock);
    return ENOATTR;
}

static int virtiofs_name_in_list(const uint8_t *buf, size_t len, const char *name) {
    size_t pos = 0;
    while (pos < len) {
        const char *cur = (const char *)(buf + pos);
        size_t slen = strnlen(cur, len - pos);
        if (slen == 0) {
            pos++;
            continue;
        }
        if (strcmp(cur, name) == 0) {
            return 1;
        }
        pos += slen + 1;
    }
    return 0;
}

static int virtiofs_vnop_listxattr(struct vnop_listxattr_args *ap) {
    vnode_t vp = ap->a_vp;
    uio_t uio = ap->a_uio;
    size_t *sizep = ap->a_size;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    uint32_t backend_sz = 0;
    uint8_t *backend_buf = NULL;
    int err = virtiofs_op_listxattr(np->n_mp->m_dev, np->n_id, NULL, 0, &backend_sz);
    if (err == 0 && backend_sz > 0) {
        if (backend_sz > 65536u) backend_sz = 65536u;
        backend_buf = _MALLOC(backend_sz, M_TEMP, M_WAITOK);
        if (!backend_buf) return ENOMEM;
        uint32_t got = 0;
        err = virtiofs_op_listxattr(np->n_mp->m_dev, np->n_id, backend_buf, backend_sz, &got);
        if (err == 0) {
            backend_sz = got;
        } else {
            _FREE(backend_buf, M_TEMP);
            backend_buf = NULL;
            backend_sz = 0;
        }
    }
    if (err != 0 && err != ENOSYS && err != EOPNOTSUPP) {
        if (backend_buf) _FREE(backend_buf, M_TEMP);
        return err;
    }

    /* Merge backend xattr names with any fallback in-memory xattr names */
    lck_mtx_lock(np->n_lock);
    size_t extra_sz = 0;
    for (struct virtiofs_xattr_ent *e = np->n_xattrs; e != NULL; e = e->xa_next) {
        if (!backend_buf || !virtiofs_name_in_list(backend_buf, backend_sz, e->xa_name)) {
            extra_sz += e->xa_namelen + 1;
        }
    }
    size_t total = (size_t)backend_sz + extra_sz;

    if (!uio) {
        if (sizep) *sizep = total;
        lck_mtx_unlock(np->n_lock);
        if (backend_buf) _FREE(backend_buf, M_TEMP);
        return 0;
    }
    if ((size_t)uio_resid(uio) < total) {
        lck_mtx_unlock(np->n_lock);
        if (backend_buf) _FREE(backend_buf, M_TEMP);
        return ERANGE;
    }
    if (total == 0) {
        lck_mtx_unlock(np->n_lock);
        if (backend_buf) _FREE(backend_buf, M_TEMP);
        return 0;
    }

    char *listbuf = _MALLOC(total, M_TEMP, M_WAITOK);
    if (!listbuf) {
        lck_mtx_unlock(np->n_lock);
        if (backend_buf) _FREE(backend_buf, M_TEMP);
        return ENOMEM;
    }
    size_t pos = 0;
    if (backend_buf && backend_sz > 0) {
        bcopy(backend_buf, listbuf, backend_sz);
        pos += backend_sz;
    }
    for (struct virtiofs_xattr_ent *e = np->n_xattrs; e != NULL; e = e->xa_next) {
        if (!backend_buf || !virtiofs_name_in_list(backend_buf, backend_sz, e->xa_name)) {
            bcopy(e->xa_name, listbuf + pos, e->xa_namelen + 1);
            pos += e->xa_namelen + 1;
        }
    }
    lck_mtx_unlock(np->n_lock);

    if (backend_buf) _FREE(backend_buf, M_TEMP);
    err = uiomove(listbuf, (int)pos, uio);
    _FREE(listbuf, M_TEMP);
    return err;
}

/* =========================================================================
 * Sync, Ioctl (F_FULLFSYNC), Allocate, kqueue, Lifecycle, Pathconf
 * ========================================================================= */

static int virtiofs_vnop_fsync(struct vnop_fsync_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np->n_type == VREG) {
        off_t sz = ubc_getsize(vp);
        if (sz > 0) {
            ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
        }
    }

    lck_mtx_lock(np->n_lock);
    int has_fh = np->n_has_fh;
    uint64_t fh = np->n_fh;
    lck_mtx_unlock(np->n_lock);

    if (!has_fh) {
        return 0;
    }
    return virtiofs_op_fsync(np->n_mp->m_dev, np->n_id, fh);
}

static int virtiofs_vnop_ioctl(struct vnop_ioctl_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    switch (ap->a_command) {
    case F_FULLFSYNC:
    case F_BARRIERFSYNC: {
        if (np->n_type == VREG) {
            off_t sz = ubc_getsize(vp);
            if (sz > 0) {
                ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
            }
        }
        int err = virtiofs_ensure_open(np, O_RDONLY);
        if (err != 0) return err;
        return virtiofs_op_fsync(np->n_mp->m_dev, np->n_id, np->n_fh);
    }
    default:
        return ENOTTY;
    }
}

static int virtiofs_vnop_allocate(struct vnop_allocate_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);
    if (np->n_mp->m_rdonly) return EROFS;
    if (np->n_type != VREG) return EINVAL;

    int err = virtiofs_ensure_open(np, O_RDWR);
    if (err != 0) return err;

    err = virtiofs_op_fallocate(np->n_mp->m_dev, np->n_id, np->n_fh,
                                (uint64_t)ap->a_offset, (uint64_t)ap->a_length, 0);
    if (err == 0) {
        if (ap->a_bytesallocated) *ap->a_bytesallocated = ap->a_length;
        off_t new_end = ap->a_offset + ap->a_length;
        if (new_end > ubc_getsize(vp)) {
            np->n_size = new_end;
            ubc_setsize(vp, new_end);
        }
    }
    return err;
}

static int virtiofs_vnop_kqfilt_add(struct vnop_kqfilt_add_args *ap) {
#pragma unused(ap)
    /* EVFILT_VNODE knotes are attached by XNU vn_kqfilter and triggered via vnode_notify() */
    return 0;
}

static int virtiofs_vnop_inactive(struct vnop_inactive_args *ap) {
    vnode_t vp = ap->a_vp;
    struct virtiofs_node *np = vnode_to_vnode_data(vp);

    if (np) {
        if (np->n_type == VREG) {
            off_t sz = ubc_getsize(vp);
            if (sz > 0) {
                ubc_msync(vp, 0, sz, NULL, UBC_PUSHDIRTY | UBC_SYNC);
            }
        }
        lck_mtx_lock(np->n_lock);
        if (np->n_has_fh && np->n_open_count == 0 && np->n_mmapped == 0) {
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
    uint32_t bkt = virtiofs_ino_bucket(np->n_ino);

    cache_purge(vp);

    lck_mtx_lock(vmp->m_lock);
    struct virtiofs_node **pp = &vmp->m_hash[bkt];
    while (*pp) {
        if (*pp == np) {
            *pp = np->n_hash_next;
            break;
        }
        pp = &(*pp)->n_hash_next;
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

    virtiofs_xattr_free_all(np);
    lck_mtx_free(np->n_lock, g_vfs_lck_grp);
    _FREE(np, M_TEMP);
    return 0;
}

static int virtiofs_vnop_pathconf(struct vnop_pathconf_args *ap) {
    struct virtiofs_node *np = vnode_to_vnode_data(ap->a_vp);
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
        *ap->a_retval = (np && np->n_mp) ? np->n_mp->m_case_sensitive : 1;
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
    { &vnop_default_desc,         (vnop_t *)vn_default_error },
    { &vnop_lookup_desc,          (vnop_t *)virtiofs_vnop_lookup },
    { &vnop_getattr_desc,         (vnop_t *)virtiofs_vnop_getattr },
    { &vnop_setattr_desc,         (vnop_t *)virtiofs_vnop_setattr },
    { &vnop_open_desc,            (vnop_t *)virtiofs_vnop_open },
    { &vnop_close_desc,           (vnop_t *)virtiofs_vnop_close },
    { &vnop_read_desc,            (vnop_t *)virtiofs_vnop_read },
    { &vnop_write_desc,           (vnop_t *)virtiofs_vnop_write },
    { &vnop_mmap_desc,            (vnop_t *)virtiofs_vnop_mmap },
    { &vnop_mnomap_desc,          (vnop_t *)virtiofs_vnop_mnomap },
    { &vnop_pagein_desc,          (vnop_t *)virtiofs_vnop_pagein },
    { &vnop_pageout_desc,         (vnop_t *)virtiofs_vnop_pageout },
    { &vnop_readdir_desc,         (vnop_t *)virtiofs_vnop_readdir },
    { &vnop_getattrlistbulk_desc, (vnop_t *)virtiofs_vnop_getattrlistbulk },
    { &vnop_create_desc,          (vnop_t *)virtiofs_vnop_create },
    { &vnop_remove_desc,          (vnop_t *)virtiofs_vnop_remove },
    { &vnop_mkdir_desc,           (vnop_t *)virtiofs_vnop_mkdir },
    { &vnop_rmdir_desc,           (vnop_t *)virtiofs_vnop_rmdir },
    { &vnop_rename_desc,          (vnop_t *)virtiofs_vnop_rename },
    { &vnop_symlink_desc,         (vnop_t *)virtiofs_vnop_symlink },
    { &vnop_readlink_desc,        (vnop_t *)virtiofs_vnop_readlink },
    { &vnop_link_desc,            (vnop_t *)virtiofs_vnop_link },
    { &vnop_mknod_desc,           (vnop_t *)virtiofs_vnop_mknod },
    { &vnop_getxattr_desc,        (vnop_t *)virtiofs_vnop_getxattr },
    { &vnop_setxattr_desc,        (vnop_t *)virtiofs_vnop_setxattr },
    { &vnop_removexattr_desc,     (vnop_t *)virtiofs_vnop_removexattr },
    { &vnop_listxattr_desc,       (vnop_t *)virtiofs_vnop_listxattr },
    { &vnop_fsync_desc,           (vnop_t *)virtiofs_vnop_fsync },
    { &vnop_ioctl_desc,           (vnop_t *)virtiofs_vnop_ioctl },
    { &vnop_allocate_desc,        (vnop_t *)virtiofs_vnop_allocate },
    { &vnop_kqfilt_add_desc,      (vnop_t *)virtiofs_vnop_kqfilt_add },
    { &vnop_inactive_desc,        (vnop_t *)virtiofs_vnop_inactive },
    { &vnop_reclaim_desc,         (vnop_t *)virtiofs_vnop_reclaim },
    { &vnop_pathconf_desc,        (vnop_t *)virtiofs_vnop_pathconf },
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
