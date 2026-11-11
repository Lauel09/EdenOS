/*
 * quarantine.h — the libquarantine process API used by Apple daemons
 * (syslogd marks itself with qtn_proc_apply_to_self()).
 *
 * ravynOS has no Quarantine.kext, so quarantine cannot be applied:
 * qtn_proc_apply_to_self() fails with ENOTSUP rather than pretending.  The
 * qtn_proc object itself is real (alloc/set/free keep their values).  As on
 * macOS, the public names map to underscore-prefixed exports.
 */
#ifndef _QUARANTINE_H_
#define _QUARANTINE_H_

#include <sys/cdefs.h>
#include <stdint.h>

__BEGIN_DECLS

#define QTN_FLAG_DOWNLOAD	0x0001
#define QTN_FLAG_SANDBOX	0x0002
#define QTN_FLAG_HARD		0x0004
#define QTN_FLAG_USER_APPROVED	0x0040

typedef struct _qtn_proc *qtn_proc_t;

#define qtn_proc_alloc		_qtn_proc_alloc
#define qtn_proc_free		_qtn_proc_free
#define qtn_proc_set_identifier	_qtn_proc_set_identifier
#define qtn_proc_get_identifier	_qtn_proc_get_identifier
#define qtn_proc_set_flags	_qtn_proc_set_flags
#define qtn_proc_get_flags	_qtn_proc_get_flags
#define qtn_proc_apply_to_self	_qtn_proc_apply_to_self

qtn_proc_t qtn_proc_alloc(void);
void qtn_proc_free(qtn_proc_t qp);
int qtn_proc_set_identifier(qtn_proc_t qp, const char *bundle_id);
const char *qtn_proc_get_identifier(qtn_proc_t qp);
int qtn_proc_set_flags(qtn_proc_t qp, uint32_t flags);
uint32_t qtn_proc_get_flags(qtn_proc_t qp);
int qtn_proc_apply_to_self(qtn_proc_t qp);

__END_DECLS

#endif /* _QUARANTINE_H_ */
