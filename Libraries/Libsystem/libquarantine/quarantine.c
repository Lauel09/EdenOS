/*
 * Clean-room implementation from Docs/specs/libquarantine.md (interoperability,
 * Indian Copyright Act s52(1)(ab)); no Apple code.
 *
 * libquarantine for ravynOS.  The host library talks to the Quarantine MAC
 * policy through __mac_syscall (spec 5); ravynOS has no such policy, so this
 * library reads and writes the com.apple.quarantine xattr directly in the
 * on-disk format of spec 3.2 and keeps the calling process's quarantine state
 * in memory.  Where the host kernel rewrites a record on store, the rewrite
 * observed by host probes is reproduced in qtn_kernel_store() so callers see
 * the same xattr value they would on macOS.
 */
#include <sys/types.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "quarantine.h"

/*
 * spawn_private.h (Apple open source, libsyscall).  posix_spawnattr_t is an
 * opaque pointer; it is spelled void * here so this file does not need
 * <spawn.h> (see quarantine.h).
 */
int posix_spawnattr_getmacpolicyinfo_np(void *const *, const char *, void **,
    size_t *);
int posix_spawnattr_setmacpolicyinfo_np(void **, const char *, void *, size_t);

#define QTN_EXPORT		__attribute__((visibility("default")))

/* Spec 2.1 */
#define QTN_ERR_UNAVAILABLE	(-2)
#define QTN_ERR_LIBMATCH	(-3)
/* Spec 2.2, 2.3 */
#define QTN_VALID_FLAGS		0x03FFu
#define QTN_KERNEL_FLAG		0x0200u		/* added by the kernel on store */
#define QTN_ID_MAX		255
#define QTN_MD_MAX		64
#define QTN_XATTR_MAX		2048		/* > largest record (1294) */

QTN_EXPORT const char qtn_xattr_name[] = "com.apple.quarantine";
QTN_EXPORT const char qtn_label_name[] = "q";

struct _qtn_file {
	uint32_t flags;
	time_t timestamp;
	char identifier[QTN_ID_MAX + 1];
	unsigned char metadata[QTN_MD_MAX];
	size_t metadata_size;
};

struct _qtn_proc {
	uint32_t flags;
	char identifier[QTN_ID_MAX + 1];
	unsigned char metadata[QTN_MD_MAX];
	size_t metadata_size;
	unsigned char tracking[QTN_MD_MAX];
	size_t tracking_size;
	char *pattern;
};

/*
 * The calling process's quarantine state (what the kernel holds on macOS).
 * An unquarantined process reads flags 0x0200 (spec 2.2).  Not inherited
 * across fork/exec: ravynOS has no policy module to carry it.
 */
static pthread_mutex_t self_lock = PTHREAD_MUTEX_INITIALIZER;
static struct _qtn_proc self_state = { .flags = QTN_KERNEL_FLAG };

/* ---- spec 3.1: mac-safe escaping ---------------------------------------- */

static int
qtn_must_escape(unsigned char c)
{
	if (c <= 0x20 || c >= 0x7f)
		return 1;
	return strchr("\"$,/:;[\\]{}", c) != NULL;
}

/* Appends the escaped form of [p, p+n) to out (NUL-terminated). */
static void
qtn_escape(char *out, size_t cap, const void *p, size_t n)
{
	static const char hex[] = "0123456789abcdef";
	const unsigned char *b = p;
	size_t o = strlen(out);

	for (size_t i = 0; i < n && o + 5 < cap; i++) {
		if (qtn_must_escape(b[i])) {
			out[o++] = '\\';
			out[o++] = 'x';
			out[o++] = hex[b[i] >> 4];
			out[o++] = hex[b[i] & 15];
		} else
			out[o++] = (char)b[i];
	}
	out[o] = '\0';
}

static int
qtn_hexval(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/*
 * Decodes [s, s+n) into out (at most max bytes).  Returns the decoded length,
 * or -1 if it exceeds max.  "\xH" or "\xHH" decodes to the byte (upper- or
 * lowercase); any other backslash decodes to '?' (host probe).
 */
static ssize_t
qtn_unescape(const char *s, size_t n, unsigned char *out, size_t max)
{
	size_t o = 0;

	for (size_t i = 0; i < n;) {
		unsigned char c = (unsigned char)s[i];
		if (c == '\\') {
			if (i + 3 < n && s[i + 1] == 'x' &&
			    qtn_hexval(s[i + 2]) >= 0) {
				int v = qtn_hexval(s[i + 2]);
				int w = qtn_hexval(s[i + 3]);
				c = (unsigned char)(w >= 0 ? v * 16 + w : v);
				i += 4;
			} else {
				c = '?';
				i++;
			}
		} else
			i++;
		if (o >= max)
			return -1;
		out[o++] = c;
	}
	return (ssize_t)o;
}

/* ---- errors ------------------------------------------------------------- */

QTN_EXPORT const char *
qtn_error(int code)
{
	switch (code) {
	case QTN_NOT_QUARANTINED:
		return "Item not quarantined";
	case QTN_ERR_UNAVAILABLE:
		return "Quarantine is unavailable";
	case QTN_ERR_LIBMATCH:
		return "Failed to load a compatible version of libMatch";
	default:
		return strerror(code);
	}
}

/* ---- file objects (spec 4.1) -------------------------------------------- */

QTN_EXPORT qtn_file_t
qtn_file_alloc(void)
{
	return calloc(1, sizeof(struct _qtn_file));
}

QTN_EXPORT void
qtn_file_free(qtn_file_t qf)
{
	free(qf);
}

QTN_EXPORT qtn_file_t
qtn_file_clone(qtn_file_t qf)
{
	qtn_file_t c;

	if (qf == NULL || (c = malloc(sizeof(*c))) == NULL)
		return NULL;
	memcpy(c, qf, sizeof(*c));
	return c;
}

QTN_EXPORT void
qtn_file_init(qtn_file_t qf)
{
	if (qf == NULL)
		return;
	memset(qf, 0, sizeof(*qf));
	qf->flags = QTN_FLAG_DOWNLOAD;
}

QTN_EXPORT uint32_t
qtn_file_get_flags(qtn_file_t qf)
{
	return qf ? qf->flags : 0;
}

QTN_EXPORT int
qtn_file_set_flags(qtn_file_t qf, uint32_t flags)
{
	if (qf == NULL || (flags & ~QTN_VALID_FLAGS) != 0)
		return EINVAL;
	qf->flags = flags;
	return 0;
}

QTN_EXPORT const char *
qtn_file_get_identifier(qtn_file_t qf)
{
	return qf ? qf->identifier : NULL;
}

QTN_EXPORT int
qtn_file_set_identifier(qtn_file_t qf, const char *identifier)
{
	size_t n;

	if (qf == NULL || identifier == NULL)
		return EINVAL;
	if ((n = strlen(identifier)) > QTN_ID_MAX) {
		qf->identifier[0] = '\0';	/* host probe C68: cleared */
		return ERANGE;
	}
	memcpy(qf->identifier, identifier, n + 1);
	return 0;
}

QTN_EXPORT time_t
qtn_file_get_timestamp(qtn_file_t qf)
{
	return qf ? qf->timestamp : 0;
}

QTN_EXPORT void
qtn_file_set_timestamp(qtn_file_t qf, time_t timestamp)
{
	if (qf != NULL)
		qf->timestamp = timestamp;
}

QTN_EXPORT const void *
qtn_file_get_metadata(qtn_file_t qf)
{
	return qf ? qf->metadata : NULL;
}

QTN_EXPORT size_t
qtn_file_get_metadata_size(qtn_file_t qf)
{
	return qf ? qf->metadata_size : 0;
}

QTN_EXPORT int
qtn_file_set_metadata(qtn_file_t qf, const void *data, size_t len)
{
	if (qf == NULL || (data == NULL && len != 0))
		return EINVAL;
	if (len > QTN_MD_MAX)
		return ERANGE;
	if (len != 0)
		memcpy(qf->metadata, data, len);
	qf->metadata_size = len;
	return 0;
}

/* Spec 3.2 text (no prefix, no NUL) of a record. */
static void
qtn_file_text(char *out, size_t cap, uint32_t flags, time_t ts,
    const char *id, const void *md, size_t mdlen)
{
	snprintf(out, cap, "%04x;%08x;", (unsigned)flags,
	    (unsigned)((uint64_t)ts & 0xffffffffu));
	qtn_escape(out, cap, id, strlen(id));
	strlcat(out, ";", cap);
	qtn_escape(out, cap, md, mdlen);
}

static int
qtn_copy_out(const char *text, void *buf, size_t *len)
{
	size_t need = strlen(text) + 1;

	if (buf == NULL || len == NULL)
		return EINVAL;
	if (*len < need) {
		*len = need;
		return ERANGE;
	}
	memcpy(buf, text, need);
	*len = need;
	return 0;
}

QTN_EXPORT int
qtn_file_to_data(qtn_file_t qf, void *buf, size_t *len)
{
	char text[QTN_XATTR_MAX] = "q/";

	if (qf == NULL)
		return EINVAL;
	qtn_file_text(text + 2, sizeof(text) - 2, qf->flags, qf->timestamp,
	    qf->identifier, qf->metadata, qf->metadata_size);
	return qtn_copy_out(text, buf, len);
}

/* Parses 1..max hex digits; returns the digit count. */
static int
qtn_hexfield(const char *s, int max, uint64_t *v)
{
	int n = 0;

	*v = 0;
	while (n < max && qtn_hexval(s[n]) >= 0) {
		*v = *v * 16 + (uint64_t)qtn_hexval(s[n]);
		n++;
	}
	return n;
}

static int
qtn_file_parse(qtn_file_t qf, const char *s)
{
	const char *p, *idp, *ide, *mdp;
	unsigned char id[QTN_ID_MAX + 1], md[QTN_MD_MAX];
	ssize_t idn, mdn;
	uint64_t flags, ts;
	int n;

	if (strncmp(s, "q/", 2) != 0)
		return EINVAL;
	p = s + 2;
	/* Spec 3.3: flags are 1-4 hex digits followed by ';'. */
	if ((n = qtn_hexfield(p, 4, &flags)) == 0 || p[n] != ';')
		return EINVAL;
	if ((flags & ~(uint64_t)QTN_VALID_FLAGS) != 0)
		return EINVAL;
	p += n + 1;
	/* Timestamp: 1-8 hex digits. */
	if ((n = qtn_hexfield(p, 8, &ts)) == 0)
		return EINVAL;
	p += n;
	if (*p == ';') {
		/* FLAGS;TS;IDENTIFIER;METADATA (further ';' belong to metadata) */
		idp = p + 1;
		if ((ide = strchr(idp, ';')) == NULL)
			return EINVAL;
		mdp = ide + 1;
	} else {
		/*
		 * Two-field record (host quirk, spec 3.2/3.3): the text before the
		 * first ';' becomes the identifier and the rest the metadata.
		 */
		idp = s;
		ide = strchr(s, ';');
		mdp = ide + 1;
	}
	if ((idn = qtn_unescape(idp, (size_t)(ide - idp), id, QTN_ID_MAX)) < 0)
		return ERANGE;
	if ((mdn = qtn_unescape(mdp, strlen(mdp), md, QTN_MD_MAX)) < 0)
		return ERANGE;
	id[idn] = '\0';
	/* Host probe (C60): the kernel flag bit is not visible on readback. */
	flags &= ~(uint64_t)QTN_KERNEL_FLAG;
	if (flags != 0)
		qf->flags = (uint32_t)flags;
	qf->timestamp = (time_t)ts;
	strlcpy(qf->identifier, (const char *)id, sizeof(qf->identifier));
	memcpy(qf->metadata, md, (size_t)mdn);
	qf->metadata_size = (size_t)mdn;
	return 0;
}

QTN_EXPORT int
qtn_file_init_with_data(qtn_file_t qf, const void *data, size_t len)
{
	char *s;
	int rc;

	if (qf == NULL)
		return EINVAL;
	qtn_file_init(qf);
	if (data == NULL)
		return EINVAL;
	if ((s = malloc(len + 1)) == NULL)
		return ENOMEM;
	memcpy(s, data, len);
	s[len] = '\0';			/* bytes after an embedded NUL are ignored */
	rc = qtn_file_parse(qf, s);
	free(s);
	if (rc != 0)
		qtn_file_init(qf);
	return rc;
}

/* Reads the xattr (path, or fd when path is NULL) into qf. */
static int
qtn_file_load(qtn_file_t qf, const char *path, int fd)
{
	char buf[QTN_XATTR_MAX + 3] = "q/";
	ssize_t n;

	if (qf == NULL)
		return EINVAL;
	/* The object is left unchanged unless a record was read (host probe). */
	if (path != NULL)
		n = getxattr(path, qtn_xattr_name, buf + 2, QTN_XATTR_MAX, 0, 0);
	else
		n = fgetxattr(fd, qtn_xattr_name, buf + 2, QTN_XATTR_MAX, 0, 0);
	if (n < 0)
		return errno == ENOATTR ? QTN_NOT_QUARANTINED : errno;
	return qtn_file_init_with_data(qf, buf, (size_t)n + 2);
}

QTN_EXPORT int
qtn_file_init_with_path(qtn_file_t qf, const char *path)
{
	if (path == NULL)
		return EINVAL;
	return qtn_file_load(qf, path, -1);
}

QTN_EXPORT int
qtn_file_init_with_fd(qtn_file_t qf, int fd)
{
	return qtn_file_load(qf, NULL, fd);
}

/*
 * Stores a record the way the host kernel does (host probes C68): a zero
 * flag word becomes QTN_FLAG_DOWNLOAD, 0x0080 is added when DOWNLOAD or
 * SANDBOX is set without USER_APPROVED, and id/timestamp/metadata are kept.
 * No kernel flag bit is written into the stored text.
 */
static int
qtn_kernel_store(qtn_file_t qf, const char *path, int fd)
{
	char text[QTN_XATTR_MAX];
	uint32_t flags;
	int rc;

	if (qf == NULL)
		return EINVAL;
	flags = qf->flags ? qf->flags : QTN_FLAG_DOWNLOAD;
	if ((flags & (QTN_FLAG_DOWNLOAD | QTN_FLAG_SANDBOX)) != 0 &&
	    (flags & QTN_FLAG_USER_APPROVED) == 0)
		flags |= 0x0080;
	qtn_file_text(text, sizeof(text), flags, qf->timestamp,
	    qf->identifier, qf->metadata, qf->metadata_size);
	if (path != NULL)
		rc = setxattr(path, qtn_xattr_name, text, strlen(text), 0, 0);
	else
		rc = fsetxattr(fd, qtn_xattr_name, text, strlen(text), 0, 0);
	return rc == 0 ? 0 : errno;
}

QTN_EXPORT int
qtn_file_apply_to_path(qtn_file_t qf, const char *path)
{
	if (path == NULL)
		return EINVAL;
	return qtn_kernel_store(qf, path, -1);
}

QTN_EXPORT int
qtn_file_apply_to_fd(qtn_file_t qf, int fd)
{
	return qtn_kernel_store(qf, NULL, fd);
}

/* Resolves path and requires it to be the root of a mounted volume. */
static int
qtn_mount_root(const char *path, char *root)
{
	struct statfs sf;
	char real[PATH_MAX];

	if (path == NULL)
		return EINVAL;
	if (realpath(path, real) == NULL || statfs(real, &sf) != 0)
		return errno;
	if (strcmp(real, sf.f_mntonname) != 0)
		return EINVAL;
	strlcpy(root, sf.f_mntonname, MAXPATHLEN);
	return 0;
}

QTN_EXPORT int
qtn_file_init_with_mount_point(qtn_file_t qf, const char *path)
{
	char root[MAXPATHLEN];
	int rc;

	if (qf == NULL)
		return EINVAL;
	if ((rc = qtn_mount_root(path, root)) != 0)
		return rc;
	return qtn_file_load(qf, root, -1);
}

QTN_EXPORT int
qtn_file_apply_to_mount_point(qtn_file_t qf, const char *path)
{
	char root[MAXPATHLEN];
	struct stat sb;
	int rc;

	if (qf == NULL || path == NULL)
		return EINVAL;
	if (stat(path, &sb) != 0)
		return errno;
	/* Host probe C68: privilege is checked before the mount root. */
	if (geteuid() != 0)
		return EPERM;
	if ((rc = qtn_mount_root(path, root)) != 0)
		return rc;
	return qtn_kernel_store(qf, root, -1);
}

/*
 * Host probe C68: "/" and "/System" yield a synthesized 0x0081 record,
 * other mount roots EACCES, regular files 62, nonexistent paths the
 * stat errno, and remaining directories QTN_NOT_QUARANTINED.
 */
QTN_EXPORT int
qtn_file_init_with_disk_image_backing_store(qtn_file_t qf, const char *path)
{
	struct stat sb;
	char real[PATH_MAX], root[MAXPATHLEN];

	if (qf == NULL || path == NULL)
		return EINVAL;
	if (stat(path, &sb) != 0)
		return errno;
	if (!S_ISDIR(sb.st_mode))
		return ELOOP;	/* host probe C68: regular files yield 62 */
	if (realpath(path, real) != NULL &&
	    (strcmp(real, "/") == 0 || strcmp(real, "/System") == 0)) {
		qf->flags = 0x0081;
		qf->timestamp = 0;
		qf->identifier[0] = '\0';
		memset(qf->metadata, 0, sizeof(qf->metadata));
		qf->metadata_size = 0;
		return 0;
	}
	if (qtn_mount_root(path, root) == 0)
		return EACCES;
	return QTN_NOT_QUARANTINED;
}

/* ---- process objects (spec 4.2) ----------------------------------------- */

QTN_EXPORT qtn_proc_t
qtn_proc_alloc(void)
{
	return calloc(1, sizeof(struct _qtn_proc));
}

QTN_EXPORT void
qtn_proc_free(qtn_proc_t qp)
{
	if (qp != NULL) {
		free(qp->pattern);
		free(qp);
	}
}

static int
qtn_proc_copy(qtn_proc_t dst, const struct _qtn_proc *src)
{
	char *pat = NULL;

	if (src->pattern != NULL && (pat = strdup(src->pattern)) == NULL)
		return ENOMEM;
	free(dst->pattern);
	memcpy(dst, src, sizeof(*dst));
	dst->pattern = pat;
	return 0;
}

QTN_EXPORT qtn_proc_t
qtn_proc_clone(qtn_proc_t qp)
{
	qtn_proc_t c;

	if (qp == NULL || (c = qtn_proc_alloc()) == NULL)
		return NULL;
	if (qtn_proc_copy(c, qp) != 0) {
		free(c);
		return NULL;
	}
	return c;
}

QTN_EXPORT void
qtn_proc_init(qtn_proc_t qp)
{
	if (qp == NULL)
		return;
	free(qp->pattern);
	memset(qp, 0, sizeof(*qp));
	qp->flags = QTN_FLAG_DOWNLOAD;
}

QTN_EXPORT uint32_t
qtn_proc_get_flags(qtn_proc_t qp)
{
	return qp ? qp->flags : 0;
}

QTN_EXPORT int
qtn_proc_set_flags(qtn_proc_t qp, uint32_t flags)
{
	if (qp == NULL || (flags & ~QTN_VALID_FLAGS) != 0)
		return EINVAL;
	qp->flags = flags;
	return 0;
}

QTN_EXPORT const char *
qtn_proc_get_identifier(qtn_proc_t qp)
{
	return qp ? qp->identifier : NULL;
}

QTN_EXPORT int
qtn_proc_set_identifier(qtn_proc_t qp, const char *identifier)
{
	size_t n;

	if (qp == NULL || identifier == NULL)
		return EINVAL;
	if ((n = strlen(identifier)) > QTN_ID_MAX) {
		qp->identifier[0] = '\0';	/* host probe C68: cleared */
		return ERANGE;
	}
	memcpy(qp->identifier, identifier, n + 1);
	return 0;
}

static int
qtn_set_blob(unsigned char *dst, size_t *dstlen, const void *data, size_t len)
{
	if (data == NULL && len != 0)
		return EINVAL;
	if (len > QTN_MD_MAX)
		return ERANGE;
	if (len != 0)
		memcpy(dst, data, len);
	*dstlen = len;
	return 0;
}

QTN_EXPORT const void *
qtn_proc_get_metadata(qtn_proc_t qp)
{
	return qp ? qp->metadata : NULL;
}

QTN_EXPORT size_t
qtn_proc_get_metadata_size(qtn_proc_t qp)
{
	return qp ? qp->metadata_size : 0;
}

QTN_EXPORT int
qtn_proc_set_metadata(qtn_proc_t qp, const void *data, size_t len)
{
	if (qp == NULL)
		return EINVAL;
	return qtn_set_blob(qp->metadata, &qp->metadata_size, data, len);
}

QTN_EXPORT const void *
qtn_proc_get_tracking_data(qtn_proc_t qp)
{
	return qp ? qp->tracking : NULL;
}

QTN_EXPORT size_t
qtn_proc_get_tracking_size(qtn_proc_t qp)
{
	return qp ? qp->tracking_size : 0;
}

QTN_EXPORT int
qtn_proc_set_tracking_data(qtn_proc_t qp, const void *data, size_t len)
{
	if (qp == NULL)
		return EINVAL;
	return qtn_set_blob(qp->tracking, &qp->tracking_size, data, len);
}

QTN_EXPORT const char *
qtn_proc_get_path_exclusion_pattern(qtn_proc_t qp)
{
	return qp ? qp->pattern : NULL;
}

/*
 * Matching against the pattern needs libMatch (spec 4.2); ravynOS applies no
 * process quarantine, so the pattern is only stored and serialized.
 */
QTN_EXPORT int
qtn_proc_set_path_exclusion_pattern(qtn_proc_t qp, const char *pattern)
{
	char *p = NULL;

	if (qp == NULL)
		return EINVAL;
	if (pattern != NULL && (p = strdup(pattern)) == NULL)
		return ENOMEM;
	free(qp->pattern);
	qp->pattern = p;
	return 0;
}

QTN_EXPORT int
qtn_proc_to_data(qtn_proc_t qp, void *buf, size_t *len)
{
	char text[QTN_XATTR_MAX * 4];
	const char *pat;

	if (qp == NULL)
		return EINVAL;
	pat = qp->pattern ? qp->pattern : "";
	/* Each pattern byte may take 4 bytes escaped. */
	size_t cap = 2 + 5 + QTN_ID_MAX * 4 + 1 + strlen(pat) * 4 + 1;
	char *t = cap <= sizeof(text) ? text : malloc(cap);
	if (t == NULL)
		return ENOMEM;
	snprintf(t, cap, "q/%04x;", (unsigned)qp->flags);
	qtn_escape(t, cap, qp->identifier, strlen(qp->identifier));
	strlcat(t, ";", cap);
	qtn_escape(t, cap, pat, strlen(pat));
	int rc = qtn_copy_out(t, buf, len);
	if (t != text)
		free(t);
	return rc;
}

/*
 * Spec 3.4: "q/FFFF;IDENTIFIER;PATTERN".  The flag word is the four bytes
 * after "q/" read as a hexadecimal number and the byte after it is the
 * separator (host probe); a zero flag word leaves the reset value.
 */
static int
qtn_proc_parse(qtn_proc_t qp, const char *s)
{
	char fbuf[5], *end;
	const char *idp, *ide, *pat;
	unsigned char id[QTN_ID_MAX + 1], *pb;
	unsigned long flags;
	ssize_t idn, pn;
	size_t plen;

	if (strncmp(s, "q/", 2) != 0 || strnlen(s, 8) < 8)
		return EINVAL;
	memcpy(fbuf, s + 2, 4);
	fbuf[4] = '\0';
	flags = strtoul(fbuf, &end, 16);
	if (end == fbuf || (flags & ~(unsigned long)QTN_VALID_FLAGS) != 0)
		return EINVAL;
	idp = s + 7;
	if ((ide = strchr(idp, ';')) == NULL)
		return EINVAL;
	if ((idn = qtn_unescape(idp, (size_t)(ide - idp), id, QTN_ID_MAX)) < 0)
		return ERANGE;
	id[idn] = '\0';
	pat = ide + 1;
	plen = strlen(pat);
	if ((pb = malloc(plen + 1)) == NULL)
		return ENOMEM;
	pn = qtn_unescape(pat, plen, pb, plen);
	pb[pn] = '\0';
	if (flags != 0)
		qp->flags = (uint32_t)flags;
	strlcpy(qp->identifier, (const char *)id, sizeof(qp->identifier));
	free(qp->pattern);
	qp->pattern = NULL;
	if (pn > 0)
		qp->pattern = (char *)pb;
	else
		free(pb);
	return 0;
}

QTN_EXPORT int
qtn_proc_init_with_data(qtn_proc_t qp, const void *data, size_t len)
{
	char *s;
	int rc;

	if (qp == NULL)
		return EINVAL;
	qtn_proc_init(qp);
	if (data == NULL)
		return EINVAL;
	if ((s = malloc(len + 1)) == NULL)
		return ENOMEM;
	memcpy(s, data, len);
	s[len] = '\0';
	rc = qtn_proc_parse(qp, s);
	free(s);
	if (rc != 0)
		qtn_proc_init(qp);
	return rc;
}

QTN_EXPORT int
qtn_proc_init_with_self(qtn_proc_t qp)
{
	int rc;

	if (qp == NULL)
		return EINVAL;
	qtn_proc_init(qp);
	pthread_mutex_lock(&self_lock);
	/* Host probe (C60): an unquarantined self fails QTN_NOT_QUARANTINED. */
	if (self_state.flags == QTN_KERNEL_FLAG &&
	    self_state.identifier[0] == '\0' && self_state.pattern == NULL) {
		pthread_mutex_unlock(&self_lock);
		return QTN_NOT_QUARANTINED;
	}
	rc = qtn_proc_copy(qp, &self_state);
	pthread_mutex_unlock(&self_lock);
	return rc;
}

/*
 * Another process's state is held by that process only, so it can be read
 * back solely for the caller itself.  An unprivileged caller gets EPERM as on
 * the host.
 */
QTN_EXPORT int
qtn_proc_init_with_pid(qtn_proc_t qp, pid_t pid)
{
	if (qp == NULL)
		return EINVAL;
	if (geteuid() != 0)
		return EPERM;
	if (pid == getpid())
		return qtn_proc_init_with_self(qp);
	if (kill(pid, 0) != 0 && errno == ESRCH)
		return ESRCH;
	return QTN_ERR_UNAVAILABLE;
}

QTN_EXPORT int
qtn_proc_apply_to_self(qtn_proc_t qp)
{
	struct _qtn_proc next;
	int rc;

	if (qp == NULL)
		return EINVAL;
	memset(&next, 0, sizeof(next));
	pthread_mutex_lock(&self_lock);
	rc = qtn_proc_copy(&next, qp);
	if (rc == 0) {
		/* Host probe C68: the kernel keeps identifier and metadata,
		 * resets flags to DOWNLOAD, and drops pattern/tracking. */
		free(next.pattern);
		next.pattern = NULL;
		next.flags = QTN_FLAG_DOWNLOAD;
		next.tracking_size = 0;
		memset(next.tracking, 0, sizeof(next.tracking));
		free(self_state.pattern);
		self_state = next;
	}
	pthread_mutex_unlock(&self_lock);
	return rc;
}

QTN_EXPORT int
qtn_proc_apply_to_pid(qtn_proc_t qp, pid_t pid)
{
	if (qp == NULL || pid == getpid())
		return EINVAL;
	if (geteuid() != 0)
		return EPERM;
	if (kill(pid, 0) != 0 && errno == ESRCH)
		return ESRCH;
	return QTN_ERR_UNAVAILABLE;
}

/* ---- spawn attributes (spec 4.3) ---------------------------------------- */

/*
 * MAC policy info for policy "Quarantine": a 24-byte blob (spec 4.3).  Its
 * internal layout is not established by the spec; this one holds the
 * caller's pointer and length.
 */
struct qtn_spawn_info {
	const void *data;
	uint64_t len;
	uint64_t reserved;
};

QTN_EXPORT int
qtn_spawnattrs_set_tracking_data(void **attr, const void *data,
    uint32_t len)
{
	struct qtn_spawn_info *info = NULL;
	size_t size = 0;
	int rc;

	if (attr == NULL)
		return EINVAL;
	/*
	 * posix_spawnattr_setmacpolicyinfo_np keeps the pointer, so the blob
	 * must outlive this call; reuse one set earlier on the same attributes.
	 */
	if (posix_spawnattr_getmacpolicyinfo_np(attr, "Quarantine",
	    (void **)&info, &size) != 0 || size != sizeof(*info)) {
		if ((info = malloc(sizeof(*info))) == NULL)
			return ENOMEM;
	}
	info->data = data;
	info->len = len;
	info->reserved = 0;
	rc = posix_spawnattr_setmacpolicyinfo_np(attr, "Quarantine", info,
	    sizeof(*info));
	return rc;
}

QTN_EXPORT int
qtn_spawnattrs_get_tracking_data(void **attr, void **data,
    uint32_t *len)
{
	struct qtn_spawn_info *info = NULL;
	size_t size = 0;
	int rc;

	if (attr == NULL)
		return EINVAL;
	rc = posix_spawnattr_getmacpolicyinfo_np(attr, "Quarantine",
	    (void **)&info, &size);
	if (rc != 0)
		return rc;
	if (size != sizeof(*info) || info == NULL)
		return EINVAL;
	if (data != NULL)
		*data = (void *)(uintptr_t)info->data;
	if (len != NULL)
		*len = (uint32_t)info->len;
	return 0;
}
