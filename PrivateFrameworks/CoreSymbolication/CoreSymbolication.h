/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CORESYMBOLICATION_H_
#define _CORESYMBOLICATION_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include <mach/mach_types.h>
#include <mach/machine.h>
#include <CoreFoundation/CoreFoundation.h>

#ifndef CS_EXPORT
#define CS_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _CSTypeRef {
    uintptr_t _opaque_1;
    uintptr_t _opaque_2;
} CSTypeRef;

typedef CSTypeRef CSSymbolicatorRef;
typedef CSTypeRef CSSymbolOwnerRef;
typedef CSTypeRef CSSymbolRef;
typedef CSTypeRef CSSourceInfoRef;
typedef CSTypeRef CSRegionRef;
typedef CSTypeRef CSSegmentRef;
typedef CSTypeRef CSSectionRef;

typedef struct _CSRange {
    uint64_t location;
    uint64_t length;
} CSRange;

typedef struct _CSArchitecture {
    cpu_type_t cpu_type;
    cpu_subtype_t cpu_subtype;
} CSArchitecture;

typedef uint64_t CSMachineTime;

#define kCSNow             ((CSMachineTime)0x80000000ULL)
#define kCSBeginningOfTime ((CSMachineTime)0ULL)
#define kCSEndOfTime       ((CSMachineTime)0x7FFFFFFFULL)

static const CSTypeRef kCSNull = { 0, 0 };

/* Binary image descriptor for offline / ReportCrash symbolicator creation */
typedef struct _CSBinaryImageInformation {
    uint64_t base;
    uint64_t extent;
    CFUUIDBytes uuid;
    CSArchitecture arch;
    const char *path;
    uint32_t flags;
    uint32_t reserved;
} CSBinaryImageInformation;

/* Lifecycle */
CS_EXPORT CSTypeRef CSRetain(CSTypeRef obj);
CS_EXPORT void CSRelease(CSTypeRef obj);
CS_EXPORT bool CSIsNull(CSTypeRef obj);
CS_EXPORT bool CSEqual(CSTypeRef a, CSTypeRef b);
CS_EXPORT uint32_t CSGetRetainCount(CSTypeRef obj);
CS_EXPORT CFStringRef CSCopyDescription(CSTypeRef obj);

/* Architecture helpers */
CS_EXPORT CSArchitecture CSArchitectureGetCurrent(void);
CS_EXPORT bool CSArchitectureIs64Bit(CSArchitecture arch);
CS_EXPORT bool CSArchitectureIs32Bit(CSArchitecture arch);
CS_EXPORT bool CSArchitectureIsArm64(CSArchitecture arch);
CS_EXPORT bool CSArchitectureIsX86_64(CSArchitecture arch);
CS_EXPORT bool CSArchitectureMatchesArchitecture(CSArchitecture a, CSArchitecture b);
CS_EXPORT const char *CSArchitectureGetFamilyName(CSArchitecture arch);

/* Demangling */
CS_EXPORT const char *CSDemangleSymbolName(const char *mangled_name);

/* Symbolicator creation */
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithPid(pid_t pid);
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithPidFlagsAndNotification(
    pid_t pid, uint32_t flags, void (^notification)(uint32_t, ...));
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithTask(task_t task);
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithTaskFlagsAndNotification(
    task_t task, uint32_t flags, void (^notification)(uint32_t, ...));
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithPathAndArchitecture(
    const char *path, cpu_type_t arch);
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithPathArchitectureFlagsAndNotification(
    const char *path, cpu_type_t arch, uint32_t flags,
    void (^notification)(uint32_t, ...));
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithBinaryImageListCountPathAndFlags(
    const CSBinaryImageInformation *image_list, uint32_t count,
    const char *path, uint32_t flags);
CS_EXPORT CSSymbolicatorRef CSSymbolicatorCreateWithBinaryImageListCountPidFlagsAndNotification(
    const CSBinaryImageInformation *image_list, uint32_t count,
    pid_t pid, uint32_t flags, void (^notification)(uint32_t, ...));

/* Symbolicator queries */
CS_EXPORT unsigned long CSSymbolicatorForeachSymbolOwnerAtTime(
    CSSymbolicatorRef sym, CSMachineTime time,
    int (^block)(CSSymbolOwnerRef owner));
CS_EXPORT uint32_t CSSymbolicatorGetSymbolOwnerCountAtTime(
    CSSymbolicatorRef sym, CSMachineTime time);
CS_EXPORT CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithAddressAtTime(
    CSSymbolicatorRef sym, uint64_t addr, CSMachineTime time);
CS_EXPORT CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithNameAtTime(
    CSSymbolicatorRef sym, const char *name, CSMachineTime time);
CS_EXPORT CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithUUIDAtTime(
    CSSymbolicatorRef sym, CFUUIDRef uuid, CSMachineTime time);
CS_EXPORT CSSymbolOwnerRef CSSymbolicatorGetSymbolOwnerWithCFUUIDBytesAtTime(
    CSSymbolicatorRef sym, const CFUUIDBytes *uuid, CSMachineTime time);
CS_EXPORT CSSymbolRef CSSymbolicatorGetSymbolWithAddressAtTime(
    CSSymbolicatorRef sym, uint64_t addr, CSMachineTime time);
CS_EXPORT CSSourceInfoRef CSSymbolicatorGetSourceInfoWithAddressAtTime(
    CSSymbolicatorRef sym, uint64_t addr, CSMachineTime time);
CS_EXPORT pid_t CSSymbolicatorGetPid(CSSymbolicatorRef sym);
CS_EXPORT task_t CSSymbolicatorGetTask(CSSymbolicatorRef sym);
CS_EXPORT CSArchitecture CSSymbolicatorGetArchitecture(CSSymbolicatorRef sym);

/* SymbolOwner queries */
CS_EXPORT const char *CSSymbolOwnerGetName(CSSymbolOwnerRef owner);
CS_EXPORT const char *CSSymbolOwnerGetPath(CSSymbolOwnerRef owner);
CS_EXPORT const CFUUIDBytes *CSSymbolOwnerGetCFUUIDBytes(CSSymbolOwnerRef owner);
CS_EXPORT uint64_t CSSymbolOwnerGetBaseAddress(CSSymbolOwnerRef owner);
CS_EXPORT CSArchitecture CSSymbolOwnerGetArchitecture(CSSymbolOwnerRef owner);
CS_EXPORT CSSymbolRef CSSymbolOwnerGetSymbolWithAddress(CSSymbolOwnerRef owner, uint64_t addr);
CS_EXPORT CSSourceInfoRef CSSymbolOwnerGetSourceInfoWithAddress(CSSymbolOwnerRef owner, uint64_t addr);
CS_EXPORT unsigned long CSSymbolOwnerForeachSymbol(
    CSSymbolOwnerRef owner, int (^block)(CSSymbolRef sym));
CS_EXPORT uint32_t CSSymbolOwnerGetSymbolCount(CSSymbolOwnerRef owner);
CS_EXPORT CSSymbolicatorRef CSSymbolOwnerGetSymbolicator(CSSymbolOwnerRef owner);
CS_EXPORT const char *CSSymbolOwnerGetDsymPath(CSSymbolOwnerRef owner);
CS_EXPORT bool CSSymbolOwnerIsMachO(CSSymbolOwnerRef owner);
CS_EXPORT bool CSSymbolOwnerIsPIE(CSSymbolOwnerRef owner);
CS_EXPORT bool CSSymbolOwnerIsDyldSharedCache(CSSymbolOwnerRef owner);

/* Symbol queries */
CS_EXPORT const char *CSSymbolGetName(CSSymbolRef sym);
CS_EXPORT const char *CSSymbolGetMangledName(CSSymbolRef sym);
CS_EXPORT CSRange CSSymbolGetRange(CSSymbolRef sym);
CS_EXPORT bool CSSymbolIsFunction(CSSymbolRef sym);
CS_EXPORT bool CSSymbolIsExternal(CSSymbolRef sym);
CS_EXPORT bool CSSymbolIsUnnamed(CSSymbolRef sym);
CS_EXPORT bool CSSymbolIsFunctionStarts(CSSymbolRef sym);
CS_EXPORT bool CSSymbolIsDwarf(CSSymbolRef sym);
CS_EXPORT bool CSSymbolIsNList(CSSymbolRef sym);
CS_EXPORT CSSymbolOwnerRef CSSymbolGetSymbolOwner(CSSymbolRef sym);
CS_EXPORT CSSymbolicatorRef CSSymbolGetSymbolicator(CSSymbolRef sym);

/* SourceInfo queries */
CS_EXPORT const char *CSSourceInfoGetPath(CSSourceInfoRef info);
CS_EXPORT const char *CSSourceInfoGetFilename(CSSourceInfoRef info);
CS_EXPORT uint32_t CSSourceInfoGetLineNumber(CSSourceInfoRef info);
CS_EXPORT uint32_t CSSourceInfoGetColumn(CSSourceInfoRef info);
CS_EXPORT CSRange CSSourceInfoGetRange(CSSourceInfoRef info);
CS_EXPORT CSSymbolRef CSSourceInfoGetSymbol(CSSourceInfoRef info);
CS_EXPORT CSSymbolOwnerRef CSSourceInfoGetSymbolOwner(CSSourceInfoRef info);
CS_EXPORT CSSymbolicatorRef CSSourceInfoGetSymbolicator(CSSourceInfoRef info);

#ifdef __cplusplus
}
#endif

#endif /* _CORESYMBOLICATION_H_ */
