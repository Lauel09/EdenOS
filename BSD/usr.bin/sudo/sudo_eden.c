/*-
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * sudo(8) for EdenOS: security-hardened privilege escalation tool backed by
 * /usr/libexec/eden-auth and /etc/sudoers.
 */
#include "sudo_policy.h"

#include <sys/param.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#define EDEN_AUTH_BIN   "/usr/libexec/eden-auth"
#define SUDOERS_PATH    "/etc/sudoers"
#define SUDO_TICKET_DIR "/var/db/sudo/ts"
#define MAX_SUDOERS_SZ  (64 * 1024)

static void
usage(FILE *fp)
{
	fprintf(fp,
	    "usage: sudo [-h] [-k] [-n] [-v] [-i | -s] [-u user] [--] [command [arg ...]]\n");
}

static void
secure_zero(void *p, size_t n)
{
	volatile unsigned char *vp = (volatile unsigned char *)p;
	while (n-- > 0)
		*vp++ = 0;
}

static struct passwd *
lookup_passwd_file(const char *path, const char *name, uid_t uid, bool by_uid,
    struct passwd *out, char *buf, size_t buflen)
{
	FILE *f = fopen(path, "r");
	if (f == NULL)
		return NULL;
	while (fgets(buf, (int)buflen, f) != NULL) {
		if (buf[0] == '#' || buf[0] == '\n' || buf[0] == '\0')
			continue;
		char *p = strpbrk(buf, "\r\n");
		if (p != NULL)
			*p = '\0';
		char *fields[10];
		int nf = 0;
		p = buf;
		while (nf < 10) {
			fields[nf++] = p;
			p = strchr(p, ':');
			if (p == NULL)
				break;
			*p++ = '\0';
		}
		if (nf < 7)
			continue;
		uid_t row_uid = (uid_t)strtoul(fields[2], NULL, 10);
		if (by_uid ? (row_uid != uid) : (name == NULL || strcmp(fields[0], name) != 0))
			continue;
		fclose(f);
		memset(out, 0, sizeof(*out));
		out->pw_name = fields[0];
		out->pw_passwd = fields[1];
		out->pw_uid = row_uid;
		out->pw_gid = (gid_t)strtoul(fields[3], NULL, 10);
		if (nf >= 10) {
			out->pw_dir = fields[8];
			out->pw_shell = fields[9];
		} else {
			out->pw_dir = fields[5];
			out->pw_shell = fields[6];
		}
		if (out->pw_uid != 0 && strcmp(out->pw_dir, "/var/root") == 0) {
			static char home[MAXPATHLEN];
			snprintf(home, sizeof(home), "/Users/%s", out->pw_name);
			out->pw_dir = home;
		}
		return out;
	}
	fclose(f);
	return NULL;
}

static struct passwd *
resolve_user_by_uid(uid_t uid, struct passwd *storage, char *buf, size_t buflen)
{
	struct passwd *pw = getpwuid(uid);
	if (pw != NULL)
		return pw;
	pw = lookup_passwd_file("/etc/eden-passwd", NULL, uid, true, storage, buf, buflen);
	if (pw == NULL)
		pw = lookup_passwd_file("/etc/master.passwd", NULL, uid, true, storage, buf, buflen);
	return pw;
}

static struct passwd *
resolve_user_by_name(const char *name, struct passwd *storage, char *buf, size_t buflen)
{
	struct passwd *pw = getpwnam(name);
	if (pw != NULL)
		return pw;
	pw = lookup_passwd_file("/etc/eden-passwd", name, 0, false, storage, buf, buflen);
	if (pw == NULL)
		pw = lookup_passwd_file("/etc/master.passwd", name, 0, false, storage, buf, buflen);
	return pw;
}

static int
verify_with_eden_auth(const char *user, const char *password)
{
	int pfd[2];
	if (user == NULL || user[0] == '\0' || password == NULL)
		return 0;
	if (access(EDEN_AUTH_BIN, X_OK) != 0)
		return 0;
	if (pipe(pfd) != 0)
		return 0;

	struct sigaction sa, oldpipe;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	(void)sigaction(SIGPIPE, &sa, &oldpipe);

	pid_t pid = fork();
	if (pid < 0) {
		(void)sigaction(SIGPIPE, &oldpipe, NULL);
		close(pfd[0]);
		close(pfd[1]);
		return 0;
	}
	if (pid == 0) {
		close(pfd[1]);
		if (dup2(pfd[0], STDIN_FILENO) == -1)
			_exit(127);
		if (pfd[0] != STDIN_FILENO)
			close(pfd[0]);
		int devnull = open("/dev/null", O_WRONLY);
		if (devnull >= 0) {
			(void)dup2(devnull, STDOUT_FILENO);
			(void)dup2(devnull, STDERR_FILENO);
			if (devnull > STDERR_FILENO)
				close(devnull);
		}
		execl(EDEN_AUTH_BIN, EDEN_AUTH_BIN, user, (char *)NULL);
		_exit(127);
	}

	close(pfd[0]);
	size_t len = strlen(password);
	size_t off = 0;
	while (off < len) {
		ssize_t n = write(pfd[1], password + off, len - off);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		off += (size_t)n;
	}
	(void)write(pfd[1], "\n", 1);
	close(pfd[1]);

	int status = 0;
	while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
		;
	(void)sigaction(SIGPIPE, &oldpipe, NULL);
	return (WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static char *
read_sudoers_file(const char *path)
{
	int fd = open(path, O_RDONLY | O_NOFOLLOW);
	if (fd < 0)
		return NULL;
	struct stat st;
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
	    st.st_uid != 0 || (st.st_mode & 0022) != 0 ||
	    st.st_size <= 0 || st.st_size > MAX_SUDOERS_SZ) {
		close(fd);
		return NULL;
	}
	char *buf = calloc(1, (size_t)st.st_size + 1);
	if (buf == NULL) {
		close(fd);
		return NULL;
	}
	size_t got = 0;
	while (got < (size_t)st.st_size) {
		ssize_t n = read(fd, buf + got, (size_t)st.st_size - got);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			free(buf);
			close(fd);
			return NULL;
		}
		if (n == 0)
			break;
		got += (size_t)n;
	}
	buf[got] = '\0';
	close(fd);
	return buf;
}

static void
ticket_path(uid_t uid, char *out, size_t cap)
{
	snprintf(out, cap, "%s/%u", SUDO_TICKET_DIR, (unsigned int)uid);
}

static bool
check_ticket(uid_t uid)
{
	char path[PATH_MAX];
	ticket_path(uid, path, sizeof(path));
	int fd = open(path, O_RDONLY | O_NOFOLLOW);
	if (fd < 0)
		return false;
	struct stat st;
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
	    st.st_uid != 0 || (st.st_mode & 0077) != 0) {
		close(fd);
		return false;
	}
	char buf[64];
	ssize_t n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0)
		return false;
	buf[n] = '\0';
	char *endp = NULL;
	long long ts = strtoll(buf, &endp, 10);
	if (endp == buf)
		return false;
	return sudo_ticket_valid(ts, (long long)time(NULL), SUDO_TICKET_TTL_SEC);
}

static void
ensure_ticket_dir(void)
{
	(void)mkdir("/var/db", 0755);
	(void)mkdir("/var/db/sudo", 0711);
	if (mkdir(SUDO_TICKET_DIR, 0700) == 0) {
		(void)chown(SUDO_TICKET_DIR, 0, 0);
		(void)chmod(SUDO_TICKET_DIR, 0700);
	}
}

static void
write_ticket(uid_t uid)
{
	ensure_ticket_dir();
	char path[PATH_MAX];
	ticket_path(uid, path, sizeof(path));
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
	if (fd < 0)
		return;
	(void)fchown(fd, 0, 0);
	(void)fchmod(fd, 0600);
	char buf[64];
	int len = snprintf(buf, sizeof(buf), "%lld\n", (long long)time(NULL));
	if (len > 0)
		(void)write(fd, buf, (size_t)len);
	close(fd);
}

static void
remove_ticket(uid_t uid)
{
	char path[PATH_MAX];
	ticket_path(uid, path, sizeof(path));
	(void)unlink(path);
}

static size_t
collect_caller_groups(const struct passwd *caller, const char **names,
    char namebuf[][64], size_t max_groups)
{
	size_t n = 0;
	gid_t gids[SUDO_MAX_GROUPS];
	int ng = (int)max_groups;

	if (getgrouplist(caller->pw_name, (int)caller->pw_gid, (int *)gids, &ng) == -1) {
		gids[0] = caller->pw_gid;
		ng = 1;
	}
	for (int i = 0; i < ng && n < max_groups; i++) {
		struct group *gr = getgrgid(gids[i]);
		if (gr != NULL && gr->gr_name != NULL && gr->gr_name[0] != '\0') {
			snprintf(namebuf[n], sizeof(namebuf[n]), "%s", gr->gr_name);
			names[n] = namebuf[n];
			n++;
		}
	}
	return n;
}

static void
sanitize_env(const struct passwd *caller, const struct passwd *target,
    const char *shell, const char *cmd_str)
{
	char *kept[128];
	size_t nkept = 0;

	if (environ != NULL) {
		for (char **ep = environ; *ep != NULL && nkept < 128; ep++) {
			if (sudo_env_key_allowed(*ep)) {
				char *dup = strdup(*ep);
				if (dup != NULL)
					kept[nkept++] = dup;
			}
		}
	}

	/* Clear existing environment cleanly. */
	static char *empty_env[] = { NULL };
	environ = empty_env;

	for (size_t i = 0; i < nkept; i++) {
		char *eq = strchr(kept[i], '=');
		if (eq != NULL) {
			*eq = '\0';
			setenv(kept[i], eq + 1, 1);
		}
		free(kept[i]);
	}

	const char *home = (target->pw_dir && target->pw_dir[0]) ? target->pw_dir : "/";
	char uidbuf[32], gidbuf[32];
	snprintf(uidbuf, sizeof(uidbuf), "%u", (unsigned int)caller->pw_uid);
	snprintf(gidbuf, sizeof(gidbuf), "%u", (unsigned int)caller->pw_gid);

	setenv("HOME", home, 1);
	setenv("SHELL", shell, 1);
	setenv("USER", target->pw_name, 1);
	setenv("LOGNAME", target->pw_name, 1);
	setenv("PATH", SUDO_DEFAULT_PATH, 1);
	setenv("SUDO_USER", caller->pw_name, 1);
	setenv("SUDO_UID", uidbuf, 1);
	setenv("SUDO_GID", gidbuf, 1);
	if (cmd_str != NULL)
		setenv("SUDO_COMMAND", cmd_str, 1);
}

int
main(int argc, char *argv[])
{
	sudo_opts_t opts;
	char errbuf[256];
	if (sudo_parse_args(argc, argv, &opts, errbuf, sizeof(errbuf)) != 0) {
		fprintf(stderr, "sudo: %s\n", errbuf);
		usage(stderr);
		return 1;
	}
	if (opts.show_help) {
		usage(stdout);
		return 0;
	}

	uid_t caller_uid = getuid();
	if (opts.kill_ticket) {
		if (geteuid() == 0)
			remove_ticket(caller_uid);
		if (!opts.validate_only && !opts.shell_mode && !opts.login_mode &&
		    opts.cmd_index >= argc)
			return 0;
	}

	if (!opts.validate_only && !opts.shell_mode && !opts.login_mode &&
	    opts.cmd_index >= argc) {
		usage(stderr);
		return 1;
	}

	struct passwd caller_st, target_st;
	char caller_buf[512], target_buf[512];
	struct passwd *caller = resolve_user_by_uid(caller_uid, &caller_st, caller_buf, sizeof(caller_buf));
	if (caller == NULL) {
		fprintf(stderr, "sudo: unable to determine calling user (uid %u)\n",
		    (unsigned int)caller_uid);
		return 1;
	}
	/* Copy caller fields before any subsequent getpw* call overwrites static storage. */
	char caller_name[128];
	uid_t c_uid = caller->pw_uid;
	gid_t c_gid = caller->pw_gid;
	snprintf(caller_name, sizeof(caller_name), "%s", caller->pw_name);
	caller_st.pw_name = caller_name;
	caller_st.pw_uid = c_uid;
	caller_st.pw_gid = c_gid;
	caller = &caller_st;

	struct passwd *target = resolve_user_by_name(opts.target_user, &target_st, target_buf, sizeof(target_buf));
	if (target == NULL) {
		fprintf(stderr, "sudo: unknown user: %s\n", opts.target_user);
		return 1;
	}
	char target_name[128], target_dir[MAXPATHLEN], target_shell[MAXPATHLEN];
	uid_t t_uid = target->pw_uid;
	gid_t t_gid = target->pw_gid;
	snprintf(target_name, sizeof(target_name), "%s", target->pw_name);
	snprintf(target_dir, sizeof(target_dir), "%s",
	    (target->pw_dir && target->pw_dir[0]) ? target->pw_dir : "/");
	snprintf(target_shell, sizeof(target_shell), "%s",
	    (target->pw_shell && target->pw_shell[0]) ? target->pw_shell : "/bin/sh");
	target_st.pw_name = target_name;
	target_st.pw_uid = t_uid;
	target_st.pw_gid = t_gid;
	target_st.pw_dir = target_dir;
	target_st.pw_shell = target_shell;
	target = &target_st;

	const char *cmd_arg = (opts.cmd_index < argc) ? argv[opts.cmd_index] : NULL;
	sudo_decision_t decision = { false, false };

	if (caller_uid == 0) {
		decision.allowed = true;
		decision.nopasswd = true;
	} else {
		char *policy_text = read_sudoers_file(SUDOERS_PATH);
		if (policy_text == NULL) {
			fprintf(stderr, "sudo: %s is missing or has unsafe ownership/permissions\n",
			    SUDOERS_PATH);
			return 1;
		}
		const char *gnames[SUDO_MAX_GROUPS];
		char gbuf[SUDO_MAX_GROUPS][64];
		size_t ng = collect_caller_groups(caller, gnames, gbuf, SUDO_MAX_GROUPS);

		sudo_request_t req = {
			.user = caller->pw_name,
			.groups = gnames,
			.ngroups = ng,
			.target_user = target->pw_name,
			.command = (opts.validate_only || opts.shell_mode || opts.login_mode) ? NULL : cmd_arg,
		};
		sudo_eval_policy_text(policy_text, &req, &decision);
		free(policy_text);
	}

	if (!decision.allowed) {
		fprintf(stderr, "sudo: %s is not in the sudoers file. This incident will be reported.\n",
		    caller->pw_name);
		return 1;
	}

	if (caller_uid != 0 && !decision.nopasswd) {
		bool need_pw = opts.kill_ticket || !check_ticket(caller_uid);
		if (need_pw) {
			if (opts.non_interactive) {
				fprintf(stderr, "sudo: a password is required\n");
				return 1;
			}
			char prompt[160];
			snprintf(prompt, sizeof(prompt), "[sudo] password for %s: ", caller->pw_name);
			int ok = 0;
			for (int attempt = 0; attempt < 3; attempt++) {
				char *pw = getpass(prompt);
				if (pw == NULL)
					break;
				ok = verify_with_eden_auth(caller->pw_name, pw);
				secure_zero(pw, strlen(pw));
				if (ok)
					break;
				if (attempt < 2)
					fprintf(stderr, "Sorry, try again.\n");
			}
			if (!ok) {
				sleep(1);
				fprintf(stderr, "sudo: 3 incorrect password attempts\n");
				return 1;
			}
			if (geteuid() == 0)
				write_ticket(caller_uid);
		}
	}

	if (opts.validate_only)
		return 0;

	if (geteuid() == 0) {
		if (initgroups(target->pw_name, target->pw_gid) == -1 && errno != EPERM) {
			fprintf(stderr, "sudo: initgroups: %s\n", strerror(errno));
			return 1;
		}
		if (setgid(target->pw_gid) == -1 || setuid(target->pw_uid) == -1) {
			fprintf(stderr, "sudo: unable to switch to %s: %s\n",
			    target->pw_name, strerror(errno));
			return 1;
		}
	}

	const char *shell = target->pw_shell;
	if (!opts.login_mode) {
		const char *env_sh = getenv("SHELL");
		if (env_sh != NULL && env_sh[0] == '/')
			shell = env_sh;
	}

	sanitize_env(caller, target, shell, cmd_arg ? cmd_arg : shell);

	if (opts.login_mode) {
		if (chdir(target->pw_dir) == -1)
			(void)chdir("/");
	}

	if (opts.shell_mode || opts.login_mode) {
		char arg0[MAXPATHLEN];
		const char *base = strrchr(shell, '/');
		base = base ? base + 1 : shell;
		if (opts.login_mode)
			snprintf(arg0, sizeof(arg0), "-%s", base);
		else
			snprintf(arg0, sizeof(arg0), "%s", shell);

		if (opts.cmd_index < argc) {
			/* Build single shell command string from remaining args. */
			size_t total = 1;
			for (int i = opts.cmd_index; i < argc; i++)
				total += strlen(argv[i]) + 1;
			char *cmd = calloc(1, total);
			if (cmd == NULL) {
				fprintf(stderr, "sudo: out of memory\n");
				return 1;
			}
			for (int i = opts.cmd_index; i < argc; i++) {
				if (i > opts.cmd_index)
					strcat(cmd, " ");
				strcat(cmd, argv[i]);
			}
			execl(shell, arg0, "-c", cmd, (char *)NULL);
		} else {
			execl(shell, arg0, (char *)NULL);
		}
		fprintf(stderr, "sudo: %s: %s\n", shell, strerror(errno));
		return 127;
	}

	execvp(argv[opts.cmd_index], &argv[opts.cmd_index]);
	fprintf(stderr, "sudo: %s: %s\n", argv[opts.cmd_index], strerror(errno));
	return (errno == ENOENT) ? 127 : 126;
}
