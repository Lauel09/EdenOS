/* libquarantine: see quarantine.h. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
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
