/*
 * libsystem_sandbox: see sandbox.h.  No sandbox is enforced on ravynOS, so a
 * check reports that the operation is allowed (0) for every process.
 */
#include "sandbox.h"

const enum sandbox_filter_type SANDBOX_CHECK_NO_REPORT = (enum sandbox_filter_type)0x40000000;
const enum sandbox_filter_type SANDBOX_CHECK_CANONICAL = (enum sandbox_filter_type)0x20000000;

int
sandbox_check(pid_t pid, const char *operation, enum sandbox_filter_type type, ...)
{
	(void)pid; (void)operation; (void)type;
	return 0;
}

int
sandbox_check_by_audit_token(audit_token_t token, const char *operation,
    enum sandbox_filter_type type, ...)
{
	(void)token; (void)operation; (void)type;
	return 0;
}
