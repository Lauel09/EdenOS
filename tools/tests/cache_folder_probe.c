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
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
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


/* ---- security regression checks (run as root: --security) ---------------- */
#define VICTIM_UID 4242
#define VICTIM_GID 4242
#define ATTACKER_UID 65534
#define ATTACKER_GID 65534
#define VICTIM_HASH "918dc469ff6324a454ce"
#define VICTIM_BUCKET "91"

static int sec_checks, sec_fails;

static void
check(const char *name, int ok)
{
	sec_checks++;
	if (!ok)
		sec_fails++;
	printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static void
rm_rf(const char *path)
{
	struct stat st;
	if (lstat(path, &st) != 0)
		return;
	if (S_ISDIR(st.st_mode)) {
		DIR *d = opendir(path);
		if (d != NULL) {
			struct dirent *de;
			char child[PATH_MAX];
			while ((de = readdir(d)) != NULL) {
				if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
					continue;
				snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
				rm_rf(child);
			}
			closedir(d);
		}
		rmdir(path);
	} else {
		unlink(path);
	}
}

static int
run_confstr_as(uid_t uid, gid_t gid, int which, char *out, size_t outlen)
{
	int fds[2];
	pid_t pid;
	int status = 0;
	ssize_t n;
	size_t total = 0;

	out[0] = '\0';
	if (pipe(fds) != 0)
		return 0;
	pid = fork();
	if (pid < 0) {
		close(fds[0]);
		close(fds[1]);
		return 0;
	}
	if (pid == 0) {
		char buf[1024];
		size_t nconf;
		close(fds[0]);
		unsetenv("TMPDIR");
		if (setgid(gid) != 0 || setuid(uid) != 0)
			_exit(2);
		nconf = confstr(which, buf, sizeof(buf));
		if (nconf > 0 && nconf <= sizeof(buf)) {
			write(fds[1], buf, strlen(buf));
			_exit(0);
		}
		_exit(1);
	}
	close(fds[1]);
	while ((n = read(fds[0], out + total, outlen - 1 - total)) > 0) {
		total += (size_t)n;
		if (total >= outlen - 1)
			break;
	}
	out[total] = '\0';
	close(fds[0]);
	waitpid(pid, &status, 0);
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static int
run_program_as(uid_t uid, gid_t gid, const char *path, char *out, size_t outlen)
{
	int fds[2];
	pid_t pid;
	int status = 0;
	ssize_t n;
	size_t total = 0;

	out[0] = '\0';
	if (pipe(fds) != 0)
		return 0;
	pid = fork();
	if (pid < 0) {
		close(fds[0]);
		close(fds[1]);
		return 0;
	}
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		unsetenv("TMPDIR");
		if (setgid(gid) != 0 || setuid(uid) != 0)
			_exit(2);
		execl(path, path, (char *)NULL);
		_exit(127);
	}
	close(fds[1]);
	while ((n = read(fds[0], out + total, outlen - 1 - total)) > 0) {
		total += (size_t)n;
		if (total >= outlen - 1)
			break;
	}
	out[total] = '\0';
	close(fds[0]);
	waitpid(pid, &status, 0);
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static void
security_tests(void)
{
	char hash_path[PATH_MAX], leaf_path[PATH_MAX], target[PATH_MAX];
	char out[1024], link_target[PATH_MAX];
	struct stat st;
	int ok;

	snprintf(hash_path, sizeof(hash_path), "/var/folders/%s/%s",
	    VICTIM_BUCKET, VICTIM_HASH);
	snprintf(leaf_path, sizeof(leaf_path), "%s/0", hash_path);
	snprintf(target, sizeof(target), "/tmp/dirhelper-security-target-%d", (int)getpid());
	mkdir(target, 0755);

	/* Image pre-creation: root's and existing user's trees are present. */
	ok = lstat("/var/folders/41/419c815e5d47cd6a75b6", &st) == 0 &&
	    S_ISDIR(st.st_mode) && st.st_uid == 0 && (st.st_mode & 07777) == 0700;
	check("image_root_tree_precreated", ok);
	ok = lstat("/var/folders/52/528d2c744de895454324", &st) == 0 &&
	    S_ISDIR(st.st_mode) && st.st_uid == 501 && (st.st_mode & 07777) == 0700;
	check("image_eden_tree_precreated", ok);

	/* 1. Planted symlink at the predictable hash directory. */
	rm_rf(hash_path);
	symlink(target, hash_path);
	ok = run_confstr_as(VICTIM_UID, VICTIM_GID, _CS_DARWIN_USER_DIR, out, sizeof(out));
	check("planted_hash_symlink_rejected", !ok);
	ok = run_program_as(VICTIM_UID, VICTIM_GID, "/usr/libexec/eden-userdirs", out, sizeof(out));
	check("userdirs_planted_hash_symlink_rejected", !ok && out[0] == '\0');
	snprintf(link_target, sizeof(link_target), "%s/0", target);
	check("planted_hash_symlink_not_followed", lstat(link_target, &st) != 0);
	rm_rf(hash_path);

	/* 2. Foreign-owned directory at the predictable hash path. */
	mkdir(hash_path, 0700);
	chown(hash_path, ATTACKER_UID, ATTACKER_GID);
	ok = run_confstr_as(VICTIM_UID, VICTIM_GID, _CS_DARWIN_USER_DIR, out, sizeof(out));
	check("foreign_hash_directory_rejected", !ok);
	ok = run_program_as(VICTIM_UID, VICTIM_GID, "/usr/libexec/eden-userdirs", out, sizeof(out));
	check("userdirs_foreign_hash_directory_rejected", !ok && out[0] == '\0');
	ok = lstat(hash_path, &st) == 0 && S_ISDIR(st.st_mode) &&
	    st.st_uid == ATTACKER_UID;
	check("foreign_hash_directory_not_adopted", ok);
	rm_rf(hash_path);

	/* 3. Planted symlink at the leaf directory under a valid user hash. */
	mkdir(hash_path, 0700);
	chown(hash_path, VICTIM_UID, VICTIM_GID);
	symlink(target, leaf_path);
	ok = run_confstr_as(VICTIM_UID, VICTIM_GID, _CS_DARWIN_USER_DIR, out, sizeof(out));
	check("planted_leaf_symlink_rejected", !ok);
	ok = run_program_as(VICTIM_UID, VICTIM_GID, "/usr/libexec/eden-userdirs", out, sizeof(out));
	check("userdirs_planted_leaf_symlink_rejected", !ok && out[0] == '\0');
	snprintf(link_target, sizeof(link_target), "%s/0", target);
	check("planted_leaf_symlink_not_followed", lstat(link_target, &st) != 0);
	rm_rf(hash_path);

	/* 4. Foreign-owned leaf directory under the victim's hash directory. */
	mkdir(hash_path, 0700);
	chown(hash_path, VICTIM_UID, VICTIM_GID);
	mkdir(leaf_path, 0700);
	chown(leaf_path, ATTACKER_UID, ATTACKER_GID);
	ok = run_confstr_as(VICTIM_UID, VICTIM_GID, _CS_DARWIN_USER_DIR, out, sizeof(out));
	check("foreign_leaf_directory_rejected", !ok);
	ok = run_program_as(VICTIM_UID, VICTIM_GID, "/usr/libexec/eden-userdirs", out, sizeof(out));
	check("userdirs_foreign_leaf_directory_rejected", !ok && out[0] == '\0');
	ok = lstat(leaf_path, &st) == 0 && S_ISDIR(st.st_mode) &&
	    st.st_uid == ATTACKER_UID;
	check("foreign_leaf_directory_not_adopted", ok);
	rm_rf(hash_path);

	/* 5. Normal victim creation succeeds and is owned by the victim. */
	ok = run_confstr_as(VICTIM_UID, VICTIM_GID, _CS_DARWIN_USER_DIR, out, sizeof(out));
	check("victim_creation_succeeds", ok &&
	    strcmp(out, "/var/folders/91/918dc469ff6324a454ce/0/") == 0);
	ok = lstat(leaf_path, &st) == 0 && S_ISDIR(st.st_mode) &&
	    st.st_uid == VICTIM_UID && (st.st_mode & 07777) == 0700;
	check("victim_tree_owned_by_victim", ok);
	rm_rf(hash_path);
	ok = run_program_as(VICTIM_UID, VICTIM_GID, "/usr/libexec/eden-userdirs", out, sizeof(out));
	if (!(ok && strcmp(out, "/var/folders/91/918dc469ff6324a454ce/T/\n") == 0))
		printf("DETAIL userdirs_creation ok=%d out=[%s]\n", ok, out);
	check("userdirs_creation_succeeds",
	    ok && strcmp(out, "/var/folders/91/918dc469ff6324a454ce/T/\n") == 0);
	ok = lstat(leaf_path, &st) == 0 && S_ISDIR(st.st_mode) &&
	    st.st_uid == VICTIM_UID && (st.st_mode & 07777) == 0700;
	check("userdirs_tree_owned_by_victim", ok);
	rm_rf(hash_path);
	rm_rf(target);
	printf("SECURITY_CHECKS=%d\nSECURITY_FAILS=%d\n", sec_checks, sec_fails);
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
	if (argc > 1 && strcmp(argv[1], "--security") == 0) {
		if (geteuid() != 0) {
			printf("SECURITY requires root\n");
			return 2;
		}
		security_tests();
		return sec_fails ? 1 : 0;
	}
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
