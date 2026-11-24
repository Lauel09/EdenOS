/*
 * quarantine.h — the libquarantine API used by Apple daemons and WebKit
 * (syslogd marks itself with qtn_proc_apply_to_self(); WebKit checks a
 * downloaded file with qtn_file_init_with_path() / qtn_file_get_flags()).
 *
 * Signatures/constants: Apple open source WebKit
 * Source/WebKit/Platform/spi/mac/QuarantineSPI.h (BSD) and SDK tbd
 * /usr/lib/system/libquarantine.dylib.  Host probe 2026-11-24 confirmed:
 * a file with no com.apple.quarantine xattr yields QTN_NOT_QUARANTINED (-1),
 * zero flags and an empty identifier; a file with the xattr yields 0 and the
 * xattr's hexadecimal flags and identifier.
 *
 * ravynOS has no Quarantine.kext, so quarantine cannot be applied to a
 * process: qtn_proc_apply_to_self() fails with ENOTSUP rather than pretending.
 * The file xattr API is implemented against the kernel's xattr syscalls, as
 * on the host.  Public names map to underscore-prefixed exports.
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

enum qtn_error_code {
	QTN_NOT_QUARANTINED = -1
};

typedef struct _qtn_proc *qtn_proc_t;
typedef struct _qtn_file *qtn_file_t;

#define qtn_proc_alloc		_qtn_proc_alloc
#define qtn_proc_free		_qtn_proc_free
#define qtn_proc_set_identifier	_qtn_proc_set_identifier
#define qtn_proc_get_identifier	_qtn_proc_get_identifier
#define qtn_proc_set_flags	_qtn_proc_set_flags
#define qtn_proc_get_flags	_qtn_proc_get_flags
#define qtn_proc_apply_to_self	_qtn_proc_apply_to_self
#define qtn_file_alloc		_qtn_file_alloc
#define qtn_file_free		_qtn_file_free
#define qtn_file_init_with_path	_qtn_file_init_with_path
#define qtn_file_set_flags	_qtn_file_set_flags
#define qtn_file_get_flags	_qtn_file_get_flags
#define qtn_file_set_identifier	_qtn_file_set_identifier
#define qtn_file_get_identifier	_qtn_file_get_identifier
#define qtn_file_apply_to_path	_qtn_file_apply_to_path

qtn_proc_t qtn_proc_alloc(void);
void qtn_proc_free(qtn_proc_t qp);
int qtn_proc_set_identifier(qtn_proc_t qp, const char *bundle_id);
const char *qtn_proc_get_identifier(qtn_proc_t qp);
int qtn_proc_set_flags(qtn_proc_t qp, uint32_t flags);
uint32_t qtn_proc_get_flags(qtn_proc_t qp);
int qtn_proc_apply_to_self(qtn_proc_t qp);

qtn_file_t qtn_file_alloc(void);
void qtn_file_free(qtn_file_t qf);
int qtn_file_init_with_path(qtn_file_t qf, const char *path);
int qtn_file_set_flags(qtn_file_t qf, uint32_t flags);
uint32_t qtn_file_get_flags(qtn_file_t qf);
int qtn_file_set_identifier(qtn_file_t qf, const char *identifier);
const char *qtn_file_get_identifier(qtn_file_t qf);
int qtn_file_apply_to_path(qtn_file_t qf, const char *path);

__END_DECLS

#endif /* _QUARANTINE_H_ */
