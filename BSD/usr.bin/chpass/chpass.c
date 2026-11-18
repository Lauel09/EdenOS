/*-
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * chpass(1) / chsh(1): change a user's login shell.
 *
 * Accounts live in /etc/master.passwd (name:passwd:uid:gid:class:change:
 * expire:gecos:home:shell) and /etc/passwd (name:passwd:uid:gid:gecos:home:
 * shell).  No directory service or pwd_mkdb exists in the guest, so both
 * files are rewritten here: the new contents go to a temporary file in the
 * same directory, are fsync'd, and are renamed over the old file.  Lines
 * other than the edited entry (comments, unknown records) are kept verbatim.
 * /etc/ptmp, created with O_EXCL and held until exit, serialises concurrent
 * editors.
 *
 * Usage:  chsh [-s shell] [user]
 *         chpass -s shell [user]
 */

#include <sys/types.h>
#include <sys/stat.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef ETC_DIR
#define ETC_DIR "/etc"
#endif
#define PATH_MASTER	ETC_DIR "/master.passwd"
#define PATH_PASSWD	ETC_DIR "/passwd"
#define PATH_SHELLS	ETC_DIR "/shells"
#define PATH_PTMP	ETC_DIR "/ptmp"
#define PATH_MTMP	ETC_DIR "/master.passwd.tmp"
#define PATH_PWTMP	ETC_DIR "/passwd.tmp"

#define MASTER_NFIELDS	10
#define MASTER_SHELL	9
#define PASSWD_NFIELDS	7
#define PASSWD_SHELL	6

struct buf {
	char	*p;
	size_t	 len;
};

static int	ptmp_held;

static void
cleanup(void)
{
	if (ptmp_held) {
		unlink(PATH_MTMP);
		unlink(PATH_PWTMP);
		unlink(PATH_PTMP);
		ptmp_held = 0;
	}
}

static void
usage(void)
{
	fprintf(stderr, "usage: chsh [-s shell] [user]\n"
	    "       chpass -s shell [user]\n");
	exit(1);
}

static void
buf_append(struct buf *b, const char *s, size_t n)
{
	char *np;

	np = realloc(b->p, b->len + n + 1);
	if (np == NULL)
		err(1, "realloc");
	b->p = np;
	memcpy(b->p + b->len, s, n);
	b->len += n;
	b->p[b->len] = '\0';
}

static int
read_file(const char *path, struct buf *b, struct stat *st)
{
	char tmp[4096];
	ssize_t n;
	int fd;

	b->p = NULL;
	b->len = 0;
	if ((fd = open(path, O_RDONLY)) < 0)
		return (-1);
	if (fstat(fd, st) < 0) {
		close(fd);
		return (-1);
	}
	buf_append(b, "", 0);
	while ((n = read(fd, tmp, sizeof(tmp))) > 0)
		buf_append(b, tmp, (size_t)n);
	if (n < 0) {
		int e = errno;
		close(fd);
		errno = e;
		return (-1);
	}
	close(fd);
	return (0);
}

/*
 * Split a record (no newline) in place-free fashion: return the number of
 * fields and set start/len of field `idx` (if present).
 */
static int
field_span(const char *line, size_t len, int idx, size_t *fstart, size_t *flen)
{
	size_t i, start = 0;
	int n = 0;

	*fstart = *flen = 0;
	for (i = 0; i <= len; i++) {
		if (i == len || line[i] == ':') {
			if (n == idx) {
				*fstart = start;
				*flen = i - start;
			}
			n++;
			start = i + 1;
		}
	}
	return (n);
}

/*
 * Find the entry for `name` in a passwd-format buffer.  Returns 1 if found
 * (and fills in the shell field and uid text), 0 if not.  Comment and blank
 * lines never match.
 */
struct entry {
	size_t	line_off, line_len;	/* the whole line, without newline */
	size_t	shell_off, shell_len;	/* shell field within the buffer */
	long	uid;
	char	shell[1024];
};

static int
find_entry(const struct buf *b, const char *name, int nfields, int shell_idx,
    int by_uid, long uid, struct entry *e)
{
	size_t off = 0, namelen = strlen(name);

	while (off < b->len) {
		const char *line = b->p + off;
		const char *nl = memchr(line, '\n', b->len - off);
		size_t len = nl ? (size_t)(nl - line) : b->len - off;
		size_t fs, fl;

		if (len > 0 && line[0] != '#' &&
		    field_span(line, len, 0, &fs, &fl) >= nfields) {
			size_t us, ul;
			char tmp[32];
			long u;

			field_span(line, len, 2, &us, &ul);
			if (ul == 0 || ul >= sizeof(tmp))
				goto next;
			memcpy(tmp, line + us, ul);
			tmp[ul] = '\0';
			u = strtol(tmp, NULL, 10);
			if (by_uid ? u == uid :
			    (fl == namelen && memcmp(line, name, fl) == 0)) {
				size_t ss, sl;

				field_span(line, len, shell_idx, &ss, &sl);
				e->line_off = off;
				e->line_len = len;
				e->shell_off = off + ss;
				e->shell_len = sl;
				e->uid = u;
				if (sl >= sizeof(e->shell))
					sl = sizeof(e->shell) - 1;
				memcpy(e->shell, line + ss, sl);
				e->shell[sl] = '\0';
				return (1);
			}
		}
next:
		if (nl == NULL)
			break;
		off = (size_t)(nl - b->p) + 1;
	}
	return (0);
}

/* Return a malloc'd copy of the name field of the record at e. */
static char *
entry_name(const struct buf *b, const struct entry *e)
{
	const char *line = b->p + e->line_off;
	size_t fs, fl;
	char *s;

	field_span(line, e->line_len, 0, &fs, &fl);
	if ((s = malloc(fl + 1)) == NULL)
		err(1, "malloc");
	memcpy(s, line + fs, fl);
	s[fl] = '\0';
	return (s);
}

/* Build `out` = `in` with the shell field of entry `e` replaced. */
static void
splice_shell(const struct buf *in, const struct entry *e, const char *shell,
    struct buf *out)
{
	out->p = NULL;
	out->len = 0;
	buf_append(out, "", 0);
	buf_append(out, in->p, e->shell_off);
	buf_append(out, shell, strlen(shell));
	buf_append(out, in->p + e->shell_off + e->shell_len,
	    in->len - e->shell_off - e->shell_len);
}

static int
write_all(int fd, const char *p, size_t n)
{
	while (n > 0) {
		ssize_t w = write(fd, p, n);

		if (w < 0) {
			if (errno == EINTR)
				continue;
			return (-1);
		}
		p += w;
		n -= (size_t)w;
	}
	return (0);
}

static void
fsync_dir(void)
{
	int fd = open(ETC_DIR, O_RDONLY);

	if (fd >= 0) {
		fsync(fd);
		close(fd);
	}
}

/* Is `shell` listed in /etc/shells? */
static int
shell_listed(const char *shell)
{
	FILE *fp;
	char line[1024];
	int ok = 0;

	if ((fp = fopen(PATH_SHELLS, "r")) == NULL)
		return (0);
	while (fgets(line, sizeof(line), fp) != NULL) {
		size_t n = strcspn(line, "#\r\n");

		while (n > 0 && (line[n - 1] == ' ' || line[n - 1] == '\t'))
			n--;
		line[n] = '\0';
		if (n > 0 && strcmp(line, shell) == 0) {
			ok = 1;
			break;
		}
	}
	fclose(fp);
	return (ok);
}

static void
check_shell(const char *shell, int isroot)
{
	struct stat st;

	if (shell[0] != '/')
		errx(1, "%s: shell must be an absolute path", shell);
	if (strlen(shell) >= 1000 || strpbrk(shell, ":\n\r") != NULL)
		errx(1, "%s: invalid character in shell", shell);
	if (!shell_listed(shell)) {
		if (!isroot)
			errx(1, "%s: not listed in %s", shell, PATH_SHELLS);
		warnx("warning: %s is not listed in %s", shell, PATH_SHELLS);
	}
	if (stat(shell, &st) < 0)
		err(1, "%s", shell);
	if (!S_ISREG(st.st_mode) || (st.st_mode & 0111) == 0 ||
	    access(shell, X_OK) < 0)
		errx(1, "%s: not an executable file", shell);
}

static int
create_excl(const char *path, mode_t mode)
{
	return (open(path, O_WRONLY | O_CREAT | O_EXCL, mode));
}

/* Write buf to the already-open fd with owner/mode of st, and fsync. */
static void
finish_tmp(int fd, const char *path, const struct buf *b, const struct stat *st,
    mode_t mode)
{
	if (write_all(fd, b->p, b->len) < 0)
		err(1, "%s: write", path);
	if (fchmod(fd, mode) < 0)
		err(1, "%s: fchmod", path);
	if (fchown(fd, st->st_uid, st->st_gid) < 0 && geteuid() == 0)
		err(1, "%s: fchown", path);
	if (fsync(fd) < 0)
		err(1, "%s: fsync", path);
	if (close(fd) < 0)
		err(1, "%s: close", path);
}

int
main(int argc, char *argv[])
{
	struct buf master, passwd, newmaster, newpasswd;
	struct stat mst, pst;
	struct entry me, pe;
	char answer[1024], *name = NULL, *shell = NULL, *allocname = NULL;
	const char *prog;
	uid_t uid;
	int ch, isroot, have_passwd, fd, pfd;

	prog = strrchr(argv[0], '/');
	prog = prog ? prog + 1 : argv[0];

	while ((ch = getopt(argc, argv, "s:")) != -1) {
		switch (ch) {
		case 's':
			shell = optarg;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc > 1)
		usage();
	if (argc == 1)
		name = argv[0];
	if (strcmp(prog, "chpass") == 0 && shell == NULL)
		usage();	/* chpass has no interactive editor here */

	uid = getuid();
#ifdef TEST
	if (getenv("CHPASS_FAKE_UID") != NULL)
		uid = (uid_t)atoi(getenv("CHPASS_FAKE_UID"));
#endif
	isroot = (uid == 0);

	if (read_file(PATH_MASTER, &master, &mst) < 0)
		err(1, "%s", PATH_MASTER);

	if (name == NULL) {
		if (!find_entry(&master, "", MASTER_NFIELDS, MASTER_SHELL, 1,
		    (long)(int)uid, &me))
			errx(1, "no account for uid %d in %s", (int)uid,
			    PATH_MASTER);
		allocname = entry_name(&master, &me);
		name = allocname;
	} else if (!find_entry(&master, name, MASTER_NFIELDS, MASTER_SHELL, 0,
	    0, &me)) {
		errx(1, "%s: no such user", name);
	}
	if (!isroot && me.uid != (long)(int)uid)
		errx(1, "%s: permission denied (only root may change another "
		    "user's shell)", name);

	if (me.shell[0] == '\0')
		strlcpy(me.shell, "/bin/sh", sizeof(me.shell));

	if (shell == NULL) {
		printf("Changing login shell for %s.\n", name);
		printf("Login shell [%s]: ", me.shell);
		fflush(stdout);
		if (fgets(answer, sizeof(answer), stdin) == NULL)
			errx(1, "no input; shell unchanged");
		answer[strcspn(answer, "\r\n")] = '\0';
		shell = answer[0] != '\0' ? answer : me.shell;
	}

	if (strcmp(shell, me.shell) == 0) {
		printf("chsh: shell unchanged.\n");
		return (0);
	}
	check_shell(shell, isroot);

	/* Serialise against other editors; held until exit. */
	signal(SIGINT, SIG_IGN);
	signal(SIGQUIT, SIG_IGN);
	signal(SIGTERM, SIG_IGN);
	signal(SIGHUP, SIG_IGN);
	signal(SIGTSTP, SIG_IGN);
	if ((fd = create_excl(PATH_PTMP, 0600)) < 0) {
		if (errno == EEXIST)
			errx(1, "the password database is busy (%s exists)",
			    PATH_PTMP);
		err(1, "%s", PATH_PTMP);
	}
	close(fd);
	ptmp_held = 1;
	atexit(cleanup);

	/* Re-read under the lock so concurrent edits are not lost. */
	free(master.p);
	if (read_file(PATH_MASTER, &master, &mst) < 0)
		err(1, "%s", PATH_MASTER);
	if (!find_entry(&master, name, MASTER_NFIELDS, MASTER_SHELL, 0, 0, &me))
		errx(1, "%s: no such user", name);
	if (!isroot && me.uid != (long)(int)uid)
		errx(1, "%s: permission denied", name);
	splice_shell(&master, &me, shell, &newmaster);

	unlink(PATH_MTMP);
	if ((fd = create_excl(PATH_MTMP, 0600)) < 0)
		err(1, "%s", PATH_MTMP);
	have_passwd = (read_file(PATH_PASSWD, &passwd, &pst) == 0);
	pfd = -1;
	if (have_passwd &&
	    find_entry(&passwd, name, PASSWD_NFIELDS, PASSWD_SHELL, 0, 0, &pe) &&
	    pe.uid == me.uid) {
		splice_shell(&passwd, &pe, shell, &newpasswd);
		unlink(PATH_PWTMP);
		if ((pfd = create_excl(PATH_PWTMP, 0644)) < 0)
			err(1, "%s", PATH_PWTMP);
	} else {
		if (have_passwd)
			warnx("warning: %s has no entry for %s; not updated",
			    PATH_PASSWD, name);
		else
			warnx("warning: %s: %s; not updated", PATH_PASSWD,
			    strerror(errno));
		have_passwd = 0;
	}

	/* Prepare both new files completely before renaming either. */
	finish_tmp(fd, PATH_MTMP, &newmaster, &mst, 0600);
	if (have_passwd)
		finish_tmp(pfd, PATH_PWTMP, &newpasswd, &pst, 0644);

	if (rename(PATH_MTMP, PATH_MASTER) < 0)
		err(1, "rename %s", PATH_MASTER);
	if (have_passwd && rename(PATH_PWTMP, PATH_PASSWD) < 0)
		err(1, "rename %s (%s was already updated)", PATH_PASSWD,
		    PATH_MASTER);
	fsync_dir();
	printf("Shell changed for %s: %s\n", name, shell);
	return (0);
}
