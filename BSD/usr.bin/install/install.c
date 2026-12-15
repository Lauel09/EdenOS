/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * install(1) for ravynOS: copy files into place with an explicit mode,
 * owner and group, or create directories.  The option set and the exit
 * codes follow the macOS host install (probed; see Docs/compat/B63.md).
 */

#include <sys/param.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <libgen.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysexits.h>
#include <unistd.h>

static int	create_dir;
static int	compare;
static int	strip_bin;
static int	safe_copy;
static int	verbose;
static int	preserve;
static int	do_backup;
static char	*backup_suffix;
static mode_t	file_mode = 0755;
static int	mode_set;
static char	*group_name;
static char	*owner_name;
static char	*strip_flags;

static void	usage(void) __attribute__((noreturn));
static void	install_file(const char *, const char *);
static void	install_dir(const char *);
static int	copy_file(const char *, const char *);
static int	stripped(const char *);

int
main(int argc, char *argv[])
{
	int ch, i, nfile, is_dir;
	char *dest;

	while ((ch = getopt(argc, argv,
	    "B:CD:M:NSbcdf:g:h:l:m:o:psT:t:Uv")) != -1) {
		switch (ch) {
		case 'B':
			do_backup = 1;
			backup_suffix = optarg;
			break;
		case 'C':
			compare = 1;
			break;
		case 'c':
			break;
		case 'D':
		case 'h':
		case 'l':
		case 'M':
		case 'N':
		case 'T':
			/* mtree/destdir options: accepted, not used here. */
			break;
		case 'd':
			create_dir = 1;
			break;
		case 'f':
			strip_flags = optarg;
			break;
		case 'g':
			group_name = optarg;
			break;
		case 'm':
			mode_set = 1;
			{
				char *end;
				unsigned long m = strtoul(optarg, &end, 8);
				if (*optarg == '\0' || *end != '\0' || m > 07777)
					errx(EX_USAGE, "invalid file mode: %s",
					    optarg);
				file_mode = (mode_t)m;
			}
			break;
		case 'o':
			owner_name = optarg;
			break;
		case 'p':
			preserve = 1;
			break;
		case 's':
			strip_bin = 1;
			break;
		case 'S':
			safe_copy = 1;
			break;
		case 'U':
			safe_copy = 1;
			break;
		case 'v':
			verbose = 1;
			break;
		case 'b':
			do_backup = 1;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;

	if (create_dir) {
		if (argc < 1)
			usage();
		for (i = 0; i < argc; i++)
			install_dir(argv[i]);
		return (0);
	}

	if (argc < 2)
		usage();
	dest = argv[argc - 1];
	nfile = argc - 1;
	is_dir = 0;
	if (nfile > 1) {
		struct stat st;
		if (stat(dest, &st) != 0 || !S_ISDIR(st.st_mode))
			errx(EX_USAGE, "%s: not a directory", dest);
		is_dir = 1;
	} else {
		struct stat st;
		is_dir = stat(dest, &st) == 0 && S_ISDIR(st.st_mode);
	}
	for (i = 0; i < nfile; i++) {
		char target[MAXPATHLEN];
		if (is_dir) {
			char *base = strrchr(argv[i], '/');
			base = base ? base + 1 : argv[i];
			if ((size_t)snprintf(target, sizeof(target), "%s/%s",
			    dest, base) >= sizeof(target))
				errx(EX_USAGE, "%s/%s: name too long", dest, base);
			install_file(argv[i], target);
		} else {
			install_file(argv[i], dest);
		}
	}
	return (0);
}

static void
usage(void)
{
	fprintf(stderr,
	    "usage: install [-bCcpSsUv] [-f flags] [-g group] [-m mode] "
	    "[-o owner]\n"
	    "               [-B suffix] file1 file2\n"
	    "       install [-bCcpSsUv] [-f flags] [-g group] [-m mode] "
	    "[-o owner]\n"
	    "               [-B suffix] file1 ... fileN directory\n"
	    "       install -d [-v] [-g group] [-m mode] [-o owner] "
	    "directory ...\n");
	exit(EX_USAGE);
}

static void
install_dir(const char *path)
{
	mode_t m = mode_set ? file_mode : 0755;

	if (mkdir(path, m) != 0) {
		if (errno != EEXIST)
			err(EX_OSERR, "%s", path);
		if (chmod(path, m) != 0)
			err(EX_OSERR, "%s", path);
	} else if (chmod(path, m) != 0) {
		err(EX_OSERR, "%s", path);
	}
	if (verbose)
		printf("%s\n", path);
}

static int
copy_file(const char *from, const char *to)
{
	int fd_in, fd_out;
	char buf[65536];
	ssize_t n;
	struct stat st;

	if ((fd_in = open(from, O_RDONLY)) < 0)
		return (-1);
	if (fstat(fd_in, &st) != 0) {
		close(fd_in);
		return (-1);
	}
	fd_out = open(to, O_WRONLY | O_CREAT | O_TRUNC, file_mode);
	if (fd_out < 0) {
		close(fd_in);
		return (-1);
	}
	while ((n = read(fd_in, buf, sizeof(buf))) > 0) {
		char *p = buf;
		while (n > 0) {
			ssize_t w = write(fd_out, p, (size_t)n);
			if (w < 0) {
				close(fd_in);
				close(fd_out);
				return (-1);
			}
			p += w;
			n -= w;
		}
	}
	if (n < 0) {
		close(fd_in);
		close(fd_out);
		return (-1);
	}
	close(fd_in);
	if (fchmod(fd_out, file_mode) != 0) {
		close(fd_out);
		return (-1);
	}
	close(fd_out);
	return (0);
}

static int
stripped(const char *path)
{
	pid_t pid;
	int status;
	char *args[4];
	int n = 0;

	args[n++] = "/usr/bin/strip";
	if (strip_flags != NULL) {
		args[n++] = strip_flags;
	}
	args[n++] = (char *)path;
	args[n] = NULL;

	pid = fork();
	if (pid < 0)
		return (-1);
	if (pid == 0) {
		execv(args[0], args);
		_exit(127);
	}
	if (waitpid(pid, &status, 0) < 0)
		return (-1);
	return (WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1);
}

static void
install_file(const char *from, const char *to)
{
	struct stat st, dst;
	char tbuf[MAXPATHLEN];
	char *tmp = NULL;

	if (stat(from, &st) != 0)
		err(EX_OSERR, "%s", from);

	if (compare && stat(to, &dst) == 0 && dst.st_size == st.st_size &&
	    dst.st_mtime == st.st_mtime)
		return;

	if (do_backup) {
		struct stat bst;
		char *suffix = backup_suffix ? backup_suffix : ".old";
		if ((size_t)snprintf(tbuf, sizeof(tbuf), "%s%s", to, suffix) >=
		    sizeof(tbuf))
			errx(EX_USAGE, "%s%s: name too long", to, suffix);
		if (stat(to, &bst) == 0) {
			if (rename(to, tbuf) != 0)
				err(EX_OSERR, "%s -> %s", to, tbuf);
		}
	}

	if (safe_copy) {
		if ((size_t)snprintf(tbuf, sizeof(tbuf), "%s.XXXXXX", to) >=
		    sizeof(tbuf))
			errx(EX_USAGE, "%s: name too long", to);
		tmp = tbuf;
		int fd = mkstemp(tmp);
		if (fd < 0)
			err(EX_OSERR, "%s", to);
		close(fd);
		if (copy_file(from, tmp) != 0)
			err(EX_OSERR, "%s -> %s", from, tmp);
		if (strip_bin && stripped(tmp) != 0)
			errx(EX_SOFTWARE, "strip failed for %s", tmp);
		if (rename(tmp, to) != 0)
			err(EX_OSERR, "%s -> %s", tmp, to);
	} else {
		if (copy_file(from, to) != 0)
			err(EX_OSERR, "%s -> %s", from, to);
		if (strip_bin && stripped(to) != 0)
			errx(EX_SOFTWARE, "strip failed for %s", to);
	}

	if (owner_name != NULL || group_name != NULL) {
		uid_t uid = (uid_t)-1;
		gid_t gid = (gid_t)-1;
		if (owner_name != NULL) {
			struct passwd *pw = getpwnam(owner_name);
			if (pw == NULL) {
				char *end;
				unsigned long v = strtoul(owner_name, &end, 10);
				if (*owner_name == '\0' || *end != '\0')
					errx(EX_USAGE, "unknown user: %s",
					    owner_name);
				uid = (uid_t)v;
			} else {
				uid = pw->pw_uid;
				gid = pw->pw_gid;
			}
		}
		if (group_name != NULL) {
			struct group *gr = getgrnam(group_name);
			if (gr == NULL) {
				char *end;
				unsigned long v = strtoul(group_name, &end, 10);
				if (*group_name == '\0' || *end != '\0')
					errx(EX_USAGE, "unknown group: %s",
					    group_name);
				gid = (gid_t)v;
			} else {
				gid = gr->gr_gid;
			}
		}
		if (chown(to, uid, gid) != 0)
			err(EX_OSERR, "%s", to);
	}

	if (preserve) {
		struct timespec ts[2];
		ts[0] = st.st_atimespec;
		ts[1] = st.st_mtimespec;
		(void)utimensat(AT_FDCWD, to, ts, 0);
	}

	if (verbose)
		printf("%s -> %s\n", from, to);
}
