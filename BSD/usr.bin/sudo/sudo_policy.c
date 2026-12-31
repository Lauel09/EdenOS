/*-
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Pure policy, sudoers parser, and argv parser for EdenOS sudo(8).
 */
#include "sudo_policy.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *
skip_ws(const char *s)
{
	while (*s == ' ' || *s == '\t')
		s++;
	return s;
}

static size_t
token_len(const char *s)
{
	size_t n = 0;
	while (s[n] != '\0' && s[n] != ' ' && s[n] != '\t' && s[n] != '\r' && s[n] != '\n')
		n++;
	return n;
}

static bool
streq_slice(const char *s, size_t n, const char *lit)
{
	return strlen(lit) == n && strncmp(s, lit, n) == 0;
}

static bool
match_user_spec(const char *spec, size_t slen, const sudo_request_t *req)
{
	if (slen == 0 || req == NULL)
		return false;
	if (streq_slice(spec, slen, "ALL"))
		return true;
	if (spec[0] == '%') {
		const char *grp = spec + 1;
		size_t glen = slen - 1;
		for (size_t i = 0; i < req->ngroups; i++) {
			if (req->groups[i] != NULL && streq_slice(grp, glen, req->groups[i]))
				return true;
		}
		return false;
	}
	return req->user != NULL && streq_slice(spec, slen, req->user);
}

static bool
match_runas_spec(const char *spec, size_t slen, const char *target_user)
{
	if (slen == 0 || target_user == NULL)
		return false;
	/* Strip optional :group suffix */
	const char *colon = memchr(spec, ':', slen);
	size_t ulen = colon ? (size_t)(colon - spec) : slen;
	if (streq_slice(spec, ulen, "ALL"))
		return true;
	if (ulen > 0 && streq_slice(spec, ulen, target_user))
		return true;
	return false;
}

static bool
match_cmd_list(const char *rest, const char *command, bool *out_nopasswd)
{
	bool nopasswd = false;
	bool matched = false;
	const char *p = skip_ws(rest);

	while (*p != '\0' && *p != '\r' && *p != '\n' && *p != '#') {
		/* Comma separates entries in the command list. */
		const char *start = p;
		while (*p != '\0' && *p != ',' && *p != '\r' && *p != '\n' && *p != '#')
			p++;
		const char *end = p;
		while (end > start && (end[-1] == ' ' || end[-1] == '\t'))
			end--;
		start = skip_ws(start);

		/* Optional NOPASSWD: / PASSWD: tag */
		if ((size_t)(end - start) >= 9 && strncmp(start, "NOPASSWD:", 9) == 0) {
			nopasswd = true;
			start = skip_ws(start + 9);
		} else if ((size_t)(end - start) >= 7 && strncmp(start, "PASSWD:", 7) == 0) {
			nopasswd = false;
			start = skip_ws(start + 7);
		}

		size_t len = (size_t)(end - start);
		if (len > 0) {
			if (streq_slice(start, len, "ALL")) {
				matched = true;
			} else if (command == NULL) {
				/* -v check: any matching rule authorizes the user */
				matched = true;
			} else if (streq_slice(start, len, command)) {
				matched = true;
			}
		}

		if (*p == ',')
			p = skip_ws(p + 1);
		else
			break;
	}

	if (matched && out_nopasswd != NULL)
		*out_nopasswd = nopasswd;
	return matched;
}

void
sudo_eval_policy_text(const char *text, const sudo_request_t *req,
    sudo_decision_t *decision)
{
	if (decision == NULL)
		return;
	decision->allowed = false;
	decision->nopasswd = false;
	if (text == NULL || req == NULL || req->user == NULL)
		return;

	const char *line = text;
	while (*line != '\0') {
		const char *nl = strchr(line, '\n');
		size_t linelen = nl ? (size_t)(nl - line) : strlen(line);
		char buf[1024];
		if (linelen < sizeof(buf)) {
			memcpy(buf, line, linelen);
			buf[linelen] = '\0';

			const char *p = skip_ws(buf);
			if (*p != '\0' && *p != '#' && *p != '@') {
				/* Skip Defaults and alias directives. */
				if (strncmp(p, "Defaults", 8) != 0 &&
				    strncmp(p, "User_Alias", 10) != 0 &&
				    strncmp(p, "Runas_Alias", 11) != 0 &&
				    strncmp(p, "Host_Alias", 10) != 0 &&
				    strncmp(p, "Cmnd_Alias", 10) != 0) {
					size_t ulen = token_len(p);
					const char *user_tok = p;
					p = skip_ws(p + ulen);

					/* Expect HOST=(RUNAS) */
					const char *eq = strchr(p, '=');
					if (eq != NULL && eq > p && eq[1] == '(') {
						const char *rp = eq + 2;
						const char *closep = strchr(rp, ')');
						if (closep != NULL) {
							const char *runas_tok = skip_ws(rp);
							const char *runas_end = closep;
							while (runas_end > runas_tok &&
							    (runas_end[-1] == ' ' || runas_end[-1] == '\t'))
								runas_end--;
							size_t rlen = (size_t)(runas_end - runas_tok);
							const char *target = req->target_user ? req->target_user : "root";

							if (match_user_spec(user_tok, ulen, req) &&
							    match_runas_spec(runas_tok, rlen, target)) {
								bool np = false;
								if (match_cmd_list(closep + 1, req->command, &np)) {
									decision->allowed = true;
									decision->nopasswd = np;
								}
							}
						}
					}
				}
			}
		}
		if (nl == NULL)
			break;
		line = nl + 1;
	}
}

int
sudo_parse_args(int argc, char *const argv[], sudo_opts_t *out,
    char *errbuf, size_t errlen)
{
	if (out == NULL)
		return -1;
	memset(out, 0, sizeof(*out));
	out->target_user = "root";
	out->cmd_index = argc;

	int i = 1;
	while (i < argc) {
		const char *arg = argv[i];
		if (arg == NULL || arg[0] != '-' || arg[1] == '\0') {
			out->cmd_index = i;
			return 0;
		}
		if (strcmp(arg, "--") == 0) {
			out->cmd_index = i + 1;
			return 0;
		}
		for (size_t j = 1; arg[j] != '\0'; j++) {
			switch (arg[j]) {
			case 'u':
				if (arg[j + 1] != '\0') {
					out->target_user = &arg[j + 1];
					j = strlen(arg) - 1;
				} else {
					if (i + 1 >= argc) {
						if (errbuf && errlen > 0)
							snprintf(errbuf, errlen, "option -u requires a user name");
						return -1;
					}
					out->target_user = argv[++i];
					j = strlen(arg) - 1;
				}
				break;
			case 's':
				out->shell_mode = true;
				break;
			case 'i':
				out->login_mode = true;
				break;
			case 'k':
				out->kill_ticket = true;
				break;
			case 'v':
				out->validate_only = true;
				break;
			case 'n':
				out->non_interactive = true;
				break;
			case 'h':
				out->show_help = true;
				return 0;
			default:
				if (errbuf && errlen > 0)
					snprintf(errbuf, errlen, "invalid option -- '%c'", arg[j]);
				return -1;
			}
		}
		i++;
	}
	out->cmd_index = argc;
	return 0;
}

bool
sudo_env_key_allowed(const char *entry)
{
	if (entry == NULL)
		return false;
	const char *eq = strchr(entry, '=');
	if (eq == NULL || eq == entry)
		return false;
	size_t klen = (size_t)(eq - entry);

	/* Explicit allowlist of safe session/display/locale variables. */
	static const char *const kAllowExact[] = {
		"TERM", "LANG", "LANGUAGE", "COLORTERM", "DISPLAY",
		"EDITOR", "VISUAL", "PAGER", "TZ", "TMPDIR", NULL
	};
	for (size_t i = 0; kAllowExact[i] != NULL; i++) {
		if (streq_slice(entry, klen, kAllowExact[i]))
			return true;
	}
	if (klen >= 3 && strncmp(entry, "LC_", 3) == 0)
		return true;
	return false;
}

bool
sudo_ticket_valid(long long ticket_epoch, long long now_epoch, long long ttl)
{
	if (ticket_epoch <= 0 || now_epoch < ticket_epoch || ttl <= 0)
		return false;
	return (now_epoch - ticket_epoch) <= ttl;
}
