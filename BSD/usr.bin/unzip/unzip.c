/* SPDX-License-Identifier: MPL-2.0 */
/*
 * unzip - list, test or extract a ZIP archive (EdenOS).
 * Reads the archive with libarchive; writes plain files, directories,
 * symbolic links and hard links with the modes and times stored in it.
 */

#include <archive.h>
#include <archive_entry.h>
#include <err.h>
#include <errno.h>
#include <fnmatch.h>
#include <fcntl.h>
#include <getopt.h>
#include <libgen.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int opt_list, opt_print, opt_overwrite, opt_quiet;
static const char *opt_dir;
static char **members;
static int nmembers;

static void
msg(const char *fmt, ...)
{
	va_list ap;

	if (opt_quiet)
		return;
	va_start(ap, fmt);
	vfprintf(stdout, fmt, ap);
	va_end(ap);
}

static int
matches(const char *name)
{
	int i;

	if (nmembers == 0)
		return 1;
	for (i = 0; i < nmembers; i++) {
		if (fnmatch(members[i], name, 0) == 0)
			return 1;
		if (fnmatch(members[i], basename((char *)name), 0) == 0)
			return 1;
	}
	return 0;
}

static const char *
safe_name(const char *name)
{
	static char buf[PATH_MAX];
	size_t n;

	if (name[0] == '/') {
		warnx("stripped absolute pathname: %s", name);
		return NULL;
	}
	if (strstr(name, "../") != NULL || strcmp(name, "..") == 0) {
		warnx("skipped %s (possible path traversal)", name);
		return NULL;
	}
	if (strlen(name) >= sizeof(buf)) {
		warnx("pathname too long: %s", name);
		return NULL;
	}
	snprintf(buf, sizeof(buf), "%s", name);
	n = strlen(buf);
	while (n > 1 && buf[n - 1] == '/')
		buf[--n] = '\0';
	return buf;
}

static char *
target_path(const char *name)
{
	char *out;

	if (opt_dir == NULL)
		return strdup(name);
	if (asprintf(&out, "%s/%s", opt_dir, name) < 0)
		return NULL;
	return out;
}

static int
make_parents(char *path)
{
	char *slash;

	for (slash = path + 1; (slash = strchr(slash, '/')) != NULL; slash++) {
		*slash = '\0';
		if (mkdir(path, 0755) < 0 && errno != EEXIST) {
			warn("mkdir %s", path);
			*slash = '/';
			return -1;
		}
		*slash = '/';
	}
	return 0;
}

static int
extract_file(struct archive *a, struct archive_entry *e, const char *path)
{
	int fd, exists;
	mode_t mode = archive_entry_mode(e) & 07777;
	const void *buf;
	size_t size;
	la_int64_t offset;
	time_t mtime = archive_entry_mtime(e);

	exists = access(path, F_OK) == 0;
	if (exists && !opt_overwrite) {
		msg("skipping: %s (already exists)\n", path);
		return 0;
	}
	fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0) {
		warn("open %s", path);
		return -1;
	}
	for (;;) {
		int r = archive_read_data_block(a, &buf, &size, &offset);

		if (r == ARCHIVE_EOF)
			break;
		if (r < ARCHIVE_OK) {
			warnx("%s: %s", path, archive_error_string(a));
			close(fd);
			return -1;
		}
		if (write(fd, buf, size) != (ssize_t)size) {
			warn("write %s", path);
			close(fd);
			return -1;
		}
	}
	if (fchmod(fd, mode) < 0)
		warn("chmod %s", path);
	if (futimens(fd, (struct timespec[2]){ { mtime, 0 }, { mtime, 0 } }) < 0)
		warn("utimes %s", path);
	close(fd);
	msg(" extracting: %s\n", path);
	return 0;
}

static int
extract_symlink(struct archive_entry *e, const char *path)
{
	const char *target = archive_entry_symlink(e);

	if (access(path, F_OK) == 0 && opt_overwrite)
		unlink(path);
	if (symlink(target, path) < 0) {
		warn("symlink %s", path);
		return -1;
	}
	msg(" extracting: %s -> %s\n", path, target);
	return 0;
}

static int
extract_hardlink(struct archive_entry *e, const char *path)
{
	const char *target = archive_entry_hardlink(e);

	if (access(path, F_OK) == 0 && opt_overwrite)
		unlink(path);
	if (link(target, path) < 0) {
		warn("link %s", path);
		return -1;
	}
	msg("   linking: %s -> %s\n", path, target);
	return 0;
}

static int
extract_dir(struct archive_entry *e, const char *path)
{
	if (mkdir(path, 0755) < 0 && errno != EEXIST) {
		warn("mkdir %s", path);
		return -1;
	}
	(void)e;
	return 0;
}

static void
set_dir_times(const char *path, time_t mtime)
{
	utimensat(AT_FDCWD, path, (struct timespec[2]){ { mtime, 0 }, { mtime, 0 } }, 0);
}

int
main(int argc, char *argv[])
{
	struct archive *a;
	struct archive_entry *e;
	const char *archive = NULL;
	int ch, i, rc = 0;
	int r;

	while ((ch = getopt(argc, argv, "lpqod:x")) != -1) {
		switch (ch) {
		case 'l':
			opt_list = 1;
			break;
		case 'p':
			opt_print = 1;
			break;
		case 'q':
			opt_quiet = 1;
			break;
		case 'o':
			opt_overwrite = 1;
			break;
		case 'd':
			opt_dir = optarg;
			break;
		case 'x':
			break;
		default:
			fprintf(stderr, "usage: unzip [-lqp] [-o] [-d dir] archive[.zip] [member ...]\n");
			return 1;
		}
	}
	argc -= optind;
	argv += optind;
	if (argc < 1) {
		fprintf(stderr, "usage: unzip [-lqp] [-o] [-d dir] archive[.zip] [member ...]\n");
		return 1;
	}
	archive = argv[0];
	members = &argv[1];
	nmembers = argc - 1;

	a = archive_read_new();
	archive_read_support_filter_all(a);
	archive_read_support_format_zip(a);
	r = archive_read_open_filename(a, archive, 65536);
	if (r != ARCHIVE_OK) {
		warnx("cannot open %s: %s", archive, archive_error_string(a));
		return 1;
	}

	if (opt_list) {
		unsigned long total = 0;
		int files = 0;

		printf("Archive:  %s\n", archive);
		printf("  Length      Date    Time    Name\n");
		printf("---------  ---------- -----   ----\n");
		while (archive_read_next_header(a, &e) == ARCHIVE_OK) {
			char tbuf[32];
			struct tm tm;
			time_t mtime = archive_entry_mtime(e);
			const char *name = archive_entry_pathname(e);

			localtime_r(&mtime, &tm);
			strftime(tbuf, sizeof(tbuf), "%m-%d-%Y %H:%M", &tm);
			printf("%9lld  %s   %s\n", (long long)archive_entry_size(e), tbuf, name);
			total += (unsigned long)archive_entry_size(e);
			files++;
		}
		printf("---------                     -------\n");
		printf("%9lu                     %d file%s\n", total, files, files == 1 ? "" : "s");
		archive_read_free(a);
		return 0;
	}

	if (opt_dir != NULL && mkdir(opt_dir, 0755) < 0 && errno != EEXIST) {
		warn("mkdir %s", opt_dir);
		archive_read_free(a);
		return 1;
	}

	while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK) {
		const char *name = archive_entry_pathname(e);
		const char *safe;
		char *path;
		int ret = 0;

		if (name == NULL || !matches(name)) {
			archive_read_data_skip(a);
			continue;
		}
		if (opt_print) {
			const void *buf;
			size_t size;
			la_int64_t offset;

			while (archive_read_data_block(a, &buf, &size, &offset) == ARCHIVE_OK)
				fwrite(buf, 1, size, stdout);
			continue;
		}
		safe = safe_name(name);
		if (safe == NULL) {
			archive_read_data_skip(a);
			continue;
		}
		path = target_path(safe);
		if (path == NULL)
			continue;
		if (make_parents(path) != 0) {
			free(path);
			rc = 1;
			continue;
		}
		if (archive_entry_filetype(e) == AE_IFDIR) {
			ret = extract_dir(e, path);
		} else if (archive_entry_symlink(e) != NULL) {
			ret = extract_symlink(e, path);
		} else if (archive_entry_hardlink(e) != NULL) {
			ret = extract_hardlink(e, path);
		} else if (archive_entry_filetype(e) == AE_IFREG) {
			ret = extract_file(a, e, path);
		}
		if (ret != 0)
			rc = 1;
		free(path);
	}
	if (r != ARCHIVE_EOF) {
		warnx("%s: %s", archive, archive_error_string(a));
		rc = 1;
	}
	archive_read_free(a);
	return rc;
}
