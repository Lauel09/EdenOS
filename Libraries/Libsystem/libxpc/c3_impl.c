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
extern xpc_object_t xpc_dictionary_create_empty(void);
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
	/* Host probe C244: absolute seconds are Unix-epoch seconds; the
	 * stored value is nanoseconds since 2001. */
	double ns = seconds * (double)C3_DATE_NS_PER_SEC +
	    (double)C3_DATE_EPOCH2001_NS;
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
	return (double)xo->xo_int / (double)C3_DATE_NS_PER_SEC -
	    (double)C3_DATE_EPOCH2001_NS / (double)C3_DATE_NS_PER_SEC;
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
	struct xpc_object *xo = xarray;
	size_t i, count;
	if (xo == NULL || applier == NULL)
		return false;
	/* The count is fixed at entry: an applier that appends must not make
	 * the walk endless (host asserts on any mutation; C290 probe). */
	count = xo->xo_size;
	for (i = 0; i < count && i < xo->xo_size; i++)
		(void)applier(i, xo->xo_array.items[i], context);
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
	struct xpc_object *xo = xarray;
	xpc_object_t xp;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_ARRAY)
		return;
	/* Host probe C244: XPC_ARRAY_APPEND appends a new pointer object
	 * (the old in-place slot mutation no-oped on an empty array). */
	xp = xpc_pointer_create(pointer, 0);
	xpc_array_set_value(xarray, index, xp);
	xpc_release(xp);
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

xpc_connection_t
xpc_dictionary_get_connection(xpc_object_t xdict)
{
	struct xpc_object *xo = xdict;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DICTIONARY)
		return NULL;
	/* SPI (one argument, like the host): the connection the message
	 * arrived on, which is also where a reply is sent. Host probe C182
	 * reply: non-NULL on a reply received by the requester. */
	return ((xpc_connection_t)xo->xo_remote_conn);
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
	xpc_object_t xo;

	/* Host probe C136: creating a send object mints a send right (the
	 * caller keeps its own); get_right is borrowed, copy_right mints. */
	if (port != MACH_PORT_NULL &&
	    mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND,
	    1) != KERN_SUCCESS)
		port = MACH_PORT_NULL;
	xo = c3_prim_port(_XPC_TYPE_MACH_SEND, port);
	if (xo != NULL && port != MACH_PORT_NULL)
		((struct xpc_object *)xo)->xo_flags |= _XPC_PORT_OWNS;
	return xo;
}

xpc_object_t
xpc_mach_send_create_with_disposition(mach_port_t port, uint32_t disposition)
{
	xpc_object_t xo;

	/* Host probe C253: COPY_SEND mints a send right the object owns;
	 * MOVE_SEND takes ownership of the caller's right without
	 * minting. Both are dropped on release. */
	if (port != MACH_PORT_NULL &&
	    disposition == MACH_MSG_TYPE_COPY_SEND &&
	    mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND,
	    1) != KERN_SUCCESS)
		port = MACH_PORT_NULL;
	xo = c3_prim_port(_XPC_TYPE_MACH_SEND, port);
	if (xo != NULL && port != MACH_PORT_NULL)
		((struct xpc_object *)xo)->xo_flags |= _XPC_PORT_OWNS;
	return xo;
}

mach_port_t
xpc_mach_send_copy_right(xpc_object_t object)
{
	struct xpc_object *xo = object;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_SEND ||
	    xo->xo_port == MACH_PORT_NULL)
		return MACH_PORT_NULL;
	if (mach_port_mod_refs(mach_task_self(), xo->xo_port,
	    MACH_PORT_RIGHT_SEND, 1) != KERN_SUCCESS)
		return MACH_PORT_NULL;
	return xo->xo_port;
}

mach_port_t
xpc_mach_send_get_right(xpc_object_t object)
{
	struct xpc_object *xo = object;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_SEND)
		return MACH_PORT_NULL;
	return xo->xo_port; /* borrowed (host probe C136: no ref minted) */
}

xpc_object_t
xpc_mach_send_once_create(mach_port_t port)
{
	xpc_object_t xo = c3_prim_port(_XPC_TYPE_MACH_SEND_ONCE, port);

	/* A send-once right cannot be copied: the object takes ownership. */
	if (xo != NULL && port != MACH_PORT_NULL)
		((struct xpc_object *)xo)->xo_flags |= _XPC_PORT_OWNS;
	return xo;
}

mach_port_t
xpc_mach_send_once_extract_right(xpc_object_t object)
{
	struct xpc_object *xo = object;
	mach_port_t port;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_SEND_ONCE)
		return MACH_PORT_NULL;
	/* Host probe C253: a send-once right can be extracted once;
	 * a second extract traps (Apple assert). */
	if (xo->xo_port == MACH_PORT_NULL)
		__builtin_trap();
	port = xo->xo_port;
	xo->xo_port = MACH_PORT_NULL;
	xo->xo_flags &= ~_XPC_PORT_OWNS;
	return port;
}

mach_port_t
xpc_mach_send_extract_right(xpc_object_t object)
{
	struct xpc_object *xo = object;
	mach_port_t port;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_SEND)
		return MACH_PORT_NULL;
	port = xo->xo_port;
	xo->xo_port = MACH_PORT_NULL;
	xo->xo_flags &= ~_XPC_PORT_OWNS;
	return port;
}

xpc_object_t
xpc_mach_recv_create(mach_port_t port)
{
	xpc_object_t xo = c3_prim_port(_XPC_TYPE_MACH_RECV, port);

	/* Host probe C136: the receive right is moved into the object
	 * (releasing it destroys the port). */
	if (xo != NULL && port != MACH_PORT_NULL)
		((struct xpc_object *)xo)->xo_flags |= _XPC_PORT_OWNS;
	return xo;
}

mach_port_t
xpc_mach_recv_extract_right(xpc_object_t object)
{
	struct xpc_object *xo = object;
	mach_port_t port;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_MACH_RECV)
		return MACH_PORT_NULL;
	port = xo->xo_port;
	xo->xo_port = MACH_PORT_NULL;
	xo->xo_flags &= ~_XPC_PORT_OWNS;
	return port;
}

void
xpc_array_set_mach_send(xpc_object_t xarray, size_t index, mach_port_t port)
{
	/* Host probe C221: an out-of-bounds index traps (in-bounds
	 * sets work, host probe C136 mach-send-array); C253: append is
	 * in-bounds by definition. */
	if (xarray != NULL &&
	    xpc_get_type(xarray) == XPC_TYPE_ARRAY &&
	    index != XPC_ARRAY_APPEND &&
	    index >= xpc_array_get_count(xarray))
		__builtin_trap();
	xpc_object_t xo = xpc_mach_send_create(port);

	if (xo != NULL) {
		xpc_array_set_value(xarray, index, xo);
		xpc_release(xo);
	}
}

mach_port_t
xpc_array_copy_mach_send(xpc_object_t xarray, size_t index)
{
	xpc_object_t obj;

	/* Host probe C253: an out-of-bounds index traps (Apple assert). */
	if (xarray != NULL && xpc_get_type(xarray) == XPC_TYPE_ARRAY &&
	    index >= xpc_array_get_count(xarray))
		__builtin_trap();
	obj = xpc_array_get_value(xarray, index);
	return xpc_mach_send_copy_right(obj);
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
xpc_connection_activate(xpc_connection_t connection)
{
	/* Host activate() starts receiving (resume semantics). Ravyn
	 * create() leaves the recv queue suspended with no source, so a
	 * no-op activate silently drops all traffic (guest xpcecho FAIL).
	 * Host probe C221: activate on an active connection is a no-op
	 * (unlike a second resume, which traps). */
	if (connection != NULL &&
	    !((struct xpc_connection *)connection)->xc_started)
		xpc_connection_resume(connection);
}

void
_xpc_connection_set_event_handler_f(xpc_object_t connection, void *handler,
    void *context)
{
	(void)connection; (void)handler; (void)context;
}

/* ---- descriptions ---- */
/* Host probe C156: the inspect variants return NULL for every plain
 * object; clean and short live in xpc_misc.c next to the full form. */
xpc_object_t xpc_copy_debug_description(xpc_object_t o) { return xpc_copy_description(o); }
xpc_object_t xpc_inspect_copy_description(xpc_object_t o) { (void)o; return NULL; }
xpc_object_t xpc_inspect_copy_short_description(xpc_object_t o) { (void)o; return NULL; }
xpc_object_t xpc_inspect_copy_description_local(xpc_object_t o) { (void)o; return NULL; }
xpc_object_t xpc_inspect_copy_short_description_local(xpc_object_t o) { (void)o; return NULL; }
/* Replaced by the C113 rich-error implementation at the end of this
 * file (xpc_rich_error_copy_description). */

/* ---- formatted dictionary creation ----
 * Host facts (C253 probe): the format is a dictionary literal such as
 * "{op: GrantKeychainPaths, k: %value}" - bare values become strings,
 * "%value"/"%string"/"%int64" consume arguments, "{...}" nests, a
 * duplicate key keeps the last value, and text after the closing brace
 * is ignored. Malformed input traps (Apple assert); a NULL format
 * crashes, as on the host. */
static void
c3_format_trap(void)
{
	__builtin_trap();
}

static void c3_format_body(const char **pp, xpc_object_t dict, va_list *ap,
    bool reply_mode);

static xpc_object_t
c3_format_value(const char **pp, va_list *ap, bool reply_mode, bool *owned)
{
	const char *p = *pp;
	xpc_object_t value = NULL;

	*owned = true;
	if (strncmp(p, "%value", 6) == 0) {
		value = va_arg(*ap, xpc_object_t);
		*owned = false; /* caller keeps its reference */
		p += 6;
	} else if (strncmp(p, "%string", 7) == 0) {
		const char *s = va_arg(*ap, const char *);
		value = xpc_string_create(s != NULL ? s : "");
		p += 7;
	} else if (strncmp(p, "%int64", 6) == 0) {
		value = xpc_int64_create(va_arg(*ap, long long));
		p += 6;
	} else if (reply_mode && strncmp(p, "%lld", 4) == 0) {
		value = xpc_int64_create(va_arg(*ap, long long));
		p += 4;
	} else if (*p == '{') {
		p++;
		value = xpc_dictionary_create_empty();
		c3_format_body(&p, value, ap, reply_mode);
	} else if (*p == '%') {
		/* Host probe C253: an unknown conversion traps. */
		c3_format_trap();
	} else {
		const char *vs = p;
		char tmp[256];
		size_t n;

		while (*p != '\0' && *p != ',' && *p != '}' && *p != ' ' &&
		    *p != '\t' && *p != '\n')
			p++;
		if (p == vs)
			c3_format_trap();
		n = (size_t)(p - vs);
		if (n >= sizeof(tmp))
			n = sizeof(tmp) - 1;
		memcpy(tmp, vs, n);
		tmp[n] = '\0';
		value = xpc_string_create(tmp);
	}
	*pp = p;
	return value;
}

static void
c3_format_key(const char **pp, char *key, size_t keysize, va_list *ap,
    bool reply_mode)
{
	const char *p = *pp;
	size_t n;

	if (strncmp(p, "%string", 7) == 0) {
		const char *k;

		if (!reply_mode)
			c3_format_trap();
		k = va_arg(*ap, const char *);
		snprintf(key, keysize, "%s", k != NULL ? k : "");
		p += 7;
	} else {
		const char *ks = p;

		while (*p != '\0' && *p != ':' && *p != ' ' && *p != '\t' &&
		    *p != '\n' && *p != ',' && *p != '}')
			p++;
		n = (size_t)(p - ks);
		if (n == 0 || n >= keysize)
			c3_format_trap();
		memcpy(key, ks, n);
		key[n] = '\0';
	}
	*pp = p;
}

static void
c3_format_body(const char **pp, xpc_object_t dict, va_list *ap, bool reply_mode)
{
	const char *p = *pp;

	for (;;) {
		char key[128];
		xpc_object_t value;
		bool owned;

		while (*p == ' ' || *p == '\t' || *p == '\n' || *p == ',')
			p++;
		if (*p == '}') {
			p++;
			break;
		}
		if (*p == '\0')
			c3_format_trap();
		c3_format_key(&p, key, sizeof(key), ap, reply_mode);
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p != ':')
			c3_format_trap();
		p++;
		while (*p == ' ' || *p == '\t')
			p++;
		value = c3_format_value(&p, ap, reply_mode, &owned);
		if (dict == NULL)
			c3_format_trap();
		if (value != NULL) {
			xpc_dictionary_set_value(dict, key, value);
			if (owned)
				xpc_release(value);
		}
	}
	*pp = p;
}

static xpc_object_t
c3_format_parse(const char *format, va_list arguments, bool reply_mode,
    xpc_object_t original)
{
	xpc_object_t dict;
	const char *p = format;
	va_list ap;

	va_copy(ap, arguments);
	if (reply_mode) {
		dict = original != NULL ?
		    xpc_dictionary_create_reply(original) :
		    xpc_dictionary_create_empty();
	} else {
		dict = xpc_dictionary_create_empty();
	}
	while (*p == ' ' || *p == '\t' || *p == '\n')
		p++;
	if (*p != '{')
		c3_format_trap();
	p++;
	c3_format_body(&p, dict, &ap, reply_mode);
	va_end(ap);
	return dict;
}

xpc_object_t
xpc_create_with_format_and_arguments(const char *format, va_list arguments)
{
	return c3_format_parse(format, arguments, false, NULL);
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
	xpc_object_t xo = xpc_shmem_create(region, length);
	struct xpc_object *x = xo;

	/* Host probe C253: the mapping of a readonly region faults on
	 * write; the length and content match a normal shmem. */
	if (x != NULL && x->xo_xpc_type == _XPC_TYPE_SHMEM && x->xo_u.ptr != 0)
		((struct xpc_shmem_state *)x->xo_u.ptr)->readonly = true;
	return xo;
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
struct c3_string_cache { int count; char *name; };

xpc_object_t
xpc_string_cache_create(const char *name)
{
	xpc_u val;
	struct c3_string_cache *sc = calloc(1, sizeof(struct c3_string_cache));

	if (sc == NULL)
		return (NULL);
	if (name != NULL)
		sc->name = strdup(name);
	val.ptr = (uintptr_t)sc;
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
	struct xpc_object *xo = cache;
	struct c3_string_cache *sc;

	(void)index;
	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_STRING_CACHE)
		return (NULL);
	sc = (struct c3_string_cache *)xo->xo_u.ptr;
	return (sc != NULL ? sc->name : NULL);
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
	dispatch_queue_t queue;
	int completion_status;
	uint64_t network_threshold;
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
	/* Host probe C221: NULL criteria traps. */
	if (criteria == NULL)
		__builtin_trap();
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

/* Host probes (C117): the activity queue is labelled
 * com.apple.xpc.activity.<identifier>; percentage is 0 for a
 * CHECK_IN activity; completion status is rejected (rc 0) in
 * CHECK_IN state; the network threshold setter is accepted. */
dispatch_queue_t
xpc_activity_copy_dispatch_queue(xpc_activity_t activity)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);
	char label[256];

	if (a == NULL)
		return (NULL);
	if (a->queue == NULL) {
		snprintf(label, sizeof(label), "com.apple.xpc.activity.%s",
		    a->identifier);
		a->queue = dispatch_queue_create(label, NULL);
	}
	if (a->queue != NULL)
		dispatch_retain(a->queue);
	return (a->queue);
}

double
xpc_activity_get_percentage(xpc_activity_t activity)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);

	return (a != NULL ? 0.0 : 0.0);
}

bool
xpc_activity_set_completion_status(xpc_activity_t activity, int status)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);

	if (a == NULL || a->state == XPC_ACTIVITY_STATE_CHECK_IN)
		return (false);
	a->completion_status = status;
	return (true);
}

void
xpc_activity_set_network_threshold(xpc_activity_t activity,
    uint64_t threshold)
{
	struct c3_activity *a = c3_activity_of((xpc_object_t)activity);

	if (a != NULL)
		a->network_threshold = threshold;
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
	/* Host probe C221: an out-of-bounds index traps. */
	if (xarray != NULL && index >= xpc_array_get_count(xarray))
		__builtin_trap();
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

xpc_object_t
xpc_endpoint_create_mach_port_4sim(mach_port_t port)
{
	xpc_u val;

	/* Host probe C260: MACH_PORT_NULL traps; any other name is wrapped. */
	if (port == MACH_PORT_NULL)
		__builtin_trap();
	val.ui = (uint64_t)(uintptr_t)port;
	return ((xpc_object_t)_xpc_prim_create_flags(_XPC_TYPE_ENDPOINT, val, 1,
	    0));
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

/* ---- C113: rich errors, peer requirements, sessions, listeners ----
 * Sources: macOS 26 SDK xpc/session.h, listener.h, peer_requirement.h,
 * rich_error.h, connection.h; host probes tools/tests/C113-xpc.c
 * (out/C113 explore* during development). Eden records no peer
 * entitlements or signing identities, so peer-requirement matching
 * reports a mismatch with a rich error (the host result for the
 * unsigned/ad-hoc peers a probe can create); see Docs/compat/C113.md. */

typedef struct xpc_object *xpc_session_t;
typedef struct xpc_object *xpc_listener_t;
typedef struct xpc_object *xpc_peer_requirement_t;
typedef struct xpc_object *xpc_rich_error_t;

#define XPC113_SESSION_INACTIVE	1
#define XPC113_LISTENER_INACTIVE 1

/* Host probes (out/C119 explore3/4/5): setter/activate calls on an
 * active or cancelled session or listener trap with SIGTRAP. */
static void
xpc119_misuse_trap(void)
{
#if defined(__arm64__) || defined(__aarch64__)
	__asm__ volatile("brk #0");
#elif defined(__x86_64__)
	__asm__ volatile("int3");
#endif
	abort();
}

/* Host probe C221: several NULL-argument calls fault with SIGSEGV
 * on the host instead of trapping. */
static void
xpc221_segv_trap(void)
{
	volatile unsigned char *p = (volatile unsigned char *)0;

	*p = 0;
	abort();
}

xpc_object_t
_xpc_rich_error_create(const char *desc, bool can_retry)
{
	struct xpc_rich_error_state *st;
	xpc_u val;

	st = calloc(1, sizeof(*st));
	if (st == NULL)
		return (NULL);
	st->desc = strdup(desc != NULL ? desc : "");
	st->can_retry = can_retry;
	val.ptr = (uintptr_t)st;
	return (_xpc_prim_create(_XPC_TYPE_RICH_ERROR, val, 1));
}

static struct xpc_rich_error_state *
rich_state(xpc_object_t o)
{
	struct xpc_object *xo = o;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_RICH_ERROR)
		return (NULL);
	return ((void *)(uintptr_t)xo->xo_u.ptr);
}

char *
xpc_rich_error_copy_description(xpc_rich_error_t error)
{
	struct xpc_rich_error_state *st;

	/* Host probe C221: a NULL rich error faults with SIGSEGV. */
	if (error == NULL)
		xpc221_segv_trap();
	st = rich_state((xpc_object_t)error);

	if (st == NULL || st->desc == NULL)
		return (NULL);
	return (strdup(st->desc));
}

bool
xpc_rich_error_can_retry(xpc_rich_error_t error)
{
	struct xpc_rich_error_state *st;

	if (error == NULL)
		xpc221_segv_trap();
	st = rich_state((xpc_object_t)error);

	return (st != NULL && st->can_retry);
}

static void
rich_set_error(xpc_rich_error_t *error_out, xpc_object_t err)
{
	if (error_out != NULL)
		*error_out = err;
}

static xpc_object_t
rich_lookup_error(void)
{
	return (_xpc_rich_error_create(
	    "Underlying connection was invalidated. Reason: "
	    "failed at lookup with error 3 - No such process", false));
}

static xpc_object_t
rich_from_conn_error(xpc_connection_t conn, xpc_object_t err)
{
	struct xpc_connection *c = (struct xpc_connection *)conn;
	const char *reason = NULL;
	char buf[512];

	if (err == XPC_ERROR_CONNECTION_INVALID)
		reason = "failed at lookup with error 3 - No such process";
	else
		reason = "connection interrupted";
	if (c != NULL && c->xc_invalidation_reason != NULL)
		reason = c->xc_invalidation_reason;
	snprintf(buf, sizeof(buf),
	    "Underlying connection was invalidated. Reason: %s", reason);
	return (_xpc_rich_error_create(buf, false));
}

/* ---- peer requirements ---- */

static bool
xpc113_codesigning_valid(const char *req);

/* LWCR dictionaries must be non-empty (host probe: the SDK-header
 * $or example converts; an empty dictionary fails to convert). */
static bool
xpc113_lwcr_valid(xpc_object_t lwcr)
{
	struct xpc_object *xo = lwcr;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_DICTIONARY)
		return (false);
	return (xpc_dictionary_get_count(lwcr) > 0);
}

static xpc_peer_requirement_t
pr_create(int kind, const char *str, xpc_object_t value, xpc_object_t lwcr)
{
	struct xpc_peer_requirement_state *pr;
	xpc_u val;

	pr = calloc(1, sizeof(*pr));
	if (pr == NULL)
		return (NULL);
	pr->kind = kind;
	pr->str = str != NULL ? strdup(str) : NULL;
	pr->value = value != NULL ? xpc_retain(value) : NULL;
	pr->lwcr = lwcr != NULL ? xpc_retain(lwcr) : NULL;
	val.ptr = (uintptr_t)pr;
	return ((xpc_peer_requirement_t)_xpc_prim_create(
	    _XPC_TYPE_PEER_REQUIREMENT, val, 1));
}

static struct xpc_peer_requirement_state *
pr_state(xpc_peer_requirement_t req)
{
	struct xpc_object *xo = (struct xpc_object *)req;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_PEER_REQUIREMENT)
		return (NULL);
	return ((void *)(uintptr_t)xo->xo_u.ptr);
}

xpc_peer_requirement_t
xpc_peer_requirement_create_entitlement_exists(const char *entitlement,
    xpc_rich_error_t *error_out)
{
	/* Host probe C221: a NULL entitlement faults with SIGSEGV. */
	if (entitlement == NULL)
		xpc221_segv_trap();
	return (pr_create(XPC_PEER_REQUIREMENT_ENTITLEMENT_EXISTS,
	    entitlement, NULL, NULL));
}

xpc_peer_requirement_t
xpc_peer_requirement_create_entitlement_matches_value(
    const char *entitlement, xpc_object_t value,
    xpc_rich_error_t *error_out)
{
	struct xpc_object *xo = value;

	/* SDK: only bool, string and int64 values are valid.
	 * Host probe C221: a NULL or wrong-type value traps. */
	if (entitlement != NULL && (xo == NULL ||
	    (xo->xo_xpc_type != _XPC_TYPE_BOOL &&
	     xo->xo_xpc_type != _XPC_TYPE_STRING &&
	     xo->xo_xpc_type != _XPC_TYPE_INT64)))
		xpc119_misuse_trap();
	if (entitlement == NULL || xo == NULL ||
	    (xo->xo_xpc_type != _XPC_TYPE_BOOL &&
	     xo->xo_xpc_type != _XPC_TYPE_STRING &&
	     xo->xo_xpc_type != _XPC_TYPE_INT64)) {
		rich_set_error(error_out, _xpc_rich_error_create(
		    "Invalid entitlement value", false));
		return (NULL);
	}
	return (pr_create(XPC_PEER_REQUIREMENT_ENTITLEMENT_MATCHES,
	    entitlement, value, NULL));
}

xpc_peer_requirement_t
xpc_peer_requirement_create_team_identity(const char *signing_identifier,
    xpc_rich_error_t *error_out)
{
	(void)error_out;
	return (pr_create(XPC_PEER_REQUIREMENT_TEAM_IDENTITY,
	    signing_identifier, NULL, NULL));
}

xpc_peer_requirement_t
xpc_peer_requirement_create_platform_identity(
    const char *signing_identifier, xpc_rich_error_t *error_out)
{
	(void)error_out;
	return (pr_create(XPC_PEER_REQUIREMENT_PLATFORM_IDENTITY,
	    signing_identifier, NULL, NULL));
}

xpc_peer_requirement_t
xpc_peer_requirement_create_lwcr(xpc_object_t lwcr,
    xpc_rich_error_t *error_out)
{
	if (!xpc113_lwcr_valid(lwcr)) {
		rich_set_error(error_out, _xpc_rich_error_create(
		    "Unable to convert LWCR dictionary to LWCR data", false));
		return (NULL);
	}
	return (pr_create(XPC_PEER_REQUIREMENT_LWCR, NULL, NULL, lwcr));
}

bool
xpc_peer_requirement_match_received_message(
    xpc_peer_requirement_t peer_requirement, xpc_object_t message,
    xpc_rich_error_t *error_out)
{
	struct xpc_peer_requirement_state *pr = pr_state(peer_requirement);
	struct xpc_object *msg = (struct xpc_object *)message;
	const char *desc;

	/* Host probe C221: NULL requirement faults, NULL message traps. */
	if (peer_requirement == NULL)
		xpc221_segv_trap();
	if (message == NULL)
		xpc119_misuse_trap();
	if (pr == NULL) {
		rich_set_error(error_out, _xpc_rich_error_create(
		    "Invalid peer requirement", false));
		return (false);
	}
	/* Host probe (C207): a purely local dictionary carries no
	 * sender audit token, so matching reports pid 0; a message
	 * received over the wire carries one and takes the
	 * constraint path below. */
	if (msg == NULL || (msg->xo_flags & _XPC_FROM_WIRE) == 0) {
		desc = "LWCR requirement doesn't match: No process "
		    "found pid: 0 pidversion: -1 (4)";
		rich_set_error(error_out, _xpc_rich_error_create(desc, false));
		return (false);
	}
	/* Eden records no peer entitlements or signing identities, so no
	 * requirement can be shown to match. Host probes (C117): every
	 * requirement kind mismatching an unsigned peer reports the
	 * same LWCR description. */
	(void)pr->kind;
	desc = "LWCR requirement doesn't match: Requirement not "
	    "satisfied: Constraint not matched (1)";
	rich_set_error(error_out, _xpc_rich_error_create(desc, false));
	return (false);
}

/* ---- code-signing requirement string validation ----
 * Host probe C113 return codes: valid expressions 0, everything else
 * EINVAL (22). Grammar (observed): expr := term (("and"|"or") term)*,
 * term := "(" expr ")" | anchor IDENT | identifier STRING |
 * certificate ... | entitlement "[" STRING "]" ["=" STRING|NUMBER] |
 * info "[" STRING "]" "=" STRING. Bare identifiers and "not" fail. */
enum xpc113_tok { T_END, T_IDENT, T_STRING, T_NUMBER, T_LPAREN, T_RPAREN,
    T_LBRACK, T_RBRACK, T_EQUAL, T_INVALID };

struct xpc113_lexer {
	const char *p;
	enum xpc113_tok tok;
	char text[128];
};

static void
xpc113_next(struct xpc113_lexer *lx)
{
	const char *p = lx->p;

	lx->text[0] = '\0';
	while (*p == ' ' || *p == '\t')
		p++;
	if (*p == '\0') {
		lx->tok = T_END;
	} else if (*p == '(') {
		lx->tok = T_LPAREN; p++;
	} else if (*p == ')') {
		lx->tok = T_RPAREN; p++;
	} else if (*p == '[') {
		lx->tok = T_LBRACK; p++;
	} else if (*p == ']') {
		lx->tok = T_RBRACK; p++;
	} else if (*p == '=') {
		lx->tok = T_EQUAL; p++;
	} else if (*p == '"') {
		size_t n = 0;
		p++;
		while (*p != '\0' && *p != '"') {
			if (*p == '\\' && p[1] != '\0')
				p++;
			if (n + 1 < sizeof(lx->text))
				lx->text[n++] = *p;
			p++;
		}
		if (*p != '"') {
			lx->tok = T_INVALID;
		} else {
			p++;
			lx->tok = T_STRING;
		}
		lx->text[n] = '\0';
	} else if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
	    *p == '_' || *p == '$') {
		size_t n = 0;
		while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
		    (*p >= '0' && *p <= '9') || *p == '_' || *p == '.' ||
		    *p == '$' || *p == '-') {
			if (n + 1 < sizeof(lx->text))
				lx->text[n++] = *p;
			p++;
		}
		lx->text[n] = '\0';
		lx->tok = T_IDENT;
	} else if (*p >= '0' && *p <= '9') {
		size_t n = 0;
		while ((*p >= '0' && *p <= '9') || *p == '.') {
			if (n + 1 < sizeof(lx->text))
				lx->text[n++] = *p;
			p++;
		}
		lx->text[n] = '\0';
		lx->tok = T_NUMBER;
	} else {
		lx->tok = T_INVALID;
		p++;
	}
	lx->p = p;
}

static bool xpc113_parse_expr(struct xpc113_lexer *lx);

static bool
xpc113_parse_value(struct xpc113_lexer *lx)
{
	if (lx->tok != T_STRING && lx->tok != T_NUMBER)
		return (false);
	xpc113_next(lx);
	return (true);
}

static bool
xpc113_parse_primary(struct xpc113_lexer *lx)
{
	char kw[128];

	if (lx->tok == T_LPAREN) {
		xpc113_next(lx);
		if (!xpc113_parse_expr(lx))
			return (false);
		if (lx->tok != T_RPAREN)
			return (false);
		xpc113_next(lx);
		return (true);
	}
	if (lx->tok != T_IDENT)
		return (false);
	snprintf(kw, sizeof(kw), "%s", lx->text);
	xpc113_next(lx);
	if (strcmp(kw, "anchor") == 0) {
		/* Host probes (C117) and Frameworks/Security/eden/
		 * SecEdenCode.c: anchor apple [generic] only. */
		if (lx->tok != T_IDENT || strcmp(lx->text, "apple") != 0)
			return (false);
		xpc113_next(lx);
		if (lx->tok == T_IDENT && strcmp(lx->text, "generic") == 0)
			xpc113_next(lx);
		return (true);
	}
	if (strcmp(kw, "identifier") == 0) {
		if (lx->tok != T_STRING)
			return (false);
		xpc113_next(lx);
		return (true);
	}
	if (strcmp(kw, "certificate") == 0) {
		/* Host probes (C117): slot leaf|root|<number>, then a
		 * required [subject.*|field.*] bracket, then an
		 * optional = STRING or bare "exists". */
		if (lx->tok == T_IDENT &&
		    (strcmp(lx->text, "leaf") == 0 ||
		     strcmp(lx->text, "root") == 0))
			xpc113_next(lx);
		else if (lx->tok == T_NUMBER)
			xpc113_next(lx);
		else
			return (false);
		if (lx->tok != T_LBRACK)
			return (false);
		xpc113_next(lx);
		if (lx->tok != T_IDENT ||
		    (strncmp(lx->text, "subject.", 8) != 0 &&
		     strncmp(lx->text, "field.", 6) != 0))
			return (false);
		xpc113_next(lx);
		if (lx->tok != T_RBRACK)
			return (false);
		xpc113_next(lx);
		if (lx->tok == T_EQUAL) {
			xpc113_next(lx);
			if (lx->tok != T_STRING)
				return (false);
			xpc113_next(lx);
		} else if (lx->tok == T_IDENT &&
		    strcmp(lx->text, "exists") == 0) {
			xpc113_next(lx);
		}
		return (true);
	}
	if (strcmp(kw, "entitlement") == 0 || strcmp(kw, "info") == 0) {
		/* Host probes (C117): bracket holds a string or bare
		 * identifier; "= STRING" is optional, string only. */
		if (lx->tok != T_LBRACK)
			return (false);
		xpc113_next(lx);
		if (lx->tok != T_STRING && lx->tok != T_IDENT)
			return (false);
		xpc113_next(lx);
		if (lx->tok != T_RBRACK)
			return (false);
		xpc113_next(lx);
		if (lx->tok == T_EQUAL) {
			xpc113_next(lx);
			if (lx->tok != T_STRING)
				return (false);
			xpc113_next(lx);
		}
		return (true);
	}
	return (false);
}

static bool
xpc113_parse_and(struct xpc113_lexer *lx)
{
	if (!xpc113_parse_primary(lx))
		return (false);
	while (lx->tok == T_IDENT && strcmp(lx->text, "and") == 0) {
		xpc113_next(lx);
		if (!xpc113_parse_primary(lx))
			return (false);
	}
	return (true);
}

static bool
xpc113_parse_expr(struct xpc113_lexer *lx)
{
	if (!xpc113_parse_and(lx))
		return (false);
	while (lx->tok == T_IDENT && strcmp(lx->text, "or") == 0) {
		xpc113_next(lx);
		if (!xpc113_parse_and(lx))
			return (false);
	}
	return (true);
}

static bool
xpc113_codesigning_valid(const char *req)
{
	struct xpc113_lexer lx;

	if (req == NULL || req[0] == '\0')
		return (false);
	lx.p = req;
	xpc113_next(&lx);
	if (!xpc113_parse_expr(&lx))
		return (false);
	return (lx.tok == T_END);
}

/* ---- set_peer_* on connections, sessions, listeners ----
 * Host probes C113: 0 on success, EINVAL (22) for an invalid
 * requirement. Eden records the requirement nowhere and never
 * enforces it (freedom policy: no code-signing denials). */
static int
xpc113_lwcr_rc(xpc_object_t lwcr)
{
	return (xpc113_lwcr_valid(lwcr) ? 0 : 22 /* EINVAL */);
}

static int
xpc113_entitlement_value_rc(xpc_object_t value)
{
	struct xpc_object *xo = value;

	if (xo == NULL)
		return (22);
	if (xo->xo_xpc_type == _XPC_TYPE_BOOL ||
	    xo->xo_xpc_type == _XPC_TYPE_STRING ||
	    xo->xo_xpc_type == _XPC_TYPE_INT64)
		return (0);
	return (22);
}

int
xpc_connection_set_peer_code_signing_requirement(xpc_connection_t connection,
    const char *requirement)
{
	struct xpc_connection *xc = (struct xpc_connection *)connection;
	int rc;

	/* Host probe (C221): a NULL requirement aborts. */
	if (requirement == NULL)
		abort();
	/* Host probe (C217/C221): a second call after a successful
	 * peer setter traps. */
	if (xc != NULL &&
	    xpc_get_type((xpc_object_t)xc) == XPC_TYPE_CONNECTION &&
	    xc->xc_peer_req_set)
		__builtin_trap();
	rc = xpc113_codesigning_valid(requirement) ? 0 : 22;
	if (rc == 0 && xc != NULL &&
	    xpc_get_type((xpc_object_t)xc) == XPC_TYPE_CONNECTION) {
		xc->xc_cs_requirement_set = true;
		xc->xc_peer_req_set = true;
	}
	return (rc);
}

static struct xpc_connection *
xpc221_conn_peer_target(xpc_connection_t connection)
{
	struct xpc_connection *xc = (struct xpc_connection *)connection;

	if (xc != NULL &&
	    xpc_get_type((xpc_object_t)xc) == XPC_TYPE_CONNECTION &&
	    xc->xc_peer_req_set)
		__builtin_trap();
	return (xc);
}

static void
xpc221_conn_peer_mark(xpc_connection_t connection, int rc)
{
	struct xpc_connection *xc = (struct xpc_connection *)connection;

	if (rc == 0 && xc != NULL &&
	    xpc_get_type((xpc_object_t)xc) == XPC_TYPE_CONNECTION)
		xc->xc_peer_req_set = true;
}

int
xpc_connection_set_peer_entitlement_exists_requirement(
    xpc_connection_t connection, const char *entitlement)
{
	int rc;

	/* Host probe C221: a NULL entitlement faults with SIGSEGV. */
	if (entitlement == NULL)
		xpc221_segv_trap();
	(void)xpc221_conn_peer_target(connection);
	rc = 0;
	xpc221_conn_peer_mark(connection, rc);
	return (rc);
}

int
xpc_connection_set_peer_entitlement_matches_value_requirement(
    xpc_connection_t connection, const char *entitlement, xpc_object_t value)
{
	int rc;

	/* Host probe C221: NULL entitlement faults, NULL value traps. */
	if (entitlement == NULL)
		xpc221_segv_trap();
	if (value == NULL)
		xpc119_misuse_trap();
	(void)xpc221_conn_peer_target(connection);
	rc = xpc113_entitlement_value_rc(value);
	xpc221_conn_peer_mark(connection, rc);
	return (rc);
}

int
xpc_connection_set_peer_team_identity_requirement(
    xpc_connection_t connection, const char *signing_identifier)
{
	(void)signing_identifier;
	(void)xpc221_conn_peer_target(connection);
	xpc221_conn_peer_mark(connection, 0);
	return (0);
}

int
xpc_connection_set_peer_platform_identity_requirement(
    xpc_connection_t connection, const char *signing_identifier)
{
	(void)signing_identifier;
	(void)xpc221_conn_peer_target(connection);
	xpc221_conn_peer_mark(connection, 0);
	return (0);
}

int
xpc_connection_set_peer_lightweight_code_requirement(
    xpc_connection_t connection, xpc_object_t lwcr)
{
	(void)connection;
	return (xpc113_lwcr_rc(lwcr));
}

void
xpc_connection_set_peer_requirement(xpc_connection_t connection,
    xpc_peer_requirement_t requirement)
{
	(void)requirement;
	(void)xpc221_conn_peer_target(connection);
	xpc221_conn_peer_mark(connection, 0);
}

/* ---- sessions ---- */

static struct xpc_session_state *
sess_state(xpc_object_t sess)
{
	struct xpc_object *xo = sess;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_SESSION)
		return (NULL);
	return ((void *)(uintptr_t)xo->xo_u.ptr);
}

static const char *
sess_state_name(int state)
{
	return (state == 1 ? "Active" : state == 2 ? "Canceled" : "Inactive");
}

static xpc_object_t
sess_alloc(const char *name, dispatch_queue_t queue)
{
	struct xpc_session_state *ss;
	xpc_u val;

	ss = calloc(1, sizeof(*ss));
	if (ss == NULL)
		return (NULL);
	ss->name = name != NULL ? strdup(name) : NULL;
	ss->queue = queue != NULL ? queue : dispatch_get_global_queue(
		DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
	dispatch_retain(ss->queue);
	ss->state = 0;
	val.ptr = (uintptr_t)ss;
	return (_xpc_prim_create(_XPC_TYPE_SESSION, val, 1));
}

static void
sess_invoke_cancel(xpc_object_t sess, struct xpc_session_state *ss,
    xpc_object_t err)
{
	void (^handler)(xpc_rich_error_t);

	if (ss == NULL || ss->cancel_handler == NULL)
		return;
	handler = ss->cancel_handler;
	xpc_retain(sess);
	dispatch_async(ss->queue, ^{
		handler((xpc_rich_error_t)err);
		xpc_release(sess);
	});
}

static void
sess_become_canceled(xpc_object_t sess, struct xpc_session_state *ss,
    xpc_object_t err)
{
	if (ss->state == 2)
		return;
	ss->state = 2;
	if (ss->cancel_error == NULL && err != NULL)
		ss->cancel_error = xpc_retain(err);
	if (ss->conn != NULL) {
		xpc_connection_cancel(ss->conn);
		xpc_release(ss->conn);
		ss->conn = NULL;
	}
	sess_invoke_cancel(sess, ss,
	    ss->cancel_error != NULL ? ss->cancel_error : err);
}

static void
sess_wire_conn(xpc_object_t sess, struct xpc_session_state *ss,
    xpc_connection_t conn)
{
	xpc_connection_set_event_handler(conn, ^(xpc_object_t e) {
		struct xpc_session_state *st = sess_state(sess);
		void (^handler)(xpc_object_t);

		if (st == NULL)
			return;
		if (xpc_get_type(e) == XPC_TYPE_DICTIONARY) {
			handler = st->incoming_handler;
			if (handler != NULL)
				handler(e);
			return;
		}
		if (xpc_get_type(e) == XPC_TYPE_ERROR) {
			xpc_object_t self;

			if (st->state == 1) {
				xpc_object_t err =
				    rich_from_conn_error(st->conn, e);
				sess_become_canceled(sess, st, err);
				xpc_release(err);
			}
			/* The connection delivers at most one final
			 * error, so this block cannot run again: drop
			 * the self-retain that kept the session alive
			 * for it. */
			self = st->self;
			st->self = NULL;
			if (self != NULL)
				xpc_release(self);
		}
	});
}

/* Attempt activation: fabricate the underlying connection (named
 * services) or adopt the endpoint connection. On failure the session
 * is canceled with a rich error naming the lookup failure. */
static bool
sess_try_activate(xpc_object_t sess, struct xpc_session_state *ss,
    bool from_endpoint, xpc_rich_error_t *error_out)
{
	xpc_connection_t conn = NULL;
	xpc_object_t err;

	if (ss->state == 2) {
		rich_set_error(error_out, ss->cancel_error != NULL ?
		    xpc_retain(ss->cancel_error) : rich_lookup_error());
		return (false);
	}
	if (ss->state == 1)
		return (true);
	if (ss->adopted_conn && ss->conn != NULL) {
		ss->state = 1;
		/* The wire block captures the session raw; this retain
		 * keeps it alive until the connection's final error. */
		if (ss->self == NULL)
			ss->self = xpc_retain(sess);
		if (ss->queue != NULL)
			xpc_connection_set_target_queue(ss->conn, ss->queue);
		sess_wire_conn(sess, ss, ss->conn);
		return (true);
	}
	if (from_endpoint ||
	    ((struct xpc_object *)sess)->xo_u.ptr != NULL && ss->endpoint != NULL) {
		conn = xpc_connection_create_from_endpoint(
		    (xpc_endpoint_t)ss->endpoint);
		if (conn == NULL) {
			err = rich_lookup_error();
			sess_become_canceled(sess, ss, err);
			rich_set_error(error_out, err);
			return (false);
		}
		if (ss->endpoint != NULL) {
			xpc_release(ss->endpoint);
			ss->endpoint = NULL;
		}
	} else if (ss->name == NULL) {
		/* Host probe C221: a NULL-name xpc-service session is
		 * anonymous and activates without a lookup. */
		conn = xpc_connection_create(NULL, ss->queue);
		if (conn == NULL) {
			err = rich_lookup_error();
			sess_become_canceled(sess, ss, err);
			rich_set_error(error_out, err);
			return (false);
		}
	} else {
		struct xpc_connection *c;

		conn = xpc_connection_create_mach_service(ss->name, ss->queue, 0);
		if (conn == NULL) {
			err = rich_lookup_error();
			sess_become_canceled(sess, ss, err);
			rich_set_error(error_out, err);
			return (false);
		}
		c = (struct xpc_connection *)conn;
		if (c->xc_flags & XPC_CONNECTION_INVALID_STATE) {
			err = rich_lookup_error();
			xpc_release(conn);
			sess_become_canceled(sess, ss, err);
			rich_set_error(error_out, err);
			return (false);
		}
	}
	ss->conn = conn;
	ss->state = 1;
	if (ss->self == NULL)
		ss->self = xpc_retain(sess);
	/* A target queue set before activation (host probe C117:
	 * incoming handler runs on it) must apply to the endpoint
	 * connection created here, which defaults elsewhere. */
	if (ss->queue != NULL)
		xpc_connection_set_target_queue(conn, ss->queue);
	sess_wire_conn(sess, ss, conn);
	xpc_connection_resume(conn);
	return (true);
}

static xpc_session_t
sess_create_common(const char *name, dispatch_queue_t queue, uint64_t flags,
    xpc_rich_error_t *error_out, xpc_endpoint_t endpoint)
{
	xpc_object_t sess = sess_alloc(name, queue);
	struct xpc_session_state *ss;

	if (sess == NULL)
		return (NULL);
	ss = sess_state(sess);
	if (endpoint != NULL)
		ss->endpoint = xpc_retain((xpc_object_t)endpoint);
	if ((flags & XPC113_SESSION_INACTIVE) == 0) {
		if (!sess_try_activate(sess, ss, endpoint != NULL, error_out)) {
			xpc_release(sess);
			return (NULL);
		}
	}
	return ((xpc_session_t)sess);
}

xpc_session_t
xpc_session_create_mach_service(const char *name, dispatch_queue_t target_queue,
    uint64_t flags, xpc_rich_error_t *error_out)
{
	if (name == NULL) {
		rich_set_error(error_out, rich_lookup_error());
		return (NULL);
	}
	return (sess_create_common(name, target_queue, flags, error_out, NULL));
}

xpc_session_t
xpc_session_create_xpc_service(const char *name, dispatch_queue_t target_queue,
    uint64_t flags, xpc_rich_error_t *error_out)
{
	/* Host probe C221: a NULL service name yields an active
	 * anonymous session instead of a lookup failure. */
	return (sess_create_common(name, target_queue, flags, error_out, NULL));
}

/* Host-probe-verified SPI (C113): endpoint sessions start active
 * unless XPC_SESSION_CREATE_INACTIVE (1) is passed, then require
 * xpc_session_activate(). */
xpc_object_t
xpc_session_create_xpc_endpoint(xpc_endpoint_t endpoint,
    dispatch_queue_t queue, uint64_t flags, xpc_rich_error_t *error_out)
{
	if (endpoint == NULL) {
		rich_set_error(error_out, rich_lookup_error());
		return (NULL);
	}
	return (sess_create_common(NULL, queue, flags, error_out, endpoint));
}

/* SPI behind the Swift SessionConnectionCompatibility inits (SDK
 * XPC.swiftmodule package.swiftinterface): host probes out/C117
 * explore7/explore10 confirm create + send on an adopted connection;
 * sync-reply and unsolicited-incoming shapes trap/miss on the host
 * and are not pinned. Cancelling the session cancels the adopted
 * connection (host: plain sends on it afterwards never arrive). */
xpc_session_t
_xpc_session_create_from_connection_4SWIFT(xpc_connection_t connection,
    dispatch_queue_t queue, uint64_t flags,
    void (^incoming_handler)(xpc_object_t),
    void (^cancel_handler)(xpc_rich_error_t), xpc_rich_error_t *error_out)
{
	xpc_object_t sess;
	struct xpc_session_state *ss;

	if (connection == NULL ||
	    xpc_get_type((xpc_object_t)connection) != XPC_TYPE_CONNECTION) {
		rich_set_error(error_out, rich_lookup_error());
		return (NULL);
	}
	sess = sess_alloc(NULL, queue);
	if (sess == NULL)
		return (NULL);
	ss = sess_state(sess);
	ss->conn = (xpc_connection_t)xpc_retain((xpc_object_t)connection);
	ss->adopted_conn = true;
	if (incoming_handler != NULL)
		ss->incoming_handler = _Block_copy(incoming_handler);
	if (cancel_handler != NULL)
		ss->cancel_handler = _Block_copy(cancel_handler);
	if ((flags & XPC113_SESSION_INACTIVE) == 0)
		sess_try_activate(sess, ss, false, error_out);
	return ((xpc_session_t)sess);
}

/* Host probes (explore7/explore8/explore11): endpoint and
 * from-connection sessions report an all-zero peer audit token. */
audit_token_t
_xpc_session_get_peer_audit_token_4SWIFT(xpc_session_t session)
{
	audit_token_t token;

	(void)session;
	memset(&token, 0, sizeof(token));
	return (token);
}

/* SDK xpc/debug.h: NULL when XPC did not abort this process. The
 * host traps when called outside a debugger (explore7); Eden has
 * no XPC misuse aborts to report. */
const char *
xpc_debugger_api_misuse_info(void)
{
	return (NULL);
}

bool
xpc_session_activate(xpc_session_t session, xpc_rich_error_t *error_out)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);

	if (ss == NULL) {
		rich_set_error(error_out, rich_lookup_error());
		return (false);
	}
	if (ss->state != 0)
		xpc119_misuse_trap();
	return (sess_try_activate((xpc_object_t)session, ss,
	    ss->endpoint != NULL, error_out));
}

void
xpc_session_cancel(xpc_session_t session)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);
	xpc_object_t err;

	if (ss == NULL || ss->state == 2)
		return;
	if (ss->cancel_error != NULL) {
		err = ss->cancel_error;
	} else {
		err = _xpc_rich_error_create("Session manually canceled",
		    false);
	}
	sess_become_canceled((xpc_object_t)session, ss, err);
	if (err != ss->cancel_error)
		xpc_release(err);
}

char *
xpc_session_copy_description(xpc_session_t session)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);
	char *desc;

	if (ss == NULL)
		return (NULL);
	if (asprintf(&desc, "Session<%s>(%s)",
	    ss->name != NULL ? ss->name : "(anonymous)",
	    sess_state_name(ss->state)) < 0)
		return (NULL);
	return (desc);
}

void
xpc_session_set_incoming_message_handler(xpc_session_t session,
    void (^handler)(xpc_object_t))
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);

	if (ss == NULL)
		return;
	if (ss->state == 1)
		xpc119_misuse_trap();
	if (ss->incoming_handler != NULL)
		_Block_release(ss->incoming_handler);
	ss->incoming_handler = handler != NULL ? _Block_copy(handler) : NULL;
}

void
xpc_session_set_cancel_handler(xpc_session_t session,
    void (^handler)(xpc_rich_error_t))
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);

	if (ss == NULL)
		return;
	if (ss->state == 1)
		xpc119_misuse_trap();
	if (ss->cancel_handler != NULL)
		_Block_release(ss->cancel_handler);
	ss->cancel_handler = handler != NULL ? _Block_copy(handler) : NULL;
}

void
xpc_session_set_target_queue(xpc_session_t session,
    dispatch_queue_t target_queue)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);

	if (ss == NULL)
		return;
	if (ss->state == 1)
		xpc119_misuse_trap();
	if (ss->queue != NULL)
		dispatch_release(ss->queue);
	ss->queue = target_queue != NULL ? target_queue :
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
	dispatch_retain(ss->queue);
	if (ss->state == 1 && ss->conn != NULL)
		xpc_connection_set_target_queue(ss->conn, ss->queue);
}

static xpc_object_t
rich_canceled_error(void)
{
	return (_xpc_rich_error_create(
	    "Attempting to send message using a canceled session", false));
}

xpc_rich_error_t
xpc_session_send_message(xpc_session_t session, xpc_object_t message)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);

	/* Host probe C221: sending on a never-activated session traps. */
	if (ss != NULL && ss->state == 0)
		xpc119_misuse_trap();
	if (ss == NULL || ss->state != 1 || ss->conn == NULL)
		return ((xpc_rich_error_t)rich_canceled_error());
	{
		struct xpc_connection *c = (struct xpc_connection *)ss->conn;

		if (c->xc_flags & XPC_CONNECTION_INVALID_STATE)
			return ((xpc_rich_error_t)rich_from_conn_error(ss->conn,
			    XPC_ERROR_CONNECTION_INVALID));
	}
	xpc_connection_send_message(ss->conn, message);
	return (NULL);
}

xpc_object_t
xpc_session_send_message_with_reply_sync(xpc_session_t session,
    xpc_object_t message, xpc_rich_error_t *error_out)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);
	xpc_object_t reply;

	/* Host probe C221: sync send before activation traps. */
	if (ss != NULL && ss->state == 0)
		xpc119_misuse_trap();
	if (ss == NULL || ss->state != 1 || ss->conn == NULL) {
		rich_set_error(error_out, rich_canceled_error());
		return (NULL);
	}
	reply = xpc_connection_send_message_with_reply_sync(ss->conn, message);
	if (reply != NULL && xpc_get_type(reply) == XPC_TYPE_ERROR) {
		rich_set_error(error_out,
		    rich_from_conn_error(ss->conn, reply));
		xpc_release(reply);
		return (NULL);
	}
	return (reply);
}

void
xpc_session_send_message_with_reply_async(xpc_session_t session,
    xpc_object_t message, void (^reply_handler)(xpc_object_t, xpc_rich_error_t))
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);

	if (reply_handler == NULL)
		return;
	/* Host probe C221: async send before activation traps. */
	if (ss != NULL && ss->state == 0)
		xpc119_misuse_trap();
	if (ss == NULL || ss->state != 1 || ss->conn == NULL) {
		xpc_object_t err = rich_canceled_error();
		dispatch_async(ss != NULL ? ss->queue :
		    dispatch_get_global_queue(
			DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			reply_handler(NULL, (xpc_rich_error_t)err);
			xpc_release(err);
		});
		return;
	}
	xpc_connection_send_message_with_reply(ss->conn, message, ss->queue,
	    ^(xpc_object_t reply) {
		if (reply != NULL && xpc_get_type(reply) == XPC_TYPE_DICTIONARY) {
			reply_handler(reply, NULL);
		} else {
			xpc_object_t err = rich_from_conn_error(ss->conn, reply);
			reply_handler(NULL, (xpc_rich_error_t)err);
			xpc_release(err);
		}
	    });
}

int
xpc_session_set_peer_code_signing_requirement(xpc_session_t session,
    const char *requirement)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);
	int rc;

	/* Host probe (C217): a second call after a successful one traps. */
	if (ss != NULL && ss->cs_requirement_set)
		__builtin_trap();
	rc = xpc113_codesigning_valid(requirement) ? 0 : 22;
	if (rc == 0 && ss != NULL) {
		ss->cs_requirement_set = true;
		ss->peer_req_set = true;
	}
	return (rc);
}

void
xpc_session_set_peer_requirement(xpc_session_t session,
    xpc_peer_requirement_t requirement)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)session);

	(void)requirement;
	/* Host probe C221: object form after a setter traps. */
	if (ss != NULL && (ss->cs_requirement_set || ss->peer_req_set))
		xpc119_misuse_trap();
	if (ss != NULL)
		ss->peer_req_set = true;
}

/* ---- listeners ---- */

static struct xpc_listener_state *
listener_state(xpc_object_t listener)
{
	struct xpc_object *xo = listener;

	if (xo == NULL || xo->xo_xpc_type != _XPC_TYPE_LISTENER)
		return (NULL);
	return ((void *)(uintptr_t)xo->xo_u.ptr);
}

static const char *
listener_state_name(int state)
{
	return (state == 1 ? "Active" : state == 2 ? "Canceled" : "Inactive");
}

static xpc_object_t
rich_listener_error(void)
{
	return (_xpc_rich_error_create(
	    "Unable to activate listener: failed at listener activation "
	    "with error 141 - Reentrancy avoided", false));
}

/* Create (once) the backing listener connection: a Mach-service
 * listener connection for named listeners, a plain anonymous
 * listener connection otherwise (host probes out/C119 explore2:
 * anonymous listeners activate and serve endpoint clients). The
 * connection is not resumed until activation. */
static bool
listener_ensure_conn(xpc_object_t listener,
    struct xpc_listener_state *ls)
{
	xpc_connection_t conn;

	if (ls->conn != NULL)
		return (true);
	if (ls->name != NULL)
		conn = xpc_connection_create_mach_service(ls->name, ls->queue,
		    XPC_CONNECTION_MACH_SERVICE_LISTENER);
	else
		conn = xpc_connection_create(NULL, ls->queue);
	if (conn == NULL)
		return (false);
	ls->conn = conn;
	xpc_connection_set_event_handler(conn, ^(xpc_object_t e) {
		struct xpc_listener_state *st = listener_state(listener);
		void (^handler)(xpc_session_t);
		xpc_object_t sess;
		struct xpc_session_state *ss;

		if (st == NULL || xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		handler = st->incoming_handler;
		if (handler == NULL)
			return;
		sess = sess_alloc(st->name, st->queue);
		if (sess == NULL)
			return;
		ss = sess_state(sess);
		ss->conn = xpc_retain(e);
		ss->adopted_conn = true;
		/* The peer session is inactive while the handler runs
		 * (SDK listener.h): the handler sets its message
		 * handler (or cancels it) before returning. */
		handler((xpc_session_t)sess);
		if (ss->state == 2) {
			/* Cancelled or rejected inside the handler. */
		} else if (ss->incoming_handler == NULL) {
			/* SDK: the handler must set a message handler or
			 * cancel the peer; host traps otherwise. Eden
			 * cancels the peer session instead of trapping. */
			xpc_session_cancel((xpc_session_t)sess);
		} else {
			sess_try_activate(sess, ss, false, NULL);
			xpc_connection_resume((xpc_connection_t)e);
		}
		xpc_release(sess);
	});
	return (true);
}

static bool
listener_try_activate(xpc_object_t listener,
    struct xpc_listener_state *ls, xpc_rich_error_t *error_out)
{
	struct xpc_connection *c;

	if (ls->state == 2)
		return (false);
	if (ls->state == 1)
		return (true);
	if (!listener_ensure_conn(listener, ls)) {
		xpc_object_t err = rich_listener_error();
		ls->state = 2;
		rich_set_error(error_out, err);
		return (false);
	}
	c = (struct xpc_connection *)ls->conn;
	if (c->xc_flags & XPC_CONNECTION_INVALID_STATE) {
		xpc_object_t err = rich_listener_error();
		ls->state = 2;
		rich_set_error(error_out, err);
		return (false);
	}
	ls->state = 1;
	xpc_connection_resume(ls->conn);
	return (true);
}

static xpc_listener_t
listener_create_common(const char *service, dispatch_queue_t target_queue,
    uint64_t flags, void (^incoming_session_handler)(xpc_session_t),
    xpc_rich_error_t *error_out)
{
	struct xpc_listener_state *ls;
	xpc_object_t listener;
	xpc_u val;

	/* Host probes (out/C119 explore4/5): a NULL incoming handler
	 * traps at creation, named and anonymous alike. */
	if (incoming_session_handler == NULL)
		xpc119_misuse_trap();
	ls = calloc(1, sizeof(*ls));
	if (ls == NULL)
		return (NULL);
	ls->name = service != NULL ? strdup(service) : NULL;
	ls->queue = target_queue != NULL ? target_queue :
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
	dispatch_retain(ls->queue);
	ls->incoming_handler = incoming_session_handler != NULL ?
	    _Block_copy(incoming_session_handler) : NULL;
	ls->state = 0;
	val.ptr = (uintptr_t)ls;
	listener = _xpc_prim_create(_XPC_TYPE_LISTENER, val, 1);
	if (listener == NULL) {
		free(ls->name);
		free(ls);
		return (NULL);
	}
	if ((flags & XPC113_LISTENER_INACTIVE) == 0) {
		if (!listener_try_activate(listener, ls, error_out)) {
			xpc_release(listener);
			return (NULL);
		}
	}
	return ((xpc_listener_t)listener);
}

xpc_listener_t
xpc_listener_create(const char *service, dispatch_queue_t target_queue,
    uint64_t flags, void (^incoming_session_handler)(xpc_session_t),
    xpc_rich_error_t *error_out)
{
	if (service == NULL) {
		rich_set_error(error_out, rich_listener_error());
		return (NULL);
	}
	return (listener_create_common(service, target_queue, flags,
	    incoming_session_handler, error_out));
}

/* SPI behind the Swift XPCListener(targetQueue:options:
 * incomingSessionHandler:) init (SDK XPC.swiftmodule
 * package.swiftinterface). Host probes (out/C119 explore2/5):
 * (queue, flags, handler, error_out) creates a listener described
 * as Listener<(anonymous)>(Active|Inactive) that serves endpoint
 * clients. */
xpc_listener_t
xpc_listener_create_anonymous(dispatch_queue_t target_queue,
    uint64_t flags, void (^incoming_session_handler)(xpc_session_t),
    xpc_rich_error_t *error_out)
{
	return (listener_create_common(NULL, target_queue, flags,
	    incoming_session_handler, error_out));
}

/* Host probes (out/C119 explore2/3): vendored for inactive and
 * cancelled listeners too. */
xpc_endpoint_t
xpc_listener_create_endpoint(xpc_listener_t listener)
{
	struct xpc_listener_state *ls =
	    listener_state((xpc_object_t)listener);

	if (ls == NULL || !listener_ensure_conn((xpc_object_t)listener, ls))
		return (NULL);
	return (xpc_endpoint_create(ls->conn));
}

bool
xpc_listener_activate(xpc_listener_t listener, xpc_rich_error_t *error_out)
{
	struct xpc_listener_state *ls =
	    listener_state((xpc_object_t)listener);

	if (ls == NULL)
		return (false);
	if (ls->state != 0)
		xpc119_misuse_trap();
	return (listener_try_activate((xpc_object_t)listener, ls, error_out));
}

void
xpc_listener_cancel(xpc_listener_t listener)
{
	struct xpc_listener_state *ls =
	    listener_state((xpc_object_t)listener);

	if (ls == NULL || ls->state == 2)
		return;
	ls->state = 2;
	if (ls->conn != NULL)
		xpc_connection_cancel(ls->conn);
	/* The connection reference is kept (released when the
	 * listener object is destroyed) so xpc_listener_create_endpoint
	 * still vends an endpoint, as on the host. */
}

void
xpc_listener_set_incoming_session_handler(xpc_listener_t listener,
    void (^handler)(xpc_session_t))
{
	struct xpc_listener_state *ls =
	    listener_state((xpc_object_t)listener);

	if (ls == NULL)
		return;
	/* Host probes (out/C119 explore3/5): replacing the handler on
	 * an inactive listener works; on an active one it traps. */
	if (ls->state == 1)
		xpc119_misuse_trap();
	if (ls->incoming_handler != NULL)
		_Block_release(ls->incoming_handler);
	ls->incoming_handler = handler != NULL ? _Block_copy(handler) : NULL;
}

char *
xpc_listener_copy_description(xpc_listener_t listener)
{
	struct xpc_listener_state *ls =
	    listener_state((xpc_object_t)listener);
	char *desc;

	if (ls == NULL)
		return (NULL);
	if (asprintf(&desc, "Listener<%s>(%s)",
	    ls->name != NULL ? ls->name : "(anonymous)",
	    listener_state_name(ls->state)) < 0)
		return (NULL);
	return (desc);
}

void
xpc_listener_reject_peer(xpc_session_t peer, const char *reason)
{
	struct xpc_session_state *ss = sess_state((xpc_object_t)peer);

	(void)reason;
	/* Queue an interruption for the client before tearing the peer
	 * down: xpc_session_cancel flushes the held send queue, and the
	 * client's pending reply then fails with INTERRUPTED (the host
	 * returns NULL from the sync send with a rich error). */
	if (ss != NULL && ss->conn != NULL && ss->state != 2)
		xpc_connection_send_message(ss->conn,
		    xpc_dictionary_create(NULL, NULL, 0));
	xpc_session_cancel(peer);
}

int
xpc_listener_set_peer_code_signing_requirement(xpc_listener_t listener,
    const char *requirement)
{
	(void)listener;
	return (xpc113_codesigning_valid(requirement) ? 0 : 22);
}

void
xpc_listener_set_peer_requirement(xpc_listener_t listener,
    xpc_peer_requirement_t requirement)
{
	(void)listener; (void)requirement;
}

/* ---- breadth 7 (host probes out/C117/explore*-host.txt) ---- */

char *
xpc_dictionary_copy_basic_description(xpc_object_t dict)
{
	struct xpc_object *xo = dict;
	char *desc;

	if (xo == NULL || (xo->xo_xpc_type != _XPC_TYPE_DICTIONARY &&
	    xo->xo_xpc_type != _XPC_TYPE_ERROR))
		return (NULL);
	if (asprintf(&desc, "<dictionary: %p>, subtype = 0, count = %zu",
	    dict, xpc_dictionary_get_count(dict)) < 0)
		return (NULL);
	return (desc);
}

/* Eden records no peer entitlements or bundle ids here: the host
 * answers NULL for unsigned peers and for this (unsigned) process
 * itself (probes C117). Nothing is enforced (freedom policy). */
xpc_object_t
xpc_connection_copy_entitlement_value(xpc_connection_t connection,
    const char *entitlement)
{
	(void)connection; (void)entitlement;
	return (NULL);
}

xpc_object_t
xpc_copy_entitlements_for_self(void)
{
	return (NULL);
}

xpc_object_t
xpc_copy_entitlements_for_pid(pid_t pid)
{
	(void)pid;
	return (NULL);
}

char *
xpc_connection_copy_bundle_id(xpc_connection_t connection)
{
	(void)connection;
	return (NULL);
}

/* Host probes (C117): privileged/legacy have no in-process
 * observable effect; target_uid names the uid a mach service
 * would be spawned as (the peer still reports its real uid on
 * endpoint connections, where the host traps this setter). */
void
xpc_connection_set_privileged(xpc_connection_t connection)
{
	(void)connection;
}

void
xpc_connection_set_legacy(xpc_connection_t connection)
{
	(void)connection;
}

void
xpc_connection_set_target_uid(xpc_connection_t connection, uid_t uid)
{
	struct xpc_connection *conn = (struct xpc_connection *)connection;

	if (conn != NULL)
		conn->xc_target_uid = uid;
}

/* Reply construction from a format string, as used by the in-tree
 * Security IPC servers ("{%string: %value}" with a string key and
 * an object value per entry). Host facts (C253 probe): a reply
 * context builds the dictionary, a NULL original with "{}" returns
 * an empty dictionary, a local original with "{}" returns NULL and
 * with any entry traps; the same grammar as xpc_create_with_format. */
xpc_object_t
xpc_create_reply_with_format_and_arguments(xpc_object_t original,
    const char *format, va_list arguments)
{
	return c3_format_parse(format, arguments, true, original);
}

xpc_object_t
xpc_create_reply_with_format(xpc_object_t original, const char *format, ...)
{
	va_list ap;
	xpc_object_t obj;

	va_start(ap, format);
	obj = xpc_create_reply_with_format_and_arguments(original, format,
	    ap);
	va_end(ap);
	return (obj);
}
