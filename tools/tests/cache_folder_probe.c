/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/*
 * cache_folder_probe.c - guest probe for confstr(_CS_DARWIN_USER_*).
 *
 * Usage: cache_probe [/var/folders/<2-char>/<hash>/T/]
 *
 * Prints the /var/folders tree owner/mode, tests mkdir() on /var/folders and
 * the bucket (preserving errno before confstr() rewrites it to EIO), then
 * calls confstr() for _CS_DARWIN_USER_DIR, _CS_DARWIN_USER_TEMP_DIR and
 * _CS_DARWIN_USER_CACHE_DIR.  Used both as root and as the desktop user (501)
 * to verify the per-user cache/temp folders after the dirhelper fix.
 */
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void
print_tree(const char *path, int depth)
{
	struct stat st;
	DIR *d;
	struct dirent *de;
	char child[PATH_MAX];

	if (lstat(path, &st) != 0) {
		printf("TREE %s MISSING errno=%d (%s)\n", path, errno, strerror(errno));
		return;
	}
	printf("TREE %s owner=%u:%u mode=%04o\n", path, (unsigned)st.st_uid,
	    (unsigned)st.st_gid, (unsigned)(st.st_mode & 07777));
	if (depth >= 4 || !S_ISDIR(st.st_mode))
		return;
	d = opendir(path);
	if (!d)
		return;
	while ((de = readdir(d)) != NULL) {
		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
			continue;
		snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
		print_tree(child, depth + 1);
	}
	closedir(d);
}

int
main(int argc, char **argv)
{
	char prefix[PATH_MAX];
	char leaf[PATH_MAX];
	int r, e;
	static const struct {
		int name;
		const char *label;
	} names[] = {
		{ _CS_DARWIN_USER_DIR, "0" },
		{ _CS_DARWIN_USER_TEMP_DIR, "T" },
		{ _CS_DARWIN_USER_CACHE_DIR, "C" },
	};
	size_t i;

	printf("PROBE uid=%d euid=%d gid=%d egid=%d argc=%d\n",
	    (int)getuid(), (int)geteuid(), (int)getgid(), (int)getegid(), argc);
	print_tree("/var/folders", 0);

	prefix[0] = '\0';
	if (argc > 1) {
		const char *rest = argv[1];
		if (!strncmp(rest, "/var/folders/", 13) && strlen(rest) >= 21) {
			snprintf(prefix, sizeof(prefix), "/var/folders/%.*s", 2, rest + 13);
			snprintf(leaf, sizeof(leaf), "%s", rest);
			printf("ARG path=%s prefix=%s\n", leaf, prefix);
		}
	}
	errno = 0;
	r = mkdir("/var/folders", 0755);
	e = errno;
	printf("MKDIR /var/folders rc=%d errno=%d (%s)\n", r, e, strerror(e));
	if (prefix[0]) {
		errno = 0;
		r = mkdir(prefix, 0700);
		e = errno;
		printf("MKDIR %s mode=0700 rc=%d errno=%d (%s)\n", prefix, r, e,
		    strerror(e));
	}

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		char buf[1024];
		size_t n;
		memset(buf, 0, sizeof(buf));
		errno = 0;
		n = confstr(names[i].name, buf, sizeof(buf));
		e = errno;
		printf("CONFSTR %s result=%zu errno=%d (%s) value=%s\n",
		    names[i].label, n, e, strerror(e), n ? buf : "");
	}
	print_tree("/var/folders", 0);
	return 0;
}
