/*-
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * login(1) for ravynOS: the multi-user console login that getty(8) execs.
 * Deliberately small -- no utmp/utmpx accounting, no PAM, no Kerberos -- but
 * it does the parts the console gate needs: read the name, check the local
 * password field, become the user, and exec the login shell.
 */

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <termios.h>
#include <unistd.h>
#include <utmpx.h>

#define EDEN_AUTH_BIN "/usr/libexec/eden-auth"

/* Verify a console password through the shared PBKDF2-capable helper instead
 * of libSystem crypt(3), which only handles legacy 8-character hashes. */
static int
verify_with_eden_auth(const char *user, const char *password)
{
	int pfd[2];
	pid_t pid;
	int status;
	size_t len, off;
	struct sigaction sa, oldpipe;

	if (user == NULL || user[0] == '\0' || password == NULL)
		return (0);
	if (access(EDEN_AUTH_BIN, X_OK) != 0)
		return (0);
	if (pipe(pfd) != 0)
		return (0);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	(void)sigaction(SIGPIPE, &sa, &oldpipe);

	pid = fork();
	if (pid < 0) {
		(void)sigaction(SIGPIPE, &oldpipe, NULL);
		close(pfd[0]);
		close(pfd[1]);
		return (0);
	}
	if (pid == 0) {
		int devnull;

		close(pfd[1]);
		if (dup2(pfd[0], STDIN_FILENO) == -1)
			_exit(127);
		if (pfd[0] != STDIN_FILENO)
			close(pfd[0]);
		devnull = open("/dev/null", O_WRONLY);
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
	len = strlen(password);
	off = 0;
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

	status = 0;
	while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
		;
	(void)sigaction(SIGPIPE, &oldpipe, NULL);
	return (WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void
usage(void)
{
	fprintf(stderr, "usage: login [-flpq] [-h hostname] [user [prog [args ...]]]\n");
	exit(1);
}

/* Fallback lookup in /etc/eden-passwd (master.passwd format) when getpwnam()
 * does not know about a desktop user such as 'eden'. */
static struct passwd *
lookup_passwd_file(const char *path, const char *name, struct passwd *out, char *buf,
    size_t buflen)
{
	FILE *f;
	char *p, *fields[10];
	int nf;

	f = fopen(path, "r");
	if (f == NULL)
		return (NULL);
	while (fgets(buf, (int)buflen, f) != NULL) {
		if (buf[0] == '#' || buf[0] == '\n' || buf[0] == '\0')
			continue;
		p = strpbrk(buf, "\r\n");
		if (p != NULL)
			*p = '\0';
		nf = 0;
		p = buf;
		while (nf < 10) {
			fields[nf++] = p;
			p = strchr(p, ':');
			if (p == NULL)
				break;
			*p++ = '\0';
		}
		if (nf < 7 || strcmp(fields[0], name) != 0)
			continue;
		fclose(f);
		memset(out, 0, sizeof(*out));
		out->pw_name = fields[0];
		out->pw_passwd = fields[1];
		out->pw_uid = (uid_t)strtoul(fields[2], NULL, 10);
		out->pw_gid = (gid_t)strtoul(fields[3], NULL, 10);
		/* master.passwd has 10 fields (dir=8, shell=9); passwd has 7 (dir=5, shell=6). */
		if (nf >= 10) {
			out->pw_dir = fields[8];
			out->pw_shell = fields[9];
		} else {
			out->pw_dir = fields[5];
			out->pw_shell = fields[6];
		}
		return (out);
	}
	fclose(f);
	return (NULL);
}

static struct passwd *
lookup_eden_passwd(const char *name, struct passwd *out, char *buf, size_t buflen)
{
	struct passwd *pw;

	pw = lookup_passwd_file("/etc/eden-passwd", name, out, buf, buflen);
	if (pw == NULL)
		pw = lookup_passwd_file("/etc/master.passwd", name, out, buf, buflen);
	return (pw);
}

/* Read one line from stdin, strip CR/LF.  Used when getty did not pass a name
 * (e.g. a bare `login` at a shell). */
static int
readname(char *buf, size_t len)
{
	size_t n = 0;
	int c;

	while ((c = getchar()) != EOF && c != '\n') {
		if (c == '\r')
			continue;
		if (n + 1 < len)
			buf[n++] = (char)c;
	}
	buf[n] = '\0';
	return (n > 0);
}

/* Write the USER_PROCESS utmpx record (who/w/users read it).  Best effort:
 * a missing /var/run/utmpx must never block a login. */
static void
record_login(const char *user)
{
	struct utmpx ut;
	const char *tty;
	char *t;

	memset(&ut, 0, sizeof(ut));
	strlcpy(ut.ut_user, user, sizeof(ut.ut_user));
	t = ttyname(STDIN_FILENO);
	tty = (t != NULL) ? t : "/dev/console";
	if (strncmp(tty, "/dev/", 5) == 0)
		tty += 5;
	strlcpy(ut.ut_line, tty, sizeof(ut.ut_line));
	/* ut_id: last 4 chars of the line name */
	if (strlen(tty) > sizeof(ut.ut_id))
		memcpy(ut.ut_id, tty + strlen(tty) - sizeof(ut.ut_id), sizeof(ut.ut_id));
	else
		memcpy(ut.ut_id, tty, strlen(tty));
	ut.ut_pid = getpid();
	ut.ut_type = USER_PROCESS;
	gettimeofday(&ut.ut_tv, NULL);
	setutxent();
	if (pututxline(&ut) == NULL)
		fprintf(stderr, "[getty] WARN: login: utmpx record: %s\n", strerror(errno));
	endutxent();
}

static void
refuse(void)
{
	sleep(1);
	fprintf(stderr, "Login incorrect\n");
	exit(1);
}

int
main(int argc, char *argv[])
{
	struct passwd *pw, eden_pw, auth_pw;
	char eden_buf[512], auth_buf[512];
	char name[256], shell[MAXPATHLEN], arg0[MAXPATHLEN];
	char user_dir[MAXPATHLEN], user_shell[MAXPATHLEN];
	uid_t user_uid;
	gid_t user_gid;
	const char *base;
	char *passwd;
	int ch, fflag = 0, lflag = 0, pflag = 0;

	while ((ch = getopt(argc, argv, "flpqh:")) != -1) {
		switch (ch) {
		case 'f':	/* getty -al / terminal emulators: already authenticated */
			fflag = 1;
			break;
		case 'l':	/* macOS login(1): do not prepend '-' to shell argv[0] */
			lflag = 1;
			break;
		case 'p':	/* preserve environment */
			pflag = 1;
			break;
		case 'q':	/* quiet: suppress last login / motd */
			break;
		case 'h':	/* remote hostname (accepted for macOS compat) */
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;

	/*
	 * launchd starts jobs in their own session with no controlling tty and
	 * getty uses the "-" (fds already open) path, so claim the console here.
	 * setsid() fails harmlessly when we are already a session leader (e.g.
	 * inside a terminal emulator PTY).
	 */
	(void)setsid();
	(void)ioctl(STDIN_FILENO, TIOCSCTTY, (char *)NULL);

	if (argc > 0) {
		snprintf(name, sizeof(name), "%s", argv[0]);
	} else {
		printf("login: ");
		fflush(stdout);
		if (!readname(name, sizeof(name)))
			return (1);
	}

	pw = getpwnam(name);
	if (pw == NULL)
		pw = lookup_eden_passwd(name, &eden_pw, eden_buf, sizeof(eden_buf));
	if (pw == NULL)
		refuse();

	if (geteuid() != 0 && !(fflag && pw->pw_uid == getuid()) && !pflag) {
		fprintf(stderr, "[getty] ERROR: login: permission denied\n");
		return (1);
	}

	/* Copy what we need: getpwnam()'s storage is static and getpass() may
	 * clobber it.  Prefer the real password database over passwd(5) placeholders. */
	snprintf(user_dir, sizeof(user_dir), "%s",
	    pw->pw_dir != NULL ? pw->pw_dir : "/");
	snprintf(user_shell, sizeof(user_shell), "%s",
	    pw->pw_shell != NULL ? pw->pw_shell : "/bin/sh");
	user_uid = pw->pw_uid;
	user_gid = pw->pw_gid;
	if (lookup_eden_passwd(name, &auth_pw, auth_buf, sizeof(auth_buf)) != NULL)
		pw = &auth_pw;
	passwd = strdup(pw->pw_passwd != NULL ? pw->pw_passwd : "");
	if (passwd == NULL)
		refuse();

	if (!fflag && passwd[0] != '\0') {
		char *given;

		if (passwd[0] == '*' || passwd[0] == '!')
			refuse();
		given = getpass("Password: ");
		if (!verify_with_eden_auth(name, given != NULL ? given : ""))
			refuse();
	}
	free(passwd);

	if (user_dir[0] != '\0') {
		if (chdir(user_dir) == -1)
			(void)chdir("/");
	} else {
		(void)chdir("/");
	}

	if (geteuid() == 0) {
		record_login(name);
		(void)initgroups(name, user_gid);
		if (setgid(user_gid) == -1 || setuid(user_uid) == -1) {
			fprintf(stderr, "[getty] ERROR: login: setuid: %s\n", strerror(errno));
			return (1);
		}
	}

	int overwrite = pflag ? 0 : 1;
	setenv("HOME", user_dir[0] != '\0' ? user_dir : "/", overwrite);
	setenv("SHELL", user_shell[0] != '\0' ? user_shell : "/bin/sh", overwrite);
	setenv("USER", name, 1);
	setenv("LOGNAME", name, 1);
	/* Homebrew's prefix is user-writable: search it last, and never for root. */
	setenv("PATH", user_uid == 0 ?
	    "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" :
	    "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin", overwrite);
	if (getenv("TERM") == NULL)
		setenv("TERM", "xterm-256color", 1);

	/* macOS login(1): optional [prog [args...]] after username (used by Alacritty,
	 * iTerm2, Terminal.app, etc.: `login -flp <user> /bin/zsh ...`). */
	if (argc > 1) {
		execvp(argv[1], &argv[1]);
		fprintf(stderr, "[getty] ERROR: login: exec %s: %s\n", argv[1], strerror(errno));
		return (1);
	}

	snprintf(shell, sizeof(shell), "%s",
	    user_shell[0] != '\0' ? user_shell : "/bin/sh");
	base = strrchr(shell, '/');
	base = (base != NULL) ? base + 1 : shell;
	if (lflag)
		snprintf(arg0, sizeof(arg0), "%s", base);
	else
		snprintf(arg0, sizeof(arg0), "-%s", base);

	execl(shell, arg0, (char *)NULL);
	fprintf(stderr, "[getty] ERROR: login: exec %s: %s\n", shell, strerror(errno));
	return (1);
}
