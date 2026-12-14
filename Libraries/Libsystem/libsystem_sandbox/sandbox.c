/*
 * libsystem_sandbox: see sandbox.h.  No sandbox is enforced on ravynOS, so a
 * check reports that the operation is allowed (0) for every process.
 * Host probe (C60): unknown operations fail EINVAL, dead pids return 1.
 */
#include "sandbox.h"
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

/* Host values are 64-bit (C60 data probe), not the 32-bit enum bits. */
const unsigned long long SANDBOX_CHECK_NO_REPORT = 0x2000000040000000ULL;
const unsigned long long SANDBOX_CHECK_CANONICAL = 0x1000000020000000ULL;

static const char *const c60_known_ops[] = {
	"file-read-data", "file-write-data", "file-write-create",
	"file-read-mmap-data", "file-write-mmap-data", "file-ioctl",
	"file-mmap", "file-read-link", "file-write-link",
	"network-outbound", "network-inbound", "network-outbound-server",
	"network-inbound-server", "mach-lookup", "mach-register",
	"mach-privileged-lookup", "process-fork", "process-exec-server",
	"syscall-unix", "syscall-mach", "syscall-settid",
	"iokit-open", "iokit-open-user-client", "iokit-connect",
	"ipc-message-receive", "ipc-message-send", "ipc-port-generate",
	"local-hostname", "system-network", "vnode-readlink",
	"device-file-read", "device-file-write", "file-test-existence",
	"directory-create", "file-create", "file-unlink-data",
	"file-rename-data", "file-chmod", "file-chown", "file-link",
	"file-lock", "file-mount", "file-read-metadata", "file-write-metadata",
	"file-set-time", "file-set-extattr", "file-get-extattr",
	"file-list-extattr", "file-remove-extattr", "file-setattrlist",
	"file-getattrlist", "file-getpath", "file-registry",
	"process-kill", "process-getid", "process-getinfo",
	"sysctl-read", "sysctl-write", "posix-shm-read", "posix-shm-write",
	"user-preference-read", "user-preference-write",
	"global-name-sysctl-read", "global-name-sysctl-write",
	"appleevent-send", "cs-transform", "gemstone-lookup",
	NULL,
};

__attribute__((visibility("hidden")))
int
c60_op_known(const char *operation)
{
	unsigned i;

	if (operation == NULL)
		return 1;	/* host probe: NULL operation checks allowed */
	for (i = 0; c60_known_ops[i] != NULL; i++) {
		if (strcmp(operation, c60_known_ops[i]) == 0)
			return 1;
	}
	return 0;
}

static int
c60_check_common(const char *operation)
{
	if (c60_op_known(operation))
		return 0;
	errno = EINVAL;
	return -1;
}

int
sandbox_check(pid_t pid, const char *operation, enum sandbox_filter_type type, ...)
{
	(void)type;
	if (pid < 0)
		return 1;
	if (pid != 0 && pid != getpid() && kill(pid, 0) != 0 &&
	    errno == ESRCH)
		return 1;
	return c60_check_common(operation);
}

int
sandbox_check_by_audit_token(audit_token_t token, const char *operation,
    enum sandbox_filter_type type, ...)
{
	(void)token; (void)type;
	return c60_check_common(operation);
}
