/*
 * Copyright (c) 2021 Apple Inc. All rights reserved.
 *
 * @APPLE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this
 * file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_LICENSE_HEADER_END@
 *
 * Reused from Apple: dyld-1165.3/libdyld/utils.cpp (mach-o/utils.h family) and
 * dyld-1165.3/libdyld/libdyldGlue.cpp (_dyld_shared_cache_contains_path).
 * The in-tree dyld snapshot (1066.8) lacks these; adapted to its MachOFile /
 * FatFile / GradedArchs / AllImages API.  Not reimplemented.
 */

#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/errno.h>
#include <mach-o/utils.h>
#include <mach-o/utils_priv.h>
#include <mach-o/dyld.h>
#include <mach-o/dyld_images.h>

#include "MachOFile.h"
#include "MachOAnalyzer.h"
#include "Diagnostics.h"
#include "AllImages.h"
#include "DyldSharedCache.h"

#include <string>
#include <vector>

using dyld3::MachOFile;
using dyld3::MachOLoaded;
using dyld3::MachOAnalyzer;
using dyld3::FatFile;
using dyld3::GradedArchs;
using dyld3::Platform;

#include <mach-o/nlist.h>

///
/// arch-name <--> cpu-type
///

bool macho_cpu_type_for_arch_name(const char* archName, cpu_type_t* type, cpu_subtype_t* subtype)
{
    cpu_type_t t = MachOFile::cpuTypeFromArchName(archName);
    if ( t == 0 )
        return false;
    *type = t;
    *subtype = (cpu_subtype_t)MachOFile::cpuSubtypeFromArchName(archName);
    return true;
}

const char* macho_arch_name_for_cpu_type(cpu_type_t type, cpu_subtype_t subtype)
{
    const char* result = MachOFile::archName(type, subtype);
    if ( strcmp(result, "unknown") == 0 )
        return nullptr;
    return result;
}

const char* macho_arch_name_for_mach_header(const mach_header* mh)
{
    if ( mh == nullptr )
        mh = _dyld_get_image_header(0);
    if ( mh == nullptr )
        return nullptr;
    return macho_arch_name_for_cpu_type(mh->cputype, mh->cpusubtype);
}


///
/// fat file utilities
///

int macho_for_each_slice(const char* path, void (^callback)(const struct mach_header* slice, uint64_t fileOffset, size_t size, bool* stop) __MACHO_NOESCAPE)
{
    int fd = ::open(path, O_RDONLY, 0);
    if ( fd == -1 )
        return errno;

    int result = macho_for_each_slice_in_fd(fd, callback);
    ::close(fd);
    return result;
}

int macho_for_each_slice_in_fd(int fd, void (^callback)(const struct mach_header* slice, uint64_t fileOffset, size_t size, bool* stop) __MACHO_NOESCAPE)
{
    struct stat statbuf;
    if ( ::fstat(fd, &statbuf) == -1 )
        return errno;

    const void* mappedFile = ::mmap(nullptr, (size_t)statbuf.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if ( mappedFile == MAP_FAILED )
        return errno;

    int result = 0;
    Diagnostics diag;
    if ( const FatFile* ff = FatFile::isFatFile(mappedFile) ) {
        ff->forEachSlice(diag, statbuf.st_size, ^(uint32_t sliceCpuType, uint32_t sliceCpuSubType, const void* sliceStart, uint64_t sliceSize, bool& stop) {
            size_t sliceOffset = (uint8_t*)sliceStart - (uint8_t*)mappedFile;
            if ( callback )
                callback((mach_header*)sliceStart, sliceOffset, (size_t)sliceSize, &stop);
        });
        if ( diag.hasError() )
            result = EBADMACHO;
    }
    else if ( ((MachOFile*)mappedFile)->isMachO(diag, statbuf.st_size) ) {
        bool stop = false;
        if ( callback )
            callback((mach_header*)mappedFile, 0, (size_t)statbuf.st_size, &stop);
    }
    else {
        result = EFTYPE;
    }

    ::munmap((void*)mappedFile, (size_t)statbuf.st_size);
    return result;
}

static bool launchableOnCurrentPlatform(const MachOFile* mf)
{
    // macOS is special: it can load macOS, Catalyst and iOS binaries.
    return mf->supportsPlatform(Platform::macOS) || mf->supportsPlatform(Platform::iOSMac) || mf->supportsPlatform(Platform::iOS);
}

int macho_best_slice(const char* path, void (^bestSlice)(const struct mach_header* slice, uint64_t sliceFileOffset, size_t sliceSize) __MACHO_NOESCAPE)
{
    int fd = ::open(path, O_RDONLY, 0);
    if ( fd == -1 )
        return errno;

    int result = macho_best_slice_in_fd(fd, bestSlice);
    ::close(fd);
    return result;
}

int macho_best_slice_in_fd(int fd, void (^bestSlice)(const struct mach_header* slice, uint64_t sliceFileOffset, size_t sliceSize) __MACHO_NOESCAPE)
{
    struct stat statbuf;
    if ( ::fstat(fd, &statbuf) == -1 )
        return errno;

    const void* mappedFile = ::mmap(nullptr, (size_t)statbuf.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if ( mappedFile == MAP_FAILED )
        return errno;

    const Platform     platform    = MachOFile::currentPlatform();
    const GradedArchs& launchArchs = GradedArchs::forCurrentOS(nullptr);
    const GradedArchs& dylibArchs  = GradedArchs::forCurrentOS(nullptr);

    Diagnostics diag;
    int result = 0;
    if ( const FatFile* ff = FatFile::isFatFile(mappedFile) ) {
        __block int      bestGrade   = 0;
        __block uint64_t sliceOffset = 0;
        __block uint64_t sliceLen    = 0;
        ff->forEachSlice(diag, statbuf.st_size, ^(uint32_t sliceCpuType, uint32_t sliceCpuSubType, const void* sliceStart, uint64_t sliceSize, bool& stop) {
            const MachOFile* mf = (const MachOFile*)sliceStart;
            if ( mf->hasMachOMagic() ) {
                if ( mf->isMainExecutable() ) {
                    int sliceGrade = launchArchs.grade(mf->cputype, mf->cpusubtype);
                    if ( (sliceGrade > bestGrade) && launchableOnCurrentPlatform(mf) ) {
                        sliceOffset = (char*)sliceStart - (char*)mappedFile;
                        sliceLen    = sliceSize;
                        bestGrade   = sliceGrade;
                    }
                }
                else {
                    int sliceGrade = dylibArchs.grade(mf->cputype, mf->cpusubtype);
                    if ( (sliceGrade > bestGrade) && mf->supportsPlatform(platform) ) {
                        sliceOffset = (char*)sliceStart - (char*)mappedFile;
                        sliceLen    = sliceSize;
                        bestGrade   = sliceGrade;
                    }
                }
            }
        });
        if ( diag.hasError() )
            return EBADMACHO;

        if ( bestGrade != 0 ) {
            if ( bestSlice )
                bestSlice((MachOFile*)((char*)mappedFile + sliceOffset), (size_t)sliceOffset, (size_t)sliceLen);
        }
        else
            result = EBADARCH;
    }
    else if ( ((MachOFile*)mappedFile)->isMachO(diag, statbuf.st_size) ) {
        const MachOFile* mf = (const MachOFile*)mappedFile;
        if ( mf->isMainExecutable() && (launchArchs.grade(mf->cputype, mf->cpusubtype) != 0) && launchableOnCurrentPlatform(mf) ) {
            if ( bestSlice )
                bestSlice(mf, 0, (size_t)statbuf.st_size);
        }
        else if ( (dylibArchs.grade(mf->cputype, mf->cpusubtype) != 0) && mf->supportsPlatform(platform) ) {
            if ( bestSlice )
                bestSlice(mf, 0, (size_t)statbuf.st_size);
        }
        else {
            result = EBADARCH;
        }
    }
    else {
        result = EFTYPE;
    }

    ::munmap((void*)mappedFile, (size_t)statbuf.st_size);
    return result;
}


///
/// mach-o/utils_priv.h SPI
///

const char* macho_dylib_install_name(const struct mach_header* mh)
{
    if ( mh == nullptr )
        return nullptr;
    const MachOFile* mf = (const MachOFile*)mh;
    if ( !mf->hasMachOMagic() || !mf->isDylib() )
        return nullptr;
    return mf->installName();
}


///
/// mach-o utils_priv SPIs added after dyld-1066.8 (Apple: dyld-1378/libdyld/utils.cpp)
///

/* MachOFile::forEachLoadCommand is protected; expose it for these readers. */
struct D7MachOFile : MachOFile {
    using MachOFile::forEachLoadCommand;
};

struct D7MachOLoaded : MachOLoaded {
    using MachOLoaded::forEachGlobalSymbol;
};

/* SDK: MacOSX26.0 <mach-o/loader.h> (absent from the in-tree 10.15 SDK) */
struct D7DylibUseCommand {
    uint32_t cmd;
    uint32_t cmdsize;
    uint32_t nameoff;
    uint32_t marker;
    uint32_t current_version;
    uint32_t compat_version;
    uint32_t flags;
};

extern "C" {

int macho_for_each_dependent_dylib(const struct mach_header* mh, size_t mappedSize,
                                   void (^callback)(const char* loadPath, const char* attributes, bool* stop))
{
    (void)mappedSize;
    if ( (mh == nullptr) || !((MachOFile*)mh)->hasMachOMagic() )
        return EFTYPE;

    Diagnostics diag;
    ((D7MachOFile*)mh)->forEachLoadCommand(diag, ^(const load_command* cmd, bool& stop) {
        switch ( cmd->cmd ) {
            case LC_LOAD_DYLIB:
            case LC_LOAD_WEAK_DYLIB:
            case LC_REEXPORT_DYLIB:
            case LC_LOAD_UPWARD_DYLIB: {
                const dylib_command* dylibCmd = (const dylib_command*)cmd;
                const char* loadPath = (char*)dylibCmd + dylibCmd->dylib.name.offset;

                // Apple dyld-1378 UnsafeHeader::loadCommandToDylibKind() and
                // LinkedDylibAttributes::toString(): order is weak-link,
                // upward, delay-init, re-export, comma separated.
                bool weakLink = (cmd->cmd == LC_LOAD_WEAK_DYLIB);
                bool upward   = (cmd->cmd == LC_LOAD_UPWARD_DYLIB);
                bool reExport = (cmd->cmd == LC_REEXPORT_DYLIB);
                bool delayInit = false;
                const D7DylibUseCommand* dylib2Cmd = (const D7DylibUseCommand*)dylibCmd;
                if ( (dylib2Cmd->marker == 0x1a741800) && (dylib2Cmd->nameoff == sizeof(D7DylibUseCommand)) ) {
                    uint8_t raw = (uint8_t)dylib2Cmd->flags;
                    weakLink  = (raw & 0x1) != 0;
                    reExport  = (raw & 0x2) != 0;
                    upward    = (raw & 0x4) != 0;
                    delayInit = (raw & 0x8) != 0;
                }
                char attrs[64];
                attrs[0] = '\0';
                size_t n = 0;
                if ( weakLink )  n += (size_t)snprintf(attrs + n, sizeof(attrs) - n, "weak-link");
                if ( upward )   { if (n) attrs[n++] = ','; n += (size_t)snprintf(attrs + n, sizeof(attrs) - n, "upward"); }
                if ( delayInit ){ if (n) attrs[n++] = ','; n += (size_t)snprintf(attrs + n, sizeof(attrs) - n, "delay-init"); }
                if ( reExport ) { if (n) attrs[n++] = ','; n += (size_t)snprintf(attrs + n, sizeof(attrs) - n, "re-export"); }
                callback(loadPath, attrs, &stop);
                break;
            }
        }
    });
    return diag.hasError() ? EBADMACHO : 0;
}

int macho_for_each_defined_rpath(const struct mach_header* mh, size_t mappedSize,
                                 void (^callback)(const char* rpath, bool* stop))
{
    (void)mappedSize;
    if ( (mh == nullptr) || !((MachOFile*)mh)->hasMachOMagic() )
        return EFTYPE;

    Diagnostics diag;
    ((D7MachOFile*)mh)->forEachLoadCommand(diag, ^(const load_command* cmd, bool& stop) {
        if ( cmd->cmd == LC_RPATH ) {
            const char* rpath = (char*)cmd + ((const rpath_command*)cmd)->path.offset;
            callback(rpath, &stop);
        }
    });
    return diag.hasError() ? EBADMACHO : 0;
}

bool macho_source_version(const struct mach_header* mh, uint64_t* version)
{
    if ( (mh == nullptr) || !((MachOFile*)mh)->hasMachOMagic() )
        return false;

    __block bool    found = false;
    __block uint64_t value = 0;
    Diagnostics diag;
    ((D7MachOFile*)mh)->forEachLoadCommand(diag, ^(const load_command* cmd, bool& stop) {
        if ( cmd->cmd == LC_SOURCE_VERSION ) {
            value = ((const source_version_command*)cmd)->version;
            found = true;
            stop = true;
        }
    });
    if ( found && (version != nullptr) )
        *version = value;
    return found;
}

static bool machoHasExportsTrie(const struct mach_header* mh)
{
    __block bool found = false;
    Diagnostics diag;
    ((D7MachOFile*)mh)->forEachLoadCommand(diag, ^(const load_command* cmd, bool& stop) {
        if ( cmd->cmd == LC_DYLD_EXPORTS_TRIE )
            found = true;
        else if ( (cmd->cmd == LC_DYLD_INFO) || (cmd->cmd == LC_DYLD_INFO_ONLY) ) {
            if ( ((const dyld_info_command*)cmd)->export_size != 0 )
                found = true;
        }
        if ( found )
            stop = true;
    });
    return found;
}

static bool machoHasChainedFixups(const struct mach_header* mh)
{
    __block bool found = false;
    Diagnostics diag;
    ((D7MachOFile*)mh)->forEachLoadCommand(diag, ^(const load_command* cmd, bool& stop) {
        if ( cmd->cmd == LC_DYLD_CHAINED_FIXUPS ) {
            found = true;
            stop = true;
        }
    });
    return found;
}

int macho_for_each_exported_symbol(const struct mach_header* mh, size_t mappedSize,
                                   void (^callback)(const char* symbolName, const char* attributes, bool* stop))
{
    (void)mappedSize;
    if ( (mh == nullptr) || !((MachOFile*)mh)->hasMachOMagic() )
        return EFTYPE;
    if ( callback == nullptr )
        return 0;

    Diagnostics diag;
    if ( machoHasExportsTrie(mh) ) {
        ((MachOAnalyzer*)mh)->forEachExportedSymbol(diag, ^(const char* symbolName, uint64_t imageOffset, uint64_t flags, uint64_t other, const char* importName, bool& stop) {
            (void)imageOffset; (void)other; (void)importName;
            const char* attrs = "";
            if ( (flags & EXPORT_SYMBOL_FLAGS_WEAK_DEFINITION) != 0 )
                attrs = "weak-def";
            else if ( (flags & EXPORT_SYMBOL_FLAGS_KIND_MASK) == EXPORT_SYMBOL_FLAGS_KIND_THREAD_LOCAL )
                attrs = "thread-local";
            else if ( (flags & EXPORT_SYMBOL_FLAGS_STUB_AND_RESOLVER) != 0 )
                attrs = "dynamic-resolver";
            else if ( (flags & EXPORT_SYMBOL_FLAGS_KIND_MASK) == EXPORT_SYMBOL_FLAGS_KIND_ABSOLUTE )
                attrs = "absolute";
            callback(symbolName, attrs, &stop);
        });
    }
    else {
        ((D7MachOLoaded*)mh)->forEachGlobalSymbol(diag, ^(const char* symbolName, uint64_t n_value, uint8_t n_type, uint8_t n_sect, uint16_t n_desc, bool& stop) {
            (void)n_value; (void)n_type; (void)n_sect;
            const char* attrs = ( (n_desc & N_WEAK_DEF) != 0 ) ? "weak-def" : "";
            callback(symbolName, attrs, &stop);
        });
    }
    return diag.hasError() ? EBADMACHO : 0;
}

int macho_for_each_imported_symbol(const struct mach_header* mh, size_t mappedSize,
                                   void (^callback)(const char* symbolName, const char* libraryPath, bool weakImport, bool* stop))
{
    (void)mappedSize;
    if ( (mh == nullptr) || !((MachOFile*)mh)->hasMachOMagic() )
        return EFTYPE;
    if ( callback == nullptr )
        return 0;

    std::vector<const char*> libPaths;
    std::vector<const char*>* libPathsPtr = &libPaths;
    ((const MachOFile*)mh)->forEachDependentDylib(^(const char* loadPath, bool isWeak, bool isReExport, bool isUpward, uint32_t compatVersion, uint32_t curVersion, bool& stop) {
        (void)isWeak; (void)isReExport; (void)isUpward; (void)compatVersion; (void)curVersion; (void)stop;
        libPathsPtr->push_back(loadPath);
    });
    auto libPathForOrdinal = ^const char*(int libOrdinal) {
        if ( (libOrdinal >= 1) && ((size_t)libOrdinal <= libPaths.size()) )
            return libPaths[(size_t)libOrdinal - 1];
        return "";
    };

    Diagnostics diag;
    MachOAnalyzer* analyzer = (MachOAnalyzer*)mh;
    if ( machoHasChainedFixups(mh) ) {
        analyzer->forEachChainedFixupTarget(diag, ^(int libOrdinal, const char* symbolName, uint64_t addend, bool weakImport, bool& stop) {
            (void)addend;
            callback(symbolName, libPathForOrdinal(libOrdinal), weakImport, &stop);
        });
    }
    else {
        analyzer->forEachBind(diag, ^(uint64_t runtimeOffset, int libOrdinal, const char* symbolName, bool weakImport, bool lazyBind, uint64_t addend, bool& stop) {
            (void)runtimeOffset; (void)lazyBind; (void)addend;
            callback(symbolName, libPathForOrdinal(libOrdinal), weakImport, &stop);
        }, ^(const char* symbolName) { (void)symbolName; }, ^() { });
    }
    return diag.hasError() ? EBADMACHO : 0;
}

static bool machoHasFile(const char* path)
{
    struct stat statBuf;
    if ( stat(path, &statBuf) == 0 )
        return true;
    char devPath[PATH_MAX];
    strlcpy(devPath, path, sizeof(devPath));
    strlcat(devPath, ".development", sizeof(devPath));
    return ( stat(devPath, &statBuf) == 0 );
}

void macho_for_each_runnable_arch_name(void (^callback)(const char* archName, bool* stop))
{
    if ( callback == nullptr )
        return;
    bool stop = false;
#if TARGET_OS_OSX
    if ( machoHasFile("/System/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_arm64e") ) {
        callback("arm64e", &stop);
        if ( stop ) return;
        callback("arm64", &stop);
        if ( stop ) return;
        if ( machoHasFile("/System/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_x86_64") )
            callback("x86_64", &stop);
        return;
    }
    else if ( machoHasFile("/System/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_x86_64h") ) {
        callback("x86_64h", &stop);
        if ( stop ) return;
        callback("x86_64", &stop);
        return;
    }
    else if ( machoHasFile("/System/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_x86_64") ) {
        callback("x86_64", &stop);
        return;
    }
#endif
    if ( stop )
        return;
#if __arm64e__
    callback("arm64e", &stop);
    if ( stop ) return;
    callback("arm64", &stop);
#elif __arm64__
    callback("arm64", &stop);
#elif __x86_64__
    callback("x86_64", &stop);
#else
    callback("arm64", &stop);
#endif
}

} // extern "C"


///
/// dyld shared cache path query
///

bool _dyld_shared_cache_contains_path(const char* path)
{
    const DyldSharedCache* cache = (const DyldSharedCache*)dyld3::gAllImages.cacheLoadAddress();
    if ( cache == nullptr )
        return false;
    uint32_t imageIndex = 0;
    return cache->hasImagePath(path, imageIndex);
}
