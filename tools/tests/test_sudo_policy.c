/*-
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit tests for EdenOS sudo_policy.c (sudoers parser, argv parser,
 * env allowlist, and ticket TTL validation).
 */
#include "../../BSD/usr.bin/sudo/sudo_policy.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(expr, msg) do {                                      \
    g_checks++;                                                    \
    if (!(expr)) {                                                 \
        g_fails++;                                                 \
        fprintf(stderr, "FAIL [%d]: %s (%s)\n", __LINE__, msg, #expr); \
    }                                                              \
} while (0)

static void
test_sudoers_policy(void)
{
	static const char kPolicy[] =
	    "## comment\n"
	    "Defaults env_keep += \"LANG\"\n"
	    "@includedir /etc/sudoers.d\n"
	    "root ALL=(ALL) ALL\n"
	    "%admin ALL=(ALL) ALL\n"
	    "operator ALL=(root:wheel) NOPASSWD: /usr/bin/id, /sbin/reboot\n"
	    "builder ALL=(ALL) /usr/bin/make\n";

	sudo_decision_t d;
	const char *admin_groups[] = { "staff", "admin" };
	const char *staff_groups[] = { "staff" };

	/* %admin grants eden ALL=(ALL) ALL with password required */
	sudo_request_t r_eden = { "eden", admin_groups, 2, "root", "/bin/ls" };
	sudo_eval_policy_text(kPolicy, &r_eden, &d);
	CHECK(d.allowed == true, "eden in %admin should be allowed");
	CHECK(d.nopasswd == false, "eden in %admin should require password");

	/* Non-admin user is denied */
	sudo_request_t r_guest = { "guest", staff_groups, 1, "root", "/bin/ls" };
	sudo_eval_policy_text(kPolicy, &r_guest, &d);
	CHECK(d.allowed == false, "guest not in sudoers should be denied");

	/* root user matches root ALL=(ALL) ALL */
	sudo_request_t r_root = { "root", NULL, 0, "eden", "/bin/sh" };
	sudo_eval_policy_text(kPolicy, &r_root, &d);
	CHECK(d.allowed == true, "root should be allowed");

	/* operator NOPASSWD command list match and mismatch */
	sudo_request_t r_op_ok = { "operator", staff_groups, 1, "root", "/sbin/reboot" };
	sudo_eval_policy_text(kPolicy, &r_op_ok, &d);
	CHECK(d.allowed == true, "operator reboot allowed");
	CHECK(d.nopasswd == true, "operator reboot is NOPASSWD");

	sudo_request_t r_op_bad = { "operator", staff_groups, 1, "root", "/bin/sh" };
	sudo_eval_policy_text(kPolicy, &r_op_bad, &d);
	CHECK(d.allowed == false, "operator /bin/sh denied");

	sudo_request_t r_op_user = { "operator", staff_groups, 1, "eden", "/sbin/reboot" };
	sudo_eval_policy_text(kPolicy, &r_op_user, &d);
	CHECK(d.allowed == false, "operator runas eden denied");

	/* builder exact command match */
	sudo_request_t r_bld_ok = { "builder", staff_groups, 1, "root", "/usr/bin/make" };
	sudo_eval_policy_text(kPolicy, &r_bld_ok, &d);
	CHECK(d.allowed == true && d.nopasswd == false, "builder make allowed with pw");

	sudo_request_t r_bld_bad = { "builder", staff_groups, 1, "root", "/usr/bin/env" };
	sudo_eval_policy_text(kPolicy, &r_bld_bad, &d);
	CHECK(d.allowed == false, "builder env denied");

	/* -v validation check (command == NULL) */
	sudo_request_t r_eden_v = { "eden", admin_groups, 2, "root", NULL };
	sudo_eval_policy_text(kPolicy, &r_eden_v, &d);
	CHECK(d.allowed == true, "eden -v allowed");

	sudo_request_t r_guest_v = { "guest", staff_groups, 1, "root", NULL };
	sudo_eval_policy_text(kPolicy, &r_guest_v, &d);
	CHECK(d.allowed == false, "guest -v denied");
}

static void
test_parse_args(void)
{
	sudo_opts_t opts;
	char err[128];

	/* sudo -u eden ls -la (stops parsing at ls) */
	char *a1[] = { "sudo", "-u", "eden", "ls", "-la" };
	CHECK(sudo_parse_args(5, a1, &opts, err, sizeof(err)) == 0, "parse -u eden ls -la");
	CHECK(strcmp(opts.target_user, "eden") == 0, "target_user == eden");
	CHECK(opts.cmd_index == 3, "cmd_index stops at ls");

	/* sudo -ni -- -weird */
	char *a2[] = { "sudo", "-ni", "--", "-weird" };
	CHECK(sudo_parse_args(4, a2, &opts, err, sizeof(err)) == 0, "parse -ni -- -weird");
	CHECK(opts.non_interactive && opts.login_mode, "non_interactive & login_mode set");
	CHECK(opts.cmd_index == 3, "cmd_index after --");

	/* sudo -k */
	char *a3[] = { "sudo", "-k" };
	CHECK(sudo_parse_args(2, a3, &opts, err, sizeof(err)) == 0, "parse -k");
	CHECK(opts.kill_ticket && opts.cmd_index == 2, "kill_ticket set with no cmd");

	/* sudo -v */
	char *a4[] = { "sudo", "-v" };
	CHECK(sudo_parse_args(2, a4, &opts, err, sizeof(err)) == 0, "parse -v");
	CHECK(opts.validate_only && opts.cmd_index == 2, "validate_only set");

	/* sudo -u (missing arg) */
	char *a5[] = { "sudo", "-u" };
	CHECK(sudo_parse_args(2, a5, &opts, err, sizeof(err)) != 0, "missing -u arg rejected");

	/* sudo -Z (unknown flag) */
	char *a6[] = { "sudo", "-Z" };
	CHECK(sudo_parse_args(2, a6, &opts, err, sizeof(err)) != 0, "unknown flag rejected");

	/* sudo -uwww id (attached arg) */
	char *a7[] = { "sudo", "-uwww", "id" };
	CHECK(sudo_parse_args(3, a7, &opts, err, sizeof(err)) == 0, "parse -uwww id");
	CHECK(strcmp(opts.target_user, "www") == 0, "attached target_user == www");
	CHECK(opts.cmd_index == 2, "cmd_index == 2");
}

static void
test_env_and_ticket(void)
{
	/* Dangerous loader/script env vars dropped */
	CHECK(!sudo_env_key_allowed("DYLD_INSERT_LIBRARIES=/tmp/evil.dylib"), "drop DYLD_INSERT_LIBRARIES");
	CHECK(!sudo_env_key_allowed("LD_PRELOAD=/tmp/evil.so"), "drop LD_PRELOAD");
	CHECK(!sudo_env_key_allowed("IFS=/"), "drop IFS");
	CHECK(!sudo_env_key_allowed("BASH_ENV=/tmp/x"), "drop BASH_ENV");
	CHECK(!sudo_env_key_allowed("PYTHONPATH=/tmp"), "drop PYTHONPATH");
	CHECK(!sudo_env_key_allowed("PATH=/tmp"), "drop PATH");
	/* Safe vars kept */
	CHECK(sudo_env_key_allowed("TERM=xterm-256color"), "keep TERM");
	CHECK(sudo_env_key_allowed("LANG=en_US.UTF-8"), "keep LANG");
	CHECK(sudo_env_key_allowed("LC_ALL=C"), "keep LC_ALL");
	CHECK(sudo_env_key_allowed("DISPLAY=:0"), "keep DISPLAY");

	/* Ticket validity */
	CHECK(sudo_ticket_valid(1000, 1000, 300), "fresh ticket valid");
	CHECK(sudo_ticket_valid(1000, 1300, 300), "boundary ticket valid");
	CHECK(!sudo_ticket_valid(1000, 1301, 300), "expired ticket invalid");
	CHECK(!sudo_ticket_valid(1500, 1000, 300), "future ticket (rollback) invalid");
	CHECK(!sudo_ticket_valid(0, 1000, 300), "zero ticket invalid");
}

int
main(void)
{
	test_sudoers_policy();
	test_parse_args();
	test_env_and_ticket();
	printf("test_sudo_policy: %d checks, %d failures\n", g_checks, g_fails);
	return g_fails == 0 ? 0 : 1;
}
