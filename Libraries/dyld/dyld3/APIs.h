/*
 * Copyright (c) 2017 Apple Inc. All rights reserved.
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
 */



#ifndef __DYLD_APIS_H__
#define __DYLD_APIS_H__

#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <uuid/uuid.h>
#include <mach-o/dyld_priv.h>

#include "dlfcn.h"


#define TEMP_HIDDEN __attribute__((visibility("hidden")))

// SPI types added after this dyld snapshot (Apple: dyld main
// include/mach-o/dyld_priv.h). Layouts are the public SPI ABI.
typedef enum {
    dyld_objc_string_kind
} DyldObjCConstantKind;

enum _dyld_protocol_conformance_result_kind {
    _dyld_protocol_conformance_result_kind_found_descriptor,
    _dyld_protocol_conformance_result_kind_found_witness_table,
    _dyld_protocol_conformance_result_kind_not_found,
    _dyld_protocol_conformance_result_kind_definitive_failure
};

struct _dyld_protocol_conformance_result {
    uintptr_t kind;
    const void* value;
};

typedef struct _dyld_section_location_info_s* _dyld_section_location_info_t;

enum _dyld_section_location_kind {
    _dyld_section_location_text_swift5_protos = 0x0,
    _dyld_section_location_text_swift5_proto,
    _dyld_section_location_text_swift5_types,
    _dyld_section_location_text_swift5_replace,
    _dyld_section_location_text_swift5_replace2,
    _dyld_section_location_text_swift5_ac_funcs,
    _dyld_section_location_objc_image_info,
    _dyld_section_location_data_sel_refs,
    _dyld_section_location_data_msg_refs,
    _dyld_section_location_data_class_refs,
    _dyld_section_location_data_super_refs,
    _dyld_section_location_data_protocol_refs,
    _dyld_section_location_data_class_list,
    _dyld_section_location_data_non_lazy_class_list,
    _dyld_section_location_data_stub_list,
    _dyld_section_location_data_category_list,
    _dyld_section_location_data_category_list2,
    _dyld_section_location_data_non_lazy_category_list,
    _dyld_section_location_data_protocol_list,
    _dyld_section_location_data_objc_fork_ok,
    _dyld_section_location_data_raw_isa,
    _dyld_section_location_count
};

struct _dyld_section_info_result {
    void* buffer;
    size_t bufferSize;
};

struct _dyld_objc_notify_mapped_info {
    const struct mach_header* mh;
    const char* path;
    _dyld_section_location_info_t sectionLocationMetadata;
    uint32_t dyldObjCRefsOptimized : 1,
             flags : 31;
};
typedef void (*_dyld_objc_notify_mapped2)(unsigned count, const struct _dyld_objc_notify_mapped_info infos[]);
typedef void (*_dyld_objc_notify_init2)(const struct _dyld_objc_notify_mapped_info* info);
typedef void (^_dyld_objc_mark_image_mutable)(uint32_t objcImageIndex);
typedef void (*_dyld_objc_notify_mapped3)(unsigned count, const struct _dyld_objc_notify_mapped_info infos[],
                                          _dyld_objc_mark_image_mutable callback);
typedef void (*_dyld_objc_notify_patch_class)(const struct mach_header* originalMH, void* originalClass,
                                              const struct mach_header* replacementMH, const void* replacementClass);

struct _dyld_objc_callbacks {
    uintptr_t version;
};

struct _dyld_objc_callbacks_v2 {
    uintptr_t version;
    _dyld_objc_notify_mapped2 mapped;
    _dyld_objc_notify_init2 init;
    _dyld_objc_notify_unmapped unmapped;
    _dyld_objc_notify_patch_class patches;
};

struct _dyld_objc_callbacks_v3 {
    uintptr_t version;
    _dyld_objc_notify_mapped3 mapped;
    _dyld_objc_notify_init2 init;
    _dyld_objc_notify_unmapped unmapped;
    _dyld_objc_notify_patch_class patches;
};

struct _dyld_objc_callbacks_v4 {
    uintptr_t version;
    _dyld_objc_notify_mapped3 mapped;
    _dyld_objc_notify_init2 init;
    _dyld_objc_notify_unmapped unmapped;
    _dyld_objc_notify_patch_class patches;
};

typedef uint64_t _dyld_pseudodylib_symbol_flags;
typedef void (*_dyld_pseudodylib_dispose_string)(char* str);
typedef char* (*_dyld_pseudodylib_initialize)(void* pd_ctx, const void* mh);
typedef char* (*_dyld_pseudodylib_deinitialize)(void* pd_ctx, const void* mh);
typedef char* (*_dyld_pseudodylib_lookup_symbols)(void* pd_ctx, const void* mh, const char* names[], size_t num_names,
                                                   void* addrs[], _dyld_pseudodylib_symbol_flags flags[]);
typedef int (*_dyld_pseudodylib_lookup_address)(void* pd_ctx, const void* mh, const void* addr, struct dl_info* dl);
struct dyld_unwind_sections;
typedef char* (*_dyld_pseudodylib_find_unwind_sections)(void* pd_ctx, const void* mh, const void* addr, bool* found, struct dyld_unwind_sections* info);
typedef char* (*_dyld_pseudodylib_loadable_at_path)(void* pd_ctx, const void* mh, const char* possible_path);
typedef char* (*_dyld_pseudodylib_finalize_requested_symbols)(void* pd_ctx, const void* mh, const char* names[], size_t num_names);

struct _dyld_pseudodylib_callbacks {
    uintptr_t version;
};

struct _dyld_pseudodylib_callbacks_v1 {
    uintptr_t version;
    _dyld_pseudodylib_dispose_string dispose_error_message;
    _dyld_pseudodylib_initialize initialize;
    _dyld_pseudodylib_deinitialize deinitialize;
    _dyld_pseudodylib_lookup_symbols lookup_symbols;
    _dyld_pseudodylib_lookup_address lookup_address;
    _dyld_pseudodylib_find_unwind_sections find_unwind_sections;
};

struct _dyld_pseudodylib_callbacks_v2 {
    uintptr_t version;
    _dyld_pseudodylib_dispose_string dispose_string;
    _dyld_pseudodylib_initialize initialize;
    _dyld_pseudodylib_deinitialize deinitialize;
    _dyld_pseudodylib_lookup_symbols lookup_symbols;
    _dyld_pseudodylib_lookup_address lookup_address;
    _dyld_pseudodylib_find_unwind_sections find_unwind_sections;
    _dyld_pseudodylib_loadable_at_path loadable_at_path;
};

struct _dyld_pseudodylib_callbacks_v3 {
    uintptr_t version;
    _dyld_pseudodylib_dispose_string dispose_string;
    _dyld_pseudodylib_initialize initialize;
    _dyld_pseudodylib_deinitialize deinitialize;
    _dyld_pseudodylib_lookup_symbols lookup_symbols;
    _dyld_pseudodylib_lookup_address lookup_address;
    _dyld_pseudodylib_find_unwind_sections find_unwind_sections;
    _dyld_pseudodylib_loadable_at_path loadable_at_path;
    _dyld_pseudodylib_finalize_requested_symbols finalize_requested_symbols;
};

typedef struct _dyld_pseudodylib_callbacks_opaque* _dyld_pseudodylib_callbacks_handle;
typedef struct _dyld_pseudodylib_opaque* _dyld_pseudodylib_handle;

//
// The implementation of all dyld load/unload API's must hold a global lock
// so that the next load/unload does start until the current is complete.
// This lock is recursive so that initializers can call dlopen().
// This is done using the macros DYLD_LOCK_THIS_BLOCK.
// Example:
//
//  void dyld_load_api() {
//        DYLD_LOAD_LOCK_THIS_BLOCK;
//        // free to do stuff here
//        // that accesses dyld internal data structures
//    }
//
//

#define DYLD_LOAD_LOCK_THIS_BLOCK            RecursiveAutoLock _dyld_load_lock;

namespace dyld3 {

class __attribute__((visibility("hidden"))) RecursiveAutoLock
{
public:
    RecursiveAutoLock() {
        pthread_mutex_lock(&_sMutex);
    }
    ~RecursiveAutoLock() {
        pthread_mutex_unlock(&_sMutex);
    }
private:
    static pthread_mutex_t _sMutex;
};




uint32_t _dyld_image_count() TEMP_HIDDEN;

const mach_header* _dyld_get_image_header(uint32_t imageIndex) TEMP_HIDDEN;

intptr_t _dyld_get_image_slide(const mach_header* mh) TEMP_HIDDEN;

intptr_t _dyld_get_image_vmaddr_slide(uint32_t imageIndex) TEMP_HIDDEN;

const char* _dyld_get_image_name(uint32_t imageIndex) TEMP_HIDDEN;

int32_t NSVersionOfLinkTimeLibrary(const char* libraryName) TEMP_HIDDEN;

int32_t NSVersionOfRunTimeLibrary(const char* libraryName) TEMP_HIDDEN;

uint32_t dyld_get_program_sdk_watch_os_version() TEMP_HIDDEN;
uint32_t dyld_get_program_min_watch_os_version() TEMP_HIDDEN;

uint32_t dyld_get_program_sdk_bridge_os_version() TEMP_HIDDEN;
uint32_t dyld_get_program_min_bridge_os_version() TEMP_HIDDEN;


uint32_t dyld_get_sdk_version(const mach_header* mh) TEMP_HIDDEN;


uint32_t dyld_get_program_sdk_version() TEMP_HIDDEN;
uint32_t dyld_get_min_os_version(const mach_header* mh) TEMP_HIDDEN;

uint32_t dyld_get_program_min_os_version() TEMP_HIDDEN;

dyld_platform_t dyld_get_active_platform(void) TEMP_HIDDEN;
dyld_platform_t dyld_get_platform_of_image(const mach_header* mh) TEMP_HIDDEN;
void _dyld_call_dlsym_notifier(const char* symbolName) TEMP_HIDDEN;
dyld_platform_t dyld_get_base_platform(dyld_platform_t platform) TEMP_HIDDEN;
bool dyld_is_simulator_platform(dyld_platform_t platform) TEMP_HIDDEN;
bool dyld_sdk_at_least(const struct mach_header* mh, dyld_build_version_t version) TEMP_HIDDEN;
bool dyld_minos_at_least(const struct mach_header* mh, dyld_build_version_t version) TEMP_HIDDEN;
bool dyld_program_sdk_at_least(dyld_build_version_t version) TEMP_HIDDEN;
bool dyld_program_minos_at_least(dyld_build_version_t version) TEMP_HIDDEN;
void dyld_get_image_versions(const struct mach_header* mh, void (^callback)(dyld_platform_t platform, uint32_t sdk_version, uint32_t min_version)) TEMP_HIDDEN;

bool _dyld_get_image_uuid(const mach_header* mh, uuid_t uuid) TEMP_HIDDEN;

int _NSGetExecutablePath(char* buf, uint32_t* bufsize) TEMP_HIDDEN;

void _dyld_register_func_for_add_image(void (*func)(const mach_header *mh, intptr_t vmaddr_slide)) TEMP_HIDDEN;

void _dyld_register_func_for_remove_image(void (*func)(const mach_header *mh, intptr_t vmaddr_slide)) TEMP_HIDDEN;

void _dyld_objc_notify_register(_dyld_objc_notify_mapped    mapped,
                                _dyld_objc_notify_init      init,
                                _dyld_objc_notify_unmapped  unmapped) TEMP_HIDDEN;

const mach_header* dyld_image_header_containing_address(const void* addr) TEMP_HIDDEN;

const mach_header* _dyld_get_image_header_containing_address(const void* address) TEMP_HIDDEN;

bool _dyld_image_containing_address(const void* address) TEMP_HIDDEN;

const char* dyld_image_path_containing_address(const void* addr) TEMP_HIDDEN;

bool _dyld_is_memory_immutable(const void* addr, size_t length) TEMP_HIDDEN;


int dladdr(const void* addr, Dl_info* info) TEMP_HIDDEN;

char* dlerror() TEMP_HIDDEN;

int dlclose(void* handle) TEMP_HIDDEN;

void* dlopen_internal(const char* path, int mode, void* callerAddress) TEMP_HIDDEN;

bool dlopen_preflight_internal(const char* path) TEMP_HIDDEN;

void* dlsym_internal(void* handle, const char* symbolName, void* callerAddress) TEMP_HIDDEN;

const struct dyld_all_image_infos* _dyld_get_all_image_infos() TEMP_HIDDEN;

bool dyld_shared_cache_some_image_overridden() TEMP_HIDDEN;

bool _dyld_get_shared_cache_uuid(uuid_t uuid) TEMP_HIDDEN;

const void* _dyld_get_shared_cache_range(size_t* length) TEMP_HIDDEN;

bool _dyld_shared_cache_optimized() TEMP_HIDDEN;

bool _dyld_shared_cache_is_locally_built() TEMP_HIDDEN;
    
bool dyld_need_closure(const char* execPath, const char* tempDir) TEMP_HIDDEN;

void _dyld_images_for_addresses(unsigned count, const void* addresses[], struct dyld_image_uuid_offset infos[]) TEMP_HIDDEN;

void _dyld_register_for_image_loads(void (*func)(const mach_header* mh, const char* path, bool unloadable)) TEMP_HIDDEN;

void _dyld_register_for_bulk_image_loads(void (*func)(unsigned imageCount, const struct mach_header* mhs[], const char* paths[])) TEMP_HIDDEN;

bool _dyld_find_unwind_sections(void* addr, dyld_unwind_sections* info) TEMP_HIDDEN;

bool dyld_process_is_restricted() TEMP_HIDDEN;

const char* dyld_shared_cache_file_path() TEMP_HIDDEN;

bool dyld_has_inserted_or_interposing_libraries() TEMP_HIDDEN;

void dyld_dynamic_interpose(const mach_header* mh, const dyld_interpose_tuple array[], size_t count) TEMP_HIDDEN;

int dyld_shared_cache_find_iterate_text(const uuid_t cacheUuid, const char* extraSearchDirs[], void (^callback)(const dyld_shared_cache_dylib_text_info* info)) TEMP_HIDDEN;

int dyld_shared_cache_iterate_text(const uuid_t cacheUuid, void (^callback)(const dyld_shared_cache_dylib_text_info* info)) TEMP_HIDDEN;

void _dyld_atfork_prepare() TEMP_HIDDEN;
void _dyld_atfork_parent() TEMP_HIDDEN;
void _dyld_fork_child() TEMP_HIDDEN;

void _dyld_missing_symbol_abort() TEMP_HIDDEN;

const char* _dyld_get_objc_selector(const char* selName) TEMP_HIDDEN;

void _dyld_for_each_objc_class(const char* className,
                               void (^callback)(void* classPtr, bool isLoaded, bool* stop)) TEMP_HIDDEN;

void _dyld_for_each_objc_protocol(const char* protocolName,
                                  void (^callback)(void* protocolPtr, bool isLoaded, bool* stop)) TEMP_HIDDEN;

const struct mach_header* _dyld_get_prog_image_header() TEMP_HIDDEN;
const struct mach_header* _dyld_get_dlopen_image_header(void* handle) TEMP_HIDDEN;
uint64_t dyld_get_program_sdk_version_token() TEMP_HIDDEN;
uint64_t dyld_get_program_minos_version_token() TEMP_HIDDEN;
dyld_platform_t dyld_version_token_get_platform(uint64_t token) TEMP_HIDDEN;
bool dyld_version_token_at_least(uint64_t token, dyld_build_version_t version) TEMP_HIDDEN;
uint32_t _dyld_launch_mode() TEMP_HIDDEN;
bool _dyld_has_fix_for_radar(const char* rdar) TEMP_HIDDEN;
uint32_t _dyld_swift_optimizations_version() TEMP_HIDDEN;
void _dyld_stack_range(const void** stack_bottom, const void** stack_top) TEMP_HIDDEN;
void _dyld_for_each_prewarming_range(void (*callback)(const void* base, size_t size)) TEMP_HIDDEN;
void _dyld_call_with_writable_tpro_memory(void (*func)(void*), void* ctx) TEMP_HIDDEN;
const char* _dyld_shared_cache_real_path(const char* path) TEMP_HIDDEN;
void _dyld_dlopen_atfork_prepare() TEMP_HIDDEN;
void _dyld_dlopen_atfork_parent() TEMP_HIDDEN;
void _dyld_dlopen_atfork_child() TEMP_HIDDEN;
bool _dyld_dlsym_blocked() TEMP_HIDDEN;
void _dyld_register_dlsym_notifier(void (*callback)(const char* symbolName)) TEMP_HIDDEN;
bool _dyld_is_objc_constant(DyldObjCConstantKind kind, const void* addr) TEMP_HIDDEN;
uint32_t _dyld_objc_class_count() TEMP_HIDDEN;
bool _dyld_objc_uses_large_shared_cache() TEMP_HIDDEN;
void _dyld_visit_objc_classes(void (^callback)(const void* classPtr)) TEMP_HIDDEN;
bool _dyld_is_preoptimized_objc_image_loaded(uint16_t imageID) TEMP_HIDDEN;
void* _dyld_for_objc_header_opt_rw() TEMP_HIDDEN;
const void* _dyld_for_objc_header_opt_ro() TEMP_HIDDEN;
const void* _dyld_get_swift_prespecialized_data() TEMP_HIDDEN;
bool _dyld_has_preoptimized_swift_protocol_conformances(const struct mach_header* mh) TEMP_HIDDEN;
struct _dyld_protocol_conformance_result _dyld_find_protocol_conformance(const void* protocolDescriptor,
                                                                         const void* metadataType,
                                                                         const void* typeDescriptor) TEMP_HIDDEN;
struct _dyld_protocol_conformance_result _dyld_find_foreign_type_protocol_conformance(const void* protocol,
                                                                                      const char* foreignTypeIdentityStart,
                                                                                      size_t foreignTypeIdentityLength) TEMP_HIDDEN;
struct _dyld_protocol_conformance_result _dyld_find_protocol_conformance_on_disk(const void* protocolDescriptor,
                                                                                 const void* metadataType,
                                                                                 const void* typeDescriptor,
                                                                                 uint32_t flags) TEMP_HIDDEN;
struct _dyld_protocol_conformance_result _dyld_find_foreign_type_protocol_conformance_on_disk(const void* protocol,
                                                                                              const char* foreignTypeIdentityStart,
                                                                                              size_t foreignTypeIdentityLength,
                                                                                              uint32_t flags) TEMP_HIDDEN;
const void* _dyld_find_pointer_hash_table_entry(const void* table,
                                                const void* key1,
                                                size_t restKeysCount,
                                                const void** restKeys) TEMP_HIDDEN;
struct _dyld_section_info_result _dyld_lookup_section_info(const struct mach_header* mh,
                                                           _dyld_section_location_info_t locationHandle,
                                                           _dyld_section_location_kind kind) TEMP_HIDDEN;
void _dyld_objc_register_callbacks(const struct _dyld_objc_callbacks* callbacks) TEMP_HIDDEN;
bool _dyld_is_pseudodylib(void* handle) TEMP_HIDDEN;
_dyld_pseudodylib_callbacks_handle _dyld_pseudodylib_register_callbacks(const struct _dyld_pseudodylib_callbacks* callbacks) TEMP_HIDDEN;
void _dyld_pseudodylib_deregister_callbacks(_dyld_pseudodylib_callbacks_handle callbacks_handle) TEMP_HIDDEN;
_dyld_pseudodylib_handle _dyld_pseudodylib_register(void* addr, size_t size, _dyld_pseudodylib_callbacks_handle callbacks_handle, void* context) TEMP_HIDDEN;
void _dyld_pseudodylib_deregister(_dyld_pseudodylib_handle pd_handle) TEMP_HIDDEN;
bool dyld_shared_cache_for_each_subcache4Rosetta(void* cache, void (^callback)(void* subcache)) TEMP_HIDDEN;
void* dyld_shared_subcache_get_info4Rosetta(void* subcache, void* info) TEMP_HIDDEN;

// only in macOS and deprecated 
#if __MAC_OS_X_VERSION_MIN_REQUIRED
NSObjectFileImageReturnCode NSCreateObjectFileImageFromFile(const char* pathName, NSObjectFileImage *objectFileImage) TEMP_HIDDEN;
NSObjectFileImageReturnCode NSCreateObjectFileImageFromMemory(const void *address, size_t size, NSObjectFileImage *objectFileImage) TEMP_HIDDEN;
bool NSDestroyObjectFileImage(NSObjectFileImage objectFileImage) TEMP_HIDDEN;
uint32_t NSSymbolDefinitionCountInObjectFileImage(NSObjectFileImage objectFileImage) TEMP_HIDDEN;
const char*  NSSymbolDefinitionNameInObjectFileImage(NSObjectFileImage objectFileImage, uint32_t ordinal) TEMP_HIDDEN;
uint32_t NSSymbolReferenceCountInObjectFileImage(NSObjectFileImage objectFileImage) TEMP_HIDDEN;
const char*  NSSymbolReferenceNameInObjectFileImage(NSObjectFileImage objectFileImage, uint32_t ordinal, bool *tentative_definition) TEMP_HIDDEN;
bool NSIsSymbolDefinedInObjectFileImage(NSObjectFileImage objectFileImage, const char* symbolName) TEMP_HIDDEN;
void* NSGetSectionDataInObjectFileImage(NSObjectFileImage objectFileImage, const char* segmentName, const char* sectionName, size_t *size) TEMP_HIDDEN;
const char* NSNameOfModule(NSModule m) TEMP_HIDDEN;
const char* NSLibraryNameForModule(NSModule m) TEMP_HIDDEN;
NSModule NSLinkModule(NSObjectFileImage objectFileImage, const char* moduleName, uint32_t options) TEMP_HIDDEN;
bool NSUnLinkModule(NSModule module, uint32_t options) TEMP_HIDDEN;
bool NSIsSymbolNameDefined(const char* symbolName) TEMP_HIDDEN;
bool NSIsSymbolNameDefinedWithHint(const char* symbolName, const char* libraryNameHint) TEMP_HIDDEN;
bool NSIsSymbolNameDefinedInImage(const struct mach_header* image, const char* symbolName) TEMP_HIDDEN;
NSSymbol NSLookupAndBindSymbol(const char* symbolName) TEMP_HIDDEN;
NSSymbol NSLookupAndBindSymbolWithHint(const char* symbolName, const char* libraryNameHint) TEMP_HIDDEN;
NSSymbol NSLookupSymbolInModule(NSModule module, const char* symbolName) TEMP_HIDDEN;
NSSymbol NSLookupSymbolInImage(const struct mach_header* image, const char* symbolName, uint32_t options) TEMP_HIDDEN;
const char*  NSNameOfSymbol(NSSymbol symbol) TEMP_HIDDEN;
void* NSAddressOfSymbol(NSSymbol symbol) TEMP_HIDDEN;
NSModule NSModuleForSymbol(NSSymbol symbol) TEMP_HIDDEN;
void NSLinkEditError(NSLinkEditErrors *c, int *errorNumber, const char** fileName, const char** errorString) TEMP_HIDDEN;
bool  NSAddLibrary(const char* pathName) TEMP_HIDDEN;
bool NSAddLibraryWithSearching(const char* pathName) TEMP_HIDDEN;
const struct mach_header* NSAddImage(const char* image_name, uint32_t options) TEMP_HIDDEN;
void NSInstallLinkEditErrorHandlers(const NSLinkEditErrorHandlers *handlers) TEMP_HIDDEN;
bool _dyld_present(void) TEMP_HIDDEN;
bool _dyld_launched_prebound(void)   TEMP_HIDDEN;
bool _dyld_all_twolevel_modules_prebound(void) TEMP_HIDDEN;
bool _dyld_bind_fully_image_containing_address(const void* address)  TEMP_HIDDEN;
bool _dyld_image_containing_address(const void* address) TEMP_HIDDEN;
void _dyld_lookup_and_bind(const char* symbol_name, void **address, NSModule* module) TEMP_HIDDEN;
void _dyld_lookup_and_bind_with_hint(const char* symbol_name, const char* library_name_hint, void** address, NSModule* module) TEMP_HIDDEN;
void _dyld_lookup_and_bind_fully(const char* symbol_name, void** address, NSModule* module) TEMP_HIDDEN;
const struct mach_header*  _dyld_get_image_header_containing_address(const void* address) TEMP_HIDDEN;
#endif

} // namespace dyld3

#endif // __DYLD_APIS_H__


