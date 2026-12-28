/*
 * SPDX-License-Identifier: ISC
 *
 * Copyright (c) 1999-2005, 2010-2015 Todd C. Miller <Todd.Miller@sudo.ws>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 * Sponsored in part by the Defense Advanced Research Projects
 * Agency (DARPA) and Air Force Research Laboratory, Air Force
 * Materiel Command, USAF, under agreement number F39502-99-1-0512.
 */

/*
 * This is an open source non-commercial project. Dear PVS-Studio, please check it.
 * PVS-Studio Static Code Analyzer for C, C++ and C#: http://www.viva64.com
 */

#include <config.h>

#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>

#include <sudoers.h>
#include "sudo_auth.h"

#define EDEN_AUTH_BIN		"/usr/libexec/eden-auth"

/* Verify through eden-auth so PBKDF2-SHA512 (and legacy hashes) use one
 * implementation instead of sudo's built-in crypt() path. */
static int
sudo_eden_auth_verify(const char *user, const char *pass)
{
    struct sigaction sa, oldpipe;
    int pfd[2], status;
    pid_t pid;
    size_t len, off;

    if (user == NULL || user[0] == '\0' || pass == NULL)
	return AUTH_FAILURE;
    if (access(EDEN_AUTH_BIN, X_OK) != 0)
	return AUTH_FAILURE;
    if (pipe(pfd) != 0)
	return AUTH_FAILURE;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_IGN;
    (void)sigaction(SIGPIPE, &sa, &oldpipe);

    pid = fork();
    if (pid < 0) {
	(void)sigaction(SIGPIPE, &oldpipe, NULL);
	close(pfd[0]);
	close(pfd[1]);
	return AUTH_FAILURE;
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
    len = strlen(pass);
    off = 0;
    while (off < len) {
	ssize_t n = write(pfd[1], pass + off, len - off);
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
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? AUTH_SUCCESS : AUTH_FAILURE;
}

int
sudo_passwd_init(const struct sudoers_context *ctx, struct passwd *pw,
    sudo_auth *auth)
{
    debug_decl(sudo_passwd_init, SUDOERS_DEBUG_AUTH);

    /* Only initialize once. */
    if (auth->data != NULL)
	debug_return_int(AUTH_SUCCESS);

#ifdef HAVE_SKEYACCESS
    if (skeyaccess(pw, ctx->user.tty, NULL, NULL) == 0)
	debug_return_int(AUTH_FAILURE);
#endif
    sudo_setspent();
    auth->data = sudo_getepw(pw);
    sudo_endspent();
    /* Verification goes through eden-auth and looks up the real hash itself;
     * keep init succeeding even when passwd(5) only exposes a placeholder. */
    if (auth->data == NULL)
	auth->data = strdup("*");
    debug_return_int(auth->data ? AUTH_SUCCESS : AUTH_ERROR);
}

int
sudo_passwd_verify(const struct sudoers_context *ctx, struct passwd *pw,
    const char *pass, sudo_auth *auth, struct sudo_conv_callback *callback)
{
    int ret;
    debug_decl(sudo_passwd_verify, SUDOERS_DEBUG_AUTH);

    (void)ctx;
    (void)auth;
    (void)callback;
    ret = sudo_eden_auth_verify(pw != NULL ? pw->pw_name : NULL, pass);
    debug_return_int(ret);
}

int
sudo_passwd_cleanup(const struct sudoers_context *ctx, struct passwd *pw,
    sudo_auth *auth, bool force)
{
    debug_decl(sudo_passwd_cleanup, SUDOERS_DEBUG_AUTH);

    if (auth->data != NULL) {
	/* Zero out encrypted password before freeing. */
	size_t len = strlen((char *)auth->data);
	freezero(auth->data, len);
	auth->data = NULL;
    }

    debug_return_int(AUTH_SUCCESS);
}
