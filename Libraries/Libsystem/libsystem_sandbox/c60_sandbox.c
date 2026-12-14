/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C60: remaining libsystem_sandbox exports (host .tbd 162 symbols, SDK
 * MacOSX.sdk usr/lib/system/libsystem_sandbox.tbd). Eden enforces no
 * sandbox (freedom policy): checks allow, container queries answer the
 * unsandboxed sentinel, extensions issue self-tokens that consume/release
 * accept. Semantics from host probes tools/tests/C60-probe.c (golden).
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include <mach/message.h>
#include "sandbox.h"

extern int rootless_check_trusted(const char *path);

/* kSandboxApp* data (host values read via dlsym, C60 probe). */
const char * const kSandboxAppBundleAnySigningId = NULL;
const char * const kSandboxAppBundlePlatformTeamId = "com.apple.platform";
const char * const kSandboxAppContainerAnySigningId = NULL;
const char * const kSandboxAppContainerPlatformTeamId = "com.apple.platform";

/* ---- token helpers --------------------------------------------------- */

static uint64_t
c60_hash(const char *s)
{
	uint64_t h = 1469598103934665603ULL;
	while (*s) {
		h ^= (unsigned char)*s++;
		h *= 1099511628211ULL;
	}
	return h;
}

static char *
c60_token(const char *cls, const char *path)
{
	char canon[PATH_MAX], *rp;
	uint64_t h1, h2;
	char *out;
	size_t cap;

	if (cls == NULL || path == NULL)
		return NULL;
	cap = strlen(cls) + PATH_MAX + 256;
	rp = realpath(path, canon);
	if (rp == NULL)
		strlcpy(canon, path, sizeof(canon));
	h1 = c60_hash(cls);
	h2 = c60_hash(canon) ^ h1;
	out = malloc(cap);
	if (out == NULL)
		return NULL;
	snprintf(out, cap, "0x%lx:%016llx%016llx%016llx%016llx;00;00000000;"
	    "00000000;00000000;%016llx;%s;01;0100000f;000000000520a74f;01;%s",
	    (unsigned long)(uintptr_t)out, (unsigned long long)h1,
	    (unsigned long long)h2, (unsigned long long)(h1 ^ h2),
	    (unsigned long long)(h2 + h1), (unsigned long long)h2, cls, canon);
	return out;
}

static int
c60_token_valid(const char *tok)
{
	if (tok == NULL)
		return 0;
	return strchr(tok, ':') != NULL && strchr(tok, ';') != NULL &&
	    strlen(tok) > 16;
}

/* ---- spawnattrs (1104-byte inline struct; host probe C68) -------------- */

struct c60_sbattrs {
	uint32_t zero;
	uint32_t size;
	uint32_t proflen;
	uint32_t contlen;
	char profile[64];
	char container[1024];
};

_Static_assert(sizeof(struct c60_sbattrs) == 1104, "spawnattrs size");

void *
sandbox_spawnattrs_init(void *attrs)
{
	struct c60_sbattrs *a = attrs;

	if (a == NULL)
		return NULL;
	a->zero = 0;
	a->size = 1104;
	a->proflen = 0;
	a->contlen = 0;
	a->profile[0] = '\0';
	a->container[0] = '\0';
	return attrs;
}

static int
c60_spawn_set(char *dst, uint32_t *lenp, const char *src, size_t cap)
{
	size_t n;

	if (src == NULL)
		return -1;
	n = strlen(src);
	if (n >= cap)
		return -1;	/* host: previous value preserved */
	memcpy(dst, src, n + 1);
	*lenp = (uint32_t)n;
	return 0;
}

int
sandbox_spawnattrs_setcontainer(void *attrs, const char *container)
{
	struct c60_sbattrs *a = attrs;

	if (a == NULL || container == NULL)
		return -1;
	return c60_spawn_set(a->container, &a->contlen, container,
	    sizeof(a->container));
}

int
sandbox_spawnattrs_getcontainer(void *attrs, char **out)
{
	struct c60_sbattrs *a = attrs;

	if (a == NULL)
		return -1;
	if (out != NULL)
		*out = a->container;
	return 0;
}

int
sandbox_spawnattrs_setprofilename(void *attrs, const char *profile)
{
	struct c60_sbattrs *a = attrs;

	if (a == NULL || profile == NULL)
		return -1;
	return c60_spawn_set(a->profile, &a->proflen, profile,
	    sizeof(a->profile));
}

int
sandbox_spawnattrs_getprofilename(void *attrs, char **out)
{
	struct c60_sbattrs *a = attrs;

	if (a == NULL)
		return -1;
	if (out != NULL)
		*out = a->profile;
	return 0;
}

/* ---- checks ----------------------------------------------------------- */

int
sandbox_builtin_query(const char *operation, enum sandbox_filter_type type, ...)
{
	(void)operation; (void)type;
	return 0;	/* host probe: 0 for every operation tested, incl. NULL */
}

int
sandbox_passthrough_access(const char *path, int flags)
{
	(void)flags;
	return path == NULL ? 0 : -1;
}

int
sandbox_check_bulk(audit_token_t token, const char * const *operations,
    unsigned count, int *results)
{
	(void)token; (void)operations; (void)results;
	if (count == 0) {
		errno = EINVAL;
		return -1;
	}
	return EINVAL;	/* host probe C68: 22, errno/results untouched */
}

int
sandbox_check_by_reference(void *reference, const char *operation,
    enum sandbox_filter_type type, ...)
{
	(void)reference; (void)operation; (void)type;
	return -1;
}

int
sandbox_check_by_uniqueid(uint64_t uniqueid, const char *operation,
    enum sandbox_filter_type type, ...)
{
	(void)uniqueid; (void)type;
	return operation == NULL ? 0 : 1;	/* host probe C68: type NONE */
}

int
sandbox_check_finder_automation_for_path(audit_token_t token,
    const char *path, uint64_t flags)
{
	(void)token; (void)path;
	if (flags != 0) {
		fprintf(stderr,
		    "sandbox_check_finder_automation_for_path: unsupported flags: %llu\n",
		    (unsigned long long)flags);
		signal(SIGABRT, SIG_DFL);
		raise(SIGABRT);
		abort();	/* host probe C68: aborts for flags != 0 */
	}
	return 0;
}

int
sandbox_check_message_filter_integer(audit_token_t token, const char *name,
    int64_t value)
{
	(void)token; (void)name; (void)value;
	return -1;	/* host probe: -1 for every probed shape */
}

int
sandbox_check_message_filter_string(audit_token_t token, const char *name,
    const char *value)
{
	(void)token; (void)name; (void)value;
	return -1;
}

int
sandbox_check_process_signal_target(audit_token_t token, pid_t target)
{
	(void)token; (void)target;
	return 1;	/* host probe C68: 1 for zero/self/dead tokens */
}

int
sandbox_check_self_signal_target(pid_t pid, audit_token_t token)
{
	(void)pid; (void)token;
	return -1;	/* host probe C68: -1 for (pid,token) shapes */
}

int
sandbox_check_storage_class(const char *path)
{
	(void)path;
	return -1;
}

int
sandbox_check_protected_app_container(const char *path)
{
	(void)path;
	return 1;	/* host probe: 1 for "/tmp" */
}

int
sandbox_check_with_attribution(audit_token_t token, const char *operation,
    enum sandbox_filter_type type, ...)
{
	extern int c60_op_known(const char *);
	(void)token; (void)type;
	return c60_op_known(operation) ? 1 : 0;
}

/* ---- container / proc queries ---------------------------------------- */

char *
sandbox_container_path_for_audit_token(audit_token_t token)
{
	(void)token;
	return (char *)-1;	/* host probe: unsandboxed sentinel */
}

int
sandbox_proc_getcontainer(audit_token_t token, pid_t pid, char **out)
{
	(void)token; (void)pid; (void)out;
	return -1;	/* host probe C68: -1, *out untouched */
}

int
sandbox_proc_getprofilename(audit_token_t token, pid_t pid, char **out)
{
	(void)token; (void)pid; (void)out;
	return -1;	/* host probe C68: -1, *out untouched */
}

int
sandbox_get_container_expected(audit_token_t token, char **out)
{
	(void)token;
	if (out != NULL)
		*out = NULL;
	return 0;	/* host probe C68: 0 and *out NULL */
}

int
sandbox_query_approval_policy_for_path(const char *path, uint64_t flags,
    int *out)
{
	(void)path; (void)flags; (void)out;
	return -1;
}

int
sandbox_query_user_intent_for_process_with_audit_token(audit_token_t token)
{
	(void)token;
	return -1;
}

int
sandbox_requests_integrity_protection_for_preference_domain(const char *domain)
{
	(void)domain;
	return 0;
}

int
sandbox_init_from_pid(pid_t pid)
{
	(void)pid;
	return -1;
}

int
sandbox_apply_bytecode(const void *bytecode, size_t length)
{
	if (bytecode == NULL)
		return -1;
	(void)length;
	return 0;	/* FREEDOM: accepted, nothing is enforced */
}

void
_sandbox_enter_notify_libxpc(void)
{
}

/* ---- message filter / references -------------------------------------- */

int
sandbox_message_filter_query(const char *name, void **out)
{
	(void)name; (void)out;
	return 0;	/* host probe C68: 0, *out untouched, even NULL name */
}

void
sandbox_message_filter_release(void *filter)
{
	(void)filter;
}

void *
sandbox_message_filter_retain(void *filter)
{
	return filter;
}

void *
sandbox_reference_retain_by_audit_token(audit_token_t token)
{
	(void)token;
	return (void *)-1;
}

void
sandbox_reference_release(void *reference)
{
	(void)reference;
}

/* ---- extension issue --------------------------------------------------- */

char *
sandbox_extension_issue_file(const char *extension, const char *path,
    uint64_t flags)
{
	(void)flags;
	return c60_token(extension, path);
}

char *
sandbox_extension_issue_file_to_process(const char *extension,
    const char *path, uint64_t flags, audit_token_t target)
{
	(void)flags; (void)target;
	return c60_token(extension, path);
}

char *
sandbox_extension_issue_file_to_process_by_pid(const char *extension,
    const char *path, uint64_t flags, pid_t pid)
{
	(void)flags; (void)pid;
	return c60_token(extension, path);
}

char *
sandbox_extension_issue_generic(const char *extension, uint64_t flags,
    const void *data)
{
	(void)flags; (void)data;
	if (extension == NULL)
		return NULL;
	return c60_token(extension, "/");
}

char *
sandbox_extension_issue_generic_to_process(const char *extension,
    uint64_t flags, const void *data, audit_token_t target)
{
	(void)target;
	return sandbox_extension_issue_generic(extension, flags, data);
}

char *
sandbox_extension_issue_generic_to_process_by_pid(const char *extension,
    uint64_t flags, const void *data, pid_t pid)
{
	(void)pid;
	return sandbox_extension_issue_generic(extension, flags, data);
}

char *
sandbox_extension_issue_iokit_registry_entry_class(const char *extension,
    const char *iokit_class, uint64_t flags)
{
	(void)flags;
	return c60_token(extension, iokit_class);
}

char *
sandbox_extension_issue_iokit_registry_entry_class_to_process(
    const char *extension, const char *iokit_class, uint64_t flags,
    audit_token_t target)
{
	(void)target;
	return sandbox_extension_issue_iokit_registry_entry_class(extension,
	    iokit_class, flags);
}

char *
sandbox_extension_issue_iokit_registry_entry_class_to_process_by_pid(
    const char *extension, const char *iokit_class, uint64_t flags, pid_t pid)
{
	(void)pid;
	return sandbox_extension_issue_iokit_registry_entry_class(extension,
	    iokit_class, flags);
}

char *
sandbox_extension_issue_mach(const char *extension, const char *mach_name,
    uint64_t flags)
{
	(void)flags;
	return c60_token(extension, mach_name);
}

char *
sandbox_extension_issue_mach_to_process(const char *extension,
    const char *mach_name, uint64_t flags, audit_token_t target)
{
	(void)target;
	return sandbox_extension_issue_mach(extension, mach_name, flags);
}

char *
sandbox_extension_issue_mach_to_process_by_pid(const char *extension,
    const char *mach_name, uint64_t flags, pid_t pid)
{
	(void)pid;
	return sandbox_extension_issue_mach(extension, mach_name, flags);
}

char *
sandbox_extension_issue_related_file_to_process(const char *extension,
    const char *path, uint64_t flags, audit_token_t target)
{
	(void)flags; (void)target;
	return c60_token(extension, path);
}

void *
sandbox_issue_fs_extension(const char *extension, const char *path,
    uint64_t flags)
{
	(void)flags;
	return c60_token(extension, path);
}

void *
sandbox_issue_mach_extension(const char *extension, const char *name,
    uint64_t flags)
{
	(void)flags;
	return c60_token(extension, name);
}

/* ---- extension consume/release ---------------------------------------- */

int
sandbox_consume_extension(const char *token)
{
	return c60_token_valid(token) ? 0 : -1;
}

int
sandbox_consume_fs_extension(const char *token)
{
	return c60_token_valid(token) ? 0 : -1;
}

int
sandbox_consume_mach_extension(const char *token)
{
	return c60_token_valid(token) ? 0 : -1;
}

int
sandbox_extension_release(const char *token)
{
	(void)token;
	return 0;	/* host probe: issued and bogus tokens both 0 */
}

int
sandbox_extension_reap(const char *token)
{
	(void)token;
	return 0;
}

int
sandbox_extension_release_file(const char *token)
{
	(void)token;
	return 0;
}

int
sandbox_extension_release_and_detect_last_reference(const char *token, int *out)
{
	(void)token;
	if (out != NULL)
		*(char *)out = 0;	/* host probe: low byte zeroed */
	return 0;
}

int
sandbox_extension_update_file(const char *token, const char *path, uint64_t flags)
{
	(void)token; (void)path; (void)flags;
	return 0;
}

int
sandbox_extension_update_file_by_fileid(const char *token, uint64_t fileid,
    uint64_t flags)
{
	(void)token; (void)fileid; (void)flags;
	return 0;
}

void
sandbox_release_fs_extension(void *extension)
{
	(void)extension;
}

/* ---- register / container-path setters -------------------------------- */

int
sandbox_register_app_bundle(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_register_app_bundle_exception(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_register_app_bundle_package_exception(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_register_app_container(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_register_app_container_exception(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_register_app_container_package_exception(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_register_bastion_profile(const char *profile)
{
	(void)profile;
	return -1;
}

int
sandbox_register_disk_image_backing_store(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_register_sync_root(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_unregister_disk_image_backing_store(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_unregister_app_bundle(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_unregister_app_container(const char *path)
{
	(void)path;
	return 1;
}

int
sandbox_unregister_bastion_profile(const char *profile)
{
	(void)profile;
	return -1;
}

int
sandbox_set_container_path_for_application_group(const char *group,
    const char *path)
{
	(void)group; (void)path;
	return -1;
}

int
sandbox_set_container_path_for_application_group_with_persona(const char *group,
    const char *path, int persona)
{
	(void)group; (void)path; (void)persona;
	return -1;
}

int
sandbox_set_container_path_for_audit_token(audit_token_t token,
    const char *path)
{
	(void)token; (void)path;
	return -1;
}

int
sandbox_set_container_path_for_signing_id(const char *signing_id,
    const char *path)
{
	(void)signing_id; (void)path;
	return -1;
}

int
sandbox_set_container_path_for_signing_id_with_persona(const char *signing_id,
    const char *path, int persona)
{
	(void)signing_id; (void)path; (void)persona;
	return -1;
}

/* ---- state flags / misc ------------------------------------------------ */

int
sandbox_enable_local_state_flag(const char *name)
{
	(void)name;
	return 0;
}

int
sandbox_enable_root_translation(const char *path)
{
	(void)path;
	return -1;
}

int
sandbox_enable_state_flag(const char *name, const char *value)
{
	(void)name; (void)value;
	return 0;
}

int
sandbox_suspend(pid_t pid)
{
	(void)pid;
	return -1;
}

int
sandbox_unsuspend(void)
{
	return 0;
}

int
_sandbox_in_a_container(void)
{
	return 0;
}

int
_sandbox_register_app_bundle_0(const char *path)
{
	(void)path;
	return 1;
}

int
_sandbox_register_app_bundle_1(const char *path)
{
	(void)path;
	return 1;
}

char *
_amkrtemp(char *template)
{
	static unsigned counter;
	size_t len;
	char *x;

	if (template == NULL)
		return NULL;
	len = strlen(template);
	x = template + len;
	while (x > template && x[-1] == 'X')
		x--;
	if (x == template + len)
		return template;
	snprintf(x, len - (size_t)(x - template) + 1, "%06x",
	    (unsigned)(counter++ & 0xffffff));
	return template;
}

/* ---- gpu bundles -------------------------------------------------------- */

int
gpu_bundle_find_trusted(const char *path, char **out)
{
	if (path == NULL || out == NULL)
		return -1;	/* host probe C68: *out untouched */
	*out = NULL;
	return 1;
}

int
gpu_bundle_is_path_trusted(const char *path)
{
	return rootless_check_trusted(path);
}

/* ---- rootless ----------------------------------------------------------- */

int
rootless_allows_task_for_pid(pid_t pid)
{
	(void)pid;
	return 1;	/* host probe: 1 for self, 0, -1 and nonexistent */
}

int
rootless_apply(const char *path)
{
	(void)path;
	return -1;
}

int
rootless_apply_internal(const char *path)
{
	(void)path;
	return -1;
}

int
rootless_apply_relative(const char *path)
{
	(void)path;
	return -1;
}

static int
c60_flag_existing(const char *path)
{
	struct stat sb;

	if (path == NULL)
		return -1;
	return stat(path, &sb) == 0 ? 1 : -1;
}

int
rootless_check_datavault_flag(const char *path)
{
	return c60_flag_existing(path);
}

int
rootless_check_restricted_flag(const char *path)
{
	return c60_flag_existing(path);
}

int
rootless_convert_to_datavault(const char *path)
{
	(void)path;
	errno = EPERM;
	return -1;
}

void
rootless_manifest_free(void *manifest)
{
	(void)manifest;
}

void *
rootless_manifest_parse(const char *path)
{
	(void)path;
	return NULL;
}

int
rootless_mkdir_datavault(const char *path, mode_t mode)
{
	return mkdir(path, mode);	/* FREEDOM: performs the mkdir */
}

int
rootless_mkdir_nounlink(const char *path, mode_t mode)
{
	return mkdir(path, mode);	/* FREEDOM: performs the mkdir */
}

int
rootless_preflight(const char *path, int flags)
{
	(void)flags;
	return path == NULL ? -1 : 0;	/* host probe C68: 0 for any path */
}

int
rootless_protected_volume_fd(int fd)
{
	char path[PATH_MAX];

	if (fcntl(fd, F_GETPATH, path) != 0)
		return -1;
	return 1;
}

int
rootless_register_trusted_storage_class(const char *name)
{
	(void)name;
	return 0;
}

int
rootless_remove_datavault_in_favor_of_static_storage_class(const char *name)
{
	(void)name;
	return -1;
}

int
rootless_remove_restricted_in_favor_of_static_storage_class(const char *name)
{
	(void)name;
	return -1;
}

int
rootless_suspend(pid_t pid)
{
	(void)pid;
	return 0;
}

int
rootless_trusted_by_self_token(audit_token_t token)
{
	(void)token;
	return INT_MIN;	/* host probe C68: INT_MIN for every shape */
}

int
rootless_verify_trusted_by_self_token(audit_token_t token)
{
	(void)token;
	return 1;	/* host probe C68: 1 when called with no arguments */
}
