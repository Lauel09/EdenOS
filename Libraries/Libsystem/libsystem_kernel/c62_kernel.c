/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C62: libsystem_kernel parity batch 2 (CANON Phase 1).
 *
 * Sources: host SDK arm64 .tbd (1561 exports) + host probes
 * (tools/tests/C62-probe.c golden C62-probe.host.txt; zero-arg
 * fork-guarded family samples in out/C62/sample-host.txt).
 * Real implementations match host-observed rc/errno/kr for the
 * probed cases; kernel-absent families (skywalk nexus/channel/
 * packet, exclaves, mach_vm_reclaim rings, work_interval_instance,
 * mach_eventlink associate/wait, kernelrpc) are exported with
 * EDEN_UNIMPL_LOG once and the host-observed failure return.
 * INFO_NEEDED: exact ABIs of os_channel/os_packet descriptors,
 * exclaves conclave calls, work_interval_instance_*, os_*cksum
 * signatures (zero-arg samples: len0 returns init unchanged).
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "../eden_unimpl.h"

struct c62_audit_token { unsigned int val[8]; };


extern int fstatat(int, const char *, struct stat *, int);

int
__fstatat(int dirfd, const char *path, struct stat *st, int flags)
{
	return fstatat(dirfd, path, st, flags);
}

int
coalition_policy_set(int op, int a, int b)
{
	(void)op; (void)a; (void)b;
	EDEN_UNIMPL_LOG("libsystem_kernel", coalition_policy_set);
	errno = EPERM;
	return -1;
}

int
exclaves_boot(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_boot);
	return 46;
}

int
exclaves_endpoint_call(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e)
{
	(void)a; (void)b; (void)c; (void)d; (void)e;
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_endpoint_call);
	return 4;
}

int
funmount(int fd, int flags)
{
	(void)flags;
	if (fcntl(fd, F_GETFD) < 0)
		return -1;
	EDEN_UNIMPL_LOG("libsystem_kernel", funmount);
	errno = EINVAL;
	return -1;
}

int
graftdmg(const char *path, void *args, uint64_t flags)
{
	(void)path; (void)args; (void)flags;
	EDEN_UNIMPL_LOG("libsystem_kernel", graftdmg);
	errno = ENOSYS;
	return -1;
}

extern uint64_t mach_absolute_time(void);

uint64_t
kdebug_timestamp(void)
{
	return mach_absolute_time();
}

uint64_t
kdebug_timestamp_from_absolute(uint64_t t)
{
	return t;
}

extern uint64_t mach_continuous_time(void);

uint64_t
kdebug_timestamp_from_continuous(uint64_t t)
{
	/* Host probe: identity for every input (0, 1, 12345, UINT64_MAX). */
	return t;
}

extern unsigned int mach_task_self_;

int
mach_eventlink_create(unsigned int task, uint64_t option, unsigned int *pair)
{
	(void)task; (void)option;
	if (pair == NULL)
		return 0x10000003;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_eventlink_create);
	return 4;
}

int
mach_eventlink_destroy(unsigned int eventlink)
{
	(void)eventlink;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_eventlink_destroy);
	return 0x10000003;
}

int
mach_memory_entry_get_page_counts(unsigned int entry, uint64_t *resident, uint64_t *dirty, uint64_t *swapped)
{
	(void)entry; (void)resident; (void)dirty; (void)swapped;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_memory_entry_get_page_counts);
	return 0x10000003;
}

int
mach_vm_range_create(unsigned int task, uint64_t flavor, void *recipes, uint64_t count)
{
	(void)flavor; (void)recipes; (void)count;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_range_create);
	return (task == mach_task_self_) ? 46 : 0x10000003;
}

int
mach_vm_reclaim_query_state(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f)
{
	(void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_query_state);
	return 0x20004007;
}

int
mach_vm_reclaim_ring_allocate(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f)
{
	(void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_ring_allocate);
	return 0x20004001;
}

int
mach_zone_force_gc(unsigned int zone)
{
	(void)zone;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_force_gc);
	return 0x10000003;
}

extern uint64_t __memorystatus_available_memory(void);
size_t
os_proc_available_memory(void)
{
	return (size_t)__memorystatus_available_memory();
}

int
pivot_root(const char *newroot, const char *putold)
{
	struct stat st;

	if (getuid() != 0) {
		errno = EPERM;
		return -1;
	}
	if (newroot == NULL || putold == NULL) {
		errno = EFAULT;
		return -1;
	}
	if (stat(newroot, &st) < 0)
		return -1;
	if (stat(putold, &st) < 0)
		return -1;
	EDEN_UNIMPL_LOG("libsystem_kernel", pivot_root);
	errno = ENOSYS;
	return -1;
}

int
posix_spawnattr_disable_ptr_auth_a_keys_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_alt_rosetta_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_conclave_id_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_conclavememlimit_ext(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_crash_behavior_deadline_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_crash_behavior_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_crash_count_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_filedesclimit_ext(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_kqworklooplimit_ext(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_launch_type_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_platform_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_portlimits_ext(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_ptrauth_task_port_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_subsystem_root_path_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_set_use_sec_transition_shims_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
posix_spawnattr_setdataless_iopolicy_np(const void *attr, uint64_t value)
{
	(void)value;
	if (attr == NULL)
		return EINVAL;
	return 0;
}

int
proc_current_thread_schedinfo(void *info, unsigned int *size)
{
	(void)info; (void)size;
	EDEN_UNIMPL_LOG("libsystem_kernel", proc_current_thread_schedinfo);
	return ENOMEM;
}

int
proc_set_csm(uint32_t flags)
{
	if ((flags & ~7U) != 0)
		return EINVAL;
	return 0;
}

int
proc_set_no_smt(void)
{
	return 0;
}

int
proc_setthread_csm(uint32_t flags)
{
	if ((flags & ~7U) != 0)
		return EINVAL;
	return 0;
}

int
proc_setthread_no_smt(void)
{
	return 0;
}

int
proc_signal_delegate(struct c62_audit_token instigator, struct c62_audit_token target, int sig)
{
	(void)instigator; (void)target; (void)sig;
	EDEN_UNIMPL_LOG("libsystem_kernel", proc_signal_delegate);
	errno = EPERM;
	return EPERM;
}

int
proc_signal_with_audittoken(struct c62_audit_token *token, int sig)
{
	int pid;

	if (token == NULL) {
		errno = EINVAL;
		return EINVAL;
	}
	pid = (int)token->val[5];
	if (pid <= 0) {
		errno = EINVAL;
		return EINVAL;
	}
	if (sig <= 0 || sig >= NSIG) {
		errno = EINVAL;
		return EINVAL;
	}
	if (kill(pid, sig) < 0)
		return errno;
	return 0;
}

int
proc_terminate_all_rsr(int sig)
{
	(void)sig;
	EDEN_UNIMPL_LOG("libsystem_kernel", proc_terminate_all_rsr);
	return 0;
}

int
proc_terminate_delegate(struct c62_audit_token instigator, struct c62_audit_token target, int *sig)
{
	(void)instigator; (void)target; (void)sig;
	EDEN_UNIMPL_LOG("libsystem_kernel", proc_terminate_delegate);
	errno = EPERM;
	return EPERM;
}

int
proc_terminate_with_audittoken(struct c62_audit_token *token, int *sig)
{
	int pid;

	if (token == NULL) {
		errno = ESRCH;
		return ESRCH;
	}
	pid = (int)token->val[5];
	if (pid <= 0) {
		errno = ESRCH;
		return ESRCH;
	}
	if (kill(pid, SIGKILL) < 0)
		return errno;
	if (sig != NULL)
		*sig = SIGKILL;
	return 0;
}

int
stackshot_config_set_pagetable_mask(uint64_t mask)
{
	(void)mask;
	EDEN_UNIMPL_LOG("libsystem_kernel", stackshot_config_set_pagetable_mask);
	return -1;
}

int
task_create_identity_token(unsigned int task, unsigned int *token)
{
	(void)task; (void)token;
	EDEN_UNIMPL_LOG("libsystem_kernel", task_create_identity_token);
	return 0x10000003;
}

int
ungraftdmg(const char *path, uint64_t flags)
{
	(void)path; (void)flags;
	EDEN_UNIMPL_LOG("libsystem_kernel", ungraftdmg);
	errno = ENOSYS;
	return -1;
}

/* Family stubs: exported for dyld bind parity, EDEN-logged. */
int
___kernelVersionNumber(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", ___kernelVersionNumber);
	return -1;
}

int
___kernelVersionString(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", ___kernelVersionString);
	return -1;
}

int
__channel_get_info(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __channel_get_info);
	return -1;
}

int
__channel_get_opt(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __channel_get_opt);
	return -1;
}

int
__channel_open(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __channel_open);
	return -1;
}

int
__channel_set_opt(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __channel_set_opt);
	return -1;
}

int
__channel_sync(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __channel_sync);
	return -1;
}

int
__crossarch_trap(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __crossarch_trap);
	return -1;
}

int
__libkernel_init_after_boot_tasks(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __libkernel_init_after_boot_tasks);
	return -1;
}

int
__libkernel_init_late(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __libkernel_init_late);
	return -1;
}

int
__mach_eventlink_signal(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __mach_eventlink_signal);
	return -1;
}

int
__mach_eventlink_signal_wait_until(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __mach_eventlink_signal_wait_until);
	return -1;
}

int
__mach_eventlink_wait_until(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __mach_eventlink_wait_until);
	return -1;
}

int
__map_with_linking_np(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __map_with_linking_np);
	return -1;
}

int
__nexus_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __nexus_create);
	return -1;
}

int
__nexus_deregister(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __nexus_deregister);
	return -1;
}

int
__nexus_destroy(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __nexus_destroy);
	return -1;
}

int
__nexus_get_opt(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __nexus_get_opt);
	return -1;
}

int
__nexus_open(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __nexus_open);
	return -1;
}

int
__nexus_register(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __nexus_register);
	return -1;
}

int
__nexus_set_opt(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __nexus_set_opt);
	return -1;
}

int
__os_nexus_flow_add(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __os_nexus_flow_add);
	return -1;
}

int
__os_nexus_flow_del(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __os_nexus_flow_del);
	return -1;
}

int
__os_nexus_get_llink_info(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __os_nexus_get_llink_info);
	return -1;
}

int
__os_nexus_ifattach(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __os_nexus_ifattach);
	return -1;
}

int
__os_nexus_ifdetach(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __os_nexus_ifdetach);
	return -1;
}

int
__oslog_coproc(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __oslog_coproc);
	return -1;
}

int
__oslog_coproc_reg(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __oslog_coproc_reg);
	return -1;
}

extern int __proc_info(int32_t callnum, int32_t pid, uint32_t flavor,
    uint64_t arg, void *buffer, int32_t buffersize);

int
__proc_info_extended_id(int32_t callnum, int32_t pid, uint32_t flavor,
    uint64_t flags, uint64_t ext_id, uint64_t arg, void *buffer,
    int32_t buffersize)
{
	(void)flags;
	(void)ext_id;
	return __proc_info(callnum, pid, flavor, arg, buffer, buffersize);
}

int
__record_system_event(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __record_system_event);
	return -1;
}

int
__shared_region_map_and_slide_2_np(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", __shared_region_map_and_slide_2_np);
	return -1;
}

int
_exclaves_ctl_trap(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _exclaves_ctl_trap);
	return 0x10000003;
}

int
_kernelrpc_mach_port_assert_attributes(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_port_assert_attributes);
	return -1;
}

int
_kernelrpc_mach_port_get_service_port_info(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_port_get_service_port_info);
	return -1;
}

int
_kernelrpc_mach_port_is_connection_for_service(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_port_is_connection_for_service);
	return -1;
}

int
_kernelrpc_mach_ports_lookup3(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_ports_lookup3);
	return -1;
}

int
_kernelrpc_mach_ports_register3(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_ports_register3);
	return -1;
}

int
_kernelrpc_mach_task_is_self(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_task_is_self);
	return -1;
}

int
_kernelrpc_mach_vm_remap_new(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_vm_remap_new);
	return -1;
}

int
_kernelrpc_mach_vm_update_pointers_with_remote_tags(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_mach_vm_update_pointers_with_remote_tags);
	return -1;
}

int
_kernelrpc_vm_remap_new(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", _kernelrpc_vm_remap_new);
	return -1;
}

uint64_t
exc_server(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exc_server);
	return 0;
}

uint64_t
exc_server_routine(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exc_server_routine);
	return 0;
}

int
exclaves_aoe_message_loop(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_aoe_message_loop);
	return 46;
}

int
exclaves_aoe_setup(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_aoe_setup);
	return 46;
}

int
exclaves_aoe_work_loop(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_aoe_work_loop);
	return 46;
}

int
exclaves_audio_buffer_copyout(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_audio_buffer_copyout);
	return 46;
}

int
exclaves_audio_buffer_copyout_with_status(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_audio_buffer_copyout_with_status);
	return 46;
}

void *
exclaves_audio_buffer_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_audio_buffer_create);
	return NULL;
}

int
exclaves_inbound_buffer_copyin(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_inbound_buffer_copyin);
	return 46;
}

void *
exclaves_inbound_buffer_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_inbound_buffer_create);
	return NULL;
}

int
exclaves_indicator_min_on_time(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_indicator_min_on_time);
	return 46;
}

int
exclaves_launch_conclave(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_launch_conclave);
	return 46;
}

int
exclaves_lookup_service(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_lookup_service);
	return 46;
}

int
exclaves_named_buffer_copyin(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_named_buffer_copyin);
	return 46;
}

int
exclaves_named_buffer_copyout(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_named_buffer_copyout);
	return 46;
}

void *
exclaves_named_buffer_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_named_buffer_create);
	return NULL;
}

void *
exclaves_notification_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_notification_create);
	return NULL;
}

int
exclaves_outbound_buffer_copyout(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_outbound_buffer_copyout);
	return 46;
}

void *
exclaves_outbound_buffer_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_outbound_buffer_create);
	return NULL;
}

void *
exclaves_sensor_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_sensor_create);
	return NULL;
}

int
exclaves_sensor_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_sensor_start);
	return 46;
}

int
exclaves_sensor_status(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_sensor_status);
	return 46;
}

int
exclaves_sensor_stop(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", exclaves_sensor_stop);
	return 46;
}

int
fstatfs_ext(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", fstatfs_ext);
	return -1;
}

int
host_get_io_main(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", host_get_io_main);
	return 0x10000003;
}

uint64_t
internal_catch_exc_subsystem(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", internal_catch_exc_subsystem);
	return 0;
}

int
mach_eventlink_associate(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_eventlink_associate);
	return 0x10000003;
}

int
mach_eventlink_disassociate(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_eventlink_disassociate);
	return 0x10000003;
}

int
mach_eventlink_signal(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_eventlink_signal);
	return 0x10000003;
}

int
mach_eventlink_signal_wait_until(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_eventlink_signal_wait_until);
	return 0x10000003;
}

int
mach_eventlink_wait_until(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_eventlink_wait_until);
	return 0x10000003;
}

uint64_t
mach_msg2_internal(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_msg2_internal);
	return 0;
}

uint64_t
mach_msg2_trap(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_msg2_trap);
	return 0;
}

/* Apple: xnu osfmk/mach/message.h (PRIVATE) inline definitions. */
unsigned int
mach_msg_priority_encode(uint8_t override_qos, uint8_t qos, int relpri)
{
	unsigned int pri = 0;

	if (qos > 0 && qos <= 6) {
		pri |= (unsigned int)qos << 16;
		pri |= (unsigned int)(uint8_t)(relpri - 1) << 8;
	}
	if (override_qos > 0 && override_qos <= 6) {
		pri |= (unsigned int)override_qos << 20;
	}
	return pri;
}

int
mach_msg_priority_is_pthread_priority(unsigned int pri)
{
	return (pri & 0xff) == 0xff;
}

uint8_t
mach_msg_priority_overide_qos(unsigned int pri)
{
	pri = (pri >> 20) & 0xf;
	return (uint8_t)(pri <= 6 ? pri : 0);
}

uint8_t
mach_msg_priority_qos(unsigned int pri)
{
	pri = (pri >> 16) & 0xf;
	return (uint8_t)(pri <= 6 ? pri : 0);
}

int
mach_msg_priority_relpri(unsigned int pri)
{
	if (mach_msg_priority_qos(pri) != 0) {
		return (int)(int8_t)(pri >> 8) + 1;
	}
	return 0;
}

int
mach_notify_dead_name(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_notify_dead_name);
	return 0x10000003;
}

int
mach_notify_no_senders(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_notify_no_senders);
	return 0x10000003;
}

int
mach_notify_port_deleted(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_notify_port_deleted);
	return 0x10000003;
}

int
mach_notify_port_destroyed(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_notify_port_destroyed);
	return 0x10000003;
}

int
mach_notify_send_once(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_notify_send_once);
	return 0x10000003;
}

int
mach_port_assert_attributes(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_port_assert_attributes);
	return 0x10000003;
}

int
mach_port_get_service_port_info(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_port_get_service_port_info);
	return 0x10000003;
}

int
mach_port_is_connection_for_service(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_port_is_connection_for_service);
	return 0x10000003;
}

int
mach_thread_special_port_description(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_thread_special_port_description);
	return 0x10000003;
}

int
mach_thread_special_port_for_id(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_thread_special_port_for_id);
	return 0x10000003;
}

int
mach_vm_deferred_reclamation_buffer_allocate(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_deferred_reclamation_buffer_allocate);
	return 0x10000003;
}

int
mach_vm_deferred_reclamation_buffer_flush(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_deferred_reclamation_buffer_flush);
	return 0x10000003;
}

int
mach_vm_deferred_reclamation_buffer_query(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_deferred_reclamation_buffer_query);
	return 0x10000003;
}

int
mach_vm_deferred_reclamation_buffer_resize(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_deferred_reclamation_buffer_resize);
	return 0x10000003;
}

int
mach_vm_reclaim_copied_ring_free(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_copied_ring_free);
	return 0x10000003;
}

int
mach_vm_reclaim_copied_ring_query(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_copied_ring_query);
	return 0x10000003;
}

int
mach_vm_reclaim_get_rings_for_task(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_get_rings_for_task);
	return 0x10000003;
}

int
mach_vm_reclaim_is_reusable(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_is_reusable);
	return 0x10000003;
}

int
mach_vm_reclaim_ring_capacity(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_ring_capacity);
	return 0x10000003;
}

int
mach_vm_reclaim_ring_copy(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_ring_copy);
	return 0x10000003;
}

int
mach_vm_reclaim_ring_flush(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_ring_flush);
	return 0x10000003;
}

int
mach_vm_reclaim_ring_resize(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_ring_resize);
	return 0x10000003;
}

int
mach_vm_reclaim_round_capacity(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_round_capacity);
	return 0x10000003;
}

int
mach_vm_reclaim_try_cancel(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_try_cancel);
	return 0x10000003;
}

int
mach_vm_reclaim_try_enter(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_try_enter);
	return 0x10000003;
}

int
mach_vm_reclaim_update_kernel_accounting(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_reclaim_update_kernel_accounting);
	return 0x10000003;
}

int
mach_vm_tag_describe(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_tag_describe);
	return 0x10000003;
}

int
mach_vm_update_pointers_with_remote_tags(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_vm_update_pointers_with_remote_tags);
	return 0x10000003;
}

int
mach_zone_get_btlog_records(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_get_btlog_records);
	return 0x10000003;
}

int
mach_zone_get_zlog_zones(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_get_zlog_zones);
	return 0x10000003;
}

int
mach_zone_info_for_largest_zone(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_info_for_largest_zone);
	return 0x10000003;
}

int
objc_bp_assist_cfg_np(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", objc_bp_assist_cfg_np);
	return -1;
}

void *
os_buflet_get_data_address(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_get_data_address);
	return NULL;
}

void *
os_buflet_get_data_length(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_get_data_length);
	return NULL;
}

void *
os_buflet_get_data_limit(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_get_data_limit);
	return NULL;
}

void *
os_buflet_get_data_offset(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_get_data_offset);
	return NULL;
}

void *
os_buflet_get_object_address(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_get_object_address);
	return NULL;
}

void *
os_buflet_get_object_limit(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_get_object_limit);
	return NULL;
}

void *
os_buflet_set_data_length(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_set_data_length);
	return NULL;
}

void *
os_buflet_set_data_offset(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_buflet_set_data_offset);
	return NULL;
}

void *
os_channel_advance_slot(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_advance_slot);
	return NULL;
}

void *
os_channel_attr_clone(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_attr_clone);
	return NULL;
}

void *
os_channel_attr_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_attr_create);
	return NULL;
}

void *
os_channel_attr_destroy(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_attr_destroy);
	return NULL;
}

void *
os_channel_attr_get(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_attr_get);
	return NULL;
}

void *
os_channel_attr_get_key(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_attr_get_key);
	return NULL;
}

void *
os_channel_attr_set(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_attr_set);
	return NULL;
}

void *
os_channel_attr_set_key(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_attr_set_key);
	return NULL;
}

void *
os_channel_available_slot_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_available_slot_count);
	return NULL;
}

void *
os_channel_buflet_alloc(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_buflet_alloc);
	return NULL;
}

void *
os_channel_buflet_free(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_buflet_free);
	return NULL;
}

void *
os_channel_configure_interface_advisory(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_configure_interface_advisory);
	return NULL;
}

void *
os_channel_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_create);
	return NULL;
}

void *
os_channel_create_extended(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_create_extended);
	return NULL;
}

void *
os_channel_destroy(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_destroy);
	return NULL;
}

void *
os_channel_event_free(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_event_free);
	return NULL;
}

void *
os_channel_event_get_event_data(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_event_get_event_data);
	return NULL;
}

void *
os_channel_event_get_next_event(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_event_get_next_event);
	return NULL;
}

void *
os_channel_flow_admissible(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_flow_admissible);
	return NULL;
}

void *
os_channel_flow_adv_get_ce_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_flow_adv_get_ce_count);
	return NULL;
}

void *
os_channel_flow_adv_get_feedback(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_flow_adv_get_feedback);
	return NULL;
}

void *
os_channel_get_advisory_region(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_get_advisory_region);
	return NULL;
}

void *
os_channel_get_fd(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_get_fd);
	return NULL;
}

void *
os_channel_get_interface_advisory(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_get_interface_advisory);
	return NULL;
}

void *
os_channel_get_next_event_handle(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_get_next_event_handle);
	return NULL;
}

void *
os_channel_get_next_slot(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_get_next_slot);
	return NULL;
}

void *
os_channel_get_stats_region(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_get_stats_region);
	return NULL;
}

void *
os_channel_get_upp_buffer_stats(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_get_upp_buffer_stats);
	return NULL;
}

void *
os_channel_is_defunct(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_is_defunct);
	return NULL;
}

void *
os_channel_large_packet_alloc(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_large_packet_alloc);
	return NULL;
}

void *
os_channel_packet_alloc(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_packet_alloc);
	return NULL;
}

void *
os_channel_packet_free(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_packet_free);
	return NULL;
}

void *
os_channel_packet_pool_purge(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_packet_pool_purge);
	return NULL;
}

void *
os_channel_pending(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_pending);
	return NULL;
}

void *
os_channel_read_attr(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_read_attr);
	return NULL;
}

void *
os_channel_read_nexus_extension_info(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_read_nexus_extension_info);
	return NULL;
}

void *
os_channel_ring_id(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_ring_id);
	return NULL;
}

void *
os_channel_ring_notify_time(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_ring_notify_time);
	return NULL;
}

void *
os_channel_ring_sync_time(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_ring_sync_time);
	return NULL;
}

void *
os_channel_rx_ring(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_rx_ring);
	return NULL;
}

void *
os_channel_set_slot_properties(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_set_slot_properties);
	return NULL;
}

void *
os_channel_slot_attach_packet(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_slot_attach_packet);
	return NULL;
}

void *
os_channel_slot_detach_packet(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_slot_detach_packet);
	return NULL;
}

void *
os_channel_slot_get_packet(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_slot_get_packet);
	return NULL;
}

void *
os_channel_sync(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_sync);
	return NULL;
}

void *
os_channel_tx_ring(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_tx_ring);
	return NULL;
}

void *
os_channel_write_attr(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_channel_write_attr);
	return NULL;
}

uint64_t
os_copy_and_inet_checksum(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_copy_and_inet_checksum);
	return 0;
}

uint64_t
os_cpu_copy_in_cksum(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_cpu_copy_in_cksum);
	return 0;
}

uint64_t
os_cpu_in_cksum(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_cpu_in_cksum);
	return 0;
}

uint64_t
os_cpu_in_cksum_mbuf(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_cpu_in_cksum_mbuf);
	return 0;
}

uint64_t
os_inet_checksum(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_inet_checksum);
	return 0;
}

int
os_log_coprocessor_as_kernel(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_log_coprocessor_as_kernel);
	return -1;
}

int
os_log_coprocessor_register_as_kernel(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_log_coprocessor_register_as_kernel);
	return -1;
}

void *
os_nexus_attr_clone(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_attr_clone);
	return NULL;
}

void *
os_nexus_attr_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_attr_create);
	return NULL;
}

void *
os_nexus_attr_destroy(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_attr_destroy);
	return NULL;
}

void *
os_nexus_attr_get(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_attr_get);
	return NULL;
}

void *
os_nexus_attr_set(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_attr_set);
	return NULL;
}

void *
os_nexus_controller_add_traffic_rule(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_add_traffic_rule);
	return NULL;
}

void *
os_nexus_controller_alloc_provider_instance(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_alloc_provider_instance);
	return NULL;
}

void *
os_nexus_controller_bind_provider_instance(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_bind_provider_instance);
	return NULL;
}

void *
os_nexus_controller_create(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_create);
	return NULL;
}

void *
os_nexus_controller_deregister_provider(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_deregister_provider);
	return NULL;
}

void *
os_nexus_controller_destroy(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_destroy);
	return NULL;
}

void *
os_nexus_controller_free_provider_instance(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_free_provider_instance);
	return NULL;
}

void *
os_nexus_controller_get_fd(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_get_fd);
	return NULL;
}

void *
os_nexus_controller_iterate_traffic_rules(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_iterate_traffic_rules);
	return NULL;
}

void *
os_nexus_controller_read_provider_attr(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_read_provider_attr);
	return NULL;
}

void *
os_nexus_controller_register_provider(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_register_provider);
	return NULL;
}

void *
os_nexus_controller_remove_traffic_rule(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_remove_traffic_rule);
	return NULL;
}

void *
os_nexus_controller_unbind_provider_instance(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_controller_unbind_provider_instance);
	return NULL;
}

void *
os_nexus_flow_set_connection_idle(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_flow_set_connection_idle);
	return NULL;
}

void *
os_nexus_flow_set_wake_from_sleep(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_nexus_flow_set_wake_from_sleep);
	return NULL;
}

void *
os_packet_add_buflet(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_add_buflet);
	return NULL;
}

void *
os_packet_add_inet_csum_flags(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_add_inet_csum_flags);
	return NULL;
}

void *
os_packet_clear_flow_uuid(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_clear_flow_uuid);
	return NULL;
}

void *
os_packet_decrement_use_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_decrement_use_count);
	return NULL;
}

void *
os_packet_finalize(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_finalize);
	return NULL;
}

void *
os_packet_get_aggregation_type(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_aggregation_type);
	return NULL;
}

void *
os_packet_get_buflet_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_buflet_count);
	return NULL;
}

void *
os_packet_get_compression_generation_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_compression_generation_count);
	return NULL;
}

void *
os_packet_get_data_length(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_data_length);
	return NULL;
}

void *
os_packet_get_expire_time(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_expire_time);
	return NULL;
}

void *
os_packet_get_expiry_action(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_expiry_action);
	return NULL;
}

void *
os_packet_get_flow_uuid(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_flow_uuid);
	return NULL;
}

void *
os_packet_get_group_end(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_group_end);
	return NULL;
}

void *
os_packet_get_group_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_group_start);
	return NULL;
}

void *
os_packet_get_headroom(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_headroom);
	return NULL;
}

void *
os_packet_get_inet_checksum(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_inet_checksum);
	return NULL;
}

void *
os_packet_get_keep_alive(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_keep_alive);
	return NULL;
}

void *
os_packet_get_link_broadcast(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_link_broadcast);
	return NULL;
}

void *
os_packet_get_link_ethfcs(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_link_ethfcs);
	return NULL;
}

void *
os_packet_get_link_header_length(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_link_header_length);
	return NULL;
}

void *
os_packet_get_link_multicast(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_link_multicast);
	return NULL;
}

void *
os_packet_get_next_buflet(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_next_buflet);
	return NULL;
}

void *
os_packet_get_packetid(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_packetid);
	return NULL;
}

void *
os_packet_get_segment_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_segment_count);
	return NULL;
}

void *
os_packet_get_service_class(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_service_class);
	return NULL;
}

void *
os_packet_get_token(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_token);
	return NULL;
}

void *
os_packet_get_trace_id(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_trace_id);
	return NULL;
}

void *
os_packet_get_traffic_class(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_traffic_class);
	return NULL;
}

void *
os_packet_get_transport_retransmit(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_transport_retransmit);
	return NULL;
}

void *
os_packet_get_transport_traffic_background(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_transport_traffic_background);
	return NULL;
}

void *
os_packet_get_transport_traffic_realtime(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_transport_traffic_realtime);
	return NULL;
}

void *
os_packet_get_truncated(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_truncated);
	return NULL;
}

void *
os_packet_get_vlan_id(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_vlan_id);
	return NULL;
}

void *
os_packet_get_vlan_priority(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_vlan_priority);
	return NULL;
}

void *
os_packet_get_vlan_tag(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_vlan_tag);
	return NULL;
}

void *
os_packet_get_wake_flag(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_get_wake_flag);
	return NULL;
}

void *
os_packet_increment_use_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_increment_use_count);
	return NULL;
}

void *
os_packet_set_app_metadata(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_app_metadata);
	return NULL;
}

void *
os_packet_set_compression_generation_count(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_compression_generation_count);
	return NULL;
}

void *
os_packet_set_expire_time(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_expire_time);
	return NULL;
}

void *
os_packet_set_expiry_action(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_expiry_action);
	return NULL;
}

void *
os_packet_set_flow_uuid(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_flow_uuid);
	return NULL;
}

void *
os_packet_set_group_end(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_group_end);
	return NULL;
}

void *
os_packet_set_group_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_group_start);
	return NULL;
}

void *
os_packet_set_headroom(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_headroom);
	return NULL;
}

void *
os_packet_set_inet_checksum(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_inet_checksum);
	return NULL;
}

void *
os_packet_set_keep_alive(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_keep_alive);
	return NULL;
}

void *
os_packet_set_l4s_flag(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_l4s_flag);
	return NULL;
}

void *
os_packet_set_link_broadcast(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_link_broadcast);
	return NULL;
}

void *
os_packet_set_link_ethfcs(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_link_ethfcs);
	return NULL;
}

void *
os_packet_set_link_header_length(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_link_header_length);
	return NULL;
}

void *
os_packet_set_link_multicast(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_link_multicast);
	return NULL;
}

void *
os_packet_set_packetid(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_packetid);
	return NULL;
}

void *
os_packet_set_protocol_segment_size(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_protocol_segment_size);
	return NULL;
}

void *
os_packet_set_service_class(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_service_class);
	return NULL;
}

void *
os_packet_set_token(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_token);
	return NULL;
}

void *
os_packet_set_trace_id(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_trace_id);
	return NULL;
}

void *
os_packet_set_traffic_class(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_traffic_class);
	return NULL;
}

void *
os_packet_set_transport_last_packet(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_transport_last_packet);
	return NULL;
}

void *
os_packet_set_transport_retransmit(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_transport_retransmit);
	return NULL;
}

void *
os_packet_set_transport_traffic_background(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_transport_traffic_background);
	return NULL;
}

void *
os_packet_set_transport_traffic_realtime(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_transport_traffic_realtime);
	return NULL;
}

void *
os_packet_set_tso_flags(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_tso_flags);
	return NULL;
}

void *
os_packet_set_tx_timestamp(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_tx_timestamp);
	return NULL;
}

void *
os_packet_set_vlan_tag(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_vlan_tag);
	return NULL;
}

void *
os_packet_set_wake_flag(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_set_wake_flag);
	return NULL;
}

void *
os_packet_trace_event(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", os_packet_trace_event);
	return NULL;
}

void
panic_with_data(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", panic_with_data);
}

int
record_system_event_as_kernel(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", record_system_event_as_kernel);
	return -1;
}

int
register_uexc_handler(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", register_uexc_handler);
	return -1;
}

int
statfs_ext(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", statfs_ext);
	return -1;
}

uint64_t
system_version_compat_mode(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", system_version_compat_mode);
	return 0;
}

int
task_dyld_process_info_notify_deregister(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_dyld_process_info_notify_deregister);
	return 0x10000003;
}

int
task_dyld_process_info_notify_get(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_dyld_process_info_notify_get);
	return 0x10000003;
}

int
task_dyld_process_info_notify_register(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_dyld_process_info_notify_register);
	return 0x10000003;
}

int
task_identity_token_get_task_port(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_identity_token_get_task_port);
	return 0x10000003;
}

int
task_map_kcdata_object_64(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_map_kcdata_object_64);
	return 0x10000003;
}

int
task_register_hardened_exception_handler(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_register_hardened_exception_handler);
	return 0x10000003;
}

int
task_set_corpse_forking_behavior(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_set_corpse_forking_behavior);
	return 0x10000003;
}

int
task_test_async_upcall_propagation(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_test_async_upcall_propagation);
	return 0x10000003;
}

int
task_test_sync_upcall(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", task_test_sync_upcall);
	return 0x10000003;
}

int
thread_adopt_exception_handler(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", thread_adopt_exception_handler);
	return 0x10000003;
}

int
thread_convert_thread_state(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", thread_convert_thread_state);
	return 0x10000003;
}

int
tracker_action(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", tracker_action);
	return -1;
}

int
vm_remap_new(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", vm_remap_new);
	return 0x10000003;
}

int
work_interval_get_flags_from_port(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_get_flags_from_port);
	return 0x10000003;
}

int
work_interval_instance_alloc(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_alloc);
	return 0x10000003;
}

int
work_interval_instance_clear(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_clear);
	return 0x10000003;
}

int
work_interval_instance_finish(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_finish);
	return 0x10000003;
}

int
work_interval_instance_free(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_free);
	return 0x10000003;
}

int
work_interval_instance_get_complexity(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_complexity);
	return 0x10000003;
}

int
work_interval_instance_get_deadline(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_deadline);
	return 0x10000003;
}

int
work_interval_instance_get_finish(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_finish);
	return 0x10000003;
}

int
work_interval_instance_get_id(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_id);
	return 0x10000003;
}

int
work_interval_instance_get_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_start);
	return 0x10000003;
}

int
work_interval_instance_get_telemetry_data(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_telemetry_data);
	return 0x10000003;
}

int
work_interval_instance_set_complexity(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_complexity);
	return 0x10000003;
}

int
work_interval_instance_set_deadline(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_deadline);
	return 0x10000003;
}

int
work_interval_instance_set_finish(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_finish);
	return 0x10000003;
}

int
work_interval_instance_set_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_start);
	return 0x10000003;
}

int
work_interval_instance_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_start);
	return 0x10000003;
}

int
work_interval_instance_update(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_update);
	return 0x10000003;
}

