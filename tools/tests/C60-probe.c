/* SPDX-License-Identifier: MPL-2.0
 * C60 differential probe: libsystem_sandbox + libquarantine (qtn_* and
 * responsibility_*) + libsystem_eligibility/symptoms/secinit permission
 * surface. One deterministic line per check; --check golden [variants]
 * multiset-compares (C44 harness pattern). FREEDOM differences (Eden
 * permits where the host sandbox/SIP would refuse) live in the variants
 * file, never in the golden.
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <mach/mach.h>

static char outbuf[1048576];
static size_t outlen;
static int check_mode;
static const char *golden_path;
static const char *variants_path;

static void emit(const char *fmt, ...)
{
	va_list ap;
	int n;
	va_start(ap, fmt);
	n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ? (size_t)n :
		    sizeof(outbuf) - outlen - 1;
}

static void line(const char *name, const char *fmt, ...)
{
	char tmp[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("c60.%s=%s\n", name, tmp);
	if (getenv("C60_LIVE"))
		printf("c60.%s=%s\n", name, tmp);
}

static void *SB, *QT, *EL, *SY, *SE;
#define SYM(h, n) dlsym(h, n)
static int pclass(const void *p) { return p == NULL ? 0 : p == (const void *)-1 ? -1 : 1; }

/* presence lists generated from host dyld_info exports (C60 enum) */
static const char *const sym_sandbox[] = { "_APP_SANDBOX_IOKIT_CLIENT", "_APP_SANDBOX_MACH", "_APP_SANDBOX_READ", "_APP_SANDBOX_READ_WRITE", "_IOS_SANDBOX_APPLICATION_GROUP", "_IOS_SANDBOX_CONTAINER", "_SANDBOX_CHECK_ALLOW_APPROVAL", "_SANDBOX_CHECK_CANONICAL", "_SANDBOX_CHECK_NOFOLLOW", "_SANDBOX_CHECK_NO_APPROVAL", "_SANDBOX_CHECK_NO_REPORT", "_SANDBOX_CHECK_POSIX_READABLE", "_SANDBOX_CHECK_POSIX_WRITEABLE", "_SANDBOX_EXTENSION_CANONICAL", "_SANDBOX_EXTENSION_DEFAULT", "_SANDBOX_EXTENSION_MACL_LEARNING", "_SANDBOX_EXTENSION_NOFOLLOW", "_SANDBOX_EXTENSION_NOFOLLOW_ANY", "_SANDBOX_EXTENSION_NO_REPORT", "_SANDBOX_EXTENSION_NO_STORAGE_CLASS", "_SANDBOX_EXTENSION_PREFIXMATCH", "_SANDBOX_EXTENSION_USER_INTENT", "_SANDBOX_PROFILE_TYPE_AUTOBOX", "_SANDBOX_PROFILE_TYPE_BASTION", "_SANDBOX_PROFILE_TYPE_GLOBAL_OVERRIDE", "_SANDBOX_PROFILE_TYPE_PLATFORM", "_SANDBOX_PROFILE_TYPE_PROCESS", "_SANDBOX_STORAGE_CLASS_GROUP_ANY", "_SANDBOX_STORAGE_CLASS_PROPERTY_ACCEPTS_USER_APPROVAL", "_SANDBOX_STORAGE_CLASS_PROPERTY_READ_RESTRICTED", "_SANDBOX_STORAGE_CLASS_PROPERTY_REPLACEMENT_RESTRICTED", "_SANDBOX_STORAGE_CLASS_PROPERTY_WRITE_RESTRICTED", "__amkrtemp", "__sandbox_enter_notify_libxpc", "__sandbox_in_a_container", "__sandbox_register_app_bundle_0", "__sandbox_register_app_bundle_1", "_gpu_bundle_find_trusted", "_gpu_bundle_is_path_trusted", "_kSBXProfileNoInternet", "_kSBXProfileNoNetwork", "_kSBXProfileNoWrite", "_kSBXProfileNoWriteExceptTemporary", "_kSBXProfilePureComputation", "_kSandboxAppBundleAnySigningId", "_kSandboxAppBundlePlatformTeamId", "_kSandboxAppContainerAnySigningId", "_kSandboxAppContainerPlatformTeamId", "_rootless_allows_task_for_pid", "_rootless_apply", "_rootless_apply_internal", "_rootless_apply_relative", "_rootless_check_datavault_flag", "_rootless_check_restricted_flag", "_rootless_check_trusted", "_rootless_check_trusted_class", "_rootless_check_trusted_fd", "_rootless_convert_to_datavault", "_rootless_manifest_free", "_rootless_manifest_parse", "_rootless_mkdir_datavault", "_rootless_mkdir_nounlink", "_rootless_mkdir_restricted", "_rootless_preflight", "_rootless_protected_volume", "_rootless_protected_volume_fd", "_rootless_register_trusted_storage_class", "_rootless_remove_datavault_in_favor_of_static_storage_class", "_rootless_remove_restricted_in_favor_of_static_storage_class", "_rootless_restricted_environment", "_rootless_suspend", "_rootless_trusted_by_self_token", "_rootless_verify_trusted_by_self_token", "_sandbox_apply_bytecode", "_sandbox_builtin_query", "_sandbox_check", "_sandbox_check_bulk", "_sandbox_check_by_audit_token", "_sandbox_check_by_reference", "_sandbox_check_by_uniqueid", "_sandbox_check_finder_automation_for_path", "_sandbox_check_message_filter_integer", "_sandbox_check_message_filter_string", "_sandbox_check_process_signal_target", "_sandbox_check_protected_app_container", "_sandbox_check_self_signal_target", "_sandbox_check_storage_class", "_sandbox_check_with_attribution", "_sandbox_consume_extension", "_sandbox_consume_fs_extension", "_sandbox_consume_mach_extension", "_sandbox_container_path_for_audit_token", "_sandbox_container_path_for_pid", "_sandbox_enable_local_state_flag", "_sandbox_enable_root_translation", "_sandbox_enable_state_flag", "_sandbox_extension_consume", "_sandbox_extension_issue_file", "_sandbox_extension_issue_file_to_process", "_sandbox_extension_issue_file_to_process_by_pid", "_sandbox_extension_issue_file_to_self", "_sandbox_extension_issue_generic", "_sandbox_extension_issue_generic_to_process", "_sandbox_extension_issue_generic_to_process_by_pid", "_sandbox_extension_issue_iokit_registry_entry_class", "_sandbox_extension_issue_iokit_registry_entry_class_to_process", "_sandbox_extension_issue_iokit_registry_entry_class_to_process_by_pid", "_sandbox_extension_issue_mach", "_sandbox_extension_issue_mach_to_process", "_sandbox_extension_issue_mach_to_process_by_pid", "_sandbox_extension_issue_related_file_to_process", "_sandbox_extension_reap", "_sandbox_extension_release", "_sandbox_extension_release_and_detect_last_reference", "_sandbox_extension_release_file", "_sandbox_extension_update_file", "_sandbox_extension_update_file_by_fileid", "_sandbox_free_error", "_sandbox_get_container_expected", "_sandbox_init", "_sandbox_init_from_pid", "_sandbox_init_with_parameters", "_sandbox_issue_fs_extension", "_sandbox_issue_mach_extension", "_sandbox_message_filter_query", "_sandbox_message_filter_release", "_sandbox_message_filter_retain", "_sandbox_note", "_sandbox_passthrough_access", "_sandbox_proc_getcontainer", "_sandbox_proc_getprofilename", "_sandbox_query_approval_policy_for_path", "_sandbox_query_user_intent_for_process_with_audit_token", "_sandbox_reference_release", "_sandbox_reference_retain_by_audit_token", "_sandbox_register_app_bundle", "_sandbox_register_app_bundle_exception", "_sandbox_register_app_bundle_package_exception", "_sandbox_register_app_container", "_sandbox_register_app_container_exception", "_sandbox_register_app_container_package_exception", "_sandbox_register_bastion_profile", "_sandbox_register_disk_image_backing_store", "_sandbox_register_sync_root", "_sandbox_release_fs_extension", "_sandbox_requests_integrity_protection_for_preference_domain", "_sandbox_set_container_path_for_application_group", "_sandbox_set_container_path_for_application_group_with_persona", "_sandbox_set_container_path_for_audit_token", "_sandbox_set_container_path_for_signing_id", "_sandbox_set_container_path_for_signing_id_with_persona", "_sandbox_spawnattrs_getcontainer", "_sandbox_spawnattrs_getprofilename", "_sandbox_spawnattrs_init", "_sandbox_spawnattrs_setcontainer", "_sandbox_spawnattrs_setprofilename", "_sandbox_suspend", "_sandbox_unregister_app_bundle", "_sandbox_unregister_app_container", "_sandbox_unregister_bastion_profile", "_sandbox_unregister_disk_image_backing_store", "_sandbox_unsuspend" };
static const char *const sym_quarantine[] = { "_qtn_error", "__qtn_file_alloc", "__qtn_file_apply_to_fd", "__qtn_file_apply_to_mount_point", "__qtn_file_apply_to_path", "__qtn_file_clone", "__qtn_file_free", "__qtn_file_get_flags", "__qtn_file_get_identifier", "__qtn_file_get_metadata", "__qtn_file_get_metadata_size", "__qtn_file_get_timestamp", "__qtn_file_init", "__qtn_file_init_with_data", "__qtn_file_init_with_disk_image_backing_store", "__qtn_file_init_with_fd", "__qtn_file_init_with_mount_point", "__qtn_file_init_with_path", "__qtn_file_set_flags", "__qtn_file_set_identifier", "__qtn_file_set_metadata", "__qtn_file_set_timestamp", "__qtn_file_to_data", "__qtn_label_name", "__qtn_proc_alloc", "__qtn_proc_apply_to_pid", "__qtn_proc_apply_to_self", "__qtn_proc_clone", "__qtn_proc_free", "__qtn_proc_get_flags", "__qtn_proc_get_identifier", "__qtn_proc_get_metadata", "__qtn_proc_get_metadata_size", "__qtn_proc_get_path_exclusion_pattern", "__qtn_proc_get_tracking_data", "__qtn_proc_get_tracking_size", "__qtn_proc_init", "__qtn_proc_init_with_data", "__qtn_proc_init_with_self", "__qtn_proc_set_flags", "__qtn_proc_set_identifier", "__qtn_proc_set_metadata", "__qtn_proc_set_path_exclusion_pattern", "__qtn_proc_set_tracking_data", "__qtn_proc_to_data", "_qtn_xattr_name", "_qtn_proc_init_with_pid", "_qtn_spawnattrs_get_tracking_data", "_qtn_spawnattrs_set_tracking_data", "responsibility_get_attribution_for_audittoken", "responsibility_get_pid_responsible_for_pid", "responsibility_get_responsible_audit_token_for_audit_token", "responsibility_get_responsible_for_pid", "responsibility_get_uniqueid_responsible_for_pid", "responsibility_identity_get_binary_entitlement_data", "responsibility_identity_get_binary_is_platform", "responsibility_identity_get_binary_offset", "responsibility_identity_get_binary_path", "responsibility_identity_get_binary_signing_id", "responsibility_identity_get_binary_team_id", "responsibility_identity_get_csflags", "responsibility_identity_get_hosted_path", "responsibility_identity_get_hosted_team_id", "responsibility_identity_get_persistent_identifier", "responsibility_identity_get_platform", "responsibility_identity_get_sdk", "responsibility_identity_get_user_uuid", "responsibility_identity_open_binary_fd", "responsibility_identity_release", "responsibility_init", "responsibility_set_audittoken_responsible_for_caller", "responsibility_set_audittoken_responsible_for_self", "responsibility_set_caller_responsible_for_self", "responsibility_set_hosted_path", "responsibility_set_hosted_team_id", "responsibility_set_pid_responsible_for_pid", "responsibility_spawnattrs_getdisclaim", "responsibility_spawnattrs_setdisclaim" };
static const char *const sym_eligibility[] = { "load_eligibility_answers", "os_eligibility_domain_for_name", "os_eligibility_dump_sysdiagnose_data_to_dir", "os_eligibility_force_domain_answer", "os_eligibility_force_domain_set_answers", "os_eligibility_get_all_domain_answers", "os_eligibility_get_domain_answer", "os_eligibility_get_domain_notification_name", "os_eligibility_get_internal_state", "os_eligibility_get_state_dump", "os_eligibility_precise_locations", "os_eligibility_reset_all_domains", "os_eligibility_reset_domain", "os_eligibility_set_input", "os_eligibility_set_test_mode" };
static const char *const sym_symptoms[] = { "__symptoms_daemon_fallback_initial_disposition", "__symptoms_daemon_fallback_subseq_disposition", "__symptoms_is_daemon_fallback_blacklisted", "symptom_framework_init", "symptom_framework_set_version", "symptom_new", "symptom_send", "symptom_send_immediate", "symptom_set_additional_qualifier", "symptom_set_qualifier" };
static const char *const sym_secinit[] = { "__libsecinit_initializer", "libsecinit_delete_all_data_container_content_for_current_user", "libsecinit_fileoperation_save", "libsecinit_fileoperation_set_attributes", "libsecinit_fileoperation_symlink" };

static void presence(void *h, const char *libname, const char *const *syms, unsigned n)
{
	unsigned i;
	line(libname, "load=%d", h != NULL);
	for (i = 0; i < n; i++)
		line(syms[i], "present=%d",
		    h && (dlsym(h, syms[i]) != NULL ||
		    dlsym(h, syms[i][0] == '_' ? syms[i] + 1 : syms[i]) != NULL));
}

static void sb_data(void)
{
	struct { const char *n; } sd[] = {
		{ "APP_SANDBOX_READ" }, { "APP_SANDBOX_READ_WRITE" },
		{ "APP_SANDBOX_IOKIT_CLIENT" }, { "APP_SANDBOX_MACH" },
		{ "IOS_SANDBOX_APPLICATION_GROUP" }, { "IOS_SANDBOX_CONTAINER" },
		{ "kSBXProfileNoInternet" }, { "kSBXProfileNoNetwork" },
		{ "kSBXProfileNoWrite" }, { "kSBXProfileNoWriteExceptTemporary" },
		{ "kSBXProfilePureComputation" },
	};
	struct { const char *n; } nd[] = {
		{ "SANDBOX_CHECK_ALLOW_APPROVAL" }, { "SANDBOX_CHECK_CANONICAL" },
		{ "SANDBOX_CHECK_NOFOLLOW" }, { "SANDBOX_CHECK_NO_APPROVAL" },
		{ "SANDBOX_CHECK_NO_REPORT" }, { "SANDBOX_CHECK_POSIX_READABLE" },
		{ "SANDBOX_CHECK_POSIX_WRITEABLE" }, { "SANDBOX_EXTENSION_CANONICAL" },
		{ "SANDBOX_EXTENSION_DEFAULT" }, { "SANDBOX_EXTENSION_MACL_LEARNING" },
		{ "SANDBOX_EXTENSION_NOFOLLOW" }, { "SANDBOX_EXTENSION_NOFOLLOW_ANY" },
		{ "SANDBOX_EXTENSION_NO_REPORT" }, { "SANDBOX_EXTENSION_NO_STORAGE_CLASS" },
		{ "SANDBOX_EXTENSION_PREFIXMATCH" }, { "SANDBOX_EXTENSION_USER_INTENT" },
		{ "SANDBOX_PROFILE_TYPE_AUTOBOX" }, { "SANDBOX_PROFILE_TYPE_BASTION" },
		{ "SANDBOX_PROFILE_TYPE_GLOBAL_OVERRIDE" }, { "SANDBOX_PROFILE_TYPE_PLATFORM" },
		{ "SANDBOX_PROFILE_TYPE_PROCESS" }, { "SANDBOX_STORAGE_CLASS_GROUP_ANY" },
		{ "SANDBOX_STORAGE_CLASS_PROPERTY_ACCEPTS_USER_APPROVAL" },
		{ "SANDBOX_STORAGE_CLASS_PROPERTY_READ_RESTRICTED" },
		{ "SANDBOX_STORAGE_CLASS_PROPERTY_REPLACEMENT_RESTRICTED" },
		{ "SANDBOX_STORAGE_CLASS_PROPERTY_WRITE_RESTRICTED" },
	};
	unsigned i;
	for (i = 0; i < sizeof(sd) / sizeof(sd[0]); i++) {
		char name[128];
		const char **pp = dlsym(SB, sd[i].n);
		snprintf(name, sizeof(name), "data.%s", sd[i].n);
		if (sd[i].n[0] == 'k')
			line(name, "%s", pp ? (const char *)pp : "(null)");
		else
			line(name, "%s", pp && *pp ? *pp : "(null)");
	}
	for (i = 0; i < sizeof(nd) / sizeof(nd[0]); i++) {
		char name[128];
		unsigned long long *pp = dlsym(SB, nd[i].n);
		snprintf(name, sizeof(name), "data.%s", nd[i].n);
		line(name, "%llx", pp ? *pp : 0ULL);
	}
	{
		const char *ns[] = { "kSandboxAppBundleAnySigningId",
		    "kSandboxAppBundlePlatformTeamId", "kSandboxAppContainerAnySigningId",
		    "kSandboxAppContainerPlatformTeamId" };
		for (i = 0; i < 4; i++) {
			const char **pp = dlsym(SB, ns[i]);
			line(ns[i], "nonnull=%d", pp && *pp != NULL);
		}
	}
}

typedef int (*chk_t)(pid_t, const char *, int, ...);
static audit_token_t zerotok(void) { audit_token_t t; memset(&t, 0, sizeof t); return t; }

static void sb_checks(void)
{
	chk_t f = (chk_t)SYM(SB, "sandbox_check");
	errno = 0;
	line("check.self_rd", "%d", f(getpid(), "file-read-data", 2, "/tmp"));
	line("check.self_wr", "%d", f(getpid(), "file-write-data", 2, "/tmp/x"));
	line("check.pid0", "%d", f(0, "file-read-data", 2, "/tmp"));
	line("check.pidneg", "%d", f(-1, "file-read-data", 2, "/tmp"));
	line("check.pidbig", "%d", f(999999, "file-read-data", 2, "/tmp"));
	line("check.nullop", "%d", f(getpid(), NULL, 0));
	errno = 0;
	line("check.bogus", "%d", f(getpid(), "bogus.op.nope", 0));
	line("check.bogus_errno", "%d", errno);
	line("check.file_open", "%d", f(getpid(), "file-open", 0));
	{
		int r = ((int (*)(audit_token_t, const char *, int, ...))SYM(SB,
		    "sandbox_check_by_audit_token"))(zerotok(), "file-read-data", 2, "/tmp");
		line("check.by_token", "%d", r);
	}
	{
		int (*b)(const char *, int, ...) = (void *)SYM(SB, "sandbox_builtin_query");
		line("builtin.rd", "%d", b("file-read-data", 2, "/tmp"));
		line("builtin.bogus", "%d", b("bogus.op.nope", 0));
		line("builtin.null", "%d", b(NULL, 0));
	}
	line("in_container", "%d", ((int (*)(void))SYM(SB, "_sandbox_in_a_container"))());
	{
		char *(*cp)(pid_t) = (void *)SYM(SB, "sandbox_container_path_for_pid");
		line("container.pid_self", "%d", pclass(cp(getpid())));
		line("container.pid_big", "%d", pclass(cp(999999)));
		char *(*ct)(audit_token_t) = (void *)SYM(SB, "sandbox_container_path_for_audit_token");
		line("container.token", "%d", pclass(ct(zerotok())));
	}
	line("passthrough.tmp", "%d", ((int (*)(const char *, int))SYM(SB,
	    "sandbox_passthrough_access"))("/tmp", 0));
	line("passthrough.null", "%d", ((int (*)(const char *, int))SYM(SB,
	    "sandbox_passthrough_access"))(NULL, 0));
	{
		int out = -77;
		int r = ((int (*)(const char *, uint64_t, int *))SYM(SB,
		    "sandbox_query_approval_policy_for_path"))("/tmp", 0, &out);
		line("query_approval", "%d", r);
		line("query_approval_out", "%d", out);
	}
	/* query_user_intent: presence only (host crashes by-value token shape) */
	line("integrity_req", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_requests_integrity_protection_for_preference_domain"))("com.example"));
	line("storage_class", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_check_storage_class"))("/tmp"));
	line("protected_container", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_check_protected_app_container"))("/tmp"));
	line("check_by_ref_null", "%d", ((int (*)(void *, const char *, int, ...))SYM(SB,
	    "sandbox_check_by_reference"))(NULL, "file-read-data", 2, "/tmp"));
	line("msg_filter_int", "%d", ((int (*)(audit_token_t, const char *, int64_t))SYM(SB,
	    "sandbox_check_message_filter_integer"))(zerotok(), "com.example", 2));
	line("msg_filter_str", "%d", ((int (*)(audit_token_t, const char *, const char *))SYM(SB,
	    "sandbox_check_message_filter_string"))(zerotok(), "com.example", "x"));
	line("check_attribution", "%d", ((int (*)(audit_token_t, const char *, int, ...))SYM(SB,
	    "sandbox_check_with_attribution"))(zerotok(), "file-read-data", 2, "/tmp"));
	line("finder_auto", "%d", ((int (*)(audit_token_t, const char *, uint64_t))SYM(SB,
	    "sandbox_check_finder_automation_for_path"))(zerotok(), "/tmp", 0));
	{
		const char *ops[] = { "file-read-data", NULL };
		int res = -77;
		int r = ((int (*)(pid_t, const char *const *, unsigned, int *))SYM(SB,
		    "sandbox_check_bulk"))(getpid(), ops, 1, &res);
		line("check_bulk", "%d", r);
		line("check_bulk_res", "%d", res);
	}
	{
		char *err = (char *)1;
		int r = ((int (*)(const char *, uint64_t, char **))SYM(SB,
		    "sandbox_init"))(NULL, 0, &err);
		line("init_null", "%d", r);
		line("init_null_err", "%d", err == NULL);
		err = (char *)1;
		r = ((int (*)(const char *, uint64_t, char **))SYM(SB,
		    "sandbox_init"))("bogus-profile", 0, &err);
		line("init_bogus", "%d", r);
		((void (*)(char *))SYM(SB, "sandbox_free_error"))(NULL);
		line("free_error_null", "survived");
	}
	{
		int pfd[2];
		pid_t pid;
		char cbuf[256];
		ssize_t cn = 0, r;
		if (pipe(pfd) != 0)
			pfd[0] = pfd[1] = -1;
		pid = fork();
		if (pid == 0) {
			char *err = (char *)1;
			int rr;
			close(pfd[0]);
			rr = ((int (*)(const char *, uint64_t, char **))SYM(SB,
			    "sandbox_init"))("(version 1)(allow default)", 0, &err);
			dprintf(pfd[1], "%d %d\n", rr, err == NULL);
			_exit(0);
		}
		close(pfd[1]);
		while ((r = read(pfd[0], cbuf + cn, sizeof(cbuf) - 1 - (size_t)cn)) > 0)
			cn += r;
		close(pfd[0]);
		cbuf[cn] = 0;
		{
			int st = 0, cr = -1, ce = -1;
			waitpid(pid, &st, 0);
			sscanf(cbuf, "%d %d", &cr, &ce);
			line("init_valid_child", "%d", cr);
			line("init_valid_errnull", "%d", ce);
			line("init_valid_child_exit", "%d",
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
	}
	line("init_from_pid", "%d", ((int (*)(pid_t))SYM(SB, "sandbox_init_from_pid"))(getpid()));
	line("apply_bytecode_null", "%d", ((int (*)(const void *, size_t))SYM(SB,
	    "sandbox_apply_bytecode"))(NULL, 0));
	line("suspend", "%d", ((int (*)(pid_t))SYM(SB, "sandbox_suspend"))(getpid()));
	line("unsuspend", "%d", ((int (*)(void))SYM(SB, "sandbox_unsuspend"))());
}

static void sb_extensions(void)
{
	char *(*issue)(const char *, const char *, uint64_t) =
	    (void *)SYM(SB, "sandbox_extension_issue_file");
	char *tok = issue("com.apple.app-sandbox.read", "/tmp", 0);
	line("ext.issue_class", "%d", pclass(tok));
	line("ext.issue_has_class", "%d", tok && strstr(tok, "com.apple.app-sandbox.read") != NULL);
	line("ext.issue_has_path", "%d", tok && strstr(tok, "/tmp") != NULL);
	line("ext.issue_null_class", "%d", pclass(issue(NULL, "/tmp", 0)));
	line("ext.issue_null_path", "%d", pclass(issue("com.apple.app-sandbox.read", NULL, 0)));
	line("ext.consume_issued", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_extension_consume"))(tok));
	line("ext.consume_bogus", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_extension_consume"))("bogus-token"));
	line("ext.release_issued", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_extension_release"))(tok));
	line("ext.release_bogus", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_extension_release"))("bogus-token"));
	{
		char *(*self)(const char *, int, const char *) =
		    (void *)SYM(SB, "sandbox_extension_issue_file_to_self");
		char *s = self("com.apple.app-sandbox.read", 0, "/tmp");
		line("ext.self_invalid", "%s", s ? s : "(null)");
	}
	{
		char *(*im)(const char *, const char *, uint64_t) =
		    (void *)SYM(SB, "sandbox_extension_issue_mach");
		char *m = im("com.apple.app-sandbox.mach", "xpc.example", 0);
		line("ext.mach_class", "%d", pclass(m));
	}
	{
		char *(*ig)(const char *, uint64_t, const void *) =
		    (void *)SYM(SB, "sandbox_extension_issue_generic");
		line("ext.generic_class", "%d", pclass(ig("com.apple.app-sandbox.read", 0, "/tmp")));
	}
	line("ext.update_file", "%d", ((int (*)(const char *, const char *, uint64_t))SYM(SB,
	    "sandbox_extension_update_file"))("tok", "/tmp", 0));
	line("ext.release_file", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_extension_release_file"))("tok"));
	{
		int out = -77;
		int r = ((int (*)(const char *, int *))SYM(SB,
		    "sandbox_extension_release_and_detect_last_reference"))(tok, &out);
		line("ext.detect_r", "%d", r);
		line("ext.detect_lowbyte", "%d", out & 0xff);
	}
	((int (*)(const char *))SYM(SB, "sandbox_extension_reap"))(tok);
	line("ext.reap_survived", "1");
}

static void sb_spawnattrs(void)
{
	char *buf = calloc(1, 4096);
	void *init_r = ((void *(*)(void *))SYM(SB, "sandbox_spawnattrs_init"))(buf);
	line("spawn.init_ok", "%d", init_r == buf);
	line("spawn.setcontainer", "%d", ((int (*)(void *, const char *))SYM(SB,
	    "sandbox_spawnattrs_setcontainer"))(buf, "com.example"));
	{
		char *out = NULL;
		int r = ((int (*)(void *, char **))SYM(SB,
		    "sandbox_spawnattrs_getcontainer"))(buf, &out);
		line("spawn.getcontainer_r", "%d", r);
		line("spawn.getcontainer", "%s", out ? out : "(null)");
	}
	line("spawn.setprofile", "%d", ((int (*)(void *, const char *))SYM(SB,
	    "sandbox_spawnattrs_setprofilename"))(buf, "pure-computation"));
	{
		char *out = NULL;
		int r = ((int (*)(void *, char **))SYM(SB,
		    "sandbox_spawnattrs_getprofilename"))(buf, &out);
		line("spawn.getprofile_r", "%d", r);
		line("spawn.getprofile", "%s", out ? out : "(null)");
	}
}

static void sb_misc(void)
{
	line("reg.bundle", "%d", ((int (*)(const char *))SYM(SB, "sandbox_register_app_bundle"))("/tmp"));
	line("reg.bundle_null", "%d", ((int (*)(const char *))SYM(SB, "sandbox_register_app_bundle"))(NULL));
	line("reg.container", "%d", ((int (*)(const char *))SYM(SB, "sandbox_register_app_container"))("/tmp"));
	line("reg.bastion", "%d", ((int (*)(const char *))SYM(SB, "sandbox_register_bastion_profile"))("x"));
	line("reg.diskimg", "%d", ((int (*)(const char *))SYM(SB, "sandbox_register_disk_image_backing_store"))("/tmp"));
	line("reg.syncroot", "%d", ((int (*)(const char *))SYM(SB, "sandbox_register_sync_root"))("/tmp"));
	line("unreg.bundle", "%d", ((int (*)(const char *))SYM(SB, "sandbox_unregister_app_bundle"))("/tmp"));
	line("unreg.bastion", "%d", ((int (*)(const char *))SYM(SB, "sandbox_unregister_bastion_profile"))("x"));
	line("setcont.group", "%d", ((int (*)(const char *, const char *))SYM(SB,
	    "sandbox_set_container_path_for_application_group"))("group.example", "/tmp/c60grp"));
	line("enflag.state", "%d", ((int (*)(const char *, const char *))SYM(SB,
	    "sandbox_enable_state_flag"))("x", "y"));
	line("enflag.local", "%d", ((int (*)(const char *))SYM(SB,
	    "sandbox_enable_local_state_flag"))("x"));
	{
		void *out = (void *)1;
		int r = ((int (*)(const char *, void **))SYM(SB,
		    "sandbox_message_filter_query"))("com.example.msg", &out);
		line("msgq.r", "%d", r);
		line("msgq.out_null", "%d", out == NULL);
	}
	((void (*)(void *))SYM(SB, "sandbox_message_filter_release"))(NULL);
	line("msgrel_null_survived", "1");
	{
		void *r = ((void *(*)(void *))SYM(SB, "sandbox_message_filter_retain"))(NULL);
		line("msgretain_null", "%d", pclass(r));
	}
	line("refretain_zero", "%d", pclass(((void *(*)(audit_token_t))SYM(SB,
	    "sandbox_reference_retain_by_audit_token"))(zerotok())));
	((void (*)(void))SYM(SB, "_sandbox_enter_notify_libxpc"))();
	line("enter_notify_survived", "1");
	((void (*)(const char *, const char *, ...))SYM(SB, "sandbox_note"))("sub", "note");
	line("note_survived", "1");
	mkdir("/tmp/c60probe-dv", 0755);
}

static void rootless_section(void)
{
	int (*trusted)(const char *) = (void *)SYM(SB, "rootless_check_trusted");
	line("trusted.usr_bin", "%d", trusted("/usr/bin"));
	line("trusted.tmp", "%d", trusted("/tmp"));
	line("trusted.system", "%d", trusted("/System"));
	line("trusted.usrlocal", "%d", trusted("/usr/local"));
	line("trusted.slash", "%d", trusted("/"));
	line("trusted.empty", "%d", trusted(""));
	line("trusted.null", "%d", trusted(NULL));
	line("trusted.relative", "%d", trusted("relative"));
	line("trusted.usrlocalbin", "%d", trusted("/usr/local/bin"));
	line("trusted.bin", "%d", trusted("/bin"));
	line("trusted.usrx", "%d", trusted("/usrx"));
	line("trusted.systemx", "%d", trusted("/SystemX"));
	line("trusted_class.sys", "%d", ((int (*)(const char *, const char *))SYM(SB,
	    "rootless_check_trusted_class"))("/System", "x"));
	line("trusted_class.tmp", "%d", ((int (*)(const char *, const char *))SYM(SB,
	    "rootless_check_trusted_class"))("/tmp", "x"));
	line("dvflag.tmp", "%d", ((int (*)(const char *))SYM(SB, "rootless_check_datavault_flag"))("/tmp"));
	line("dvflag.noexist", "%d", ((int (*)(const char *))SYM(SB, "rootless_check_datavault_flag"))("/nonexistent-c60"));
	line("dvflag.null", "%d", ((int (*)(const char *))SYM(SB, "rootless_check_datavault_flag"))(NULL));
	line("rfflag.tmp", "%d", ((int (*)(const char *))SYM(SB, "rootless_check_restricted_flag"))("/tmp"));
	line("allows_self", "%d", ((int (*)(pid_t))SYM(SB, "rootless_allows_task_for_pid"))(getpid()));
	line("allows_big", "%d", ((int (*)(pid_t))SYM(SB, "rootless_allows_task_for_pid"))(999999));
	line("protected_volume", "%d", ((int (*)(const char *))SYM(SB, "rootless_protected_volume"))("/tmp"));
	{
		int fd = open("/tmp", O_RDONLY);
		line("pvfd.tmp", "%d", ((int (*)(int))SYM(SB, "rootless_protected_volume_fd"))(fd));
		line("pvfd.bad", "%d", ((int (*)(int))SYM(SB, "rootless_protected_volume_fd"))(-1));
		if (fd >= 0)
			close(fd);
	}
	line("mkdir_restricted_existing", "%d", ((int (*)(const char *, mode_t))SYM(SB,
	    "rootless_mkdir_restricted"))("/tmp", 0755));
	{
		mkdir("/tmp/c60probe-dv", 0755);
		int r = ((int (*)(const char *, mode_t))SYM(SB,
		    "rootless_mkdir_datavault"))("/tmp/c60probe-dv/sub", 0755);
		line("mkdir_datavault", "%d", r);
		rmdir("/tmp/c60probe-dv/sub");
		r = ((int (*)(const char *, mode_t))SYM(SB,
		    "rootless_mkdir_nounlink"))("/tmp/c60probe-dv/sub2", 0755);
		line("mkdir_nounlink", "%d", r);
		rmdir("/tmp/c60probe-dv/sub2");
		rmdir("/tmp/c60probe-dv");
	}
	line("convert_dv", "%d", ((int (*)(const char *))SYM(SB, "rootless_convert_to_datavault"))("/tmp"));
	((int (*)(const char *))SYM(SB, "rootless_register_trusted_storage_class"))("x");
	line("regstorage_survived", "1");
	line("remove_dv_favor", "%d", ((int (*)(const char *))SYM(SB,
	    "rootless_remove_datavault_in_favor_of_static_storage_class"))("x"));
	line("remove_rf_favor", "%d", ((int (*)(const char *))SYM(SB,
	    "rootless_remove_restricted_in_favor_of_static_storage_class"))("x"));
	line("rootless_suspend", "%d", ((int (*)(pid_t))SYM(SB, "rootless_suspend"))(getpid()));
	((int (*)(audit_token_t))SYM(SB, "rootless_trusted_by_self_token"))(zerotok());
	line("trusted_self_tok_survived", "1");
	line("manifest_parse_null", "%d", pclass(((void *(*)(const char *))SYM(SB,
	    "rootless_manifest_parse"))(NULL)));
	((void (*)(void *))SYM(SB, "rootless_manifest_free"))(NULL);
	line("manifest_free_null_survived", "1");
	line("gpu_path_sys", "%d", ((int (*)(const char *))SYM(SB, "gpu_bundle_is_path_trusted"))("/System"));
	line("gpu_path_tmp", "%d", ((int (*)(const char *))SYM(SB, "gpu_bundle_is_path_trusted"))("/tmp"));
	line("gpu_path_null", "%d", ((int (*)(const char *))SYM(SB, "gpu_bundle_is_path_trusted"))(NULL));
	/* rootless_apply: presence only (host crashes some path shapes) */
	line("restricted_env", "%d", ((int (*)(void))SYM(SB, "rootless_restricted_environment"))());
}

/* ---- quarantine / responsibility ------------------------------------- */

typedef struct _qtn_file *qtn_file_t;
typedef struct _qtn_proc *qtn_proc_t;
#define QF(name) ((void *)SYM(QT, "_qtn_file_" name))
#define QP(name) ((void *)SYM(QT, "_qtn_proc_" name))

static void qt_file(void)
{
	qtn_file_t (*alloc)(void) = QF("alloc");
	void (*init)(qtn_file_t) = QF("init");
	uint32_t (*getflags)(qtn_file_t) = QF("get_flags");
	int (*setflags)(qtn_file_t, uint32_t) = QF("set_flags");
	const char *(*getid)(qtn_file_t) = QF("get_identifier");
	int (*setid)(qtn_file_t, const char *) = QF("set_identifier");
	time_t (*getts)(qtn_file_t) = QF("get_timestamp");
	void (*setts)(qtn_file_t, time_t) = QF("set_timestamp");
	const void *(*getmd)(qtn_file_t) = QF("get_metadata");
	size_t (*getmdsz)(qtn_file_t) = QF("get_metadata_size");
	int (*setmd)(qtn_file_t, const void *, size_t) = QF("set_metadata");
	int (*todata)(qtn_file_t, void *, size_t *) = QF("to_data");
	int (*initdata)(qtn_file_t, const void *, size_t) = QF("init_with_data");
	void (*ffree)(qtn_file_t) = QF("free");
	qtn_file_t qf = alloc();
	line("qtn.alloc_nonnull", "%d", qf != NULL);
	init(qf);
	line("qtn.init_flags", "%x", getflags(qf));
	line("qtn.setflags_ok", "%d", setflags(qf, 0x41));
	line("qtn.getflags", "%x", getflags(qf));
	line("qtn.setflags_bad", "%d", setflags(qf, 0x8000));
	line("qtn.setid", "%d", setid(qf, "com.example.app"));
	line("qtn.getid", "%s", getid(qf));
	{
		char big[301];
		memset(big, 'a', 300);
		big[300] = 0;
		line("qtn.setid_long", "%d", setid(qf, big));
	}
	setts(qf, 0x12345678);
	line("qtn.getts", "%llx", (unsigned long long)getts(qf));
	line("qtn.setmd", "%d", setmd(qf, "AB", 2));
	line("qtn.getmdsz", "%zu", getmdsz(qf));
	line("qtn.getmd", "%c%c", ((const char *)getmd(qf))[0], ((const char *)getmd(qf))[1]);
	{
		char buf[64];
		size_t len = 1;
		line("qtn.todata_small", "%d", todata(qf, buf, &len));
		line("qtn.todata_needpos", "%d", len > 1);
		len = sizeof(buf);
		int r = todata(qf, buf, &len);
		line("qtn.todata_r", "%d", r);
		line("qtn.todata_text", "%s", buf);
	}
	ffree(qf);
	qf = alloc();
	init(qf);
	line("qtn.parse_r", "%d", initdata(qf, "q/0041;12345678;;AB", 21));
	line("qtn.parse_flags", "%x", getflags(qf));
	line("qtn.parse_id", "%s", getid(qf));
	line("qtn.baddata_r", "%d", initdata(qf, "xx", 2));
	line("qtn.baddata_flags", "%x", getflags(qf));
	ffree(qf);
	line("qtn.error_neg1", "%s", ((const char *(*)(int))SYM(QT, "_qtn_error"))(-1));
	line("qtn.error_neg2", "%s", ((const char *(*)(int))SYM(QT, "_qtn_error"))(-2));
	line("qtn.error_einval", "%s", ((const char *(*)(int))SYM(QT, "_qtn_error"))(22));
	{
		const char *xa = dlsym(QT, "_qtn_xattr_name");
		line("qtn.xattr_name", "%s", xa ? xa : "(null)");
	}
}

static void qt_proc(void)
{
	qtn_proc_t (*alloc)(void) = QP("alloc");
	void (*init)(qtn_proc_t) = QP("init");
	uint32_t (*getflags)(qtn_proc_t) = QP("get_flags");
	int (*init_self)(qtn_proc_t) = QP("init_with_self");
	int (*setid)(qtn_proc_t, const char *) = QP("set_identifier");
	int (*todata)(qtn_proc_t, void *, size_t *) = QP("to_data");
	void (*pfree)(qtn_proc_t) = QP("free");
	qtn_proc_t qp = alloc();
	init(qp);
	line("qtnp.init_flags", "%x", getflags(qp));
	line("qtnp.init_self_r", "%d", init_self(qp));
	line("qtnp.self_flags", "%x", getflags(qp));
	init(qp);
	line("qtnp.setid", "%d", setid(qp, "com.example"));
	{
		char buf[128];
		size_t len = sizeof(buf);
		int r = todata(qp, buf, &len);
		line("qtnp.todata_r", "%d", r);
		line("qtnp.todata_text", "%s", buf);
	}
	line("qtnp.init_pid_self", "%d", ((int (*)(qtn_proc_t, pid_t))SYM(QT,
	    "qtn_proc_init_with_pid"))(qp, getpid()));
	pfree(qp);
}

static void qt_apply(void)
{
	const char *path = "/tmp/c60qtn.txt";
	int fd = open(path, O_CREAT | O_TRUNC | O_RDWR, 0644);
	qtn_file_t (*alloc)(void) = QF("alloc");
	void (*init)(qtn_file_t) = QF("init");
	int (*apply)(qtn_file_t, const char *) = QF("apply_to_path");
	int (*initpath)(qtn_file_t, const char *) = QF("init_with_path");
	uint32_t (*getflags)(qtn_file_t) = QF("get_flags");
	const char *(*getid)(qtn_file_t) = QF("get_identifier");
	const void *(*getmd)(qtn_file_t) = QF("get_metadata");
	int (*setmd)(qtn_file_t, const void *, size_t) = QF("set_metadata");
	time_t (*getts)(qtn_file_t) = QF("get_timestamp");
	void (*ffree)(qtn_file_t) = QF("free");
	qtn_file_t qf;
	if (fd >= 0)
		close(fd);
	qf = alloc();
	init(qf);
	setmd(qf, "AB", 2);
	line("qtn.apply_r", "%d", apply(qf, path));
	line("qtn.readback_r", "%d", initpath(qf, path));
	line("qtn.readback_flags", "%x", getflags(qf));
	line("qtn.readback_id_empty", "%d", getid(qf)[0] == 0);
	line("qtn.readback_md", "%c%c", ((const char *)getmd(qf))[0], ((const char *)getmd(qf))[1]);
	line("qtn.readback_ts_pos", "%d", getts(qf) > 0);
	ffree(qf);
	{
		int fd2 = open("/tmp/c60qtn-plain.txt", O_CREAT | O_TRUNC | O_RDWR, 0644);
		qtn_file_t q2 = alloc();
		init(q2);
		if (fd2 >= 0)
			close(fd2);
		line("qtn.noxattr_r", "%d", initpath(q2, "/tmp/c60qtn-plain.txt"));
		ffree(q2);
	}
	unlink(path);
	unlink("/tmp/c60qtn-plain.txt");
}

static void resp_section(void)
{
	line("resp.init_class", "%d", pclass(((void *(*)(void))SYM(QT, "responsibility_init"))()));
	/* get_responsible_for_pid: presence only (host crashes in-probe) */
	line("resp.getpid_self_eq", "%d", ((pid_t (*)(pid_t))SYM(QT,
	    "responsibility_get_pid_responsible_for_pid"))(getpid()) == getpid());
	line("resp.getpid_big", "%d", ((pid_t (*)(pid_t))SYM(QT,
	    "responsibility_get_pid_responsible_for_pid"))(999999));
	{
		uint64_t u = ((uint64_t (*)(pid_t))SYM(QT,
		    "responsibility_get_uniqueid_responsible_for_pid"))(getpid());
		line("resp.uniq_self_valid", "%d", u != 0 && u != UINT64_MAX);
		uint64_t ub = ((uint64_t (*)(pid_t))SYM(QT,
		    "responsibility_get_uniqueid_responsible_for_pid"))(999999);
		line("resp.uniq_big_max", "%d", ub == UINT64_MAX);
	}
	{
		audit_token_t o;
		memset(&o, 0xff, sizeof o);
		int r = ((int (*)(audit_token_t, audit_token_t *))SYM(QT,
		    "responsibility_get_responsible_audit_token_for_audit_token"))(zerotok(), &o);
		line("resp.gettok_r", "%d", r);
		line("resp.gettok_untouched", "%d", o.val[0] == 0xffffffffu);
	}
	line("resp.attribution", "%d", ((pid_t (*)(audit_token_t))SYM(QT,
	    "responsibility_get_attribution_for_audittoken"))(zerotok()));
	line("resp.set_self_tok", "%d", ((int (*)(audit_token_t))SYM(QT,
	    "responsibility_set_audittoken_responsible_for_self"))(zerotok()));
	line("resp.set_caller_self", "%d", ((int (*)(void))SYM(QT,
	    "responsibility_set_caller_responsible_for_self"))());
	line("resp.set_pid_resp", "%d", ((int (*)(pid_t, pid_t))SYM(QT,
	    "responsibility_set_pid_responsible_for_pid"))(getpid(), getpid()));
	line("resp.set_hosted_path", "%d", ((int (*)(const char *))SYM(QT,
	    "responsibility_set_hosted_path"))("/tmp/x"));
	line("resp.set_hosted_team", "%d", ((int (*)(const char *))SYM(QT,
	    "responsibility_set_hosted_team_id"))("TEAM123"));
	{
		posix_spawnattr_t a = NULL;
		int gv = -7, r;
		posix_spawnattr_init(&a);
		line("resp.setdisclaim", "%d", ((int (*)(posix_spawnattr_t, int))SYM(QT,
		    "responsibility_spawnattrs_setdisclaim"))(a, 1));
		r = ((int (*)(posix_spawnattr_t, int *))SYM(QT,
		    "responsibility_spawnattrs_getdisclaim"))(a, &gv);
		line("resp.getdisclaim", "%d", r);
		line("resp.getdisclaim_out", "%d", gv);
		posix_spawnattr_destroy(&a);
	}
	line("resp.identity_skipped", "%d", pclass(((void *(*)(void))SYM(QT,
	    "responsibility_init"))()) != 1);
}

static void elig_section(void)
{
	line("elig.dom_null", "%d", ((int (*)(const char *))SYM(EL, "os_eligibility_domain_for_name"))(NULL));
	line("elig.dom_empty", "%d", ((int (*)(const char *))SYM(EL, "os_eligibility_domain_for_name"))(""));
	line("elig.dom_macos", "%d", ((int (*)(const char *))SYM(EL, "os_eligibility_domain_for_name"))("macos"));
	{
		const char *(*f)(int) = (void *)SYM(EL, "os_eligibility_get_domain_notification_name");
		line("elig.notif1", "%s", f(1) ? f(1) : "(null)");
		line("elig.notif0_null", "%d", f(0) == NULL);
		line("elig.notifneg_null", "%d", f(-1) == NULL);
	}
	{
		void *o = (void *)1;
		int r = ((int (*)(int, void **))SYM(EL, "os_eligibility_get_internal_state"))(1, &o);
		line("elig.state1_r", "%d", r);
		line("elig.state1_null", "%d", o == NULL);
		o = (void *)1;
		r = ((int (*)(int, void **))SYM(EL, "os_eligibility_get_internal_state"))(0, &o);
		line("elig.state0_r", "%d", r);
	}
	{
		void *o = (void *)1;
		int r = ((int (*)(int, void **))SYM(EL, "os_eligibility_get_state_dump"))(1, &o);
		line("elig.dump1_r", "%d", r);
		line("elig.dump1_null", "%d", o == NULL);
	}
	line("elig.testmode1", "%d", ((int (*)(int))SYM(EL, "os_eligibility_set_test_mode"))(1));
	line("elig.testmode0", "%d", ((int (*)(int))SYM(EL, "os_eligibility_set_test_mode"))(0));
	line("elig.load", "%d", ((int (*)(void))SYM(EL, "load_eligibility_answers"))());
	line("elig.reset_all", "%d", ((int (*)(void))SYM(EL, "os_eligibility_reset_all_domains"))());
	line("elig.reset1", "%d", ((int (*)(int))SYM(EL, "os_eligibility_reset_domain"))(1));
	line("elig.set_input", "%d", ((int (*)(int, int, const char *))SYM(EL,
	    "os_eligibility_set_input"))(1, 0, NULL));
	line("elig.dump_dir", "%d", ((int (*)(const char *))SYM(EL,
	    "os_eligibility_dump_sysdiagnose_data_to_dir"))("/tmp/c60eligdump"));
	((int (*)(int))SYM(EL, "os_eligibility_precise_locations"))(1);
	line("elig.precise_survived", "1");
}

static void symp_section(void)
{
	void *o = ((void *(*)(void))SYM(SY, "symptom_new"))();
	line("symp.new_null", "%d", o == NULL);
	line("symp.setq", "%d", ((int (*)(void *, const char *))SYM(SY, "symptom_set_qualifier"))(o, "x"));
	line("symp.setaq", "%d", ((int (*)(void *, const char *))SYM(SY, "symptom_set_additional_qualifier"))(o, "x"));
	line("symp.send", "%d", ((int (*)(void *))SYM(SY, "symptom_send"))(o));
	line("symp.sendimm", "%d", ((int (*)(void *))SYM(SY, "symptom_send_immediate"))(o));
	line("symp.setver1", "%d", ((int (*)(int))SYM(SY, "symptom_framework_set_version"))(1));
	line("symp.setver0", "%d", ((int (*)(int))SYM(SY, "symptom_framework_set_version"))(0));
}

static void secinit_section(void)
{
	line("sec.save", "%d", ((int (*)(const char *, const char *))SYM(SE,
	    "libsecinit_fileoperation_save"))("/tmp/c60sec/a", "/tmp/c60sec/a"));
	line("sec.setattr", "%d", ((int (*)(const char *, int))SYM(SE,
	    "libsecinit_fileoperation_set_attributes"))("/tmp/c60sec/a", 0));
	line("sec.symlink", "%d", ((int (*)(const char *, const char *))SYM(SE,
	    "libsecinit_fileoperation_symlink"))("/tmp/c60sec/a", "/tmp/c60sec/b"));
	line("sec.delete_all", "%d", ((int (*)(void))SYM(SE,
	    "libsecinit_delete_all_data_container_content_for_current_user"))());
}

static void empty_libs(void)
{
	const char *libs[] = { "libsystem_telemetry", "libsystem_kmod",
	    "libsystem_mach", "libsystem_network", "libsystem_oslog",
	    "libsystem_sysctl", "libsystem_trust", "libsystem_util",
	    "libsystem_voucher", "libsystem_extension" };
	unsigned i;
	for (i = 0; i < sizeof(libs) / sizeof(libs[0]); i++) {
		char path[160], name[160];
		void *h;
		snprintf(path, sizeof(path), "/usr/lib/system/%s.dylib", libs[i]);
		h = dlopen(path, RTLD_LAZY);
		snprintf(name, sizeof(name), "empty.%s", libs[i]);
		line(name, "load=%d", h != NULL);
		if (h)
			dlclose(h);
	}
}

static char *read_file(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	char *buf;
	long n;
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)n + 1);
	if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
		free(buf);
		buf = NULL;
	}
	if (buf)
		buf[n] = 0;
	if (len)
		*len = (size_t)n;
	fclose(f);
	return buf;
}

static int split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		size_t l;
		if (nl)
			*nl = 0;
		l = strlen(p);
		if (l && p[l - 1] == '\r')
			p[l - 1] = 0;
		if (*p)
			lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path, NULL);
	char *vbuf = variants_path ? read_file(variants_path, NULL) : NULL;
	static char *gold[8192];
	static char *got[8192];
	static char *var[1024];
	int ng, no, nv, x, y;
	if (!gbuf) {
		printf("C60-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	ng = split_lines(gbuf, gold, 8192);
	no = split_lines(outbuf, got, 8192);
	nv = vbuf ? split_lines(vbuf, var, 1024) : 0;
	for (x = 0; x < ng; x++) {
		for (y = 0; y < no; y++) {
			if (gold[x] && got[y] && strcmp(gold[x], got[y]) == 0) {
				gold[x] = got[y] = NULL;
				matched++;
				break;
			}
		}
	}
	for (y = 0; y < no; y++) {
		int isv = 0, k, len;
		char *eq;
		if (!got[y])
			continue;
		for (k = 0; k < nv; k++) {
			if (var[k][0] != '#' && strcmp(var[k], got[y]) == 0) {
				isv = 1;
				break;
			}
		}
		if (!isv) {
			printf("C60-DIFF extra=%s\n", got[y]);
			diffs++;
			continue;
		}
		eq = strchr(got[y], '=');
		len = eq ? (int)(eq - got[y]) : (int)strlen(got[y]);
		for (x = 0; x < ng; x++) {
			if (gold[x] && strncmp(gold[x], got[y], (size_t)len) == 0 &&
			    gold[x][len] == '=') {
				gold[x] = NULL;
				break;
			}
		}
		printf("C60-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C60-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C60-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C60-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched, variants);
	return 0;
}

int main(int argc, char **argv)
{
	int x;
	const char *empty[] = { "telemetry", "kmod", "mach", "network", "oslog",
	    "sysctl", "trust", "util", "voucher", "extension" };
	(void)empty;
	for (x = 1; x < argc; x++) {
		if (strcmp(argv[x], "--check") == 0 && x + 1 < argc) {
			check_mode = 1;
			golden_path = argv[++x];
			if (x + 1 < argc && strncmp(argv[x + 1], "--", 2) != 0)
				variants_path = argv[++x];
		} else {
			fprintf(stderr, "usage: %s [--check golden [variants]]\n", argv[0]);
			return 2;
		}
	}
	alarm(120);
	setvbuf(stdout, NULL, _IONBF, 0);
	QT = dlopen("/usr/lib/system/libquarantine.dylib", RTLD_LAZY);
	if (QT) {
		/* Fork before loading libsystem_sandbox: on the host, loading
		 * that library makes responsibility_get_responsible_for_pid
		 * crash (C60 resptest3). Child has only libquarantine loaded. */
		int pfd[2];
		if (pipe(pfd) == 0) {
			pid_t pid = fork();
			if (pid == 0) {
				close(pfd[0]);
				resp_section();
				if (write(pfd[1], outbuf, outlen) < 0)
					_exit(2);
				_exit(0);
			}
			close(pfd[1]);
			{
				ssize_t r;
				int st = 0;
				while ((r = read(pfd[0], outbuf + outlen,
				    sizeof(outbuf) - 1 - outlen)) > 0)
					outlen += (size_t)r;
				close(pfd[0]);
				waitpid(pid, &st, 0);
			}
		} else {
			resp_section();
		}
	}
	SB = dlopen("/usr/lib/system/libsystem_sandbox.dylib", RTLD_LAZY);
	EL = dlopen("/usr/lib/system/libsystem_eligibility.dylib", RTLD_LAZY);
	SY = dlopen("/usr/lib/system/libsystem_symptoms.dylib", RTLD_LAZY);
	SE = dlopen("/usr/lib/system/libsystem_secinit.dylib", RTLD_LAZY);
	presence(SB, "libsystem_sandbox", sym_sandbox,
	    sizeof(sym_sandbox) / sizeof(sym_sandbox[0]));
	presence(QT, "libquarantine", sym_quarantine,
	    sizeof(sym_quarantine) / sizeof(sym_quarantine[0]));
	presence(EL, "libsystem_eligibility", sym_eligibility,
	    sizeof(sym_eligibility) / sizeof(sym_eligibility[0]));
	presence(SY, "libsystem_symptoms", sym_symptoms,
	    sizeof(sym_symptoms) / sizeof(sym_symptoms[0]));
	presence(SE, "libsystem_secinit", sym_secinit,
	    sizeof(sym_secinit) / sizeof(sym_secinit[0]));
	if (SB) {
		sb_data();
		sb_checks();
		sb_extensions();
		sb_spawnattrs();
		sb_misc();
		rootless_section();
	}
	if (QT) {
		qt_file();
		qt_proc();
		qt_apply();
	}
	if (EL)
		elig_section();
	if (SY)
		symp_section();
	if (SE)
		secinit_section();
	empty_libs();
	line("end", "1");
	if (!check_mode) {
		/* init_valid_child lines go straight to stdout; re-emit them */
		fputs(outbuf, stdout);
	} else {
		/* live child lines are also buffered: capture via pipe is not
		 * available here, so the child lines are recovered below. */
		fputs(outbuf, stdout);
	}
	return check_mode ? check_output() : 0;
}
