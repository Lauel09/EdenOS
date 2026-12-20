#include "../eden_unimpl.h"
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>
/* C3: generic stubs for libxpc exports with no public specification in ravynOS
 * yet (see Docs/compat/C3.md INFO_NEEDED list). Return 0/NULL. */

long __xpc_connection_set_logging(void) { EDEN_UNIMPL_LOG("libxpc", __xpc_connection_set_logging); return 0; }

typedef struct {
    uint32_t platform;
    uint32_t version;
} eden_availability_version_t;

static uint32_t g_eden_avail_cached_ver = 0;

static int eden_avail_parse_triplet(const char *s, uint32_t *maj, uint32_t *min, uint32_t *sub) {
    uint32_t parts[3] = {0, 0, 0};
    int idx = 0, saw = 0;
    if (!s) return 0;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    while (*s && idx < 3) {
        if (*s >= '0' && *s <= '9') {
            saw = 1;
            parts[idx] = parts[idx] * 10U + (uint32_t)(*s - '0');
            if (parts[idx] > 0xFFFFU) parts[idx] = 0xFFFFU;
        } else if (*s == '.') {
            idx++;
        } else {
            break;
        }
        s++;
    }
    if (!saw) return 0;
    *maj = parts[0];
    *min = parts[1] > 0xFFU ? 0xFFU : parts[1];
    *sub = parts[2] > 0xFFU ? 0xFFU : parts[2];
    return 1;
}

static const char *eden_avail_find(const char *haystack, const char *needle) {
    if (!haystack || !needle || !*needle) return haystack;
    for (const char *p = haystack; *p; p++) {
        const char *h = p, *n = needle;
        while (*h && *n && *h == *n) { h++; n++; }
        if (!*n) return p;
    }
    return NULL;
}

static uint32_t eden_avail_current_version(void) {
    uint32_t cached = __atomic_load_n(&g_eden_avail_cached_ver, __ATOMIC_ACQUIRE);
    if (cached != 0)
        return cached & 0x7FFFFFFFU;

    uint32_t maj = 0, min = 0, sub = 0;
    int ok = 0;
    char ver_str[64];
    size_t len = sizeof(ver_str) - 1;
    if (sysctlbyname("kern.osproductversion", ver_str, &len, NULL, 0) == 0 && len > 0) {
        ver_str[len < sizeof(ver_str) ? len : sizeof(ver_str) - 1] = '\0';
        ok = eden_avail_parse_triplet(ver_str, &maj, &min, &sub);
    }
    if (!ok) {
        int fd = open("/System/Library/CoreServices/SystemVersion.plist", O_RDONLY);
        if (fd >= 0) {
            char buf[4096];
            ssize_t n = read(fd, buf, sizeof(buf) - 1);
            close(fd);
            if (n > 0) {
                buf[n] = '\0';
                const char *k = eden_avail_find(buf, "<key>ProductVersion</key>");
                const char *v = k ? eden_avail_find(k, "<string>") : NULL;
                if (v) ok = eden_avail_parse_triplet(v + 8, &maj, &min, &sub);
            }
        }
    }
    if (!ok) {
        maj = 15; min = 0; sub = 0;
    }
    uint32_t packed = ((maj & 0x7FFFU) << 16) | ((min & 0xFFU) << 8) | (sub & 0xFFU);
    __atomic_store_n(&g_eden_avail_cached_ver, packed | 0x80000000U, __ATOMIC_RELEASE);
    return packed;
}

bool _availability_version_check(uint32_t count, const eden_availability_version_t versions[]) {
    if (count == 0)
        return true;
    if (!versions)
        return false;
    uint32_t cur = eden_avail_current_version();
    uint32_t cur_maj = (cur >> 16) & 0x7FFFU;
    uint32_t cur_min = (cur >> 8) & 0xFFU;
    uint32_t cur_sub = cur & 0xFFU;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t plat = versions[i].platform;
        if (plat != 1U && plat != 6U) /* PLATFORM_MACOS, PLATFORM_MACCATALYST */
            continue;
        uint32_t v = versions[i].version;
        uint32_t req_maj = (v >> 16) & 0xFFFFU;
        uint32_t req_min = (v >> 8) & 0xFFU;
        uint32_t req_sub = v & 0xFFU;
        if (cur_maj > req_maj ||
            (cur_maj == req_maj && (cur_min > req_min ||
                                    (cur_min == req_min && cur_sub >= req_sub)))) {
            return true;
        }
    }
    return false;
}
long _launch_job_query_routine(void) { EDEN_UNIMPL_LOG("libxpc", _launch_job_query_routine); return 0; }
long _launch_job_routine(void) { EDEN_UNIMPL_LOG("libxpc", _launch_job_routine); return 0; }
long _launch_job_routine_async(void) { EDEN_UNIMPL_LOG("libxpc", _launch_job_routine_async); return 0; }
long _launch_msg2(void) { EDEN_UNIMPL_LOG("libxpc", _launch_msg2); return 0; }
long _launch_server_test_routine(void) { EDEN_UNIMPL_LOG("libxpc", _launch_server_test_routine); return 0; }
long _launch_service_stats_copy_4ppse_impl(void) { EDEN_UNIMPL_LOG("libxpc", _launch_service_stats_copy_4ppse_impl); return 0; }
long _launch_service_stats_copy_impl(void) { EDEN_UNIMPL_LOG("libxpc", _launch_service_stats_copy_impl); return 0; }
long _launch_trial_factors_routine(void) { EDEN_UNIMPL_LOG("libxpc", _launch_trial_factors_routine); return 0; }
long _libxpc_initializer(void) { EDEN_UNIMPL_LOG("libxpc", _libxpc_initializer); return 0; }
long _system_ios_support_version_copy_string_sysctl(void) { EDEN_UNIMPL_LOG("libxpc", _system_ios_support_version_copy_string_sysctl); return 0; }
long _system_version_copy_string_plist(void) { EDEN_UNIMPL_LOG("libxpc", _system_version_copy_string_plist); return 0; }
long _system_version_copy_string_sysctl(void) { EDEN_UNIMPL_LOG("libxpc", _system_version_copy_string_sysctl); return 0; }
long _system_version_fallback(void) { EDEN_UNIMPL_LOG("libxpc", _system_version_fallback); return 0; }
long _system_version_parse_string(void) { EDEN_UNIMPL_LOG("libxpc", _system_version_parse_string); return 0; }
long _system_version_plist_path(void) { EDEN_UNIMPL_LOG("libxpc", _system_version_plist_path); return 0; }
long _xpc_connection_create_internal_listener(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_connection_create_internal_listener); return 0; }
long _xpc_connection_get_parent_4test(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_connection_get_parent_4test); return 0; }
long _xpc_connection_get_recvp_4test(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_connection_get_recvp_4test); return 0; }
long _xpc_dictionary_create_reply_with_port(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_dictionary_create_reply_with_port); return 0; }
long _xpc_dictionary_extract_reply_msg_id(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_dictionary_extract_reply_msg_id); return 0; }
long _xpc_dictionary_get_reply_msg_id(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_dictionary_get_reply_msg_id); return 0; }
long _xpc_dictionary_get_transaction(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_dictionary_get_transaction); return 0; }
long _xpc_dictionary_set_remote_connection(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_dictionary_set_remote_connection); return 0; }
long _xpc_dictionary_set_reply_msg_id(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_dictionary_set_reply_msg_id); return 0; }
long _xpc_domain_routine(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_domain_routine); return 0; }
long _xpc_event_key_stream_name(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_event_key_stream_name); return 0; }
long _xpc_fd_get_port(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_fd_get_port); return 0; }
long _xpc_payload_create_from_mach_msg(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_payload_create_from_mach_msg); return 0; }
long _xpc_peer_requirement_match_token(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_peer_requirement_match_token); return 0; }
long _xpc_pipe_handle_mig(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_pipe_handle_mig); return 0; }
long _xpc_pipe_interface_routine_async(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_pipe_interface_routine_async); return 0; }
long _xpc_pipe_interface_simpleroutine(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_pipe_interface_simpleroutine); return 0; }
long _xpc_runtime_get_entitlements_data(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_runtime_get_entitlements_data); return 0; }
long _xpc_runtime_get_self_entitlements(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_runtime_get_self_entitlements); return 0; }
long _xpc_runtime_process_has_entered_sandbox(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_runtime_process_has_entered_sandbox); return 0; }
long _xpc_service_last_xref_cancel(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_service_last_xref_cancel); return 0; }
long _xpc_service_routine(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_service_routine); return 0; }
long _xpc_session_extract_connection_4SWIFT(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_session_extract_connection_4SWIFT); return 0; }
long _xpc_spawnattr_binprefs_pack(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_binprefs_pack); return 0; }
long _xpc_spawnattr_binprefs_size(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_binprefs_size); return 0; }
long _xpc_spawnattr_binprefs_unpack(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_binprefs_unpack); return 0; }
long _xpc_spawnattr_pack_bytes(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_pack_bytes); return 0; }
long _xpc_spawnattr_pack_string(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_pack_string); return 0; }
long _xpc_spawnattr_pack_string_fragment(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_pack_string_fragment); return 0; }
long _xpc_spawnattr_unpack_bytes(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_unpack_bytes); return 0; }
long _xpc_spawnattr_unpack_string(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_unpack_string); return 0; }
long _xpc_spawnattr_unpack_strings(void) { EDEN_UNIMPL_LOG("libxpc", _xpc_spawnattr_unpack_strings); return 0; }
long amfi_developer_mode_resolved(void) { EDEN_UNIMPL_LOG("libxpc", amfi_developer_mode_resolved); return 0; }
long amfi_developer_mode_status(void) { EDEN_UNIMPL_LOG("libxpc", amfi_developer_mode_status); return 0; }
long amfi_interface_authorize_local_signing(void) { EDEN_UNIMPL_LOG("libxpc", amfi_interface_authorize_local_signing); return 0; }
long amfi_interface_cdhash_in_trustcache(void) { EDEN_UNIMPL_LOG("libxpc", amfi_interface_cdhash_in_trustcache); return 0; }
long amfi_interface_get_local_signing_private_key(void) { EDEN_UNIMPL_LOG("libxpc", amfi_interface_get_local_signing_private_key); return 0; }
long amfi_interface_get_local_signing_public_key(void) { EDEN_UNIMPL_LOG("libxpc", amfi_interface_get_local_signing_public_key); return 0; }
long amfi_interface_query_bootarg_state(void) { EDEN_UNIMPL_LOG("libxpc", amfi_interface_query_bootarg_state); return 0; }
long amfi_interface_set_local_signing_public_key(void) { EDEN_UNIMPL_LOG("libxpc", amfi_interface_set_local_signing_public_key); return 0; }
long amfi_launch_constraint_matches_process(void) { EDEN_UNIMPL_LOG("libxpc", amfi_launch_constraint_matches_process); return 0; }
long amfi_restricted_execution_mode_enable(void) { EDEN_UNIMPL_LOG("libxpc", amfi_restricted_execution_mode_enable); return 0; }
long amfi_restricted_execution_mode_status(void) { EDEN_UNIMPL_LOG("libxpc", amfi_restricted_execution_mode_status); return 0; }
long launch_active_user_login(void) { EDEN_UNIMPL_LOG("libxpc", launch_active_user_login); return 0; }
long launch_active_user_logout(void) { EDEN_UNIMPL_LOG("libxpc", launch_active_user_logout); return 0; }
long launch_add_external_service(void) { EDEN_UNIMPL_LOG("libxpc", launch_add_external_service); return 0; }
long launch_bootout_user_service_4coresim(void) { EDEN_UNIMPL_LOG("libxpc", launch_bootout_user_service_4coresim); return 0; }
long launch_bootout_user_service_4coresim_with_flags(void) { EDEN_UNIMPL_LOG("libxpc", launch_bootout_user_service_4coresim_with_flags); return 0; }
long launch_copy_busy_extension_instances(void) { EDEN_UNIMPL_LOG("libxpc", launch_copy_busy_extension_instances); return 0; }
long launch_copy_endpoints_properties_for_pid(void) { EDEN_UNIMPL_LOG("libxpc", launch_copy_endpoints_properties_for_pid); return 0; }
long launch_copy_extension_properties(void) { EDEN_UNIMPL_LOG("libxpc", launch_copy_extension_properties); return 0; }
long launch_copy_extension_properties_for_pid(void) { EDEN_UNIMPL_LOG("libxpc", launch_copy_extension_properties_for_pid); return 0; }
long launch_copy_properties_for_pid_4assertiond(void) { EDEN_UNIMPL_LOG("libxpc", launch_copy_properties_for_pid_4assertiond); return 0; }
long launch_create_persona(void) { EDEN_UNIMPL_LOG("libxpc", launch_create_persona); return 0; }
long launch_cryptex_terminate(void) { EDEN_UNIMPL_LOG("libxpc", launch_cryptex_terminate); return 0; }
long launch_destroy_persona(void) { EDEN_UNIMPL_LOG("libxpc", launch_destroy_persona); return 0; }
long launch_disable_directory(void) { EDEN_UNIMPL_LOG("libxpc", launch_disable_directory); return 0; }
long launch_enable_directory(void) { EDEN_UNIMPL_LOG("libxpc", launch_enable_directory); return 0; }
long launch_extension_check_in_live_4UIKit(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_check_in_live_4UIKit); return 0; }
long launch_extension_property_bundle_id(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_property_bundle_id); return 0; }
long launch_extension_property_host_bundle_id(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_property_host_bundle_id); return 0; }
long launch_extension_property_host_pid(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_property_host_pid); return 0; }
long launch_extension_property_path(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_property_path); return 0; }
long launch_extension_property_pid(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_property_pid); return 0; }
long launch_extension_property_version(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_property_version); return 0; }
long launch_extension_property_xpc_bundle(void) { EDEN_UNIMPL_LOG("libxpc", launch_extension_property_xpc_bundle); return 0; }
long launch_get_service_enabled(void) { EDEN_UNIMPL_LOG("libxpc", launch_get_service_enabled); return 0; }
long launch_get_system_service_enabled(void) { EDEN_UNIMPL_LOG("libxpc", launch_get_system_service_enabled); return 0; }
long launch_job_query_get_additional_job_properties(void) { EDEN_UNIMPL_LOG("libxpc", launch_job_query_get_additional_job_properties); return 0; }
long launch_load_jetsam_properties_path(void) { EDEN_UNIMPL_LOG("libxpc", launch_load_jetsam_properties_path); return 0; }
long launch_load_mounted_jetsam_properties(void) { EDEN_UNIMPL_LOG("libxpc", launch_load_mounted_jetsam_properties); return 0; }
long launch_path_for_user_service_4coresim(void) { EDEN_UNIMPL_LOG("libxpc", launch_path_for_user_service_4coresim); return 0; }
long launch_perfcheck_property_endpoint_active(void) { EDEN_UNIMPL_LOG("libxpc", launch_perfcheck_property_endpoint_active); return 0; }
long launch_perfcheck_property_endpoint_event(void) { EDEN_UNIMPL_LOG("libxpc", launch_perfcheck_property_endpoint_event); return 0; }
long launch_perfcheck_property_endpoint_name(void) { EDEN_UNIMPL_LOG("libxpc", launch_perfcheck_property_endpoint_name); return 0; }
long launch_perfcheck_property_endpoint_needs_activation(void) { EDEN_UNIMPL_LOG("libxpc", launch_perfcheck_property_endpoint_needs_activation); return 0; }
long launch_perfcheck_property_endpoints(void) { EDEN_UNIMPL_LOG("libxpc", launch_perfcheck_property_endpoints); return 0; }
long launch_remove_external_service(void) { EDEN_UNIMPL_LOG("libxpc", launch_remove_external_service); return 0; }
long launch_service_instance_copy_uuids(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_instance_copy_uuids); return 0; }
long launch_service_instance_create(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_instance_create); return 0; }
long launch_service_instance_remove(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_instance_remove); return 0; }
long launch_service_stats_disable(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_stats_disable); return 0; }
long launch_service_stats_disable_4ppse(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_stats_disable_4ppse); return 0; }
long launch_service_stats_enable(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_stats_enable); return 0; }
long launch_service_stats_enable_4ppse(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_stats_enable_4ppse); return 0; }
long launch_service_stats_is_enabled(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_stats_is_enabled); return 0; }
long launch_service_stats_is_enabled_4ppse(void) { EDEN_UNIMPL_LOG("libxpc", launch_service_stats_is_enabled_4ppse); return 0; }
long launch_set_service_enabled(void) { EDEN_UNIMPL_LOG("libxpc", launch_set_service_enabled); return 0; }
long launch_set_system_service_enabled(void) { EDEN_UNIMPL_LOG("libxpc", launch_set_system_service_enabled); return 0; }
long launch_trial_factors_active_reload(void) { EDEN_UNIMPL_LOG("libxpc", launch_trial_factors_active_reload); return 0; }
long launch_urgent_log_submission_completed(void) { EDEN_UNIMPL_LOG("libxpc", launch_urgent_log_submission_completed); return 0; }
long launch_userspace_reboot_with_purpose(void) { EDEN_UNIMPL_LOG("libxpc", launch_userspace_reboot_with_purpose); return 0; }
long launch_version_for_user_service_4coresim(void) { EDEN_UNIMPL_LOG("libxpc", launch_version_for_user_service_4coresim); return 0; }
long os_system_version_get_current_version(void) { EDEN_UNIMPL_LOG("libxpc", os_system_version_get_current_version); return 0; }
long os_system_version_get_ios_support_version(void) { EDEN_UNIMPL_LOG("libxpc", os_system_version_get_ios_support_version); return 0; }
long os_system_version_sim_get_current_host_version(void) { EDEN_UNIMPL_LOG("libxpc", os_system_version_sim_get_current_host_version); return 0; }
long os_transaction_log_active(void) { EDEN_UNIMPL_LOG("libxpc", os_transaction_log_active); return 0; }
long place_hold_on_real_loginwindow(void) { EDEN_UNIMPL_LOG("libxpc", place_hold_on_real_loginwindow); return 0; }
long reboot3(void) { EDEN_UNIMPL_LOG("libxpc", reboot3); return 0; }
long xpc_activity_add_eligibility_changed_handler(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_add_eligibility_changed_handler); return 0; }
long xpc_activity_debug(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_debug); return 0; }
long xpc_activity_defer_until_network_change(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_defer_until_network_change); return 0; }
long xpc_activity_defer_until_percentage(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_defer_until_percentage); return 0; }
long xpc_activity_list(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_list); return 0; }
long xpc_activity_remove_eligibility_changed_handler(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_remove_eligibility_changed_handler); return 0; }
long xpc_activity_run(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_run); return 0; }
long xpc_activity_should_be_data_budgeted(void) { EDEN_UNIMPL_LOG("libxpc", xpc_activity_should_be_data_budgeted); return 0; }
long xpc_add_bundle(void) { EDEN_UNIMPL_LOG("libxpc", xpc_add_bundle); return 0; }
long xpc_add_bundle_with_lwcr(void) { EDEN_UNIMPL_LOG("libxpc", xpc_add_bundle_with_lwcr); return 0; }
long xpc_add_bundles_for_domain(void) { EDEN_UNIMPL_LOG("libxpc", xpc_add_bundles_for_domain); return 0; }
long xpc_atfork_child(void) { EDEN_UNIMPL_LOG("libxpc", xpc_atfork_child); return 0; }
long xpc_atfork_parent(void) { EDEN_UNIMPL_LOG("libxpc", xpc_atfork_parent); return 0; }
long xpc_atfork_prepare(void) { EDEN_UNIMPL_LOG("libxpc", xpc_atfork_prepare); return 0; }
long xpc_binprefs_add(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_add); return 0; }
long xpc_binprefs_alloc(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_alloc); return 0; }
long xpc_binprefs_copy(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_copy); return 0; }
long xpc_binprefs_copy_description(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_copy_description); return 0; }
long xpc_binprefs_count(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_count); return 0; }
long xpc_binprefs_cpu_subtype(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_cpu_subtype); return 0; }
long xpc_binprefs_cpu_type(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_cpu_type); return 0; }
long xpc_binprefs_equal(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_equal); return 0; }
long xpc_binprefs_init(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_init); return 0; }
long xpc_binprefs_is_noop(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_is_noop); return 0; }
long xpc_binprefs_set_psattr(void) { EDEN_UNIMPL_LOG("libxpc", xpc_binprefs_set_psattr); return 0; }
long xpc_bs_main(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bs_main); return 0; }
long xpc_bundle_copy_info_dictionary(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_copy_info_dictionary); return 0; }
long xpc_bundle_copy_normalized_cryptex_path(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_copy_normalized_cryptex_path); return 0; }
long xpc_bundle_copy_services(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_copy_services); return 0; }
long xpc_bundle_create(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_create); return 0; }
long xpc_bundle_create_from_origin(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_create_from_origin); return 0; }
long xpc_bundle_create_from_origin_with_string_cache(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_create_from_origin_with_string_cache); return 0; }
long xpc_bundle_create_main(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_create_main); return 0; }
long xpc_bundle_create_with_string_cache(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_create_with_string_cache); return 0; }
long xpc_bundle_get_error(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_get_error); return 0; }
long xpc_bundle_get_executable_path(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_get_executable_path); return 0; }
long xpc_bundle_get_info_dictionary(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_get_info_dictionary); return 0; }
long xpc_bundle_get_path(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_get_path); return 0; }
long xpc_bundle_get_property(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_get_property); return 0; }
long xpc_bundle_get_xpcservice_dictionary(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_get_xpcservice_dictionary); return 0; }
long xpc_bundle_populate(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_populate); return 0; }
long xpc_bundle_resolve(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_resolve); return 0; }
long xpc_bundle_resolve_on_queue(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_resolve_on_queue); return 0; }
long xpc_bundle_resolve_sync(void) { EDEN_UNIMPL_LOG("libxpc", xpc_bundle_resolve_sync); return 0; }
long xpc_coalition_history_pipe_async(void) { EDEN_UNIMPL_LOG("libxpc", xpc_coalition_history_pipe_async); return 0; }
long xpc_connection_bs_seal_listener(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_bs_seal_listener); return 0; }
long xpc_connection_create_bs_service_listener(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_create_bs_service_listener); return 0; }
long xpc_connection_create_listener(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_create_listener); return 0; }
long xpc_connection_enable_sim2host_4sim(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_enable_sim2host_4sim); return 0; }
long xpc_connection_enable_termination_imminent_event(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_enable_termination_imminent_event); return 0; }
long xpc_connection_get_bs_type(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_get_bs_type); return 0; }
long xpc_connection_get_filter_policy_id_4test(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_get_filter_policy_id_4test); return 0; }
long xpc_connection_get_instance(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_get_instance); return 0; }
long xpc_connection_get_peer_instance(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_get_peer_instance); return 0; }
long xpc_connection_is_extension(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_is_extension); return 0; }
long xpc_connection_kill(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_kill); return 0; }
long xpc_connection_send_notification(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_send_notification); return 0; }
long xpc_connection_set_bootstrap(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_bootstrap); return 0; }
long xpc_connection_set_bs_type(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_bs_type); return 0; }
long xpc_connection_set_distorter(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_distorter); return 0; }
long xpc_connection_set_event_channel(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_event_channel); return 0; }
long xpc_connection_set_instance(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_instance); return 0; }
long xpc_connection_set_instance_binpref(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_instance_binpref); return 0; }
long xpc_connection_set_non_launching(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_non_launching); return 0; }
long xpc_connection_set_oneshot_instance(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_oneshot_instance); return 0; }
long xpc_connection_set_qos_class_fallback(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_qos_class_fallback); return 0; }
long xpc_connection_set_qos_class_floor(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_qos_class_floor); return 0; }
long xpc_connection_set_target_user_session_uid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_connection_set_target_user_session_uid); return 0; }
long xpc_copy_bootstrap(void) { EDEN_UNIMPL_LOG("libxpc", xpc_copy_bootstrap); return 0; }
long xpc_copy_code_signing_identity_for_token(void) { EDEN_UNIMPL_LOG("libxpc", xpc_copy_code_signing_identity_for_token); return 0; }
long xpc_copy_domain(void) { EDEN_UNIMPL_LOG("libxpc", xpc_copy_domain); return 0; }
long xpc_copy_entitlements_data_for_token(void) { EDEN_UNIMPL_LOG("libxpc", xpc_copy_entitlements_data_for_token); return 0; }
long xpc_copy_event(void) { EDEN_UNIMPL_LOG("libxpc", xpc_copy_event); return 0; }
long xpc_copy_event_entitlements(void) { EDEN_UNIMPL_LOG("libxpc", xpc_copy_event_entitlements); return 0; }
long xpc_create_from_ce_der(void) { EDEN_UNIMPL_LOG("libxpc", xpc_create_from_ce_der); return 0; }
long xpc_create_from_ce_der_with_key(void) { EDEN_UNIMPL_LOG("libxpc", xpc_create_from_ce_der_with_key); return 0; }
long xpc_create_from_plist_descriptor(void) { EDEN_UNIMPL_LOG("libxpc", xpc_create_from_plist_descriptor); return 0; }
long xpc_create_from_serialization_with_ool(void) { EDEN_UNIMPL_LOG("libxpc", xpc_create_from_serialization_with_ool); return 0; }
long xpc_create_from_serialization_with_string_cache(void) { EDEN_UNIMPL_LOG("libxpc", xpc_create_from_serialization_with_string_cache); return 0; }
long xpc_dictionary_handoff_reply(void) { EDEN_UNIMPL_LOG("libxpc", xpc_dictionary_handoff_reply); return 0; }
long xpc_dictionary_handoff_reply_f(void) { EDEN_UNIMPL_LOG("libxpc", xpc_dictionary_handoff_reply_f); return 0; }
long xpc_dictionary_send_reply(void) { EDEN_UNIMPL_LOG("libxpc", xpc_dictionary_send_reply); return 0; }
long xpc_dictionary_send_reply_4SWIFT(void) { EDEN_UNIMPL_LOG("libxpc", xpc_dictionary_send_reply_4SWIFT); return 0; }
long xpc_endpoint_create_bs_named_user(void) { EDEN_UNIMPL_LOG("libxpc", xpc_endpoint_create_bs_named_user); return 0; }
long xpc_endpoint_create_bs_service(void) { EDEN_UNIMPL_LOG("libxpc", xpc_endpoint_create_bs_service); return 0; }
long xpc_endpoint_get_bs_job_handle(void) { EDEN_UNIMPL_LOG("libxpc", xpc_endpoint_get_bs_job_handle); return 0; }
long xpc_event_publisher_activate(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_activate); return 0; }
long xpc_event_publisher_copy_event(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_copy_event); return 0; }
long xpc_event_publisher_create(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_create); return 0; }
long xpc_event_publisher_create_subscription(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_create_subscription); return 0; }
long xpc_event_publisher_fire(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_fire); return 0; }
long xpc_event_publisher_fire_barrier(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_fire_barrier); return 0; }
long xpc_event_publisher_fire_noboost(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_fire_noboost); return 0; }
long xpc_event_publisher_fire_with_reply(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_fire_with_reply); return 0; }
long xpc_event_publisher_fire_with_reply_sync(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_fire_with_reply_sync); return 0; }
long xpc_event_publisher_get_subscriber_asid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_get_subscriber_asid); return 0; }
long xpc_event_publisher_set_error_handler(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_set_error_handler); return 0; }
long xpc_event_publisher_set_event(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_set_event); return 0; }
long xpc_event_publisher_set_handler(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_set_handler); return 0; }
long xpc_event_publisher_set_initial_load_completed_handler_4remoted(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_set_initial_load_completed_handler_4remoted); return 0; }
long xpc_event_publisher_set_subscriber_keepalive(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_set_subscriber_keepalive); return 0; }
long xpc_event_publisher_set_throttling(void) { EDEN_UNIMPL_LOG("libxpc", xpc_event_publisher_set_throttling); return 0; }
long xpc_exit_reason_get_label(void) { EDEN_UNIMPL_LOG("libxpc", xpc_exit_reason_get_label); return 0; }
long xpc_extension_type_init(void) { EDEN_UNIMPL_LOG("libxpc", xpc_extension_type_init); return 0; }
long xpc_file_transfer_cancel(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_cancel); return 0; }
long xpc_file_transfer_copy_io(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_copy_io); return 0; }
long xpc_file_transfer_create_with_fd(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_create_with_fd); return 0; }
long xpc_file_transfer_create_with_path(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_create_with_path); return 0; }
long xpc_file_transfer_get_size(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_get_size); return 0; }
long xpc_file_transfer_get_transfer_id(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_get_transfer_id); return 0; }
long xpc_file_transfer_send_finished(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_send_finished); return 0; }
long xpc_file_transfer_set_transport_writing_callbacks(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_set_transport_writing_callbacks); return 0; }
long xpc_file_transfer_write_finished(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_write_finished); return 0; }
long xpc_file_transfer_write_to_fd(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_write_to_fd); return 0; }
long xpc_file_transfer_write_to_path(void) { EDEN_UNIMPL_LOG("libxpc", xpc_file_transfer_write_to_path); return 0; }
long xpc_generate_audit_token(void) { EDEN_UNIMPL_LOG("libxpc", xpc_generate_audit_token); return 0; }
long xpc_get_attachment_endpoint(void) { EDEN_UNIMPL_LOG("libxpc", xpc_get_attachment_endpoint); return 0; }
long xpc_get_event_name(void) { EDEN_UNIMPL_LOG("libxpc", xpc_get_event_name); return 0; }
long xpc_get_instance(void) { EDEN_UNIMPL_LOG("libxpc", xpc_get_instance); return 0; }
long xpc_get_service_name_from_pid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_get_service_name_from_pid); return 0; }
long xpc_get_service_uid_for_token(void) { EDEN_UNIMPL_LOG("libxpc", xpc_get_service_uid_for_token); return 0; }
long xpc_handle_service(void) { EDEN_UNIMPL_LOG("libxpc", xpc_handle_service); return 0; }
long xpc_handle_subservice(void) { EDEN_UNIMPL_LOG("libxpc", xpc_handle_subservice); return 0; }
long xpc_impersonate_user(void) { EDEN_UNIMPL_LOG("libxpc", xpc_impersonate_user); return 0; }
long xpc_init_services(void) { EDEN_UNIMPL_LOG("libxpc", xpc_init_services); return 0; }
long xpc_install_remote_hooks(void) { EDEN_UNIMPL_LOG("libxpc", xpc_install_remote_hooks); return 0; }
long xpc_is_system_session(void) { EDEN_UNIMPL_LOG("libxpc", xpc_is_system_session); return 0; }

long xpc_make_serialization(void) { EDEN_UNIMPL_LOG("libxpc", xpc_make_serialization); return 0; }
long xpc_make_serialization_with_ool(void) { EDEN_UNIMPL_LOG("libxpc", xpc_make_serialization_with_ool); return 0; }
long xpc_pipe_create_reply_from_port(void) { EDEN_UNIMPL_LOG("libxpc", xpc_pipe_create_reply_from_port); return 0; }
long xpc_pipe_create_with_user_session_uid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_pipe_create_with_user_session_uid); return 0; }
long xpc_pipe_routine_async(void) { EDEN_UNIMPL_LOG("libxpc", xpc_pipe_routine_async); return 0; }
long xpc_pipe_routine_forward(void) { EDEN_UNIMPL_LOG("libxpc", xpc_pipe_routine_forward); return 0; }
long xpc_pipe_routine_with_flags(void) { EDEN_UNIMPL_LOG("libxpc", xpc_pipe_routine_with_flags); return 0; }
long xpc_pipe_simpleroutine(void) { EDEN_UNIMPL_LOG("libxpc", xpc_pipe_simpleroutine); return 0; }
long xpc_receive_mach_msg(void) { EDEN_UNIMPL_LOG("libxpc", xpc_receive_mach_msg); return 0; }
long xpc_receive_mach_msg_validate_hdr(void) { EDEN_UNIMPL_LOG("libxpc", xpc_receive_mach_msg_validate_hdr); return 0; }
long xpc_receive_remote_msg(void) { EDEN_UNIMPL_LOG("libxpc", xpc_receive_remote_msg); return 0; }
long xpc_service_attach(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_attach); return 0; }
long xpc_service_attach_with_flags(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_attach_with_flags); return 0; }
long xpc_service_create(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_create); return 0; }
long xpc_service_create_from_specifier(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_create_from_specifier); return 0; }
long xpc_service_get_rendezvous_token(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_get_rendezvous_token); return 0; }
long xpc_service_instance_dup2(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_dup2); return 0; }
long xpc_service_instance_get_context(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_get_context); return 0; }
long xpc_service_instance_get_host_pid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_get_host_pid); return 0; }
long xpc_service_instance_get_pid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_get_pid); return 0; }
long xpc_service_instance_get_type(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_get_type); return 0; }
long xpc_service_instance_is_configurable(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_is_configurable); return 0; }
long xpc_service_instance_run(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_run); return 0; }
long xpc_service_instance_set_archpref(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_archpref); return 0; }
long xpc_service_instance_set_binpref(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_binpref); return 0; }
long xpc_service_instance_set_context(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_context); return 0; }
long xpc_service_instance_set_cwd(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_cwd); return 0; }
long xpc_service_instance_set_endpoint(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_endpoint); return 0; }
long xpc_service_instance_set_environment(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_environment); return 0; }
long xpc_service_instance_set_finalizer_f(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_finalizer_f); return 0; }
long xpc_service_instance_set_jetsam_properties(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_jetsam_properties); return 0; }
long xpc_service_instance_set_path(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_path); return 0; }
long xpc_service_instance_set_start_suspended(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_start_suspended); return 0; }
long xpc_service_instance_set_use_sec_transition_shims(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_instance_set_use_sec_transition_shims); return 0; }
long xpc_service_kickstart(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_kickstart); return 0; }
long xpc_service_kickstart_with_flags(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_kickstart_with_flags); return 0; }
long xpc_service_set_attach_handler(void) { EDEN_UNIMPL_LOG("libxpc", xpc_service_set_attach_handler); return 0; }
long xpc_session_set_instance(void) { EDEN_UNIMPL_LOG("libxpc", xpc_session_set_instance); return 0; }
long xpc_session_set_target_user_session_uid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_session_set_target_user_session_uid); return 0; }
long xpc_set_event(void) { EDEN_UNIMPL_LOG("libxpc", xpc_set_event); return 0; }
long xpc_set_event_state(void) { EDEN_UNIMPL_LOG("libxpc", xpc_set_event_state); return 0; }
long xpc_set_event_with_flags(void) { EDEN_UNIMPL_LOG("libxpc", xpc_set_event_with_flags); return 0; }
long xpc_set_idle_handler(void) { EDEN_UNIMPL_LOG("libxpc", xpc_set_idle_handler); return 0; }
long xpc_test_symbols_exported(void) { EDEN_UNIMPL_LOG("libxpc", xpc_test_symbols_exported); return 0; }
long xpc_track_activity(void) { EDEN_UNIMPL_LOG("libxpc", xpc_track_activity); return 0; }
long xpc_traverse_serialized_data(void) { EDEN_UNIMPL_LOG("libxpc", xpc_traverse_serialized_data); return 0; }
long xpc_user_sessions_enabled(void) { EDEN_UNIMPL_LOG("libxpc", xpc_user_sessions_enabled); return 0; }
long xpc_user_sessions_get_foreground_uid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_user_sessions_get_foreground_uid); return 0; }
long xpc_user_sessions_get_session_uid(void) { EDEN_UNIMPL_LOG("libxpc", xpc_user_sessions_get_session_uid); return 0; }