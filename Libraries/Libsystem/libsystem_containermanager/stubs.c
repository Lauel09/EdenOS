#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../eden_unimpl.h"

/*
 * P8-APP-1: FREEDOM container path helpers.
 * Resolve per-identifier container directories under the user's Library and
 * create them on demand (`mkdir -p`) without sandboxing/entitlement gates.
 */
static int
cm_mkdir_p(const char *path, mode_t mode)
{
	char tmp[PATH_MAX];
	size_t len;
	char *p;

	if (path == NULL || path[0] == '\0')
		return -1;
	len = strlen(path);
	if (len >= sizeof(tmp))
		return -1;
	memcpy(tmp, path, len + 1);
	if (len > 1 && tmp[len - 1] == '/')
		tmp[len - 1] = '\0';
	for (p = tmp + 1; *p != '\0'; p++) {
		if (*p == '/') {
			*p = '\0';
			if (mkdir(tmp, mode) != 0 && errno != EEXIST)
				return -1;
			*p = '/';
		}
	}
	if (mkdir(tmp, mode) != 0 && errno != EEXIST)
		return -1;
	return 0;
}

static const char *
cm_home_dir(char *buf, size_t cap)
{
	const char *env_home = getenv("HOME");
	struct passwd *pw;

	if (env_home != NULL && env_home[0] == '/') {
		snprintf(buf, cap, "%s", env_home);
		return buf;
	}
	pw = getpwuid(getuid());
	if (pw != NULL && pw->pw_dir != NULL && pw->pw_dir[0] == '/') {
		snprintf(buf, cap, "%s", pw->pw_dir);
		return buf;
	}
	snprintf(buf, cap, "%s", getuid() == 0 ? "/var/root" : "/tmp");
	return buf;
}

static char *
cm_make_container_path(const char *subdir, const char *identifier,
    const char *suffix, uint64_t *error_out)
{
	char home[PATH_MAX];
	char full[PATH_MAX];
	int n;

	if (identifier == NULL || identifier[0] == '\0' ||
	    strchr(identifier, '/') != NULL || strstr(identifier, "..") != NULL) {
		if (error_out != NULL)
			*error_out = 21; /* CONTAINER_ERROR_INVALID_PARAMS */
		return NULL;
	}
	cm_home_dir(home, sizeof(home));
	if (suffix != NULL && suffix[0] != '\0')
		n = snprintf(full, sizeof(full), "%s/Library/%s/%s/%s",
		    home, subdir, identifier, suffix);
	else
		n = snprintf(full, sizeof(full), "%s/Library/%s/%s",
		    home, subdir, identifier);
	if (n < 0 || (size_t)n >= sizeof(full)) {
		if (error_out != NULL)
			*error_out = 21;
		return NULL;
	}
	(void)cm_mkdir_p(full, 0755);
	if (error_out != NULL)
		*error_out = 0;
	return strdup(full);
}
/* libsystem_containermanager stubs: host dyld_info export surface; functions return 0, data zero-filled. */
unsigned char CMCONTAINERSEAM_DEFAULT[256];
unsigned char CMDISPATCHSEAM_DEFAULT[256];
unsigned char CMFSSEAM_DEFAULT[256];
unsigned char CMNOTIFYSEAM_DEFAULT[256];
unsigned char CMPWDSEAM_DEFAULT[256];
unsigned char CMSANDBOXSEAM_DEFAULT[256];
unsigned char CONTAINER_CLASS_NAMES[256];
unsigned char CONTAINER_CURRENT_MOBILE_UID[256];
unsigned char CONTAINER_INSTALLATION_UID[256];
unsigned char CONTAINER_NOTIFY_GENERATION_INITIAL[256];
unsigned char CONTAINER_NOTIFY_GENERATION_INVALID[256];
unsigned char CONTAINER_NOTIFY_USER_INVALIDATED[256];
unsigned char CONTAINER_PERSONA_CURRENT[256];
unsigned char CONTAINER_PERSONA_PRIMARY[256];
unsigned char CONTAINER_SYSTEM_UID[256];
long _container_init(void) { return 0; }
long _container_notify_copy_notify_name(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_notify_copy_notify_name); return 0; }
long _container_query_get_next_result_sync(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_query_get_next_result_sync); return 0; }
long _container_query_get_result_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_query_get_result_at_index); return 0; }
long _container_query_get_servicing_pid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_query_get_servicing_pid); return 0; }
long _container_query_operation_set_private_flags(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_query_operation_set_private_flags); return 0; }
long _container_query_reset_iterator(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_query_reset_iterator); return 0; }
long _container_references_get_servicing_pid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_references_get_servicing_pid); return 0; }
long _container_traverse_continuation_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_continuation_create); return 0; }
long _container_traverse_continuation_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_continuation_free); return 0; }
long _container_traverse_continuation_pop(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_continuation_pop); return 0; }
long _container_traverse_continuation_push(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_continuation_push); return 0; }
long _container_traverse_get_last_path_component(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_get_last_path_component); return 0; }
long _container_traverse_path_pop(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_path_pop); return 0; }
long _container_traverse_path_push(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_path_push); return 0; }
long _container_traverse_state_deinit(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_state_deinit); return 0; }
long _container_traverse_state_init(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", _container_traverse_state_init); return 0; }
long container_acquire_sandbox_extension(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_acquire_sandbox_extension); return 0; }
long container_audit_token_copy_codesign_hash(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_copy_codesign_hash); return 0; }
long container_audit_token_copy_codesign_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_copy_codesign_identifier); return 0; }
long container_audit_token_copy_codesign_team_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_copy_codesign_team_identifier); return 0; }
long container_audit_token_copy_entitlement(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_copy_entitlement); return 0; }
long container_audit_token_copy_executable_name(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_copy_executable_name); return 0; }
long container_audit_token_for_pid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_for_pid); return 0; }
long container_audit_token_get_codesign_status(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_get_codesign_status); return 0; }
long container_audit_token_get_egid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_get_egid); return 0; }
long container_audit_token_get_euid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_get_euid); return 0; }
long container_audit_token_get_pid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_get_pid); return 0; }
long container_audit_token_get_platform(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_get_platform); return 0; }
long container_audit_token_is_valid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_audit_token_is_valid); return 0; }
long container_authorize(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_authorize); return 0; }
long container_authorize_container(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_authorize_container); return 0; }
long container_authorize_container_for_self(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_authorize_container_for_self); return 0; }
long container_authorize_get_result_description(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_authorize_get_result_description); return 0; }
long container_base64_decode(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_base64_decode); return 0; }
long container_base64_decode_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_base64_decode_string); return 0; }
long container_base64_encode(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_base64_encode); return 0; }
long container_base64_encode_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_base64_encode_string); return 0; }
long container_bundle_copy_data_container(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_bundle_copy_data_container); return 0; }
long container_bundle_copy_data_container_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_bundle_copy_data_container_path); return 0; }
long container_class_for_each_normalized_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_class_for_each_normalized_class); return 0; }
long container_class_normalized(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_class_normalized); return 0; }
long container_class_supports_data_subdirectory(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_class_supports_data_subdirectory); return 0; }
long container_class_supports_randomized_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_class_supports_randomized_path); return 0; }
long container_class_supports_randomized_path_on_current_platform(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_class_supports_randomized_path_on_current_platform); return 0; }
long container_client_copy_decoded_from_xpc_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_copy_decoded_from_xpc_object); return 0; }
long container_client_copy_encoded_xpc_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_copy_encoded_xpc_object); return 0; }
long container_client_copy_entitlement(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_copy_entitlement); return 0; }
long container_client_create_from_audit_token(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_create_from_audit_token); return 0; }
long container_client_get_audit_token(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_audit_token); return 0; }
long container_client_get_codesign_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_codesign_identifier); return 0; }
long container_client_get_codesign_team_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_codesign_team_identifier); return 0; }
long container_client_get_egid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_egid); return 0; }
long container_client_get_euid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_euid); return 0; }
long container_client_get_persona_unique_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_persona_unique_string); return 0; }
long container_client_get_pid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_pid); return 0; }
long container_client_get_platform(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_get_platform); return 0; }
long container_client_initializer(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_initializer); return 0; }
long container_client_is_alive(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_is_alive); return 0; }
long container_client_is_platform_binary(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_is_platform_binary); return 0; }
long container_client_is_sandboxed(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_is_sandboxed); return 0; }
long container_client_is_signature_valid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_is_signature_valid); return 0; }
long container_client_is_signed(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_is_signed); return 0; }
long container_client_is_test_client(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_client_is_test_client); return 0; }
long container_codesign_copy_cdhash(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_codesign_copy_cdhash); return 0; }
long container_codesign_copy_cs_identity(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_codesign_copy_cs_identity); return 0; }
long container_codesign_copy_cs_team_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_codesign_copy_cs_team_identifier); return 0; }
long container_codesign_copy_current_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_codesign_copy_current_identifier); return 0; }
long container_codesign_get_self_audit_token(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_codesign_get_self_audit_token); return 0; }
long container_codesign_get_status(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_codesign_get_status); return 0; }
long container_copy_client(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_client); return 0; }
long container_copy_code_signing_info_for_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_code_signing_info_for_identifier); return 0; }
long container_copy_from_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_from_path); return 0; }
long container_copy_info(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_info); return 0; }
long container_copy_info_value_for_key(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_info_value_for_key); return 0; }
long container_copy_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_object); return 0; }
long container_copy_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_path); return 0; }
long container_copy_persona_unique_strings(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_persona_unique_strings); return 0; }
long container_copy_sandbox_token(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_sandbox_token); return 0; }
long container_copy_unlocalized_description(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_copy_unlocalized_description); return 0; }
long container_create_merged_array(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_merged_array); return 0; }
long container_create_or_lookup(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup); return 0; }
char *container_create_or_lookup_app_group_path_by_app_group_identifier(const char *identifier, void *unused_out) {
	(void)unused_out;
	return cm_make_container_path("Group Containers", identifier, NULL, NULL);
}
long container_create_or_lookup_app_group_paths(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_app_group_paths); return 0; }
long container_create_or_lookup_app_group_paths_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_app_group_paths_for_current_user); return 0; }
long container_create_or_lookup_app_group_paths_for_platform(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_app_group_paths_for_platform); return 0; }
long container_create_or_lookup_app_group_paths_from_entitlements(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_app_group_paths_from_entitlements); return 0; }
long container_create_or_lookup_app_group_paths_from_entitlements_4ls(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_app_group_paths_from_entitlements_4ls); return 0; }
long container_create_or_lookup_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_for_current_user); return 0; }
long container_create_or_lookup_for_platform(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_for_platform); return 0; }
long container_create_or_lookup_group_container_paths_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_group_container_paths_for_current_user); return 0; }
long container_create_or_lookup_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_path); return 0; }
long container_create_or_lookup_path_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_path_for_current_user); return 0; }
long container_create_or_lookup_path_for_platform(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_path_for_platform); return 0; }
long container_create_or_lookup_system_group_paths(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_system_group_paths); return 0; }
long container_create_or_lookup_user_managed_assets_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_user_managed_assets_path); return 0; }
long container_create_or_lookup_user_managed_assets_relative_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_create_or_lookup_user_managed_assets_relative_path); return 0; }
long container_delete(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete); return 0; }
long container_delete_all_container_content(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete_all_container_content); return 0; }
long container_delete_all_data_container_content(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete_all_data_container_content); return 0; }
long container_delete_all_data_container_content_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete_all_data_container_content_for_current_user); return 0; }
long container_delete_array_of_containers(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete_array_of_containers); return 0; }
long container_delete_user_managed_assets(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete_user_managed_assets); return 0; }
long container_delete_with_class_and_identifier_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete_with_class_and_identifier_for_current_user); return 0; }
long container_delete_with_uid_class_and_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_delete_with_uid_class_and_identifier); return 0; }
long container_disk_usage(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_disk_usage); return 0; }
long container_disposition(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_disposition); return 0; }
long container_disposition_for_array(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_disposition_for_array); return 0; }
long container_entitlements_copy_container_identifiers(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_entitlements_copy_container_identifiers); return 0; }
long container_error_copy(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_copy); return 0; }
long container_error_copy_unlocalized_description(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_copy_unlocalized_description); return 0; }
long container_error_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_create); return 0; }
long container_error_create_with_message(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_create_with_message); return 0; }
long container_error_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_free); return 0; }
long container_error_get_category(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_get_category); return 0; }
long container_error_get_message(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_get_message); return 0; }
long container_error_get_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_get_path); return 0; }
long container_error_get_posix_errno(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_get_posix_errno); return 0; }
long container_error_get_type(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_get_type); return 0; }
long container_error_is_fatal(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_is_fatal); return 0; }
long container_error_is_file_system_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_is_file_system_error); return 0; }
long container_error_reinitialize(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_error_reinitialize); return 0; }
long container_flush_container_cache(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_flush_container_cache); return 0; }
long container_flush_persona_cache(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_flush_persona_cache); return 0; }
long container_free_array_of_containers(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_free_array_of_containers); return 0; }
long container_free_client(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_free_client); return 0; }
long container_free_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_free_object); return 0; }
long container_frozenset_copyout_external_bytes(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_copyout_external_bytes); return 0; }
long container_frozenset_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_create); return 0; }
long container_frozenset_create_from_external_bytes(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_create_from_external_bytes); return 0; }
long container_frozenset_destroy(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_destroy); return 0; }
long container_frozenset_enumerate_matches(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_enumerate_matches); return 0; }
long container_frozenset_get_container_class_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_container_class_of_container_at_index); return 0; }
long container_frozenset_get_count(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_count); return 0; }
long container_frozenset_get_creator_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_creator_of_container_at_index); return 0; }
long container_frozenset_get_generation(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_generation); return 0; }
long container_frozenset_get_identifier_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_identifier_of_container_at_index); return 0; }
long container_frozenset_get_is_new_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_is_new_of_container_at_index); return 0; }
long container_frozenset_get_is_transient_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_is_transient_of_container_at_index); return 0; }
long container_frozenset_get_path_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_path_of_container_at_index); return 0; }
long container_frozenset_get_persona_unique_string_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_persona_unique_string_of_container_at_index); return 0; }
long container_frozenset_get_stored_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_stored_string); return 0; }
long container_frozenset_get_uid_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_uid_of_container_at_index); return 0; }
long container_frozenset_get_uma_relative_path_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_uma_relative_path_of_container_at_index); return 0; }
long container_frozenset_get_unique_path_component_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_unique_path_component_of_container_at_index); return 0; }
long container_frozenset_get_uuid_of_container_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_frozenset_get_uuid_of_container_at_index); return 0; }
long container_fs_add_path_component(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_fs_add_path_component); return 0; }
long container_fs_append_trailing_slash(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_fs_append_trailing_slash); return 0; }
long container_fs_item_exists(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_fs_item_exists); return 0; }
long container_fs_item_exists_at(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_fs_item_exists_at); return 0; }
long container_fs_load_plist_at(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_fs_load_plist_at); return 0; }
long container_fs_path_at(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_fs_path_at); return 0; }
long container_fs_resolve_dirent_type_at(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_fs_resolve_dirent_type_at); return 0; }
long container_get_all_with_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_all_with_class); return 0; }
long container_get_all_with_class_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_all_with_class_for_current_user); return 0; }
long container_get_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_class); return 0; }
long container_get_creator_codesign_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_creator_codesign_identifier); return 0; }
long container_get_error_description(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_error_description); return 0; }
long container_get_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_identifier); return 0; }
long container_get_info(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_info); return 0; }
long container_get_info_value_for_key(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_info_value_for_key); return 0; }
long container_get_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_path); return 0; }
long container_get_persona_unique_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_persona_unique_string); return 0; }
long container_get_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_uid); return 0; }
long container_get_unique_path_component(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_unique_path_component); return 0; }
long container_get_user_managed_assets_relative_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_get_user_managed_assets_relative_path); return 0; }
long container_group_container_identifiers_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_group_container_identifiers_for_current_user); return 0; }
long container_info_delete(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_info_delete); return 0; }
long container_info_modify(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_info_modify); return 0; }
long container_info_put(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_info_put); return 0; }
long container_internal_get_first_boot_uuid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_internal_get_first_boot_uuid); return 0; }
long container_invalidate_code_signing_cache(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_invalidate_code_signing_cache); return 0; }
long container_is_equal(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_is_equal); return 0; }
long container_is_new(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_is_new); return 0; }
long container_is_transient(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_is_transient); return 0; }
long container_log_client_fault_logging_is_enabled(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_client_fault_logging_is_enabled); return 0; }
long container_log_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_error); return 0; }
long container_log_error_with_faults(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_error_with_faults); return 0; }
long container_log_ext_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_ext_error); return 0; }
long container_log_ext_error_with_faults(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_ext_error_with_faults); return 0; }
long container_log_handle_for_category(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_handle_for_category); return 0; }
long container_log_replication_disable(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_replication_disable); return 0; }
long container_log_replication_enable_to_uid_relative_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_replication_enable_to_uid_relative_path); return 0; }
long container_log_replication_prune_for_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_replication_prune_for_uid); return 0; }
long container_log_set_client_fault_logging(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_log_set_client_fault_logging); return 0; }
long container_notify_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_create); return 0; }
long container_notify_create_with_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_create_with_class); return 0; }
long container_notify_create_with_initial_gen_count(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_create_with_initial_gen_count); return 0; }
long container_notify_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_free); return 0; }
long container_notify_get_generation(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_get_generation); return 0; }
long container_notify_get_last_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_get_last_error); return 0; }
long container_notify_has_changed(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_has_changed); return 0; }
long container_notify_increment_generation(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_increment_generation); return 0; }
long container_notify_post(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_post); return 0; }
long container_notify_set_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_set_class); return 0; }
long container_notify_set_event_handler(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_set_event_handler); return 0; }
long container_notify_set_flags(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_set_flags); return 0; }
long container_notify_set_generation(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_set_generation); return 0; }
long container_notify_set_queue(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_set_queue); return 0; }
long container_notify_set_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_set_uid); return 0; }
long container_notify_start(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_start); return 0; }
long container_notify_stop(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_notify_stop); return 0; }
long container_object_copy(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_copy); return 0; }
long container_object_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_create); return 0; }
long container_object_create_blank(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_create_blank); return 0; }
long container_object_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_free); return 0; }
long container_object_get_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_class); return 0; }
long container_object_get_creator_codesign_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_creator_codesign_identifier); return 0; }
long container_object_get_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_identifier); return 0; }
long container_object_get_info(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_info); return 0; }
long container_object_get_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_path); return 0; }
long container_object_get_persona_unique_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_persona_unique_string); return 0; }
long container_object_get_query(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_query); return 0; }
long container_object_get_sandbox_token(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_sandbox_token); return 0; }
long container_object_get_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_uid); return 0; }
long container_object_get_unique_path_component(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_unique_path_component); return 0; }
long container_object_get_user_managed_assets_relative_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_user_managed_assets_relative_path); return 0; }
long container_object_get_uuid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_get_uuid); return 0; }
long container_object_is_new(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_is_new); return 0; }
long container_object_is_transient(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_is_transient); return 0; }
long container_object_sandbox_extension_activate(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_sandbox_extension_activate); return 0; }
long container_object_set_backing_store_from_query(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_backing_store_from_query); return 0; }
long container_object_set_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_class); return 0; }
long container_object_set_creator_codesign_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_creator_codesign_identifier); return 0; }
long container_object_set_info(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_info); return 0; }
long container_object_set_is_new(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_is_new); return 0; }
long container_object_set_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_path); return 0; }
long container_object_set_sandbox_token(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_sandbox_token); return 0; }
long container_object_set_transient(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_transient); return 0; }
long container_object_set_unique_path_component(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_unique_path_component); return 0; }
long container_object_set_user_managed_assets_relative_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_user_managed_assets_relative_path); return 0; }
long container_object_set_uuid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_set_uuid); return 0; }
long container_object_update_metadata(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_object_update_metadata); return 0; }
long container_operation_complete_background_tasks(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_operation_complete_background_tasks); return 0; }
long container_operation_delete(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_operation_delete); return 0; }
long container_operation_delete_array(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_operation_delete_array); return 0; }
long container_operation_delete_reclaim_disk_space(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_operation_delete_reclaim_disk_space); return 0; }
long container_paths_context_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_context_create); return 0; }
long container_paths_context_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_context_free); return 0; }
long container_paths_context_set_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_context_set_class); return 0; }
long container_paths_context_set_flags(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_context_set_flags); return 0; }
long container_paths_context_set_persona_unique_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_context_set_persona_unique_string); return 0; }
long container_paths_context_set_transient(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_context_set_transient); return 0; }
long container_paths_context_set_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_context_set_uid); return 0; }
long container_paths_copy_container_at(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_copy_container_at); return 0; }
long container_paths_copy_container_from_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_copy_container_from_path); return 0; }
long container_paths_copy_container_root_path_for_context(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_copy_container_root_path_for_context); return 0; }
long container_paths_copy_part_subpath(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_copy_part_subpath); return 0; }
long container_paths_copy_uid_home_relative(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_copy_uid_home_relative); return 0; }
long container_paths_create_uid_home_relative(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_create_uid_home_relative); return 0; }
long container_paths_enumerate_containers_at(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_paths_enumerate_containers_at); return 0; }
long container_perfect_hash_copyout_external_bytes(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perfect_hash_copyout_external_bytes); return 0; }
long container_perfect_hash_count(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perfect_hash_count); return 0; }
long container_perfect_hash_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perfect_hash_create); return 0; }
long container_perfect_hash_create_from_external_bytes(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perfect_hash_create_from_external_bytes); return 0; }
long container_perfect_hash_destroy(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perfect_hash_destroy); return 0; }
long container_perfect_hash_index_of(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perfect_hash_index_of); return 0; }
long container_perfect_hash_num_indexes(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perfect_hash_num_indexes); return 0; }
long container_perform_data_migration(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perform_data_migration); return 0; }
long container_perform_data_migration_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perform_data_migration_for_current_user); return 0; }
long container_perform_with_client_context(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_perform_with_client_context); return 0; }
long container_persona_collect_all_ids(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_persona_collect_all_ids); return 0; }
long container_persona_convert_unique_string_to_persona_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_persona_convert_unique_string_to_persona_uid); return 0; }
long container_persona_foreach(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_persona_foreach); return 0; }
long container_process_restored_container(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_process_restored_container); return 0; }
long container_pwd_copy_user_home_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_pwd_copy_user_home_path); return 0; }
long container_pwd_for_name(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_pwd_for_name); return 0; }
long container_pwd_for_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_pwd_for_uid); return 0; }
long container_pwd_get_cached_current_user_home_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_pwd_get_cached_current_user_home_path); return 0; }
long container_pwd_get_mobile_user_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_pwd_get_mobile_user_uid); return 0; }
long container_query_copy(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_copy); return 0; }
long container_query_count_results(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_count_results); return 0; }
long container_query_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_create); return 0; }
long container_query_create_from_container(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_create_from_container); return 0; }
long container_query_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_free); return 0; }
long container_query_get_last_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_get_last_error); return 0; }
long container_query_get_single_result(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_get_single_result); return 0; }
long container_query_iterate_results_sync(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_iterate_results_sync); return 0; }
long container_query_iterate_results_with_identifier_sync(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_iterate_results_with_identifier_sync); return 0; }
long container_query_iterate_results_with_subquery_sync(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_iterate_results_with_subquery_sync); return 0; }
long container_query_operation_set_client(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_operation_set_client); return 0; }
long container_query_operation_set_flags(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_operation_set_flags); return 0; }
long container_query_operation_set_part(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_operation_set_part); return 0; }
long container_query_operation_set_part_domain(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_operation_set_part_domain); return 0; }
long container_query_operation_set_platform(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_operation_set_platform); return 0; }
long container_query_set_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_set_class); return 0; }
long container_query_set_group_identifiers(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_set_group_identifiers); return 0; }
long container_query_set_identifiers(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_set_identifiers); return 0; }
long container_query_set_include_other_owners(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_set_include_other_owners); return 0; }
long container_query_set_persona_unique_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_set_persona_unique_string); return 0; }
long container_query_set_transient(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_set_transient); return 0; }
long container_query_set_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_query_set_uid); return 0; }
long container_realpath(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_realpath); return 0; }
long container_realpathat(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_realpathat); return 0; }
long container_recreate_structure(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_recreate_structure); return 0; }
long container_references_add(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_add); return 0; }
long container_references_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_create); return 0; }
long container_references_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_free); return 0; }
long container_references_get_last_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_get_last_error); return 0; }
long container_references_iterate_by_group_sync(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_iterate_by_group_sync); return 0; }
long container_references_iterate_by_owner_sync(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_iterate_by_owner_sync); return 0; }
long container_references_operation_set_flags(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_operation_set_flags); return 0; }
long container_references_remove(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_remove); return 0; }
long container_references_set_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_set_class); return 0; }
long container_references_set_persona_unique_string(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_set_persona_unique_string); return 0; }
long container_references_set_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_references_set_uid); return 0; }
long container_regenerate_uuid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_regenerate_uuid); return 0; }
long container_repair_user_data(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_repair_user_data); return 0; }
long container_replace(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_replace); return 0; }
long container_retry_test(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_retry_test); return 0; }
long container_sandbox_extension_consume(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_sandbox_extension_consume); return 0; }
long container_sandbox_extension_revoke(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_sandbox_extension_revoke); return 0; }
long container_sandbox_issue_custom_extension(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_sandbox_issue_custom_extension); return 0; }
long container_sandbox_issue_extension(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_sandbox_issue_extension); return 0; }
long container_seam_container_reset(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_container_reset); return 0; }
long container_seam_container_set_common(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_container_set_common); return 0; }
long container_seam_dispatch_reset(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_dispatch_reset); return 0; }
long container_seam_dispatch_set_common(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_dispatch_set_common); return 0; }
long container_seam_fs_ensure_lazy_loaded(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_fs_ensure_lazy_loaded); return 0; }
long container_seam_fs_reset(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_fs_reset); return 0; }
long container_seam_fs_set_common(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_fs_set_common); return 0; }
long container_seam_notify_reset(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_notify_reset); return 0; }
long container_seam_notify_set_common(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_notify_set_common); return 0; }
long container_seam_pwd_reset(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_pwd_reset); return 0; }
long container_seam_pwd_set_common(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_pwd_set_common); return 0; }
long container_seam_sandbox_reset(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_sandbox_reset); return 0; }
long container_seam_sandbox_set_common(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_seam_sandbox_set_common); return 0; }
long container_serialize_copy_deserialized_reference(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_serialize_copy_deserialized_reference); return 0; }
long container_serialize_copy_serialized_reference(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_serialize_copy_serialized_reference); return 0; }
long container_set_code_signing_info_for_identifier(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_set_code_signing_info_for_identifier); return 0; }
long container_set_data_protection_for_current_user(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_set_data_protection_for_current_user); return 0; }
long container_set_info_value(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_set_info_value); return 0; }
long container_set_test_lock(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_set_test_lock); return 0; }
long container_stage_shared_system_content(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_stage_shared_system_content); return 0; }
long container_string_rom_copyout_external_bytes(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_string_rom_copyout_external_bytes); return 0; }
long container_string_rom_count(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_string_rom_count); return 0; }
long container_string_rom_create(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_string_rom_create); return 0; }
long container_string_rom_create_from_external_bytes(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_string_rom_create_from_external_bytes); return 0; }
long container_string_rom_destroy(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_string_rom_destroy); return 0; }
long container_string_rom_index_of(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_string_rom_index_of); return 0; }
long container_string_rom_string_at_index(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_string_rom_string_at_index); return 0; }
long container_subdirectories_for_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_subdirectories_for_class); return 0; }
char *container_system_group_path_for_identifier(const char *persona, const char *identifier, uint64_t *error_out) {
	(void)persona;
	return cm_make_container_path("Group Containers", identifier, NULL, error_out);
}
char *container_system_path_for_identifier(const char *persona, const char *identifier, uint64_t *error_out) {
	(void)persona;
	return cm_make_container_path("Containers", identifier, "Data", error_out);
}
long container_test_set_locks_and_restart(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_test_set_locks_and_restart); return 0; }
long container_traverse_directory(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_directory); return 0; }
long container_traverse_node_copy(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_copy); return 0; }
long container_traverse_node_copy_unlocalized_description(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_copy_unlocalized_description); return 0; }
long container_traverse_node_free(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_free); return 0; }
long container_traverse_node_get_depth_from_origin(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_depth_from_origin); return 0; }
long container_traverse_node_get_name(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_name); return 0; }
long container_traverse_node_get_optional_alloc_size(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_alloc_size); return 0; }
long container_traverse_node_get_optional_dp_class(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_dp_class); return 0; }
long container_traverse_node_get_optional_file_id(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_file_id); return 0; }
long container_traverse_node_get_optional_flags(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_flags); return 0; }
long container_traverse_node_get_optional_gid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_gid); return 0; }
long container_traverse_node_get_optional_link_count(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_link_count); return 0; }
long container_traverse_node_get_optional_mode(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_mode); return 0; }
long container_traverse_node_get_optional_parent_fd(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_parent_fd); return 0; }
long container_traverse_node_get_optional_uid(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_optional_uid); return 0; }
long container_traverse_node_get_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_path); return 0; }
long container_traverse_node_get_subordinate_count(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_get_subordinate_count); return 0; }
long container_traverse_node_is_directory(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_is_directory); return 0; }
long container_traverse_node_is_regular_file(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_is_regular_file); return 0; }
long container_traverse_node_is_symlink(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_is_symlink); return 0; }
long container_traverse_node_optional_has_acl(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_traverse_node_optional_has_acl); return 0; }
long container_update_with_container(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_update_with_container); return 0; }
long container_user_managed_assets_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_user_managed_assets_path); return 0; }
long container_user_managed_assets_relative_path(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_user_managed_assets_relative_path); return 0; }
long container_xpc_connection_is_shared(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_connection_is_shared); return 0; }
long container_xpc_create_connection(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_create_connection); return 0; }
long container_xpc_decode_container_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_decode_container_object); return 0; }
long container_xpc_decode_create_container_object_array(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_decode_create_container_object_array); return 0; }
long container_xpc_decode_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_decode_error); return 0; }
long container_xpc_encode_client_onto_message(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_encode_client_onto_message); return 0; }
long container_xpc_encode_container_array(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_encode_container_array); return 0; }
long container_xpc_encode_container_as_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_encode_container_as_object); return 0; }
long container_xpc_encode_container_metadata_as_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_encode_container_metadata_as_object); return 0; }
long container_xpc_encode_container_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_encode_container_object); return 0; }
long container_xpc_encode_error(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_encode_error); return 0; }
long container_xpc_encode_error_as_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_encode_error_as_object); return 0; }
long container_xpc_get_incoming_reply_preprocess_block(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_get_incoming_reply_preprocess_block); return 0; }
long container_xpc_get_outgoing_message_postprocess_block(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_get_outgoing_message_postprocess_block); return 0; }
long container_xpc_get_outgoing_message_send_block(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_get_outgoing_message_send_block); return 0; }
long container_xpc_get_raw_connection(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_get_raw_connection); return 0; }
long container_xpc_invalidate_connection(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_invalidate_connection); return 0; }
long container_xpc_release(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_release); return 0; }
long container_xpc_send_message(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_send_message); return 0; }
long container_xpc_send_sync_message(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_send_sync_message); return 0; }
long container_xpc_send_sync_message_with_object(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_send_sync_message_with_object); return 0; }
long container_xpc_set_client_context_during_block(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_set_client_context_during_block); return 0; }
long container_xpc_set_incoming_reply_preprocess_block(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_set_incoming_reply_preprocess_block); return 0; }
long container_xpc_set_outgoing_message_postprocess_block(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_set_outgoing_message_postprocess_block); return 0; }
long container_xpc_set_outgoing_message_send_block(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_set_outgoing_message_send_block); return 0; }
long container_xpc_set_use_shared_connection(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_set_use_shared_connection); return 0; }
long container_xpc_shared_copy_connection(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", container_xpc_shared_copy_connection); return 0; }
long gCMContainerSeam(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", gCMContainerSeam); return 0; }
long gCMDispatchSeam(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", gCMDispatchSeam); return 0; }
long gCMFSSeam(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", gCMFSSeam); return 0; }
long gCMNotifySeam(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", gCMNotifySeam); return 0; }
long gCMPWDSeam(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", gCMPWDSeam); return 0; }
long gCMSandboxSeam(void) { EDEN_UNIMPL_LOG("libsystem_containermanager", gCMSandboxSeam); return 0; }
