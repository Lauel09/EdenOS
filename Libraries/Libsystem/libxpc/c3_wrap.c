/* C3: forwarders for symbols libxpc exports on macOS but ravynOS keeps
 * in liblaunch.dylib. RTLD_NEXT finds liblaunch impl (ravyn dyld
 * supports RTLD_NEXT, Libraries/dyld/dyld3/APIs.cpp). */
#include <stddef.h>
#include <string.h>
#include <dlfcn.h>
#include <stdint.h>
typedef long (*c3_fn_t)(void *, void *, void *, void *, void *, void *);
static long c3_fwd(const char *name, void *a, void *b, void *c, void *d, void *e, void *f)
{
	c3_fn_t fn = (c3_fn_t)dlsym(RTLD_NEXT, name);

	if (fn == NULL &&
	    (strcmp(name, "bootstrap_look_up") == 0 ||
	     strcmp(name, "bootstrap_check_in") == 0))
		return (1);
	return fn ? fn(a, b, c, d, e, f) : 0;
}
long _spawn_via_launchd(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_spawn_via_launchd", a, b, c, d, e, f); }
long _vproc_get_last_exit_status(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_get_last_exit_status", a, b, c, d, e, f); }
long _vproc_grab_subset(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_grab_subset", a, b, c, d, e, f); }
long _vproc_kickstart_by_label(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_kickstart_by_label", a, b, c, d, e, f); }
long _vproc_log(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_log", a, b, c, d, e, f); }
long _vproc_log_error(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_log_error", a, b, c, d, e, f); }
long _vproc_logv(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_logv", a, b, c, d, e, f); }
long _vproc_pid_is_managed(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_pid_is_managed", a, b, c, d, e, f); }
long _vproc_post_fork_ping(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_post_fork_ping", a, b, c, d, e, f); }
long _vproc_send_signal_by_label(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_send_signal_by_label", a, b, c, d, e, f); }
long _vproc_set_global_on_demand(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_set_global_on_demand", a, b, c, d, e, f); }
long _vproc_standby_begin(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_standby_begin", a, b, c, d, e, f); }
long _vproc_standby_count(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_standby_count", a, b, c, d, e, f); }
long _vproc_standby_end(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_standby_end", a, b, c, d, e, f); }
long _vproc_standby_timeout(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_standby_timeout", a, b, c, d, e, f); }
long _vproc_transaction_begin(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_transaction_begin", a, b, c, d, e, f); }
long _vproc_transaction_count(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_transaction_count", a, b, c, d, e, f); }
long _vproc_transaction_count_for_pid(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_transaction_count_for_pid", a, b, c, d, e, f); }
long _vproc_transaction_end(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_transaction_end", a, b, c, d, e, f); }
long _vproc_transaction_set_clean_callback(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_transaction_set_clean_callback", a, b, c, d, e, f); }
long _vproc_transaction_try_exit(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_transaction_try_exit", a, b, c, d, e, f); }
long _vproc_transactions_enable(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vproc_transactions_enable", a, b, c, d, e, f); }
long _vprocmgr_detach_from_console(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vprocmgr_detach_from_console", a, b, c, d, e, f); }
long _vprocmgr_getsocket(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vprocmgr_getsocket", a, b, c, d, e, f); }
long _vprocmgr_init(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vprocmgr_init", a, b, c, d, e, f); }
long _vprocmgr_log_drain(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vprocmgr_log_drain", a, b, c, d, e, f); }
long _vprocmgr_log_forward(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vprocmgr_log_forward", a, b, c, d, e, f); }
long _vprocmgr_move_subset_to_user(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vprocmgr_move_subset_to_user", a, b, c, d, e, f); }
long _vprocmgr_switch_to_session(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("_vprocmgr_switch_to_session", a, b, c, d, e, f); }
long bootstrap_check_in(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_check_in", a, b, c, d, e, f); }
long bootstrap_check_in2(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_check_in2", a, b, c, d, e, f); }
long bootstrap_check_in3(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_check_in3", a, b, c, d, e, f); }
long bootstrap_create_server(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_create_server", a, b, c, d, e, f); }
long bootstrap_create_service(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_create_service", a, b, c, d, e, f); }
long bootstrap_get_root(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_get_root", a, b, c, d, e, f); }
long bootstrap_info(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_info", a, b, c, d, e, f); }
long bootstrap_init(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_init", a, b, c, d, e, f); }
long bootstrap_look_up(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_look_up", a, b, c, d, e, f); }
long bootstrap_look_up2(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_look_up2", a, b, c, d, e, f); }
long bootstrap_look_up3(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_look_up3", a, b, c, d, e, f); }
long bootstrap_look_up_per_user(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_look_up_per_user", a, b, c, d, e, f); }
long bootstrap_lookup_children(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_lookup_children", a, b, c, d, e, f); }
long bootstrap_parent(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_parent", a, b, c, d, e, f); }
long bootstrap_register(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_register", a, b, c, d, e, f); }
long bootstrap_register2(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_register2", a, b, c, d, e, f); }
long bootstrap_status(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_status", a, b, c, d, e, f); }
long bootstrap_strerror(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_strerror", a, b, c, d, e, f); }
long bootstrap_subset(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_subset", a, b, c, d, e, f); }
long bootstrap_unprivileged(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("bootstrap_unprivileged", a, b, c, d, e, f); }
long create_and_switch_to_per_session_launchd(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("create_and_switch_to_per_session_launchd", a, b, c, d, e, f); }
long launch_data_alloc(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_alloc", a, b, c, d, e, f); }
long launch_data_array_get_count(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_array_get_count", a, b, c, d, e, f); }
long launch_data_array_get_index(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_array_get_index", a, b, c, d, e, f); }
long launch_data_array_set_index(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_array_set_index", a, b, c, d, e, f); }
long launch_data_copy(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_copy", a, b, c, d, e, f); }
long launch_data_dict_get_count(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_dict_get_count", a, b, c, d, e, f); }
long launch_data_dict_insert(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_dict_insert", a, b, c, d, e, f); }
long launch_data_dict_iterate(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_dict_iterate", a, b, c, d, e, f); }
long launch_data_dict_lookup(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_dict_lookup", a, b, c, d, e, f); }
long launch_data_dict_remove(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_dict_remove", a, b, c, d, e, f); }
long launch_data_free(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_free", a, b, c, d, e, f); }
long launch_data_get_bool(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_bool", a, b, c, d, e, f); }
long launch_data_get_errno(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_errno", a, b, c, d, e, f); }
long launch_data_get_fd(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_fd", a, b, c, d, e, f); }
long launch_data_get_integer(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_integer", a, b, c, d, e, f); }
long launch_data_get_machport(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_machport", a, b, c, d, e, f); }
long launch_data_get_opaque(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_opaque", a, b, c, d, e, f); }
long launch_data_get_opaque_size(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_opaque_size", a, b, c, d, e, f); }
long launch_data_get_string(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_string", a, b, c, d, e, f); }
long launch_data_get_type(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_get_type", a, b, c, d, e, f); }
long launch_data_new_bool(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_new_bool", a, b, c, d, e, f); }
long launch_data_new_errno(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_new_errno", a, b, c, d, e, f); }
long launch_data_new_fd(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_new_fd", a, b, c, d, e, f); }
long launch_data_new_integer(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_new_integer", a, b, c, d, e, f); }
long launch_data_new_machport(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_new_machport", a, b, c, d, e, f); }
long launch_data_new_opaque(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_new_opaque", a, b, c, d, e, f); }
long launch_data_new_string(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_new_string", a, b, c, d, e, f); }
long launch_data_pack(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_pack", a, b, c, d, e, f); }
long launch_data_set_bool(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_set_bool", a, b, c, d, e, f); }
long launch_data_set_errno(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_set_errno", a, b, c, d, e, f); }
long launch_data_set_fd(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_set_fd", a, b, c, d, e, f); }
long launch_data_set_integer(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_set_integer", a, b, c, d, e, f); }
long launch_data_set_machport(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_set_machport", a, b, c, d, e, f); }
long launch_data_set_opaque(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_set_opaque", a, b, c, d, e, f); }
long launch_data_set_string(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_set_string", a, b, c, d, e, f); }
long launch_data_unpack(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_data_unpack", a, b, c, d, e, f); }
long launch_get_fd(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_get_fd", a, b, c, d, e, f); }
long launch_msg(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_msg", a, b, c, d, e, f); }
long launch_socket_service_check_in(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_socket_service_check_in", a, b, c, d, e, f); }
long launch_wait(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launch_wait", a, b, c, d, e, f); }
long launchd_close(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launchd_close", a, b, c, d, e, f); }
long launchd_fdopen(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launchd_fdopen", a, b, c, d, e, f); }
long launchd_getfd(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launchd_getfd", a, b, c, d, e, f); }
long launchd_msg_recv(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launchd_msg_recv", a, b, c, d, e, f); }
long launchd_msg_send(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("launchd_msg_send", a, b, c, d, e, f); }
long load_launchd_jobs_at_loginwindow_prompt(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("load_launchd_jobs_at_loginwindow_prompt", a, b, c, d, e, f); }
long mpm_uncork_fork(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("mpm_uncork_fork", a, b, c, d, e, f); }
long mpm_wait(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("mpm_wait", a, b, c, d, e, f); }
long reboot2(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("reboot2", a, b, c, d, e, f); }
long vproc_release(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_release", a, b, c, d, e, f); }
long vproc_retain(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_retain", a, b, c, d, e, f); }
long vproc_standby_begin(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_standby_begin", a, b, c, d, e, f); }
long vproc_standby_end(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_standby_end", a, b, c, d, e, f); }
long vproc_swap_complex(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_swap_complex", a, b, c, d, e, f); }
long vproc_swap_integer(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_swap_integer", a, b, c, d, e, f); }
long vproc_swap_string(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_swap_string", a, b, c, d, e, f); }
long vproc_transaction_begin(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_transaction_begin", a, b, c, d, e, f); }
long vproc_transaction_end(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vproc_transaction_end", a, b, c, d, e, f); }
long vprocmgr_lookup_vproc(void *a, void *b, void *c, void *d, void *e, void *f) { return c3_fwd("vprocmgr_lookup_vproc", a, b, c, d, e, f); }
typedef void *ld_t;
ld_t launch_data_new_real(double v) { typedef ld_t (*f_t)(double); f_t fn = (f_t)dlsym(RTLD_NEXT, "launch_data_new_real"); return fn ? fn(v) : (ld_t)0; }
double launch_data_get_real(ld_t ld) { typedef double (*f_t)(ld_t); f_t fn = (f_t)dlsym(RTLD_NEXT, "launch_data_get_real"); return fn ? fn(ld) : 0.0; }
void launch_data_set_real(ld_t ld, double v) { typedef void (*f_t)(ld_t, double); f_t fn = (f_t)dlsym(RTLD_NEXT, "launch_data_set_real"); if (fn) fn(ld, v); }
