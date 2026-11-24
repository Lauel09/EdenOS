/*
 * C4-qtn-probe.c — host/guest parity probe for the libquarantine file API.
 * Symbols are resolved at runtime; the same source builds against the Apple
 * host SDK and the ravynOS SDK.  All paths contain the PID but no path is
 * printed, so output is byte-identical on both sides.
 */
#define _DARWIN_C_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/xattr.h>

typedef void *(*qtn_file_alloc_t)(void);
typedef void (*qtn_file_free_t)(void *);
typedef int (*qtn_file_init_t)(void *, const char *);
typedef int (*qtn_file_set_flags_t)(void *, unsigned int);
typedef unsigned int (*qtn_file_get_flags_t)(void *);
typedef const char *(*qtn_file_get_id_t)(void *);
typedef int (*qtn_file_set_id_t)(void *, const char *);
typedef int (*qtn_file_apply_t)(void *, const char *);

#define QTN_FLAG_USER_APPROVED 0x0040

static const char qtn_value[] = "0001;68000000;C4Probe;com.apple.Safari";
static char plain[256], marked[256], applied[256];

static void
mkfile(const char *path, const char *xattr_value)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
	if (fd >= 0) {
		write(fd, "x", 1);
		close(fd);
	}
	if (xattr_value != NULL)
		setxattr(path, "com.apple.quarantine", xattr_value,
		    strlen(xattr_value), 0, 0);
}

static void
initpath(qtn_file_init_t init, void *qf, const char *path, const char *label)
{
	int rc = init ? init(qf, path) : 9999;
	printf("%s/init=%d\n", label, rc);
}

int
main(void)
{
	qtn_file_alloc_t alloc = (qtn_file_alloc_t)dlsym(RTLD_DEFAULT, "_qtn_file_alloc");
	qtn_file_free_t freep = (qtn_file_free_t)dlsym(RTLD_DEFAULT, "_qtn_file_free");
	qtn_file_init_t init = (qtn_file_init_t)dlsym(RTLD_DEFAULT, "_qtn_file_init_with_path");
	qtn_file_get_flags_t getflags = (qtn_file_get_flags_t)dlsym(RTLD_DEFAULT, "_qtn_file_get_flags");
	qtn_file_set_flags_t setflags = (qtn_file_set_flags_t)dlsym(RTLD_DEFAULT, "_qtn_file_set_flags");
	qtn_file_get_id_t getid = (qtn_file_get_id_t)dlsym(RTLD_DEFAULT, "_qtn_file_get_identifier");
	qtn_file_set_id_t setid = (qtn_file_set_id_t)dlsym(RTLD_DEFAULT, "_qtn_file_set_identifier");
	qtn_file_apply_t apply = (qtn_file_apply_t)dlsym(RTLD_DEFAULT, "_qtn_file_apply_to_path");

	snprintf(plain, sizeof(plain), "/tmp/c4qtn-%d-plain", (int)getpid());
	snprintf(marked, sizeof(marked), "/tmp/c4qtn-%d-marked", (int)getpid());
	snprintf(applied, sizeof(applied), "/tmp/c4qtn-%d-applied", (int)getpid());
	mkfile(plain, NULL);
	mkfile(marked, qtn_value);
	mkfile(applied, NULL);

	printf("C4-QTN-BEG\n");
	printf("syms=%d%d%d%d%d%d%d%d\n", !!alloc, !!freep, !!init, !!getflags,
	    !!setflags, !!getid, !!setid, !!apply);

	void *qf = alloc ? alloc() : NULL;
	printf("alloc=%s\n", qf ? "yes" : "no");
	initpath(init, qf, plain, "plain");
	printf("plain/flags=%u plain/id=%s\n", getflags ? getflags(qf) : 999u,
	    (getid && getid(qf)) ? getid(qf) : "(null)");
	if (freep) freep(qf);

	qf = alloc ? alloc() : NULL;
	initpath(init, qf, marked, "marked");
	printf("marked/flags=%u marked/id=%s\n", getflags ? getflags(qf) : 999u,
	    (getid && getid(qf)) ? getid(qf) : "(null)");
	if (setflags) printf("marked/setflags=%d\n", setflags(qf, 1u | QTN_FLAG_USER_APPROVED));
	printf("marked/flags2=%u\n", getflags ? getflags(qf) : 999u);
	if (setid) printf("marked/setid=%d\n", setid(qf, "C4Changed"));
	printf("marked/id2=%s\n", (getid && getid(qf)) ? getid(qf) : "(null)");
	if (apply) printf("marked/apply=%d\n", apply(qf, applied));
	char buf[256] = { 0 };
	ssize_t n = getxattr(applied, "com.apple.quarantine", buf, sizeof(buf) - 1, 0, 0);
	if (n > 0) {
		buf[n] = 0;
		/* Flags and identifier are stable; the timestamp is wall-clock. */
		unsigned int xflags = (unsigned int)strtoul(buf, NULL, 16);
		/* field 3 (between the 2nd and 3rd semicolons) is the identifier */
		const char *id = buf;
		int field = 0;
		while (*id && field < 2) {
			id = strchr(id, ';');
			if (!id) break;
			id++;
			field++;
		}
		const char *end = id ? strchr(id, ';') : NULL;
		size_t idlen = (end && id) ? (size_t)(end - id) : (id ? strlen(id) : 0);
		printf("applied/flags=%u applied/id=%.*s\n", xflags, (int)idlen, id ? id : "");
	} else {
		printf("applied/xattr=%zd\n", n);
	}
	if (freep) freep(qf);

	unlink(plain); unlink(marked); unlink(applied);
	printf("C4-QTN-END\n");
	return 0;
}
