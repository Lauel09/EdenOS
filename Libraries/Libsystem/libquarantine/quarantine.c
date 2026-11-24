/* libquarantine: see quarantine.h. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <time.h>
#include <unistd.h>
#include "quarantine.h"

struct _qtn_proc {
	char *identifier;
	uint32_t flags;
};

qtn_proc_t
qtn_proc_alloc(void)
{
	return calloc(1, sizeof(struct _qtn_proc));
}

void
qtn_proc_free(qtn_proc_t qp)
{
	if (qp != NULL) {
		free(qp->identifier);
		free(qp);
	}
}

int
qtn_proc_set_identifier(qtn_proc_t qp, const char *bundle_id)
{
	char *s;

	if (qp == NULL)
		return EINVAL;
	s = bundle_id ? strdup(bundle_id) : NULL;
	if (bundle_id != NULL && s == NULL)
		return ENOMEM;
	free(qp->identifier);
	qp->identifier = s;
	return 0;
}

const char *
qtn_proc_get_identifier(qtn_proc_t qp)
{
	return qp ? qp->identifier : NULL;
}

int
qtn_proc_set_flags(qtn_proc_t qp, uint32_t flags)
{
	if (qp == NULL)
		return EINVAL;
	qp->flags = flags;
	return 0;
}

uint32_t
qtn_proc_get_flags(qtn_proc_t qp)
{
	return qp ? qp->flags : 0;
}

int
qtn_proc_apply_to_self(qtn_proc_t qp)
{
	(void)qp;
	return ENOTSUP;		/* no Quarantine.kext on ravynOS */
}

/*
 * File quarantine: the com.apple.quarantine xattr is
 *   "<hex flags>;<hex timestamp>;<identifier>;<agent bundle id>"
 * Host probe (2026-11-24): a file with no xattr returns QTN_NOT_QUARANTINED,
 * zero flags and an empty identifier; apply writes flags | 0x200 and keeps
 * the original agent bundle id.
 */
struct _qtn_file {
	uint32_t flags;
	char *identifier;
	char agent[256];
};

#define QTN_XATTR_NAME "com.apple.quarantine"
#define QTN_APPLIED_FLAG 0x200u

static char *
qtn_strdup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *copy = malloc(n);
	if (copy != NULL)
		memcpy(copy, s, n);
	return copy;
}

static void
qtn_file_reset(qtn_file_t qf)
{
	qf->flags = 0;
	free(qf->identifier);
	qf->identifier = qtn_strdup("");
	qf->agent[0] = '\0';
}

qtn_file_t
qtn_file_alloc(void)
{
	qtn_file_t qf = calloc(1, sizeof(*qf));
	if (qf == NULL)
		return NULL;
	qf->identifier = qtn_strdup("");	/* host: empty, not NULL */
	if (qf->identifier == NULL) {
		free(qf);
		return NULL;
	}
	return qf;
}

void
qtn_file_free(qtn_file_t qf)
{
	if (qf != NULL) {
		free(qf->identifier);
		free(qf);
	}
}

int
qtn_file_init_with_path(qtn_file_t qf, const char *path)
{
	char buf[1024], *fields[4];
	struct stat sb;
	ssize_t n;

	if (qf == NULL || path == NULL)
		return EINVAL;
	qtn_file_reset(qf);
	if (stat(path, &sb) != 0)
		return errno;
	n = getxattr(path, QTN_XATTR_NAME, buf, sizeof(buf) - 1, 0, 0);
	if (n < 0)
		return QTN_NOT_QUARANTINED;
	buf[n] = '\0';

	fields[0] = buf;
	fields[1] = fields[2] = fields[3] = NULL;
	for (int i = 0, f = 1; buf[i] != '\0' && f < 4; i++) {
		if (buf[i] == ';') {
			buf[i] = '\0';
			fields[f++] = &buf[i + 1];
		}
	}
	qf->flags = (uint32_t)strtoul(fields[0], NULL, 16);
	if (fields[2] != NULL && *fields[2] != '\0') {
		char *id = qtn_strdup(fields[2]);
		if (id != NULL) {
			free(qf->identifier);
			qf->identifier = id;
		}
	}
	if (fields[3] != NULL) {
		strlcpy(qf->agent, fields[3], sizeof(qf->agent));
	}
	return 0;
}

int
qtn_file_set_flags(qtn_file_t qf, uint32_t flags)
{
	if (qf == NULL)
		return EINVAL;
	qf->flags = flags;
	return 0;
}

uint32_t
qtn_file_get_flags(qtn_file_t qf)
{
	return qf ? qf->flags : 0;
}

int
qtn_file_set_identifier(qtn_file_t qf, const char *identifier)
{
	char *copy;

	if (qf == NULL || identifier == NULL)
		return EINVAL;
	copy = qtn_strdup(identifier);
	if (copy == NULL)
		return ENOMEM;
	free(qf->identifier);
	qf->identifier = copy;
	return 0;
}

const char *
qtn_file_get_identifier(qtn_file_t qf)
{
	return qf ? qf->identifier : "";
}

int
qtn_file_apply_to_path(qtn_file_t qf, const char *path)
{
	char value[1024];
	struct stat sb;

	if (qf == NULL || path == NULL)
		return EINVAL;
	if (stat(path, &sb) != 0)
		return errno;
	snprintf(value, sizeof(value), "%04x;%08x;;%s",
	    (unsigned)(qf->flags | QTN_APPLIED_FLAG), (unsigned)time(NULL),
	    qf->agent);
	return setxattr(path, QTN_XATTR_NAME, value, strlen(value), 0, 0) == 0
	    ? 0 : errno;
}
