/*
 * libsystem_sandbox: see sandbox.h.  No sandbox is enforced on ravynOS, so a
 * check reports that the operation is allowed (0) for every process.
 * Host probe (C60): unknown operations fail EINVAL, dead pids return 1.
 */
#include "sandbox.h"
#include <dlfcn.h>
#include <errno.h>
#include <stdatomic.h>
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

/*
 * Applied-profile state. The source-profile path (sandbox_init* in
 * d7_rootless.c) marks this flag through wrappers below; the compiled-profile
 * path (sandbox_apply in libsandbox.1.dylib) is queried lazily so a process
 * that never loaded libsandbox stays unsandboxed (host value 0).
 */
static _Atomic int self_sandbox_applied;

extern int d7_rootless_sandbox_init_with_parameters(const char *profile,
    uint64_t flags, const char * const parameters[], char **errorbuf);
extern int d7_rootless_sandbox_init(const char *profile, uint64_t flags,
    char **errorbuf);

static void
sandbox_mark_self_applied(void)
{
	atomic_store_explicit(&self_sandbox_applied, 1, memory_order_release);
}

int
sandbox_init_with_parameters(const char *profile, uint64_t flags,
    const char * const parameters[], char **errorbuf)
{
	int rc = d7_rootless_sandbox_init_with_parameters(profile, flags,
	    parameters, errorbuf);
	if (rc == 0)
		sandbox_mark_self_applied();
	return rc;
}

int
sandbox_init(const char *profile, uint64_t flags, char **errorbuf)
{
	int rc = d7_rootless_sandbox_init(profile, flags, errorbuf);
	if (rc == 0)
		sandbox_mark_self_applied();
	return rc;
}

static int
sandbox_self_applied(void)
{
	typedef int (*applied_fn)(void);
	static applied_fn cached;
	applied_fn fn = __atomic_load_n(&cached, __ATOMIC_ACQUIRE);
	void *sym;

	if (atomic_load_explicit(&self_sandbox_applied, memory_order_acquire))
		return 1;
	if (fn != NULL)
		return fn();
	int saved_errno = errno;
	sym = dlsym(RTLD_DEFAULT, "eden_sandbox_is_applied");
	errno = saved_errno;
	if (sym == NULL)
		return 0;
	memcpy(&fn, &sym, sizeof(fn));
	__atomic_store_n(&cached, fn, __ATOMIC_RELEASE);
	return fn();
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
	/* Host probe: sandbox_check(self, NULL, 0) is 1 after an applied profile. */
	if (operation == NULL && pid != 0 && pid == getpid() &&
	    sandbox_self_applied())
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
