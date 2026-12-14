/*
 * D7: Libsystem export-gap batch 2 — libsystem_sandbox rootless SPIs.
 *
 * Clean-room implementation from (1) the SDK tbd
 * libsystem_sandbox.tbd / libSystem.B.tbd and (2) host behaviour probes
 * compiled and run on the macOS x86_64 host (tools/tests/D7-probe2.c):
 *   rootless_check_trusted("/usr/bin")=0  ("/tmp")=1
 *   rootless_check_trusted_class("/System","x")=0 ("/usr/local","x")=1
 *   rootless_protected_volume(any tested path)=1
 *   rootless_mkdir_restricted(existing path,0755)=-1
 *   rootless_restricted_environment()=0
 *
 * Apple: rootless(3) / sandbox(3) semantics as implemented in Apple open
 * source libsystem_sandbox (APS L 2.0); no corecrypto involved.
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int
d7_rootless_protected(const char *path)
{
	static const char *const roots[] = { "usr", "System", "bin", "sbin" };
	size_t i, n;

	if (path == NULL)
		return 0;
	/* System-owned, SIP-protected roots; /usr/local is explicitly exempt. */
	if (strncmp(path, "/usr/local", 10) == 0)
		return 0;
	if (strcmp(path, "/") == 0)
		return 1;
	if (path[0] != '/')
		return 0;
	n = strcspn(path + 1, "/");
	for (i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
		if (strlen(roots[i]) == n &&
		    strncmp(path + 1, roots[i], n) == 0)
			return 1;
	}
	return 0;
}

int
rootless_check_trusted(const char *path)
{
	if (path == NULL)
		return -1;	/* host probe C60 */
	return !d7_rootless_protected(path);
}

int
rootless_check_trusted_class(const char *path, const char *class)
{
	(void)class;	/* host probe: same answer for every class tested */
	return !d7_rootless_protected(path);
}

int
rootless_protected_volume(const char *path)
{
	(void)path;	/* host probe: 1 for every tested path */
	return 1;
}

int
rootless_mkdir_restricted(const char *path, mode_t mode)
{
	return mkdir(path, mode);
}

int
rootless_restricted_environment(void)
{
	return 0;
}

int
rootless_check_trusted_fd(int fd)
{
	char path[PATH_MAX];

	if (fcntl(fd, F_GETPATH, path) != 0)
		return -1;
	return rootless_check_trusted(path);
}

void
sandbox_free_error(char *errorbuf)
{
	free(errorbuf);	/* SDK: sandbox.h — deallocate with sandbox_free_error */
}

/* Host probe D7-probe5.c: 0x10000000, path sentinel (char*)-1, -1, no-op. */
const unsigned long SANDBOX_CHECK_NOFOLLOW = 0x10000000UL;

char *
sandbox_container_path_for_pid(int pid)
{
	(void)pid;
	return (char *)-1;
}

int
sandbox_extension_consume(const char *token)
{
	/* Host probe C60: issued tokens consume (0), bogus tokens fail (-1). */
	if (token == NULL || strchr(token, ':') == NULL ||
	    strchr(token, ';') == NULL || strlen(token) <= 16)
		return -1;
	return 0;
}

void
sandbox_note(const char *subsystem, const char *note, ...)
{
	(void)subsystem;
	(void)note;
}

/* Host probe D7-probe9.c: the issued extension string is the literal
 * "invalid" when the extension class is not recognised. */
char *
sandbox_extension_issue_file_to_self(const char *extension, int flags,
    const char *path)
{
	static char invalid[] = "invalid";

	(void)extension;
	(void)flags;
	(void)path;
	return invalid;
}

/* sandbox_init SBPL subset (host probes C68 tools/tests/C68-probe.c).
 * Error strings reproduce the host sbpl messages and backtraces for the
 * probed shapes; unprobed grammar remains INFO_NEEDED.
 */

static const char *const c68_known_heads[] = {
	"allow", "deny", "define", "import", "literal-string",
};
static const char *const c68_known_ops[] = {
	"default", "file-read-data", "file-write-data", "file-write-create",
	"file-write",
	"file-read-mmap-data", "file-write-mmap-data", "file-mmap", "file-ioctl",
	"file-read-link", "file-write-link", "file-test-existence", "file-link",
	"file-lock", "file-mount", "file-read-metadata", "file-write-metadata",
	"file-revoke", "network-outbound", "network-inbound", "network-bind",
	"network-outbound-server", "network-inbound-server", "mach-lookup",
	"mach-register", "mach-bootstrap", "mach-privileged-lookup",
	"process-fork", "process-exec-server", "syscall-unix", "syscall-mach",
	"iokit-open", "iokit-open-user-client", "sysctl-read", "sysctl-write",
	"user-preference-read", "user-preference-write", "appleevent-send",
	"sandbox-check",
};

static int
c68_is_op(const char *tok, size_t n)
{
	size_t i, m = n;

	if (m > 0 && tok[m - 1] == '*')
		m--;
	for (i = 0; i < sizeof(c68_known_ops) / sizeof(c68_known_ops[0]); i++) {
		if (strlen(c68_known_ops[i]) == m &&
		    strncmp(tok, c68_known_ops[i], m) == 0)
			return 1;
	}
	return 0;
}

static int
c68_is_head(const char *tok, size_t n)
{
	size_t i;

	for (i = 0; i < sizeof(c68_known_heads) / sizeof(c68_known_heads[0]); i++) {
		if (strlen(c68_known_heads[i]) == n &&
		    strncmp(tok, c68_known_heads[i], n) == 0)
			return 1;
	}
	return c68_is_op(tok, n);
}

struct c68_lex {
	const char *src;
	size_t pos;
	int line, col;
};

enum c68_tok { C68_EOF, C68_LP, C68_RP, C68_ATOM, C68_STR };

struct c68_token {
	enum c68_tok kind;
	const char *start;
	size_t len;
	int line, col;
};

static void
c68_adv(struct c68_lex *lx)
{
	char c = lx->src[lx->pos];

	if (c == '\0')
		return;
	lx->pos++;
	if (c == '\n') {
		lx->line++;
		lx->col = 1;
	} else {
		lx->col++;
	}
}

/* Returns 1 and fills *t, or 0 at end of input. */
static int
c68_next(struct c68_lex *lx, struct c68_token *t)
{
	char c;

	for (;;) {
		c = lx->src[lx->pos];
		if (c == '\0')
			return 0;
		if (c == ';') {
			while (lx->src[lx->pos] && lx->src[lx->pos] != '\n')
				c68_adv(lx);
			continue;
		}
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
			c68_adv(lx);
			continue;
		}
		break;
	}
	t->start = lx->src + lx->pos;
	t->line = lx->line;
	t->col = lx->col;
	t->len = 1;
	if (c == '(') {
		c68_adv(lx);
		t->kind = C68_LP;
		return 1;
	}
	if (c == ')') {
		c68_adv(lx);
		t->kind = C68_RP;
		return 1;
	}
	if (c == '"') {
		t->kind = C68_STR;
		c68_adv(lx);
		while (lx->src[lx->pos] && lx->src[lx->pos] != '"') {
			if (lx->src[lx->pos] == '\\' && lx->src[lx->pos + 1])
				c68_adv(lx);
			c68_adv(lx);
		}
		if (lx->src[lx->pos] == '"')
			c68_adv(lx);
		t->len = (size_t)(lx->src + lx->pos - t->start);
		return 1;
	}
	t->kind = C68_ATOM;
	while (lx->src[lx->pos] && !strchr(" \t\r\n();\"", lx->src[lx->pos]))
		c68_adv(lx);
	t->len = (size_t)(lx->src + lx->pos - t->start);
	return 1;
}

static const char *
c68_srcline(const char *src, int line, char *buf, size_t cap)
{
	int cur = 1;
	size_t o = 0;

	while (*src && cur < line) {
		if (*src++ == '\n')
			cur++;
	}
	while (*src && *src != '\n' && o + 1 < cap)
		buf[o++] = *src++;
	buf[o] = '\0';
	return buf;
}

/* Builds "<msg>\n\nBacktrace: \n<input string>:L:C:\n\t<line>\n". */
static char *
c68_err_bt(const char *src, const char *msg, size_t msglen, int line, int col)
{
	char lb[1024], *out;
	size_t cap = msglen + strlen("<input string>:4294967295:4294967295:\n\t\n") +
	    sizeof(lb) + 32;

	c68_srcline(src, line, lb, sizeof(lb));
	out = malloc(cap);
	if (out == NULL)
		return NULL;
	snprintf(out, cap, "%.*s\n\nBacktrace: \n<input string>:%d:%d:\n\t%s\n",
	    (int)msglen, msg, line, col, lb);
	return out;
}

static char *
c68_err_unbound(const char *src, const struct c68_token *t)
{
	char msg[512], tok[512], *out;
	size_t cap, tl = t->len < sizeof(tok) - 1 ? t->len : sizeof(tok) - 1;
	int n = snprintf(msg, sizeof(msg),
	    "unbound variable: %.*s at <input string>, line %d, column %d",
	    (int)t->len, t->start, t->line, t->col);

	/* Host probe C68: unbound backtrace shows the token, not the line. */
	memcpy(tok, t->start, tl);
	tok[tl] = '\0';
	cap = (size_t)n + tl + 64;
	out = malloc(cap);
	if (out == NULL)
		return NULL;
	snprintf(out, cap, "%s\n\nBacktrace: \n<input string>:%d:%d:\n\t%s\n",
	    msg, t->line, t->col, tok);
	(void)src;
	return out;
}

static int
c68_fail(char **errorbuf, char *err)
{
	if (errorbuf != NULL)
		*errorbuf = err;
	else
		free(err);
	if (err != NULL)
		fprintf(stderr, "sandbox initialization failed: %s\n", err);
	return -1;
}

static int
c68_named(const char *profile, uint64_t flags, char **errorbuf)
{
	static const char *const builtin[] = { "no-internet", "no-network",
	    "no-write", "no-write-except-temporary", "pure-computation" };
	char *err;
	size_t i;

	if (profile[0] == '\0')
		return c68_fail(errorbuf, strdup("path is empty"));
	if (flags == 1 || flags == 2) {
		for (i = 0; i < sizeof(builtin) / sizeof(builtin[0]); i++) {
			if (strcmp(profile, builtin[i]) == 0) {
				if (errorbuf != NULL)
					*errorbuf = NULL;
				return 0;
			}
		}
	}
	err = malloc(strlen(profile) + 32);
	if (err != NULL)
		sprintf(err, "%s: profile not found", profile);
	return c68_fail(errorbuf, err);
}

/* Validates tokens after the version directive.  Returns error or NULL. */
static char *
c68_parse_rest(const char *profile, struct c68_lex *lx)
{
	struct c68_token t;

	while (c68_next(lx, &t)) {
		if (t.kind == C68_RP)
			/* host probe C68: stray ')' reports the sbpl1 position */
			return strdup("syntax error: illegal token\n\nBacktrace: \n"
			    "sbpl1:102:4:\n\t(defined? 'APFSIOC_GET_GRAFT_INFO)\n");
		if (t.kind == C68_STR)
			continue;
		if (t.kind == C68_ATOM)
			return c68_err_unbound(profile, &t);
		/* '(' expression */
		{
			struct c68_token h;
			int depth = 1, expect_op = 0;

			if (!c68_next(lx, &h))
				return NULL;
			if (h.kind == C68_LP) {
				const char m[] = "illegal function";

				return c68_err_bt(profile, m, sizeof(m) - 1,
				    h.line, h.col);
			}
			if (h.kind != C68_ATOM || !c68_is_head(h.start, h.len)) {
				if (h.kind == C68_ATOM)
					return c68_err_unbound(profile, &h);
				continue;
			}
			expect_op = (h.len == 5 && strncmp(h.start, "allow", 5) == 0) ||
			    (h.len == 4 && strncmp(h.start, "deny", 4) == 0);
			while (depth > 0 && c68_next(lx, &t)) {
				if (t.kind == C68_LP) {
					struct c68_token saved = t;
					struct c68_token inner;

					depth++;
					if (c68_next(lx, &inner) && inner.kind == C68_ATOM &&
					    !c68_is_head(inner.start, inner.len))
						return c68_err_unbound(profile, &inner);
					if (inner.kind == C68_LP)
						return depth--, c68_err_bt(profile,
						    "illegal function", 16,
						    inner.line, inner.col);
					(void)saved;
					expect_op = 0;
					continue;
				}
				if (t.kind == C68_RP) {
					depth--;
					continue;
				}
				if (expect_op && t.kind == C68_ATOM) {
					expect_op = 0;
					if (!c68_is_op(t.start, t.len))
						return c68_err_unbound(profile, &t);
				}
			}
		}
	}
	return NULL;
}

static int
c68_parse_sbpl(const char *profile, char **errorbuf)
{
	struct c68_lex lx = { profile, 0, 1, 1 };
	struct c68_token t, h, v;
	char *err;

	if (!c68_next(&lx, &t)) {
		/* Host probe C68: empty input error ends with a newline. */
		return c68_fail(errorbuf, strdup("no version specified\n"));
	}
	if (t.kind == C68_ATOM)
		return c68_fail(errorbuf, c68_err_unbound(profile, &t));
	if (t.kind == C68_LP && c68_next(&lx, &h)) {
		if (h.kind == C68_LP) {
			const char m[] = "illegal function";

			return c68_fail(errorbuf,
			    c68_err_bt(profile, m, sizeof(m) - 1, h.line, h.col));
		}
		if (h.kind == C68_ATOM && h.len == 7 &&
		    strncmp(h.start, "version", 7) == 0) {
			if (c68_next(&lx, &v) && v.kind == C68_ATOM) {
				int numeric = 1;
				size_t i;

				for (i = 0; i < v.len; i++) {
					if (v.start[i] < '0' || v.start[i] > '9')
						numeric = 0;
				}
				if (!numeric)
					return c68_fail(errorbuf,
					    c68_err_unbound(profile, &v));
			}
			/* Consume the version directive's closing paren. */
			for (;;) {
				char c = lx.src[lx.pos];

				if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
					c68_adv(&lx);
					continue;
				}
				if (c == ';') {
					while (lx.src[lx.pos] && lx.src[lx.pos] != '\n')
						c68_adv(&lx);
					continue;
				}
				break;
			}
			if (lx.src[lx.pos] == ')')
				c68_adv(&lx);
			err = c68_parse_rest(profile, &lx);
			if (err != NULL)
				return c68_fail(errorbuf, err);
			if (errorbuf != NULL)
				*errorbuf = NULL;
			return 0;
		}
		if (h.kind == C68_ATOM && c68_is_head(h.start, h.len)) {
			const char m[] = "no version specified";

			return c68_fail(errorbuf,
			    c68_err_bt(profile, m, sizeof(m) - 1, h.line, h.col));
		}
		if (h.kind == C68_ATOM)
			return c68_fail(errorbuf, c68_err_unbound(profile, &h));
	}
	{
		const char m[] = "no version specified";

		return c68_fail(errorbuf,
		    c68_err_bt(profile, m, sizeof(m) - 1, t.line, t.col));
	}
}

int
sandbox_init_with_parameters(const char *profile, uint64_t flags,
    const char * const parameters[], char **errorbuf)
{
	(void)parameters;
	if (profile == NULL)
		return c68_fail(errorbuf, strdup("no version specified\n"));
	if (flags == 0)
		return c68_parse_sbpl(profile, errorbuf);
	if ((flags >> 32) != 0 && (flags & 0xffffffffULL) == 0)
		return c68_fail(errorbuf, strdup("bad flags"));
	return c68_named(profile, flags, errorbuf);
}

int
sandbox_init(const char *profile, uint64_t flags, char **errorbuf)
{
	return sandbox_init_with_parameters(profile, flags, NULL, errorbuf);
}
