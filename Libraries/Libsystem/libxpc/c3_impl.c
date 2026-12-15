/* C3: libxpc export-gap closure. Sources: SDK libxpc.tbd (26.2, current
 * 3089.60.7), SDK xpc/*.h public headers, host probes out/C3/hostprobe*.out
 * (values/semantics noted per function). */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach/mach.h>
#include <pthread.h>
extern void *_Block_copy(const void *);
extern void _Block_release(const void *);
#include <pthread.h>
#include "xpc/xpc.h"
#include "xpc_internal.h"
char *strdup(const char *);
extern xpc_object_t xpc_pointer_create(void *, unsigned long);
extern void *xpc_pointer_get_value(xpc_object_t);
extern struct xpc_object c3_peererr_obj __asm__("__xpc_error_peer_code_signing_requirement");

/* ---- data: activity criteria keys (host probe values) ---- */
const char * const c3_data_XPC_ACTIVITY_ALLOW_BATTERY __asm__("_XPC_ACTIVITY_ALLOW_BATTERY") = "AllowBattery";
const char * const c3_data_XPC_ACTIVITY_APP_REFRESH __asm__("_XPC_ACTIVITY_APP_REFRESH") = "AppRefresh";
const char * const c3_data_XPC_ACTIVITY_COMMUNICATES_WITH_PAIRED_DEVICE __asm__("_XPC_ACTIVITY_COMMUNICATES_WITH_PAIRED_DEVICE") = "CommunicatesWithPairedDevice";
const char * const c3_data_XPC_ACTIVITY_CPU_INTENSIVE __asm__("_XPC_ACTIVITY_CPU_INTENSIVE") = "CPUIntensive";
const char * const c3_data_XPC_ACTIVITY_DELAY __asm__("_XPC_ACTIVITY_DELAY") = "Delay";
const char * const c3_data_XPC_ACTIVITY_DESIRED_MOTION_STATE __asm__("_XPC_ACTIVITY_DESIRED_MOTION_STATE") = "MotionState";
const char * const c3_data_XPC_ACTIVITY_DISK_INTENSIVE __asm__("_XPC_ACTIVITY_DISK_INTENSIVE") = "DiskIntensive";
const char * const c3_data_XPC_ACTIVITY_DO_IT_LATER __asm__("_XPC_ACTIVITY_DO_IT_LATER") = "DoItLater";
const char * const c3_data_XPC_ACTIVITY_DUET_ACTIVITY_SCHEDULER_DATA __asm__("_XPC_ACTIVITY_DUET_ACTIVITY_SCHEDULER_DATA") = "DASData";
const char * const c3_data_XPC_ACTIVITY_DUET_ATTRIBUTE_COST __asm__("_XPC_ACTIVITY_DUET_ATTRIBUTE_COST") = "DuetAttributeCost";
const char * const c3_data_XPC_ACTIVITY_DUET_ATTRIBUTE_NAME __asm__("_XPC_ACTIVITY_DUET_ATTRIBUTE_NAME") = "DuetAttributeName";
const char * const c3_data_XPC_ACTIVITY_DUET_ATTRIBUTE_VALUE __asm__("_XPC_ACTIVITY_DUET_ATTRIBUTE_VALUE") = "DuetAttributeValue";
const char * const c3_data_XPC_ACTIVITY_DUET_RELATED_APPLICATIONS __asm__("_XPC_ACTIVITY_DUET_RELATED_APPLICATIONS") = "DuetRelatedApplications";
const char * const c3_data_XPC_ACTIVITY_EXCLUSIVE __asm__("_XPC_ACTIVITY_EXCLUSIVE") = "Exclusive";
const char * const c3_data_XPC_ACTIVITY_EXPECTED_DURATION __asm__("_XPC_ACTIVITY_EXPECTED_DURATION") = "ExpectedDuration";
const char * const c3_data_XPC_ACTIVITY_GRACE_PERIOD __asm__("_XPC_ACTIVITY_GRACE_PERIOD") = "GracePeriod";
const char * const c3_data_XPC_ACTIVITY_GROUP_CONCURRENCY_LIMIT __asm__("_XPC_ACTIVITY_GROUP_CONCURRENCY_LIMIT") = "ActivityGroupConcurrencyLimit";
const char * const c3_data_XPC_ACTIVITY_GROUP_NAME __asm__("_XPC_ACTIVITY_GROUP_NAME") = "ActivityGroupName";
const char * const c3_data_XPC_ACTIVITY_INTERVAL __asm__("_XPC_ACTIVITY_INTERVAL") = "Interval";
const char * const c3_data_XPC_ACTIVITY_INVOLVED_PROCESSES __asm__("_XPC_ACTIVITY_INVOLVED_PROCESSES") = "InvolvedProcesses";
const char * const c3_data_XPC_ACTIVITY_MAY_REBOOT_DEVICE __asm__("_XPC_ACTIVITY_MAY_REBOOT_DEVICE") = "MayRebootDevice";
const char * const c3_data_XPC_ACTIVITY_MEMORY_INTENSIVE __asm__("_XPC_ACTIVITY_MEMORY_INTENSIVE") = "MemoryIntensive";
const char * const c3_data_XPC_ACTIVITY_MOTION_STATE_AUTOMOTIVE __asm__("_XPC_ACTIVITY_MOTION_STATE_AUTOMOTIVE") = "Automotive";
const char * const c3_data_XPC_ACTIVITY_MOTION_STATE_AUTOMOTIVE_MOVING __asm__("_XPC_ACTIVITY_MOTION_STATE_AUTOMOTIVE_MOVING") = "AutomotiveMoving";
const char * const c3_data_XPC_ACTIVITY_MOTION_STATE_AUTOMOTIVE_STATIONARY __asm__("_XPC_ACTIVITY_MOTION_STATE_AUTOMOTIVE_STATIONARY") = "AutomotiveStationary";
const char * const c3_data_XPC_ACTIVITY_MOTION_STATE_CYCLING __asm__("_XPC_ACTIVITY_MOTION_STATE_CYCLING") = "Cycling";
const char * const c3_data_XPC_ACTIVITY_MOTION_STATE_RUNNING __asm__("_XPC_ACTIVITY_MOTION_STATE_RUNNING") = "Running";
const char * const c3_data_XPC_ACTIVITY_MOTION_STATE_STATIONARY __asm__("_XPC_ACTIVITY_MOTION_STATE_STATIONARY") = "Stationary";
const char * const c3_data_XPC_ACTIVITY_MOTION_STATE_WALKING __asm__("_XPC_ACTIVITY_MOTION_STATE_WALKING") = "Walking";
const char * const c3_data_XPC_ACTIVITY_NETWORK_DOWNLOAD_SIZE __asm__("_XPC_ACTIVITY_NETWORK_DOWNLOAD_SIZE") = "NetworkDownloadSize";
const char * const c3_data_XPC_ACTIVITY_NETWORK_TRANSFER_BIDIRECTIONAL __asm__("_XPC_ACTIVITY_NETWORK_TRANSFER_BIDIRECTIONAL") = "Bidirectional";
const char * const c3_data_XPC_ACTIVITY_NETWORK_TRANSFER_DIRECTION __asm__("_XPC_ACTIVITY_NETWORK_TRANSFER_DIRECTION") = "NetworkTransferDirection";
const char * const c3_data_XPC_ACTIVITY_NETWORK_TRANSFER_DIRECTION_DOWNLOAD __asm__("_XPC_ACTIVITY_NETWORK_TRANSFER_DIRECTION_DOWNLOAD") = "Download";
const char * const c3_data_XPC_ACTIVITY_NETWORK_TRANSFER_DIRECTION_UPLOAD __asm__("_XPC_ACTIVITY_NETWORK_TRANSFER_DIRECTION_UPLOAD") = "Upload";
const char * const c3_data_XPC_ACTIVITY_NETWORK_TRANSFER_ENDPOINT __asm__("_XPC_ACTIVITY_NETWORK_TRANSFER_ENDPOINT") = "NetworkEndpoint";
const char * const c3_data_XPC_ACTIVITY_NETWORK_TRANSFER_PARAMETERS __asm__("_XPC_ACTIVITY_NETWORK_TRANSFER_PARAMETERS") = "NetworkParameters";
const char * const c3_data_XPC_ACTIVITY_NETWORK_TRANSFER_SIZE __asm__("_XPC_ACTIVITY_NETWORK_TRANSFER_SIZE") = "NetworkTransferSize";
const char * const c3_data_XPC_ACTIVITY_NETWORK_UPLOAD_SIZE __asm__("_XPC_ACTIVITY_NETWORK_UPLOAD_SIZE") = "NetworkUploadSize";
const char * const c3_data_XPC_ACTIVITY_POST_INSTALL __asm__("_XPC_ACTIVITY_POST_INSTALL") = "PostInstall";
const char * const c3_data_XPC_ACTIVITY_POWER_NAP __asm__("_XPC_ACTIVITY_POWER_NAP") = "PowerNap";
const char * const c3_data_XPC_ACTIVITY_PREVENT_DEVICE_SLEEP __asm__("_XPC_ACTIVITY_PREVENT_DEVICE_SLEEP") = "PreventsDeviceSleep";
const char * const c3_data_XPC_ACTIVITY_PRIORITY __asm__("_XPC_ACTIVITY_PRIORITY") = "Priority";
const char * const c3_data_XPC_ACTIVITY_PRIORITY_MAINTENANCE __asm__("_XPC_ACTIVITY_PRIORITY_MAINTENANCE") = "Maintenance";
const char * const c3_data_XPC_ACTIVITY_PRIORITY_UTILITY __asm__("_XPC_ACTIVITY_PRIORITY_UTILITY") = "Utility";
const char * const c3_data_XPC_ACTIVITY_RANDOM_INITIAL_DELAY __asm__("_XPC_ACTIVITY_RANDOM_INITIAL_DELAY") = "RandomInitialDelay";
const char * const c3_data_XPC_ACTIVITY_REPEATING __asm__("_XPC_ACTIVITY_REPEATING") = "Repeating";
const char * const c3_data_XPC_ACTIVITY_REPLY_ENDPOINT __asm__("_XPC_ACTIVITY_REPLY_ENDPOINT") = "_ReplyEndpoint";
const char * const c3_data_XPC_ACTIVITY_REQUIRES_BUDDY_COMPLETE __asm__("_XPC_ACTIVITY_REQUIRES_BUDDY_COMPLETE") = "RequiresBuddyComplete";
const char * const c3_data_XPC_ACTIVITY_REQUIRES_CLASS_A __asm__("_XPC_ACTIVITY_REQUIRES_CLASS_A") = "RequiresClassA";
const char * const c3_data_XPC_ACTIVITY_REQUIRES_CLASS_B __asm__("_XPC_ACTIVITY_REQUIRES_CLASS_B") = "RequiresClassB";
const char * const c3_data_XPC_ACTIVITY_REQUIRES_CLASS_C __asm__("_XPC_ACTIVITY_REQUIRES_CLASS_C") = "RequiresClassC";
const char * const c3_data_XPC_ACTIVITY_REQUIRE_BATTERY_LEVEL __asm__("_XPC_ACTIVITY_REQUIRE_BATTERY_LEVEL") = "RequireBatteryLevel";
const char * const c3_data_XPC_ACTIVITY_REQUIRE_HDD_SPINNING __asm__("_XPC_ACTIVITY_REQUIRE_HDD_SPINNING") = "RequireHDDSpinning";
const char * const c3_data_XPC_ACTIVITY_REQUIRE_INEXPENSIVE_NETWORK_CONNECTIVITY __asm__("_XPC_ACTIVITY_REQUIRE_INEXPENSIVE_NETWORK_CONNECTIVITY") = "RequireInexpensiveNetworkConnectivity";
const char * const c3_data_XPC_ACTIVITY_REQUIRE_NETWORK_CONNECTIVITY __asm__("_XPC_ACTIVITY_REQUIRE_NETWORK_CONNECTIVITY") = "RequireNetworkConnectivity";
const char * const c3_data_XPC_ACTIVITY_REQUIRE_SCREEN_SLEEP __asm__("_XPC_ACTIVITY_REQUIRE_SCREEN_SLEEP") = "RequireScreenSleep";
const char * const c3_data_XPC_ACTIVITY_REQUIRE_SIGNIFICANT_USER_INACTIVITY __asm__("_XPC_ACTIVITY_REQUIRE_SIGNIFICANT_USER_INACTIVITY") = "RequireSignificantUserInactivity";
const char * const c3_data_XPC_ACTIVITY_RUN_WHEN_APP_FOREGROUNDED __asm__("_XPC_ACTIVITY_RUN_WHEN_APP_FOREGROUNDED") = "RunOnAppForeground";
const char * const c3_data_XPC_ACTIVITY_SEQUENCE_NUMBER __asm__("_XPC_ACTIVITY_SEQUENCE_NUMBER") = "_SequenceNumber";
const char * const c3_data_XPC_ACTIVITY_SHOULD_WAKE_DEVICE __asm__("_XPC_ACTIVITY_SHOULD_WAKE_DEVICE") = "ShouldWakeDevice";
const char * const c3_data_XPC_ACTIVITY_USER_REQUESTED_BACKUP_TASK __asm__("_XPC_ACTIVITY_USER_REQUESTED_BACKUP_TASK") = "UserRequestedBackupTask";
const char * const c3_data_XPC_ACTIVITY_USES_DATA_BUDGETING __asm__("_XPC_ACTIVITY_USES_DATA_BUDGETING") = "DataBudgeting";
const char * const c3_data_XPC_ACTIVITY_USES_DUET_POWER_BUDGETING __asm__("_XPC_ACTIVITY_USES_DUET_POWER_BUDGETING") = "DuetPowerBudgeting";

const int64_t c3_data_XPC_ACTIVITY_INTERVAL_1_MIN __asm__("_XPC_ACTIVITY_INTERVAL_1_MIN") = 60;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_5_MIN __asm__("_XPC_ACTIVITY_INTERVAL_5_MIN") = 300;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_15_MIN __asm__("_XPC_ACTIVITY_INTERVAL_15_MIN") = 900;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_30_MIN __asm__("_XPC_ACTIVITY_INTERVAL_30_MIN") = 1800;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_1_HOUR __asm__("_XPC_ACTIVITY_INTERVAL_1_HOUR") = 3600;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_4_HOURS __asm__("_XPC_ACTIVITY_INTERVAL_4_HOURS") = 14400;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_8_HOURS __asm__("_XPC_ACTIVITY_INTERVAL_8_HOURS") = 28800;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_1_DAY __asm__("_XPC_ACTIVITY_INTERVAL_1_DAY") = 86400;
const int64_t c3_data_XPC_ACTIVITY_INTERVAL_7_DAYS __asm__("_XPC_ACTIVITY_INTERVAL_7_DAYS") = 604800;

const char * const c3_data_XPC_COALITION_INFO_KEY_CID __asm__("_XPC_COALITION_INFO_KEY_CID") = "cid";
const char * const c3_data_XPC_COALITION_INFO_KEY_LEADER_PID __asm__("_XPC_COALITION_INFO_KEY_LEADER_PID") = "leader-pid";
const char * const c3_data_XPC_COALITION_INFO_KEY_RESOURCE_USAGE_BLOB __asm__("_XPC_COALITION_INFO_KEY_RESOURCE_USAGE_BLOB") = "resource-usage-blob";

/* XPC_ACTIVITY_CHECK_IN: immortal empty dictionary (register() identity check).
 * Host ABI (SDK xpc/activity.h): symbol is a const pointer *variable*
 * holding the object address; probe reads it as such (host-verified). */
static struct xpc_object c3_checkin_obj = {
	.xo_xpc_type = _XPC_TYPE_DICTIONARY, .xo_flags = _XPC_IMMORTAL,
	.xo_refcnt = 1, .xo_size = 0,
};
xpc_object_t c3_checkin_ptr __asm__("_XPC_ACTIVITY_CHECK_IN") = &c3_checkin_obj;

/* __xpc_error_peer_code_signing_requirement: immortal error obj, host desc "Peer Forbidden". */
static struct xpc_object c3_peererr_desc = {
	.xo_xpc_type = _XPC_TYPE_STRING, .xo_flags = _XPC_IMMORTAL, .xo_refcnt = 1,
	.xo_size = 13, .xo_u.str = (char *)"Peer Forbidden",
};
static struct xpc_dict_pair c3_peererr_pair = {
	.key = "XPCErrorDescription", .value = &c3_peererr_desc,
	.xo_link = { .tqe_next = NULL,
	.tqe_prev = &c3_peererr_obj.xo_u.dict.tqh_first },
};
struct xpc_object c3_peererr_obj = {
	.xo_xpc_type = _XPC_TYPE_ERROR, .xo_flags = _XPC_IMMORTAL, .xo_refcnt = 1,
	.xo_size = 1,
	.xo_u.dict.tqh_first = &c3_peererr_pair,
	.xo_u.dict.tqh_last = &c3_peererr_pair.xo_link.tqe_next,
};
/* pair link fixed in a constructor-free way: tqe_prev set below via initializer alias */

void *_xpc_vtables[64];


/* ---- SPI prim setters (host probe6: mutate stored value) ---- */
xpc_object_t
_xpc_bool_create_distinct(bool value)
{
	return xpc_bool_create(value);
}

void
_xpc_bool_set_value(xpc_object_t object, bool value)
{
	struct xpc_object *xo = object;
	if (xo != NULL && xo->xo_xpc_type == _XPC_TYPE_BOOL)
		xo->xo_u.b = value;
}

void
_xpc_int64_set_value(xpc_object_t object, int64_t value)
{
	struct xpc_object *xo = object;
	if (xo != NULL && xo->xo_xpc_type == _XPC_TYPE_INT64)
		xo->xo_u.i = value;
}

void
_xpc_double_set_value(xpc_object_t object, double value)
{
	struct xpc_object *xo = object;
	if (xo != NULL && xo->xo_xpc_type == _XPC_TYPE_DOUBLE)
		xo->xo_u.d = value;
}

void
_xpc_string_set_value(xpc_object_t object, const char *value)
{
	struct xpc_object *xo = object;
	if (xo != NULL && xo->xo_xpc_type == _XPC_TYPE_STRING && value != NULL)
		xo->xo_u.str = strdup(value);
}

void
_xpc_data_set_value(xpc_object_t object, const void *bytes, size_t length)
{
	struct xpc_object *xo = object;
	(void)length; /* host probe6: replaces bytes pointer only */
	if (xo != NULL && xo->xo_xpc_type == _XPC_TYPE_DATA)
		xo->xo_u.ptr = (uintptr_t)bytes;
}

/* ---- dates: host probe3: create_absolute(double sec since 2001),
 * get_value_absolute returns double sec since 2001, ranges clamp int64 ns ---- */
#define C3_DATE_NS_PER_SEC 1000000000LL
#define C3_DATE_EPOCH2001_NS 978307200000000000LL

xpc_object_t
xpc_date_create_absolute(double seconds)
{
	double ns = seconds * (double)C3_DATE_NS_PER_SEC;
	int64_t v;
	if (ns > 9.0e18) v = INT64_MAX;
	else if (ns < -9.0e18) v = INT64_MIN;
	else v = (int64_t)(ns >= 0 ? ns + 0.5 : ns - 0.5);
	return xpc_date_create(v);
}

double
xpc_date_get_value_absolute(xpc_object_t object)
{
	struct xpc_object *xo = object;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DATE)
		return 0.0;
	return (double)xo->xo_int / (double)C3_DATE_NS_PER_SEC;
}

bool
xpc_date_is_int64_range(xpc_object_t object)
{
	struct xpc_object *xo = object;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DATE)
		return false;
	return true; /* all ravyn date objects store int64 ns by construction */
}

/* ---- data ---- */
int
xpc_data_get_bytes_ptr_and_length(xpc_object_t object, const void **ptr,
    size_t *length)
{
	const void *p = xpc_data_get_bytes_ptr(object);
	if (ptr != NULL)
		*ptr = p;
	if (length != NULL)
		*length = xpc_data_get_length(object);
	return p != NULL;
}

size_t
xpc_data_get_inline_max(xpc_object_t object)
{
	(void)object;
	return 0; /* host probe: 0 for NULL, small, and 1 MiB data */
}

/* ---- apply_f: host probe3/4 signature (object, context, C callback) ---- */
typedef bool (*c3_array_applier_f_t)(size_t, xpc_object_t, void *);
typedef bool (*c3_dict_applier_f_t)(const char *, xpc_object_t, void *);

bool
xpc_array_apply_f(xpc_object_t xarray, void *context, c3_array_applier_f_t applier)
{
	struct xpc_object *xo = xarray, *xotmp;
	size_t i = 0;
	if (xo == NULL || applier == NULL)
		return false;
	TAILQ_FOREACH(xotmp, &xo->xo_array, xo_link)
		(void)applier(i++, xotmp, context);
	return false; /* host probe: applier's bool return is ignored */
}

bool
xpc_dictionary_apply_f(xpc_object_t xdict, void *context, c3_dict_applier_f_t applier)
{
	struct xpc_object *xo = xdict;
	struct xpc_dict_pair *pair;
	if (xo == NULL || applier == NULL)
		return true;
	TAILQ_FOREACH(pair, &xo->xo_dict, xo_link)
		(void)applier(pair->key, pair->value, context);
	return false; /* host probe: applier's bool return is ignored */
}

/* ---- pointer slots ---- */
void
xpc_array_set_pointer(xpc_object_t xarray, size_t index, void *pointer)
{
	xpc_object_t obj = pointer ? xpc_pointer_create(pointer, 0) : NULL;
	struct xpc_object *xo = xarray, *cur;
	size_t i = 0;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		return;
	TAILQ_FOREACH(cur, &xo->xo_array, xo_link) {
		if (i++ == index) {
			cur->xo_xpc_type = _XPC_TYPE_POINTER;
			cur->xo_u.ptr = (uintptr_t)pointer;
			return;
		}
	}
	/* host aborts out-of-range; ravyn no-ops (documented divergence) */
	(void)obj;
}

void *
xpc_array_get_pointer(xpc_object_t xarray, size_t index)
{
	xpc_object_t obj = xpc_array_get_value(xarray, index);
	if (obj == NULL)
		return NULL;
	return xpc_pointer_get_value(obj);
}

void
xpc_dictionary_set_pointer(xpc_object_t xdict, const char *key, void *pointer)
{
	if (xdict == NULL || key == NULL)
		return;
	xpc_dictionary_set_value(xdict, key,
	    xpc_pointer_create(pointer, 0));
}

void *
xpc_dictionary_get_pointer(xpc_object_t xdict, const char *key)
{
	xpc_object_t obj = xpc_dictionary_get_value(xdict, key);
	if (obj == NULL)
		return NULL;
	return xpc_pointer_get_value(obj);
}

/* ---- dictionary date/connection ---- */
void
xpc_dictionary_set_date(xpc_object_t xdict, const char *key, int64_t value)
{
	if (xdict == NULL || key == NULL)
		return;
	xpc_object_t xotmp = xpc_date_create(value);
	xpc_dictionary_set_value(xdict, key, xotmp);
	xpc_release(xotmp);
}

int64_t
xpc_dictionary_get_date(xpc_object_t xdict, const char *key)
{
	xpc_object_t obj = xpc_dictionary_get_value(xdict, key);
	return obj ? xpc_date_get_value(obj) : 0;
}

void
xpc_dictionary_set_connection(xpc_object_t xdict, const char *key,
    xpc_connection_t connection)
{
	xpc_endpoint_t endpoint;

	if (xdict == NULL || key == NULL || connection == NULL)
		return;
	/* SDK: stores an endpoint for the connection, which is what
	 * travels across processes (see xpc2mpack ENDPOINT case). */
	endpoint = xpc_endpoint_create(connection);
	if (endpoint != NULL) {
		xpc_dictionary_set_value(xdict, key, (xpc_object_t)endpoint);
		xpc_release((xpc_object_t)endpoint);
	}
}

xpc_object_t
xpc_dictionary_get_connection(xpc_object_t xdict, const char *key)
{
	xpc_object_t obj = xpc_dictionary_get_value(xdict, key);
	struct xpc_object *xo = obj;
	if (xo == NULL)
		return NULL;
	if (xo->xo_xpc_type == _XPC_TYPE_CONNECTION)
		return obj;
	/* Host probe C111 set_conn_transfer: an endpoint received over
	 * the wire vends a connection; a locally stored endpoint (not
	 * retained from the wire, xo_remote_conn set) does not. */
	if (xo->xo_xpc_type == _XPC_TYPE_ENDPOINT && xo->xo_remote_conn == NULL)
		return (xpc_object_t)xpc_connection_create_from_endpoint(
		    (xpc_endpoint_t)obj);
	return NULL;
}

bool
xpc_dictionary_expects_reply(xpc_object_t xdict)
{
	struct xpc_object *xo = xdict;
	if (xo == NULL)
		return false;
	/* Host probe C111 reply_once: true on a with-reply request,
	 * false on a one-way message and on the reply itself. */
	return (xo->xo_flags & _XPC_EXPECTS_REPLY) != 0;
}

/* ---- mach rights ---- */
static xpc_object_t
c3_prim_port(int type, mach_port_t port)
{
	xpc_u val;
	val.port = port;
	return _xpc_prim_create(type, val, sizeof(port));
}

xpc_object_t
xpc_mach_send_create(mach_port_t port)
{
	return c3_prim_port(_XPC_TYPE_MACH_SEND, port);
}

xpc_object_t
xpc_mach_send_create_with_disposition(mach_port_t port, uint32_t disposition)
{
	(void)disposition;
	return c3_prim_port(_XPC_TYPE_MACH_SEND, port);
}

mach_port_t
xpc_mach_send_copy_right(xpc_object_t object)
{
	struct xpc_object *xo = object;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_SEND)
		return MACH_PORT_NULL;
	return xo->xo_u.port; /* no new right minted (documented) */
}

mach_port_t
xpc_mach_send_get_right(xpc_object_t object)
{
	return xpc_mach_send_copy_right(object);
}

xpc_object_t
xpc_mach_send_once_create(mach_port_t port)
{
	return c3_prim_port(_XPC_TYPE_MACH_SEND_ONCE, port);
}

mach_port_t
xpc_mach_send_once_extract_right(xpc_object_t object)
{
	struct xpc_object *xo = object;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_SEND_ONCE)
		return MACH_PORT_NULL;
	return xo->xo_u.port;
}

xpc_object_t
xpc_mach_recv_create(mach_port_t port)
{
	return c3_prim_port(_XPC_TYPE_MACH_RECV, port);
}

mach_port_t
xpc_mach_recv_extract_right(xpc_object_t object)
{
	struct xpc_object *xo = object;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_RECV)
		return MACH_PORT_NULL;
	return xo->xo_u.port;
}

void
xpc_array_set_mach_send(xpc_object_t xarray, size_t index, mach_port_t port)
{
	xpc_object_t xo = c3_prim_port(_XPC_TYPE_MACH_SEND, port);

	if (xo != NULL)
		xpc_array_set_value(xarray, index, xo);
}

mach_port_t
xpc_array_copy_mach_send(xpc_object_t xarray, size_t index)
{
	xpc_object_t obj = xpc_array_get_value(xarray, index);
	struct xpc_object *xo = obj;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_SEND)
		return MACH_PORT_NULL;
	return xo->xo_u.port;
}

xpc_object_t
xpc_dictionary_extract_mach_recv(xpc_object_t xdict, const char *key)
{
	xpc_object_t obj = xpc_dictionary_get_value(xdict, key);
	struct xpc_object *xo = obj;
	if (xo == NULL)
		return NULL;
	if (xo->xo_xpc_type == _XPC_TYPE_MACH_RECV)
		return obj;
	if (xo->xo_xpc_type == _XPC_TYPE_ENDPOINT)
		return c3_prim_port(_XPC_TYPE_MACH_RECV, xo->xo_u.port);
	return NULL;
}

/* ---- endpoint / connection ---- */
int
xpc_endpoint_compare(xpc_endpoint_t a, xpc_endpoint_t b)
{
	struct xpc_object *xo_a = a;
	struct xpc_object *xo_b = b;

	/* Host probe: 0 when the endpoints denote the same connection,
	 * nonzero otherwise (the value is address order, so only zero versus
	 * nonzero is stable). */
	if (xo_a == NULL || xo_b == NULL)
		return (a == b ? 0 : 1);
	return (xo_a->xo_u.ui == xo_b->xo_u.ui ? 0 : 1);
}

extern void xpc_connection_resume(xpc_connection_t xconn);

void
xpc_connection_activate(xpc_object_t connection)
{
	/* Host activate() starts receiving (resume semantics). Ravyn
	 * create() leaves the recv queue suspended with no source, so a
	 * no-op activate silently drops all traffic (guest xpcecho FAIL). */
	if (connection != NULL)
		xpc_connection_resume((xpc_connection_t)connection);
}

void
_xpc_connection_set_event_handler_f(xpc_object_t connection, void *handler,
    void *context)
{
	(void)connection; (void)handler; (void)context;
}

/* ---- descriptions ---- */
xpc_object_t xpc_copy_clean_description(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_copy_short_description(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_copy_debug_description(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_inspect_copy_description(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_inspect_copy_short_description(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_inspect_copy_description_local(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_inspect_copy_short_description_local(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_rich_error_copy_description(xpc_object_t o) { return xpc_copy_description(o); }

/* ---- formatted string creation ---- */
xpc_object_t
xpc_create_with_format_and_arguments(const char *format, va_list arguments)
{
	char *buf = NULL;
	if (format == NULL)
		return NULL;
	if (vasprintf(&buf, format, arguments) < 0)
		return NULL;
	xpc_object_t obj = xpc_string_create(buf);
	free(buf);
	return obj;
}

xpc_object_t
xpc_create_with_format(const char *format, ...)
{
	va_list ap;
	xpc_object_t obj;
	va_start(ap, format);
	obj = xpc_create_with_format_and_arguments(format, ap);
	va_end(ap);
	return obj;
}

/* ---- shmem (layout in xpc_internal.h) ---- */
extern xpc_object_t xpc_shmem_create(void *, size_t);

xpc_object_t
xpc_shmem_create_readonly(void *region, size_t length)
{
	return xpc_shmem_create(region, length);
}

size_t
xpc_shmem_get_length(xpc_object_t object)
{
	struct xpc_object *xo = object;
	struct xpc_shmem_state *sh;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_SHMEM)
		return 0;
	sh = (struct xpc_shmem_state *)xo->xo_u.ptr;
	return sh ? sh->length : 0;
}

/* ---- string cache ---- */
struct c3_string_cache { int count; };

xpc_object_t
xpc_string_cache_create(void)
{
	xpc_u val;
	val.ptr = (uintptr_t)calloc(1, sizeof(struct c3_string_cache));
	return _xpc_prim_create(_XPC_TYPE_STRING_CACHE, val,
	    sizeof(struct c3_string_cache));
}

size_t
xpc_string_cache_get_count(xpc_object_t cache)
{
	struct xpc_object *xo = cache;
	struct c3_string_cache *sc;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_STRING_CACHE)
		return 0;
	sc = (struct c3_string_cache *)xo->xo_u.ptr;
	return sc ? (size_t)sc->count : 0;
}

const char *
xpc_string_cache_get_name(xpc_object_t cache, size_t index)
{
	(void)cache; (void)index;
	return NULL;
}

bool
xpc_string_cache_for_each(xpc_object_t cache, void *applier, void *context)
{
	(void)cache; (void)applier; (void)context;
	return true;
}

xpc_object_t
xpc_string_create_cached(xpc_object_t cache, const char *string)
{
	struct xpc_object *xo = cache;
	struct c3_string_cache *sc;
	if (string == NULL)
		return NULL;
	if (xo != NULL && xo->xo_xpc_type == _XPC_TYPE_STRING_CACHE) {
		sc = (struct c3_string_cache *)xo->xo_u.ptr;
		if (sc != NULL)
			sc->count++;
	}
	return xpc_string_create(string);
}

void
xpc_dictionary_set_value_with_key_string_cache(xpc_object_t xdict,
    const char *key, xpc_object_t cache, xpc_object_t value)
{
	(void)cache;
	if (xdict == NULL || key == NULL || value == NULL)
		return;
	xpc_dictionary_set_value(xdict, key, value);
}

/* ---- activities (SDK xpc/activity.h; host probe7 CHECK_IN semantics) ---- */
struct c3_activity {
	char *identifier;
	xpc_object_t criteria;
	long state;
	void *handler;
};

static struct c3_activity *c3_acts;
static xpc_object_t *c3_act_objs;
static size_t c3_nacts, c3_cap;

static struct c3_activity *
c3_activity_of(xpc_object_t act)
{
	struct xpc_object *xo = act;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ACTIVITY)
		return NULL;
	return (struct c3_activity *)xo->xo_u.ptr;
}


/* CHECK_IN handler delivery on a detached thread: host delivers on a
 * dispatch queue, but ravyn CLI processes may have no global-queue
 * worker running (guest probe hung there, BULKTEST c436). */
struct c3_deliver_ctx { void *handler; xpc_object_t act; };
static void *
c3_deliver_thread(void *arg)
{
	struct c3_deliver_ctx *ctx = arg;
	((void (^)(xpc_object_t))ctx->handler)(ctx->act);
	_Block_release(ctx->handler);
	free(ctx);
	return NULL;
}
static void
c3_deliver(void *handler, xpc_object_t act)
{
	struct c3_deliver_ctx *ctx = malloc(sizeof(*ctx));
	pthread_t th;
	if (ctx == NULL)
		return;
	ctx->handler = _Block_copy(handler);
	ctx->act = act;
	if (pthread_create(&th, NULL, c3_deliver_thread, ctx) == 0)
		pthread_detach(th);
	else
		free(ctx);
}


void
xpc_activity_register(const char *identifier, xpc_object_t criteria,
    xpc_activity_handler_t handler)
{
	struct c3_activity *a;
	xpc_u val;
	size_t i;
	if (identifier == NULL)
		return;
	for (i = 0; i < c3_nacts; i++) {
		if (strcmp(c3_acts[i].identifier, identifier) == 0) {
			c3_acts[i].criteria = (criteria == (xpc_object_t)&c3_checkin_obj) ? NULL : criteria;
			c3_acts[i].handler = handler;
			c3_acts[i].state = 1; /* WAIT */
			if (criteria == (xpc_object_t)&c3_checkin_obj) {
				/* host probe7: handler runs, state CHECK_IN */
				c3_acts[i].state = 0;
				c3_deliver((void *)handler, c3_act_objs[i]);
			}
			return;
		}
	}
	if (c3_nacts == c3_cap) {
		size_t ncap = c3_cap ? c3_cap * 2 : 8;
		c3_acts = realloc(c3_acts, ncap * sizeof(*c3_acts));
		c3_act_objs = realloc(c3_act_objs, ncap * sizeof(*c3_act_objs));
		c3_cap = ncap;
	}
	a = &c3_acts[c3_nacts];
	a->identifier = strdup(identifier);
	a->criteria = (criteria == (xpc_object_t)&c3_checkin_obj) ? NULL : criteria;
	a->state = 1;
	a->handler = handler;
	val.ptr = (uintptr_t)a;
	c3_act_objs[c3_nacts] = _xpc_prim_create(_XPC_TYPE_ACTIVITY, val, sizeof(*a));
	c3_nacts++;
	if (criteria == (xpc_object_t)&c3_checkin_obj) {
		a->state = 0;
		c3_deliver((void *)handler, c3_act_objs[c3_nacts - 1]);
	}
	/* otherwise: no scheduler in ravynOS yet; handler not invoked
	 * (host also does not run future-interval criteria immediately) */
}

void
xpc_activity_unregister(const char *identifier)
{
	size_t i;
	if (identifier == NULL)
		return;
	for (i = 0; i < c3_nacts; i++) {
		if (strcmp(c3_acts[i].identifier, identifier) == 0) {
			free(c3_acts[i].identifier);
			if (i + 1 < c3_nacts) {
				c3_acts[i] = c3_acts[c3_nacts - 1];
				c3_act_objs[i] = c3_act_objs[c3_nacts - 1];
			}
			c3_nacts--;
			return;
		}
	}
}

void
xpc_activity_set_criteria(xpc_activity_t activity, xpc_object_t criteria)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);
	/* Host probe: in CHECK_IN state the criteria is owned by the
	 * scheduler, so a set does not change what copy_criteria returns. */
	if (a == NULL || a->state == XPC_ACTIVITY_STATE_CHECK_IN)
		return;
	a->criteria = (criteria == (xpc_object_t)&c3_checkin_obj) ? NULL : criteria;
}

xpc_object_t
xpc_activity_copy_criteria(xpc_activity_t activity)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);
	return a ? a->criteria : NULL;
}

xpc_activity_state_t
xpc_activity_get_state(xpc_activity_t activity)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);
	return a ? a->state : 1; /* WAIT */
}

bool
xpc_activity_set_state(xpc_activity_t activity, xpc_activity_state_t state)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);
	if (a == NULL || state < 0 || state > 5 || a->state == 0)
		return false; /* host probe: no transitions out of CHECK_IN */
	a->state = state;
	return true;
}

bool
xpc_activity_should_defer(xpc_activity_t activity)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);
	if (a == NULL)
		return false;
	return a->state == 0; /* CHECK_IN: host probe7 defer=1 */
}

char *
xpc_activity_copy_identifier(xpc_activity_t activity)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);
	return a ? strdup(a->identifier) : NULL;
}

/* ---- transactions bridge (public header) ---- */
extern void _vproc_transactions_enable(void);

void
xpc_transactions_enable(void)
{
	_vproc_transactions_enable();
}


/* ---- create_connection: public xpc.h semantics (endpoint -> connection) ---- */
extern xpc_connection_t xpc_connection_create_from_endpoint(xpc_endpoint_t);

xpc_connection_t
xpc_dictionary_create_connection(xpc_object_t xdict, const char *key)
{
	xpc_object_t obj = xpc_dictionary_get_value(xdict, key);
	struct xpc_object *xo = obj;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ENDPOINT)
		return NULL;
	return xpc_connection_create_from_endpoint((xpc_endpoint_t)obj);
}

xpc_connection_t
xpc_array_create_connection(xpc_object_t xarray, size_t index)
{
	xpc_object_t obj = xpc_array_get_value(xarray, index);
	struct xpc_object *xo = obj;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ENDPOINT)
		return NULL;
	return xpc_connection_create_from_endpoint((xpc_endpoint_t)obj);
}

/* Bootstrap-port endpoint SPI (host libxpc exports; behavior verified by
 * host probe tools/tests/F4-xpcxproc.c against Apple libxpc). */
#include <servers/bootstrap.h>

xpc_endpoint_t
xpc_endpoint_create_bs_from_port(mach_port_t port)
{
	xpc_u val;

	if (port == MACH_PORT_NULL)
		return (NULL);
	val.ui = (uint64_t)(uintptr_t)port;
	return ((xpc_endpoint_t)_xpc_prim_create_flags(_XPC_TYPE_ENDPOINT,
	    val, 0, _XPC_ENDPOINT_OWNS_PORT));
}

xpc_endpoint_t
xpc_endpoint_create_bs_named(const char *name)
{
	mach_port_t port = MACH_PORT_NULL;

	if (name == NULL)
		return (NULL);
	if (bootstrap_look_up(bootstrap_port, name, &port) != KERN_SUCCESS)
		return (NULL);
	return (xpc_endpoint_create_bs_from_port(port));
}

mach_port_t
xpc_endpoint_copy_listener_port_4sim(xpc_endpoint_t endpoint)
{
	struct xpc_object *xo = (struct xpc_object *)endpoint;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ENDPOINT)
		return (MACH_PORT_NULL);
	return ((mach_port_t)(uintptr_t)xo->xo_u.ui);
}

bool
xpc_is_kind_of_xpc_object4NSXPC(void *object)
{
	struct xpc_object *xo = object;
	return xo != NULL && xo->xo_xpc_type != _XPC_TYPE_INVALID &&
	    xo->xo_xpc_type <= _XPC_TYPE_MAX;
}

xpc_object_t
xpc_coalition_copy_info(uint64_t cid, uint64_t flags)
{
	(void)cid; (void)flags;
	/* Host probe11: cid 0 -> null object. Ravyn has no coalition
	 * manager, so valid cids also yield the null object (documented). */
	return xpc_null_create();
}
