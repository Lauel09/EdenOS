/*-
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Pure policy, sudoers parser, and argv parser for EdenOS sudo(8).
 */
#ifndef EDEN_SUDO_POLICY_H
#define EDEN_SUDO_POLICY_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUDO_MAX_GROUPS 64
#define SUDO_DEFAULT_PATH "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
#define SUDO_TICKET_TTL_SEC 300

typedef struct {
	const char *user;
	const char *const *groups;
	size_t ngroups;
	const char *target_user;
	const char *command; /* NULL when validating (-v) or listing */
} sudo_request_t;

typedef struct {
	bool allowed;
	bool nopasswd;
} sudo_decision_t;

typedef struct {
	const char *target_user;
	bool shell_mode;
	bool login_mode;
	bool kill_ticket;
	bool validate_only;
	bool non_interactive;
	bool show_help;
	int cmd_index; /* index in argv of first command word, or argc if none */
} sudo_opts_t;

/*
 * Parse a sudo command line into sudo_opts_t.
 * Stops option parsing at the first non-option argument or "--".
 * Returns 0 on success, or -1 on error (with reason written to errbuf).
 */
int sudo_parse_args(int argc, char *const argv[], sudo_opts_t *out,
    char *errbuf, size_t errlen);

/*
 * Evaluate sudoers text (in memory) against req.
 * Updates *decision with whether the request is allowed and whether NOPASSWD
 * applies. Unknown/malformed lines are safely ignored.
 */
void sudo_eval_policy_text(const char *text, const sudo_request_t *req,
    sudo_decision_t *decision);

/*
 * Returns true if environment variable entry ("KEY=VALUE") should be kept
 * across sudo privilege transition (denies dangerous loader/shell vars).
 */
bool sudo_env_key_allowed(const char *entry);

/*
 * Returns true if a ticket timestamp is valid (non-negative age <= ttl).
 */
bool sudo_ticket_valid(long long ticket_epoch, long long now_epoch, long long ttl);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_SUDO_POLICY_H */
