// SPDX-License-Identifier: MPL-2.0
// C shims for dual-arch os Swift overlay (arm64 + x86_64).

#include <os/lock.h>
#include <os/log.h>
#include <stdint.h>

char _swift_FORCE_LOAD_$_swiftCompatibility56 = 0;
char _swift_FORCE_LOAD_$_swiftCompatibilityConcurrency = 0;
char _swift_FORCE_LOAD_$_swiftCompatibilityPacks = 0;
char _swift_FORCE_LOAD_$_swiftCoreFoundation = 0;
char _swift_FORCE_LOAD_$_swiftDarwin = 0;
char _swift_FORCE_LOAD_$_swiftDispatch = 0;
char _swift_FORCE_LOAD_$_swiftFoundation = 0;
char _swift_FORCE_LOAD_$_swiftIOKit = 0;
char _swift_FORCE_LOAD_$_swiftObjectiveC = 0;
char _swift_FORCE_LOAD_$_swiftXPC = 0;
char _swift_FORCE_LOAD_$_swift_Builtin_float = 0;
char _swift_FORCE_LOAD_$_swiftos = 0;

os_log_t eden_os_log_default(void) {
    return OS_LOG_DEFAULT;
}

void eden_swift_os_log_emit(os_log_t log, os_log_type_t type, const char *msg) {
    if (!log) {
        log = OS_LOG_DEFAULT;
    }
    if (!msg) {
        msg = "";
    }
    os_log_with_type(log, type, "%{public}s", msg);
}
