/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PrivateFrameworks/CoreSymbolication.framework — Apple C ABI implementation
 */

#include "cs_internal.h"

#include <algorithm>
#include <cstring>
#include <mach/mach.h>
#include <unistd.h>

namespace cs {

CSSymbolOwnerImpl::CSSymbolOwnerImpl()
    : CSObject(CSObjectKind::SymbolOwner) {}

CSSymbolOwnerImpl::~CSSymbolOwnerImpl() {
    if (fast_sym_objs) {
        for (size_t i = 0; i < fast_syms.size(); ++i) {
            CSSymbolImpl *s = fast_sym_objs[i].load(std::memory_order_relaxed);
            if (s) s->release();
        }
    }
    for (auto &kv : dwarf_sym_cache) {
        if (kv.second) kv.second->release();
    }
    for (auto &kv : source_info_cache) {
        if (kv.second) kv.second->release();
    }
    if (dwarf_ctx) {
        destroyLLVMDwarfContext(dwarf_ctx.release());
    }
}

CSSymbolicatorImpl::~CSSymbolicatorImpl() {
    for (CSSymbolOwnerImpl *o : owners) {
        if (o) o->release();
    }
    owners.clear();
    if (owns_task_port && task != MACH_PORT_NULL && task != mach_task_self()) {
        mach_port_deallocate(mach_task_self(), task);
    }
}

bool CSSymbolOwnerImpl::containsAddress(uint64_t addr) const {
    for (const auto &seg : segments) {
        if (addr >= seg.vmaddr_slid && addr < seg.vmaddr_slid + seg.vmsize) {
            return true;
        }
    }
    if (text_vmsize > 0 && addr >= base_address && addr < base_address + text_vmsize) {
        return true;
    }
    return false;
}

CSSymbolImpl *CSSymbolOwnerImpl::materializeFastSym(size_t idx) {
    if (idx >= fast_syms.size() || !fast_sym_objs) return nullptr;
    CSSymbolImpl *existing = fast_sym_objs[idx].load(std::memory_order_acquire);
    if (existing) return existing;

    const FastSymEntry &fe = fast_syms[idx];
    auto *sym = new CSSymbolImpl();
    sym->owner = this;
    sym->range.location = fe.slid_addr;
    sym->range.length = fe.length;
    sym->is_function = fe.is_function;
    sym->is_external = fe.is_external;
    sym->is_unnamed = fe.is_unnamed;
    sym->is_function_starts = fe.is_function_starts;
    sym->is_nlist = !fe.is_function_starts;
    if (fe.raw_name && !fe.is_unnamed) {
        sym->mangled_name = fe.raw_name;
        sym->demangled_name = demangleSymbolName(sym->mangled_name);
    }

    CSSymbolImpl *expected = nullptr;
    if (fast_sym_objs[idx].compare_exchange_strong(expected, sym,
                                                   std::memory_order_release,
                                                   std::memory_order_acquire)) {
        return sym;
    }
    sym->release();
    return expected;
}

CSSymbolImpl *CSSymbolOwnerImpl::lookupFastSymbol(uint64_t addr) {
    if (fast_syms.empty()) return nullptr;
    /* Binary search: find last entry with slid_addr <= addr */
    auto it = std::upper_bound(
        fast_syms.begin(), fast_syms.end(), addr,
        [](uint64_t a, const FastSymEntry &e) { return a < e.slid_addr; });
    if (it == fast_syms.begin()) return nullptr;
    --it;
    size_t idx = (size_t)(it - fast_syms.begin());
    if (it->length > 0 && addr >= it->slid_addr + it->length) {
        return nullptr;
    }
    return materializeFastSym(idx);
}

CSSymbolImpl *CSSymbolOwnerImpl::lookupSymbol(uint64_t addr) {
    if (!containsAddress(addr)) return nullptr;

    CSSymbolImpl *fast = lookupFastSymbol(addr);
    if (fast && !fast->is_unnamed) {
        return fast;
    }

    /* Stripped binary or unnamed LC_FUNCTION_STARTS entry: lazily try .dSYM / DWARF */
    {
        std::lock_guard<std::mutex> lk(dwarf_mu);
        CSSymbolImpl *dsym = queryDwarfSymbolLocked(this, addr);
        if (dsym) return dsym;
    }

    /* Fallback to LC_FUNCTION_STARTS unnamed symbol */
    return fast;
}

CSSourceInfoImpl *CSSymbolOwnerImpl::lookupSourceInfo(uint64_t addr) {
    if (!containsAddress(addr)) return nullptr;
    std::lock_guard<std::mutex> lk(dwarf_mu);
    return queryDwarfSourceInfoLocked(this, addr);
}

} /* namespace cs */

using namespace cs;

extern "C" {

/* ===== Lifecycle ===== */

CSTypeRef CSRetain(CSTypeRef ref) {
    CSObject *obj = get_object(ref);
    if (!obj) return kCSNull;
    obj->retain();
    return ref;
}

void CSRelease(CSTypeRef ref) {
    CSObject *obj = get_object(ref);
    if (!obj) return;
    obj->release();
}

bool CSIsNull(CSTypeRef ref) {
    return ref._opaque_1 == 0;
}

bool CSEqual(CSTypeRef a, CSTypeRef b) {
    if (a._opaque_1 == 0 && b._opaque_1 == 0) return true;
    return a._opaque_1 == b._opaque_1 && a._opaque_2 == b._opaque_2;
}

uint32_t CSGetRetainCount(CSTypeRef ref) {
    CSObject *obj = get_object(ref);
    if (!obj) return 0;
    return obj->refcount.load(std::memory_order_relaxed);
}

CFStringRef CSCopyDescription(CSTypeRef ref) {
    CSObject *obj = get_object(ref);
    if (!obj) return CFSTR("<CSNull>");
    switch (obj->kind) {
        case CSObjectKind::Symbolicator: {
            auto *s = static_cast<CSSymbolicatorImpl *>(obj);
            return CFStringCreateWithFormat(
                kCFAllocatorDefault, nullptr,
                CFSTR("<CSSymbolicator pid=%d owners=%zu>"),
                (int)s->pid, s->owners.size());
        }
        case CSObjectKind::SymbolOwner: {
            auto *o = static_cast<CSSymbolOwnerImpl *>(obj);
            return CFStringCreateWithFormat(
                kCFAllocatorDefault, nullptr,
                CFSTR("<CSSymbolOwner %s base=0x%llx>"),
                o->name.c_str(), (unsigned long long)o->base_address);
        }
        case CSObjectKind::Symbol: {
            auto *sym = static_cast<CSSymbolImpl *>(obj);
            return CFStringCreateWithFormat(
                kCFAllocatorDefault, nullptr,
                CFSTR("<CSSymbol %s [0x%llx, +0x%llx)>"),
                sym->demangled_name.empty() ? "<unnamed>" : sym->demangled_name.c_str(),
                (unsigned long long)sym->range.location,
                (unsigned long long)sym->range.length);
        }
        case CSObjectKind::SourceInfo: {
            auto *si = static_cast<CSSourceInfoImpl *>(obj);
            return CFStringCreateWithFormat(
                kCFAllocatorDefault, nullptr,
                CFSTR("<CSSourceInfo %s:%u>"),
                si->filename.c_str(), si->line);
        }
    }
    return CFSTR("<CSTypeRef>");
}

/* ===== Architecture Helpers ===== */

CSArchitecture CSArchitectureGetCurrent(void) {
    CSArchitecture a{};
#if defined(__aarch64__) || defined(__arm64__)
    a.cpu_type = CPU_TYPE_ARM64;
    a.cpu_subtype = CPU_SUBTYPE_ARM64_ALL;
#elif defined(__x86_64__)
    a.cpu_type = CPU_TYPE_X86_64;
    a.cpu_subtype = CPU_SUBTYPE_X86_64_ALL;
#endif
    return a;
}

bool CSArchitectureIs64Bit(CSArchitecture arch) {
    return (arch.cpu_type & CPU_ARCH_ABI64) != 0;
}

bool CSArchitectureIs32Bit(CSArchitecture arch) {
    return arch.cpu_type != 0 && (arch.cpu_type & CPU_ARCH_ABI64) == 0;
}

bool CSArchitectureIsArm64(CSArchitecture arch) {
    return arch.cpu_type == CPU_TYPE_ARM64;
}

bool CSArchitectureIsX86_64(CSArchitecture arch) {
    return arch.cpu_type == CPU_TYPE_X86_64;
}

bool CSArchitectureMatchesArchitecture(CSArchitecture a, CSArchitecture b) {
    if (a.cpu_type != b.cpu_type) return false;
    if (a.cpu_subtype == 0 || b.cpu_subtype == 0) return true;
    return (a.cpu_subtype & ~CPU_SUBTYPE_MASK) == (b.cpu_subtype & ~CPU_SUBTYPE_MASK);
}

const char *CSArchitectureGetFamilyName(CSArchitecture arch) {
    if (arch.cpu_type == CPU_TYPE_ARM64) return "arm64";
    if (arch.cpu_type == CPU_TYPE_X86_64) return "x86_64";
    if (arch.cpu_type == CPU_TYPE_I386) return "i386";
    if (arch.cpu_type == CPU_TYPE_ARM) return "arm";
    return "unknown";
}

/* ===== Demangling ===== */

const char *CSDemangleSymbolName(const char *mangled_name) {
    if (!mangled_name || !*mangled_name) return nullptr;
    std::string dem = demangleSymbolName(std::string(mangled_name));
    if (dem.empty()) return nullptr;
    return strdup(dem.c_str());
}

/* ===== Symbolicator Creation ===== */

CSSymbolicatorRef CSSymbolicatorCreateWithTaskFlagsAndNotification(
    task_t task, uint32_t flags, void (^notification)(uint32_t, ...)) {
    (void)notification;
    if (task == MACH_PORT_NULL) return kCSNull;

    auto *sym = new CSSymbolicatorImpl();
    sym->task = task;
    sym->flags = flags;
    pid_t pid = 0;
    if (pid_for_task(task, &pid) == KERN_SUCCESS) {
        sym->pid = pid;
    }
    if (!populateSymbolicatorFromTask(sym, task)) {
        sym->release();
        return kCSNull;
    }
    return make_ref(sym, nullptr);
}

CSSymbolicatorRef CSSymbolicatorCreateWithTask(task_t task) {
    return CSSymbolicatorCreateWithTaskFlagsAndNotification(task, 0, nullptr);
}

CSSymbolicatorRef CSSymbolicatorCreateWithPidFlagsAndNotification(
    pid_t pid, uint32_t flags, void (^notification)(uint32_t, ...)) {
    (void)notification;
    if (pid <= 0) return kCSNull;

    task_t task = MACH_PORT_NULL;
    bool owns_port = false;
    if (pid == getpid()) {
        task = mach_task_self();
    } else {
        kern_return_t kr = task_for_pid(mach_task_self(), pid, &task);
        if (kr != KERN_SUCCESS || task == MACH_PORT_NULL) {
            return kCSNull;
        }
        owns_port = true;
    }

    auto *sym = new CSSymbolicatorImpl();
    sym->pid = pid;
    sym->task = task;
    sym->owns_task_port = owns_port;
    sym->flags = flags;
    if (!populateSymbolicatorFromTask(sym, task)) {
        sym->release();
        return kCSNull;
    }
    return make_ref(sym, nullptr);
}

CSSymbolicatorRef CSSymbolicatorCreateWithPid(pid_t pid) {
    return CSSymbolicatorCreateWithPidFlagsAndNotification(pid, 0, nullptr);
}

CSSymbolicatorRef CSSymbolicatorCreateWithPathArchitectureFlagsAndNotification(
    const char *path, cpu_type_t arch, uint32_t flags,
    void (^notification)(uint32_t, ...)) {
    (void)notification;
    if (!path || !*path) return kCSNull;

    auto *sym = new CSSymbolicatorImpl();
    sym->flags = flags;

    auto *owner = new CSSymbolOwnerImpl();
    owner->symbolicator = sym;
    if (!parseMachOFileIntoOwner(owner, path, arch, false, 0)) {
        owner->release();
        sym->release();
        return kCSNull;
    }

    sym->arch = owner->arch;
    sym->owners.push_back(owner);
    return make_ref(sym, nullptr);
}

CSSymbolicatorRef CSSymbolicatorCreateWithPathAndArchitecture(
    const char *path, cpu_type_t arch) {
    return CSSymbolicatorCreateWithPathArchitectureFlagsAndNotification(path, arch, 0, nullptr);
}

CSSymbolicatorRef CSSymbolicatorCreateWithBinaryImageListCountPathAndFlags(
    const CSBinaryImageInformation *image_list, uint32_t count,
    const char *path, uint32_t flags) {
    if (!image_list || count == 0) return kCSNull;

    auto *sym = new CSSymbolicatorImpl();
    sym->flags = flags;

    for (uint32_t i = 0; i < count; ++i) {
        const auto &img = image_list[i];
        const char *img_path = img.path ? img.path : (i == 0 ? path : nullptr);

        auto *owner = new CSSymbolOwnerImpl();
        owner->symbolicator = sym;
        owner->base_address = img.base;
        owner->text_vmsize = img.extent;
        owner->arch = img.arch;
        owner->uuid = img.uuid;
        /* Check if non-zero UUID was provided */
        const auto *ub = reinterpret_cast<const uint8_t *>(&img.uuid);
        for (int b = 0; b < 16; ++b) {
            if (ub[b] != 0) { owner->has_uuid = true; break; }
        }
        if (img_path && *img_path) {
            owner->path = img_path;
            const char *slash = strrchr(img_path, '/');
            owner->name = slash ? (slash + 1) : img_path;
            parseMachOFileIntoOwner(owner, img_path, img.arch.cpu_type, true, img.base);
        }
        if (owner->segments.empty() && img.extent > 0) {
            owner->segments.push_back({img.base, img.extent, 5});
        }
        if (i == 0 && owner->arch.cpu_type != 0) {
            sym->arch = owner->arch;
        }
        sym->owners.push_back(owner);
    }

    if (sym->owners.empty()) {
        sym->release();
        return kCSNull;
    }
    return make_ref(sym, nullptr);
}

CSSymbolicatorRef CSSymbolicatorCreateWithBinaryImageListCountPidFlagsAndNotification(
    const CSBinaryImageInformation *image_list, uint32_t count,
    pid_t pid, uint32_t flags, void (^notification)(uint32_t, ...)) {
    (void)notification;
    CSSymbolicatorRef ref = CSSymbolicatorCreateWithBinaryImageListCountPathAndFlags(
        image_list, count, nullptr, flags);
    if (auto *sym = get_typed<CSSymbolicatorImpl>(ref, CSObjectKind::Symbolicator)) {
        sym->pid = pid;
    }
    return ref;
}

/* ===== Symbolicator Queries ===== */

unsigned long CSSymbolicatorForeachSymbolOwnerAtTime(
    CSSymbolicatorRef sym_ref, CSMachineTime time,
    int (^block)(CSSymbolOwnerRef owner)) {
    (void)time;
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    if (!sym || !block) return 0;
    unsigned long count = 0;
    for (CSSymbolOwnerImpl *o : sym->owners) {
        (void)block(make_ref(o, sym));
        count++;
    }
    return count;
}

uint32_t CSSymbolicatorGetSymbolOwnerCountAtTime(
    CSSymbolicatorRef sym_ref, CSMachineTime time) {
    (void)time;
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    if (!sym) return 0;
    return (uint32_t)sym->owners.size();
}

CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithAddressAtTime(
    CSSymbolicatorRef sym_ref, uint64_t addr, CSMachineTime time) {
    (void)time;
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    if (!sym) return kCSNull;
    for (CSSymbolOwnerImpl *o : sym->owners) {
        if (o->containsAddress(addr)) {
            return make_ref(o, sym);
        }
    }
    return kCSNull;
}

CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithNameAtTime(
    CSSymbolicatorRef sym_ref, const char *name, CSMachineTime time) {
    (void)time;
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    if (!sym || !name) return kCSNull;
    for (CSSymbolOwnerImpl *o : sym->owners) {
        if (o->name == name || o->path == name) {
            return make_ref(o, sym);
        }
    }
    return kCSNull;
}

CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithCFUUIDBytesAtTime(
    CSSymbolicatorRef sym_ref, const CFUUIDBytes *uuid, CSMachineTime time) {
    (void)time;
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    if (!sym || !uuid) return kCSNull;
    for (CSSymbolOwnerImpl *o : sym->owners) {
        if (o->has_uuid && memcmp(&o->uuid, uuid, 16) == 0) {
            return make_ref(o, sym);
        }
    }
    return kCSNull;
}

CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithUUIDAtTime(
    CSSymbolicatorRef sym_ref, CFUUIDRef uuid, CSMachineTime time) {
    if (!uuid) return kCSNull;
    CFUUIDBytes bytes = CFUUIDGetUUIDBytes(uuid);
    return CSSymbolicatorGetSymbolOwnerWithCFUUIDBytesAtTime(sym_ref, &bytes, time);
}

CSSymbolRef CSSymbolicatorGetSymbolWithAddressAtTime(
    CSSymbolicatorRef sym_ref, uint64_t addr, CSMachineTime time) {
    CSSymbolOwnerRef owner = CSSymbolicatorGetSymbolOwnerWithAddressAtTime(sym_ref, addr, time);
    if (CSIsNull(owner)) return kCSNull;
    return CSSymbolOwnerGetSymbolWithAddress(owner, addr);
}

CSSourceInfoRef CSSymbolicatorGetSourceInfoWithAddressAtTime(
    CSSymbolicatorRef sym_ref, uint64_t addr, CSMachineTime time) {
    CSSymbolOwnerRef owner = CSSymbolicatorGetSymbolOwnerWithAddressAtTime(sym_ref, addr, time);
    if (CSIsNull(owner)) return kCSNull;
    return CSSymbolOwnerGetSourceInfoWithAddress(owner, addr);
}

pid_t CSSymbolicatorGetPid(CSSymbolicatorRef sym_ref) {
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    return sym ? sym->pid : 0;
}

task_t CSSymbolicatorGetTask(CSSymbolicatorRef sym_ref) {
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    return sym ? sym->task : MACH_PORT_NULL;
}

CSArchitecture CSSymbolicatorGetArchitecture(CSSymbolicatorRef sym_ref) {
    auto *sym = get_typed<CSSymbolicatorImpl>(sym_ref, CSObjectKind::Symbolicator);
    return sym ? sym->arch : CSArchitecture{0, 0};
}

/* ===== SymbolOwner Queries ===== */

const char *CSSymbolOwnerGetName(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return (o && !o->name.empty()) ? o->name.c_str() : nullptr;
}

const char *CSSymbolOwnerGetPath(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return (o && !o->path.empty()) ? o->path.c_str() : nullptr;
}

const CFUUIDBytes *CSSymbolOwnerGetCFUUIDBytes(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return (o && o->has_uuid) ? &o->uuid : nullptr;
}

uint64_t CSSymbolOwnerGetBaseAddress(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return o ? o->base_address : 0;
}

CSArchitecture CSSymbolOwnerGetArchitecture(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return o ? o->arch : CSArchitecture{0, 0};
}

CSSymbolRef CSSymbolOwnerGetSymbolWithAddress(CSSymbolOwnerRef owner_ref, uint64_t addr) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    if (!o) return kCSNull;
    CSSymbolImpl *s = o->lookupSymbol(addr);
    return make_ref(s, o);
}

CSSourceInfoRef CSSymbolOwnerGetSourceInfoWithAddress(CSSymbolOwnerRef owner_ref, uint64_t addr) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    if (!o) return kCSNull;
    CSSourceInfoImpl *si = o->lookupSourceInfo(addr);
    return make_ref(si, o);
}

unsigned long CSSymbolOwnerForeachSymbol(
    CSSymbolOwnerRef owner_ref, int (^block)(CSSymbolRef sym)) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    if (!o || !block) return 0;
    unsigned long count = 0;
    for (size_t i = 0; i < o->fast_syms.size(); ++i) {
        CSSymbolImpl *s = o->materializeFastSym(i);
        if (s) {
            (void)block(make_ref(s, o));
            count++;
        }
    }
    return count;
}

uint32_t CSSymbolOwnerGetSymbolCount(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return o ? (uint32_t)o->fast_syms.size() : 0;
}

CSSymbolicatorRef CSSymbolOwnerGetSymbolicator(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return (o && o->symbolicator) ? make_ref(o->symbolicator, nullptr) : kCSNull;
}

const char *CSSymbolOwnerGetDsymPath(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    if (!o) return nullptr;
    std::lock_guard<std::mutex> lk(o->dwarf_mu);
    ensureDwarfInitializedLocked(o);
    return o->dsym_path.empty() ? nullptr : o->dsym_path.c_str();
}

bool CSSymbolOwnerIsMachO(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return o ? o->is_macho : false;
}

bool CSSymbolOwnerIsPIE(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return o ? o->is_pie : false;
}

bool CSSymbolOwnerIsDyldSharedCache(CSSymbolOwnerRef owner_ref) {
    auto *o = get_typed<CSSymbolOwnerImpl>(owner_ref, CSObjectKind::SymbolOwner);
    return o ? o->is_dsc : false;
}

/* ===== Symbol Queries ===== */

const char *CSSymbolGetName(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    if (!s || s->is_unnamed || s->demangled_name.empty()) return nullptr;
    return s->demangled_name.c_str();
}

const char *CSSymbolGetMangledName(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    if (!s || s->is_unnamed || s->mangled_name.empty()) return nullptr;
    return s->mangled_name.c_str();
}

CSRange CSSymbolGetRange(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    return s ? s->range : CSRange{0, 0};
}

bool CSSymbolIsFunction(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    return s ? s->is_function : false;
}

bool CSSymbolIsExternal(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    return s ? s->is_external : false;
}

bool CSSymbolIsUnnamed(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    return s ? s->is_unnamed : false;
}

bool CSSymbolIsFunctionStarts(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    return s ? s->is_function_starts : false;
}

bool CSSymbolIsDwarf(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    return s ? s->is_dwarf : false;
}

bool CSSymbolIsNList(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    return s ? s->is_nlist : false;
}

CSSymbolOwnerRef CSSymbolGetSymbolOwner(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    if (!s || !s->owner) return kCSNull;
    return make_ref(s->owner, s->owner->symbolicator);
}

CSSymbolicatorRef CSSymbolGetSymbolicator(CSSymbolRef sym_ref) {
    auto *s = get_typed<CSSymbolImpl>(sym_ref, CSObjectKind::Symbol);
    if (!s || !s->owner || !s->owner->symbolicator) return kCSNull;
    return make_ref(s->owner->symbolicator, nullptr);
}

/* ===== SourceInfo Queries ===== */

const char *CSSourceInfoGetPath(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    return (si && !si->path.empty()) ? si->path.c_str() : nullptr;
}

const char *CSSourceInfoGetFilename(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    return (si && !si->filename.empty()) ? si->filename.c_str() : nullptr;
}

uint32_t CSSourceInfoGetLineNumber(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    return si ? si->line : 0;
}

uint32_t CSSourceInfoGetColumn(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    return si ? si->column : 0;
}

CSRange CSSourceInfoGetRange(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    return si ? si->range : CSRange{0, 0};
}

CSSymbolRef CSSourceInfoGetSymbol(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    if (!si || !si->symbol) return kCSNull;
    return make_ref(si->symbol, si->owner);
}

CSSymbolOwnerRef CSSourceInfoGetSymbolOwner(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    if (!si || !si->owner) return kCSNull;
    return make_ref(si->owner, si->owner->symbolicator);
}

CSSymbolicatorRef CSSourceInfoGetSymbolicator(CSSourceInfoRef info_ref) {
    auto *si = get_typed<CSSourceInfoImpl>(info_ref, CSObjectKind::SourceInfo);
    if (!si || !si->owner || !si->owner->symbolicator) return kCSNull;
    return make_ref(si->owner->symbolicator, nullptr);
}

} /* extern "C" */
