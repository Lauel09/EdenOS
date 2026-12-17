/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ditto - copy files and directories, preserving metadata, or pack them
 * into / unpack them from an archive (EdenOS).
 */

#include <archive.h>
#include <archive_entry.h>
#include <copyfile.h>
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int opt_verbose, opt_no_overwrite;
static int opt_create, opt_extract, opt_zip, opt_keep_parent;
static const char *opt_format;

static int
copy_path(const char *src, const char *dst)
{
	struct stat st, dstst;
	copyfile_flags_t flags = COPYFILE_ALL | COPYFILE_NOFOLLOW_SRC;

	if (lstat(src, &st) < 0) {
		warn("%s", src);
		return -1;
	}
	if (S_ISDIR(st.st_mode) && stat(dst, &dstst) == 0 && S_ISDIR(dstst.st_mode)) {
		DIR *dir = opendir(src);
		struct dirent *de;
		int rc = 0;

		if (dir == NULL) {
			warn("%s", src);
			return -1;
		}
		while ((de = readdir(dir)) != NULL) {
			char child[PATH_MAX], dstchild[PATH_MAX];

			if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
				continue;
			snprintf(child, sizeof(child), "%s/%s", src, de->d_name);
			snprintf(dstchild, sizeof(dstchild), "%s/%s", dst, de->d_name);
			if (copy_path(child, dstchild) != 0)
				rc = -1;
		}
		closedir(dir);
		return rc;
	}
	if (S_ISDIR(st.st_mode))
		flags |= COPYFILE_RECURSIVE;
	if (opt_no_overwrite)
		flags |= COPYFILE_EXCL;
	if (opt_verbose)
		printf("copying file %s ...\n", src);
	if (copyfile(src, dst, NULL, flags) < 0) {
		warn("copyfile %s -> %s", src, dst);
		return -1;
	}
	return 0;
}

static const char *
relative_name(const char *path, const char *base)
{
	if (base == NULL)
		return path;
	while (*base != '\0' && path[0] == base[0]) {
		path++;
		base++;
	}
	while (*path == '/')
		path++;
	return path;
}

static int
zip_add_tree(struct archive *a, const char *path, const char *base)
{
	struct stat st;
	struct archive_entry *e;
	const char *rel;

	if (lstat(path, &st) < 0) {
		warn("%s", path);
		return -1;
	}
	rel = relative_name(path, base);
	if (rel[0] != '\0') {
		e = archive_entry_new();
		archive_entry_set_pathname(e, rel);
		archive_entry_set_filetype(e, st.st_mode & S_IFMT);
		archive_entry_set_perm(e, st.st_mode & 07777);
		archive_entry_set_mtime(e, st.st_mtime, 0);
		if (S_ISLNK(st.st_mode)) {
			char target[PATH_MAX];

			if (readlink(path, target, sizeof(target) - 1) < 0) {
				warn("readlink %s", path);
				archive_entry_free(e);
				return -1;
			}
			target[sizeof(target) - 1] = '\0';
			archive_entry_set_symlink(e, target);
		}
		if (opt_verbose)
			printf("adding %s\n", rel);
		if (archive_write_header(a, e) != ARCHIVE_OK) {
			warnx("%s: %s", path, archive_error_string(a));
			archive_entry_free(e);
			return -1;
		}
		if (S_ISREG(st.st_mode)) {
			int fd = open(path, O_RDONLY);
			char buf[65536];
			ssize_t n;

			if (fd < 0) {
				warn("%s", path);
				archive_entry_free(e);
				return -1;
			}
			while ((n = read(fd, buf, sizeof(buf))) > 0) {
				if (archive_write_data(a, buf, (size_t)n) < 0) {
					warnx("%s: %s", path, archive_error_string(a));
					close(fd);
					archive_entry_free(e);
					return -1;
				}
			}
			close(fd);
		}
		archive_entry_free(e);
		archive_write_finish_entry(a);
	}
	if (S_ISDIR(st.st_mode)) {
		DIR *d = opendir(path);
		struct dirent *de;

		if (d == NULL) {
			warn("%s", path);
			return -1;
		}
		while ((de = readdir(d)) != NULL) {
			char child[PATH_MAX];

			if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
				continue;
			snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
			if (zip_add_tree(a, child, base) != 0) {
				closedir(d);
				return -1;
			}
		}
		closedir(d);
	}
	return 0;
}

static int
do_create(const char *src, const char *dst)
{
	struct archive *a;
	int rc;

	a = archive_write_new();
	if (opt_zip || opt_format == NULL || strcmp(opt_format, "zip") == 0)
		archive_write_set_format_zip(a);
	else
		archive_write_set_format_pax_restricted(a);
	if (archive_write_open_filename(a, dst) != ARCHIVE_OK) {
		warnx("%s: %s", dst, archive_error_string(a));
		archive_write_free(a);
		return -1;
	}
	rc = zip_add_tree(a, src, src);
	archive_write_close(a);
	archive_write_free(a);
	return rc;
}

static int
extract_one(struct archive *a, struct archive_entry *e, const char *dest)
{
	char path[PATH_MAX];
	const char *name = archive_entry_pathname(e);
	mode_t mode = archive_entry_mode(e) & 07777;

	if (name == NULL)
		return 0;
	if (name[0] == '/' || strstr(name, "../") != NULL || strcmp(name, "..") == 0) {
		warnx("skipped %s (possible path traversal)", name);
		archive_read_data_skip(a);
		return 0;
	}
	snprintf(path, sizeof(path), "%s/%s", dest, name);
	{
		char parent[PATH_MAX], *slash;

		snprintf(parent, sizeof(parent), "%s", path);
		slash = strrchr(parent, '/');
		if (slash != NULL) {
			*slash = '\0';
			for (char *p = parent + strlen(dest) + 1; ; p++) {
				if (*p == '/') {
					*p = '\0';
					(void)mkdir(parent, 0755);
					*p = '/';
				} else if (*p == '\0') {
					break;
				}
			}
		}
	}
	if (archive_entry_filetype(e) == AE_IFDIR) {
		if (mkdir(path, mode) < 0 && errno != EEXIST)
			warn("mkdir %s", path);
	} else if (archive_entry_symlink(e) != NULL) {
		unlink(path);
		if (symlink(archive_entry_symlink(e), path) < 0)
			warn("symlink %s", path);
	} else if (archive_entry_filetype(e) == AE_IFREG) {
		int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
		const void *buf;
		size_t size;
		la_int64_t off;

		if (fd < 0) {
			warn("open %s", path);
			return -1;
		}
		while (archive_read_data_block(a, &buf, &size, &off) == ARCHIVE_OK) {
			if (write(fd, buf, size) != (ssize_t)size)
				warn("write %s", path);
		}
		fchmod(fd, mode);
		close(fd);
	}
	if (opt_verbose)
		printf("extracting %s\n", path);
	return 0;
}

static int
do_extract(const char *src, const char *dst)
{
	struct archive *a;
	struct archive_entry *e;
	int r, rc = 0;

	a = archive_read_new();
	archive_read_support_filter_all(a);
	archive_read_support_format_all(a);
	if (archive_read_open_filename(a, src, 65536) != ARCHIVE_OK) {
		warnx("%s: %s", src, archive_error_string(a));
		archive_read_free(a);
		return -1;
	}
	if (mkdir(dst, 0755) < 0 && errno != EEXIST) {
		warn("mkdir %s", dst);
		archive_read_free(a);
		return -1;
	}
	while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK) {
		if (extract_one(a, e, dst) != 0)
			rc = -1;
	}
	if (r != ARCHIVE_EOF) {
		warnx("%s: %s", src, archive_error_string(a));
		rc = -1;
	}
	archive_read_free(a);
	return rc;
}

static void
usage(void)
{
	fprintf(stderr,
	    "usage: ditto [-v] [-n] src dst\n"
	    "       ditto -c [-z | -j | --format fmt] [-k] src dst\n"
	    "       ditto -x [-k] src dst\n");
	exit(1);
}

int main(int argc, char *argv[])
{
	static const struct option longopts[] = {
		{ "create", no_argument, NULL, 'c' },
		{ "extract", no_argument, NULL, 'x' },
		{ "keepParent", no_argument, NULL, 'k' },
		{ "zlib-compressed", no_argument, NULL, 'z' },
		{ "bzip2-compressed", no_argument, NULL, 'j' },
		{ "format", required_argument, NULL, 'F' },
		{ "norsrc", no_argument, NULL, 'r' },
		{ "noqtn", no_argument, NULL, 'q' },
		{ "verbose", no_argument, NULL, 'v' },
		{ "nooverwrite", no_argument, NULL, 'n' },
		{ "help", no_argument, NULL, 'h' },
		{ NULL, 0, NULL, 0 }
	};
	int ch, rc;

	while ((ch = getopt_long(argc, argv, "cxkzjvnh", longopts, NULL)) != -1) {
		switch (ch) {
		case 'c':
			opt_create = 1;
			break;
		case 'x':
			opt_extract = 1;
			break;
		case 'k':
			opt_keep_parent = 1;
			break;
		case 'z':
			opt_zip = 1;
			break;
		case 'j':
			break;
		case 'F':
			opt_format = optarg;
			break;
		case 'r':
		case 'q':
			break;
		case 'v':
			opt_verbose = 1;
			break;
		case 'n':
			opt_no_overwrite = 1;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc != 2)
		usage();
	if (opt_create)
		rc = do_create(argv[0], argv[1]);
	else if (opt_extract)
		rc = do_extract(argv[0], argv[1]);
	else
		rc = copy_path(argv[0], argv[1]);
	return rc == 0 ? 0 : 1;
}
