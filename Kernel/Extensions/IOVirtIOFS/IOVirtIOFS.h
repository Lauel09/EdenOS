/*
 * IOVirtIOFS.h - VirtIO-FS (FUSE-over-virtio PCI) and VirtIO-9P (9P2000.L
 * over virtio PCI) shared filesystem driver and VFS bridge for EdenOS.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef _IOVIRTIOFS_H_
#define _IOVIRTIOFS_H_

#include <stdint.h>
#include <sys/types.h>

#define VIRTIOFS_MOUNT_MAGIC 0x56465331u /* "VFS1" */
#define VIRTIOFS_TAG_MAX     64

struct virtiofs_mount_args {
    uint32_t magic;
    uint32_t flags;
    char     tag[VIRTIOFS_TAG_MAX];
};

#ifdef KERNEL

#ifdef __cplusplus
extern "C" {
#endif

struct virtiofs_attr {
    uint64_t ino;
    uint64_t size;
    uint64_t blocks;
    uint32_t mode;
    uint32_t nlink;
    uint32_t uid;
    uint32_t gid;
    uint32_t blksize;
    int64_t  atime_sec;
    int32_t  atime_nsec;
    int64_t  mtime_sec;
    int32_t  mtime_nsec;
    int64_t  ctime_sec;
    int32_t  ctime_nsec;
};

struct virtiofs_statfs {
    uint64_t blocks;
    uint64_t bfree;
    uint64_t bavail;
    uint64_t files;
    uint64_t ffree;
    uint32_t bsize;
    uint32_t namelen;
};

struct virtiofs_dirent {
    uint64_t ino;
    uint64_t off;
    uint8_t  type; /* DT_REG, DT_DIR, DT_LNK, etc. */
    uint16_t namelen;
    char     name[256];
};

/* Setattr mask bits */
#define VFS_SETATTR_MODE  (1u << 0)
#define VFS_SETATTR_UID   (1u << 1)
#define VFS_SETATTR_GID   (1u << 2)
#define VFS_SETATTR_SIZE  (1u << 3)
#define VFS_SETATTR_ATIME (1u << 4)
#define VFS_SETATTR_MTIME (1u << 5)

typedef void *virtiofs_dev_t;

/* VFS registration (called once by IOVirtIOFS::start) */
int  virtiofs_vfs_register(void);
void virtiofs_vfs_unregister(void);

/* Device lookup by mount tag */
virtiofs_dev_t virtiofs_dev_find(const char *tag);
void           virtiofs_dev_release(virtiofs_dev_t dev);
const char    *virtiofs_dev_tag(virtiofs_dev_t dev);
uint64_t       virtiofs_dev_root_id(virtiofs_dev_t dev);

/* Unified backend operations (dispatches to FUSE-over-virtio or 9P2000.L) */
int virtiofs_op_lookup(virtiofs_dev_t dev, uint64_t parent_id,
                       const char *name, uint64_t *out_id,
                       struct virtiofs_attr *out_attr);
int virtiofs_op_getattr(virtiofs_dev_t dev, uint64_t node_id,
                        struct virtiofs_attr *out_attr);
int virtiofs_op_setattr(virtiofs_dev_t dev, uint64_t node_id,
                        uint32_t mask, const struct virtiofs_attr *in_attr,
                        struct virtiofs_attr *out_attr);
int virtiofs_op_open(virtiofs_dev_t dev, uint64_t node_id, int is_dir,
                     uint32_t open_flags, uint64_t *out_fh);
int virtiofs_op_close(virtiofs_dev_t dev, uint64_t node_id, int is_dir,
                      uint64_t fh);
int virtiofs_op_read(virtiofs_dev_t dev, uint64_t node_id, uint64_t fh,
                     uint64_t offset, void *buf, uint32_t len,
                     uint32_t *out_read);
int virtiofs_op_write(virtiofs_dev_t dev, uint64_t node_id, uint64_t fh,
                      uint64_t offset, const void *buf, uint32_t len,
                      uint32_t *out_written);
int virtiofs_op_create(virtiofs_dev_t dev, uint64_t parent_id,
                       const char *name, uint32_t mode, uint32_t open_flags,
                       uint64_t *out_id, uint64_t *out_fh,
                       struct virtiofs_attr *out_attr);
int virtiofs_op_unlink(virtiofs_dev_t dev, uint64_t parent_id,
                       const char *name, int is_dir);
int virtiofs_op_mkdir(virtiofs_dev_t dev, uint64_t parent_id,
                      const char *name, uint32_t mode,
                      uint64_t *out_id, struct virtiofs_attr *out_attr);
int virtiofs_op_rename(virtiofs_dev_t dev, uint64_t old_parent_id,
                       const char *old_name, uint64_t new_parent_id,
                       const char *new_name);
int virtiofs_op_readdir(virtiofs_dev_t dev, uint64_t dir_id, uint64_t fh,
                        uint64_t offset, struct virtiofs_dirent *entries,
                        int max_entries, int *out_count);
int virtiofs_op_fsync(virtiofs_dev_t dev, uint64_t node_id, uint64_t fh);
int virtiofs_op_statfs(virtiofs_dev_t dev, struct virtiofs_statfs *out_st);
void virtiofs_op_forget(virtiofs_dev_t dev, uint64_t node_id);

#ifdef __cplusplus
}

#include <IOKit/IOService.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>
#include "IOVirtIOTransport.h"

enum VirtIOFSProto {
    kProtoVirtIOFS = 1, /* PCI 0x105A (FUSE-over-virtio) */
    kProtoVirtIO9P = 2, /* PCI 0x1049 / 0x1009 (9P2000.L over virtio) */
};

class IOVirtIOFS : public IOService {
    OSDeclareDefaultStructors(IOVirtIOFS);

public:
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;
    virtual void free() override;

    const char *tag() const { return fTag; }
    VirtIOFSProto proto() const { return fProto; }
    uint64_t rootId() const { return fRootId; }

    int opLookup(uint64_t parentId, const char *name, uint64_t *outId, struct virtiofs_attr *outAttr);
    int opGetattr(uint64_t nodeId, struct virtiofs_attr *outAttr);
    int opSetattr(uint64_t nodeId, uint32_t mask, const struct virtiofs_attr *inAttr, struct virtiofs_attr *outAttr);
    int opOpen(uint64_t nodeId, bool isDir, uint32_t openFlags, uint64_t *outFh);
    int opClose(uint64_t nodeId, bool isDir, uint64_t fh);
    int opRead(uint64_t nodeId, uint64_t fh, uint64_t offset, void *buf, uint32_t len, uint32_t *outRead);
    int opWrite(uint64_t nodeId, uint64_t fh, uint64_t offset, const void *buf, uint32_t len, uint32_t *outWritten);
    int opCreate(uint64_t parentId, const char *name, uint32_t mode, uint32_t openFlags,
                 uint64_t *outId, uint64_t *outFh, struct virtiofs_attr *outAttr);
    int opUnlink(uint64_t parentId, const char *name, bool isDir);
    int opMkdir(uint64_t parentId, const char *name, uint32_t mode,
                uint64_t *outId, struct virtiofs_attr *outAttr);
    int opRename(uint64_t oldParentId, const char *oldName, uint64_t newParentId, const char *newName);
    int opReaddir(uint64_t dirId, uint64_t fh, uint64_t offset,
                  struct virtiofs_dirent *entries, int maxEntries, int *outCount);
    int opFsync(uint64_t nodeId, uint64_t fh);
    int opStatfs(struct virtiofs_statfs *outSt);
    void opForget(uint64_t nodeId);

private:
    bool initVirtIOFS();
    bool initVirtIO9P();

    /* Low-level VirtIO DMA RPC (caller holds fIoLock) */
    int submitSync(VirtQueue *vq, uint32_t outLen, uint32_t inMaxLen, uint32_t *outUsed);

    /* FUSE-over-virtio helpers (caller holds fIoLock) */
    int fuseCall(uint32_t opcode, uint64_t nodeid,
                 const void *inPayload, uint32_t inLen,
                 void *outPayload, uint32_t outCap, uint32_t *outActual);

    /* 9P2000.L helpers (caller holds fIoLock) */
    uint32_t allocFid();
    int p9Call(uint8_t type, uint32_t bodyLen, uint8_t *outType, uint32_t *outBodyLen);
    int p9WalkClone(uint32_t fid, const char *name, uint32_t newfid);
    int p9Clunk(uint32_t fid);
    int p9GetattrFid(uint32_t fid, struct virtiofs_attr *outAttr);

    IOPCIDevice              *fPCIDevice;
    IOVirtIOTransport         fTransport;
    VirtIOFSProto             fProto;
    VirtQueue                 fHiprioVq;
    VirtQueue                 fReqVq;
    bool                      fHasHiprioVq;
    bool                      fHasReqVq;

    IOBufferMemoryDescriptor *fReqBuf;
    IOBufferMemoryDescriptor *fRespBuf;
    uint8_t                  *fReqVirt;
    uint8_t                  *fRespVirt;
    uint64_t                  fReqPhys;
    uint64_t                  fRespPhys;

    IOLock                   *fIoLock;
    char                      fTag[VIRTIOFS_TAG_MAX];
    uint64_t                  fRootId;
    uint64_t                  fFuseUnique;
    uint32_t                  fP9Msize;
    uint16_t                  fP9Tag;
    uint32_t                  fNextFid;
    bool                      fRegistered;
};

#endif /* __cplusplus */
#endif /* KERNEL */
#endif /* _IOVIRTIOFS_H_ */
