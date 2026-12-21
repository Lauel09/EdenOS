/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CS_INTERNAL_H_
#define _CS_INTERNAL_H_

#include "../CoreSymbolication.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace cs {

static constexpr uint32_t kCSObjectMagic = 0x43534F42u; /* 'CSOB' */

enum class CSObjectKind : uint32_t {
    Symbolicator = 1,
    SymbolOwner  = 2,
    Symbol       = 3,
    SourceInfo   = 4,
};

struct CSObject {
    uint32_t magic = kCSObjectMagic;
    CSObjectKind kind;
    std::atomic<uint32_t> refcount{1};

    explicit CSObject(CSObjectKind k) : kind(k) {}
    virtual ~CSObject() { magic = 0; }

    void retain() {
        refcount.fetch_add(1, std::memory_order_relaxed);
    }
    void release() {
        if (refcount.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            delete this;
        }
    }
};

struct CSSymbolicatorImpl;
struct CSSymbolOwnerImpl;
struct CSSymbolImpl;
struct CSSourceInfoImpl;

/* Opaque LLVM DWARF symbolizer wrapper (defined in llvm_dwarf_backend.cpp) */
struct LLVMDwarfContext;
void destroyLLVMDwarfContext(LLVMDwarfContext *ctx);

struct SegmentRange {
    uint64_t vmaddr_slid;
    uint64_t vmsize;
    uint32_t initprot;
};

struct FastSymEntry {
    uint64_t slid_addr;
    uint64_t length;
    const char *raw_name;      /* points into mmap'd string table or owned_names */
    bool is_function;
    bool is_external;
    bool is_unnamed;
    bool is_function_starts;
};

struct CSSymbolImpl : public CSObject {
    CSSymbolOwnerImpl *owner = nullptr; /* non-owning; owner owns this object */
    std::string mangled_name;
    std::string demangled_name;
    CSRange range{0, 0};
    bool is_function = false;
    bool is_external = false;
    bool is_unnamed = false;
    bool is_function_starts = false;
    bool is_dwarf = false;
    bool is_nlist = false;

    CSSymbolImpl() : CSObject(CSObjectKind::Symbol) {}
};

struct CSSourceInfoImpl : public CSObject {
    CSSymbolOwnerImpl *owner = nullptr;  /* non-owning */
    CSSymbolImpl *symbol = nullptr;      /* non-owning */
    std::string path;
    std::string filename;
    uint32_t line = 0;
    uint32_t column = 0;
    CSRange range{0, 0};

    CSSourceInfoImpl() : CSObject(CSObjectKind::SourceInfo) {}
};

struct MappedFile {
    void *base = nullptr;
    size_t size = 0;
    int fd = -1;

    MappedFile() = default;
    ~MappedFile();
    MappedFile(const MappedFile &) = delete;
    MappedFile &operator=(const MappedFile &) = delete;

    bool mapPath(const char *path);
};

struct CSSymbolOwnerImpl : public CSObject {
    CSSymbolicatorImpl *symbolicator = nullptr; /* non-owning */
    std::string path;
    std::string name;
    uint64_t base_address = 0;
    uint64_t text_vmaddr = 0;
    uint64_t text_vmsize = 0;
    int64_t slide = 0;
    CSArchitecture arch{0, 0};
    CFUUIDBytes uuid{};
    bool has_uuid = false;
    bool is_macho = true;
    bool is_pie = false;
    bool is_dsc = false;
    bool has_embedded_dwarf = false;
    bool has_nlist_functions = false;

    std::vector<SegmentRange> segments;

    /* Fast path: mmap kept alive for zero-copy string table pointers */
    MappedFile mapped_file;
    std::vector<std::string> owned_strings; /* for DSC local symbols if needed */
    std::vector<FastSymEntry> fast_syms;
    std::unique_ptr<std::atomic<CSSymbolImpl *>[]> fast_sym_objs;

    /* Slow path: lazy dSYM + LLVM DWARF */
    std::mutex dwarf_mu;
    bool dsym_searched = false;
    std::string dsym_path;
    std::unique_ptr<LLVMDwarfContext, void (*)(LLVMDwarfContext *)> dwarf_ctx{nullptr, destroyLLVMDwarfContext};
    std::unordered_map<uint64_t, CSSymbolImpl *> dwarf_sym_cache;
    std::unordered_map<uint64_t, CSSourceInfoImpl *> source_info_cache;

    CSSymbolOwnerImpl();
    ~CSSymbolOwnerImpl() override;

    bool containsAddress(uint64_t addr) const;
    CSSymbolImpl *materializeFastSym(size_t idx);
    CSSymbolImpl *lookupFastSymbol(uint64_t addr);
    CSSymbolImpl *lookupSymbol(uint64_t addr);
    CSSourceInfoImpl *lookupSourceInfo(uint64_t addr);
};

struct CSSymbolicatorImpl : public CSObject {
    pid_t pid = 0;
    task_t task = MACH_PORT_NULL;
    bool owns_task_port = false;
    CSArchitecture arch{0, 0};
    uint32_t flags = 0;
    std::vector<CSSymbolOwnerImpl *> owners; /* retained (refcount >= 1) */

    CSSymbolicatorImpl() : CSObject(CSObjectKind::Symbolicator) {}
    ~CSSymbolicatorImpl() override;
};

/* Helpers for CSTypeRef <-> CSObject* */
static inline CSTypeRef make_ref(CSObject *obj, void *ctx = nullptr) {
    if (!obj) return kCSNull;
    CSTypeRef ref;
    ref._opaque_1 = reinterpret_cast<uintptr_t>(obj);
    ref._opaque_2 = reinterpret_cast<uintptr_t>(ctx);
    return ref;
}

static inline CSObject *get_object(CSTypeRef ref) {
    if (ref._opaque_1 == 0) return nullptr;
    auto *obj = reinterpret_cast<CSObject *>(ref._opaque_1);
    if (obj->magic != kCSObjectMagic) return nullptr;
    return obj;
}

template <typename T>
static inline T *get_typed(CSTypeRef ref, CSObjectKind kind) {
    CSObject *obj = get_object(ref);
    if (!obj || obj->kind != kind) return nullptr;
    return static_cast<T *>(obj);
}

/* Demangling (implemented in llvm_dwarf_backend.cpp) */
std::string demangleSymbolName(const std::string &raw_name);

/* Fast path Mach-O & task image parsing (implemented in macho_fastpath.cpp) */
bool parseMachOFileIntoOwner(CSSymbolOwnerImpl *owner, const char *path,
                             cpu_type_t req_arch, bool has_fixed_load_addr,
                             uint64_t load_addr);
bool extractMachOUUIDFromFile(const char *path, cpu_type_t req_arch,
                              CFUUIDBytes *out_uuid);
bool populateSymbolicatorFromTask(CSSymbolicatorImpl *sym, task_t task);

/* Slow path LLVM DWARF + .dSYM lookup (implemented in llvm_dwarf_backend.cpp) */
void ensureDwarfInitializedLocked(CSSymbolOwnerImpl *owner);
CSSymbolImpl *queryDwarfSymbolLocked(CSSymbolOwnerImpl *owner, uint64_t slid_addr);
CSSourceInfoImpl *queryDwarfSourceInfoLocked(CSSymbolOwnerImpl *owner, uint64_t slid_addr);
void destroyLLVMDwarfContext(LLVMDwarfContext *ctx);

} /* namespace cs */

#endif /* _CS_INTERNAL_H_ */
