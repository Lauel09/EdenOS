/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOSurfaceRoot (W8, CANON Phase 4B): kernel registry + shared memory for
 * cross-process IOSurface. Eden-original; user-client selector layout is
 * Eden-private (Frameworks/IOSurface/W8IOSurfaceABI.h), shared only with
 * the Eden IOSurface framework. No hardware assumptions: surfaces are
 * IOBufferMemoryDescriptors mapped into client tasks on request.
 * Semantics measured on the macOS host (tools/tests/W8-iosurface.c +
 * W8-iosurface.host.txt): seed 0 at create, write lock increments;
 * per-process use count 0->1 increments the global (in-use) count;
 * a live mach-port reference also holds the global count; lookup by ID
 * from another process requires a global surface (or an existing
 * reference on the same connection); surface freed when refs and the
 * global count both reach zero.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <libkern/c++/OSContainers.h>
#include <libkern/c++/OSBoolean.h>
#include "W8IOSurfaceABI.h"

#define W8_MAX_ALLOC (512ULL * 1024 * 1024)

class IOSurfaceKernelSurface : public OSObject
{
    OSDeclareDefaultStructors(IOSurfaceKernelSurface);
public:
    uint64_t              id;
    W8SurfaceInfo         info;
    IOBufferMemoryDescriptor *mem;
    uint32_t              refs;
    uint32_t              globalUse;
    bool                  initWithInfo(uint64_t theID, const W8SurfaceInfo *theInfo);
    void                  free() APPLE_KEXT_OVERRIDE;
private:
    void fillInfo(W8SurfaceInfo *out);
    friend class IOSurfaceRoot;
    friend class IOSurfacePortToken;
    friend class IOSurfaceUserClient;
};

#undef super
#define super OSObject
OSDefineMetaClassAndStructors(IOSurfaceKernelSurface, OSObject);

bool IOSurfaceKernelSurface::initWithInfo(uint64_t theID, const W8SurfaceInfo *theInfo)
{
    if (!super::init()) return false;
    id = theID;
    info = *theInfo;
    info.seed = 0;
    refs = 0;
    globalUse = 0;
    vm_size_t cap = info.allocSize ? (vm_size_t)info.allocSize : 1;
    mem = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,
        kIOMemoryKernelUserShared | kIODirectionOutIn, cap);
    if (!mem) return false;
    void *va = mem->getBytesNoCopy();
    if (va) memset(va, 0, cap);
    return true;
}

void IOSurfaceKernelSurface::fillInfo(W8SurfaceInfo *out) { *out = info; }

void IOSurfaceKernelSurface::free(void)
{
    if (mem) { mem->release(); mem = 0; }
    super::free();
}

class IOSurfaceRoot : public IOService
{
    OSDeclareDefaultStructors(IOSurfaceRoot);
public:
    IOLock   *lock;
    OSArray  *surfaces;
    uint64_t  nextID;
    virtual bool init(OSDictionary *dict = 0) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn newUserClient(task_t owningTask, void *securityToken,
        UInt32 type, IOUserClient **handler) APPLE_KEXT_OVERRIDE;
    IOSurfaceKernelSurface *findSurface(uint64_t theID);
    void maybeDestroyLocked(IOSurfaceKernelSurface *s);
};

#undef super
#define super IOService
OSDefineMetaClassAndStructors(IOSurfaceRoot, IOService);

bool IOSurfaceRoot::init(OSDictionary *dict)
{
    if (!super::init(dict)) return false;
    lock = IOLockAlloc();
    surfaces = OSArray::withCapacity(16);
    nextID = 1;
    return lock && surfaces;
}

bool IOSurfaceRoot::start(IOService *provider)
{
    if (!super::start(provider)) return false;
    registerService();
    IOLog("IOSurfaceRoot: registered (W8)\n");
    return true;
}

void IOSurfaceRoot::stop(IOService *provider)
{
    registerService(0);
    super::stop(provider);
}

void IOSurfaceRoot::free(void)
{
    if (surfaces) { surfaces->release(); surfaces = 0; }
    if (lock) { IOLockFree(lock); lock = 0; }
    super::free();
}

IOSurfaceKernelSurface *IOSurfaceRoot::findSurface(uint64_t theID)
{
    if (!surfaces) return 0;
    for (unsigned i = 0; i < surfaces->getCount(); i++) {
        IOSurfaceKernelSurface *s = OSDynamicCast(IOSurfaceKernelSurface, surfaces->getObject(i));
        if (s && s->id == theID) return s;
    }
    return 0;
}

void IOSurfaceRoot::maybeDestroyLocked(IOSurfaceKernelSurface *s)
{
    if (s->refs == 0 && s->globalUse == 0) {
        for (unsigned i = 0; i < surfaces->getCount(); i++) {
            if (surfaces->getObject(i) == (OSObject *)s) {
                surfaces->removeObject(i);
                break;
            }
        }
    }
}

/* Kernel kobject token backing an IOSurface Mach send right (IKOT_IOKIT_IDENT).
 * Holds +1 on fSurf->refs and fSurf->globalUse until MACH_NOTIFY_NO_SENDERS
 * triggers IOMachPort::noMoreSendersForObject -> IOSurfacePortToken::free(). */
class IOSurfacePortToken : public OSObject
{
    OSDeclareDefaultStructors(IOSurfacePortToken);
public:
    IOSurfaceRoot          *fRoot;
    IOSurfaceKernelSurface *fSurf;
    bool                    fAccounted;
    static IOSurfacePortToken *withSurfaceLocked(IOSurfaceRoot *root, IOSurfaceKernelSurface *surf);
    void free(void) APPLE_KEXT_OVERRIDE;
};

#undef super
#define super OSObject
OSDefineMetaClassAndStructors(IOSurfacePortToken, OSObject);

IOSurfacePortToken *IOSurfacePortToken::withSurfaceLocked(IOSurfaceRoot *root, IOSurfaceKernelSurface *surf)
{
    IOSurfacePortToken *tok = new IOSurfacePortToken;
    if (!tok) return 0;
    if (!tok->init()) {
        tok->release();
        return 0;
    }
    root->retain();
    surf->retain();
    tok->fRoot = root;
    tok->fSurf = surf;
    surf->refs++;
    surf->globalUse++;
    tok->fAccounted = true;
    return tok;
}

void IOSurfacePortToken::free(void)
{
    if (fAccounted && fRoot && fSurf) {
        IOLockLock(fRoot->lock);
        if (fSurf->globalUse > 0) fSurf->globalUse--;
        if (fSurf->refs > 0) fSurf->refs--;
        fRoot->maybeDestroyLocked(fSurf);
        IOLockUnlock(fRoot->lock);
        fAccounted = false;
    }
    if (fSurf) { fSurf->release(); fSurf = 0; }
    if (fRoot) { fRoot->release(); fRoot = 0; }
    super::free();
}

class IOSurfaceUserClient : public IOUserClient
{
    OSDeclareDefaultStructors(IOSurfaceUserClient);
public:
    struct Rec {
        IOSurfaceKernelSurface *surf;
        uint32_t refs;
        uint32_t machRefs;
        bool     useHeld;
    };
    IOSurfaceRoot *root;
    IOLock        *lock;
    Rec           *recs;
    unsigned       nRecs, capRecs;
    virtual bool initWithTask(task_t owningTask, void *securityToken, UInt32 type) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientClose(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options,
        IOMemoryDescriptor **memory) APPLE_KEXT_OVERRIDE;
    virtual IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *arguments,
        IOExternalMethodDispatch *dispatch, OSObject *target, void *reference) APPLE_KEXT_OVERRIDE;
    Rec *findRec(uint64_t theID);
    Rec *addRec(IOSurfaceKernelSurface *s);
    void dropAllRecords(void);
    static IOReturn mCreate(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mLookup(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mLookupCapable(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mRelease(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mLock(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mUnlock(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mGetSeed(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mIncUse(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mDecUse(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mMachPortRef(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mGetGlobalUse(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mCreateMachPort(OSObject *target, void *ref, IOExternalMethodArguments *args);
    static IOReturn mLookupMachPort(OSObject *target, void *ref, IOExternalMethodArguments *args);
};

#undef super
#define super IOUserClient
OSDefineMetaClassAndStructors(IOSurfaceUserClient, IOUserClient);

static const IOExternalMethodDispatch kW8Methods[kW8SelNum] = {
    { (IOExternalMethodAction)&IOSurfaceUserClient::mCreate,         0, kIOUCVariableStructureSize, 1, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mLookup,         1, 0, 0, kIOUCVariableStructureSize },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mRelease,        1, 0, 0, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mLock,           2, 0, 1, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mUnlock,         1, 0, 1, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mGetSeed,        1, 0, 1, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mIncUse,         1, 0, 0, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mDecUse,         1, 0, 0, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mMachPortRef,    1, 0, 0, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mLookupCapable,  1, 0, 0, kIOUCVariableStructureSize },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mGetGlobalUse,   1, 0, 1, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mCreateMachPort, 1, 0, 1, 0 },
    { (IOExternalMethodAction)&IOSurfaceUserClient::mLookupMachPort, 1, 0, 1, kIOUCVariableStructureSize },
};

IOReturn IOSurfaceRoot::newUserClient(task_t owningTask, void *securityToken,
    UInt32 type, IOUserClient **handler)
{
    IOSurfaceUserClient *uc = new IOSurfaceUserClient;
    if (!uc) return kIOReturnNoResources;
    if (!uc->initWithTask(owningTask, securityToken, type)) {
        uc->release();
        return kIOReturnError;
    }
    if (!uc->attach(this) || !uc->start(this)) {
        uc->detach(this);
        uc->release();
        return kIOReturnNotAttached;
    }
    *handler = uc;
    return kIOReturnSuccess;
}

bool IOSurfaceUserClient::initWithTask(task_t owningTask, void *securityToken, UInt32 type)
{
    if (!IOUserClient::initWithTask(owningTask, securityToken, type)) return false;
    lock = IOLockAlloc();
    recs = 0; nRecs = 0; capRecs = 0; root = 0;
    return lock != 0;
}

bool IOSurfaceUserClient::start(IOService *provider)
{
    root = OSDynamicCast(IOSurfaceRoot, provider);
    if (!root) return false;
    root->retain();
    return super::start(provider);
}

void IOSurfaceUserClient::free(void)
{
    if (recs) {
        for (unsigned i = 0; i < nRecs; i++) {
            if (recs[i].surf) recs[i].surf->release();
        }
        delete[] recs;
        recs = 0;
    }
    if (lock) { IOLockFree(lock); lock = 0; }
    if (root) { root->release(); root = 0; }
    super::free();
}

IOSurfaceUserClient::Rec *IOSurfaceUserClient::findRec(uint64_t theID)
{
    for (unsigned i = 0; i < nRecs; i++) {
        if (recs[i].surf && recs[i].surf->id == theID) return &recs[i];
    }
    return 0;
}

IOSurfaceUserClient::Rec *IOSurfaceUserClient::addRec(IOSurfaceKernelSurface *s)
{
    Rec *r = findRec(s->id);
    if (r) return r;
    if (nRecs == capRecs) {
        unsigned ncap = capRecs ? capRecs * 2 : 8;
        Rec *nr = new Rec[ncap];
        if (!nr) return 0;
        for (unsigned i = 0; i < nRecs; i++) nr[i] = recs[i];
        delete[] recs;
        recs = nr; capRecs = ncap;
    }
    r = &recs[nRecs++];
    r->surf = s; s->retain();
    r->refs = 0; r->machRefs = 0; r->useHeld = false;
    return r;
}

void IOSurfaceUserClient::dropAllRecords(void)
{
    IOLockLock(lock);
    unsigned n = nRecs;
    Rec *copy = n ? new Rec[n] : 0;
    for (unsigned i = 0; i < n; i++) copy[i] = recs[i];
    nRecs = 0;
    IOLockUnlock(lock);
    if (!copy) return;
    IOLockLock(root->lock);
    for (unsigned i = 0; i < n; i++) {
        IOSurfaceKernelSurface *s = copy[i].surf;
        if (!s) continue;
        uint32_t dropRefs = copy[i].refs + copy[i].machRefs;
        s->refs = (dropRefs <= s->refs) ? s->refs - dropRefs : 0;
        uint32_t drop = (copy[i].useHeld ? 1 : 0) + copy[i].machRefs;
        s->globalUse = (drop <= s->globalUse) ? s->globalUse - drop : 0;
        root->maybeDestroyLocked(s);
    }
    IOLockUnlock(root->lock);
    for (unsigned i = 0; i < n; i++) {
        if (copy[i].surf) copy[i].surf->release();
    }
    delete[] copy;
}

IOReturn IOSurfaceUserClient::clientClose(void)
{
    dropAllRecords();
    terminate();
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::clientMemoryForType(UInt32 type, IOOptionBits *options,
    IOMemoryDescriptor **memory)
{
    (void)options;
    IOLockLock(lock);
    Rec *r = findRec(type);
    IOSurfaceKernelSurface *s = r ? r->surf : 0;
    if (s) s->retain();
    IOLockUnlock(lock);
    if (!s || !s->mem) {
        if (s) s->release();
        return kIOReturnNotFound;
    }
    s->mem->retain();
    *memory = s->mem;
    s->release();
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::externalMethod(uint32_t selector,
    IOExternalMethodArguments *arguments, IOExternalMethodDispatch *dispatch,
    OSObject *target, void *reference)
{
    if (selector >= kW8SelNum) return kIOReturnBadArgument;
    if (!root) return kIOReturnOffline;
    if (!dispatch) dispatch = (IOExternalMethodDispatch *)&kW8Methods[selector];
    if (!target) target = this;
    return super::externalMethod(selector, arguments, dispatch, target, reference);
}

static IOReturn w8OutInfo(IOExternalMethodArguments *args, IOSurfaceKernelSurface *s)
{
    vm_size_t need = sizeof(W8SurfaceInfo);
    if (args->structureOutputSize < need) {
        args->structureOutputSize = need;
        return kIOReturnBadArgument;
    }
    W8SurfaceInfo *out = (W8SurfaceInfo *)args->structureOutput;
    if (!out) return kIOReturnBadArgument;
    *out = s->info;
    args->structureOutputSize = need;
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mCreate(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root || args->structureInputSize < sizeof(W8CreateArgs) || !args->structureInput)
        return kIOReturnBadArgument;
    const W8CreateArgs *in = (const W8CreateArgs *)args->structureInput;
    if (in->allocSize == 0 || in->allocSize > W8_MAX_ALLOC) return kIOReturnBadArgument;
    W8SurfaceInfo info;
    memset(&info, 0, sizeof(info));
    info.width = in->width; info.height = in->height;
    info.bytesPerElement = in->bytesPerElement; info.bytesPerRow = in->bytesPerRow;
    info.elementWidth = in->elementWidth; info.elementHeight = in->elementHeight;
    info.offset = in->offset; info.allocSize = in->allocSize;
    info.pixelFormat = in->pixelFormat; info.isGlobal = in->isGlobal;
    IOSurfaceRoot *root = uc->root;
    IOSurfaceKernelSurface *s = new IOSurfaceKernelSurface;
    if (!s) return kIOReturnNoResources;
    IOLockLock(root->lock);
    uint64_t theID = root->nextID++;
    IOLockUnlock(root->lock);
    if (!s->initWithInfo(theID, &info)) { s->release(); return kIOReturnNoMemory; }
    IOLockLock(uc->lock);
    Rec *r = uc->addRec(s);
    if (r) r->refs = 1;
    IOLockUnlock(uc->lock);
    if (!r) { s->release(); return kIOReturnNoResources; }
    IOLockLock(root->lock);
    s->refs = 1;
    root->surfaces->setObject(s);
    IOLockUnlock(root->lock);
    args->scalarOutput[0] = theID;
    return kIOReturnSuccess;
}

static IOReturn w8Lookup(OSObject *target, IOExternalMethodArguments *args, bool capable)
{
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    uint64_t theID = args->scalarInput[0];
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(theID);
    if (s) s->retain();
    IOLockUnlock(root->lock);
    if (!s) return kIOReturnNotFound;
    IOLockLock(uc->lock);
    IOSurfaceUserClient::Rec *r = capable ? 0 : uc->findRec(theID);
    bool allowed = capable || (s->info.isGlobal != 0) || (r && r->refs > 0);
    if (allowed) {
        if (!r) r = uc->addRec(s);
        if (r) { r->refs++; }
    }
    IOLockUnlock(uc->lock);
    if (!allowed || !r) { s->release(); return kIOReturnNotFound; }
    IOLockLock(root->lock);
    s->refs++;
    IOReturn kr = w8OutInfo(args, s);
    IOLockUnlock(root->lock);
    s->release();
    return kr;
}

IOReturn IOSurfaceUserClient::mLookup(OSObject *target, void *ref, IOExternalMethodArguments *args)
{ (void)ref; return w8Lookup(target, args, false); }

IOReturn IOSurfaceUserClient::mLookupCapable(OSObject *target, void *ref, IOExternalMethodArguments *args)
{ (void)ref; return w8Lookup(target, args, true); }

IOReturn IOSurfaceUserClient::mRelease(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    uint64_t theID = args->scalarInput[0];
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(theID);
    if (s) s->retain();
    IOLockUnlock(root->lock);
    if (!s) return kIOReturnNotFound;
    IOLockLock(uc->lock);
    Rec *r = uc->findRec(theID);
    if (r && r->refs > 0) r->refs--;
    IOLockUnlock(uc->lock);
    IOLockLock(root->lock);
    if (s->refs > 0) s->refs--;
    root->maybeDestroyLocked(s);
    IOLockUnlock(root->lock);
    s->release();
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mLock(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(args->scalarInput[0]);
    if (!s) { IOLockUnlock(root->lock); return kIOReturnNotFound; }
    if (!args->scalarInput[1]) s->info.seed++;
    args->scalarOutput[0] = s->info.seed;
    IOLockUnlock(root->lock);
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mUnlock(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(args->scalarInput[0]);
    if (!s) { IOLockUnlock(root->lock); return kIOReturnNotFound; }
    args->scalarOutput[0] = s->info.seed;
    IOLockUnlock(root->lock);
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mGetSeed(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(args->scalarInput[0]);
    if (!s) { IOLockUnlock(root->lock); return kIOReturnNotFound; }
    args->scalarOutput[0] = s->info.seed;
    IOLockUnlock(root->lock);
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mIncUse(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    uint64_t theID = args->scalarInput[0];
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(theID);
    if (s) s->retain();
    IOLockUnlock(root->lock);
    if (!s) return kIOReturnNotFound;
    IOLockLock(uc->lock);
    Rec *r = uc->addRec(s);
    bool transition = false;
    if (r && !r->useHeld) { r->useHeld = true; transition = true; }
    IOLockUnlock(uc->lock);
    if (transition) {
        IOLockLock(root->lock);
        s->globalUse++;
        IOLockUnlock(root->lock);
    }
    s->release();
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mDecUse(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    uint64_t theID = args->scalarInput[0];
    IOSurfaceRoot *root = uc->root;
    IOLockLock(uc->lock);
    Rec *r = uc->findRec(theID);
    bool was = r && r->useHeld;
    if (r) r->useHeld = false;
    IOLockUnlock(uc->lock);
    if (!was) return kIOReturnSuccess;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(theID);
    if (s) {
        if (s->globalUse > 0) s->globalUse--;
        root->maybeDestroyLocked(s);
    }
    IOLockUnlock(root->lock);
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mMachPortRef(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    uint64_t theID = args->scalarInput[0];
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(theID);
    if (s) s->retain();
    IOLockUnlock(root->lock);
    if (!s) return kIOReturnNotFound;
    IOLockLock(uc->lock);
    Rec *r = uc->addRec(s);
    if (r) r->machRefs++;
    IOLockUnlock(uc->lock);
    if (!r) { s->release(); return kIOReturnNoResources; }
    IOLockLock(root->lock);
    s->refs++;
    s->globalUse++;
    IOLockUnlock(root->lock);
    s->release();
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mGetGlobalUse(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    IOSurfaceKernelSurface *s = root->findSurface(args->scalarInput[0]);
    if (!s) { IOLockUnlock(root->lock); return kIOReturnNotFound; }
    args->scalarOutput[0] = s->globalUse;
    IOLockUnlock(root->lock);
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mCreateMachPort(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    uint64_t theID = args->scalarInput[0];
    IOLockLock(uc->lock);
    Rec *r = uc->findRec(theID);
    IOSurfaceKernelSurface *s = (r && r->refs > 0 && r->surf) ? r->surf : 0;
    if (s) s->retain();
    IOLockUnlock(uc->lock);
    if (!s) return kIOReturnNotFound;
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    bool live = (root->findSurface(theID) == s);
    IOSurfacePortToken *tok = live ? IOSurfacePortToken::withSurfaceLocked(root, s) : 0;
    IOLockUnlock(root->lock);
    s->release();
    if (!live) return kIOReturnNotFound;
    if (!tok) return kIOReturnNoMemory;
    mach_port_name_t portName = MACH_PORT_NULL;
    IOReturn kr = IOUserClient::copyPortNameForObjectInTask(current_task(), tok, &portName);
    if (kr != kIOReturnSuccess || portName == MACH_PORT_NULL) {
        tok->release();
        return (kr != kIOReturnSuccess) ? kr : kIOReturnNoResources;
    }
    args->scalarOutput[0] = (uint64_t)portName;
    tok->release();
    return kIOReturnSuccess;
}

IOReturn IOSurfaceUserClient::mLookupMachPort(OSObject *target, void *ref, IOExternalMethodArguments *args)
{
    (void)ref;
    IOSurfaceUserClient *uc = OSDynamicCast(IOSurfaceUserClient, target);
    if (!uc || !uc->root) return kIOReturnBadArgument;
    mach_port_name_t portName = (mach_port_name_t)args->scalarInput[0];
    if (portName == MACH_PORT_NULL) return kIOReturnBadArgument;
    OSObject *obj = 0;
    IOReturn kr = IOUserClient::copyObjectForPortNameInTask(current_task(), portName, &obj);
    if (kr != kIOReturnSuccess || !obj) return kIOReturnBadArgument;
    IOSurfacePortToken *tok = OSDynamicCast(IOSurfacePortToken, obj);
    if (!tok || tok->fRoot != uc->root || !tok->fSurf) {
        obj->release();
        return kIOReturnBadArgument;
    }
    IOSurfaceKernelSurface *s = tok->fSurf;
    s->retain();
    obj->release();
    IOLockLock(uc->lock);
    Rec *r = uc->addRec(s);
    if (r) r->refs++;
    IOLockUnlock(uc->lock);
    if (!r) { s->release(); return kIOReturnNoMemory; }
    IOSurfaceRoot *root = uc->root;
    IOLockLock(root->lock);
    s->refs++;
    args->scalarOutput[0] = s->id;
    kr = w8OutInfo(args, s);
    if (kr != kIOReturnSuccess) {
        if (s->refs > 0) s->refs--;
        root->maybeDestroyLocked(s);
    }
    IOLockUnlock(root->lock);
    if (kr != kIOReturnSuccess) {
        IOLockLock(uc->lock);
        Rec *r2 = uc->findRec(s->id);
        if (r2 && r2->refs > 0) r2->refs--;
        IOLockUnlock(uc->lock);
    }
    s->release();
    return kr;
}
