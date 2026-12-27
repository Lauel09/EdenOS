/*-
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * su(1) for EdenOS: switch user through the shared eden-auth helper so
 * PBKDF2-SHA512 password hashes are verified consistently with login(1) and
 * loginwindow(8).
 */

#include <sys/param.h>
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

#define EDEN_AUTH_BIN "/usr/libexec/eden-auth"

static void
usage(void)
{
	fprintf(stderr, "usage: su [-lm] [-s shell] [-c command] [user [args ...]]\n");
	exit(1);
}

static struct passwd *
lookup_passwd_file(const char *path, const char *name, struct passwd *out, char *buf, size_t buflen)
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
		if (nf >= 10) {
			out->pw_dir = fields[8];
			out->pw_shell = fields[9];
		} else {
			out->pw_dir = fields[5];
			out->pw_shell = fields[6];
		}
		/* Old dev entries listed /var/root for eden; use the real home. */
		if (out->pw_uid != 0 && strcmp(out->pw_dir, "/var/root") == 0) {
			static char home[MAXPATHLEN];
			snprintf(home, sizeof(home), "/Users/%s", out->pw_name);
			out->pw_dir = home;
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

int
main(int argc, char *argv[])
{
	struct passwd *pw, eden_pw, auth_pw;
	char eden_buf[512], auth_buf[512];
	const char *target = "root";
	const char *command = NULL;
	const char *shell_opt = NULL;
	int ch, lflag = 0, mflag = 0;

	while ((ch = getopt(argc, argv, "lc:mps:")) != -1) {
		switch (ch) {
		case 'l':
			lflag = 1;
			break;
		case 'm':
		case 'p':
			mflag = 1;
			break;
		case 'c':
			command = optarg;
			break;
		case 's':
			shell_opt = optarg;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc > 0 && strcmp(argv[0], "-") == 0) {
		lflag = 1;
		argc--;
		argv++;
	}
	if (argc > 0) {
		target = argv[0];
		argc--;
		argv++;
	}

	pw = getpwnam(target);
	if (pw == NULL)
		pw = lookup_eden_passwd(target, &eden_pw, eden_buf, sizeof(eden_buf));
	if (pw == NULL) {
		fprintf(stderr, "su: %s: no such user\n", target);
		return (1);
	}

	if (getuid() != 0) {
		char *given;
		const char *stored = NULL;
		struct passwd *auth = lookup_eden_passwd(target, &auth_pw, auth_buf,
		    sizeof(auth_buf));

		if (auth != NULL)
			stored = auth->pw_passwd;
		else if (pw->pw_passwd != NULL)
			stored = pw->pw_passwd;
		/* Non-root callers need a real, unlocked password hash. */
		if (stored == NULL || stored[0] == '\0' ||
		    stored[0] == '*' || stored[0] == '!') {
			sleep(1);
			fprintf(stderr, "su: Sorry\n");
			return (1);
		}
		given = getpass("Password: ");
		if (!verify_with_eden_auth(target, given != NULL ? given : "")) {
			sleep(1);
			fprintf(stderr, "su: Sorry\n");
			return (1);
		}
	}

	const char *shell = shell_opt;
	if (shell == NULL || shell[0] == '\0')
		shell = (pw->pw_shell != NULL && pw->pw_shell[0] != '\0') ? pw->pw_shell : "/bin/sh";
	const char *home = (pw->pw_dir != NULL && pw->pw_dir[0] != '\0') ? pw->pw_dir : "/";

	if (geteuid() == 0) {
		if (initgroups(pw->pw_name, pw->pw_gid) == -1 && errno != EPERM)
			fprintf(stderr, "su: initgroups: %s\n", strerror(errno));
		if (setgid(pw->pw_gid) == -1 || setuid(pw->pw_uid) == -1) {
			fprintf(stderr, "su: setuid: %s\n", strerror(errno));
			return (1);
		}
	}

	if (!mflag) {
		setenv("HOME", home, 1);
		setenv("SHELL", shell, 1);
		setenv("USER", pw->pw_name, 1);
		setenv("LOGNAME", pw->pw_name, 1);
		setenv("PATH", pw->pw_uid == 0 ?
		    "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" :
		    "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin", 1);
	}
	if (lflag) {
		if (chdir(home) == -1)
			(void)chdir("/");
	}

	if (command != NULL) {
		char arg0[MAXPATHLEN];
		const char *base = strrchr(shell, '/');

		if (lflag) {
			base = (base != NULL) ? base + 1 : shell;
			snprintf(arg0, sizeof(arg0), "-%s", base);
		} else {
			snprintf(arg0, sizeof(arg0), "%s", shell);
		}
		execl(shell, arg0, "-c", command, (char *)NULL);
	} else if (argc > 0) {
		char arg0[MAXPATHLEN];
		const char *base = strrchr(shell, '/');
		char **sargs;
		int i;

		if (lflag) {
			base = (base != NULL) ? base + 1 : shell;
			snprintf(arg0, sizeof(arg0), "-%s", base);
		} else {
			snprintf(arg0, sizeof(arg0), "%s", shell);
		}
		sargs = calloc((size_t)argc + 2, sizeof(char *));
		if (sargs == NULL) {
			fprintf(stderr, "su: out of memory\n");
			return (1);
		}
		sargs[0] = arg0;
		for (i = 0; i < argc; i++)
			sargs[i + 1] = argv[i];
		execv(shell, sargs);
	} else {
		char arg0[MAXPATHLEN];
		const char *base = strrchr(shell, '/');

		if (lflag) {
			base = (base != NULL) ? base + 1 : shell;
			snprintf(arg0, sizeof(arg0), "-%s", base);
		} else {
			snprintf(arg0, sizeof(arg0), "%s", shell);
		}
		execl(shell, arg0, (char *)NULL);
	}
	fprintf(stderr, "su: %s: %s\n", shell, strerror(errno));
	return (1);
}
