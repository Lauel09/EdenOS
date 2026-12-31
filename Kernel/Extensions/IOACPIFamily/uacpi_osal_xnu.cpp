/*
 * Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * XNU Kernel OSAL implementation for upstream MIT-licensed uACPI.
 * Maps uacpi_kernel_* APIs onto XNU IOKit/Mach primitives cleanly across
 * both arm64 and amd64 (x86_64) with zero arch-specific assembly.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/OSAtomic.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/thread_call.h>
#include <machine/machine_routines.h>

#include <uacpi/kernel_api.h>
#include <uacpi/status.h>
#include <uacpi/types.h>

#include "uacpi_osal_xnu.h"
#include "acpi_arch.h"

extern "C" void kprintf(const char *fmt, ...);

namespace {

uint64_t g_rsdp_phys = 0;
bool     g_osal_verbose = false;

/*
 * Physical mapping tracker.
 * uACPI requires uacpi_kernel_map() to accept unaligned physical addresses
 * and preserve the in-page offset on the returned virtual pointer.
 */
constexpr size_t kMaxMappings = 256;

struct PhysMapping {
    void               *vaddr;
    IOMemoryDescriptor *desc;
    IOMemoryMap        *map;
    bool                in_use;
};

IOLock       *g_map_lock = nullptr;
IOSimpleLock *g_irq_lock = nullptr;
PhysMapping   g_mappings[kMaxMappings] = {};

void ensure_osal_locks(void)
{
    if (!g_map_lock) {
        g_map_lock = IOLockAlloc();
    }
    if (!g_irq_lock) {
        g_irq_lock = IOSimpleLockAlloc();
    }
}

/*
 * Size-prefixed heap allocation header (16-byte aligned) so uacpi_kernel_free()
 * always knows the exact byte size required by XNU's IOFree(ptr, size).
 */
struct AllocHeader {
    size_t size;
    size_t magic;
};

constexpr size_t kAllocMagic = 0x55414350494D454DULL; /* "UACPIMEM" */

struct XnuSemaphore {
    IOLock   *lock;
    uint32_t  units;
};

struct XnuIoRange {
    uacpi_io_addr base;
    uacpi_size    len;
};

struct XnuPciDev {
    uacpi_pci_address addr;
};

struct XnuWorkItem {
    uacpi_work_handler handler;
    uacpi_handle       ctx;
    thread_call_t      call;
};

struct XnuIrqHandler {
    uacpi_u32                irq = 0;
    uacpi_interrupt_handler  handler = nullptr;
    uacpi_handle             ctx = nullptr;
    bool                     in_use = false;
};

constexpr unsigned kMaxIrqHandlers = 8;
XnuIrqHandler g_irq_handlers[kMaxIrqHandlers] = {};

volatile SInt32 g_pending_work = 0;

void xnu_work_trampoline(thread_call_param_t p0, thread_call_param_t p1)
{
    (void)p1;
    auto *item = reinterpret_cast<XnuWorkItem *>(p0);
    if (!item) {
        OSDecrementAtomic(&g_pending_work);
        return;
    }
    /* Capture handler & ctx before invoking so handler may reuse/free item. */
    uacpi_work_handler fn = item->handler;
    uacpi_handle ctx = item->ctx;
    item->handler = nullptr;
    item->ctx = nullptr;
    if (fn) {
        fn(ctx);
    }
    OSDecrementAtomic(&g_pending_work);
}

} // namespace

extern "C" {

void uacpi_osal_init(void)
{
    ensure_osal_locks();
}

void uacpi_osal_set_rsdp(uint64_t rsdp_phys)
{
    g_rsdp_phys = rsdp_phys;
}

uint64_t uacpi_osal_get_rsdp(void)
{
    return g_rsdp_phys;
}

void uacpi_osal_set_verbose(bool verbose)
{
    g_osal_verbose = verbose;
}

uacpi_status uacpi_kernel_get_rsdp(uacpi_phys_addr *out_rsdp_address)
{
    if (!out_rsdp_address || g_rsdp_phys == 0) {
        return UACPI_STATUS_NOT_FOUND;
    }
    *out_rsdp_address = static_cast<uacpi_phys_addr>(g_rsdp_phys);
    return UACPI_STATUS_OK;
}

void *uacpi_kernel_map(uacpi_phys_addr addr, uacpi_size len)
{
    if (len == 0) {
        return nullptr;
    }
    ensure_osal_locks();

    const uint64_t page_mask = static_cast<uint64_t>(PAGE_SIZE) - 1ULL;
    const uint64_t phys_aligned = static_cast<uint64_t>(addr) & ~page_mask;
    const uint64_t page_offset = static_cast<uint64_t>(addr) - phys_aligned;
    const uint64_t map_len = ((page_offset + static_cast<uint64_t>(len) + page_mask) & ~page_mask);

    IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
        static_cast<IOPhysicalAddress>(phys_aligned),
        static_cast<IOByteCount>(map_len),
        kIODirectionInOut);
    if (!desc) {
        return nullptr;
    }

    IOMemoryMap *map = desc->createMappingInTask(kernel_task, 0, kIOMapAnywhere);
    if (!map) {
        desc->release();
        return nullptr;
    }

    uint8_t *base_va = reinterpret_cast<uint8_t *>(map->getVirtualAddress());
    void *ret = base_va + page_offset;

    if (g_map_lock) {
        IOLockLock(g_map_lock);
    }
    bool stored = false;
    for (size_t i = 0; i < kMaxMappings; ++i) {
        if (!g_mappings[i].in_use) {
            g_mappings[i].vaddr = ret;
            g_mappings[i].desc = desc;
            g_mappings[i].map = map;
            g_mappings[i].in_use = true;
            stored = true;
            break;
        }
    }
    if (g_map_lock) {
        IOLockUnlock(g_map_lock);
    }

    if (!stored) {
        map->release();
        desc->release();
        kprintf("[uACPI-OSAL] mapping table full (%zu)\n", kMaxMappings);
        return nullptr;
    }

    return ret;
}

void uacpi_kernel_unmap(void *addr, uacpi_size len)
{
    (void)len;
    if (!addr || !g_map_lock) {
        return;
    }

    IOMemoryMap *map = nullptr;
    IOMemoryDescriptor *desc = nullptr;

    IOLockLock(g_map_lock);
    for (size_t i = 0; i < kMaxMappings; ++i) {
        if (g_mappings[i].in_use && g_mappings[i].vaddr == addr) {
            map = g_mappings[i].map;
            desc = g_mappings[i].desc;
            g_mappings[i].vaddr = nullptr;
            g_mappings[i].map = nullptr;
            g_mappings[i].desc = nullptr;
            g_mappings[i].in_use = false;
            break;
        }
    }
    IOLockUnlock(g_map_lock);

    if (map) {
        map->release();
    }
    if (desc) {
        desc->release();
    }
}

void uacpi_kernel_log(uacpi_log_level level, const uacpi_char *msg)
{
    if (!msg) {
        return;
    }
    if (!g_osal_verbose && level > UACPI_LOG_WARN) {
        return;
    }
    const char *tag = "INFO";
    switch (level) {
        case UACPI_LOG_ERROR: tag = "ERR"; break;
        case UACPI_LOG_WARN:  tag = "WARN"; break;
        case UACPI_LOG_INFO:  tag = "INFO"; break;
        case UACPI_LOG_TRACE: tag = "TRACE"; break;
        case UACPI_LOG_DEBUG: tag = "DEBUG"; break;
        default: break;
    }
    kprintf("[uACPI:%s] %s", tag, msg);
}

void *uacpi_kernel_alloc(uacpi_size size)
{
    if (size == 0) {
        size = 1;
    }
    size_t total = sizeof(AllocHeader) + static_cast<size_t>(size);
    auto *hdr = reinterpret_cast<AllocHeader *>(IOMalloc(total));
    if (!hdr) {
        return nullptr;
    }
    hdr->size = static_cast<size_t>(size);
    hdr->magic = kAllocMagic;
    return reinterpret_cast<void *>(hdr + 1);
}

void uacpi_kernel_free(void *mem)
{
    if (!mem) {
        return;
    }
    auto *hdr = reinterpret_cast<AllocHeader *>(mem) - 1;
    if (hdr->magic != kAllocMagic) {
        kprintf("[uACPI-OSAL] warning: freeing unheadered ptr %p\n", mem);
        return;
    }
    size_t total = sizeof(AllocHeader) + hdr->size;
    hdr->magic = 0;
    IOFree(hdr, total);
}

uacpi_u64 uacpi_kernel_get_nanoseconds_since_boot(void)
{
    uint64_t abstime = 0;
    uint64_t ns = 0;
    clock_get_uptime(&abstime);
    absolutetime_to_nanoseconds(abstime, &ns);
    return ns;
}

void uacpi_kernel_stall(uacpi_u8 usec)
{
    IODelay(usec);
}

void uacpi_kernel_sleep(uacpi_u64 msec)
{
    if (msec == 0) {
        return;
    }
    uint32_t ms = (msec > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : static_cast<uint32_t>(msec);
    IOSleep(ms);
}

uacpi_handle uacpi_kernel_create_semaphore(uacpi_u32 initial_units)
{
    auto *sem = reinterpret_cast<XnuSemaphore *>(IOMalloc(sizeof(XnuSemaphore)));
    if (!sem) {
        return nullptr;
    }
    sem->lock = IOLockAlloc();
    if (!sem->lock) {
        IOFree(sem, sizeof(XnuSemaphore));
        return nullptr;
    }
    sem->units = initial_units;
    return reinterpret_cast<uacpi_handle>(sem);
}

void uacpi_kernel_free_semaphore(uacpi_handle handle)
{
    auto *sem = reinterpret_cast<XnuSemaphore *>(handle);
    if (!sem) {
        return;
    }
    if (sem->lock) {
        IOLockFree(sem->lock);
    }
    IOFree(sem, sizeof(XnuSemaphore));
}

uacpi_status uacpi_kernel_wait_for_semaphore(uacpi_handle handle, uacpi_u16 timeout)
{
    auto *sem = reinterpret_cast<XnuSemaphore *>(handle);
    if (!sem || !sem->lock) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }

    uint64_t start_ns = 0;
    if (timeout != 0 && timeout != 0xFFFF) {
        start_ns = uacpi_kernel_get_nanoseconds_since_boot();
    }

    for (;;) {
        IOLockLock(sem->lock);
        if (sem->units > 0) {
            sem->units--;
            IOLockUnlock(sem->lock);
            return UACPI_STATUS_OK;
        }
        IOLockUnlock(sem->lock);

        if (timeout == 0) {
            return UACPI_STATUS_TIMEOUT;
        }
        if (timeout != 0xFFFF) {
            uint64_t elapsed_ms =
                (uacpi_kernel_get_nanoseconds_since_boot() - start_ns) / 1000000ULL;
            if (elapsed_ms >= timeout) {
                return UACPI_STATUS_TIMEOUT;
            }
        }
        IOSleep(1);
    }
}

void uacpi_kernel_signal_semaphore(uacpi_handle handle)
{
    auto *sem = reinterpret_cast<XnuSemaphore *>(handle);
    if (!sem || !sem->lock) {
        return;
    }
    IOLockLock(sem->lock);
    if (sem->units < 0xFFFFFFFFU) {
        sem->units++;
    }
    IOLockUnlock(sem->lock);
}

uacpi_thread_id uacpi_kernel_get_thread_id(void)
{
    void *t = reinterpret_cast<void *>(current_thread());
    return t ? reinterpret_cast<uacpi_thread_id>(t)
             : reinterpret_cast<uacpi_thread_id>(static_cast<uintptr_t>(1));
}

uacpi_interrupt_state uacpi_kernel_disable_interrupts(void)
{
    return ml_set_interrupts_enabled(FALSE) ? 1 : 0;
}

void uacpi_kernel_restore_interrupts(uacpi_interrupt_state state)
{
    ml_set_interrupts_enabled(state ? TRUE : FALSE);
}

uacpi_handle uacpi_kernel_create_spinlock(void)
{
    return reinterpret_cast<uacpi_handle>(IOSimpleLockAlloc());
}

void uacpi_kernel_free_spinlock(uacpi_handle handle)
{
    if (handle) {
        IOSimpleLockFree(reinterpret_cast<IOSimpleLock *>(handle));
    }
}

uacpi_cpu_flags uacpi_kernel_lock_spinlock(uacpi_handle handle)
{
    if (!handle) {
        return 0;
    }
    IOInterruptState state =
        IOSimpleLockLockDisableInterrupt(reinterpret_cast<IOSimpleLock *>(handle));
    return static_cast<uacpi_cpu_flags>(state);
}

void uacpi_kernel_unlock_spinlock(uacpi_handle handle, uacpi_cpu_flags flags)
{
    if (!handle) {
        return;
    }
    IOSimpleLockUnlockEnableInterrupt(
        reinterpret_cast<IOSimpleLock *>(handle),
        static_cast<IOInterruptState>(flags));
}

uacpi_status uacpi_kernel_io_map(uacpi_io_addr base, uacpi_size len, uacpi_handle *out_handle)
{
    if (!out_handle) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    auto *range = reinterpret_cast<XnuIoRange *>(IOMalloc(sizeof(XnuIoRange)));
    if (!range) {
        return UACPI_STATUS_OUT_OF_MEMORY;
    }
    range->base = base;
    range->len = len;
    *out_handle = reinterpret_cast<uacpi_handle>(range);
    return UACPI_STATUS_OK;
}

void uacpi_kernel_io_unmap(uacpi_handle handle)
{
    if (handle) {
        IOFree(handle, sizeof(XnuIoRange));
    }
}

uacpi_status uacpi_kernel_io_read8(uacpi_handle handle, uacpi_size offset, uacpi_u8 *out_value)
{
    auto *range = reinterpret_cast<XnuIoRange *>(handle);
    if (!range || !out_value) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    *out_value = acpi_arch_io_read8(static_cast<uint16_t>(range->base + offset));
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_io_read16(uacpi_handle handle, uacpi_size offset, uacpi_u16 *out_value)
{
    auto *range = reinterpret_cast<XnuIoRange *>(handle);
    if (!range || !out_value) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    *out_value = acpi_arch_io_read16(static_cast<uint16_t>(range->base + offset));
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_io_read32(uacpi_handle handle, uacpi_size offset, uacpi_u32 *out_value)
{
    auto *range = reinterpret_cast<XnuIoRange *>(handle);
    if (!range || !out_value) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    *out_value = acpi_arch_io_read32(static_cast<uint16_t>(range->base + offset));
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_io_write8(uacpi_handle handle, uacpi_size offset, uacpi_u8 in_value)
{
    auto *range = reinterpret_cast<XnuIoRange *>(handle);
    if (!range) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    acpi_arch_io_write8(static_cast<uint16_t>(range->base + offset), in_value);
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_io_write16(uacpi_handle handle, uacpi_size offset, uacpi_u16 in_value)
{
    auto *range = reinterpret_cast<XnuIoRange *>(handle);
    if (!range) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    acpi_arch_io_write16(static_cast<uint16_t>(range->base + offset), in_value);
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_io_write32(uacpi_handle handle, uacpi_size offset, uacpi_u32 in_value)
{
    auto *range = reinterpret_cast<XnuIoRange *>(handle);
    if (!range) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    acpi_arch_io_write32(static_cast<uint16_t>(range->base + offset), in_value);
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_pci_device_open(uacpi_pci_address address, uacpi_handle *out_handle)
{
    if (!out_handle) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    auto *dev = reinterpret_cast<XnuPciDev *>(IOMalloc(sizeof(XnuPciDev)));
    if (!dev) {
        return UACPI_STATUS_OUT_OF_MEMORY;
    }
    dev->addr = address;
    *out_handle = reinterpret_cast<uacpi_handle>(dev);
    return UACPI_STATUS_OK;
}

void uacpi_kernel_pci_device_close(uacpi_handle handle)
{
    if (handle) {
        IOFree(handle, sizeof(XnuPciDev));
    }
}

uacpi_status uacpi_kernel_pci_read8(uacpi_handle device, uacpi_size offset, uacpi_u8 *value)
{
    auto *dev = reinterpret_cast<XnuPciDev *>(device);
    if (!dev || !value) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    uint64_t v = 0xFF;
    if (!acpi_arch_pci_read(dev->addr.segment, dev->addr.bus, dev->addr.device,
                            dev->addr.function, static_cast<uint32_t>(offset), 1, &v)) {
        *value = 0xFF;
        return UACPI_STATUS_NOT_FOUND;
    }
    *value = static_cast<uacpi_u8>(v & 0xFFU);
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_pci_read16(uacpi_handle device, uacpi_size offset, uacpi_u16 *value)
{
    auto *dev = reinterpret_cast<XnuPciDev *>(device);
    if (!dev || !value) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    uint64_t v = 0xFFFF;
    if (!acpi_arch_pci_read(dev->addr.segment, dev->addr.bus, dev->addr.device,
                            dev->addr.function, static_cast<uint32_t>(offset), 2, &v)) {
        *value = 0xFFFF;
        return UACPI_STATUS_NOT_FOUND;
    }
    *value = static_cast<uacpi_u16>(v & 0xFFFFU);
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_pci_read32(uacpi_handle device, uacpi_size offset, uacpi_u32 *value)
{
    auto *dev = reinterpret_cast<XnuPciDev *>(device);
    if (!dev || !value) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    uint64_t v = 0xFFFFFFFFU;
    if (!acpi_arch_pci_read(dev->addr.segment, dev->addr.bus, dev->addr.device,
                            dev->addr.function, static_cast<uint32_t>(offset), 4, &v)) {
        *value = 0xFFFFFFFFU;
        return UACPI_STATUS_NOT_FOUND;
    }
    *value = static_cast<uacpi_u32>(v & 0xFFFFFFFFU);
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_pci_write8(uacpi_handle device, uacpi_size offset, uacpi_u8 value)
{
    auto *dev = reinterpret_cast<XnuPciDev *>(device);
    if (!dev) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    return acpi_arch_pci_write(dev->addr.segment, dev->addr.bus, dev->addr.device,
                               dev->addr.function, static_cast<uint32_t>(offset), 1, value)
        ? UACPI_STATUS_OK : UACPI_STATUS_NOT_FOUND;
}

uacpi_status uacpi_kernel_pci_write16(uacpi_handle device, uacpi_size offset, uacpi_u16 value)
{
    auto *dev = reinterpret_cast<XnuPciDev *>(device);
    if (!dev) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    return acpi_arch_pci_write(dev->addr.segment, dev->addr.bus, dev->addr.device,
                               dev->addr.function, static_cast<uint32_t>(offset), 2, value)
        ? UACPI_STATUS_OK : UACPI_STATUS_NOT_FOUND;
}

uacpi_status uacpi_kernel_pci_write32(uacpi_handle device, uacpi_size offset, uacpi_u32 value)
{
    auto *dev = reinterpret_cast<XnuPciDev *>(device);
    if (!dev) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    return acpi_arch_pci_write(dev->addr.segment, dev->addr.bus, dev->addr.device,
                               dev->addr.function, static_cast<uint32_t>(offset), 4, value)
        ? UACPI_STATUS_OK : UACPI_STATUS_NOT_FOUND;
}

uacpi_status uacpi_kernel_handle_firmware_request(uacpi_firmware_request *req)
{
    if (!req) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    switch (req->type) {
        case UACPI_FIRMWARE_REQUEST_TYPE_BREAKPOINT:
            kprintf("[uACPI] AML Breakpoint requested\n");
            break;
        case UACPI_FIRMWARE_REQUEST_TYPE_FATAL:
            kprintf("[uACPI] AML Fatal: type=0x%x code=0x%x arg=0x%llx\n",
                    req->fatal.type, req->fatal.code,
                    (unsigned long long)req->fatal.arg);
            break;
        default:
            break;
    }
    return UACPI_STATUS_OK;
}

uacpi_status uacpi_kernel_install_interrupt_handler(
    uacpi_u32 irq, uacpi_interrupt_handler handler, uacpi_handle ctx,
    uacpi_handle *out_irq_handle)
{
    if (!handler || !out_irq_handle) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    if (!g_irq_lock) {
        return UACPI_STATUS_OUT_OF_MEMORY;
    }
    uacpi_status status = UACPI_STATUS_OUT_OF_MEMORY;
    IOInterruptState flags = IOSimpleLockLockDisableInterrupt(g_irq_lock);
    for (unsigned i = 0; i < kMaxIrqHandlers; ++i) {
        if (g_irq_handlers[i].in_use) {
            if (g_irq_handlers[i].irq == irq && g_irq_handlers[i].handler == handler) {
                g_irq_handlers[i].ctx = ctx;
                *out_irq_handle = &g_irq_handlers[i];
                status = UACPI_STATUS_OK;
                break;
            }
            continue;
        }
        g_irq_handlers[i].irq = irq;
        g_irq_handlers[i].handler = handler;
        g_irq_handlers[i].ctx = ctx;
        g_irq_handlers[i].in_use = true;
        *out_irq_handle = &g_irq_handlers[i];
        status = UACPI_STATUS_OK;
        break;
    }
    IOSimpleLockUnlockEnableInterrupt(g_irq_lock, flags);
    return status;
}

uacpi_status uacpi_kernel_uninstall_interrupt_handler(
    uacpi_interrupt_handler handler, uacpi_handle irq_handle)
{
    auto *entry = reinterpret_cast<XnuIrqHandler *>(irq_handle);
    if (!entry || !handler || !g_irq_lock) {
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    IOInterruptState flags = IOSimpleLockLockDisableInterrupt(g_irq_lock);
    if (!entry->in_use || entry->handler != handler) {
        IOSimpleLockUnlockEnableInterrupt(g_irq_lock, flags);
        return UACPI_STATUS_INVALID_ARGUMENT;
    }
    entry->handler = nullptr;
    entry->ctx = nullptr;
    entry->in_use = false;
    IOSimpleLockUnlockEnableInterrupt(g_irq_lock, flags);
    return UACPI_STATUS_OK;
}

int uacpi_osal_dispatch_interrupt(unsigned irq)
{
    int handled = 0;
    if (!g_irq_lock) {
        return 0;
    }
    IOInterruptState flags = IOSimpleLockLockDisableInterrupt(g_irq_lock);
    for (unsigned i = 0; i < kMaxIrqHandlers; ++i) {
        if (!g_irq_handlers[i].in_use || g_irq_handlers[i].irq != irq) {
            continue;
        }
        uacpi_interrupt_handler fn = g_irq_handlers[i].handler;
        if (fn && fn(g_irq_handlers[i].ctx)) {
            handled = 1;
        }
    }
    IOSimpleLockUnlockEnableInterrupt(g_irq_lock, flags);
    return handled;
}

uacpi_handle uacpi_kernel_create_work_item(void)
{
    auto *item = reinterpret_cast<XnuWorkItem *>(IOMalloc(sizeof(XnuWorkItem)));
    if (!item) {
        return nullptr;
    }
    item->handler = nullptr;
    item->ctx = nullptr;
    item->call = thread_call_allocate(xnu_work_trampoline, reinterpret_cast<thread_call_param_t>(item));
    if (!item->call) {
        IOFree(item, sizeof(XnuWorkItem));
        return nullptr;
    }
    return reinterpret_cast<uacpi_handle>(item);
}

void uacpi_kernel_free_work_item(uacpi_handle handle)
{
    auto *item = reinterpret_cast<XnuWorkItem *>(handle);
    if (!item) {
        return;
    }
    if (item->call) {
        thread_call_free(item->call);
    }
    IOFree(item, sizeof(XnuWorkItem));
}

void uacpi_kernel_schedule_work(
    uacpi_work_type type, uacpi_handle work_item, uacpi_work_handler handler,
    uacpi_handle ctx)
{
    (void)type;
    auto *item = reinterpret_cast<XnuWorkItem *>(work_item);
    if (!item || !item->call) {
        if (handler) {
            handler(ctx);
        }
        return;
    }
    item->handler = handler;
    item->ctx = ctx;
    OSIncrementAtomic(&g_pending_work);
    thread_call_enter(item->call);
}

uacpi_status uacpi_kernel_wait_for_work_completion(void)
{
    int spins = 0;
    while (g_pending_work > 0 && spins < 5000) {
        IOSleep(1);
        spins++;
    }
    return UACPI_STATUS_OK;
}

} // extern "C"
