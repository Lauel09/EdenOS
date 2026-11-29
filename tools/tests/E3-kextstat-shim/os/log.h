/* Build-time-only shim for the ravynOS SDK's os/log.h.
 *
 * The SDK copy starts with `#include_next <os/log.h>`; under the cross sysroot
 * there is no next header, so os_log_t is undefined and Apple's
 * Kernel/kext_tools/kext_tools_util.h cannot be parsed.  kextstat needs only
 * the opaque type for the `get_signpost_log()` declaration.  This shim is NOT
 * installed into the guest and does not change any Apple source.  The SDK
 * header defect is a cross-lane request (E3 handoff).
 */
#ifndef E3_OS_LOG_SHIM_H
#define E3_OS_LOG_SHIM_H
typedef struct os_log_s *os_log_t;
#endif
