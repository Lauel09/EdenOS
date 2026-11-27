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
#include "Diagnostics.h"
#include "AllImages.h"
#include "DyldSharedCache.h"

using dyld3::MachOFile;
using dyld3::FatFile;
using dyld3::GradedArchs;
using dyld3::Platform;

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
