/*
 * IOVirtIOFS.cpp - VirtIO-FS (FUSE-over-virtio PCI 0x105A) and VirtIO-9P
 * (9P2000.L-over-virtio PCI 0x1049/0x1009) driver for EdenOS.
 *
 * Discovers VirtIO 1.0 PCI capabilities dynamically through IOVirtIOTransport
 * (DT PCIe ECAM on arm64, ACPI/PCI on amd64; zero hardcoded addresses).
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include "IOVirtIOFS.h"

#include <IOKit/IOLib.h>
#include <sys/errno.h>
#include <sys/stat.h>
#include <sys/dirent.h>
#include <sys/fcntl.h>
#include <string.h>

#define super IOService
OSDefineMetaClassAndStructors(IOVirtIOFS, IOService);

static const uint32_t kDmaBufSize = 256u * 1024u;
static const uint32_t kMaxIoChunk = 128u * 1024u;
static const unsigned kRpcTimeoutMs = 10000u;

/* ---- Global device registry (tag -> IOVirtIOFS*) ---- */
static const int kMaxVirtIOFSDevs = 16;
static IOLock      *g_regLock = NULL;
static IOVirtIOFS  *g_devs[kMaxVirtIOFSDevs];
static bool         g_vfsRegistered = false;

static void
ensureRegLock()
{
    if (!g_regLock) {
        g_regLock = IOLockAlloc();
    }
}

/* ---- Linux -> Darwin errno mapping for FUSE / 9P2000.L ---- */
static int
linuxErrnoToDarwin(uint32_t le)
{
    switch (le) {
    case 0:   return 0;
    case 11:  return EAGAIN;
    case 35:  return EDEADLK;
    case 36:  return ENAMETOOLONG;
    case 37:  return ENOLCK;
    case 38:  return ENOSYS;
    case 39:  return ENOTEMPTY;
    case 40:  return ELOOP;
    case 61:  return ENODATA;
    case 95:  return EOPNOTSUPP;
    default:  return (le <= 106) ? (int)le : EIO;
    }
}

/* ---- Little-endian wire encoding helpers ---- */
static inline void putU8(uint8_t *p, uint32_t *off, uint8_t v)   { p[(*off)++] = v; }
static inline void putU16(uint8_t *p, uint32_t *off, uint16_t v) {
    p[*off] = (uint8_t)(v & 0xff); p[*off + 1] = (uint8_t)(v >> 8); *off += 2;
}
static inline void putU32(uint8_t *p, uint32_t *off, uint32_t v) {
    p[*off] = (uint8_t)(v & 0xff); p[*off + 1] = (uint8_t)((v >> 8) & 0xff);
    p[*off + 2] = (uint8_t)((v >> 16) & 0xff); p[*off + 3] = (uint8_t)(v >> 24);
    *off += 4;
}
static inline void putU64(uint8_t *p, uint32_t *off, uint64_t v) {
    putU32(p, off, (uint32_t)(v & 0xffffffffu));
    putU32(p, off, (uint32_t)(v >> 32));
}
static inline void putP9Str(uint8_t *p, uint32_t *off, const char *s) {
    uint16_t n = (uint16_t)strlen(s);
    putU16(p, off, n);
    if (n) { memcpy(p + *off, s, n); *off += n; }
}

static inline uint8_t  getU8(const uint8_t *p, uint32_t *off)  { return p[(*off)++]; }
static inline uint16_t getU16(const uint8_t *p, uint32_t *off) {
    uint16_t v = (uint16_t)p[*off] | ((uint16_t)p[*off + 1] << 8); *off += 2; return v;
}
static inline uint32_t getU32(const uint8_t *p, uint32_t *off) {
    uint32_t v = (uint32_t)p[*off] | ((uint32_t)p[*off + 1] << 8) |
                 ((uint32_t)p[*off + 2] << 16) | ((uint32_t)p[*off + 3] << 24);
    *off += 4; return v;
}
static inline uint64_t getU64(const uint8_t *p, uint32_t *off) {
    uint64_t lo = getU32(p, off);
    uint64_t hi = getU32(p, off);
    return lo | (hi << 32);
}

/* ---- FUSE 7.31 protocol definitions ---- */
enum {
    FUSE_LOOKUP      = 1,
    FUSE_FORGET      = 2,
    FUSE_GETATTR     = 3,
    FUSE_SETATTR     = 4,
    FUSE_MKDIR       = 9,
    FUSE_UNLINK      = 10,
    FUSE_RMDIR       = 11,
    FUSE_RENAME      = 12,
    FUSE_OPEN        = 14,
    FUSE_READ        = 15,
    FUSE_WRITE       = 16,
    FUSE_STATFS      = 17,
    FUSE_RELEASE     = 18,
    FUSE_FSYNC       = 20,
    FUSE_INIT        = 26,
    FUSE_OPENDIR     = 27,
    FUSE_READDIR     = 28,
    FUSE_RELEASEDIR  = 29,
    FUSE_CREATE      = 35,
};

#define FATTR_MODE  (1u << 0)
#define FATTR_UID   (1u << 1)
#define FATTR_GID   (1u << 2)
#define FATTR_SIZE  (1u << 3)
#define FATTR_ATIME (1u << 4)
#define FATTR_MTIME (1u << 5)

struct fuse_in_header {
    uint32_t len;
    uint32_t opcode;
    uint64_t unique;
    uint64_t nodeid;
    uint32_t uid;
    uint32_t gid;
    uint32_t pid;
    uint32_t padding;
};

struct fuse_out_header {
    uint32_t len;
    int32_t  error;
    uint64_t unique;
};

struct fuse_attr {
    uint64_t ino;
    uint64_t size;
    uint64_t blocks;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
    uint32_t atimensec;
    uint32_t mtimensec;
    uint32_t ctimensec;
    uint32_t mode;
    uint32_t nlink;
    uint32_t uid;
    uint32_t gid;
    uint32_t rdev;
    uint32_t blksize;
    uint32_t flags;
};

struct fuse_entry_out {
    uint64_t nodeid;
    uint64_t generation;
    uint64_t entry_valid;
    uint64_t attr_valid;
    uint32_t entry_valid_nsec;
    uint32_t attr_valid_nsec;
    struct fuse_attr attr;
};

struct fuse_getattr_in  { uint32_t getattr_flags; uint32_t dummy; uint64_t fh; };
struct fuse_attr_out    { uint64_t attr_valid; uint32_t attr_valid_nsec; uint32_t dummy; struct fuse_attr attr; };
struct fuse_setattr_in  {
    uint32_t valid; uint32_t padding; uint64_t fh; uint64_t size; uint64_t lock_owner;
    uint64_t atime; uint64_t mtime; uint64_t ctime;
    uint32_t atimensec; uint32_t mtimensec; uint32_t ctimensec;
    uint32_t mode; uint32_t unused4; uint32_t uid; uint32_t gid; uint32_t unused5;
};
struct fuse_open_in     { uint32_t flags; uint32_t open_flags; };
struct fuse_open_out    { uint64_t fh; uint32_t open_flags; uint32_t padding; };
struct fuse_release_in  { uint64_t fh; uint32_t flags; uint32_t release_flags; uint64_t lock_owner; };
struct fuse_read_in     { uint64_t fh; uint64_t offset; uint32_t size; uint32_t read_flags; uint64_t lock_owner; uint32_t flags; uint32_t padding; };
struct fuse_write_in    { uint64_t fh; uint64_t offset; uint32_t size; uint32_t write_flags; uint64_t lock_owner; uint32_t flags; uint32_t padding; };
struct fuse_write_out   { uint32_t size; uint32_t padding; };
struct fuse_create_in   { uint32_t flags; uint32_t mode; uint32_t umask; uint32_t open_flags; };
struct fuse_mkdir_in    { uint32_t mode; uint32_t umask; };
struct fuse_rename_in   { uint64_t newdir; };
struct fuse_fsync_in    { uint64_t fh; uint32_t fsync_flags; uint32_t padding; };
struct fuse_forget_in   { uint64_t nlookup; };
struct fuse_init_in     { uint32_t major; uint32_t minor; uint32_t max_readahead; uint32_t flags; };
struct fuse_init_out    {
    uint32_t major; uint32_t minor; uint32_t max_readahead; uint32_t flags;
    uint16_t max_background; uint16_t congestion_threshold; uint32_t max_write;
    uint32_t time_gran; uint16_t max_pages; uint16_t map_alignment; uint32_t unused[8];
};
struct fuse_kstatfs     {
    uint64_t blocks; uint64_t bfree; uint64_t bavail; uint64_t files; uint64_t ffree;
    uint32_t bsize; uint32_t namelen; uint32_t frsize; uint32_t padding; uint32_t spare[6];
};
struct fuse_dirent_wire { uint64_t ino; uint64_t off; uint32_t namelen; uint32_t type; };

static void
fuseAttrToCommon(const struct fuse_attr *fa, struct virtiofs_attr *out)
{
    memset(out, 0, sizeof(*out));
    out->ino        = fa->ino;
    out->size       = fa->size;
    out->blocks     = fa->blocks;
    out->mode       = fa->mode;
    out->nlink      = fa->nlink ? fa->nlink : 1;
    out->uid        = fa->uid;
    out->gid        = fa->gid;
    out->blksize    = fa->blksize ? fa->blksize : 4096;
    out->atime_sec  = (int64_t)fa->atime;
    out->atime_nsec = (int32_t)fa->atimensec;
    out->mtime_sec  = (int64_t)fa->mtime;
    out->mtime_nsec = (int32_t)fa->mtimensec;
    out->ctime_sec  = (int64_t)fa->ctime;
    out->ctime_nsec = (int32_t)fa->ctimensec;
}

/* ---- 9P2000.L protocol definitions ---- */
enum {
    VIRTIO_9P_F_MOUNT_TAG = (1u << 0),
    P9_RLERROR   = 7,
    P9_TSTATFS   = 8,   P9_RSTATFS   = 9,
    P9_TLOPEN    = 12,  P9_RLOPEN    = 13,
    P9_TLCREATE  = 14,  P9_RLCREATE  = 15,
    P9_TGETATTR  = 24,  P9_RGETATTR  = 25,
    P9_TSETATTR  = 26,  P9_RSETATTR  = 27,
    P9_TREADDIR  = 40,  P9_RREADDIR  = 41,
    P9_TFSYNC    = 50,  P9_RFSYNC    = 51,
    P9_TMKDIR    = 72,  P9_RMKDIR    = 73,
    P9_TRENAMEAT = 74,  P9_RRENAMEAT = 75,
    P9_TUNLINKAT = 76,  P9_RUNLINKAT = 77,
    P9_TVERSION  = 100, P9_RVERSION  = 101,
    P9_TATTACH   = 104, P9_RATTACH   = 105,
    P9_TWALK     = 110, P9_RWALK     = 111,
    P9_TREAD     = 116, P9_RREAD     = 117,
    P9_TWRITE    = 118, P9_RWRITE    = 119,
    P9_TCLUNK    = 120, P9_RCLUNK    = 121,
};

#define P9_NOFID       0xffffffffu
#define P9_NOTAG       0xffffu
#define P9_GETATTR_BASIC 0x000007ffULL
#define P9_AT_REMOVEDIR  0x200u
#define P9_SETATTR_MODE  0x00000001u
#define P9_SETATTR_UID   0x00000002u
#define P9_SETATTR_GID   0x00000004u
#define P9_SETATTR_SIZE  0x00000008u
#define P9_SETATTR_ATIME 0x00000010u
#define P9_SETATTR_MTIME 0x00000020u
#define P9_SETATTR_ATIME_SET 0x00000080u
#define P9_SETATTR_MTIME_SET 0x00000100u

/* Convert Darwin open flags to Linux O_* flags for 9P2000.L / FUSE */
static uint32_t
darwinOpenFlagsToLinux(uint32_t f)
{
    uint32_t out = f & O_ACCMODE; /* O_RDONLY=0, O_WRONLY=1, O_RDWR=2 match */
    if (f & O_APPEND) out |= 02000u; /* Linux O_APPEND */
    if (f & O_TRUNC)  out |= 01000u; /* Linux O_TRUNC */
    return out;
}

/* ---- IOService lifecycle ---- */

bool
IOVirtIOFS::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    fPCIDevice = OSDynamicCast(IOPCIDevice, provider);
    if (!fPCIDevice)
        return false;

    fPCIDevice->retain();
    if (!fPCIDevice->open(this)) {
        IOLog("IOVirtIOFS: failed to open PCI device\n");
        return false;
    }

    uint16_t devId = fPCIDevice->configRead16(kIOPCIConfigDeviceID);
    if (devId == 0x105a) {
        fProto = kProtoVirtIOFS;
    } else if (devId == 0x1049 || devId == 0x1009) {
        fProto = kProtoVirtIO9P;
    } else {
        IOLog("IOVirtIOFS: unsupported PCI device ID 0x%04x\n", devId);
        fPCIDevice->close(this);
        return false;
    }

    if (!fTransport.attach(fPCIDevice)) {
        IOLog("IOVirtIOFS: failed to map virtio-pci capabilities (devId=0x%04x)\n", devId);
        fPCIDevice->close(this);
        return false;
    }

    fIoLock = IOLockAlloc();
    if (!fIoLock) {
        fTransport.detach();
        fPCIDevice->close(this);
        return false;
    }

    fReqBuf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIODirectionInOut | kIOMemoryPhysicallyContiguous,
        kDmaBufSize, 0xfffffffffffff000ULL);
    fRespBuf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIODirectionInOut | kIOMemoryPhysicallyContiguous,
        kDmaBufSize, 0xfffffffffffff000ULL);
    if (!fReqBuf || !fRespBuf ||
        fReqBuf->prepare() != kIOReturnSuccess ||
        fRespBuf->prepare() != kIOReturnSuccess) {
        IOLog("IOVirtIOFS: failed to allocate DMA buffers\n");
        stop(provider);
        return false;
    }
    fReqVirt  = (uint8_t *)fReqBuf->getBytesNoCopy();
    fRespVirt = (uint8_t *)fRespBuf->getBytesNoCopy();
    fReqPhys  = fReqBuf->getPhysicalAddress();
    fRespPhys = fRespBuf->getPhysicalAddress();

    fFuseUnique = 1;
    fP9Msize    = 131072u;
    fP9Tag      = 1;
    fNextFid    = 2; /* fid 1 is root */

    bool ok = (fProto == kProtoVirtIOFS) ? initVirtIOFS() : initVirtIO9P();
    if (!ok) {
        IOLog("IOVirtIOFS: protocol init failed (proto=%d)\n", (int)fProto);
        stop(provider);
        return false;
    }

    ensureRegLock();
    IOLockLock(g_regLock);
    for (int i = 0; i < kMaxVirtIOFSDevs; i++) {
        if (!g_devs[i]) {
            this->retain();
            g_devs[i] = this;
            fRegistered = true;
            break;
        }
    }
    if (!g_vfsRegistered) {
        if (virtiofs_vfs_register() == 0)
            g_vfsRegistered = true;
    }
    IOLockUnlock(g_regLock);

    IOLog("IOVirtIOFS: attached %s tag='%s' (devId=0x%04x, root=%llu)\n",
          fProto == kProtoVirtIOFS ? "virtio-fs(FUSE)" : "virtio-9p(9P2000.L)",
          fTag, devId, (unsigned long long)fRootId);
    registerService();
    return true;
}

void
IOVirtIOFS::stop(IOService *provider)
{
    if (fRegistered && g_regLock) {
        IOLockLock(g_regLock);
        for (int i = 0; i < kMaxVirtIOFSDevs; i++) {
            if (g_devs[i] == this) {
                g_devs[i] = NULL;
                this->release();
                break;
            }
        }
        IOLockUnlock(g_regLock);
        fRegistered = false;
    }
    if (fHasReqVq) { fTransport.freeQueue(&fReqVq); fHasReqVq = false; }
    if (fHasHiprioVq) { fTransport.freeQueue(&fHiprioVq); fHasHiprioVq = false; }
    fTransport.detach();
    if (fPCIDevice) {
        if (fPCIDevice->isOpen(this))
            fPCIDevice->close(this);
    }
    super::stop(provider);
}

void
IOVirtIOFS::free()
{
    if (fReqBuf)  { fReqBuf->complete(); fReqBuf->release(); fReqBuf = NULL; }
    if (fRespBuf) { fRespBuf->complete(); fRespBuf->release(); fRespBuf = NULL; }
    if (fIoLock)  { IOLockFree(fIoLock); fIoLock = NULL; }
    if (fPCIDevice) { fPCIDevice->release(); fPCIDevice = NULL; }
    super::free();
}

static inline uint8_t mmioRead8(volatile uint8_t *base, uint32_t off) {
#if defined(__aarch64__)
    uint8_t val;
    volatile uint8_t *addr = base + off;
    __asm__ volatile("ldrb %w0, [%1]" : "=r"(val) : "r"(addr) : "memory");
    return val;
#else
    return base[off];
#endif
}

/* ---- VirtIO-FS (FUSE) & VirtIO-9P initialization ---- */

bool
IOVirtIOFS::initVirtIOFS()
{
    if (!fTransport.negotiateFeatures(0))
        return false;

    volatile uint8_t *cfg = fTransport.deviceConfig();
    if (!cfg)
        return false;
    memset(fTag, 0, sizeof(fTag));
    for (uint32_t i = 0; i < 36; i++)
        fTag[i] = (char)mmioRead8(cfg, i);
    fTag[36] = '\0';

    if (!fTransport.initQueue(&fHiprioVq, 0, 64))
        return false;
    fHasHiprioVq = true;
    if (!fTransport.initQueue(&fReqVq, 1, 64))
        return false;
    fHasReqVq = true;

    fTransport.setDriverOk();
    fRootId = 1; /* FUSE_ROOT_ID */

    /* Send FUSE_INIT */
    struct fuse_init_in initIn;
    struct fuse_init_out initOut;
    memset(&initIn, 0, sizeof(initIn));
    memset(&initOut, 0, sizeof(initOut));
    initIn.major = 7;
    initIn.minor = 31;
    initIn.max_readahead = kMaxIoChunk;
    initIn.flags = 0;

    uint32_t outLen = 0;
    IOLockLock(fIoLock);
    int err = fuseCall(FUSE_INIT, 0, &initIn, sizeof(initIn),
                       &initOut, sizeof(initOut), &outLen);
    IOLockUnlock(fIoLock);
    return (err == 0);
}

bool
IOVirtIOFS::initVirtIO9P()
{
    uint32_t devFeat = fTransport.deviceFeaturesLow();
    uint32_t drvFeat = devFeat & VIRTIO_9P_F_MOUNT_TAG;
    if (!fTransport.negotiateFeatures(drvFeat))
        return false;

    volatile uint8_t *cfg = fTransport.deviceConfig();
    memset(fTag, 0, sizeof(fTag));
    if (cfg && (drvFeat & VIRTIO_9P_F_MOUNT_TAG)) {
        uint16_t tlen = (uint16_t)mmioRead8(cfg, 0) | ((uint16_t)mmioRead8(cfg, 1) << 8);
        if (tlen >= VIRTIOFS_TAG_MAX) tlen = VIRTIOFS_TAG_MAX - 1;
        for (uint16_t i = 0; i < tlen; i++)
            fTag[i] = (char)mmioRead8(cfg, 2u + i);
        fTag[tlen] = '\0';
    } else {
        strlcpy(fTag, "hostshare", sizeof(fTag));
    }

    if (!fTransport.initQueue(&fReqVq, 0, 64))
        return false;
    fHasReqVq = true;
    fTransport.setDriverOk();

    IOLockLock(fIoLock);

    /* 1. Tversion("9P2000.L", 131072) */
    uint32_t off = 7;
    putU32(fReqVirt, &off, fP9Msize);
    putP9Str(fReqVirt, &off, "9P2000.L");
    uint16_t savedTag = fP9Tag;
    fP9Tag = P9_NOTAG;
    uint8_t rtype = 0;
    uint32_t rlen = 0;
    int err = p9Call(P9_TVERSION, off - 7, &rtype, &rlen);
    fP9Tag = savedTag;
    if (err != 0 || rtype != P9_RVERSION || rlen < 4) {
        IOLockUnlock(fIoLock);
        IOLog("IOVirtIOFS: 9P Tversion failed err=%d rtype=%u\n", err, rtype);
        return false;
    }
    uint32_t roff = 7;
    uint32_t srvMsize = getU32(fRespVirt, &roff);
    if (srvMsize < fP9Msize && srvMsize >= 8192)
        fP9Msize = srvMsize;

    /* 2. Tattach(fid=1, afid=NOFID, uname="root", aname="", n_uname=0) */
    off = 7;
    putU32(fReqVirt, &off, 1u);
    putU32(fReqVirt, &off, P9_NOFID);
    putP9Str(fReqVirt, &off, "root");
    putP9Str(fReqVirt, &off, "");
    putU32(fReqVirt, &off, 0u);
    err = p9Call(P9_TATTACH, off - 7, &rtype, &rlen);
    IOLockUnlock(fIoLock);
    if (err != 0 || rtype != P9_RATTACH) {
        IOLog("IOVirtIOFS: 9P Tattach failed err=%d rtype=%u\n", err, rtype);
        return false;
    }

    fRootId = 1;
    return true;
}

/* ---- Low-level VirtIO DMA submit + poll ---- */

int
IOVirtIOFS::submitSync(VirtQueue *vq, uint32_t outLen, uint32_t inMaxLen, uint32_t *outUsed)
{
    VirtIOChainEntry chain[2];
    unsigned count = 0;
    if (outLen > 0) {
        chain[count].addr = fReqPhys;
        chain[count].len  = outLen;
        chain[count].write = false;
        chain[count].indirect = false;
        count++;
    }
    if (inMaxLen > 0) {
        chain[count].addr = fRespPhys;
        chain[count].len  = inMaxLen;
        chain[count].write = true;
        chain[count].indirect = false;
        count++;
    }
    fTransport.addDescChain(vq, chain, count);
    fTransport.notify(vq);
    uint32_t used = 0;
    if (!fTransport.pollForCompletion(vq, kRpcTimeoutMs, &used))
        return ETIMEDOUT;
    if (outUsed) *outUsed = used;
    return 0;
}

/* ---- FUSE RPC helper ---- */

int
IOVirtIOFS::fuseCall(uint32_t opcode, uint64_t nodeid,
                     const void *inPayload, uint32_t inLen,
                     void *outPayload, uint32_t outCap, uint32_t *outActual)
{
    uint32_t totalIn = (uint32_t)sizeof(struct fuse_in_header) + inLen;
    uint32_t maxOut  = (uint32_t)sizeof(struct fuse_out_header) + outCap;
    if (totalIn > kDmaBufSize || maxOut > kDmaBufSize)
        return EMSGSIZE;

    struct fuse_in_header *hdr = (struct fuse_in_header *)fReqVirt;
    memset(hdr, 0, sizeof(*hdr));
    hdr->len    = totalIn;
    hdr->opcode = opcode;
    hdr->unique = fFuseUnique++;
    hdr->nodeid = nodeid;

    if (inLen && inPayload)
        memcpy(fReqVirt + sizeof(*hdr), inPayload, inLen);

    uint32_t used = 0;
    int err = submitSync(&fReqVq, totalIn, maxOut, &used);
    if (err != 0)
        return err;
    if (used < sizeof(struct fuse_out_header))
        return EIO;

    const struct fuse_out_header *oh = (const struct fuse_out_header *)fRespVirt;
    if (oh->error < 0)
        return linuxErrnoToDarwin((uint32_t)(-oh->error));

    uint32_t payloadLen = (oh->len > sizeof(*oh)) ? (oh->len - (uint32_t)sizeof(*oh)) : 0;
    if (payloadLen > outCap) payloadLen = outCap;
    if (outPayload && payloadLen > 0)
        memcpy(outPayload, fRespVirt + sizeof(*oh), payloadLen);
    if (outActual) *outActual = payloadLen;
    return 0;
}

/* ---- 9P2000.L RPC helpers ---- */

uint32_t
IOVirtIOFS::allocFid()
{
    uint32_t fid = fNextFid++;
    if (fNextFid == P9_NOFID || fNextFid < 2)
        fNextFid = 2;
    return fid;
}

int
IOVirtIOFS::p9Call(uint8_t type, uint32_t bodyLen, uint8_t *outType, uint32_t *outBodyLen)
{
    uint32_t totalLen = 7u + bodyLen;
    if (totalLen > kDmaBufSize)
        return EMSGSIZE;
    uint32_t hdrOff = 0;
    putU32(fReqVirt, &hdrOff, totalLen);
    putU8(fReqVirt, &hdrOff, type);
    putU16(fReqVirt, &hdrOff, fP9Tag);
    if (fP9Tag != P9_NOTAG) {
        fP9Tag++;
        if (fP9Tag == P9_NOTAG || fP9Tag == 0) fP9Tag = 1;
    }

    uint32_t used = 0;
    uint32_t maxResp = (fP9Msize > 0 && fP9Msize <= kDmaBufSize) ? fP9Msize : kDmaBufSize;
    int err = submitSync(&fReqVq, totalLen, maxResp, &used);
    if (err != 0)
        return err;
    if (used < 7)
        return EIO;

    uint32_t roff = 0;
    uint32_t rsize = getU32(fRespVirt, &roff);
    uint8_t  rtype = getU8(fRespVirt, &roff);
    (void)getU16(fRespVirt, &roff); /* tag */
    if (rsize < 7 || rsize > maxResp)
        return EIO;

    if (rtype == P9_RLERROR) {
        if (rsize < 11) return EIO;
        uint32_t le = getU32(fRespVirt, &roff);
        return linuxErrnoToDarwin(le);
    }
    if (outType) *outType = rtype;
    if (outBodyLen) *outBodyLen = rsize - 7u;
    return 0;
}

int
IOVirtIOFS::p9WalkClone(uint32_t fid, const char *name, uint32_t newfid)
{
    uint32_t off = 7;
    putU32(fReqVirt, &off, fid);
    putU32(fReqVirt, &off, newfid);
    if (name && name[0] != '\0') {
        putU16(fReqVirt, &off, 1);
        putP9Str(fReqVirt, &off, name);
    } else {
        putU16(fReqVirt, &off, 0);
    }
    uint8_t rtype = 0;
    uint32_t rlen = 0;
    int err = p9Call(P9_TWALK, off - 7, &rtype, &rlen);
    if (err != 0) return err;
    if (rtype != P9_RWALK || rlen < 2) return EIO;
    uint32_t roff = 7;
    uint16_t nwqid = getU16(fRespVirt, &roff);
    if (name && name[0] != '\0' && nwqid != 1)
        return ENOENT;
    return 0;
}

int
IOVirtIOFS::p9Clunk(uint32_t fid)
{
    if (fid <= 1) return 0; /* never clunk root fid 1 */
    uint32_t off = 7;
    putU32(fReqVirt, &off, fid);
    uint8_t rtype = 0;
    uint32_t rlen = 0;
    return p9Call(P9_TCLUNK, off - 7, &rtype, &rlen);
}

int
IOVirtIOFS::p9GetattrFid(uint32_t fid, struct virtiofs_attr *outAttr)
{
    uint32_t off = 7;
    putU32(fReqVirt, &off, fid);
    putU64(fReqVirt, &off, P9_GETATTR_BASIC);
    uint8_t rtype = 0;
    uint32_t rlen = 0;
    int err = p9Call(P9_TGETATTR, off - 7, &rtype, &rlen);
    if (err != 0) return err;
    if (rtype != P9_RGETATTR || rlen < 8 + 13 + 12 + 12 * 8)
        return EIO;

    uint32_t roff = 7;
    (void)getU64(fRespVirt, &roff); /* valid */
    (void)getU8(fRespVirt, &roff);  /* qid.type */
    (void)getU32(fRespVirt, &roff); /* qid.version */
    uint64_t qidPath = getU64(fRespVirt, &roff);

    memset(outAttr, 0, sizeof(*outAttr));
    outAttr->ino        = qidPath ? qidPath : (uint64_t)fid;
    outAttr->mode       = getU32(fRespVirt, &roff);
    outAttr->uid        = getU32(fRespVirt, &roff);
    outAttr->gid        = getU32(fRespVirt, &roff);
    outAttr->nlink      = (uint32_t)getU64(fRespVirt, &roff);
    (void)getU64(fRespVirt, &roff); /* rdev */
    outAttr->size       = getU64(fRespVirt, &roff);
    outAttr->blksize    = (uint32_t)getU64(fRespVirt, &roff);
    outAttr->blocks     = getU64(fRespVirt, &roff);
    outAttr->atime_sec  = (int64_t)getU64(fRespVirt, &roff);
    outAttr->atime_nsec = (int32_t)getU64(fRespVirt, &roff);
    outAttr->mtime_sec  = (int64_t)getU64(fRespVirt, &roff);
    outAttr->mtime_nsec = (int32_t)getU64(fRespVirt, &roff);
    outAttr->ctime_sec  = (int64_t)getU64(fRespVirt, &roff);
    outAttr->ctime_nsec = (int32_t)getU64(fRespVirt, &roff);
    if (outAttr->blksize == 0) outAttr->blksize = 4096;
    if (outAttr->nlink == 0) outAttr->nlink = 1;
    return 0;
}

/* ---- Unified Operations ---- */

int
IOVirtIOFS::opLookup(uint64_t parentId, const char *name,
                     uint64_t *outId, struct virtiofs_attr *outAttr)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_entry_out eo;
        uint32_t outLen = 0;
        err = fuseCall(FUSE_LOOKUP, parentId, name, (uint32_t)strlen(name) + 1,
                       &eo, sizeof(eo), &outLen);
        if (err == 0) {
            *outId = eo.nodeid;
            fuseAttrToCommon(&eo.attr, outAttr);
        }
    } else {
        uint32_t newfid = allocFid();
        err = p9WalkClone((uint32_t)parentId, name, newfid);
        if (err == 0) {
            err = p9GetattrFid(newfid, outAttr);
            if (err != 0) {
                p9Clunk(newfid);
            } else {
                *outId = newfid;
            }
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opGetattr(uint64_t nodeId, struct virtiofs_attr *outAttr)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_getattr_in in;
        struct fuse_attr_out out;
        memset(&in, 0, sizeof(in));
        uint32_t outLen = 0;
        err = fuseCall(FUSE_GETATTR, nodeId, &in, sizeof(in), &out, sizeof(out), &outLen);
        if (err == 0)
            fuseAttrToCommon(&out.attr, outAttr);
    } else {
        err = p9GetattrFid((uint32_t)nodeId, outAttr);
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opSetattr(uint64_t nodeId, uint32_t mask,
                      const struct virtiofs_attr *inAttr,
                      struct virtiofs_attr *outAttr)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_setattr_in in;
        struct fuse_attr_out out;
        memset(&in, 0, sizeof(in));
        if (mask & VFS_SETATTR_MODE)  { in.valid |= FATTR_MODE;  in.mode = inAttr->mode; }
        if (mask & VFS_SETATTR_UID)   { in.valid |= FATTR_UID;   in.uid = inAttr->uid; }
        if (mask & VFS_SETATTR_GID)   { in.valid |= FATTR_GID;   in.gid = inAttr->gid; }
        if (mask & VFS_SETATTR_SIZE)  { in.valid |= FATTR_SIZE;  in.size = inAttr->size; }
        if (mask & VFS_SETATTR_ATIME) { in.valid |= FATTR_ATIME; in.atime = (uint64_t)inAttr->atime_sec; in.atimensec = (uint32_t)inAttr->atime_nsec; }
        if (mask & VFS_SETATTR_MTIME) { in.valid |= FATTR_MTIME; in.mtime = (uint64_t)inAttr->mtime_sec; in.mtimensec = (uint32_t)inAttr->mtime_nsec; }
        uint32_t outLen = 0;
        err = fuseCall(FUSE_SETATTR, nodeId, &in, sizeof(in), &out, sizeof(out), &outLen);
        if (err == 0 && outAttr)
            fuseAttrToCommon(&out.attr, outAttr);
    } else {
        uint32_t p9valid = 0;
        if (mask & VFS_SETATTR_MODE)  p9valid |= P9_SETATTR_MODE;
        if (mask & VFS_SETATTR_UID)   p9valid |= P9_SETATTR_UID;
        if (mask & VFS_SETATTR_GID)   p9valid |= P9_SETATTR_GID;
        if (mask & VFS_SETATTR_SIZE)  p9valid |= P9_SETATTR_SIZE;
        if (mask & VFS_SETATTR_ATIME) p9valid |= (P9_SETATTR_ATIME | P9_SETATTR_ATIME_SET);
        if (mask & VFS_SETATTR_MTIME) p9valid |= (P9_SETATTR_MTIME | P9_SETATTR_MTIME_SET);
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)nodeId);
        putU32(fReqVirt, &off, p9valid);
        putU32(fReqVirt, &off, inAttr->mode);
        putU32(fReqVirt, &off, inAttr->uid);
        putU32(fReqVirt, &off, inAttr->gid);
        putU64(fReqVirt, &off, inAttr->size);
        putU64(fReqVirt, &off, (uint64_t)inAttr->atime_sec);
        putU64(fReqVirt, &off, (uint64_t)inAttr->atime_nsec);
        putU64(fReqVirt, &off, (uint64_t)inAttr->mtime_sec);
        putU64(fReqVirt, &off, (uint64_t)inAttr->mtime_nsec);
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TSETATTR, off - 7, &rtype, &rlen);
        if (err == 0 && outAttr)
            err = p9GetattrFid((uint32_t)nodeId, outAttr);
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opOpen(uint64_t nodeId, bool isDir, uint32_t openFlags, uint64_t *outFh)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_open_in in;
        struct fuse_open_out out;
        memset(&in, 0, sizeof(in));
        in.flags = isDir ? 0 : darwinOpenFlagsToLinux(openFlags);
        uint32_t outLen = 0;
        err = fuseCall(isDir ? FUSE_OPENDIR : FUSE_OPEN, nodeId,
                       &in, sizeof(in), &out, sizeof(out), &outLen);
        if (err == 0) *outFh = out.fh;
    } else {
        uint32_t openFid = allocFid();
        err = p9WalkClone((uint32_t)nodeId, NULL, openFid);
        if (err == 0) {
            uint32_t off = 7;
            putU32(fReqVirt, &off, openFid);
            putU32(fReqVirt, &off, isDir ? 0u : darwinOpenFlagsToLinux(openFlags));
            uint8_t rtype = 0;
            uint32_t rlen = 0;
            err = p9Call(P9_TLOPEN, off - 7, &rtype, &rlen);
            if (err != 0) {
                p9Clunk(openFid);
            } else {
                *outFh = openFid;
            }
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opClose(uint64_t nodeId, bool isDir, uint64_t fh)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_release_in in;
        memset(&in, 0, sizeof(in));
        in.fh = fh;
        err = fuseCall(isDir ? FUSE_RELEASEDIR : FUSE_RELEASE, nodeId,
                       &in, sizeof(in), NULL, 0, NULL);
    } else {
        err = p9Clunk((uint32_t)fh);
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opRead(uint64_t nodeId, uint64_t fh, uint64_t offset,
                   void *buf, uint32_t len, uint32_t *outRead)
{
    uint32_t maxChunk = kMaxIoChunk;
    if (fProto == kProtoVirtIO9P && fP9Msize > 64) {
        uint32_t p9cap = fP9Msize - 32u;
        if (p9cap < maxChunk) maxChunk = p9cap;
    }
    if (len > maxChunk) len = maxChunk;

    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_read_in in;
        memset(&in, 0, sizeof(in));
        in.fh = fh;
        in.offset = offset;
        in.size = len;
        uint32_t got = 0;
        err = fuseCall(FUSE_READ, nodeId, &in, sizeof(in), buf, len, &got);
        if (err == 0 && outRead) *outRead = got;
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)fh);
        putU64(fReqVirt, &off, offset);
        putU32(fReqVirt, &off, len);
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TREAD, off - 7, &rtype, &rlen);
        if (err == 0) {
            if (rtype != P9_RREAD || rlen < 4) {
                err = EIO;
            } else {
                uint32_t roff = 7;
                uint32_t count = getU32(fRespVirt, &roff);
                if (count > len) count = len;
                if (count > rlen - 4) count = rlen - 4;
                if (count > 0)
                    memcpy(buf, fRespVirt + roff, count);
                if (outRead) *outRead = count;
            }
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opWrite(uint64_t nodeId, uint64_t fh, uint64_t offset,
                    const void *buf, uint32_t len, uint32_t *outWritten)
{
    uint32_t maxChunk = kMaxIoChunk;
    if (fProto == kProtoVirtIO9P && fP9Msize > 64) {
        uint32_t p9cap = fP9Msize - 32u;
        if (p9cap < maxChunk) maxChunk = p9cap;
    }
    if (len > maxChunk) len = maxChunk;

    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        uint32_t totalIn = (uint32_t)sizeof(struct fuse_in_header) +
                           (uint32_t)sizeof(struct fuse_write_in) + len;
        if (totalIn > kDmaBufSize) {
            IOLockUnlock(fIoLock);
            return EMSGSIZE;
        }
        struct fuse_in_header *hdr = (struct fuse_in_header *)fReqVirt;
        memset(hdr, 0, sizeof(*hdr));
        hdr->len    = totalIn;
        hdr->opcode = FUSE_WRITE;
        hdr->unique = fFuseUnique++;
        hdr->nodeid = nodeId;
        struct fuse_write_in *wi = (struct fuse_write_in *)(fReqVirt + sizeof(*hdr));
        memset(wi, 0, sizeof(*wi));
        wi->fh = fh;
        wi->offset = offset;
        wi->size = len;
        memcpy(fReqVirt + sizeof(*hdr) + sizeof(*wi), buf, len);
        uint32_t used = 0;
        err = submitSync(&fReqVq, totalIn,
                         (uint32_t)(sizeof(struct fuse_out_header) + sizeof(struct fuse_write_out)),
                         &used);
        if (err == 0) {
            const struct fuse_out_header *oh = (const struct fuse_out_header *)fRespVirt;
            if (oh->error < 0) {
                err = linuxErrnoToDarwin((uint32_t)(-oh->error));
            } else if (used >= sizeof(*oh) + sizeof(struct fuse_write_out)) {
                const struct fuse_write_out *wo = (const struct fuse_write_out *)(fRespVirt + sizeof(*oh));
                if (outWritten) *outWritten = wo->size;
            } else {
                err = EIO;
            }
        }
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)fh);
        putU64(fReqVirt, &off, offset);
        putU32(fReqVirt, &off, len);
        memcpy(fReqVirt + off, buf, len);
        off += len;
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TWRITE, off - 7, &rtype, &rlen);
        if (err == 0) {
            if (rtype != P9_RWRITE || rlen < 4) {
                err = EIO;
            } else {
                uint32_t roff = 7;
                uint32_t count = getU32(fRespVirt, &roff);
                if (outWritten) *outWritten = count;
            }
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opCreate(uint64_t parentId, const char *name, uint32_t mode,
                     uint32_t openFlags, uint64_t *outId, uint64_t *outFh,
                     struct virtiofs_attr *outAttr)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        uint8_t inBuf[sizeof(struct fuse_create_in) + 256];
        size_t nlen = strlen(name) + 1;
        if (nlen > 256) { IOLockUnlock(fIoLock); return ENAMETOOLONG; }
        struct fuse_create_in *ci = (struct fuse_create_in *)inBuf;
        memset(ci, 0, sizeof(*ci));
        ci->flags = darwinOpenFlagsToLinux(openFlags);
        ci->mode  = S_IFREG | (mode & 07777u);
        memcpy(inBuf + sizeof(*ci), name, nlen);
        struct {
            struct fuse_entry_out eo;
            struct fuse_open_out  oo;
        } resp;
        uint32_t outLen = 0;
        err = fuseCall(FUSE_CREATE, parentId, inBuf,
                       (uint32_t)(sizeof(*ci) + nlen), &resp, sizeof(resp), &outLen);
        if (err == 0) {
            *outId = resp.eo.nodeid;
            *outFh = resp.oo.fh;
            fuseAttrToCommon(&resp.eo.attr, outAttr);
        }
    } else {
        uint32_t openFid = allocFid();
        err = p9WalkClone((uint32_t)parentId, NULL, openFid);
        if (err == 0) {
            uint32_t off = 7;
            putU32(fReqVirt, &off, openFid);
            putP9Str(fReqVirt, &off, name);
            putU32(fReqVirt, &off, darwinOpenFlagsToLinux(openFlags));
            putU32(fReqVirt, &off, S_IFREG | (mode & 07777u));
            putU32(fReqVirt, &off, 0u); /* gid */
            uint8_t rtype = 0;
            uint32_t rlen = 0;
            err = p9Call(P9_TLCREATE, off - 7, &rtype, &rlen);
            if (err != 0) {
                p9Clunk(openFid);
            } else {
                /* Also walk a clean un-opened node fid from parent */
                uint32_t nodeFid = allocFid();
                err = p9WalkClone((uint32_t)parentId, name, nodeFid);
                if (err != 0) {
                    p9Clunk(openFid);
                } else {
                    err = p9GetattrFid(nodeFid, outAttr);
                    if (err != 0) {
                        p9Clunk(nodeFid);
                        p9Clunk(openFid);
                    } else {
                        *outId = nodeFid;
                        *outFh = openFid;
                    }
                }
            }
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opUnlink(uint64_t parentId, const char *name, bool isDir)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        err = fuseCall(isDir ? FUSE_RMDIR : FUSE_UNLINK, parentId,
                       name, (uint32_t)strlen(name) + 1, NULL, 0, NULL);
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)parentId);
        putP9Str(fReqVirt, &off, name);
        putU32(fReqVirt, &off, isDir ? P9_AT_REMOVEDIR : 0u);
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TUNLINKAT, off - 7, &rtype, &rlen);
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opMkdir(uint64_t parentId, const char *name, uint32_t mode,
                    uint64_t *outId, struct virtiofs_attr *outAttr)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        uint8_t inBuf[sizeof(struct fuse_mkdir_in) + 256];
        size_t nlen = strlen(name) + 1;
        if (nlen > 256) { IOLockUnlock(fIoLock); return ENAMETOOLONG; }
        struct fuse_mkdir_in *mi = (struct fuse_mkdir_in *)inBuf;
        mi->mode = mode & 07777u;
        mi->umask = 0;
        memcpy(inBuf + sizeof(*mi), name, nlen);
        struct fuse_entry_out eo;
        uint32_t outLen = 0;
        err = fuseCall(FUSE_MKDIR, parentId, inBuf,
                       (uint32_t)(sizeof(*mi) + nlen), &eo, sizeof(eo), &outLen);
        if (err == 0) {
            *outId = eo.nodeid;
            fuseAttrToCommon(&eo.attr, outAttr);
        }
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)parentId);
        putP9Str(fReqVirt, &off, name);
        putU32(fReqVirt, &off, mode & 07777u);
        putU32(fReqVirt, &off, 0u); /* gid */
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TMKDIR, off - 7, &rtype, &rlen);
        if (err == 0) {
            uint32_t nodeFid = allocFid();
            err = p9WalkClone((uint32_t)parentId, name, nodeFid);
            if (err == 0) {
                err = p9GetattrFid(nodeFid, outAttr);
                if (err != 0) p9Clunk(nodeFid);
                else *outId = nodeFid;
            }
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opRename(uint64_t oldParentId, const char *oldName,
                     uint64_t newParentId, const char *newName)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        uint8_t inBuf[sizeof(struct fuse_rename_in) + 520];
        size_t olen = strlen(oldName) + 1;
        size_t nlen = strlen(newName) + 1;
        if (olen + nlen > 520) { IOLockUnlock(fIoLock); return ENAMETOOLONG; }
        struct fuse_rename_in *ri = (struct fuse_rename_in *)inBuf;
        ri->newdir = newParentId;
        memcpy(inBuf + sizeof(*ri), oldName, olen);
        memcpy(inBuf + sizeof(*ri) + olen, newName, nlen);
        err = fuseCall(FUSE_RENAME, oldParentId, inBuf,
                       (uint32_t)(sizeof(*ri) + olen + nlen), NULL, 0, NULL);
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)oldParentId);
        putP9Str(fReqVirt, &off, oldName);
        putU32(fReqVirt, &off, (uint32_t)newParentId);
        putP9Str(fReqVirt, &off, newName);
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TRENAMEAT, off - 7, &rtype, &rlen);
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opReaddir(uint64_t dirId, uint64_t fh, uint64_t offset,
                      struct virtiofs_dirent *entries, int maxEntries, int *outCount)
{
    *outCount = 0;
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_read_in in;
        memset(&in, 0, sizeof(in));
        in.fh = fh;
        in.offset = offset;
        in.size = 16384;
        uint32_t got = 0;
        uint8_t *tmp = (uint8_t *)IOMalloc(16384);
        if (!tmp) { IOLockUnlock(fIoLock); return ENOMEM; }
        err = fuseCall(FUSE_READDIR, dirId, &in, sizeof(in), tmp, 16384, &got);
        if (err == 0) {
            uint32_t pos = 0;
            int cnt = 0;
            while (pos + sizeof(struct fuse_dirent_wire) <= got && cnt < maxEntries) {
                const struct fuse_dirent_wire *de = (const struct fuse_dirent_wire *)(tmp + pos);
                uint32_t entSize = (uint32_t)((sizeof(*de) + de->namelen + 7u) & ~7u);
                if (pos + sizeof(*de) + de->namelen > got) break;
                uint16_t nlen = (de->namelen > 255) ? 255 : (uint16_t)de->namelen;
                entries[cnt].ino = de->ino;
                entries[cnt].off = de->off;
                entries[cnt].type = (uint8_t)de->type;
                entries[cnt].namelen = nlen;
                memcpy(entries[cnt].name, tmp + pos + sizeof(*de), nlen);
                entries[cnt].name[nlen] = '\0';
                cnt++;
                pos += entSize;
            }
            *outCount = cnt;
        }
        IOFree(tmp, 16384);
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)fh);
        putU64(fReqVirt, &off, offset);
        putU32(fReqVirt, &off, 16384u);
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TREADDIR, off - 7, &rtype, &rlen);
        if (err == 0) {
            if (rtype != P9_RREADDIR || rlen < 4) {
                err = EIO;
            } else {
                uint32_t roff = 7;
                uint32_t count = getU32(fRespVirt, &roff);
                uint32_t end = roff + count;
                if (end > 7 + rlen) end = 7 + rlen;
                int cnt = 0;
                while (roff + 13 + 8 + 1 + 2 <= end && cnt < maxEntries) {
                    (void)getU8(fRespVirt, &roff);  /* qid.type */
                    (void)getU32(fRespVirt, &roff); /* qid.ver */
                    uint64_t qpath = getU64(fRespVirt, &roff);
                    uint64_t nextOff = getU64(fRespVirt, &roff);
                    uint8_t  dtype = getU8(fRespVirt, &roff);
                    uint16_t nlen = getU16(fRespVirt, &roff);
                    if (roff + nlen > end) break;
                    uint16_t clen = (nlen > 255) ? 255 : nlen;
                    entries[cnt].ino = qpath;
                    entries[cnt].off = nextOff;
                    entries[cnt].type = dtype;
                    entries[cnt].namelen = clen;
                    memcpy(entries[cnt].name, fRespVirt + roff, clen);
                    entries[cnt].name[clen] = '\0';
                    roff += nlen;
                    cnt++;
                }
                *outCount = cnt;
            }
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opFsync(uint64_t nodeId, uint64_t fh)
{
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_fsync_in in;
        memset(&in, 0, sizeof(in));
        in.fh = fh;
        err = fuseCall(FUSE_FSYNC, nodeId, &in, sizeof(in), NULL, 0, NULL);
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)fh);
        putU32(fReqVirt, &off, 0u);
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TFSYNC, off - 7, &rtype, &rlen);
    }
    IOLockUnlock(fIoLock);
    return err;
}

int
IOVirtIOFS::opStatfs(struct virtiofs_statfs *outSt)
{
    memset(outSt, 0, sizeof(*outSt));
    IOLockLock(fIoLock);
    int err;
    if (fProto == kProtoVirtIOFS) {
        struct fuse_kstatfs st;
        uint32_t outLen = 0;
        err = fuseCall(FUSE_STATFS, fRootId, NULL, 0, &st, sizeof(st), &outLen);
        if (err == 0) {
            outSt->blocks  = st.blocks;
            outSt->bfree   = st.bfree;
            outSt->bavail  = st.bavail;
            outSt->files   = st.files;
            outSt->ffree   = st.ffree;
            outSt->bsize   = st.bsize ? st.bsize : 4096;
            outSt->namelen = st.namelen ? st.namelen : 255;
        }
    } else {
        uint32_t off = 7;
        putU32(fReqVirt, &off, (uint32_t)fRootId);
        uint8_t rtype = 0;
        uint32_t rlen = 0;
        err = p9Call(P9_TSTATFS, off - 7, &rtype, &rlen);
        if (err == 0 && rtype == P9_RSTATFS && rlen >= 8 + 6 * 8 + 4) {
            uint32_t roff = 7;
            (void)getU32(fRespVirt, &roff); /* type */
            outSt->bsize   = getU32(fRespVirt, &roff);
            outSt->blocks  = getU64(fRespVirt, &roff);
            outSt->bfree   = getU64(fRespVirt, &roff);
            outSt->bavail  = getU64(fRespVirt, &roff);
            outSt->files   = getU64(fRespVirt, &roff);
            outSt->ffree   = getU64(fRespVirt, &roff);
            (void)getU64(fRespVirt, &roff); /* fsid */
            outSt->namelen = getU32(fRespVirt, &roff);
            if (outSt->bsize == 0) outSt->bsize = 4096;
            if (outSt->namelen == 0) outSt->namelen = 255;
        }
    }
    IOLockUnlock(fIoLock);
    return err;
}

void
IOVirtIOFS::opForget(uint64_t nodeId)
{
    if (nodeId == fRootId)
        return;
    IOLockLock(fIoLock);
    if (fProto == kProtoVirtIOFS) {
        if (fHasHiprioVq) {
            struct fuse_in_header *hdr = (struct fuse_in_header *)fReqVirt;
            memset(hdr, 0, sizeof(*hdr));
            hdr->len    = (uint32_t)(sizeof(*hdr) + sizeof(struct fuse_forget_in));
            hdr->opcode = FUSE_FORGET;
            hdr->unique = fFuseUnique++;
            hdr->nodeid = nodeId;
            struct fuse_forget_in *fi = (struct fuse_forget_in *)(fReqVirt + sizeof(*hdr));
            fi->nlookup = 1;
            submitSync(&fHiprioVq, hdr->len, 0, NULL);
        }
    } else {
        p9Clunk((uint32_t)nodeId);
    }
    IOLockUnlock(fIoLock);
}

/* ---- C bridge exported to virtiofs_vfs.c ---- */

extern "C" {

virtiofs_dev_t
virtiofs_dev_find(const char *tag)
{
    ensureRegLock();
    IOVirtIOFS *found = NULL;
    IOLockLock(g_regLock);
    for (int i = 0; i < kMaxVirtIOFSDevs; i++) {
        if (g_devs[i]) {
            if (!tag || tag[0] == '\0' || strcmp(g_devs[i]->tag(), tag) == 0) {
                found = g_devs[i];
                found->retain();
                break;
            }
        }
    }
    IOLockUnlock(g_regLock);
    return (virtiofs_dev_t)found;
}

void
virtiofs_dev_release(virtiofs_dev_t dev)
{
    if (dev)
        ((IOVirtIOFS *)dev)->release();
}

const char *
virtiofs_dev_tag(virtiofs_dev_t dev)
{
    return dev ? ((IOVirtIOFS *)dev)->tag() : "";
}

uint64_t
virtiofs_dev_root_id(virtiofs_dev_t dev)
{
    return dev ? ((IOVirtIOFS *)dev)->rootId() : 1;
}

int virtiofs_op_lookup(virtiofs_dev_t d, uint64_t p, const char *n, uint64_t *id, struct virtiofs_attr *a)
{ return ((IOVirtIOFS *)d)->opLookup(p, n, id, a); }

int virtiofs_op_getattr(virtiofs_dev_t d, uint64_t id, struct virtiofs_attr *a)
{ return ((IOVirtIOFS *)d)->opGetattr(id, a); }

int virtiofs_op_setattr(virtiofs_dev_t d, uint64_t id, uint32_t m, const struct virtiofs_attr *in, struct virtiofs_attr *out)
{ return ((IOVirtIOFS *)d)->opSetattr(id, m, in, out); }

int virtiofs_op_open(virtiofs_dev_t d, uint64_t id, int is_dir, uint32_t fl, uint64_t *fh)
{ return ((IOVirtIOFS *)d)->opOpen(id, is_dir != 0, fl, fh); }

int virtiofs_op_close(virtiofs_dev_t d, uint64_t id, int is_dir, uint64_t fh)
{ return ((IOVirtIOFS *)d)->opClose(id, is_dir != 0, fh); }

int virtiofs_op_read(virtiofs_dev_t d, uint64_t id, uint64_t fh, uint64_t off, void *buf, uint32_t len, uint32_t *got)
{ return ((IOVirtIOFS *)d)->opRead(id, fh, off, buf, len, got); }

int virtiofs_op_write(virtiofs_dev_t d, uint64_t id, uint64_t fh, uint64_t off, const void *buf, uint32_t len, uint32_t *wr)
{ return ((IOVirtIOFS *)d)->opWrite(id, fh, off, buf, len, wr); }

int virtiofs_op_create(virtiofs_dev_t d, uint64_t p, const char *n, uint32_t mode, uint32_t fl, uint64_t *id, uint64_t *fh, struct virtiofs_attr *a)
{ return ((IOVirtIOFS *)d)->opCreate(p, n, mode, fl, id, fh, a); }

int virtiofs_op_unlink(virtiofs_dev_t d, uint64_t p, const char *n, int is_dir)
{ return ((IOVirtIOFS *)d)->opUnlink(p, n, is_dir != 0); }

int virtiofs_op_mkdir(virtiofs_dev_t d, uint64_t p, const char *n, uint32_t mode, uint64_t *id, struct virtiofs_attr *a)
{ return ((IOVirtIOFS *)d)->opMkdir(p, n, mode, id, a); }

int virtiofs_op_rename(virtiofs_dev_t d, uint64_t op, const char *on, uint64_t np, const char *nn)
{ return ((IOVirtIOFS *)d)->opRename(op, on, np, nn); }

int virtiofs_op_readdir(virtiofs_dev_t d, uint64_t id, uint64_t fh, uint64_t off, struct virtiofs_dirent *e, int maxe, int *cnt)
{ return ((IOVirtIOFS *)d)->opReaddir(id, fh, off, e, maxe, cnt); }

int virtiofs_op_fsync(virtiofs_dev_t d, uint64_t id, uint64_t fh)
{ return ((IOVirtIOFS *)d)->opFsync(id, fh); }

int virtiofs_op_statfs(virtiofs_dev_t d, struct virtiofs_statfs *st)
{ return ((IOVirtIOFS *)d)->opStatfs(st); }

void virtiofs_op_forget(virtiofs_dev_t d, uint64_t id)
{ ((IOVirtIOFS *)d)->opForget(id); }

} /* extern "C" */
