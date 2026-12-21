/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Upstream-first LLVM DWARF slow path & .dSYM UUID lookup pipeline for
 * PrivateFrameworks/CoreSymbolication.framework (P8-OBS-2):
 *   - Lazy .dSYM search:
 *       1. Adjacent <binary_path>.dSYM/Contents/Resources/DWARF/<basename>
 *       2. $EDEN_DSYM_PATH and /Library/Developer/dSYMs/<UUID>.dSYM
 *       3. ~/Library/Developer/dSYMs/
 *   - Strict 16-byte LC_UUID verification before instantiating LLVMSymbolizer
 *   - C++ demangling via in-tree llvm::itaniumDemangle (LLVMDemangle)
 *   - Swift demangling via lazy dlopen("/usr/lib/swift/libswiftCore.dylib")
 */

#include "cs_internal.h"

#include "llvm/DebugInfo/Symbolize/Symbolize.h"
#include "llvm/Demangle/Demangle.h"
#include "llvm/Object/ObjectFile.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <mutex>
#include <sys/stat.h>

namespace cs {

struct LLVMDwarfContext {
    llvm::symbolize::LLVMSymbolizer symbolizer;
    std::string dwarf_binary_path;

    LLVMDwarfContext(const llvm::symbolize::LLVMSymbolizer::Options &opts,
                     std::string path)
        : symbolizer(opts), dwarf_binary_path(std::move(path)) {}
};

void destroyLLVMDwarfContext(LLVMDwarfContext *ctx) {
    delete ctx;
}

/* Lazy Swift demangler via libswiftCore.dylib */
using SwiftDemangleFn = char *(*)(const char *mangledName, size_t mangledNameLength,
                                  char *outputBuffer, size_t *outputBufferSize,
                                  uint32_t flags);

static SwiftDemangleFn getSwiftDemangler() {
    static std::once_flag once;
    static SwiftDemangleFn fn = nullptr;
    std::call_once(once, []() {
        void *h = dlopen("/usr/lib/swift/libswiftCore.dylib", RTLD_LAZY | RTLD_LOCAL);
        if (h) {
            fn = reinterpret_cast<SwiftDemangleFn>(dlsym(h, "swift_demangle"));
        }
    });
    return fn;
}

static bool isSwiftMangled(const char *s) {
    if (!s) return false;
    if (strncmp(s, "$s", 2) == 0 || strncmp(s, "_$s", 3) == 0 ||
        strncmp(s, "$S", 2) == 0 || strncmp(s, "_$S", 3) == 0 ||
        strncmp(s, "_T0", 3) == 0 || strncmp(s, "__T0", 4) == 0) {
        return true;
    }
    return false;
}

std::string demangleSymbolName(const std::string &raw_name) {
    if (raw_name.empty()) return {};

    /* 1. Swift mangled symbols */
    if (isSwiftMangled(raw_name.c_str())) {
        if (SwiftDemangleFn sfn = getSwiftDemangler()) {
            char *dem = sfn(raw_name.c_str(), raw_name.size(), nullptr, nullptr, 0);
            if (dem) {
                std::string res(dem);
                free(dem);
                return res;
            }
        }
        return raw_name;
    }

    /* 2. C++ Itanium mangled symbols (Mach-O prefixes an extra '_', e.g. "__Z...") */
    const char *s = raw_name.c_str();
    const char *itanium = nullptr;
    if (strncmp(s, "__Z", 3) == 0) {
        itanium = s + 1; /* strip Mach-O leading '_' -> "_Z..." */
    } else if (strncmp(s, "_Z", 2) == 0) {
        itanium = s;
    }

    if (itanium) {
        if (char *dem = llvm::itaniumDemangle(itanium)) {
            std::string res(dem);
            free(dem);
            return res;
        }
        return std::string(itanium);
    }

    /* 3. Plain C symbol: strip single Mach-O leading '_' (matches Apple CoreSymbolication) */
    if (s[0] == '_' && s[1] != '\0') {
        return std::string(s + 1);
    }
    return raw_name;
}

static std::string formatUUIDUpper(const CFUUIDBytes &u) {
    char buf[40];
    snprintf(buf, sizeof(buf),
             "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
             u.byte0, u.byte1, u.byte2, u.byte3,
             u.byte4, u.byte5, u.byte6, u.byte7,
             u.byte8, u.byte9, u.byte10, u.byte11,
             u.byte12, u.byte13, u.byte14, u.byte15);
    return std::string(buf);
}

static std::string formatUUIDLower(const CFUUIDBytes &u) {
    char buf[40];
    snprintf(buf, sizeof(buf),
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             u.byte0, u.byte1, u.byte2, u.byte3,
             u.byte4, u.byte5, u.byte6, u.byte7,
             u.byte8, u.byte9, u.byte10, u.byte11,
             u.byte12, u.byte13, u.byte14, u.byte15);
    return std::string(buf);
}

static bool fileExists(const std::string &p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

static bool dirExists(const std::string &p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/* Verify LC_UUID of candidate DWARF file matches owner->uuid byte-for-byte */
static bool verifyCandidateDsymFile(const std::string &cand_file,
                                    const CSSymbolOwnerImpl *owner) {
    if (!fileExists(cand_file)) return false;
    if (!owner->has_uuid) return false;
    CFUUIDBytes cand_uuid{};
    if (!extractMachOUUIDFromFile(cand_file.c_str(), owner->arch.cpu_type, &cand_uuid)) {
        return false;
    }
    return memcmp(&cand_uuid, &owner->uuid, 16) == 0;
}

/* Check a .dSYM bundle directory for a UUID-matching DWARF Mach-O */
static std::string checkDsymBundle(const std::string &bundle_dir,
                                   const CSSymbolOwnerImpl *owner) {
    std::string dwarf_dir = bundle_dir + "/Contents/Resources/DWARF";
    if (!dirExists(dwarf_dir)) return {};

    /* Fast check: exact basename */
    if (!owner->name.empty()) {
        std::string exact = dwarf_dir + "/" + owner->name;
        if (verifyCandidateDsymFile(exact, owner)) {
            return exact;
        }
    }

    /* Fallback: scan all files inside Contents/Resources/DWARF/ */
    DIR *d = opendir(dwarf_dir.c_str());
    if (!d) return {};
    std::string found;
    while (struct dirent *ent = readdir(d)) {
        if (ent->d_name[0] == '.') continue;
        std::string cand = dwarf_dir + "/" + ent->d_name;
        if (verifyCandidateDsymFile(cand, owner)) {
            found = cand;
            break;
        }
    }
    closedir(d);
    return found;
}

/* Scan a directory of .dSYM bundles (checking <UUID>.dSYM, <name>.dSYM, and *.dSYM) */
static std::string searchDsymDirectory(const std::string &dir,
                                       const CSSymbolOwnerImpl *owner,
                                       const std::string &uuid_upper,
                                       const std::string &uuid_lower) {
    if (!dirExists(dir)) return {};

    std::string res;
    if (!uuid_upper.empty()) {
        res = checkDsymBundle(dir + "/" + uuid_upper + ".dSYM", owner);
        if (!res.empty()) return res;
        res = checkDsymBundle(dir + "/" + uuid_lower + ".dSYM", owner);
        if (!res.empty()) return res;
    }
    if (!owner->name.empty()) {
        res = checkDsymBundle(dir + "/" + owner->name + ".dSYM", owner);
        if (!res.empty()) return res;
    }

    DIR *d = opendir(dir.c_str());
    if (!d) return {};
    while (struct dirent *ent = readdir(d)) {
        if (ent->d_name[0] == '.') continue;
        size_t nlen = strlen(ent->d_name);
        if (nlen > 5 && strcmp(ent->d_name + nlen - 5, ".dSYM") == 0) {
            res = checkDsymBundle(dir + "/" + ent->d_name, owner);
            if (!res.empty()) break;
        }
    }
    closedir(d);
    return res;
}

static std::string locateMatchingDsym(const CSSymbolOwnerImpl *owner) {
    if (!owner || !owner->has_uuid) return {};

    std::string uuid_upper = formatUUIDUpper(owner->uuid);
    std::string uuid_lower = formatUUIDLower(owner->uuid);

    /* 1. Adjacent <binary_path>.dSYM/Contents/Resources/DWARF/<basename> */
    if (!owner->path.empty()) {
        std::string adj = checkDsymBundle(owner->path + ".dSYM", owner);
        if (!adj.empty()) return adj;
    }

    /* 2. $EDEN_DSYM_PATH (colon-separated) and /Library/Developer/dSYMs/<UUID>.dSYM */
    if (const char *env_path = getenv("EDEN_DSYM_PATH")) {
        std::string s(env_path);
        size_t pos = 0;
        while (pos < s.size()) {
            size_t next = s.find(':', pos);
            std::string entry = (next == std::string::npos) ? s.substr(pos) : s.substr(pos, next - pos);
            if (!entry.empty()) {
                std::string hit;
                if (entry.size() > 5 && entry.compare(entry.size() - 5, 5, ".dSYM") == 0) {
                    hit = checkDsymBundle(entry, owner);
                } else {
                    hit = searchDsymDirectory(entry, owner, uuid_upper, uuid_lower);
                }
                if (!hit.empty()) return hit;
            }
            if (next == std::string::npos) break;
            pos = next + 1;
        }
    }

    {
        std::string hit = searchDsymDirectory("/Library/Developer/dSYMs", owner, uuid_upper, uuid_lower);
        if (!hit.empty()) return hit;
    }

    /* 3. ~/Library/Developer/dSYMs/ */
    if (const char *home = getenv("HOME")) {
        std::string user_dsyms = std::string(home) + "/Library/Developer/dSYMs";
        std::string hit = searchDsymDirectory(user_dsyms, owner, uuid_upper, uuid_lower);
        if (!hit.empty()) return hit;
    }

    return {};
}

static std::string archToTripleName(cpu_type_t ct) {
    if (ct == CPU_TYPE_ARM64) return "arm64";
    if (ct == CPU_TYPE_X86_64) return "x86_64";
    return "";
}

void ensureDwarfInitializedLocked(CSSymbolOwnerImpl *owner) {
    if (owner->dsym_searched) return;
    owner->dsym_searched = true;

    std::string dwarf_file = locateMatchingDsym(owner);
    if (!dwarf_file.empty()) {
        owner->dsym_path = dwarf_file;
    } else if (owner->has_embedded_dwarf && !owner->path.empty()) {
        dwarf_file = owner->path;
    } else {
        return;
    }

    llvm::symbolize::LLVMSymbolizer::Options opts;
    opts.PrintFunctions = llvm::symbolize::FunctionNameKind::LinkageName;
    opts.UseSymbolTable = true;
    opts.Demangle = false; /* We demangle via our unified C++/Swift demangler */
    opts.RelativeAddresses = false;
    opts.UntagAddresses = true;
    opts.DefaultArch = archToTripleName(owner->arch.cpu_type);

    owner->dwarf_ctx.reset(new LLVMDwarfContext(opts, dwarf_file));
}

static std::string basenameStr(const std::string &p) {
    size_t pos = p.find_last_of('/');
    if (pos == std::string::npos) return p;
    return p.substr(pos + 1);
}

CSSymbolImpl *queryDwarfSymbolLocked(CSSymbolOwnerImpl *owner, uint64_t slid_addr) {
    auto it = owner->dwarf_sym_cache.find(slid_addr);
    if (it != owner->dwarf_sym_cache.end()) return it->second;

    ensureDwarfInitializedLocked(owner);
    if (!owner->dwarf_ctx) return nullptr;

    uint64_t unslid = (uint64_t)((int64_t)slid_addr - owner->slide);
    auto res_or_err = owner->dwarf_ctx->symbolizer.symbolizeCode(
        owner->dwarf_ctx->dwarf_binary_path,
        llvm::object::SectionedAddress{unslid, llvm::object::SectionedAddress::UndefSection});
    if (!res_or_err) {
        llvm::consumeError(res_or_err.takeError());
        return nullptr;
    }

    const llvm::DILineInfo &info = *res_or_err;
    if (info.FunctionName.empty() || info.FunctionName == llvm::DILineInfo::BadString) {
        return nullptr;
    }

    auto *sym = new CSSymbolImpl();
    sym->owner = owner;
    sym->mangled_name = info.FunctionName;
    sym->demangled_name = demangleSymbolName(sym->mangled_name);
    sym->is_function = true;
    sym->is_external = true;
    sym->is_unnamed = false;
    sym->is_dwarf = true;

    if (info.StartAddress && *info.StartAddress != 0) {
        sym->range.location = (uint64_t)((int64_t)(*info.StartAddress) + owner->slide);
        /* Estimate length from fast-path function starts if available */
        CSSymbolImpl *fast = owner->lookupFastSymbol(slid_addr);
        if (fast && fast->range.location == sym->range.location && fast->range.length > 0) {
            sym->range.length = fast->range.length;
        } else {
            sym->range.length = (slid_addr >= sym->range.location)
                                    ? (slid_addr - sym->range.location + 4)
                                    : 4;
        }
    } else {
        sym->range.location = slid_addr;
        sym->range.length = 4;
    }

    owner->dwarf_sym_cache[slid_addr] = sym;
    return sym;
}

CSSourceInfoImpl *queryDwarfSourceInfoLocked(CSSymbolOwnerImpl *owner, uint64_t slid_addr) {
    auto it = owner->source_info_cache.find(slid_addr);
    if (it != owner->source_info_cache.end()) return it->second;

    ensureDwarfInitializedLocked(owner);
    if (!owner->dwarf_ctx) return nullptr;

    uint64_t unslid = (uint64_t)((int64_t)slid_addr - owner->slide);
    auto res_or_err = owner->dwarf_ctx->symbolizer.symbolizeCode(
        owner->dwarf_ctx->dwarf_binary_path,
        llvm::object::SectionedAddress{unslid, llvm::object::SectionedAddress::UndefSection});
    if (!res_or_err) {
        llvm::consumeError(res_or_err.takeError());
        return nullptr;
    }

    const llvm::DILineInfo &info = *res_or_err;
    if (info.FileName.empty() || info.FileName == llvm::DILineInfo::BadString || info.Line == 0) {
        owner->source_info_cache[slid_addr] = nullptr;
        return nullptr;
    }

    auto *si = new CSSourceInfoImpl();
    si->owner = owner;
    si->path = info.FileName;
    si->filename = basenameStr(si->path);
    si->line = info.Line;
    si->column = info.Column;
    si->range.location = slid_addr;
    si->range.length = 4;

    /* Attach symbol (prefer fast-path named symbol, else DWARF symbol) */
    CSSymbolImpl *fast = owner->lookupFastSymbol(slid_addr);
    if (fast && !fast->is_unnamed) {
        si->symbol = fast;
    } else {
        si->symbol = queryDwarfSymbolLocked(owner, slid_addr);
        if (!si->symbol) si->symbol = fast;
    }

    owner->source_info_cache[slid_addr] = si;
    return si;
}

} /* namespace cs */
