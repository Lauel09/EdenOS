/*-
 * ravynOS B3: <quarantine.h> compatibility shim.
 *
 * Apple's libarchive preserves the com.apple.quarantine xattr via the
 * quarantine(3) API.  ravynOS has no quarantine facility, so expose the same
 * types/functions as no-ops.  Apple's source is compiled unchanged; only this
 * header (owned by ravyn) is substituted on the include path.  The host test
 * fixtures are made with COPYFILE_DISABLE=1 and carry no quarantine data, so
 * this does not affect observable tar behavior.
 */
#ifndef B3_COMPAT_QUARANTINE_H
#define B3_COMPAT_QUARANTINE_H

typedef void *qtn_file_t;

static inline qtn_file_t
qtn_file_alloc(void)
{
	return NULL;
}

static inline int
qtn_file_init_with_fd(qtn_file_t qf, int fd)
{
	(void)qf; (void)fd;
	return -1;
}

static inline void
qtn_file_free(qtn_file_t qf)
{
	(void)qf;
}

static inline qtn_file_t
qtn_file_clone(qtn_file_t qf)
{
	(void)qf;
	return NULL;
}

static inline int
qtn_file_apply_to_path(qtn_file_t qf, const char *path)
{
	(void)qf; (void)path;
	return 0;
}

static inline const char *
qtn_error(int err)
{
	(void)err;
	return "quarantine not supported";
}

#endif /* B3_COMPAT_QUARANTINE_H */
