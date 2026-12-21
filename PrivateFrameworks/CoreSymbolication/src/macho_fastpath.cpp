/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Compact, zero-allocation Mach-O mmap fast path for CoreSymbolication:
 *   - Thin 64-bit & Fat/Universal Mach-O slice selection
 *   - LC_UUID, LC_SEGMENT_64, LC_SYMTAB, LC_DYSYMTAB, LC_FUNCTION_STARTS (ULEB128)
 *   - dyld_shared_cache local symbols lookup (when present)
 *   - Live task & XNU corpse task image enumeration via TASK_DYLD_INFO + mach_vm_read_overwrite
 */

#include "cs_internal.h"

#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <libgen.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/task_info.h>
#include <mach-o/dyld_images.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace cs {

static inline uint32_t swap32(uint32_t v) {
    return __builtin_bswap32(v);
}

static inline uint64_t swap64(uint64_t v) {
    return __builtin_bswap64(v);
}

static inline std::string basenameOf(const std::string &path) {
    size_t pos = path.find_last_of('/');
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

static inline CSArchitecture currentArch() {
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

MappedFile::~MappedFile() {
    if (base && base != MAP_FAILED) {
        munmap(base, size);
    }
    if (fd >= 0) {
        close(fd);
    }
}

bool MappedFile::mapPath(const char *path) {
    if (!path || !*path) return false;
    int f = open(path, O_RDONLY);
    if (f < 0) return false;
    struct stat st{};
    if (fstat(f, &st) != 0 || st.st_size < (off_t)sizeof(struct mach_header_64)) {
        close(f);
        return false;
    }
    void *p = mmap(nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, f, 0);
    if (p == MAP_FAILED) {
        close(f);
        return false;
    }
    fd = f;
    base = p;
    size = (size_t)st.st_size;
    return true;
}

/* Locate thin Mach-O slice inside a thin or fat buffer */
static bool findMachOSlice(const uint8_t *buf, size_t len, cpu_type_t req_arch,
                           const uint8_t **out_slice, size_t *out_len) {
    if (len < sizeof(uint32_t)) return false;
    uint32_t magic;
    memcpy(&magic, buf, sizeof(magic));

    if (magic == MH_MAGIC_64) {
        if (len < sizeof(struct mach_header_64)) return false;
        const auto *mh = reinterpret_cast<const struct mach_header_64 *>(buf);
        if (req_arch != CPU_TYPE_ANY && req_arch != 0 && mh->cputype != req_arch) {
            return false;
        }
        *out_slice = buf;
        *out_len = len;
        return true;
    }

    if (magic == FAT_MAGIC || magic == FAT_CIGAM) {
        if (len < sizeof(struct fat_header)) return false;
        const auto *fh = reinterpret_cast<const struct fat_header *>(buf);
        bool swap = (magic == FAT_CIGAM);
        uint32_t nfat = swap ? swap32(fh->nfat_arch) : fh->nfat_arch;
        if (nfat > 64) return false;
        if (sizeof(struct fat_header) + (size_t)nfat * sizeof(struct fat_arch) > len) return false;
        const auto *archs = reinterpret_cast<const struct fat_arch *>(buf + sizeof(struct fat_header));

        cpu_type_t target = (req_arch == CPU_TYPE_ANY || req_arch == 0) ? currentArch().cpu_type : req_arch;
        int fallback_idx = -1;
        for (uint32_t i = 0; i < nfat; ++i) {
            cpu_type_t ct = (cpu_type_t)(swap ? swap32((uint32_t)archs[i].cputype) : (uint32_t)archs[i].cputype);
            uint32_t off = swap ? swap32(archs[i].offset) : archs[i].offset;
            uint32_t sz = swap ? swap32(archs[i].size) : archs[i].size;
            if ((uint64_t)off + (uint64_t)sz > len) continue;
            if (ct == target) {
                *out_slice = buf + off;
                *out_len = sz;
                return true;
            }
            if ((ct & CPU_ARCH_ABI64) && fallback_idx < 0) fallback_idx = (int)i;
        }
        if ((req_arch == CPU_TYPE_ANY || req_arch == 0) && fallback_idx >= 0) {
            uint32_t off = swap ? swap32(archs[fallback_idx].offset) : archs[fallback_idx].offset;
            uint32_t sz = swap ? swap32(archs[fallback_idx].size) : archs[fallback_idx].size;
            *out_slice = buf + off;
            *out_len = sz;
            return true;
        }
        return false;
    }

    if (magic == FAT_MAGIC_64 || magic == FAT_CIGAM_64) {
        if (len < sizeof(struct fat_header)) return false;
        const auto *fh = reinterpret_cast<const struct fat_header *>(buf);
        bool swap = (magic == FAT_CIGAM_64);
        uint32_t nfat = swap ? swap32(fh->nfat_arch) : fh->nfat_arch;
        if (nfat > 64) return false;
        if (sizeof(struct fat_header) + (size_t)nfat * sizeof(struct fat_arch_64) > len) return false;
        const auto *archs = reinterpret_cast<const struct fat_arch_64 *>(buf + sizeof(struct fat_header));

        cpu_type_t target = (req_arch == CPU_TYPE_ANY || req_arch == 0) ? currentArch().cpu_type : req_arch;
        for (uint32_t i = 0; i < nfat; ++i) {
            cpu_type_t ct = (cpu_type_t)(swap ? swap32((uint32_t)archs[i].cputype) : (uint32_t)archs[i].cputype);
            uint64_t off = swap ? swap64(archs[i].offset) : archs[i].offset;
            uint64_t sz = swap ? swap64(archs[i].size) : archs[i].size;
            if (off + sz > len) continue;
            if (ct == target) {
                *out_slice = buf + off;
                *out_len = (size_t)sz;
                return true;
            }
        }
        return false;
    }

    return false;
}

bool extractMachOUUIDFromFile(const char *path, cpu_type_t req_arch, CFUUIDBytes *out_uuid) {
    if (!path || !out_uuid) return false;
    MappedFile mf;
    if (!mf.mapPath(path)) return false;

    const uint8_t *slice = nullptr;
    size_t slen = 0;
    if (!findMachOSlice(static_cast<const uint8_t *>(mf.base), mf.size, req_arch, &slice, &slen)) {
        return false;
    }
    if (slen < sizeof(struct mach_header_64)) return false;
    const auto *mh = reinterpret_cast<const struct mach_header_64 *>(slice);
    if (mh->magic != MH_MAGIC_64) return false;

    size_t off = sizeof(struct mach_header_64);
    for (uint32_t i = 0; i < mh->ncmds; ++i) {
        if (off + sizeof(struct load_command) > slen) break;
        const auto *lc = reinterpret_cast<const struct load_command *>(slice + off);
        if (lc->cmdsize < sizeof(struct load_command) || off + lc->cmdsize > slen) break;
        if (lc->cmd == LC_UUID && lc->cmdsize >= sizeof(struct uuid_command)) {
            const auto *uc = reinterpret_cast<const struct uuid_command *>(lc);
            memcpy(out_uuid, uc->uuid, 16);
            return true;
        }
        off += lc->cmdsize;
    }
    return false;
}

static bool decodeULEB128(const uint8_t **ptr, const uint8_t *end, uint64_t *out) {
    uint64_t result = 0;
    unsigned shift = 0;
    while (*ptr < end) {
        uint8_t byte = **ptr;
        (*ptr)++;
        result |= (uint64_t)(byte & 0x7Fu) << shift;
        if ((byte & 0x80u) == 0) {
            *out = result;
            return true;
        }
        shift += 7;
        if (shift >= 64) return false;
    }
    return false;
}

/* Minimal dyld_shared_cache local symbols header structures (Apple dyld ABI) */
struct dsc_header_prefix {
    char magic[16];
    uint32_t mappingOffset;
    uint32_t mappingCount;
    uint32_t imagesOffsetOld;
    uint32_t imagesCountOld;
    uint64_t dyldBaseAddress;
    uint64_t codeSignatureOffset;
    uint64_t codeSignatureSize;
    uint64_t slideInfoOffsetUnused;
    uint64_t slideInfoSizeUnused;
    uint64_t localSymbolsOffset;
    uint64_t localSymbolsSize;
};

struct dsc_local_symbols_info {
    uint32_t nlistOffset;
    uint32_t nlistCount;
    uint32_t stringsOffset;
    uint32_t stringsSize;
    uint32_t entriesOffset;
    uint32_t entriesCount;
};

struct dsc_local_symbols_entry {
    uint32_t dylibOffset;
    uint32_t nlistStartIndex;
    uint32_t nlistCount;
};

static void tryLoadSharedCacheLocalSymbols(CSSymbolOwnerImpl *owner,
                                           uint64_t text_end_slid,
                                           const std::vector<uint64_t> &func_starts) {
    const char *candidates[] = {
#if defined(__aarch64__) || defined(__arm64__)
        "/System/Library/dyld/dyld_shared_cache_arm64e",
        "/System/Library/dyld/dyld_shared_cache_arm64",
#else
        "/System/Library/dyld/dyld_shared_cache_x86_64h",
        "/System/Library/dyld/dyld_shared_cache_x86_64",
#endif
    };
    for (const char *dsc_path : candidates) {
        MappedFile dsc;
        if (!dsc.mapPath(dsc_path)) continue;
        if (dsc.size < sizeof(dsc_header_prefix)) continue;
        const auto *hdr = reinterpret_cast<const dsc_header_prefix *>(dsc.base);
        if (memcmp(hdr->magic, "dyld_v1 ", 8) != 0) continue;
        if (hdr->localSymbolsOffset == 0 ||
            hdr->localSymbolsOffset + sizeof(dsc_local_symbols_info) > dsc.size) {
            continue;
        }
        const uint8_t *ls_base = static_cast<const uint8_t *>(dsc.base) + hdr->localSymbolsOffset;
        size_t ls_avail = dsc.size - (size_t)hdr->localSymbolsOffset;
        const auto *ls = reinterpret_cast<const dsc_local_symbols_info *>(ls_base);
        if ((uint64_t)ls->nlistOffset + (uint64_t)ls->nlistCount * sizeof(struct nlist_64) > ls_avail) continue;
        if ((uint64_t)ls->stringsOffset + (uint64_t)ls->stringsSize > ls_avail) continue;
        if ((uint64_t)ls->entriesOffset + (uint64_t)ls->entriesCount * sizeof(dsc_local_symbols_entry) > ls_avail) continue;

        const auto *nlists = reinterpret_cast<const struct nlist_64 *>(ls_base + ls->nlistOffset);
        const char *strtab = reinterpret_cast<const char *>(ls_base + ls->stringsOffset);
        const auto *entries = reinterpret_cast<const dsc_local_symbols_entry *>(ls_base + ls->entriesOffset);

        uint64_t unslid_base = owner->text_vmaddr;
        uint64_t unslid_end = owner->text_vmaddr + owner->text_vmsize;

        for (uint32_t e = 0; e < ls->entriesCount; ++e) {
            uint32_t start = entries[e].nlistStartIndex;
            uint32_t count = entries[e].nlistCount;
            if ((uint64_t)start + count > ls->nlistCount || count == 0) continue;
            /* Check if first defined symbol falls inside this owner's __TEXT */
            bool match = false;
            for (uint32_t k = 0; k < count && k < 8; ++k) {
                const auto &nl = nlists[start + k];
                if ((nl.n_type & N_STAB) == 0 && (nl.n_type & N_TYPE) == N_SECT) {
                    if (nl.n_value >= unslid_base && nl.n_value < unslid_end) {
                        match = true;
                    }
                    break;
                }
            }
            if (!match) continue;

            for (uint32_t k = 0; k < count; ++k) {
                const auto &nl = nlists[start + k];
                if ((nl.n_type & N_STAB) != 0) continue;
                if ((nl.n_type & N_TYPE) != N_SECT) continue;
                if (nl.n_value < unslid_base || nl.n_value >= unslid_end) continue;
                if (nl.n_un.n_strx >= ls->stringsSize) continue;
                const char *sname = strtab + nl.n_un.n_strx;
                if (!sname || !*sname) continue;

                owner->owned_strings.emplace_back(sname);
                FastSymEntry fe{};
                fe.slid_addr = (uint64_t)((int64_t)nl.n_value + owner->slide);
                fe.length = 0;
                fe.raw_name = owner->owned_strings.back().c_str();
                fe.is_function = true;
                fe.is_external = (nl.n_type & N_EXT) != 0;
                fe.is_unnamed = false;
                fe.is_function_starts = false;
                owner->fast_syms.push_back(fe);
                owner->has_nlist_functions = true;
            }
            (void)text_end_slid;
            (void)func_starts;
            break;
        }
        if (owner->has_nlist_functions) break;
    }
}

bool parseMachOFileIntoOwner(CSSymbolOwnerImpl *owner, const char *path,
                             cpu_type_t req_arch, bool has_fixed_load_addr,
                             uint64_t load_addr) {
    if (!owner || !path || !*path) return false;
    if (!owner->mapped_file.mapPath(path)) return false;

    const uint8_t *slice = nullptr;
    size_t slen = 0;
    if (!findMachOSlice(static_cast<const uint8_t *>(owner->mapped_file.base),
                        owner->mapped_file.size, req_arch, &slice, &slen)) {
        return false;
    }
    if (slen < sizeof(struct mach_header_64)) return false;
    const auto *mh = reinterpret_cast<const struct mach_header_64 *>(slice);
    if (mh->magic != MH_MAGIC_64) return false;

    owner->path = path;
    owner->name = basenameOf(owner->path);
    owner->arch.cpu_type = mh->cputype;
    owner->arch.cpu_subtype = mh->cpusubtype;
    owner->is_macho = true;
    owner->is_pie = (mh->flags & MH_PIE) != 0;

    struct symtab_command symtab{};
    bool has_symtab = false;
    struct linkedit_data_command funcstarts{};
    bool has_funcstarts = false;

    /* Track executable sections (1-based section index) */
    std::vector<bool> exec_sections;
    exec_sections.push_back(false); /* 1-based */

    struct RawSeg {
        uint64_t vmaddr;
        uint64_t vmsize;
        uint32_t initprot;
    };
    std::vector<RawSeg> raw_segs;

    size_t off = sizeof(struct mach_header_64);
    for (uint32_t i = 0; i < mh->ncmds; ++i) {
        if (off + sizeof(struct load_command) > slen) break;
        const auto *lc = reinterpret_cast<const struct load_command *>(slice + off);
        if (lc->cmdsize < sizeof(struct load_command) || off + lc->cmdsize > slen) break;

        if (lc->cmd == LC_UUID && lc->cmdsize >= sizeof(struct uuid_command)) {
            const auto *uc = reinterpret_cast<const struct uuid_command *>(lc);
            memcpy(&owner->uuid, uc->uuid, 16);
            owner->has_uuid = true;
        } else if (lc->cmd == LC_SEGMENT_64 && lc->cmdsize >= sizeof(struct segment_command_64)) {
            const auto *seg = reinterpret_cast<const struct segment_command_64 *>(lc);
            if (strncmp(seg->segname, "__TEXT", 16) == 0) {
                owner->text_vmaddr = seg->vmaddr;
                owner->text_vmsize = seg->vmsize;
            } else if (strncmp(seg->segname, "__DWARF", 16) == 0) {
                owner->has_embedded_dwarf = true;
            }
            if (strncmp(seg->segname, "__PAGEZERO", 16) != 0 && seg->vmsize > 0) {
                raw_segs.push_back({seg->vmaddr, seg->vmsize, (uint32_t)seg->initprot});
            }
            if (sizeof(struct segment_command_64) +
                (size_t)seg->nsects * sizeof(struct section_64) <= lc->cmdsize) {
                const auto *sects = reinterpret_cast<const struct section_64 *>(
                    reinterpret_cast<const uint8_t *>(seg) + sizeof(struct segment_command_64));
                for (uint32_t s = 0; s < seg->nsects; ++s) {
                    bool is_exec = (sects[s].flags & S_ATTR_PURE_INSTRUCTIONS) != 0 ||
                                   (sects[s].flags & S_ATTR_SOME_INSTRUCTIONS) != 0 ||
                                   (strncmp(sects[s].segname, "__TEXT", 16) == 0 &&
                                    strncmp(sects[s].sectname, "__text", 16) == 0);
                    exec_sections.push_back(is_exec);
                }
            }
        } else if (lc->cmd == LC_SYMTAB && lc->cmdsize >= sizeof(struct symtab_command)) {
            memcpy(&symtab, lc, sizeof(symtab));
            has_symtab = true;
        } else if (lc->cmd == LC_FUNCTION_STARTS && lc->cmdsize >= sizeof(struct linkedit_data_command)) {
            memcpy(&funcstarts, lc, sizeof(funcstarts));
            has_funcstarts = true;
        }
        off += lc->cmdsize;
    }

    if (has_fixed_load_addr) {
        owner->base_address = load_addr;
        owner->slide = (int64_t)(load_addr - owner->text_vmaddr);
    } else {
        owner->base_address = owner->text_vmaddr;
        owner->slide = 0;
    }

    owner->segments.clear();
    owner->segments.reserve(raw_segs.size());
    for (const auto &rs : raw_segs) {
        owner->segments.push_back({
            (uint64_t)((int64_t)rs.vmaddr + owner->slide),
            rs.vmsize,
            rs.initprot
        });
    }

    uint64_t text_start_slid = owner->base_address;
    uint64_t text_end_slid = owner->base_address + owner->text_vmsize;

    /* 1. Decode LC_FUNCTION_STARTS (ULEB128 delta-encoded offsets from __TEXT vmaddr) */
    std::vector<uint64_t> func_starts;
    if (has_funcstarts && funcstarts.datasize > 0 &&
        (uint64_t)funcstarts.dataoff + funcstarts.datasize <= slen) {
        const uint8_t *p = slice + funcstarts.dataoff;
        const uint8_t *end = p + funcstarts.datasize;
        uint64_t cur = owner->text_vmaddr;
        while (p < end) {
            uint64_t delta = 0;
            if (!decodeULEB128(&p, end, &delta) || delta == 0) break;
            cur += delta;
            func_starts.push_back((uint64_t)((int64_t)cur + owner->slide));
        }
        std::sort(func_starts.begin(), func_starts.end());
        func_starts.erase(std::unique(func_starts.begin(), func_starts.end()), func_starts.end());
    }

    /* 2. Parse LC_SYMTAB */
    owner->fast_syms.clear();
    if (has_symtab && symtab.nsyms > 0 &&
        (uint64_t)symtab.symoff + (uint64_t)symtab.nsyms * sizeof(struct nlist_64) <= slen &&
        (uint64_t)symtab.stroff + symtab.strsize <= slen) {
        const auto *syms = reinterpret_cast<const struct nlist_64 *>(slice + symtab.symoff);
        const char *strtab = reinterpret_cast<const char *>(slice + symtab.stroff);

        owner->fast_syms.reserve(symtab.nsyms / 2 + 16);
        for (uint32_t i = 0; i < symtab.nsyms; ++i) {
            const struct nlist_64 &nl = syms[i];
            if ((nl.n_type & N_STAB) != 0) continue;
            if ((nl.n_type & N_TYPE) != N_SECT) continue;
            if (nl.n_sect == NO_SECT) continue;
            if (nl.n_un.n_strx == 0 || nl.n_un.n_strx >= symtab.strsize) continue;

            const char *sname = strtab + nl.n_un.n_strx;
            if (!sname || !*sname) continue;
            /* Skip Mach-O linker temporary labels like ltmp0 / L... if non-external */
            if (!(nl.n_type & N_EXT) && (strncmp(sname, "ltmp", 4) == 0 || strncmp(sname, "L_", 2) == 0)) {
                continue;
            }

            uint64_t slid = (uint64_t)((int64_t)nl.n_value + owner->slide);
            bool is_mh_hdr = (strncmp(sname, "__mh_", 5) == 0);
            bool is_func = !is_mh_hdr && ((nl.n_sect < exec_sections.size()) ? exec_sections[nl.n_sect] : false);
            if (!is_func && !is_mh_hdr && slid > text_start_slid && slid < text_end_slid) {
                is_func = true;
            }

            FastSymEntry fe{};
            fe.slid_addr = slid;
            fe.length = 0;
            fe.raw_name = sname;
            fe.is_function = is_func;
            fe.is_external = (nl.n_type & N_EXT) != 0;
            fe.is_unnamed = false;
            fe.is_function_starts = false;
            owner->fast_syms.push_back(fe);
            if (is_func) owner->has_nlist_functions = true;
        }
    }

    /* 3. If DSC image with no nlist functions, consult dyld_shared_cache local symbols */
    if (!owner->has_nlist_functions && owner->is_dsc) {
        tryLoadSharedCacheLocalSymbols(owner, text_end_slid, func_starts);
    }

    /* 4. Merge LC_FUNCTION_STARTS so stripped / partially-stripped binaries always resolve exact function ranges.
     *    Step 5 deduplication prefers named nlist symbols over unnamed function_starts on identical addresses. */
    if (!func_starts.empty()) {
        for (size_t i = 0; i < func_starts.size(); ++i) {
            uint64_t start = func_starts[i];
            uint64_t next = (i + 1 < func_starts.size()) ? func_starts[i + 1] : text_end_slid;
            FastSymEntry fe{};
            fe.slid_addr = start;
            fe.length = (next > start) ? (next - start) : 0;
            fe.raw_name = nullptr;
            fe.is_function = true;
            fe.is_external = false;
            fe.is_unnamed = true;
            fe.is_function_starts = true;
            owner->fast_syms.push_back(fe);
        }
    }

    /* 5. Sort by slid_addr (prefer external & named over unnamed on ties) */
    std::sort(owner->fast_syms.begin(), owner->fast_syms.end(),
              [](const FastSymEntry &a, const FastSymEntry &b) {
                  if (a.slid_addr != b.slid_addr) return a.slid_addr < b.slid_addr;
                  if (a.is_unnamed != b.is_unnamed) return !a.is_unnamed;
                  return a.is_external && !b.is_external;
              });

    /* Deduplicate identical addresses */
    owner->fast_syms.erase(
        std::unique(owner->fast_syms.begin(), owner->fast_syms.end(),
                    [](const FastSymEntry &a, const FastSymEntry &b) {
                        return a.slid_addr == b.slid_addr;
                    }),
        owner->fast_syms.end());

    /* 6. Compute symbol lengths using LC_FUNCTION_STARTS or next symbol boundary */
    for (size_t i = 0; i < owner->fast_syms.size(); ++i) {
        auto &fe = owner->fast_syms[i];
        if (fe.length > 0) continue;
        uint64_t bound = 0;
        if (fe.is_function && !func_starts.empty()) {
            auto it = std::upper_bound(func_starts.begin(), func_starts.end(), fe.slid_addr);
            if (it != func_starts.end()) bound = *it;
        }
        if (i + 1 < owner->fast_syms.size()) {
            uint64_t next_sym = owner->fast_syms[i + 1].slid_addr;
            if (next_sym > fe.slid_addr && (bound == 0 || next_sym < bound)) {
                bound = next_sym;
            }
        }
        if (bound == 0 && fe.slid_addr >= text_start_slid && fe.slid_addr < text_end_slid) {
            bound = text_end_slid;
        }
        if (bound > fe.slid_addr) {
            fe.length = bound - fe.slid_addr;
        }
    }

    /* Allocate atomic cache array for lock-free fast-path materialization */
    if (!owner->fast_syms.empty()) {
        owner->fast_sym_objs = std::make_unique<std::atomic<CSSymbolImpl *>[]>(owner->fast_syms.size());
        for (size_t i = 0; i < owner->fast_syms.size(); ++i) {
            owner->fast_sym_objs[i].store(nullptr, std::memory_order_relaxed);
        }
    }

    return true;
}

/* Safe remote/local VM read helper (works on live tasks AND XNU corpse tasks) */
static bool readTaskMemory(task_t task, uint64_t addr, void *dst, size_t len) {
    if (addr == 0 || len == 0) return false;
    mach_vm_size_t out_size = 0;
    kern_return_t kr = mach_vm_read_overwrite(
        task, (mach_vm_address_t)addr, (mach_vm_size_t)len,
        (mach_vm_address_t)(uintptr_t)dst, &out_size);
    return (kr == KERN_SUCCESS && out_size == len);
}

static bool readTaskCString(task_t task, uint64_t addr, std::string &out, size_t max_len = 1024) {
    out.clear();
    if (addr == 0) return false;
    char buf[256];
    size_t total = 0;
    while (total < max_len) {
        size_t chunk = std::min(sizeof(buf), max_len - total);
        mach_vm_size_t got = 0;
        kern_return_t kr = mach_vm_read_overwrite(
            task, (mach_vm_address_t)(addr + total), (mach_vm_size_t)chunk,
            (mach_vm_address_t)(uintptr_t)buf, &got);
        if (kr != KERN_SUCCESS || got == 0) {
            /* Fallback: read smaller chunks near page boundary */
            if (chunk > 16) {
                kr = mach_vm_read_overwrite(
                    task, (mach_vm_address_t)(addr + total), 16,
                    (mach_vm_address_t)(uintptr_t)buf, &got);
            }
            if (kr != KERN_SUCCESS || got == 0) break;
        }
        for (size_t i = 0; i < (size_t)got; ++i) {
            if (buf[i] == '\0') {
                out.append(buf, i);
                return true;
            }
        }
        out.append(buf, (size_t)got);
        total += (size_t)got;
    }
    return !out.empty();
}

static void parseInMemoryMachOHeader(task_t task, uint64_t load_addr, CSSymbolOwnerImpl *owner) {
    struct mach_header_64 mh{};
    if (!readTaskMemory(task, load_addr, &mh, sizeof(mh))) return;
    if (mh.magic != MH_MAGIC_64) return;

    owner->arch.cpu_type = mh.cputype;
    owner->arch.cpu_subtype = mh.cpusubtype;
    owner->is_macho = true;
    owner->is_pie = (mh.flags & MH_PIE) != 0;
    owner->is_dsc = (mh.flags & 0x80000000u) != 0; /* MH_DYLIB_IN_CACHE */
    owner->base_address = load_addr;

    if (mh.sizeofcmds == 0 || mh.sizeofcmds > 1024 * 1024) return;
    std::vector<uint8_t> cmds(mh.sizeofcmds);
    if (!readTaskMemory(task, load_addr + sizeof(mh), cmds.data(), cmds.size())) return;

    struct RawSeg { uint64_t vmaddr; uint64_t vmsize; uint32_t initprot; };
    std::vector<RawSeg> raw_segs;

    size_t off = 0;
    for (uint32_t i = 0; i < mh.ncmds; ++i) {
        if (off + sizeof(struct load_command) > cmds.size()) break;
        const auto *lc = reinterpret_cast<const struct load_command *>(cmds.data() + off);
        if (lc->cmdsize < sizeof(struct load_command) || off + lc->cmdsize > cmds.size()) break;

        if (lc->cmd == LC_UUID && lc->cmdsize >= sizeof(struct uuid_command)) {
            const auto *uc = reinterpret_cast<const struct uuid_command *>(lc);
            memcpy(&owner->uuid, uc->uuid, 16);
            owner->has_uuid = true;
        } else if (lc->cmd == LC_SEGMENT_64 && lc->cmdsize >= sizeof(struct segment_command_64)) {
            const auto *seg = reinterpret_cast<const struct segment_command_64 *>(lc);
            if (strncmp(seg->segname, "__TEXT", 16) == 0) {
                owner->text_vmaddr = seg->vmaddr;
                owner->text_vmsize = seg->vmsize;
            }
            if (strncmp(seg->segname, "__PAGEZERO", 16) != 0 && seg->vmsize > 0) {
                raw_segs.push_back({seg->vmaddr, seg->vmsize, (uint32_t)seg->initprot});
            }
        }
        off += lc->cmdsize;
    }

    owner->slide = (int64_t)(load_addr - owner->text_vmaddr);
    if (owner->segments.empty()) {
        for (const auto &rs : raw_segs) {
            owner->segments.push_back({
                (uint64_t)((int64_t)rs.vmaddr + owner->slide),
                rs.vmsize,
                rs.initprot
            });
        }
    }
}

bool populateSymbolicatorFromTask(CSSymbolicatorImpl *sym, task_t task) {
    if (!sym || task == MACH_PORT_NULL) return false;

    task_dyld_info_data_t dyld_info{};
    mach_msg_type_number_t count = TASK_DYLD_INFO_COUNT;
    kern_return_t kr = task_info(task, TASK_DYLD_INFO, (task_info_t)&dyld_info, &count);
    if (kr != KERN_SUCCESS || dyld_info.all_image_info_addr == 0) {
        return false;
    }

    struct dyld_all_image_infos all_infos{};
    if (!readTaskMemory(task, dyld_info.all_image_info_addr, &all_infos, sizeof(all_infos))) {
        return false;
    }

    uint32_t img_count = all_infos.infoArrayCount;
    if (img_count == 0 || all_infos.infoArray == nullptr) {
        return false;
    }
    if (img_count > 4096) img_count = 4096;

    std::vector<struct dyld_image_info> imgs(img_count);
    if (!readTaskMemory(task, (uint64_t)(uintptr_t)all_infos.infoArray,
                        imgs.data(), imgs.size() * sizeof(struct dyld_image_info))) {
        return false;
    }

    CSArchitecture def_arch = currentArch();
    sym->arch = def_arch;

    for (uint32_t i = 0; i < img_count; ++i) {
        uint64_t load_addr = (uint64_t)(uintptr_t)imgs[i].imageLoadAddress;
        if (load_addr == 0) continue;

        std::string img_path;
        if (imgs[i].imageFilePath != nullptr) {
            readTaskCString(task, (uint64_t)(uintptr_t)imgs[i].imageFilePath, img_path);
        }

        auto *owner = new CSSymbolOwnerImpl();
        owner->symbolicator = sym;
        owner->base_address = load_addr;
        owner->path = img_path;
        owner->name = basenameOf(img_path);

        /* First read in-memory header for live UUID / arch / DSC flag / segments */
        parseInMemoryMachOHeader(task, load_addr, owner);

        /* Then mmap on-disk file for fast-path LC_SYMTAB / LC_FUNCTION_STARTS */
        if (!img_path.empty()) {
            cpu_type_t req = owner->arch.cpu_type ? owner->arch.cpu_type : def_arch.cpu_type;
            parseMachOFileIntoOwner(owner, img_path.c_str(), req, true, load_addr);
        }

        if (i == 0 && owner->arch.cpu_type != 0) {
            sym->arch = owner->arch;
        }
        sym->owners.push_back(owner);
    }

    return !sym->owners.empty();
}

} /* namespace cs */
