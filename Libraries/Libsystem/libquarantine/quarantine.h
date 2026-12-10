/*
 * Clean-room implementation from Docs/specs/libquarantine.md (interoperability,
 * Indian Copyright Act s52(1)(ab)); no Apple code.
 *
 * quarantine.h: the libquarantine interface (/usr/lib/system/libquarantine.dylib,
 * reexported by libSystem).  Spec sections cited inline.
 *
 * Naming (spec 1): every documented qtn_* name except three is exported with an
 * extra leading underscore; the macros below map the public spelling to the
 * exported C identifier.  qtn_proc_init_with_pid and the two
 * qtn_spawnattrs_* functions are exported without it.
 *
 * Return convention (spec 2.1): int functions return 0 on success, a positive
 * errno value on a system error, or a negative QTN code.  errno is not set.
 */
#ifndef _QUARANTINE_H_
#define _QUARANTINE_H_

#include <sys/cdefs.h>
#include <sys/types.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

__BEGIN_DECLS

/* Spec 2.2.  QTN_FLAG_TRANSLOCATE exists but its value is not established. */
#define QTN_FLAG_DOWNLOAD		0x0001
#define QTN_FLAG_SANDBOX		0x0002
#define QTN_FLAG_HARD			0x0004
#define QTN_FLAG_USER_APPROVED		0x0040
#define QTN_FLAG_DO_NOT_TRANSLOCATE	0x0100

/* Spec 2.3: callers size qtn_*_to_data buffers with this. */
#define QTN_SERIALIZED_DATA_MAX		4096

/* Spec 2.1.  -2 and -3 also exist (see qtn_error()) but have no public name. */
enum qtn_error_code {
	QTN_NOT_QUARANTINED = -1,
};

typedef struct _qtn_file *qtn_file_t;
typedef struct _qtn_proc *qtn_proc_t;

#define qtn_xattr_name				_qtn_xattr_name
#define qtn_label_name				_qtn_label_name
#define qtn_error				_qtn_error

#define qtn_file_alloc				_qtn_file_alloc
#define qtn_file_free				_qtn_file_free
#define qtn_file_clone				_qtn_file_clone
#define qtn_file_init				_qtn_file_init
#define qtn_file_init_with_path			_qtn_file_init_with_path
#define qtn_file_init_with_fd			_qtn_file_init_with_fd
#define qtn_file_init_with_data			_qtn_file_init_with_data
#define qtn_file_init_with_mount_point		_qtn_file_init_with_mount_point
#define qtn_file_init_with_disk_image_backing_store \
	_qtn_file_init_with_disk_image_backing_store
#define qtn_file_to_data			_qtn_file_to_data
#define qtn_file_apply_to_path			_qtn_file_apply_to_path
#define qtn_file_apply_to_fd			_qtn_file_apply_to_fd
#define qtn_file_apply_to_mount_point		_qtn_file_apply_to_mount_point
#define qtn_file_get_flags			_qtn_file_get_flags
#define qtn_file_set_flags			_qtn_file_set_flags
#define qtn_file_get_identifier			_qtn_file_get_identifier
#define qtn_file_set_identifier			_qtn_file_set_identifier
#define qtn_file_get_timestamp			_qtn_file_get_timestamp
#define qtn_file_set_timestamp			_qtn_file_set_timestamp
#define qtn_file_get_metadata			_qtn_file_get_metadata
#define qtn_file_get_metadata_size		_qtn_file_get_metadata_size
#define qtn_file_set_metadata			_qtn_file_set_metadata

#define qtn_proc_alloc				_qtn_proc_alloc
#define qtn_proc_free				_qtn_proc_free
#define qtn_proc_clone				_qtn_proc_clone
#define qtn_proc_init				_qtn_proc_init
#define qtn_proc_init_with_self			_qtn_proc_init_with_self
#define qtn_proc_init_with_data			_qtn_proc_init_with_data
#define qtn_proc_to_data			_qtn_proc_to_data
#define qtn_proc_apply_to_self			_qtn_proc_apply_to_self
#define qtn_proc_apply_to_pid			_qtn_proc_apply_to_pid
#define qtn_proc_get_flags			_qtn_proc_get_flags
#define qtn_proc_set_flags			_qtn_proc_set_flags
#define qtn_proc_get_identifier			_qtn_proc_get_identifier
#define qtn_proc_set_identifier			_qtn_proc_set_identifier
#define qtn_proc_get_metadata			_qtn_proc_get_metadata
#define qtn_proc_get_metadata_size		_qtn_proc_get_metadata_size
#define qtn_proc_set_metadata			_qtn_proc_set_metadata
#define qtn_proc_get_tracking_data		_qtn_proc_get_tracking_data
#define qtn_proc_get_tracking_size		_qtn_proc_get_tracking_size
#define qtn_proc_set_tracking_data		_qtn_proc_set_tracking_data
#define qtn_proc_get_path_exclusion_pattern	_qtn_proc_get_path_exclusion_pattern
#define qtn_proc_set_path_exclusion_pattern	_qtn_proc_set_path_exclusion_pattern

/* Spec 2.3: data symbols are NUL-terminated char arrays, not pointers. */
extern const char qtn_xattr_name[];	/* "com.apple.quarantine" */
extern const char qtn_label_name[];	/* "q" */

const char *qtn_error(int code);

/* Spec 4.1 */
qtn_file_t qtn_file_alloc(void);
void qtn_file_free(qtn_file_t qf);
qtn_file_t qtn_file_clone(qtn_file_t qf);
void qtn_file_init(qtn_file_t qf);
int qtn_file_init_with_path(qtn_file_t qf, const char *path);
int qtn_file_init_with_fd(qtn_file_t qf, int fd);
int qtn_file_init_with_data(qtn_file_t qf, const void *data, size_t len);
int qtn_file_init_with_mount_point(qtn_file_t qf, const char *path);
int qtn_file_init_with_disk_image_backing_store(qtn_file_t qf, const char *path);
int qtn_file_to_data(qtn_file_t qf, void *buf, size_t *len);
int qtn_file_apply_to_path(qtn_file_t qf, const char *path);
int qtn_file_apply_to_fd(qtn_file_t qf, int fd);
int qtn_file_apply_to_mount_point(qtn_file_t qf, const char *path);
uint32_t qtn_file_get_flags(qtn_file_t qf);
int qtn_file_set_flags(qtn_file_t qf, uint32_t flags);
const char *qtn_file_get_identifier(qtn_file_t qf);
int qtn_file_set_identifier(qtn_file_t qf, const char *identifier);
time_t qtn_file_get_timestamp(qtn_file_t qf);
void qtn_file_set_timestamp(qtn_file_t qf, time_t timestamp);
const void *qtn_file_get_metadata(qtn_file_t qf);
size_t qtn_file_get_metadata_size(qtn_file_t qf);
int qtn_file_set_metadata(qtn_file_t qf, const void *data, size_t len);

/* Spec 4.2 */
qtn_proc_t qtn_proc_alloc(void);
void qtn_proc_free(qtn_proc_t qp);
qtn_proc_t qtn_proc_clone(qtn_proc_t qp);
void qtn_proc_init(qtn_proc_t qp);
int qtn_proc_init_with_self(qtn_proc_t qp);
int qtn_proc_init_with_pid(qtn_proc_t qp, pid_t pid);
int qtn_proc_init_with_data(qtn_proc_t qp, const void *data, size_t len);
int qtn_proc_to_data(qtn_proc_t qp, void *buf, size_t *len);
int qtn_proc_apply_to_self(qtn_proc_t qp);
int qtn_proc_apply_to_pid(qtn_proc_t qp, pid_t pid);
uint32_t qtn_proc_get_flags(qtn_proc_t qp);
int qtn_proc_set_flags(qtn_proc_t qp, uint32_t flags);
const char *qtn_proc_get_identifier(qtn_proc_t qp);
int qtn_proc_set_identifier(qtn_proc_t qp, const char *identifier);
const void *qtn_proc_get_metadata(qtn_proc_t qp);
size_t qtn_proc_get_metadata_size(qtn_proc_t qp);
int qtn_proc_set_metadata(qtn_proc_t qp, const void *data, size_t len);
const void *qtn_proc_get_tracking_data(qtn_proc_t qp);
size_t qtn_proc_get_tracking_size(qtn_proc_t qp);
int qtn_proc_set_tracking_data(qtn_proc_t qp, const void *data, size_t len);
const char *qtn_proc_get_path_exclusion_pattern(qtn_proc_t qp);
int qtn_proc_set_path_exclusion_pattern(qtn_proc_t qp, const char *pattern);

/*
 * Spec 4.3 (macOS only).  Declared when <spawn.h> was included first: the
 * ravynOS SDK's <spawn.h> cannot yet be included on its own, so this header
 * does not pull it in.
 */
#ifdef _SPAWN_H_
int qtn_spawnattrs_set_tracking_data(posix_spawnattr_t *attr, const void *data,
    uint32_t len);
int qtn_spawnattrs_get_tracking_data(posix_spawnattr_t *attr, void **data,
    uint32_t *len);
#endif

__END_DECLS

#endif /* _QUARANTINE_H_ */
