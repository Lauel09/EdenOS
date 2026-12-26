// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOCommand.h>
#include <IOKit/IOCommandGate.h>
#include <IOKit/IOCommandPool.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IONotifier.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/storage/IOMedia.h>
#include <IOKit/storage/IOBlockStorageDevice.h>
#include <libkern/c++/OSObject.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <kern/thread.h>
#include "EdenXHCIMassStorageDisk.h"

#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <vector>

/* Global symbols */
task_t kernel_task = (task_t)0x1;
static IORegistryPlane sServicePlane = {"IOService"};
const IORegistryPlane *gIOServicePlane = &sServicePlane;

bool gHostVerboseLog = false;

/* OSMetaClass definitions for base IOKit/libkern classes */
OSMetaClass OSObject::gMetaClass("OSObject", NULL, sizeof(OSObject));
const OSMetaClass *const OSObject::metaClass = &OSObject::gMetaClass;

OSDefineMetaClassAndStructors(OSData, OSObject) OSDefineMetaClassAndStructors(OSString, OSObject)
    OSDefineMetaClassAndStructors(OSSymbol, OSString)
        OSDefineMetaClassAndStructors(OSNumber, OSObject) OSDefineMetaClassAndStructors(OSBoolean,
                                                                                        OSObject)
            OSDefineMetaClassAndStructors(OSArray, OSObject)
                OSDefineMetaClassAndStructors(OSSet, OSArray)
                    OSDefineMetaClassAndStructors(OSDictionary, OSObject)
                        OSDefineMetaClassAndStructors(OSCollectionIterator, OSObject)
                            OSDefineMetaClassAndStructors(OSIterator, OSObject)
                                OSDefineMetaClassAndStructors(IORegistryEntry, OSObject)
                                    OSDefineMetaClassAndStructors(IOService, IORegistryEntry)
                                        OSDefineMetaClassAndStructors(IOEventSource, OSObject)
                                            OSDefineMetaClassAndStructors(IOTimerEventSource,
                                                                          IOEventSource)
                                                OSDefineMetaClassAndStructors(IOWorkLoop, OSObject)

                                                    void OSSymbol::initWithCString(const char *s) {
    if (fSym)
        ::free(fSym);
    fSym = strdup(s ? s : "");
}

OSBoolean *kOSBooleanTrue = OSBoolean::withBoolean(true);
OSBoolean *kOSBooleanFalse = OSBoolean::withBoolean(false);
OSDefineMetaClassAndStructors(IOInterruptEventSource,
                              IOEventSource) OSDefineMetaClassAndStructors(IOMemoryMap, OSObject)
    OSDefineMetaClassAndStructors(IOMemoryDescriptor, OSObject)
        OSDefineMetaClassAndStructors(IOBufferMemoryDescriptor, IOMemoryDescriptor)
            OSDefineMetaClassAndStructors(IOCommand, OSObject)
                OSDefineMetaClassAndStructors(IOCommandGate, IOEventSource)
                    OSDefineMetaClassAndStructors(IOCommandPool, OSObject)
                        OSDefineMetaClassAndStructors(IODMACommand, OSObject)
                            OSDefineMetaClassAndStructors(IONotifier, OSObject)
                                OSDefineMetaClassAndStructors(IODeviceMemory, IOMemoryDescriptor)
                                    OSDefineMetaClassAndStructors(IOPCIDevice, IOService)
                                        OSDefineMetaClassAndStructors(IOMedia, IOService)
                                            OSDefineMetaClassAndStructors(IOBlockStorageDevice,
                                                                          IOService)

    /* Minimal stub for EdenXHCIMassStorageDisk so real EdenXHCIPort.cpp links cleanly
 * without pulling in IOStorageFamily. */
    OSDefineMetaClassAndStructors(
        EdenXHCIMassStorageDisk,
        IOBlockStorageDevice) bool EdenXHCIMassStorageDisk::initWithPort(EdenXHCIPort *parent,
                                                                         UInt32 mscIndex) {
    fParent = parent;
    fMscIndex = mscIndex;
    return IOBlockStorageDevice::init();
}
bool EdenXHCIMassStorageDisk::start(IOService *provider) {
    return IOBlockStorageDevice::start(provider);
}
void EdenXHCIMassStorageDisk::stop(IOService *provider) {
    IOBlockStorageDevice::stop(provider);
}
void EdenXHCIMassStorageDisk::free() {
    IOBlockStorageDevice::free();
}
IOReturn EdenXHCIMassStorageDisk::doAsyncReadWrite(IOMemoryDescriptor *, UInt64, UInt64,
                                                   IOStorageAttributes *, IOStorageCompletion *) {
    return kIOReturnUnsupported;
}
IOReturn EdenXHCIMassStorageDisk::doSynchronize(UInt64, UInt64, IOStorageSynchronizeOptions) {
    return kIOReturnSuccess;
}
IOReturn EdenXHCIMassStorageDisk::doEjectMedia() {
    return kIOReturnSuccess;
}
IOReturn EdenXHCIMassStorageDisk::doFormatMedia(UInt64) {
    return kIOReturnUnsupported;
}
UInt32 EdenXHCIMassStorageDisk::doGetFormatCapacities(UInt64 *, UInt32) const {
    return 0;
}
char *EdenXHCIMassStorageDisk::getVendorString() {
    return fVendorStr;
}
char *EdenXHCIMassStorageDisk::getProductString() {
    return fProductStr;
}
char *EdenXHCIMassStorageDisk::getRevisionString() {
    return fRevisionStr;
}
char *EdenXHCIMassStorageDisk::getAdditionalDeviceInfoString() {
    return fRevisionStr;
}
IOReturn EdenXHCIMassStorageDisk::reportBlockSize(UInt64 *b) {
    if (b)
        *b = 512;
    return kIOReturnSuccess;
}
IOReturn EdenXHCIMassStorageDisk::reportEjectability(bool *e) {
    if (e)
        *e = true;
    return kIOReturnSuccess;
}
IOReturn EdenXHCIMassStorageDisk::reportMaxValidBlock(UInt64 *m) {
    if (m)
        *m = 0;
    return kIOReturnSuccess;
}
IOReturn EdenXHCIMassStorageDisk::reportMediaState(bool *p, bool *c) {
    if (p)
        *p = false;
    if (c)
        *c = false;
    return kIOReturnSuccess;
}
IOReturn EdenXHCIMassStorageDisk::reportRemovability(bool *r) {
    if (r)
        *r = true;
    return kIOReturnSuccess;
}
IOReturn EdenXHCIMassStorageDisk::reportWriteProtection(bool *w) {
    if (w)
        *w = false;
    return kIOReturnSuccess;
}

/* IOInterruptEventSource wiring to IOPCIDevice */
IOInterruptEventSource *IOInterruptEventSource::interruptEventSource(OSObject *inOwner,
                                                                     Action inAction,
                                                                     IOService *inProvider,
                                                                     int inIntIndex) {
    IOInterruptEventSource *src = new IOInterruptEventSource();
    src->owner = inOwner;
    src->fAction = inAction;
    src->fProvider = inProvider;
    src->fIntIndex = inIntIndex;
    src->enabled = false;
    if (IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, inProvider)) {
        pci->setRegisteredInterrupt(src);
    }
    return src;
}

void IOInterruptEventSource::free() {
    if (IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, fProvider)) {
        pci->setRegisteredInterrupt(NULL);
    }
    IOEventSource::free();
}

/* IOLock with per-event condition variable (real pthread_mutex + pthread_cond) */
struct IOLock {
    pthread_mutex_t mtx;
    pthread_cond_t cv;
};

struct IORecursiveLock {
    pthread_mutex_t mtx;
};

static uint64_t monotonic_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

extern "C" {

IOLock *IOLockAlloc(void) {
    IOLock *l = (IOLock *)calloc(1, sizeof(IOLock));
    pthread_mutex_init(&l->mtx, NULL);
    pthread_cond_init(&l->cv, NULL);
    return l;
}

void IOLockFree(IOLock *lock) {
    if (!lock)
        return;
    pthread_cond_destroy(&lock->cv);
    pthread_mutex_destroy(&lock->mtx);
    free(lock);
}

void IOLockLock(IOLock *lock) {
    if (lock)
        pthread_mutex_lock(&lock->mtx);
}

void IOLockUnlock(IOLock *lock) {
    if (lock)
        pthread_mutex_unlock(&lock->mtx);
}

bool IOLockTryLock(IOLock *lock) {
    return lock && (pthread_mutex_trylock(&lock->mtx) == 0);
}

int IOLockSleep(IOLock *lock, void *event, uint32_t interType) {
    (void)event;
    (void)interType;
    if (!lock)
        return THREAD_AWAKENED;
    pthread_cond_wait(&lock->cv, &lock->mtx);
    return THREAD_AWAKENED;
}

int IOLockSleepDeadline(IOLock *lock, void *event, AbsoluteTime deadline, uint32_t interType) {
    (void)event;
    (void)interType;
    if (!lock)
        return THREAD_TIMED_OUT;
    uint64_t now = monotonic_ns();
    if (deadline <= now)
        return THREAD_TIMED_OUT;
    uint64_t delta_ns = deadline - now;

    /* macOS pthread_cond_timedwait uses CLOCK_REALTIME. Convert delta_ns safely. */
    struct timespec rt;
    clock_gettime(CLOCK_REALTIME, &rt);
    uint64_t target_ns = (uint64_t)rt.tv_nsec + delta_ns;
    rt.tv_sec += (time_t)(target_ns / 1000000000ULL);
    rt.tv_nsec = (long)(target_ns % 1000000000ULL);

    int rc = pthread_cond_timedwait(&lock->cv, &lock->mtx, &rt);
    return (rc == ETIMEDOUT) ? THREAD_TIMED_OUT : THREAD_AWAKENED;
}

void IOLockWakeup(IOLock *lock, void *event, bool oneThread) {
    (void)event;
    if (!lock)
        return;
    if (oneThread)
        pthread_cond_signal(&lock->cv);
    else
        pthread_cond_broadcast(&lock->cv);
}

IORecursiveLock *IORecursiveLockAlloc(void) {
    IORecursiveLock *l = (IORecursiveLock *)calloc(1, sizeof(IORecursiveLock));
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&l->mtx, &attr);
    pthread_mutexattr_destroy(&attr);
    return l;
}

void IORecursiveLockFree(IORecursiveLock *lock) {
    if (!lock)
        return;
    pthread_mutex_destroy(&lock->mtx);
    free(lock);
}

void IORecursiveLockLock(IORecursiveLock *lock) {
    if (lock)
        pthread_mutex_lock(&lock->mtx);
}

void IORecursiveLockUnlock(IORecursiveLock *lock) {
    if (lock)
        pthread_mutex_unlock(&lock->mtx);
}

void *IOMalloc(vm_size_t size) {
    return malloc(size ? size : 1);
}

void IOFree(void *address, vm_size_t size) {
    (void)size;
    free(address);
}

void *IOMallocAligned(vm_size_t size, vm_size_t alignment) {
    void *p = NULL;
    if (alignment < sizeof(void *))
        alignment = sizeof(void *);
    if (posix_memalign(&p, alignment, size ? size : 1) != 0)
        return NULL;
    return p;
}

void IOFreeAligned(void *address, vm_size_t size) {
    (void)size;
    free(address);
}

static std::atomic<bool> gHostShuttingDown{false};
static std::mutex gHostThreadsMtx;
static std::vector<pthread_t> gHostThreads;

void HostPrepareShutdown(void) {
    gHostShuttingDown.store(true, std::memory_order_release);
}

void HostJoinKernelThreads(void) {
    gHostShuttingDown.store(true, std::memory_order_release);
    std::vector<pthread_t> threads;
    {
        std::lock_guard<std::mutex> lk(gHostThreadsMtx);
        threads.swap(gHostThreads);
    }
    for (pthread_t t : threads) {
        pthread_join(t, NULL);
    }
    gHostShuttingDown.store(false, std::memory_order_release);
}

void IOSleep(unsigned milliseconds) {
    uint64_t end = monotonic_ns() + (uint64_t)milliseconds * 1000000ULL;
    while (monotonic_ns() < end) {
        if (gHostShuttingDown.load(std::memory_order_acquire))
            break;
        uint64_t rem_ns = end - monotonic_ns();
        uint64_t step_us = (rem_ns > 5000000ULL) ? 5000ULL : (rem_ns / 1000ULL);
        if (step_us == 0)
            step_us = 1;
        usleep((useconds_t)step_us);
    }
}

void IODelay(unsigned microseconds) {
    usleep((useconds_t)microseconds);
}

static std::atomic<void (*)(void)> gLogSyncHook{nullptr};

void HostSetLogSyncHook(void (*fn)(void)) {
    gLogSyncHook.store(fn, std::memory_order_release);
}

void IOLog(const char *format, ...) {
    auto hook = gLogSyncHook.load(std::memory_order_acquire);
    if (hook)
        hook();
    if (!gHostVerboseLog)
        return;
    va_list ap;
    va_start(ap, format);
    vfprintf(stderr, format, ap);
    va_end(ap);
}

void kprintf(const char *format, ...) {
    auto hook = gLogSyncHook.load(std::memory_order_acquire);
    if (hook)
        hook();
    if (!gHostVerboseLog)
        return;
    va_list ap;
    va_start(ap, format);
    vfprintf(stderr, format, ap);
    va_end(ap);
}

void clock_get_uptime(AbsoluteTime *result) {
    if (result)
        *result = monotonic_ns();
}

void clock_interval_to_absolutetime_interval(uint32_t interval, uint32_t scale_factor,
                                             uint64_t *result) {
    if (!result)
        return;
    if (scale_factor == 0) {
        *result = 0;
        return;
    }
    *result = ((uint64_t)interval * 1000000000ULL) / (uint64_t)scale_factor;
}

void clock_interval_to_deadline(uint32_t interval, uint32_t scale_factor, AbsoluteTime *result) {
    uint64_t delta = 0;
    clock_interval_to_absolutetime_interval(interval, scale_factor, &delta);
    if (result)
        *result = monotonic_ns() + delta;
}

void absolutetime_to_nanoseconds(AbsoluteTime abstime, uint64_t *result) {
    if (result)
        *result = abstime;
}

void nanoseconds_to_absolutetime(uint64_t nanoseconds, AbsoluteTime *result) {
    if (result)
        *result = nanoseconds;
}

int32_t OSIncrementAtomic(volatile int32_t *address) {
    return __atomic_fetch_add(address, 1, __ATOMIC_ACQ_REL);
}

int32_t OSDecrementAtomic(volatile int32_t *address) {
    return __atomic_fetch_sub(address, 1, __ATOMIC_ACQ_REL);
}

int32_t OSAddAtomic(int32_t amount, volatile int32_t *address) {
    return __atomic_fetch_add(address, amount, __ATOMIC_ACQ_REL);
}

struct HostThreadArgs {
    thread_continue_t fn;
    void *param;
};

static void *host_thread_entry(void *raw) {
    HostThreadArgs *args = (HostThreadArgs *)raw;
    thread_continue_t fn = args->fn;
    void *param = args->param;
    free(args);
    fn(param, THREAD_AWAKENED);
    return NULL;
}

kern_return_t kernel_thread_start(thread_continue_t continuation, void *parameter,
                                  thread_t *new_thread) {
    HostThreadArgs *args = (HostThreadArgs *)malloc(sizeof(HostThreadArgs));
    args->fn = continuation;
    args->param = parameter;
    pthread_t tid;
    if (pthread_create(&tid, NULL, host_thread_entry, args) != 0) {
        free(args);
        return kIOReturnNoResources;
    }
    {
        std::lock_guard<std::mutex> lk(gHostThreadsMtx);
        gHostThreads.push_back(tid);
    }
    if (new_thread)
        *new_thread = (thread_t)(uintptr_t)tid;
    return KERN_SUCCESS;
}

void thread_deallocate(thread_t thread) {
    (void)thread;
}

thread_t current_thread(void) {
    return (thread_t)(uintptr_t)pthread_self();
}

kern_return_t thread_terminate(thread_t thread) {
    (void)thread;
    return KERN_SUCCESS;
}

} /* extern "C" */

/* Weak default DMA hooks; overridden by XHCISim when active. */
static void (*gDmaAllocHook)(void *, size_t) = NULL;
static void (*gDmaFreeHook)(void *, size_t) = NULL;

void HostDmaSetHooks(void (*onAlloc)(void *, size_t), void (*onFree)(void *, size_t)) {
    gDmaAllocHook = onAlloc;
    gDmaFreeHook = onFree;
}

void HostDmaOnAlloc(void *ptr, size_t len) {
    if (gDmaAllocHook)
        gDmaAllocHook(ptr, len);
}

void HostDmaOnFree(void *ptr, size_t len) {
    if (gDmaFreeHook)
        gDmaFreeHook(ptr, len);
}
