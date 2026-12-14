/*
 * sandbox.h — the libsystem_sandbox check API used by Apple daemons
 * (notifyd's sandbox_check_by_audit_token(), for one).
 *
 * ravynOS has no Sandbox.kext and applies no sandbox profiles, so every
 * process is unsandboxed and every check answers "allowed" (0).  That is the
 * true answer on this system, not a bypass: when a sandbox exists, these
 * must consult it.  Names and the exported SANDBOX_CHECK_* constants follow
 * the macOS libsystem_sandbox ABI.
 */
#ifndef _SANDBOX_H_
#define _SANDBOX_H_

#include <sys/cdefs.h>
#include <sys/types.h>
#include <mach/message.h>	/* audit_token_t */

__BEGIN_DECLS

enum sandbox_filter_type {
	SANDBOX_FILTER_NONE,
	SANDBOX_FILTER_PATH,
	SANDBOX_FILTER_GLOBAL_NAME,
	SANDBOX_FILTER_LOCAL_NAME,
	SANDBOX_FILTER_APPLEEVENT_DESTINATION,
	SANDBOX_FILTER_RIGHT_NAME,
	SANDBOX_FILTER_PREFERENCE_DOMAIN,
	SANDBOX_FILTER_KEXT_BUNDLE_ID,
	SANDBOX_FILTER_INFO_TYPE,
	SANDBOX_FILTER_NOTIFICATION,
};

/* Flags OR-ed into the filter type argument (exported data, as on macOS;
 * host exports are 64-bit values, see sandbox.c). */
extern const unsigned long long SANDBOX_CHECK_NO_REPORT;
extern const unsigned long long SANDBOX_CHECK_CANONICAL;

int sandbox_check(pid_t pid, const char *operation, enum sandbox_filter_type type, ...);
int sandbox_check_by_audit_token(audit_token_t token, const char *operation,
    enum sandbox_filter_type type, ...);

int sandbox_init(const char *profile, uint64_t flags, char **errorbuf);
int sandbox_init_with_parameters(const char *profile, uint64_t flags,
    const char * const parameters[], char **errorbuf);
void sandbox_free_error(char *errorbuf);

__END_DECLS

#endif /* _SANDBOX_H_ */
