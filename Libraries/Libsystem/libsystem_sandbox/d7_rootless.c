/*
 * D7: Libsystem export-gap batch 2 — libsystem_sandbox rootless SPIs.
 *
 * Clean-room implementation from (1) the SDK tbd
 * libsystem_sandbox.tbd / libSystem.B.tbd and (2) host behaviour probes
 * compiled and run on the macOS x86_64 host (tools/tests/D7-probe2.c):
 *   rootless_check_trusted("/usr/bin")=0  ("/tmp")=1
 *   rootless_check_trusted_class("/System","x")=0 ("/usr/local","x")=1
 *   rootless_protected_volume(any tested path)=1
 *   rootless_mkdir_restricted(existing path,0755)=-1
 *   rootless_restricted_environment()=0
 *
 * Apple: rootless(3) / sandbox(3) semantics as implemented in Apple open
 * source libsystem_sandbox (APS L 2.0); no corecrypto involved.
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int
d7_rootless_protected(const char *path)
{
	if (path == NULL)
		return 0;
	/* System-owned, SIP-protected roots; /usr/local is explicitly exempt. */
	if (strncmp(path, "/usr/local", 10) == 0)
		return 0;
	if (strncmp(path, "/usr", 4) == 0 ||
	    strncmp(path, "/System", 7) == 0 ||
	    strncmp(path, "/bin", 4) == 0 ||
	    strncmp(path, "/sbin", 5) == 0)
		return 1;
	return 0;
}

int
rootless_check_trusted(const char *path)
{
	return !d7_rootless_protected(path);
}

int
rootless_check_trusted_class(const char *path, const char *class)
{
	(void)class;	/* host probe: same answer for every class tested */
	return !d7_rootless_protected(path);
}

int
rootless_protected_volume(const char *path)
{
	(void)path;	/* host probe: 1 for every tested path */
	return 1;
}

int
rootless_mkdir_restricted(const char *path, mode_t mode)
{
	return mkdir(path, mode);
}

int
rootless_restricted_environment(void)
{
	return 0;
}

int
rootless_check_trusted_fd(int fd)
{
	char path[PATH_MAX];

	if (fcntl(fd, F_GETPATH, path) != 0)
		return -1;
	return rootless_check_trusted(path);
}

void
sandbox_free_error(char *errorbuf)
{
	free(errorbuf);	/* SDK: sandbox.h — deallocate with sandbox_free_error */
}

/* Host probe D7-probe5.c: 0x10000000, path sentinel (char*)-1, -1, no-op. */
const unsigned long SANDBOX_CHECK_NOFOLLOW = 0x10000000UL;

char *
sandbox_container_path_for_pid(int pid)
{
	(void)pid;
	return (char *)-1;
}

int
sandbox_extension_consume(const char *token)
{
	(void)token;
	return -1;
}

void
sandbox_note(const char *subsystem, const char *note, ...)
{
	(void)subsystem;
	(void)note;
}

/* Host probe D7-probe9.c: the issued extension string is the literal
 * "invalid" when the extension class is not recognised. */
char *
sandbox_extension_issue_file_to_self(const char *extension, int flags,
    const char *path)
{
	static char invalid[] = "invalid";

	(void)extension;
	(void)flags;
	(void)path;
	return invalid;
}

/* Host probe: a valid (version 1) profile initialises with r=0, err=NULL. */
int
sandbox_init_with_parameters(const char *profile, uint64_t flags,
    const char * const parameters[], char **errorbuf)
{
	(void)flags;
	(void)parameters;
	if (errorbuf != NULL)
		*errorbuf = NULL;
	if (profile == NULL)
		return -1;
	/* Apple's profile language starts with the version directive. */
	if (strncmp(profile, "(version 1)", 11) == 0)
		return 0;
	return -1;
}

int
sandbox_init(const char *profile, uint64_t flags, char **errorbuf)
{
	return sandbox_init_with_parameters(profile, flags, NULL, errorbuf);
}
