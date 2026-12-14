/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C60: responsibility_* exports of libquarantine (host .tbd 78 symbols;
 * the 29 responsibility_* are the missing set). Eden tracks no
 * responsibility identity: queries answer the host's no-identity results
 * for an unsandboxed process (host probes, tools/tests/C60-probe.c).
 * Identity getters are NULL-safe supersets (the host crashes on NULL).
 */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/types.h>
#include <unistd.h>
#include <mach/message.h>

static int
c60_alive(pid_t pid)
{
	if (pid == 0 || pid == getpid())
		return 1;
	if (pid < 0)
		return 0;
	return kill(pid, 0) == 0 || errno != ESRCH;
}

void *
responsibility_init(void)
{
	return (void *)-1;	/* host probe: sentinel when no identity */
}

void
responsibility_identity_release(void *identity)
{
	(void)identity;
}

const char *
responsibility_identity_get_binary_path(void *identity)
{
	(void)identity;
	return NULL;
}

const char *
responsibility_identity_get_binary_signing_id(void *identity)
{
	(void)identity;
	return NULL;
}

const char *
responsibility_identity_get_binary_team_id(void *identity)
{
	(void)identity;
	return NULL;
}

const char *
responsibility_identity_get_hosted_path(void *identity)
{
	(void)identity;
	return NULL;
}

const char *
responsibility_identity_get_hosted_team_id(void *identity)
{
	(void)identity;
	return NULL;
}

const char *
responsibility_identity_get_persistent_identifier(void *identity)
{
	(void)identity;
	return NULL;
}

const char *
responsibility_identity_get_user_uuid(void *identity)
{
	(void)identity;
	return NULL;
}

const void *
responsibility_identity_get_binary_entitlement_data(void *identity)
{
	(void)identity;
	return NULL;
}

int
responsibility_identity_get_binary_is_platform(void *identity)
{
	(void)identity;
	return 0;
}

int
responsibility_identity_get_platform(void *identity)
{
	(void)identity;
	return 0;
}

int
responsibility_identity_get_sdk(void *identity)
{
	(void)identity;
	return 0;
}

uint32_t
responsibility_identity_get_csflags(void *identity)
{
	(void)identity;
	return 0;
}

uint64_t
responsibility_identity_get_binary_offset(void *identity)
{
	(void)identity;
	return 0;
}

int
responsibility_identity_open_binary_fd(void *identity)
{
	(void)identity;
	return -1;
}

int
responsibility_get_responsible_for_pid(pid_t pid, pid_t *responsible)
{
	(void)pid; (void)responsible;
	return -1;	/* out untouched (host probe) */
}

pid_t
responsibility_get_pid_responsible_for_pid(pid_t pid)
{
	if (pid == 0)
		return getpid();
	return c60_alive(pid) ? pid : -1;
}

uint64_t
responsibility_get_uniqueid_responsible_for_pid(pid_t pid)
{
	if (pid == 0)
		return (uint64_t)getpid();
	return c60_alive(pid) ? (uint64_t)(uint32_t)pid : UINT64_MAX;
}

int
responsibility_get_responsible_audit_token_for_audit_token(
    audit_token_t token, audit_token_t *responsible)
{
	(void)token; (void)responsible;
	return -1;
}

pid_t
responsibility_get_attribution_for_audittoken(audit_token_t token)
{
	(void)token;
	return 0;
}

int
responsibility_set_audittoken_responsible_for_caller(audit_token_t token)
{
	(void)token;
	return -1;
}

int
responsibility_set_audittoken_responsible_for_self(audit_token_t token)
{
	(void)token;
	return -1;
}

int
responsibility_set_caller_responsible_for_self(void)
{
	return -1;
}

int
responsibility_set_hosted_path(const char *path)
{
	(void)path;
	return -1;
}

int
responsibility_set_hosted_team_id(const char *team_id)
{
	(void)team_id;
	return -1;
}

int
responsibility_set_pid_responsible_for_pid(pid_t pid, pid_t responsible)
{
	(void)pid; (void)responsible;
	return -1;
}

int
responsibility_spawnattrs_setdisclaim(void *attrs, int disclaim)
{
	(void)attrs; (void)disclaim;
	errno = EINVAL;
	return EINVAL;	/* host probe: 22 */
}

int
responsibility_spawnattrs_getdisclaim(void *attrs, int *disclaim)
{
	(void)attrs; (void)disclaim;
	errno = EINVAL;
	return EINVAL;	/* host probe: 22, out untouched */
}
